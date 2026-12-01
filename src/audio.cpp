#include "audio.h"
#include "protocol.h"
#include <QFile>
#include <QtEndian>
#include <algorithm>
#include <bit>
#include <cmath>

float AudioBlock::peak() const {
    float max = 0;
    for (float value : mono)
        max = std::max(max, std::abs(value));
    return max;
}
namespace {
class Wave final : public AudioSource {
    QFile file;
    int channels = 0, sampleRate = 0, bytes = 0, encoding = 0, selected, blockMs;
    qint64 remaining = 0, position = 0, sequence = 0;

  public:
    Wave(const QString &path, int channel, int ms) : file(path), selected(channel), blockMs(ms) {
        if (!file.open(QIODevice::ReadOnly))
            fail(file.errorString());
        auto header = file.read(12);
        if (!header.startsWith("RIFF") || header.mid(8) != "WAVE")
            fail("Esperado arquivo WAV RIFF");
        const qint64 limit = 8LL + qFromLittleEndian<quint32>(header.constData() + 4);
        if (limit > file.size())
            fail("Arquivo WAV truncado");
        while (file.pos() + 8 <= limit) {
            auto chunk = file.read(8);
            quint32 length = qFromLittleEndian<quint32>(chunk.constData() + 4);
            auto start = file.pos();
            if (start + length > limit)
                fail("Chunk WAV truncado");
            if (chunk.startsWith("fmt ")) {
                if (length < 16)
                    fail("Formato WAV truncado");
                auto fmt = file.read(16);
                const char *p = fmt.constData();
                encoding = qFromLittleEndian<quint16>(p);
                channels = qFromLittleEndian<quint16>(p + 2);
                sampleRate = qFromLittleEndian<quint32>(p + 4);
                int bits = qFromLittleEndian<quint16>(p + 14);
                bytes = bits / 8;
                bool pcm = encoding == 1 && (bits == 16 || bits == 24 || bits == 32 || bits == 8);
                if ((!pcm && !(encoding == 3 && bits == 32)) || sampleRate < 8000 || sampleRate > 96000 ||
                    !channels || channels > 64 || qFromLittleEndian<quint16>(p + 12) != channels * bytes)
                    fail("Formato WAV incompatível (PCM ou float32, 8–96 kHz)");
            }
            if (chunk.startsWith("data")) {
                if (!channels || selected < 0 || selected >= channels || length % (channels * bytes))
                    fail("Canal ou alinhamento de áudio inválido");
                remaining = length;
                return;
            }
            if (!file.seek(start + length + (length & 1)))
                fail(file.errorString());
        }
        fail("Chunk de áudio ausente");
    }
    std::optional<AudioBlock> read() override {
        if (!remaining)
            return {};
        auto raw = file.read(std::min<qint64>(remaining, sampleRate * blockMs / 1000 * channels * bytes));
        if (raw.isEmpty() || raw.size() % (channels * bytes))
            fail("Leitura WAV interrompida");
        AudioBlock block{{}, sampleRate, sequence++, position, position};
        for (qsizetype i = selected * bytes; i < raw.size(); i += channels * bytes) {
            auto p = reinterpret_cast<const uchar *>(raw.constData() + i);
            float value;
            if (encoding == 3)
                value = std::bit_cast<float>(qFromLittleEndian<quint32>(p));
            else if (bytes == 1)
                value = (int(*p) - 128) / 128.f;
            else if (bytes == 2)
                value = qFromLittleEndian<qint16>(p) / 32768.f;
            else if (bytes == 3) {
                int packed = int(p[0]) | (int(p[1]) << 8) | (int(p[2]) << 16);
                value = ((packed ^ 0x800000) - 0x800000) / 8388608.f;
            } else
                value = qFromLittleEndian<qint32>(p) / 2147483648.f;
            if (!std::isfinite(value))
                fail("Amostra WAV não finita");
            block.mono.append(std::clamp(value, -1.f, 1.f));
        }
        position += block.mono.size();
        remaining -= raw.size();
        return block;
    }
};
} // namespace
QList<Device> devices(QStringList &errors) {
    QList<Device> result;
    for (auto discover : {portDevices, deckDevices}) {
        try {
            result.append(discover());
        } catch (const std::exception &ex) {
            errors.append(QString::fromUtf8(ex.what()));
        }
    }
    return result;
}
std::unique_ptr<AudioSource> openAudio(const QJsonObject &cfg) {
    auto kind = cfg["source"].toString("wav");
    auto channel = cfg["channel"].toInt(1) - 1;
    if (kind == "wav")
        return std::make_unique<Wave>(cfg["wav"].toString(), channel,
                                      qBound(10, cfg["blockMs"].toInt(160), 1000));
    if (kind == "system")
        return openPort(cfg["device"].toString(), channel);
    if (kind == "decklink")
        return openDeck(cfg["device"].toString(), channel);
    fail("Fonte de áudio desconhecida");
    return {};
}
#ifndef HAS_PORTAUDIO
QList<Device> portDevices() {
    fail("PortAudio ausente neste build");
    return {};
}
std::unique_ptr<AudioSource> openPort(const QString &, int) {
    fail("PortAudio indisponível");
    return {};
}
#endif
#ifndef HAS_DECKLINK
QList<Device> deckDevices() {
    fail("SDK DeckLink ausente neste build");
    return {};
}
std::unique_ptr<AudioSource> openDeck(const QString &, int) {
    fail("DeckLink indisponível");
    return {};
}
#endif
