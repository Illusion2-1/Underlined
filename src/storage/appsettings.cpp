#include "appsettings.h"
#include "core/ports/apicatalog.h"
#include "usagestore.h"
#include "core/log.h"
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>

QString AppSettings::directory()
{
    if (QStandardPaths::isTestModeEnabled()) {
        static QTemporaryDir sandbox;
        return sandbox.filePath(".Underlined");
    }
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
        .filePath(".Underlined");
}

QString AppSettings::logLevel() const
{
    const auto level = value("logLevel").toString();
    return Log::levels().contains(level) ? level : QStringLiteral("info");
}

AppSettings::AppSettings()
    : QSettings(directory() + "/settings.ini", QSettings::IniFormat)
{
    if (QFileInfo::exists(fileName()))
        return;

    // Only import known preferences. In particular, never copy an entire legacy store.
    QSettings previous;
    previous.setFallbacksEnabled(false);
    for (const auto *key : {"uiLanguage", "translationId", "dictionaryId", "translator",
                            "english", "language", "ocr", "model"}) {
        if (previous.contains(key))
            setValue(key, previous.value(key));
    }
    for (const auto *service : {"openai-responses", "deepl-free", "deepl-pro"}) {
        const auto key = QString("baseUrls/") + service;
        const auto url = previous.value(key).toString();
        if (parseBaseUrl(url).isValid())
            setValue(key, url);
    }
    previous.beginGroup("usage");
    for (const auto &key : previous.childKeys()) {
        if (!QDate::fromString(key, Qt::ISODate).isValid())
            continue;
        setValue("usage/" + key, Usage::dailyTotals(previous.value(key).toMap()));
    }
    setValue("formatVersion", 1);
    sync();
}
