#pragma once
#include <QJsonObject>
#include <deque>
#include <optional>

// The adapter may correct a label only by final ID and source word index.
// Once take() releases a final there is no addressable history.
class PublicationQueue {
    struct Pending {
        QJsonObject result;
        qint64 expires;
    };
    std::deque<Pending> queue;

  public:
    bool push(QJsonObject result, qint64 now, int waitMs);
    void assign(qint64 finalId, int wordIndex, int speaker, qint64 now);
    std::optional<QJsonObject> take(qint64 now, bool finish);
    void clear() {
        queue.clear();
    }
};
