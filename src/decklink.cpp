#include "audio.h"
#include "protocol.h"
#include <DeckLinkAPI.h>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>

namespace {
#ifdef _WIN32
using DeckInt = LONGLONG;
struct Apartment {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Apartment() {
        if (SUCCEEDED(result))
            CoUninitialize();
    }
};
#else
using DeckInt = int64_t;
struct Apartment {};
#define STDMETHODCALLTYPE
#endif
struct Release {
    template <class T> void operator()(T *ptr) const {
        if (ptr)
            ptr->Release();
    }
};
template <class T> using ComPtr = std::unique_ptr<T, Release>;
template <class T> ComPtr<T> query(IDeckLink *card, REFIID iid) {
    T *ptr = nullptr;
    card->QueryInterface(iid, reinterpret_cast<void **>(&ptr));
    return ComPtr<T>(ptr);
}
void verify(HRESULT hr, const QString &operation) {
    if (hr != S_OK)
        fail("DeckLink: " + operation + QString(" (0x%1)").arg(quint32(hr), 8, 16, QChar('0')));
}
struct Card {
    Device info;
    ComPtr<IDeckLink> device;
};
std::vector<Card> cards() {
#ifdef _WIN32
    IDeckLinkIterator *raw = nullptr;
    CoCreateInstance(CLSID_CDeckLinkIterator, nullptr, CLSCTX_ALL, IID_IDeckLinkIterator,
                     reinterpret_cast<void **>(&raw));
#else
    auto raw = CreateDeckLinkIteratorInstance();
#endif
    ComPtr<IDeckLinkIterator> iterator(raw);
    if (!iterator)
        fail("Driver Blackmagic Desktop Video indisponível");
    std::vector<Card> result;
    IDeckLink *current = nullptr;
    int index = 0;
    while (iterator->Next(&current) == S_OK) {
        ComPtr<IDeckLink> owner(current);
        auto attrs = query<IDeckLinkProfileAttributes>(current, IID_IDeckLinkProfileAttributes);
        DeckInt uid = 0, inputs = 0, channels = 0;
        auto fallback = QString("índice-%1").arg(index++);
        if (!attrs || !query<IDeckLinkInput>(current, IID_IDeckLinkInput) ||
            attrs->GetInt(BMDDeckLinkVideoInputConnections, &inputs) != S_OK ||
            !(inputs & bmdVideoConnectionSDI) ||
            attrs->GetInt(BMDDeckLinkMaximumAudioChannels, &channels) != S_OK || channels < 2)
            continue;
        auto id = attrs->GetInt(BMDDeckLinkPersistentID, &uid) == S_OK ? QString::number(uid) : fallback;
#ifdef _WIN32
        BSTR display = nullptr;
        current->GetDisplayName(&display);
        QString name = QString::fromWCharArray(display);
        SysFreeString(display);
#else
        const char *display = nullptr;
        current->GetDisplayName(&display);
        QString name = QString::fromUtf8(display);
        std::free(const_cast<char *>(display));
#endif
        result.push_back({{"decklink", id, name,
                           channels >= 16  ? 16
                           : channels >= 8 ? 8
                                           : 2},
                          std::move(owner)});
    }
    return result;
}
class Receiver final : public IDeckLinkInputCallback {
    std::atomic<ULONG> refs{1};

