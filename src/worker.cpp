#include "normalize.h"
#include "protocol.h"
#include <QElapsedTimer>
#include <QFileInfo>
#include <QtEndian>
#include <bit>
#include <cmath>
#include <cstdio>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#ifdef HAS_NEMO
#include <nemo_speech/asr.h>

static void check(nemo_speech_asr_status status) {
    if (status != NEMO_SPEECH_ASR_OK)
        fail(QString::fromUtf8(nemo_speech_asr_last_error()));
}
class Recognizer {
    nemo_speech_asr_recognizer *handle = nullptr;
    nemo_speech_asr_stream *stream = nullptr;
    std::unique_ptr<TextNormalizer> itn;
    qint64 next = 0, samples = 0, sinceFinal = 0, nextFinalId = 0;
    int rate = 0, maxSegmentMs = 8000;

  public:
    ~Recognizer() {
        if (stream)
            nemo_speech_asr_stream_close(stream);
        if (handle)
            nemo_speech_asr_destroy(handle);
    }
    QJsonObject start(const QJsonObject &cfg) {
        if (handle)
            fail("Sessão já aberta");
        auto path = cfg["asr"].toString().toUtf8(), diar = cfg["diar"].toString().toUtf8();
        if (!QFileInfo::exists(QString::fromUtf8(path)) ||
            (!diar.isEmpty() && !QFileInfo::exists(QString::fromUtf8(diar))))
            fail("Modelo ausente");
        const QString version = QString::fromUtf8(nemo_speech_asr_version());
#ifdef NEMO_GTX960
        const QString expectedVersion = " 0.4.0";
        const int gpu = cfg["backend"].toString("cuda") == "cpu" ? -1 : 0;
#else
        const QString expectedVersion = " 0.3.0";
        const int gpu = -1;
#endif
        if (!version.endsWith(expectedVersion))
            fail("Revisão de runtime incompatível: " + version);
        nemo_speech_asr_backend_config cpu{sizeof(cpu), gpu};
        nemo_speech_asr_model_config model{sizeof(model), path.constData(), nullptr};
        nemo_speech_asr_diar_config speakers{};
        speakers.size = sizeof(speakers);
        speakers.model_path = diar.constData();
        speakers.left_context_frames = -1;
        int silence = qBound(200, cfg["endpointMs"].toInt(800), 3000);
        nemo_speech_asr_endpointing_config endpoint{sizeof(endpoint), true, false, silence};
        nemo_speech_asr_batching_config batching{};
        batching.size = sizeof(batching);
        nemo_speech_asr_recognizer_config config{};
        config.size = sizeof(config);
        config.backend = &cpu;
        config.model = &model;
        config.endpointing = &endpoint;
        config.batching = &batching;
        if (!diar.isEmpty())
            config.diar = &speakers;
        check(nemo_speech_asr_create(&config, &handle));
        auto opts = nemo_speech_asr_recognition_options_default();
        auto language = cfg["language"].toString("pt-PT").toUtf8();
        opts.language_code = language.constData();
        opts.interim_results = true;
        opts.enable_word_time_offsets = true;
        opts.enable_automatic_punctuation = true;
        opts.enable_speaker_diarization = !diar.isEmpty();
        opts.verbatim_transcripts = true;
        maxSegmentMs = qBound(2000, cfg["segmentMs"].toInt(8000), 30000);
        // Validate the selected hardware and model with a separate stream. Its clock
        // and speaker cache must never enter the real session.
        check(nemo_speech_asr_streaming_recognize(handle, &opts, &stream));
        std::vector<float> silenceProbe(16000);
        check(nemo_speech_asr_stream_push_f32(stream, silenceProbe.data(), silenceProbe.size(), 16000));
        check(nemo_speech_asr_stream_finish(stream));
        drain();
        nemo_speech_asr_stream_close(stream);
        stream = nullptr;
        check(nemo_speech_asr_streaming_recognize(handle, &opts, &stream));
        QString warning;
        try {
            itn = openNormalizer(cfg["grammar"].toString());
        } catch (const std::exception &e) {
            warning = QString::fromUtf8(e.what());
        }
        return {{"type", "ready"},
                {"backend", gpu < 0 ? "CPU" : "CUDA0"},
                {"runtime", version},
                {"languagePrompt", QString::fromUtf8(language)},
                {"warning", warning},
                {"itn", QJsonArray::fromStringList(itn ? itn->classes() : QStringList{})}};
    }
    QJsonArray drain() {
        QJsonArray events;
        for (;;) {
            nemo_speech_asr_result *ptr = nullptr;
            check(nemo_speech_asr_stream_next(stream, &ptr));
            if (!ptr)
                break;
            std::unique_ptr<nemo_speech_asr_result, decltype(&nemo_speech_asr_result_destroy)> owned(
                ptr, nemo_speech_asr_result_destroy);
            const bool final = nemo_speech_asr_result_is_final(ptr);
            const auto text = QString::fromUtf8(nemo_speech_asr_result_transcript(ptr, 0));
            QJsonArray words;
            for (size_t i = 0; i < nemo_speech_asr_result_word_count(ptr, 0); ++i) {
                words.append(
                    QJsonObject{{"text", QString::fromUtf8(nemo_speech_asr_result_word_text(ptr, 0, i))},
                                {"start", nemo_speech_asr_result_word_start_time(ptr, 0, i)},
                                {"end", nemo_speech_asr_result_word_end_time(ptr, 0, i)},
                                {"speaker", nemo_speech_asr_result_word_speaker_tag(ptr, 0, i)}});
            }
            QElapsedTimer timer;
            timer.start();
            QJsonArray display = words;
            if (final && itn) {
                try {
                    display = itn->apply(words);
                } catch (const std::exception &) {
                    itn.reset();
                }
            }
            QString language;
            if (nemo_speech_asr_result_language_count(ptr, 0) == 1)
                language = QString::fromUtf8(nemo_speech_asr_result_language_code(ptr, 0, 0));
            events.append(QJsonObject{{"type", final ? "final" : "partial"},
                                      {"text", text},
                                      {"language", language},
                                      {"words", words},
                                      {"display", display},
                                      {"finalId", final ? nextFinalId++ : -1},
                                      {"processed", nemo_speech_asr_result_audio_processed(ptr)},
                                      {"itnUs", final && itn ? timer.nsecsElapsed() / 1000 : 0}});
            if (final)
                sinceFinal = 0;
        }
        return events;
    }
    QJsonObject request(const QJsonObject &obj) {
        auto type = obj["type"].toString();
        if (type == "open")
            return start(obj);
        if (!stream)
            fail("Sessão não iniciada");
        if (type == "end")
            check(nemo_speech_asr_stream_finish(stream));
        else if (type == "audio") {
            auto blockRate = obj["rate"].toInt();
            if (blockRate < 8000 || blockRate > 96000 || (rate && rate != blockRate) ||
                obj["seq"].toInteger(-1) != next || obj["first"].toInteger(-1) != samples)
                fail("Descontinuidade de amostras, sequência ou formato");
            rate = blockRate;
            auto bytes = QByteArray::fromBase64Encoding(obj["pcm"].toString().toLatin1(),
                                                        QByteArray::AbortOnBase64DecodingErrors);
            if (!bytes || bytes.decoded.isEmpty() || bytes.decoded.size() % 4 ||
                bytes.decoded.size() > rate * 4)
                fail("PCM inválido");
            std::vector<float> data(bytes.decoded.size() / 4);
            for (size_t i = 0; i < data.size(); ++i) {
                data[i] = std::bit_cast<float>(qFromLittleEndian<quint32>(bytes.decoded.constData() + i * 4));
                if (!std::isfinite(data[i]))
                    fail("Amostra não finita");
            }
            check(nemo_speech_asr_stream_push_f32(stream, data.data(), data.size(), rate));
            samples += data.size();
            sinceFinal += data.size();
            ++next;
            if (sinceFinal * 1000 >= qint64(rate) * maxSegmentMs)
                check(nemo_speech_asr_stream_force_endpoint(stream));
        } else
            fail("Tipo de pedido desconhecido");
        return {{"type", "results"}, {"events", drain()}, {"firstNext", samples}};
    }
};
#endif
int main() {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    try {
#ifdef HAS_NEMO
        Recognizer recognizer;
#endif
        while (true) {
            char header[4];
            auto got = fread(header, 1, 4, stdin);
            if (!got && feof(stdin))
                return 0;
            if (got != 4)
                fail("Cabeçalho truncado");
            QByteArray bytes(payloadLength(header), Qt::Uninitialized);
            if (fread(bytes.data(), 1, bytes.size(), stdin) != size_t(bytes.size()))
                fail("Quadro truncado");
            auto obj = parsePayload(bytes);
            QJsonObject response;
            if (obj["type"] == "probe-itn") {
                auto norm = openNormalizer(obj["grammar"].toString());
                auto words = obj["words"].toArray();
                response = {{"type", "probe"},
                            {"classes", QJsonArray::fromStringList(norm ? norm->classes() : QStringList{})},
                            {"display", norm ? norm->apply(words) : words}};
            } else {
#ifdef HAS_NEMO
                response = recognizer.request(obj);
#else
                fail("Auxiliar compilado sem o runtime NeMo-Speech.cpp");
#endif
            }
            auto data = frame(response);
            if (fwrite(data.constData(), 1, data.size(), stdout) != size_t(data.size()) || fflush(stdout))
                return 2;
            if (obj["type"] == "end")
                return 0;
        }
    } catch (const std::exception &e) {
        auto data = frame({{"type", "error"}, {"message", QString::fromUtf8(e.what())}});
        fwrite(data.constData(), 1, data.size(), stdout);
        fflush(stdout);
        return 1;
    }
}
