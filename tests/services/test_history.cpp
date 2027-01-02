#include "services/providers.h"
#include "services/inference/openai/codec.h"
#include "storage/sqlitehistory.h"
#include "support/fakenetwork.h"
#include <QStandardPaths>
#include <QtTest>

namespace {
QByteArray call(const QString &name, const QJsonObject &args)
{
    const QJsonObject tool{{"type", "function_call"}, {"name", name}, {"call_id", "tool-1"},
                           {"arguments", QString::fromUtf8(QJsonDocument(args).toJson())}};
    return QJsonDocument(QJsonObject{{"status", "completed"}, {"output", QJsonArray{tool}}}).toJson();
}

Lookup lookup(const std::shared_ptr<HistoryReader> &history)
{
    Lookup q{View::Translation, "stone wall", {}};
    q.settings.translator = "openai-responses";
    q.settings.apiKeys["OPENAI_API_KEY"] = "secret";
    q.settings.baseUrls[q.settings.translator] = "https://gateway.example/v1";
    q.settings.history.allowModel = true;
    q.history = history;
    return q;
}

QJsonArray examples(const FakeNetwork &network)
{
    const auto output = QJsonDocument::fromJson(network.body)["input"][2]["output"].toString();
    return QJsonDocument::fromJson(output.toUtf8())["examples"].toArray();
}
}

class HistoryTests : public QObject
{
    Q_OBJECT
    std::shared_ptr<SqliteHistory> history;

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void init()
    {
        history = std::make_shared<SqliteHistory>();
        QVERIFY(history->configure({500, "FIFO", true}));
        QVERIFY(history->clear());
        QVERIFY(history->record("stone", "石头", "AUTO", "ZH-HANS"));
        QVERIFY(history->record("wall", "墙", "EN-US", "ZH-HANS"));
        QVERIFY(history->record("stone", "pierre", "AUTO", "FR"));
    }

    void retention_data()
    {
        QTest::addColumn<QString>("eviction");
        QTest::addColumn<QString>("victim");
        QTest::newRow("insertion") << "FIFO" << "石头";
        QTest::newRow("recency") << "LRU" << "墙";
        QTest::newRow("frequency") << "LFU" << "pierre";
    }

    void retention()
    {
        QFETCH(QString, eviction);
        QFETCH(QString, victim);
        QVERIFY(history->configure({3, eviction}));
        const auto rows = history->entries("ZH-HANS");
        QCOMPARE(rows.size(), 2);
        const auto wall = rows.first().id;
        QVERIFY(history->touch({wall}));
        QVERIFY(history->touch({wall}));
        QVERIFY(history->touch({history->entries("FR").first().id}));
        QVERIFY(history->record("stone", "石头", "AUTO", "ZH-HANS"));
        QVERIFY(history->touch({rows.last().id}));
        QCOMPARE(history->entries().size(), 3);
        QVERIFY(history->record("new", "新", "AUTO", "ZH-HANS"));
        history.reset();
        history = std::make_shared<SqliteHistory>();
        QCOMPARE(history->entries().size(), 3);
        for (const auto &row : history->entries())
            QVERIFY(row.translation != victim);
        QVERIFY(history->configure({1, eviction}));
        QCOMPARE(history->entries().size(), 1);
        QVERIFY(history->configure({0, eviction}));
        QVERIFY(history->record("ignored", "无", "AUTO", "ZH-HANS"));
        QVERIFY(history->entries().isEmpty());
    }

