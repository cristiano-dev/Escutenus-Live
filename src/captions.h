#pragma once
#include <QByteArray>
#include <QJsonArray>
#include <QString>
class CaptionBuilder {
    int previous = 0;

  public:
    QString confirmed(const QJsonObject &result, bool portuguese = true);
};
class Encoder608 {
    int service, height, column = 0;
    QByteArray pair(int first, int second) const;
    QByteArray control(int command) const;
    QByteArray glyph(QChar character, QByteArray &pending) const;

  public:
    explicit Encoder608(int service = 1, int rows = 2);
    QByteArray start();
    QByteArray clear();
    QByteArray encode(const QString &text);
};
