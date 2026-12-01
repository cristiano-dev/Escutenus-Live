#include "normalize.h"
#include "protocol.h"
#include <QRegularExpression>
#ifdef HAS_ITN
#include "fst_normalizer.h"

namespace {
struct Case {
    QString name, spoken, expected;
    QRegularExpression written;
};
const QList<Case> probes = {
    {"cardinais", "vinte e cinco", "25", QRegularExpression(R"(^[0-9]+$)")},
    {"ordinais", "vigésimo primeiro", "21º", QRegularExpression(R"(^[0-9]+[ºª]$)")},
    {"horários", "às oito horas", "às 8:00",
     QRegularExpression(R"(^(?:às? )?[0-9]{1,2}:[0-9]{2}(?: da (?:manhã|tarde|noite))?$)")},
    {"datas", "vinte e cinco de novembro de dois mil e vinte e seis", "25 de novembro de 2026",
     QRegularExpression(
         R"(^[0-9]{1,2} de (?:janeiro|fevereiro|março|abril|maio|junho|julho|agosto|setembro|outubro|novembro|dezembro)(?: de [0-9]{4})?$)")},
    {"reais", "vinte e cinco reais", "R$ 25,00", QRegularExpression(R"(^R\$ ?[0-9.,]+$)")},
    {"porcentagens", "dez por cento", "10%", QRegularExpression(R"(^[0-9.,]+ ?%$)")},
    {"medidas", "três quilômetros", "3 km", QRegularExpression(R"(^[0-9.,]+ (km|kg|m|cm|mm|g|ml|l)$)")}};
class Sparrowhawk final : public TextNormalizer {
    nemo_speech::text_normalization::FstNormalizer engine;
    QList<Case> passed;
    static QString format(QString value) {
        static const QRegularExpression reais(R"(^R\$\s*([0-9]+)(?:[,.]([0-9]{2}))?$)");
        const auto match = reais.match(value);
        if (match.hasMatch())
            return "R$ " + match.captured(1) + "," + (match.captured(2).isEmpty() ? "00" : match.captured(2));
        value.replace(QRegularExpression(R"((\d)\s+%)"), "\\1%");
        return value;
    }

  public:
    explicit Sparrowhawk(const QString &dir) : engine(dir.toStdString()) {
        for (const auto &probe : probes) {
            auto written = QString::fromStdString(engine.normalize(probe.spoken.toStdString()));
            if (format(written) == probe.expected)
                passed.append(probe);
        }
    }
    QStringList classes() const override {
        QStringList names;
        for (const auto &probe : passed)
            names << probe.name;
        return names;
    }
    QJsonArray apply(const QJsonArray &words) const override {
        // Commit only a complete grammar token with an exact source span.
        // Punctuation stays on the original word unless it is an outer suffix.
        QJsonArray out;
        for (int begin = 0; begin < words.size();) {
            int end = begin;
            const int who = words.at(begin).toObject()["speaker"].toInt();
            QStringList raw;
            while (end < words.size() && words.at(end).toObject()["speaker"].toInt() == who) {
                auto word = words.at(end++).toObject()["text"].toString();
                raw << word;
                if (!word.isEmpty() && word.back().isPunct())
                    break;
            }
            QString suffix;
            while (!raw.last().isEmpty() && raw.last().back().isPunct()) {
                suffix.prepend(raw.last().back());
                raw.last().chop(1);
            }
            // A boundary in the middle of a numeric phrase has no safe standalone reading.
            const auto tail = raw.last().toCaseFolded();
            const bool openPhrase = QStringList{"e", "de", "por", "às", "das"}.contains(tail);
            const bool voiceBoundary =
                (begin > 0 && words.at(begin - 1).toObject()["speaker"].toInt() != who) ||
                (end < words.size() && words.at(end).toObject()["speaker"].toInt() != who);
            if (openPhrase || voiceBoundary) {
                for (int i = begin; i < end; ++i)
                    out.append(words.at(i));
                begin = end;
                continue;
            }
            const auto spoken = raw.join(' ');
            std::string links;
            engine.normalize(spoken.toStdString(), &links);
            QMap<int, QStringList> outputs;
            QList<QPair<int, QString>> tokens;
            for (const auto &line : QString::fromStdString(links).split('\n')) {
                auto fields = line.split('\t');
                if (fields.size() >= 4 && fields[0] == "Word:")
                    outputs[fields[3].toInt()] << fields[2];
                if (fields.size() >= 3 && fields[0] == "Token:")
                    tokens.append({fields[1].toInt(), fields[2]});
            }
            QJsonArray projected;
            int cursor = begin;
            for (const auto &[id, original] : tokens) {
                auto pieces = original.split(' ', Qt::SkipEmptyParts);
                if (pieces.isEmpty() || pieces != raw.mid(cursor - begin, pieces.size()))
                    break;
                auto written = format(outputs.value(id).join(' '));
                bool accepted = false;
                for (const auto &c : passed)
                    accepted |= c.written.match(written).hasMatch();
                auto next = cursor + pieces.size();
                if (accepted && written != original) {
                    auto element = words.at(cursor).toObject();
                    element["text"] = written + (next == end ? suffix : QString());
                    element["end"] = words.at(next - 1).toObject()["end"];
                    element["sourceFirst"] = cursor;
                    element["sourceLast"] = int(next - 1);
                    projected.append(element);
                } else {
                    for (int i = cursor; i < next; ++i)
                        projected.append(words.at(i));
                }
                cursor = next;
            }
            if (cursor == end)
                for (const auto &w : projected)
                    out.append(w);
            else
                for (int i = begin; i < end; ++i)
                    out.append(words.at(i));
            begin = end;
        }
        return out;
    }
};
} // namespace
#endif
std::unique_ptr<TextNormalizer> openNormalizer(const QString &dir) {
#ifdef HAS_ITN
    if (!dir.isEmpty())
        return std::make_unique<Sparrowhawk>(dir);
#else
    Q_UNUSED(dir);
#endif
    return {};
}
