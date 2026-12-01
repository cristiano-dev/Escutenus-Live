#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <stdexcept>

inline void fail(const QString &reason) {
    throw std::runtime_error(reason.toStdString());
}
constexpr quint32 frameLimit = 1024 * 1024;
QByteArray frame(QJsonObject object);
QJsonObject parsePayload(const QByteArray &data);
quint32 payloadLength(const char *prefix);
