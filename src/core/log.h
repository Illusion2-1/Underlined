#pragma once

#include <QJsonObject>

namespace Log {
enum Level { Debug, Info, Warning, Error, Off };

// "off" is available only through the environment, never as a saved preference.
QStringList levels();
QString levelOverride();
void initialize(const QString &preferred = {});
void setLevel(const QString &preferred);

// Use constant module.event names and safe metadata only. Never pass user text,
// credentials, URLs, payloads or arbitrary error messages here.
void write(Level level, const char *event, QJsonObject fields = {});
}
