#include "protocol.h"
#include <QJsonDocument>
#include <QtEndian>

QByteArray frame(QJsonObject object) {
    object["version"] = 1;
    const auto data = QJsonDocument(object).toJson(QJsonDocument::Compact);
    if (data.size() > frameLimit)
        fail("Resposta excede o limite do protocolo");
    QByteArray out(4, Qt::Uninitialized);
    qToBigEndian(quint32(data.size()), out.data());
    return out + data;
}
quint32 payloadLength(const char *prefix) {
    const auto length = qFromBigEndian<quint32>(prefix);
    if (!length || length > frameLimit)
        fail("Comprimento de quadro inválido");
    return length;
}
QJsonObject parsePayload(const QByteArray &data) {
    auto obj = QJsonDocument::fromJson(data).object();
    if (obj.value("version") != 1)
        fail("Versão de protocolo incompatível");
    return obj;
}
