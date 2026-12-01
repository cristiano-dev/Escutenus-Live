#include "publication.h"
#include <QJsonArray>

namespace {
bool waiting(const QJsonArray &words) {
    for (auto w : words)
        if (!w.toObject()["speaker"].toInt())
            return true;
    return false;
}
} // namespace
bool PublicationQueue::push(QJsonObject result, qint64 now, int waitMs) {
    const bool dropped = queue.size() >= 32;
    if (dropped)
        queue.pop_front();
    const auto words = result["words"].toArray();
    if (waitMs > 0 && waiting(words)) {
        // A later native tag could split a normalized expression. Keep the exact
        // source tokens available while any label is outstanding.
        result["display"] = words;
    } else
        waitMs = 0;
    queue.push_back({std::move(result), now + waitMs});
    return dropped;
}
void PublicationQueue::assign(qint64 id, int index, int speaker, qint64 now) {
    if (id < 0 || index < 0 || speaker < 1 || speaker > 8)
        return;
    for (auto &entry : queue) {
        if (entry.result["finalId"].toInteger(-1) != id || entry.expires <= now)
            continue;
        auto words = entry.result["words"].toArray();
        if (index >= words.size())
            return;
        auto word = words[index].toObject();
        if (word["speaker"].toInt())
            return;
        word["speaker"] = speaker;
        words[index] = word;
        entry.result["words"] = words;
        entry.result["display"] = words;
        if (!waiting(words))
            entry.expires = now;
        return;
    }
}
std::optional<QJsonObject> PublicationQueue::take(qint64 now, bool finish) {
    if (queue.empty() || (!finish && queue.front().expires > now))
        return {};
    auto result = std::move(queue.front().result);
    queue.pop_front();
    return result;
}
