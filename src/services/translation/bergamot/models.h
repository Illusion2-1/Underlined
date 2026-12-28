#pragma once

#include "engine.h"
#include "core/ports/requestfactory.h"
#include <QCryptographicHash>
#include <QFile>
#include <QNetworkReply>
#include <QPointer>
#include <QTemporaryDir>

namespace Bergamot {
QList<Pack> catalog();

class Models final : public OfflineModels
{
public:
    explicit Models(QNetworkAccessManager &network, QList<Pack> packs = catalog());
    ~Models() override;

    QList<LanguagePair> pairs() const override;
    bool installed(const QString &id) const override;
    void download(const QString &id) override;
    void cancel() override;
    void remove(const QString &id) override;
    void unload() override { engine.unload(); }
    CreatedRequest create(const QString &id, const QString &text, const QList<TermMatch> &matches = {});

private:
    const Pack *find(const QString &id) const;
    void nextFile();
    bool consume();
    void finish(const char *errorId = nullptr);

    QNetworkAccessManager &network;
    const QList<Pack> packs;
    Engine engine;
    const Pack *current = nullptr;
    int index = 0;
    qint64 received = 0;
    std::unique_ptr<QTemporaryDir> staging;
    QPointer<QNetworkReply> reply;
    QFile file;
    QCryptographicHash hash{QCryptographicHash::Sha256};
};
}
