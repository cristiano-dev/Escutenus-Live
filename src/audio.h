#pragma once
#include <QJsonObject>
#include <QList>
#include <QVector>
#include <memory>
#include <optional>

struct Device {
    QString kind, id, name;
    int channels;
};
struct AudioBlock {
    QVector<float> mono;
    int rate;
    qint64 sequence, first, sourceFrame;
    qint64 backlogMs = 0;
    float peak() const;
};
class AudioSource {
  public:
    virtual ~AudioSource() = default;
    virtual std::optional<AudioBlock> read() = 0;
};
QList<Device> devices(QStringList &errors);
std::unique_ptr<AudioSource> openAudio(const QJsonObject &config);
QList<Device> portDevices();
std::unique_ptr<AudioSource> openPort(const QString &id, int channel);
QList<Device> deckDevices();
std::unique_ptr<AudioSource> openDeck(const QString &id, int channel);
