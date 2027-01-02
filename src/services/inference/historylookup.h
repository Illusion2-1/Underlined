#pragma once

#include "input.h"
#include "tools/tool.h"
#include "core/domain/historyranking.h"
#include "core/domain/usage.h"
#include <QNetworkAccessManager>
#include <QPointer>
#include <functional>

namespace Inference {
class HistoryLookup final : public QObject
{
public:
    HistoryLookup(QNetworkAccessManager &network, const InferenceInput &input, RequestUsage &usage);
    ~HistoryLookup() override;
    bool valid() const { return reader->permitsSearch() && reader->revision() == revision; }
    void start(const HistorySearch &search, std::function<void(HistoryReport)> done);

private:
    using Rows = QList<HistoryEntry>;
    void post(const QString &route, const QJsonObject &body, std::function<void(QJsonObject)> receive);
    void embed();
    void rerank(const QJsonObject &response);
    void finish(const QList<HistoryHit> &rows, bool reranked = false);

    QNetworkAccessManager &network;
    std::shared_ptr<HistoryReader> reader;
    QString language;
    VectorApi api;
    RequestUsage &usage;
    QPointer<QNetworkReply> pending;
    QString query;
    Rows candidates;
    QList<HistoryHit> fallback;
    bool semantic = false;
    quint64 revision = 0;
    std::function<void(HistoryReport)> done;
};
}
