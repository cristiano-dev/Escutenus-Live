#include "audio.h"
#include "captions.h"
#include "protocol.h"
#include "publication.h"
#include <QtTest>

class Studio : public QObject {
    Q_OBJECT
  private slots:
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