    void correctionsAndRatings()
    {
        const auto stone = history->entries("ZH-HANS").last().id;
        QVERIFY(!history->update(stone, "", "岩石", 3));
        QVERIFY(!history->update(stone, "stone", " ", 3));
        QVERIFY(!history->update(stone, "stone", "岩石", 6));
        QVERIFY(!history->update(-1, "stone", "岩石", 5));
        QVERIFY(history->update(stone, "stone", "岩石", 5));
        QVERIFY(history->record("stone", "岩石", "AUTO", "ZH-HANS"));
        QVERIFY(history->record("stone", "错误", "AUTO", "ZH-HANS"));
        history = std::make_shared<SqliteHistory>();
        auto matches = HistoryRanking::match(history->entries("ZH-HANS"), "stone");
        QCOMPARE(matches.local.size(), 1);
        const auto hit = matches.local.first();
        QCOMPARE(hit.id, stone);
        QCOMPARE(hit.translation, "岩石");
        QCOMPARE(hit.rating, 5);
        QVERIFY(hit.edited);
        QCOMPARE(matches.shortlist.size(), 2);
        QVERIFY(history->update(stone, "stone", "错误", 1));
        QCOMPARE(history->entries("ZH-HANS").size(), 2);
        matches = HistoryRanking::match(history->entries("ZH-HANS"), "stone");
        QVERIFY(matches.local.isEmpty());
        QCOMPARE(matches.shortlist.size(), 1);
        QVERIFY(history->update(stone, "stone", "石", 0));
        QCOMPARE(HistoryRanking::match(history->entries("ZH-HANS"), "stone").local.first().rating, 0);
    }

