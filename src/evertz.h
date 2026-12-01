#pragma once
#include <QString>
#include <atomic>
#include <functional>
#include <memory>
class CaptionSink {
  public:
    virtual ~CaptionSink() = default;
    virtual void publish(const QString &confirmed) = 0;
    virtual bool disconnected() const = 0;
    virtual void clear() = 0;
    virtual void finish(bool drain) = 0;
};
using Notice = std::function<void(QString, int)>;
std::unique_ptr<CaptionSink> openEvertz(QString host, int port, int service, int rows, int ageMs,
                                        Notice notify, const std::atomic<bool> &cancelled);
