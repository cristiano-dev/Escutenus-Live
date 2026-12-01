#include "session.h"
#include "captions.h"
#include "protocol.h"
#include "publication.h"
#include "punctuation.h"
#include "settings.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QProcess>
#include <QThread>
#include <QtEndian>
#include <bit>
#include <deque>

namespace {
class Worker final : public SpeechEngine {
    QProcess child;
    SessionControls &control;

  public:
    explicit Worker(SessionControls &c) : control(c) {
        // The runtime can log transcripts to stderr. Keep operational logs metadata-only.
        child.setStandardErrorFile(QProcess::nullDevice());
        auto name = QDir(QCoreApplication::applicationDirPath()).filePath("escutenus-worker");
#ifdef _WIN32
        name += ".exe";
#endif
        child.start(name, QStringList());
        if (!child.waitForStarted(3000))
            fail("Falha ao iniciar auxiliar: " + child.errorString());
    }
    ~Worker() {
        child.closeWriteChannel();
        if (child.state() != QProcess::NotRunning && !child.waitForFinished(250)) {
            child.kill();
            child.waitForFinished(2000);
        }
    }
    QJsonObject request(const QJsonObject &message, int timeout) override {
        auto bytes = frame(message);
        if (child.write(bytes) != bytes.size())
            fail("Falha de escrita IPC");
        QElapsedTimer elapsed;
        elapsed.start();
        auto read = [&](int size) {
            QByteArray out;
            while (out.size() < size) {
                if (control.stop)
                    fail("Sessão interrompida");
                if (elapsed.elapsed() > timeout)
                    fail("Prazo do auxiliar excedido");
                if (child.bytesAvailable())
                    out += child.read(size - out.size());
                else if (child.state() == QProcess::NotRunning)
                    fail("Auxiliar encerrou antes de responder");
                else
                    child.waitForReadyRead(40);
            }
            return out;
        };
        auto reply = parsePayload(read(payloadLength(read(4).constData())));
        if (reply["type"] == "error")
            fail(reply["message"].toString());
        return reply;
    }
};
} // namespace
std::unique_ptr<SpeechEngine> startWorker(SessionControls &controls) {
    return std::make_unique<Worker>(controls);
}
void runSession(QJsonObject cfg, SessionControls &controls, const EventHandler &event) {
    auto engine = startWorker(controls);
    cfg["type"] = "open";
    verifyAssets(cfg);
    auto ready = engine->request(cfg, 120000);
    if (ready["type"] != "ready")
        fail("Estado incorreto do auxiliar");
    auto source = openAudio(cfg);
    if (cfg.contains("grammarWarning"))
        ready["warning"] = cfg["grammarWarning"];
    event(ready);
    processStream(cfg, controls, event, *source, *engine);
}
void processStream(const QJsonObject &cfg, SessionControls &controls, const EventHandler &event,
                   AudioSource &source, SpeechEngine &engine) {
    CaptionBuilder builder, onAir;
    std::unique_ptr<CaptionSink> sink;
    QElapsedTimer clock;
    clock.start();
    int wait = qBound(0, cfg["speakerWaitMs"].toInt(250), 2000);
    PublicationQueue pending;
    qint64 first = 0, sequence = 0, sentAfterMs = 0;
    qint64 outputGeneration = 0;
    int rate = 0;
    double processed = 0;
    auto notify = [&](QString text, int discarded = 0) {
        event({{"type", "notice"}, {"text", text}, {"discarded", discarded}});
    };
    const auto language = cfg["language"].toString("pt-BR");
    auto portuguese = [&](const QJsonObject &result) {
        const auto code = language == "auto" ? result["language"].toString() : language;
        return code.section('-', 0, 0).compare("pt", Qt::CaseInsensitive) == 0;
    };
    auto publish = [&](bool flush) {
        while (auto result = pending.take(clock.elapsed(), flush)) {
            auto obj = std::move(*result);
            auto text = builder.confirmed(obj, portuguese(obj));
            obj["caption"] = text;
            obj["eligible"] = bool(sink) && obj["eligible"].toBool() &&
                              obj["outputGeneration"].toInteger() == outputGeneration;
            event(obj);
            if (!text.isEmpty() && obj["eligible"].toBool())
                sink->publish(onAir.confirmed(obj, portuguese(obj)));
        }
    };
    auto results = [&](const QJsonObject &response) {
        if (response["type"] != "results" || !response["events"].isArray() ||
            response["firstNext"].toInteger(-1) != first)
            fail("Resposta IPC fora de sequência");
        for (auto v : response["events"].toArray()) {
            auto obj = v.toObject();
            if (obj["type"] == "speaker-update") {
                pending.assign(obj["finalId"].toInteger(-1), obj["wordIndex"].toInt(-1),
                               obj["speaker"].toInt(), clock.elapsed());
                continue;
            }
            processed = obj["processed"].toDouble();
            if (obj["type"] == "partial") {
                const auto text = obj["text"].toString();
                obj["caption"] = portuguese(obj) ? restorePortugueseCommas(text) : text;
                event(obj);
                continue;
            }
            if (obj["type"] != "final")
                fail("Resultado de fala desconhecido");
            auto words = obj["words"].toArray();
            // An utterance straddling activation may include old words; omit it on air.
            obj["outputGeneration"] = outputGeneration;
            obj["eligible"] =
                bool(sink) &&
                (sentAfterMs == 0 ||
                 (!words.isEmpty() && words.first().toObject()["start"].toInteger() >= sentAfterMs));
            if (pending.push(obj, clock.elapsed(), cfg["diar"].toString().isEmpty() ? 0 : wait))
                notify("Fila de publicação cheia: final antigo descartado", 1);
        }
        publish(false);
    };
    while (!controls.stop) {
        if (sink && sink->disconnected()) {
            sink.reset();
            controls.send = false;
            event({{"type", "disconnected"}});
        }
        if (controls.send && !sink) {
            ++outputGeneration;
            onAir = {};
            sentAfterMs = rate ? first * 1000 / rate : 0;
            sink =
                openEvertz(cfg["host"].toString("127.0.0.1"), cfg["port"].toInt(23), cfg["service"].toInt(1),
                           cfg["rows"].toInt(2), cfg["maxAgeMs"].toInt(10000), notify, controls.stop);
        }
        if (controls.clear.exchange(false)) {
            pending.clear();
            builder = {};
            onAir = {};
            sentAfterMs = rate ? first * 1000 / rate : 0;
            if (sink)
                sink->clear();
        }
        auto block = source.read();
        if (!block) {
            results(engine.request({{"type", "end"}}, 60000));
            publish(true);
            if (sink)
                sink->finish(!controls.stop);
            event({{"type", "done"}});
            return;
        }
        if (block->first != first || block->sequence != sequence++ || (rate && block->rate != rate))
            fail("Descontinuidade da fonte de áudio");
        rate = block->rate;
        QByteArray pcm(block->mono.size() * 4, Qt::Uninitialized);
        for (qsizetype i = 0; i < block->mono.size(); ++i)
            qToLittleEndian(std::bit_cast<quint32>(block->mono[i]), pcm.data() + i * 4);
        first += block->mono.size();
        auto decodeStart = clock.elapsed();
        auto response = engine.request({{"type", "audio"},
                                        {"first", block->first},
                                        {"seq", block->sequence},
                                        {"rate", rate},
                                        {"sourceFrame", block->sourceFrame},
                                        {"pcm", QString::fromLatin1(pcm.toBase64())}},
                                       30000);
        results(response);
        auto audioMs = first * 1000 / rate;
        const bool paced = cfg["realtime"].toBool() && cfg["source"].toString("wav") == "wav";
        auto inputDelay = paced ? qMax(0LL, clock.elapsed() - audioMs) : block->backlogMs;
        if (cfg["source"].toString("wav") != "wav")
            inputDelay += clock.elapsed() - decodeStart;
        event({{"type", "level"},
               {"peak", block->peak()},
               {"sourceFrame", block->sourceFrame},
               {"rate", rate},
               {"seq", block->sequence},
               {"lagMs", qMax(0LL, audioMs - qRound64(processed * 1000) + inputDelay)}});
        if (paced)
            while (!controls.stop && clock.elapsed() + 5 < first * 1000 / rate)
                QThread::msleep(5);
    }
    notify("Sessão interrompida; estados de fala e saída encerrados");
}