    void revokedDuringSearch()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        auto q = lookup(history);
        q.settings.vector = {"https://search.example/v2", "embed", "rank"};
        q.settings.apiKeys[VectorConfig::keyEnv] = "secret";
        const auto stone = history->entries("ZH-HANS").last().id;
        QVERIFY(history->update(stone, "stone", "bad", 2));
        auto request = factory.create(q);
        QVERIFY(request);
        (*request)->start();
        network.reply->respond(call("vectored_sematic_search", {{"query", "wall"}}));
        QTRY_VERIFY(network.request.url().path().endsWith("/embeddings"));
        QVERIFY(!network.body.contains("bad"));
        QCOMPARE(QJsonDocument::fromJson(network.body)["input"].toArray().size(), 2);
        QVERIFY(history->configure({500, "FIFO", false}));
        network.reply->respond(R"({"data":[{"index":0,"embedding":[1]},{"index":1,"embedding":[1]}]})");
        QVERIFY(network.request.url().path().endsWith("/responses"));
        QVERIFY(examples(network).isEmpty());
        QVERIFY(!network.body.contains("墙"));
        QSignalSpy done(request->get(), &Requester::finished);
        network.reply->respond(call("write_translation", {{"translation", "石墙"}}));
        QCOMPARE(done.size(), 1);
        QVERIFY(done.first().first().value<LookupResult>());
    }

    void invalidPolicyKeepsHistory()
    {
        QVERIFY(!history->configure({0, "unknown"}));
        QVERIFY(!history->configure({-1, "FIFO"}));
        QVERIFY(!history->configure({HistoryPolicy::maximum + 1, "LRU"}));
        QCOMPARE(history->entries().size(), 3);
        QVERIFY(history->record("new", "nouveau", "AUTO", "FR"));
        QCOMPARE(history->entries().size(), 4);
    }

    void permissionAndToolScope()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        auto q = lookup(history);
        q.settings.vector = {"https://search.example/v2", "embed", "rerank"};
        q.settings.apiKeys[VectorConfig::keyEnv] = "search-secret";
        QVERIFY(VectorApi::fromSettings(q.settings).ready());
        for (const auto &policy : {HistoryPolicy{}, HistoryPolicy{0, "FIFO", true}}) {
            q.settings.history = policy;
            auto request = factory.create(q);
            QVERIFY(request);
            (*request)->start();
            QVERIFY(!network.body.contains("vector_similarity_rrf"));
            QVERIFY(!network.body.contains("vectored_sematic_search"));
        }

        InferenceInput input;
        input.history = history;
        input.jpeg = "image";
        Inference::InferenceRun image(input);
        QVERIFY(!image.plan().tools.find("vector_similarity_rrf"));
        QVERIFY(!image.plan().instructions.contains("history search"));
        input.jpeg.clear();
        for (auto task : {InferenceTask::Dictionary, InferenceTask::Glossary}) {
            input.task = task;
            QVERIFY(!Inference::InferenceRun(input).plan().tools.find("vector_similarity_rrf"));
        }
        input.task = InferenceTask::Translation;
        input.policy.loopConfirm = true;
        input.vectorApi.embeddingModel = "embed";
        input.vectorApi.rerankModel = "rerank";
        OpenAI::Codec codec(input, OpenAI::Route::ChatGpt);
        QVERIFY(codec.plan().tools.find("vector_similarity_rrf"));
        QVERIFY(!codec.plan().tools.find("vectored_sematic_search"));
        input.vectorApi = VectorApi::fromSettings(q.settings);
        OpenAI::Codec withSearch(input, OpenAI::Route::ChatGpt);
        QVERIFY(withSearch.plan().tools.find("vectored_sematic_search"));
        QVERIFY(!withSearch.plan().tools.find("vector_similarity_rrf"));
        const auto local = call("vector_similarity_rrf", {{"query", "wall"}});
        QVERIFY(std::holds_alternative<Inference::Failure>(withSearch.complete(QJsonDocument::fromJson(local))));
        auto result = codec.complete(QJsonDocument::fromJson(call("vector_similarity_rrf", {{"query", " "}})));
        QVERIFY(std::holds_alternative<Inference::Failure>(result));
        result = codec.complete(QJsonDocument::fromJson(call("vector_similarity_rrf", {{"query", "wall"}})));
        QVERIFY(std::holds_alternative<Inference::HistorySearch>(result));
        codec.appendOutput({{"examples", QJsonArray{}}});
        QVERIFY(!codec.plan().tools.find("vector_similarity_rrf"));
        QVERIFY(codec.plan().tools.find("write_translation"));
    }

    void incompleteVectorConfigUsesLocalTool()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        auto q = lookup(history);
        const auto check = [&](VectorConfig config, const QString &key) {
            q.settings.vector = config;
            q.settings.apiKeys[VectorConfig::keyEnv] = key;
            auto request = factory.create(q);
            QVERIFY(request);
            (*request)->start();
            QVERIFY(network.body.contains("vector_similarity_rrf"));
            QVERIFY(!network.body.contains("vectored_sematic_search"));
            QVERIFY(!network.body.contains("石头"));
        };
        check({{}, "embed", "rank"}, {});
        check({{}, "embed", "rank"}, "key");
        check({"http://search.example", "embed", "rank"}, "key");
        check({"https://search.example", "embed", "rank"}, {});
        check({"https://search.example", "embed", "rank"}, "key\r\n");
        check({"https://search.example", {}, "rank"}, "key");
        check({"https://search.example", "embed", {}}, "key");
    }

    void localSearch()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        auto request = factory.create(lookup(history));
        QVERIFY(request);
        (*request)->start();
        network.reply->respond(call("vector_similarity_rrf", {{"query", "STONE"}}));
        QTRY_COMPARE(examples(network).size(), 1);
        QCOMPARE(examples(network).at(0)["translation"].toString(), "石头");
        const auto body = QJsonDocument::fromJson(network.body);
        QCOMPARE(body["input"][2]["call_id"].toString(), "tool-1");
        QCOMPARE(body["tools"].toArray().size(), 2);
        QCOMPARE((*request)->usage().requests, 2);
        QVERIFY(history->clear());
        network.reply->respond(call("append_translation", {{"translation", "一堵"}}));
        QVERIFY(examples(network).isEmpty());
        QVERIFY(!network.body.contains("石头"));
        QSignalSpy done(request->get(), &Requester::finished);
        network.reply->respond(call("write_translation", {{"translation", "石墙"}}));
        QCOMPARE(done.size(), 1);
        QVERIFY(done.first().first().value<LookupResult>());
    }

    void localRanking()
    {
        QVERIFY(history->record(QString(900, 'x') + "seashore", "海岸", "EN-US", "ZH-HANS"));
        const auto find = [&](const QString &query) {
            return HistoryRanking::match(history->entries("ZH-HANS"), query).local;
        };
        const auto excerpt = find("seashore").value(0).source;
        QVERIFY(excerpt.size() <= 500 && excerpt.contains("seashore"));
        QCOMPARE(find("墙").value(0).source, "wall");
        QCOMPARE(find("stoned").value(0).source, "stone");
        QVERIFY(find("xyzzy").isEmpty());
    }

    void rejectMixedSearchAndWriting()
    {
        InferenceInput input;
        input.task = InferenceTask::Both;
        input.history = history;
        Inference::InferenceRun run(input);
        const Inference::ToolCall search{"vector_similarity_rrf", {{"query", "wall"}}};
        const Inference::ToolCall write{"write_translation", {{"translation", "墙"}}};
        QVERIFY(std::holds_alternative<Inference::Failure>(run.advance({search, write})));
        QVERIFY(std::holds_alternative<Inference::Failure>(run.advance({write, search})));
        QVERIFY(std::holds_alternative<Inference::HistorySearch>(run.advance({search})));
        QVERIFY(std::holds_alternative<Inference::Failure>(run.advance({search})));
        QVERIFY(std::holds_alternative<LookupOutput>(run.advance({write})));
    }

    void semanticSearch_data()
    {
        QTest::addColumn<QString>("mode");
        for (const auto *mode : {"success", "apiError", "invalidVector", "cancel"})
            QTest::newRow(mode) << QString(mode);
    }

    void semanticSearch()
    {
        QFETCH(QString, mode);
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        auto q = lookup(history);
        q.settings.vector = {"https://search.example/proxy/v2", "embed", "rank"};
        q.settings.apiKeys[VectorConfig::keyEnv] = "search-secret";
        auto request = factory.create(q);
        QVERIFY(request);
        HistoryReport report;
        connect(request->get(), &Requester::historySearched, this, [&](HistoryReport value) { report = value; });
        (*request)->start();
        QVERIFY(network.body.contains("vectored_sematic_search"));
        QVERIFY(!network.body.contains("vector_similarity_rrf"));
        QCOMPARE(network.request.url(), QUrl("https://gateway.example/v1/responses"));
        QCOMPARE(network.request.rawHeader("Authorization"), "Bearer secret");
        network.reply->respond(call("vectored_sematic_search", {{"query", "stone"}}));
        QTRY_COMPARE(network.request.url(), QUrl("https://search.example/proxy/v2/embeddings"));
        QCOMPARE(network.request.rawHeader("Authorization"), "Bearer search-secret");
        const auto body = QJsonDocument::fromJson(network.body);
        QCOMPARE(body["model"].toString(), "embed");
        QCOMPARE(body["input"].toArray().size(), 3);
        QVERIFY(!network.body.contains("pierre"));
        if (mode == "cancel") {
            request->reset();
            QVERIFY(network.reply->aborted);
            QVERIFY(report.tool.isEmpty());
            return;
        }
        if (mode == "apiError") {
            network.reply->respond("{}", 503);
        } else if (mode == "invalidVector") {
            network.reply->respond(R"({"data":[{"index":0,"embedding":[0]}]})");
        } else {
            network.reply->respond(R"({"data":[{"index":2,"embedding":[3,0]},
                {"index":0,"embedding":[1,0]},{"index":1,"embedding":[0,1]}]})");
            QCOMPARE(network.request.url(), QUrl("https://search.example/proxy/v2/rerank"));
            QCOMPARE(network.request.rawHeader("Authorization"), "Bearer search-secret");
            const auto rerank = QJsonDocument::fromJson(network.body);
            QCOMPARE(rerank["model"].toString(), "rank");
            QVERIFY(rerank["documents"][0].toString().startsWith("wall"));
            network.reply->respond(R"({"results":[{"index":0,"relevance_score":0.98}]})");
        }
        QCOMPARE(network.request.url(), QUrl("https://gateway.example/v1/responses"));
        QCOMPARE(network.request.rawHeader("Authorization"), "Bearer secret");
        QCOMPARE(examples(network).size(), 1);
        QCOMPARE(examples(network).at(0)["source"].toString(), mode == "success" ? "wall" : "stone");
        QCOMPARE(report.tool, "vectored_sematic_search");
        QCOMPARE(report.fallback, mode != "success");
        QCOMPARE(report.examples.size(), 1);
        QCOMPARE(report.examples.first().source, examples(network).at(0)["source"].toString());
        QCOMPARE(report.examples.first().rrf > 0, report.fallback);
    }
};

QTEST_GUILESS_MAIN(HistoryTests)
#include "test_history.moc"
