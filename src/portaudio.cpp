#include "audio.h"
#include "protocol.h"
#include <QElapsedTimer>
#include <QThread>
#include <atomic>
#include <cmath>
#include <portaudio.h>

namespace {
void check(PaError err) {
    if (err < 0)
        fail(QString("PortAudio: %1").arg(Pa_GetErrorText(err)));
}
class PortRuntime {
  public:
    PortRuntime() {
        check(Pa_Initialize());
    }
    ~PortRuntime() {
        Pa_Terminate();
    }
};

// Single producer (PortAudio callback), single consumer (session thread).
// All sample storage is allocated before Pa_StartStream.
class Port final : public AudioSource {
    PortRuntime runtime;
    PaStream *stream = nullptr;
    int channel, rate = 0, channels = 0;
    std::vector<float> ring;
    std::atomic<qint64> produced{0}, consumed{0};
    std::atomic<int> failure{0};
    double adcStart = 0;
    qint64 sourceStart = 0, sequence = 0;
    static int callback(const void *input, void *, unsigned long frames, const PaStreamCallbackTimeInfo *time,
                        PaStreamCallbackFlags flags, void *user) noexcept {
        return static_cast<Port *>(user)->receive(static_cast<const float *>(input), frames,
                                                  time->inputBufferAdcTime, flags);
    }
    int receive(const float *input, unsigned long n, double adc, PaStreamCallbackFlags flags) noexcept {
        const auto first = produced.load(std::memory_order_relaxed);
        const bool gap =
            first && adcStart > 0 && adc > 0 && std::abs((adc - adcStart) * rate - first) > rate * .025;
        if (!input || (flags & paInputOverflow) || gap || n > ring.size() ||
            first - consumed.load(std::memory_order_acquire) + qint64(n) > qint64(ring.size())) {
            failure.store(gap ? 2 : 1, std::memory_order_release);
            return paAbort;
        }
        if (!first) {
            adcStart = adc;
            sourceStart = std::llround(adc * rate);
        }
        for (unsigned long i = 0; i < n; ++i)
            ring[(first + i) % ring.size()] = input[i * channels + channel];
        produced.store(first + qint64(n), std::memory_order_release);
        return paContinue;
    }

  public:
    Port(const QString &id, int selected) : channel(selected) {
        bool ok;
        int index = id.toInt(&ok);
        auto info = ok ? Pa_GetDeviceInfo(index) : nullptr;
        if (!info || channel < 0 || channel >= info->maxInputChannels)
            fail("Dispositivo ou canal indisponível");
        channels = channel + 1;
        rate = std::lround(info->defaultSampleRate);
        if (rate < 8000 || rate > 96000)
            rate = 48000;
        ring.resize(rate * 2);
        PaStreamParameters input{index, channels, paFloat32, info->defaultHighInputLatency, nullptr};
        check(Pa_OpenStream(&stream, &input, nullptr, rate, paFramesPerBufferUnspecified, paNoFlag, callback,
                            this));
        auto err = Pa_StartStream(stream);
        if (err != paNoError) {
            Pa_CloseStream(stream);
            check(err);
        }
    }
    ~Port() {
        Pa_AbortStream(stream);
        Pa_CloseStream(stream);
    }
    std::optional<AudioBlock> read() override {
        const auto first = consumed.load(std::memory_order_relaxed);
        const int frames = rate / 10;
        QElapsedTimer deadline;
        deadline.start();
        for (;;) {
            if (failure.load() == 2)
                fail("Descontinuidade no relógio ADC; áudio pendente descartado");
            if (failure.load())
                fail("Overflow de captura; áudio pendente descartado");
            if (produced.load(std::memory_order_acquire) - first >= frames)
                break;
            if (deadline.elapsed() > 1500 || Pa_IsStreamActive(stream) != 1)
                fail("Perda de sinal ou desconexão PortAudio");
            QThread::msleep(5);
        }
        AudioBlock block{{}, rate, sequence++, first, sourceStart + first};
        block.backlogMs = (produced.load(std::memory_order_acquire) - first - frames) * 1000 / rate;
        block.mono.reserve(frames);
        for (int i = 0; i < frames; ++i)
            block.mono.append(ring[(first + i) % ring.size()]);
        consumed.store(first + frames, std::memory_order_release);
        return block;
    }
};
} // namespace
QList<Device> portDevices() {
    PortRuntime runtime;
    QList<Device> result;
    auto count = Pa_GetDeviceCount();
    check(count);
    for (int i = 0; i < count; ++i) {
        const auto *info = Pa_GetDeviceInfo(i);
        if (info && info->maxInputChannels)
            result.append(
                {"system", QString::number(i), QString::fromUtf8(info->name), info->maxInputChannels});
    }
    return result;
}
std::unique_ptr<AudioSource> openPort(const QString &id, int channel) {
    return std::make_unique<Port>(id, channel);
}
