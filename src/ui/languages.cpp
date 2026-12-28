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
}

Languages::Languages()
    : catalog(resource("languages")), fallback(resource(supportedId("ui", {})))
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
    auto data = next == base ? fallback : resource(next);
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
        options.append(QVariantMap{{"id", item["id"].toString()}, {"label", label}});
    }
    return options;
}
