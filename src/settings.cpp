#include "settings.h"
#include "protocol.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QMutex>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>

namespace {
constexpr auto asrHash = "3fc991d3badad7277c11030a7519832cddaf2057aafed6d4b25147e953a070b1";
constexpr auto diarHash = "08456d9e22cd9a323c0364d98375f3746d6e68507ebb705cd46438c534c7a3a1";
const QMap<QString, QByteArray> grammarHashes = {
    {"tokenize_and_classify.far", "b2b1b5c141be29c489d4a2a5ec5d9adcec67954c9f7b4ea6e6e2e82ddaee9c47"},
    {"verbalize.far", "934af7f3994e46074801f5144649f5a6be271fa20db633e733b04b4c46b6bb35"}};
void checkFile(const QString &path, const QByteArray &expected) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        fail("Arquivo indisponível: " + path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file) || hash.result().toHex() != expected)
        fail("SHA-256 incompatível: " + path);
}
QString settingsPath(const QString &name = "preferencias-pt-pt.json") {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/" + name;
}
} // namespace
QString dataDir() {
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
}
QJsonObject loadSettings() {
    QFile file(settingsPath());
    const bool firstRun = !file.exists();
    if (firstRun)
        file.setFileName(settingsPath("preferencias.json"));
    if (!file.exists())
        return {};
    if (!file.open(QIODevice::ReadOnly) || file.size() > 128 * 1024)
        fail("Preferências ilegíveis");
    auto json = QJsonDocument::fromJson(file.readAll());
    if (!json.isObject())
        fail("JSON de preferências inválido");
    auto cfg = json.object();
    if (cfg["schema"].toInt() == 0) {
        if (cfg.contains("modelPath"))
            cfg["asr"] = cfg.take("modelPath");
        cfg["schema"] = 1;
    }
    if (cfg["schema"] != 1)
        fail("Esquema de preferências incompatível");
    if (firstRun)
        cfg["language"] = "pt-PT";
    return cfg;
}
void saveSettings(QJsonObject cfg) {
    cfg["schema"] = 1;
    auto path = settingsPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    auto bytes = QJsonDocument(cfg).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        fail("Falha ao salvar preferências");
}
void verifyAssets(QJsonObject &cfg) {
    checkFile(cfg["asr"].toString(), asrHash);
    if (!cfg["diar"].toString().isEmpty())
        checkFile(cfg["diar"].toString(), diarHash);
    auto dir = cfg["grammar"].toString();
    if (dir.isEmpty())
        return;
    try {
        for (auto i = grammarHashes.begin(); i != grammarHashes.end(); ++i)
            checkFile(QDir(dir).filePath(i.key()), i.value());
        for (auto name : {"pre_process.far", "post_process.far"})
            if (QFileInfo::exists(QDir(dir).filePath(name)))
                fail("Gramática adicional sem validação");
    } catch (const std::exception &e) {
        cfg["grammar"] = "";
        cfg["grammarWarning"] = QString::fromUtf8(e.what());
    }
}
QJsonObject importAssets(const QString &directory) {
    QString root = dataDir() + "/modelos";
    if (!QDir().mkpath(root))
        fail("Falha ao criar diretório de modelos");
    QTemporaryDir stage(root + "/.import-XXXXXX");
    if (!stage.isValid())
        fail("Falha ao preparar importação");
    QDir src(directory), dst(stage.path());
    QJsonObject cfg;
    auto copy = [&](const QString &name) {
        if (!QFile::copy(src.filePath(name), dst.filePath(name)))
            fail("Falha ao importar " + name);
    };
    copy("asr.gguf");
    cfg["asr"] = dst.filePath("asr.gguf");
    if (src.exists("diar.gguf")) {
        copy("diar.gguf");
        cfg["diar"] = dst.filePath("diar.gguf");
    }
    if (src.exists("pt")) {
        dst.mkdir("pt");
        for (auto &name : grammarHashes.keys())
            copy("pt/" + name);
        cfg["grammar"] = dst.filePath("pt");
    }
    verifyAssets(cfg);
    if (cfg.contains("grammarWarning"))
        fail(cfg["grammarWarning"].toString());
    QString final = root + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!QDir().rename(stage.path(), final))
        fail("Falha ao concluir importação");
    stage.setAutoRemove(false);
    for (auto key : cfg.keys())
        cfg[key] = final + cfg[key].toString().mid(stage.path().size());
    return cfg;
}
void logStatus(const QString &message, int retention) {
    static QMutex mutex;
    QMutexLocker lock(&mutex);
    QDir dir(dataDir() + "/logs");
    if (!dir.mkpath("."))
        return;
    retention = qBound(1, retention, 30);
    QString path = dir.filePath("operacao.log");
    if (QFileInfo(path).size() >= 256 * 1024) {
        QFile::remove(path + "." + QString::number(retention));
        for (int i = retention - 1; i >= 1; --i)
            QFile::rename(path + "." + QString::number(i), path + "." + QString::number(i + 1));
        QFile::rename(path, path + ".1");
    }
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Append))
        file.write(
            (QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs) + " " + message + "\n").toUtf8());
}
