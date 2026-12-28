#include "models.h"
#include "storage/appsettings.h"
#include "core/log.h"
#include "services/providers.h"
#include <QDir>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace Bergamot {
namespace {
class LocalRequest final : public Requester
{
public:
    LocalRequest(Engine &engine, Pack pack, QString text, QList<TermMatch> matches)
        : engine(engine), pack(std::move(pack)), text(std::move(text)), matches(std::move(matches)) {}
    ~LocalRequest() override { watcher.cancel(); }
    void start() override
    {
        connect(&watcher, &QFutureWatcherBase::finished, this, [this] {
            if (watcher.isCanceled())
                return;
            auto result = watcher.result();
            if (!result)
                metrics.failureReason = "offline_inference";
            emit finished(std::move(result));
        });
        watcher.setFuture(engine.translate(pack, text, matches));
    }

private:
    Engine &engine;
    Pack pack;
    QString text;
    QList<TermMatch> matches;
    QFutureWatcher<LookupResult> watcher;
};

// Only touch files named in the built-in manifest.
bool erase(const Pack &pack)
{
    QDir dir(pack.directory);
    if (!dir.exists())
        return true;
    if (QFileInfo(pack.directory).isSymLink())
        return false;
    for (const auto &part : pack.files)
        if (dir.exists(part.name) && !dir.remove(part.name))
            return false;
    return QDir().rmdir(pack.directory);
}
}

QList<Pack> catalog()
{
    QFile source(":/bergamot/models.json");
    if (!source.open(QIODevice::ReadOnly)) {
        Log::write(Log::Error, "offline.catalog_failed", {{"reason", "unreadable"}});
        return {};
    }
    const auto entries = QJsonDocument::fromJson(source.readAll()).object()["models"].toArray();
    QList<Pack> packs;
    for (const QJsonValue entry : entries) {
        Pack pack;
        pack.pair = {entry["from"].toString(), entry["to"].toString(), 0};
        pack.directory = AppSettings::directory() + "/models/bergamot/" + pack.pair.id()
                       + "-" + entry["version"].toString();
        // Separate vocabularies must reach Marian in source, target order.
        for (const auto *name : {"model", "lex", "vocab", "srcvocab", "trgvocab"}) {
            const auto info = entry["files"][name];
            if (!info.isObject())
                continue;
            pack.files.append({name, info["path"].toString(), info["bytes"].toInteger(),
                               QByteArray::fromHex(info["sha256"].toString().toLatin1())});
            pack.pair.bytes += pack.files.last().bytes;
        }
        packs.append(pack);
    }
    if (packs.isEmpty())
        Log::write(Log::Error, "offline.catalog_failed", {{"reason", "empty"}});
    else
        Log::write(Log::Debug, "offline.catalog_loaded", {{"pairs", packs.size()}});
    return packs;
}

Models::Models(QNetworkAccessManager &network, QList<Pack> packs)
    : network(network), packs(std::move(packs)) {}

Models::~Models()
{
    blockSignals(true);
    cancel();
}

QList<LanguagePair> Models::pairs() const
{
    QList<LanguagePair> result;
    for (const auto &pack : packs)
        result.append(pack.pair);
    return result;
}

const Pack *Models::find(const QString &id) const
{
    for (const auto &pack : packs)
        if (pack.pair.id() == id)
            return &pack;
    return nullptr;
}

bool Models::installed(const QString &id) const
{
    const auto *pack = find(id);
    if (!pack || QFileInfo(pack->directory).isSymLink())
        return false;
    for (const auto &part : pack->files) {
        const QFileInfo info(pack->directory + "/" + part.name);
        if (!info.isFile() || info.isSymLink() || info.size() != part.bytes)
            return false;
    }
    return true;
}

void Models::download(const QString &id)
{
    if (current || installed(id))
        return;
    current = find(id);
    if (!current)
        return finish("offline.missing");
    downloading = id;
    Log::write(Log::Info, "offline.download_started", {{"pair", downloading}, {"bytes", current->pair.bytes}});
    failure.clear();
    percent = index = 0;
    received = 0;
    const auto parent = QFileInfo(current->directory).absolutePath();
    if (!QDir().mkpath(parent))
        return finish("offline.storageError");
    staging = std::make_unique<QTemporaryDir>(parent + "/.download-XXXXXX");
    if (!staging->isValid())
        return finish("offline.storageError");
    emit changed();
    if (current)
        nextFile();
}

