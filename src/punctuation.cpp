#include "punctuation.h"
#include "protocol.h"
#include <QFile>
#include <QHash>
#include <QRegularExpression>

namespace {
const QHash<QString, int> &commaWeights() {
    static const auto weights = [] {
        QFile file(":/punctuation/pt-comma.tsv");
        if (!file.open(QIODevice::ReadOnly))
            fail("Modelo de vírgulas ausente no executável");
        QHash<QString, int> result;
        while (!file.atEnd()) {
            const auto line = file.readLine();
            const auto tab = line.indexOf('\t');
            result.insert(QString::fromUtf8(line.first(tab)), line.mid(tab + 1).toInt());
        }
        return result;
    }();
    return weights;
}

struct Word {
    QString lower;
    qsizetype start, end;
};

bool predictsComma(const QString &before, const QString &left, const QString &right, const QString &after) {
    const auto &w = commaWeights();
    // Integer log-odds, in hundredths. Keys match tools/train_commas.py.
    const int score = w.value("bias") + w.value("A:" + before) + w.value("L:" + left) +
                      w.value("R:" + right) + w.value("B:" + after) + w.value("l:" + left.right(3)) +
                      w.value("r:" + right.right(3)) + w.value("LR:" + left + "/" + right) +
                      w.value("AL:" + before + "/" + left) + w.value("RB:" + right + "/" + after);
    return score >= 40;
}
} // namespace

QString restorePortugueseCommas(const QString &text) {
    // Vocatives in spoken greetings are uncommon in the newspaper training data.
    static const QRegularExpression greeting(
        R"(\b(oi|olá|bom dia|boa tarde|boa noite|bem[- ]vind[oa]s?)(?=\s+(?:(?:meu|minha)\s+amig[oa]|pessoal|gente|amig[oa]s?)\b))",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression address(
        R"(\b((?:oi|olá|bom dia|boa tarde|boa noite),\s+(?:(?:meu|minha)\s+amig[oa]|pessoal|gente|amig[oa]s?))(?=\s+(?:sejam?|como|tudo)\b))",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    QString input = text;
    input.replace(greeting, "\\1,");
    input.replace(address, "\\1,");

    static const QRegularExpression token(
        R"(\d+(?:[.,]\d+)+|[\p{L}\p{N}]+(?:[-’'][\p{L}\p{N}]+)*|[^\s])",
        QRegularExpression::UseUnicodePropertiesOption);
    QList<Word> words;
    QList<qsizetype> insertions;
    const auto finish = [&] {
        for (qsizetype i = 1; i < words.size(); ++i) {
            const auto &left = words[i - 1];
            const auto &right = words[i].lower;
            if (!QStringView(input).sliced(left.end, words[i].start - left.end).trimmed().isEmpty() ||
                !left.lower.back().isLetter() || !right.front().isLetter())
                continue;
            if (predictsComma(i > 1 ? words[i - 2].lower : QString(), left.lower, right,
                              i + 1 < words.size() ? words[i + 1].lower : QString()))
                insertions << left.end;
        }
        words.clear();
    };
    auto matches = token.globalMatch(input);
    while (matches.hasNext()) {
        const auto match = matches.next();
        auto value = match.captured();
        if (value.front().isLetterOrNumber())
            words.append({value.toLower(), match.capturedStart(), match.capturedEnd()});
        else if (value != ",")
            finish();
    }
    finish();
    for (auto it = insertions.crbegin(); it != insertions.crend(); ++it)
        input.insert(*it, ',');
    return input;
}
