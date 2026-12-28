#pragma once

#include "core/domain/lookupresult.h"
#include "core/ports/offlinemodels.h"
#include <QFuture>
#include <QThreadPool>
#include <memory>

namespace Bergamot {
struct File {
    QString name;
    QString attachment;
    qint64 bytes;
    QByteArray sha256;
};

struct Pack {
    LanguagePair pair;
    QString directory;
    QList<File> files;
};

class Engine
{
public:
    Engine();
    ~Engine();
    QFuture<LookupResult> translate(const Pack &pack, const QString &text, const QList<TermMatch> &matches);
    void unload();

private:
    struct Decoder;
    std::unique_ptr<Decoder> decoder;
    QThreadPool worker;
    bool started = false;
};
}