void Models::nextFile()
{
    if (index == current->files.size()) {
        if (!installed(downloading)) {
            if (!erase(*current) || !QDir().rename(staging->path(), current->directory))
                return finish("offline.storageError");
            staging->setAutoRemove(false);
        }
        Log::write(Log::Info, "offline.download_finished", {{"pair", downloading}, {"received_bytes", received}});
        return finish();
    }
    const auto &part = current->files[index];
    Log::write(Log::Debug, "offline.file_started", {{"pair", downloading}, {"index", index}, {"bytes", part.bytes}});
    hash.reset();
    file.setFileName(staging->filePath(part.name));
    if (!file.open(QIODevice::WriteOnly))
        return finish("offline.storageError");
    const QString base = "https://firefox-settings-attachments.cdn.mozilla.net/main-workspace/translations-models/";
    QNetworkRequest request(QUrl(base + part.attachment));
    request.setTransferTimeout(45000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    reply = network.get(request);
    reply->setReadBufferSize(256 * 1024);
    connect(reply, &QIODevice::readyRead, this, [this] { consume(); });
    connect(reply, &QNetworkReply::finished, this, [this] {
        if (reply->error() != QNetworkReply::NoError ||
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
            return finish("offline.networkError");
        if (!consume())
            return;
        const auto &part = current->files[index];
        if (file.size() != part.bytes || hash.result() != part.sha256)
            return finish("offline.integrityError");
        if (!file.flush())
            return finish("offline.storageError");
        file.close();
        reply->deleteLater();
        reply = nullptr;
        ++index;
        nextFile();
    });
}

bool Models::consume()
{
    const auto bytes = reply->readAll();
    if (bytes.isEmpty())
        return true;
    if (file.pos() + bytes.size() > current->files[index].bytes) {
        finish("offline.integrityError");
        return false;
    }
    if (file.write(bytes) != bytes.size()) {
        finish("offline.storageError");
        return false;
    }
    hash.addData(bytes);
    received += bytes.size();
    const int progress = 100 * received / current->pair.bytes;
    if (progress != percent) {
        percent = progress;
        emit changed();
    }
    return current != nullptr;
}

void Models::finish(const char *errorId)
{
    if (errorId) {
        QJsonObject fields{{"reason", errorId}};
        if (current) {
            fields["pair"] = downloading;
            fields["index"] = index;
            fields["received_bytes"] = received;
        }
        if (reply) {
            fields["http_status"] = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            fields["network_error"] = int(reply->error());
        }
        Log::write(Log::Warning, "offline.operation_failed", fields);
    }
    if (reply) {
        reply->disconnect(this);
        if (!reply->isFinished())
            reply->abort();
        reply->deleteLater();
        reply = nullptr;
    }
    file.close();
    staging.reset();
    current = nullptr;
    downloading.clear();
    failure = errorId ? qtTrId(errorId) : QString{};
    emit changed();
}

void Models::cancel()
{
    if (current) {
        Log::write(Log::Info, "offline.download_cancelled", {{"pair", downloading}, {"received_bytes", received}});
        finish();
    }
}

void Models::remove(const QString &id)
{
    const auto *pack = find(id);
    if (!pack || current)
        return;
    unload();
    if (!erase(*pack))
        return finish("offline.storageError");
    Log::write(Log::Info, "offline.removed", {{"pair", id}});
    finish();
}

CreatedRequest Models::create(const QString &id, const QString &text, const QList<TermMatch> &matches)
{
    if (!installed(id)) {
        Log::write(Log::Warning, "offline.model_missing");
        return tl::make_unexpected(qtTrId("offline.missing"));
    }
    return std::unique_ptr<Requester>(new LocalRequest(engine, *find(id), text, matches));
}
}

void registerBergamot(ApiFactory &factory, QNetworkAccessManager &network)
{
    auto models = std::make_shared<Bergamot::Models>(network);
    factory.addTranslation({"bergamot", "Bergamot / Marian", {}, {}, {}, {}, models},
                           [models](const TranslationInput &input) {
        return models->create(input.offlineModel, input.text, input.matches);
    });
}
