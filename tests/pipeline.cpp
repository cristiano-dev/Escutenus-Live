#include "protocol.h"
#include "session.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QtEndian>
#include <bit>
#include <cstdio>

// Drives the actual session, WAV reader, publication and TCP sink with an
// independent, deterministic inference engine. Exclusive to BUILD_TESTING.
class ReferenceEngine final : public SpeechEngine {
    int count = 0;
    qint64 next = 0;

  public:
    QJsonObject request(const QJsonObject &obj, int) override {
        QJsonArray events;
        if (obj["type"] == "audio") {
            if (obj["seq"].toInteger() != count || obj["first"].toInteger() != next)
                fail("Sequência de teste inválida");
            auto pcm = QByteArray::fromBase64(obj["pcm"].toString().toLatin1());
            next += pcm.size() / 4;
            if (count == 0 && std::bit_cast<float>(qFromLittleEndian<quint32>(pcm.constData())) != 0.5f)
                fail("Conversão do canal WAV incorreta");
            events.append(QJsonObject{{"type", "partial"}, {"text", count++ ? "Olá, pessoal" : "Olá pessoal"}});
        } else {
            if (qEnvironmentVariableIsSet("ESC_TEST_BURST")) {
                for (int i = 1; i <= 24; ++i)
                    events.append(QJsonObject{{"type", "final"}, {"text", QString("linha%1").arg(i)}});
            }
            QJsonArray words;
            for (auto pair : {qMakePair(1, "Oi,"), qMakePair(1, "pessoal"), qMakePair(2, "ação"), qMakePair(2, "já.")})
                words.append(
                    QJsonObject{{"speaker", pair.first}, {"text", pair.second}, {"start", 80}, {"end", 80}});
            events.append(
                QJsonObject{{"type", "final"}, {"words", words}, {"display", words}, {"text", "Oi, pessoal ação já."}});
        }
        return {{"type", "results"}, {"events", events}, {"firstNext", next}};
    }
};
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    auto args = app.arguments();
    try {
        QJsonObject config{{"source", "wav"},  {"wav", args.at(1)},          {"channel", 2},
                           {"maxAgeMs", 2500}, {"port", args.at(2).toInt()}, {"blockMs", args.at(3).toInt()}};
        SessionControls controls;
        controls.send = args.at(2).toInt() > 0;
        auto source = openAudio(config);
        ReferenceEngine engine;
        processStream(
            config, controls,
            [](QJsonObject object) {
                puts(QJsonDocument(object).toJson(QJsonDocument::Compact).constData());
            },
            *source, engine);
        return 0;
    } catch (const std::exception &e) {
        fputs(e.what(), stderr);
        return 1;
    }
}
