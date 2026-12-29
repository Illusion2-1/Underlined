#include "languages.h"
#include "core/log.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

namespace {
QJsonObject resource(const QString &name)
{
    QFile file(":/i18n/" + name + ".json");
    if (file.open(QIODevice::ReadOnly)) {
        const auto data = QJsonDocument::fromJson(file.readAll()).object();
        if (!data.isEmpty())
            return data;
    }
    Log::write(Log::Warning, "i18n.load_failed", {{"resource", name}});
    return {};
}

QJsonObject languageCatalog()
{
    auto catalog = resource("languages");
    auto sources = catalog["targets"].toArray();
    sources.prepend(QJsonObject{{"id", "AUTO"}, {"labelId", "language.auto"}, {"aliases", "zidongjiance"}});
    catalog["sources"] = sources;
    return catalog;
}
}

Languages::Languages()
    : catalog(languageCatalog()), fallback(resource(supportedId("ui", {}))), english(resource("en"))
{
}

QString Languages::supportedId(const QString &group, const QString &id) const
{
    const auto items = catalog[group].toArray();
    for (const QJsonValue item : items)
        if (item["id"].toString() == id)
            return id;
    return items.at(0)["id"].toString();
}

void Languages::select(const QString &id)
{
    auto next = supportedId("ui", id);
    if (next == current)
        return;
    const auto base = supportedId("ui", {});
    auto data = next == base ? fallback : next == "en" ? english : resource(next);
    if (data.isEmpty())
        next = base;
    QCoreApplication::removeTranslator(this);
    messages = data;
    current = next;
    QCoreApplication::installTranslator(this);
}

QString Languages::translate(const char *context, const char *sourceText, const char *, int) const
{
    if (context && *context)
        return {}; // Leave Qt's own context-based translations alone.
    const auto key = QLatin1String(sourceText);
    return messages.value(key).toString(fallback.value(key).toString());
}

QVariantList Languages::options(const QString &group) const
{
    QVariantList options;
    for (const QJsonValue item : catalog[group].toArray()) {
        const auto labelId = item["labelId"].toString();
        const auto label = labelId.isEmpty() ? item["label"].toString() : qtTrId(qPrintable(labelId));
        QVariantMap option{{"id", item["id"].toString()}, {"label", label}};
        if (group == "sources" || group == "targets") {
            QStringList aliases = item["aliases"].toString().split(' ', Qt::SkipEmptyParts);
            aliases << fallback[labelId].toString() << english[labelId].toString();
            option.insert("aliases", aliases);
        }
        options.append(option);
    }
    return options;
}
