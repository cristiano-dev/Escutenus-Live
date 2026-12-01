#include "identity.h"
#include "protocol.h"
#include "session.h"
#include "settings.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <cstdio>
#include <mutex>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("Escutenus Live");
    auto args = app.arguments();
    if (args.size() < 2 || args.contains("--help")) {
        std::puts(
            "escutenus-run CONFIG.json [--send | --verify | --probe-audio] ou escutenus-run --devices | "
            "--import DIRETORIO\nEventos JSONL locais contêm texto transcrito. Envio desligado por padrão.");
        return args.size() < 2 ? 2 : 0;
    }
    std::mutex output;
    auto emitEvent = [&](QJsonObject obj) {
        std::lock_guard guard(output);
        auto bytes = QJsonDocument(obj).toJson(QJsonDocument::Compact);
        fwrite(bytes.data(), 1, bytes.size(), stdout);
        fputc('\n', stdout);
        fflush(stdout);
    };
    try {
        if (args[1] == "--import" && args.size() == 3) {
            emitEvent(importAssets(args[2]));
            return 0;
        }
        if (args[1] == "--devices") {
            QStringList errors;
            QJsonArray entries;
            for (const auto &d : devices(errors))
                entries.append(QJsonObject{
                    {"source", d.kind}, {"device", d.id}, {"name", d.name}, {"channels", d.channels}});
            emitEvent({{"type", "devices"},
                       {"entries", entries},
                       {"warnings", QJsonArray::fromStringList(errors)}});
            return 0;
        }
        QFile file(args[1]);
        if (!file.open(QIODevice::ReadOnly) || file.size() > 128 * 1024)
            fail("Configuração inacessível");
        auto cfg = QJsonDocument::fromJson(file.readAll());
        if (!cfg.isObject())
            fail("JSON de configuração inválido");
        emitEvent({{"type", "build"}, {"version", LIVE_VERSION}, {"commit", LIVE_COMMIT}});
        SessionControls controls;
        controls.send = args.contains("--send");
        auto config = cfg.object();
        if (args.contains("--probe-audio")) {
            auto src = openAudio(config);
            qint64 samples = 0, blocks = 0;
            int rate = 0;
            float peak = 0;
            while (auto block = src->read()) {
                if (block->first != samples || block->sequence != blocks)
                    fail("Descontinuidade durante o teste");
                rate = block->rate;
                samples += block->mono.size();
                ++blocks;
                peak = std::max(peak, block->peak());
                if (samples >= 3LL * rate)
                    break;
            }
            emitEvent({{"type", "probe-audio"},
                       {"source", config["source"]},
                       {"samples", samples},
                       {"rate", rate},
                       {"blocks", blocks},
                       {"peak", peak}});
        } else if (args.contains("--verify")) {
            verifyAssets(config);
            config["type"] = "open";
            auto engine = startWorker(controls);
            auto state = engine->request(config, 120000);
            if (config.contains("grammarWarning"))
                state["warning"] = config["grammarWarning"];
            emitEvent(state);
        } else
            runSession(config, controls, emitEvent);
        return 0;
    } catch (const std::exception &e) {
        emitEvent({{"type", "error"}, {"text", QString::fromUtf8(e.what())}});
        return 1;
    }
}
