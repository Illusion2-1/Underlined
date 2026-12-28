#include "log.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QMutex>
#include <atomic>
#include <csignal>
#include <cstdio>

namespace Log {
namespace {
const QStringList names{"debug", "info", "warn", "error", "off"};
QString overrideName;
std::atomic<Level> threshold{Off};
}

QStringList levels()
{
    return names.first(Off);
}

QString levelOverride()
{
    return overrideName;
}

void initialize(const QString &preferred)
{
    const auto value = qEnvironmentVariable("UNDERLINED_LOG_LEVEL").trimmed().toLower();
    overrideName = names.contains(value) ? value : QString{};
    setLevel(preferred);
#ifdef SIGPIPE
    // A terminal reader (e.g. head) may exit while the GUI is still running.
    if (threshold != Off)
        std::signal(SIGPIPE, SIG_IGN);
#endif
}

void setLevel(const QString &preferred)
{
    const auto index = overrideName.isEmpty() ? levels().indexOf(preferred) : names.indexOf(overrideName);
    threshold = index < 0 ? Info : static_cast<Level>(index);
}

void write(Level level, const char *event, QJsonObject fields)
{
    if (level < threshold || level >= Off)
        return;

    static QMutex mutex;
    QMutexLocker lock(&mutex);
    if (std::ferror(stdout))
        return;
    fields["time"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    fields["pid"] = QCoreApplication::applicationPid();
    fields["level"] = names[level];
    fields["event"] = event;
    const auto line = QJsonDocument(fields).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(line.constData(), 1, line.size(), stdout);
    std::fflush(stdout);
}
}