  public:
    int channels = 2, selected = 0;
    std::mutex lock;
    std::condition_variable available;
    std::deque<AudioBlock> queue;
    QString error;
    qint64 seq = 0, first = 0, expected = -1;
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++refs;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        auto n = --refs;
        if (!n)
            delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override {
        if (!out)
            return E_POINTER;
        const auto unknown = IID_IUnknown;
        if (std::memcmp(&iid, &IID_IDeckLinkInputCallback, sizeof(iid)) &&
            std::memcmp(&iid, &unknown, sizeof(iid))) {
            *out = nullptr;
            return E_NOINTERFACE;
        }
        *out = static_cast<IDeckLinkInputCallback *>(this);
        AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE VideoInputFormatChanged(BMDVideoInputFormatChangedEvents,
                                                      IDeckLinkDisplayMode *,
                                                      BMDDetectedVideoInputFormatFlags) override {
        std::lock_guard guard(lock);
        error = "Mudança de formato SDI";
        available.notify_one();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE VideoInputFrameArrived(IDeckLinkVideoInputFrame *video,
                                                     IDeckLinkAudioInputPacket *packet) override {
        std::lock_guard guard(lock);
        try {
            if (!error.isEmpty())
                return S_OK;
            if (video && (video->GetFlags() & bmdFrameHasNoInputSource))
                fail("Sinal SDI ausente");
            if (!packet)
                return S_OK;
            void *raw = nullptr;
            BMDTimeValue time = 0;
            verify(packet->GetBytes(&raw), "ler amostras");
            verify(packet->GetPacketTime(&time, 48000), "ler relógio");
            auto count = packet->GetSampleFrameCount();
            if (!raw || count <= 0 || count > 4800 || (expected >= 0 && expected != time))
                fail("Descontinuidade na entrada SDI");
            if (queue.size() >= 32)
                fail("Fila SDI cheia: blocos descartados");
            AudioBlock block{{}, 48000, seq++, first, time};
            block.mono.reserve(count);
            auto *pcm = static_cast<const int16_t *>(raw);
            for (long i = 0; i < count; ++i)
                block.mono.append(pcm[i * channels + selected] / 32768.f);
            first += count;
            expected = time + count;
            queue.push_back(std::move(block));
        } catch (const std::exception &e) {
            error = QString::fromUtf8(e.what());
        }
        available.notify_one();
        return S_OK;
    }
};
class Deck final : public AudioSource {
    Apartment apartment;
    ComPtr<IDeckLinkInput> input;
    ComPtr<Receiver> receiver{new Receiver};
    bool callback = false, video = false, audio = false;

  public:
    void start(const QString &id, int ch) {
        for (auto &card : cards())
            if (card.info.id == id) {
                if (ch < 0 || ch >= card.info.channels)
                    fail("Canal SDI inválido");
                auto config = query<IDeckLinkConfiguration>(card.device.get(), IID_IDeckLinkConfiguration);
                DeckInt connection;
                if (config && config->GetInt(bmdDeckLinkConfigVideoInputConnection, &connection) == S_OK &&
                    connection != bmdVideoConnectionSDI)
                    fail("Selecione a entrada SDI no Blackmagic Desktop Video");
                if (config && config->GetInt(bmdDeckLinkConfigAudioInputConnection, &connection) == S_OK &&
                    connection != bmdAudioConnectionEmbedded)
                    fail("Selecione o áudio SDI incorporado no Desktop Video");
                input = query<IDeckLinkInput>(card.device.get(), IID_IDeckLinkInput);
                receiver->selected = ch;
                receiver->channels = card.info.channels;
                verify(input->SetCallback(receiver.get()), "registrar captura");
                callback = true;
                verify(
                    input->EnableVideoInput(bmdModeHD1080i5994, bmdFormat8BitYUV, bmdVideoInputFlagDefault),
                    "selecionar 1080i59.94");
                video = true;
                verify(input->EnableAudioInput(bmdAudioSampleRate48kHz, bmdAudioSampleType16bitInteger,
                                               receiver->channels),
                       "habilitar áudio");
                audio = true;
                verify(input->StartStreams(), "iniciar captura");
                return;
            }
        fail("DeckLink selecionada não encontrada");
    }
    ~Deck() {
        if (audio)
            input->StopStreams();
        if (callback)
            input->SetCallback(nullptr);
        if (audio)
            input->DisableAudioInput();
        if (video)
            input->DisableVideoInput();
    }
    std::optional<AudioBlock> read() override {
        std::unique_lock guard(receiver->lock);
        if (!receiver->available.wait_for(guard, std::chrono::seconds(2), [&] {
                return !receiver->error.isEmpty() || !receiver->queue.empty();
            }))
            fail("Prazo de áudio SDI excedido");
        if (!receiver->error.isEmpty())
            fail(receiver->error);
        auto block = std::move(receiver->queue.front());
        receiver->queue.pop_front();
        block.backlogMs = (receiver->first - block.first - block.mono.size()) * 1000 / 48000;
        return block;
    }
};
} // namespace
QList<Device> deckDevices() {
    Apartment apartment;
    QList<Device> result;
    for (const auto &card : cards())
        result.append(card.info);
    return result;
}
std::unique_ptr<AudioSource> openDeck(const QString &id, int channel) {
    auto deck = std::make_unique<Deck>();
    deck->start(id, channel);
    return deck;
}
