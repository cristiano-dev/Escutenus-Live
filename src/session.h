#pragma once
#include "audio.h"
#include "evertz.h"
#include <QJsonArray>
#include <atomic>
#include <functional>

struct SessionControls {
    std::atomic<bool> stop{false}, send{false}, clear{false};
};
using EventHandler = std::function<void(QJsonObject)>;
class SpeechEngine {
  public:
    virtual ~SpeechEngine() = default;
    virtual QJsonObject request(const QJsonObject &message, int deadlineMs) = 0;
};
std::unique_ptr<SpeechEngine> startWorker(SessionControls &controls);
void runSession(QJsonObject config, SessionControls &controls, const EventHandler &event);
void processStream(const QJsonObject &config, SessionControls &controls, const EventHandler &event,
                   AudioSource &source, SpeechEngine &engine);
