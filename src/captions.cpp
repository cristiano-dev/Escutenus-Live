#include "captions.h"
#include "protocol.h"
#include "punctuation.h"

QString CaptionBuilder::confirmed(const QJsonObject &event, bool portuguese) {
    if (event["type"] != "final")
        return {};
    auto words = event["display"].toArray();
    const auto format = [portuguese](const QString &s) { return portuguese ? restorePortugueseCommas(s) : s; };
    if (words.isEmpty())
        return format(event["text"].toString().trimmed());
    QStringList text;
    QStringList turn;
    auto finishTurn = [&] {
        if (!turn.isEmpty())
            text << format(turn.join(' '));
        turn.clear();
    };
    for (const auto &word : words) {
        auto w = word.toObject();
        auto who = w["speaker"].toInt();
        if (who > 0 && who != previous) {
            finishTurn();
            text << QString(">> L%1").arg(who);
        }
        if (who > 0)
            previous = who;
        turn << w["text"].toString();
    }
    finishTurn();
    return text.join(' ').trimmed();
}
Encoder608::Encoder608(int channel, int rows) : service(channel), height(rows) {
    if (channel < 1 || channel > 4 || rows < 2 || rows > 4)
        fail("Configuração CEA-608 inválida");
}
QByteArray Encoder608::pair(int a, int b) const {
    const char bytes[] = {char(a | (service % 2 == 0 ? 8 : 0)), char(b)};
    return QByteArray(bytes, 2);
}
QByteArray Encoder608::control(int cmd) const {
    return pair(service > 2 ? 0x15 : 0x14, cmd);
}
QByteArray Encoder608::clear() {
    column = 0;
    return control(0x2c);
}
QByteArray Encoder608::start() {
    return clear() + control(0x23 + height) + pair(0x14, 0x60);
}
QByteArray Encoder608::glyph(QChar c, QByteArray &pending) const {
    const QString specials = QStringLiteral("®°½¿™¢£♪à èâêîôû");
    const QString ext1 = QStringLiteral("ÁÉÓÚÜü‘¡*’━©℠•“”ÀÂÇÈÊËëÎÏïÔÙùÛ«»");
    const QString ext2 = QStringLiteral("ÃãÍÌìÒòÕõ{}\\^_|∼ÄäÖöß¥¤┃ÅåØø┏┓┗┛");
    static const QByteArray basicCodes = QByteArray::fromHex("2a5c5e5f607b7c7d7e7f");
    const auto basic = QStringLiteral("áéíóúç÷Ññ█").indexOf(c);
    if (basic >= 0) {
        pending += basicCodes[basic];
        return {};
    }
    const auto sp = specials.indexOf(c), a = ext1.indexOf(c), b = ext2.indexOf(c);
    if (sp < 0 && a < 0 && b < 0) {
        pending += c.unicode() >= 32 && c.unicode() <= 126 && !basicCodes.contains(c.toLatin1())
                       ? c.toLatin1()
                       : '?';
        return {};
    }
    if (sp < 0) {
        auto base = QString(c).normalized(QString::NormalizationForm_D).front().toLatin1();
        pending += (base >= 32 && base <= 126 && !basicCodes.contains(base)) ? base : '?';
    }
    if (pending.size() % 2)
        pending += '\0';
    QByteArray output = std::move(pending);
    pending.clear();
    return output + (sp >= 0 ? pair(0x11, 0x30 + sp) : a >= 0 ? pair(0x12, 0x20 + a) : pair(0x13, 0x20 + b));
}
QByteArray Encoder608::encode(const QString &text) {
    QByteArray output, pending;
    auto flush = [&] {
        if (pending.size() % 2)
            pending += '\0';
        output += pending;
        pending.clear();
    };
    auto newline = [&] {
        flush();
        output += control(0x2d) + pair(0x14, 0x60);
        column = 0;
    };
    for (const auto &word :
         text.normalized(QString::NormalizationForm_C).simplified().split(' ', Qt::SkipEmptyParts)) {
        if (column && column + 1 + word.size() > 32)
            newline();
        if (column) {
            pending += ' ';
            ++column;
        }
        for (auto ch : word) {
            if (column == 32)
                newline();
            output += glyph(ch, pending);
            ++column;
        }
    }
    flush();
    return output;
}
