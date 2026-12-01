#pragma once
#include <QJsonArray>
#include <QStringList>
#include <memory>

class TextNormalizer {
  public:
    virtual ~TextNormalizer() = default;
    virtual QJsonArray apply(const QJsonArray &words) const = 0;
    virtual QStringList classes() const = 0;
};
std::unique_ptr<TextNormalizer> openNormalizer(const QString &dir);
