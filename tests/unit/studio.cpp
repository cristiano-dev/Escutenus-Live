#include "audio.h"
#include "captions.h"
#include "protocol.h"
#include "punctuation.h"
#include "publication.h"
#include "session.h"
#include <QtTest>

class BlockSource final : public AudioSource {
  public:
    QList<AudioBlock> blocks;
    std::optional<AudioBlock> read() override {
        if (blocks.isEmpty())
            return std::nullopt;
        return blocks.takeFirst();
    }
};

class CountingEngine final : public SpeechEngine {
  public:
    int blocks = 0;
    int ends = 0;
    QJsonObject request(const QJsonObject &message, int) override {
        if (message["type"] == "audio")
            ++blocks;
        else if (message["type"] == "end")
            ++ends;
        return {{"type", "results"}, {"firstNext", blocks}, {"events", QJsonArray{}}};
    }
};

class Studio : public QObject {
    Q_OBJECT
  private slots:
    void descontinuidade_data() {
        QTest::addColumn<int>("sequence");
        QTest::addColumn<int>("first");
        QTest::addColumn<int>("rate");
        QTest::newRow("bloco-perdido") << 2 << 1 << 16000;
        QTest::newRow("amostra-repetida") << 1 << 0 << 16000;
        QTest::newRow("mudanca-de-formato") << 1 << 1 << 48000;
    }
    void descontinuidade() {
        QFETCH(int, sequence);
        QFETCH(int, first);
        QFETCH(int, rate);
        BlockSource source;
        source.blocks = {{{0.f}, 16000, 0, 0, 0}, {{0.f}, rate, sequence, first, first}};
        SessionControls controls;
        CountingEngine engine;
        QStringList events;
        auto record = [&](QJsonObject e) { events << e["type"].toString(); };
        QVERIFY_EXCEPTION_THROWN(processStream({}, controls, record, source, engine), std::runtime_error);
        QCOMPARE(engine.blocks, 1);
        QCOMPARE(engine.ends, 0);
        QCOMPARE(events, QStringList{"level"});

        // Restart with a fresh inference engine and a different input clock.
        source.blocks = {{{0.f}, 44100, 0, 0, 200}};
        CountingEngine restarted;
        events.clear();
        processStream({}, controls, record, source, restarted);
        QCOMPARE(restarted.blocks, 1);
        QCOMPARE(restarted.ends, 1);
        QCOMPARE(events, (QStringList{"level", "done"}));
    }
    void protocolo() {
        auto bytes = frame({{"type", "open"}});
        QCOMPARE(payloadLength(bytes.data()), quint32(bytes.size() - 4));
        QCOMPARE(parsePayload(bytes.mid(4))["type"].toString(), QString("open"));
        QVERIFY_EXCEPTION_THROWN(parsePayload("{}"), std::runtime_error);
        QVERIFY_EXCEPTION_THROWN(payloadLength("\xff\xff\xff\xff"), std::runtime_error);
    }
    void publicacao() {
        PublicationQueue queue;
        QJsonArray words{QJsonObject{{"text", "já"}, {"speaker", 1}},
                         QJsonObject{{"text", "foi"}, {"speaker", 0}}};
        QJsonObject item{{"type", "final"}, {"finalId", 5}, {"words", words}};
        QVERIFY(!queue.push(item, 10, 100));
        QVERIFY(!queue.take(30, false));
        queue.assign(5, 1, 8, 50);
        auto sent = queue.take(50, false).value();
        QCOMPARE(sent["display"].toArray()[1].toObject()["speaker"].toInt(), 8);
        queue.assign(5, 1, 2, 55);
        QVERIFY(!queue.take(55, false));
        queue.push(item, 0, 10);
        queue.assign(5, 1, 7, 11);
        QCOMPARE(queue.take(11, false)->value("display").toArray()[1].toObject()["speaker"].toInt(), 0);
        for (int i = 0; i < 33; ++i) {
            item["finalId"] = i;
            QCOMPARE(queue.push(item, 0, 100), i == 32);
        }
        QCOMPARE(queue.take(0, true)->value("finalId").toInt(), 1);
        queue.clear();
        QVERIFY(!queue.take(1000, true));
    }
    void vetores608() {
        Encoder608 encoder;
        QCOMPARE(encoder.start().toHex(), "142c14251460");
        QCOMPARE(encoder.encode("ação").toHex(), "617b610013216f00");
        QCOMPARE(encoder.clear().toHex(), "142c");
        QCOMPARE(encoder.encode("áéíóúç").toHex(), "2a5c5e5f607b");
        Encoder608 second(2, 4);
        QCOMPARE(second.start().toHex(), "1c2c1c271c60");
        encoder.clear();
        encoder.encode(QString(32, 'x'));
        QVERIFY(encoder.encode("fim").startsWith(QByteArray::fromHex("142d1460")));
    }
    void virgulas_data() {
        QTest::addColumn<QString>("spoken");
        QTest::addColumn<QString>("expected");
        QTest::newRow("saudacao") << "Oi meu amigo seja bem vinda minha amiga"
                                  << "Oi, meu amigo, seja bem vinda, minha amiga";
        QTest::newRow("conjuncao") << "Eu queria ir mas estava tarde" << "Eu queria ir, mas estava tarde";
        QTest::newRow("nativo") << "Eu queria ir, mas estava tarde." << "Eu queria ir, mas estava tarde.";
        QTest::newRow("decimal") << "Custou R$ 12,50 hoje." << "Custou R$ 12,50 hoje.";
        QTest::newRow("sujeito") << "Meu amigo chegou cedo" << "Meu amigo chegou cedo";
    }
    void virgulas() {
        QFETCH(QString, spoken);
        QFETCH(QString, expected);
        QCOMPARE(restorePortugueseCommas(spoken), expected);
        QCOMPARE(restorePortugueseCommas(expected), expected);
    }
    void falantes() {
        CaptionBuilder builder;
        QJsonArray words;
        for (int id : {1, 0, 8, 1})
            words.append(QJsonObject{{"text", "olá"}, {"speaker", id}, {"start", 80}, {"end", 80}});
        QJsonObject e{{"type", "partial"}, {"display", words}};
        QVERIFY(builder.confirmed(e).isEmpty());
        e["type"] = "final";
        QCOMPARE(builder.confirmed(e), ">> L1 olá olá >> L8 olá >> L1 olá");
        QCOMPARE(builder.confirmed(e), "olá olá >> L8 olá >> L1 olá");
    }
};
QTEST_APPLESS_MAIN(Studio)
#include "studio.moc"
