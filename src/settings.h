#pragma once
#include <QJsonObject>

QString dataDir();
QJsonObject loadSettings();
void saveSettings(QJsonObject config);
void verifyAssets(QJsonObject &config);
QJsonObject importAssets(const QString &directory);
void logStatus(const QString &message, int retention);
