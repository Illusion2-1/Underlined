#include "glossaryfile.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

namespace GlossaryFile {
namespace {
constexpr int maxBytes = 16 * 1024 * 1024;
constexpr auto format = "underlined.glossary";
constexpr int version = 2;

bool isDocument(const QUrl &url)
{
#ifdef Q_OS_ANDROID
    return url.scheme() == "content" && !url.host().isEmpty();
#else
    Q_UNUSED(url)
    return false;
#endif
}
}

tl::expected<Contents, QString> read(const QUrl &url)
{
    const bool document = isDocument(url);
    QFile file(document ? url.toString(QUrl::FullyEncoded) : url.toLocalFile());
    if ((!document && (!url.isLocalFile() || !QFileInfo(file).isFile())) || !file.open(QIODevice::ReadOnly))
        return tl::make_unexpected(qtTrId("glossary.readError"));
    const auto bytes = file.read(maxBytes + 1);
    if (file.error() != QFileDevice::NoError)
        return tl::make_unexpected(qtTrId("glossary.readError"));
    if (bytes.size() > maxBytes)
        return tl::make_unexpected(qtTrId("glossary.tooLarge"));
    const auto root = QJsonDocument::fromJson(bytes).object();
    const int fileVersion = root["version"].toInt();
    if (root["format"].toString() != format || (fileVersion != 1 && fileVersion != version))
        return tl::make_unexpected(qtTrId("glossary.fileFormat"));

    Contents result{root["name"].toString().trimmed(), root["description"].toString(),
                    root["rules"].toString(), root["threshold"].toInt(), {}};
    if (result.name.isEmpty() || result.name.size() > 80 || !root["description"].isString()
        || result.description.size() > 2000 || result.threshold < 1 || result.threshold > 20
        || (!root["rules"].isUndefined() && !root["rules"].isString())
        || result.rules.size() > GlossaryBook::maxRulesLength || !root["terms"].isArray())
        return tl::make_unexpected(qtTrId("glossary.invalidFile"));

    static const QRegularExpression languageId(R"(^[A-Z]{2,3}(-[A-Z0-9]{2,8})*$)");
    QSet<QPair<QString, QString>> seen;
    const auto entries = root["terms"].toArray();
    for (const QJsonValue entry : entries) {
        SharedTerm term{entry["language"].toString(), entry["source"].toString().trimmed(),
                        entry["translation"].toString().trimmed(), entry["automatic"].toBool()};
        if (!entry["usage"].isUndefined()) {
            const auto usage = TermUsage::parse(entry["usage"].toObject());
            if (!usage || !usage->validFor(term.translation))
                return tl::make_unexpected(qtTrId("glossary.invalidRow").replace("%1", QString::number(result.terms.size() + 1)));
            term.usage = *usage;
        }
        const auto key = qMakePair(term.language, term.source);
        if (term.language.size() > 32 || !languageId.match(term.language).hasMatch()
            || !GlossaryTerm::validSource(term.source) || !entry["translation"].isString()
            || term.translation.size() > 320 || (!entry["automatic"].isUndefined() && !entry["automatic"].isBool())
            || (term.automatic && term.translation.isEmpty()) || seen.contains(key))
            return tl::make_unexpected(qtTrId("glossary.invalidRow").replace("%1", QString::number(result.terms.size() + 1)));
        seen.insert(key);
        result.terms.append(std::move(term));
    }
    return result;
}

QString write(const QUrl &url, const GlossaryBook &book, const QList<SharedTerm> &terms)
{
    // Only these fields are portable. Keep summaries, fingerprints and provider settings local.
    QJsonArray entries;
    for (const auto &term : terms) {
        QJsonObject row{{"language", term.language}, {"source", term.source},
                        {"translation", term.translation}, {"automatic", term.automatic}};
        if (!term.usage.isEmpty())
            row.insert("usage", term.usage.toJson());
        entries.append(row);
    }
    QJsonObject root{{"format", format}, {"version", version}, {"name", book.name},
                     {"description", book.description}, {"threshold", book.threshold}, {"terms", entries}};
    if (!book.rules.isEmpty())
        root.insert("rules", book.rules);
    const auto bytes = QJsonDocument(root).toJson();
    if (bytes.size() > maxBytes)
        return qtTrId("glossary.tooLarge");
    if (isDocument(url)) {
        // Android document providers grant access to one URI, not a sibling temp file.
        QFile file(url.toString(QUrl::FullyEncoded));
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)
            || file.write(bytes) != bytes.size() || !file.flush())
            return qtTrId("glossary.writeError");
        return {};
    }
    QSaveFile file(url.toLocalFile());
    if (!url.isLocalFile() || !file.open(QIODevice::WriteOnly)
        || file.write(bytes) != bytes.size() || !file.commit())
        return qtTrId("glossary.writeError");
    return {};
}
}
