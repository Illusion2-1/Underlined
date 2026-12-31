#include "glossaryflow.h"
#include "languages.h"
#include "core/application/glossaryservice.h"
#include "storage/glossaryfile.h"
#include <QDir>
#include <QRegularExpression>
#include <QStandardPaths>
#include <utility>

QVariantMap GlossaryFlow::preview(const QUrl &file)
{
    discard();
    auto contents = GlossaryFile::read(file);
    if (!contents)
        return {{"error", contents.error()}};
    QMap<QString, int> counts;
    for (const auto &term : std::as_const(contents->terms))
        ++counts[term.language];
    QStringList labels;
    const auto targets = languages.options("targets");
    for (const auto &target : targets) {
        const auto option = target.toMap();
        const auto count = counts.take(option["id"].toString());
        if (count)
            labels << QStringLiteral("%1 (%2)").arg(option["label"].toString()).arg(count);
    }
    if (!counts.isEmpty())
        return {{"error", qtTrId("glossary.unsupportedLanguage").arg(counts.firstKey())}};
    // Commit exactly what was previewed, even if the file is moved or changed.
    pending = std::move(contents->terms);
    return {{"name", terms.availableName(contents->name)}, {"description", contents->description},
            {"rules", contents->rules}, {"threshold", contents->threshold}, {"languages", labels.join("  ·  ")},
            {"termCount", pending->size()}};
}

bool GlossaryFlow::save(int id, const QString &name, const QString &description, int threshold,
                        const QString &model, const QString &effort, const QString &rules, bool importing, int contextSource)
{
    if (!importing)
        return terms.saveBook(id, name, description, threshold, model, effort, rules, {}, contextSource);
    if (id || !pending || !terms.saveBook(0, name, description, threshold, model, effort, rules, *pending))
        return false;
    discard();
    return true;
}

QUrl GlossaryFlow::exportUrl() const
{
    auto name = terms.snapshot().active.name.left(72);
    if (!name.isEmpty() && name.back().isHighSurrogate())
        name.chop(1);
    name.replace(QRegularExpression(R"([\\/:*?"<>|\x00-\x1f])"), "_");
    QDir directory(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    if (!directory.exists())
        directory = QDir::home();
    return QUrl::fromLocalFile(directory.filePath("Underlined - " + name + ".json"));
}

QString GlossaryFlow::exportTo(const QUrl &file) const
{
    QList<SharedTerm> rows;
    if (!terms.sharedTerms(rows))
        return qtTrId("glossary.storage");
    return GlossaryFile::write(file, terms.snapshot().active, rows);
}
