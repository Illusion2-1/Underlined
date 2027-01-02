#include "services/providers.h"
#include "support/fakenetwork.h"
#include <QJsonArray>
#include <QtTest>

namespace {
Lookup lookup()
{
    Lookup q{View::Translation, "stone", {}};
    q.settings.translator = "gemini";
    q.settings.language = "FR";
    q.settings.models["gemini"] = "models/gemini-2.5-flash";
    q.settings.apiKeys = {{"GEMINI_API_KEY", " studio "}, {"OPENAI_API_KEY", "unrelated"}};
    return q;
}

QJsonObject call(const QString &name, const QJsonObject &args, const QString &id = {})
{
    QJsonObject function{{"name", name}, {"args", args}};
    if (!id.isEmpty())
        function["id"] = id;
    return {{"functionCall", function}};
}

QJsonObject translation(const QString &text = "pierre")
{
    return call("write_translation", {{"translation", text}});
}

QJsonObject dictionary()
{
    QJsonObject sense{{"part_of_speech", "nom"}, {"definition", "roche"}, {"example", ""},
                      {"example_translation", ""}};
    return call("write_dictionary", {{"term", "stone"}, {"pronunciation", ""}, {"senses", QJsonArray{sense}},
                                     {"collocations", QJsonArray{}}});
}

QByteArray response(const QJsonArray &parts, const QString &finish = "STOP")
{
    QJsonObject candidate{{"index", 0}, {"content", QJsonObject{{"role", "model"}, {"parts", parts}}}};
    if (!finish.isEmpty())
        candidate["finishReason"] = finish;
    const QJsonObject body{{"candidates", QJsonArray{candidate}},
                           {"usageMetadata", QJsonObject{{"totalTokenCount", 25}}}};
    return QJsonDocument(body).toJson(QJsonDocument::Compact);
}

QByteArray frame(const QJsonArray &parts, const QString &finish = {})
{
    return "data: " + response(parts, finish) + "\r\n\r\n";
}
}

class GeminiTests : public QObject
{
    Q_OBJECT
    FakeNetwork network;
    ApiFactory factory;
    QJsonDocument body() const { return QJsonDocument::fromJson(network.body); }
    QJsonArray tools() const { return body()["tools"][0]["functionDeclarations"].toArray(); }
    QJsonValue thinking() const { return body()["generationConfig"]["thinkingConfig"]; }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        factory = makeApiFactory(network);
    }

    void registrationAndCredentials()
    {
        auto q = lookup();
        const auto *service = factory.catalog().find(View::Dictionary, "gemini");
        QVERIFY(service && service->supports(View::Translation));
        QCOMPARE(service->capabilities, ApiFactory::defaultInference | Capability::ImageInput | Capability::Inference);
        QCOMPARE(service->keyEnv, "GEMINI_API_KEY");
        q.settings.models["gemini"] = "models/../other?key=bad";
        QVERIFY(!factory.create(q));
        q.settings.models["gemini"] = "gemini-2.5-flash";
        q.settings.apiKeys["GEMINI_API_KEY"] = "bad\nheader";
        QVERIFY(!factory.create(q));
        q.settings.apiKeys.remove("GEMINI_API_KEY");
        QVERIFY(!factory.create(q));
        q = lookup();
        q.settings.baseUrls["gemini"] = "http://remote.example";
        QVERIFY(!factory.create(q));
        q.settings.baseUrls["gemini"] = "https://gateway.example/google/v1beta/";
        auto request = factory.create(q);
        QVERIFY(request);
        (*request)->start();
        QCOMPARE(network.request.url(), QUrl("https://gateway.example/google/v1beta/models/gemini-2.5-flash:streamGenerateContent?alt=sse"));
        QCOMPARE(network.request.rawHeader("x-goog-api-key"), "studio");
        QVERIFY(!network.request.hasRawHeader("Authorization"));
        QVERIFY(!network.body.contains("studio") && !network.body.contains("unrelated"));
        request->reset();
        QVERIFY(network.reply->aborted);
    }

    void segmentReplay()
    {
        auto request = factory.create(lookup());
        QVERIFY(request);
        QSignalSpy done(request->get(), &Requester::finished);
        QSignalSpy preview(request->get(), &Requester::preview);
        (*request)->start();
        auto part = call("append_translation", {{"translation", "la "}}, "part");
        part["thoughtSignature"] = "keep";
        network.reply->respond(response({part}));
        QCOMPARE(body()["contents"][1]["parts"][0].toObject(), part);
        QCOMPARE(body()["contents"][2]["parts"][0]["functionResponse"]["id"].toString(), "part");
        const auto saved = body()["contents"];
        network.reply->respond(response({translation("discard")}, "MAX_TOKENS"));
        QCOMPARE(body()["contents"], saved);
        QCOMPARE(preview.last().first().toString(), "la ");
        QVERIFY(done.isEmpty());
        network.reply->respond(response({translation()}));
        QCOMPARE(done.size(), 1);
        const auto result = done.first().first().value<LookupResult>();
        QVERIFY(result);
        QCOMPARE(result->translation, "la pierre");
        QCOMPARE((*request)->usage().tokens, 75);
    }

    void combinedStream()
    {
        auto q = lookup();
        q.settings.dictionary = "gemini";
        q.settings.reasoningEfforts["gemini"] = "medium";
        auto request = factory.create(q);
        QVERIFY(request);
        QSignalSpy preview(request->get(), &Requester::preview);
        QSignalSpy done(request->get(), &Requester::finished);
        (*request)->start();
        QCOMPARE(network.request.url().host(), "generativelanguage.googleapis.com");
        QCOMPARE(body()["contents"][0]["parts"][0]["text"].toString(), "stone");
        QVERIFY(body()["systemInstruction"]["parts"][0]["text"].toString().contains("FR"));
        QCOMPARE(body()["toolConfig"]["functionCallingConfig"]["mode"].toString(), "ANY");
        QCOMPARE(tools().size(), 3);
        QCOMPARE(tools().at(0)["name"].toString(), "write_translation");
        QVERIFY(tools().at(0)["parametersJsonSchema"]["properties"]["translation"].isObject());
        QCOMPARE(thinking()["thinkingBudget"].toInt(), 4096);
        QVERIFY(thinking()["includeThoughts"].toBool());
        const auto summary = frame({QJsonObject{{"thought", true}, {"text", "**R\u00e9vision**\nprivate"},
                                                 {"thoughtSignature", "signature"}}});
        const auto split = summary.indexOf('\xc3') + 1;
        network.reply->chunk(summary.left(split));
        QVERIFY(preview.isEmpty());
        network.reply->chunk(summary.mid(split));
        QCOMPARE(preview.size(), 1);
        QVERIFY(preview.last()[0].toString().isEmpty());
        QVERIFY(preview.last()[1].toStringList().first().endsWith("R\u00e9vision"));
        const auto write = frame({translation()});
        network.reply->chunk(write);
        QCOMPARE(preview.last()[0].toString(), "pierre");
        QVERIFY(done.isEmpty());
        const auto end = frame({dictionary()}, "STOP");
        network.reply->respond(end);
        QCOMPARE(done.size(), 1);
        const auto result = done.first()[0].value<LookupResult>();
        QVERIFY(result);
        QCOMPARE(result->translation, "pierre");
        QCOMPARE(result->entries.first().term, "stone");
        const auto usage = (*request)->usage();
        QCOMPARE(usage.received, summary.size() + write.size() + end.size());
        QCOMPARE(usage.tokens, 25);
        QCOMPARE(usage.tokenReports, 1);
    }

    void streamingArguments()
    {
        auto q = lookup();
        q.settings.models["gemini"] = "gemini-3-flash-preview";
        auto request = factory.create(q);
        QVERIFY(request);
        QSignalSpy preview(request->get(), &Requester::preview);
        QSignalSpy done(request->get(), &Requester::finished);
        (*request)->start();
        QVERIFY(body()["toolConfig"]["functionCallingConfig"]["streamFunctionCallArguments"].toBool());
        const auto fragment = [](const QString &value, bool more) {
            QJsonObject arg{{"jsonPath", "$.translation"}, {"stringValue", value}, {"willContinue", more}};
            QJsonObject function{{"name", "write_translation"}, {"partialArgs", QJsonArray{arg}},
                                 {"willContinue", more}};
            return QJsonObject{{"functionCall", function}};
        };
        network.reply->chunk(frame({fragment("pier", true)}));
        QCOMPARE(preview.size(), 1);
        QCOMPARE(preview.last()[0].toString(), "pier");
        network.reply->respond(frame({fragment("re", false)}, "STOP"));
        QCOMPARE(done.size(), 1);
        const auto result = done.first()[0].value<LookupResult>();
        QVERIFY(result);
        QCOMPARE(result->translation, "pierre");

        auto interrupted = factory.create(q);
        QVERIFY(interrupted);
        QSignalSpy failed(interrupted->get(), &Requester::finished);
        (*interrupted)->start();
        network.reply->respond(frame({fragment("pier", true)}, "STOP"));
        QCOMPARE(failed.size(), 1);
        QVERIFY(!failed.first()[0].value<LookupResult>());
    }

    void imageThinkingAndReview()
    {
        auto q = lookup();
        q.jpeg = "image";
        q.text.clear();
        q.settings.translationPolicy.sequentialThinking = true;
        q.settings.translationPolicy.loopConfirm = true;
        auto request = factory.create(q);
        QVERIFY(request);
        QSignalSpy done(request->get(), &Requester::finished);
        (*request)->start();
        const auto original = body()["contents"][0];
        QCOMPARE(original["parts"][1]["inlineData"]["mimeType"].toString(), "image/jpeg");
        QCOMPARE(original["parts"][1]["inlineData"]["data"].toString().toLatin1(), q.jpeg.toBase64());
        QCOMPARE(tools().at(0)["name"].toString(), "sequential_thinking");
        auto step = call("sequential_thinking", {{"thought", "caption"}, {"thoughtNumber", 1},
                         {"totalThoughts", 1}, {"nextThoughtNeeded", false}}, "step");
        step["thoughtSignature"] = "opaque";
        network.reply->respond(frame({step}, "STOP"));
        QCOMPARE(body()["contents"][1]["parts"][0].toObject(), step);
        QCOMPARE(body()["contents"][2]["parts"][0]["functionResponse"]["id"].toString(), "step");
        QCOMPARE(tools().at(0)["name"].toString(), "write_translation");
        network.reply->respond(response({translation("a stone")}));
        const auto uuid = body()["contents"][4]["parts"][0]["functionResponse"]["response"]["uuid"];
        QVERIFY(uuid.isString());
        const auto edit = [&](const QString &before, const QString &after, const QString &id) {
            const QJsonObject change{{"old", before}, {"new", after}, {"occurrence", 0}};
            return call("edit-uuid", {{"uuid", uuid}, {"edits", QJsonArray{change}}}, id);
        };
        network.reply->respond(response({edit("a ", "une ", "a"), edit("stone", "pierre", "b")}));
        QCOMPARE(body()["contents"][0], original);
        const auto replies = body()["contents"][6]["parts"].toArray();
        QCOMPARE(replies.size(), 2);
        QCOMPARE(replies[1]["functionResponse"]["id"].toString(), "b");
        const auto child = replies[0]["functionResponse"]["response"]["uuid"];
        QCOMPARE(child, replies[1]["functionResponse"]["response"]["uuid"]);
        network.reply->respond(response({call("confirm-uuid", {{"uuid", child}})}));
        QCOMPARE(done.size(), 1);
        const auto result = done.first()[0].value<LookupResult>();
        QVERIFY(result);
        QCOMPARE(result->translation, "une pierre");
        QCOMPARE((*request)->usage().requests, 4);
        QCOMPARE((*request)->usage().tokens, 100);
    }

    void reviewDropsUnfinishedParts()
    {
        auto q = lookup();
        q.settings.translationPolicy.loopConfirm = true;
        auto request = factory.create(q);
        QVERIFY(request);
        QSignalSpy done(request->get(), &Requester::finished);
        (*request)->start();
        network.reply->respond(response({translation()}));
        const auto review = network.body;
        const auto uuid = body()["contents"][2]["parts"][0]["functionResponse"]["response"]["uuid"];
        QVERIFY(uuid.isString());
        network.reply->chunk(frame({translation("discard me")}));
        network.reply->fail(QNetworkReply::TemporaryNetworkFailureError);
        network.reply = nullptr;
        QTRY_VERIFY(network.reply);
        QCOMPARE(network.body, review);
        QVERIFY(done.isEmpty());
        network.reply->respond(frame({call("confirm-uuid", {{"uuid", uuid}})}, "STOP"));
        QCOMPARE(done.size(), 1);
        const auto result = done.first()[0].value<LookupResult>();
        QVERIFY(result);
        QCOMPARE(result->translation, "pierre");
        QCOMPARE((*request)->usage().requests, 3);
    }

    void reviewRespectsServerLimits()
    {
        auto q = lookup();
        q.settings.translationPolicy.loopConfirm = true;
        auto request = factory.create(q);
        QVERIFY(request);
        QSignalSpy done(request->get(), &Requester::finished);
        (*request)->start();
        network.reply->respond(response({translation()}));
        const auto review = network.body;
        network.reply->header("Retry-After", "300");
        network.reply->respond({}, 503);
        QCOMPARE(done.size(), 1);
        QVERIFY(done.first()[1].toBool() && (*request)->canResume());
        (*request)->start();
        QCOMPARE(network.body, review);
        network.reply->respond({}, 429);
        QCOMPARE(done.size(), 2);
        QVERIFY(!done.last()[1].toBool() && !(*request)->canResume());
        QCOMPARE((*request)->usage().failureReason, "quota_exceeded");
    }

    void glossaryAndCorrection()
    {
        auto q = lookup();
        q.glossary = {true, {}, {{0, "stone", "pierre"}}};
        auto request = factory.create(q);
        QVERIFY(request);
        QSignalSpy done(request->get(), &Requester::finished);
        (*request)->start();
        QCOMPARE(tools().at(0)["name"].toString(), "glossary");
        network.reply->respond(response({call("glossary", {{"terms", QJsonArray{}}})}));
        const auto history = body()["contents"];
        QCOMPARE(history[2]["parts"][0]["functionResponse"]["name"].toString(), "glossary");
        network.reply->respond(response({translation("roche")}));
        QCOMPARE(body()["contents"], history);
        QVERIFY(body()["systemInstruction"]["parts"][0]["text"].toString().contains("last attempt"));
        network.reply->respond(response({translation()}));
        QCOMPARE(done.size(), 1);
        QVERIFY(done.first()[0].value<LookupResult>());
    }

    void dictionaryAndResolution()
    {
        auto q = lookup();
        q.settings.translator = "openai-responses";
        q.settings.dictionary = "gemini";
        q.settings.reasoningEfforts["gemini"] = "high";
        q.view = View::Dictionary;
        auto request = factory.create(q);
        QVERIFY(request);
        QSignalSpy done(request->get(), &Requester::finished);
        (*request)->start();
        QCOMPARE(tools().size(), 1);
        QCOMPARE(tools().at(0)["name"].toString(), "write_dictionary");
        QVERIFY(thinking().isUndefined());
        network.reply->respond(response({dictionary()}));
        QCOMPARE(done.size(), 1);
        QVERIFY(done.first()[0].value<LookupResult>());

        q = lookup();
        q.resolution = TermResolutionInput{"geology", {"stone wall"}, "gemini-3-flash-preview", "low"};
        auto editor = factory.create(q);
        QVERIFY(editor);
        QSignalSpy saved(editor->get(), &Requester::finished);
        (*editor)->start();
        QVERIFY(network.request.url().path().contains("gemini-3-flash-preview:"));
        QCOMPARE(thinking()["thinkingLevel"].toString(), "LOW");
        QVERIFY(thinking()["includeThoughts"].isUndefined());
        QCOMPARE(tools().at(0)["name"].toString(), "write_glossary");
        network.reply->respond(response({call("write_glossary", {{"translation", "pierre"}})}));
        QCOMPARE(saved.size(), 1);
        QVERIFY(saved.first()[0].value<LookupResult>());
    }

    void history()
    {
        struct Reader final : HistoryReader {
            bool allowed = true;
            bool permitsSearch() const override { return allowed; }
            QList<HistoryEntry> entries(const QString &target) const override
            {
                return {{1, "stone", "pierre", "EN", target, 1}};
            }
            bool touch(const QList<qint64> &) override { return true; }
        };
        auto q = lookup();
        auto reader = std::make_shared<Reader>();
        q.history = reader;
        q.settings.history.allowModel = true;
        auto request = factory.create(q);
        QVERIFY(request);
        QSignalSpy searched(request->get(), &Requester::historySearched);
        (*request)->start();
        QCOMPARE(tools().size(), 3);
        network.reply->respond(response({call("vector_similarity_rrf", {{"query", "stone"}})}));
        QTRY_COMPARE(searched.size(), 1);
        QCOMPARE(tools().size(), 2);
        const auto result = body()["contents"][2]["parts"][0]["functionResponse"]["response"];
        QCOMPARE(result["examples"][0]["translation"].toString(), "pierre");
        QCOMPARE((*request)->usage().requests, 2);
        reader->allowed = false;
        network.reply->respond(response({call("append_translation", {{"translation", "la "}})}));
        QVERIFY(!network.body.contains("pierre"));
        const auto redacted = body()["contents"][2]["parts"][0]["functionResponse"];
        QCOMPARE(redacted["name"].toString(), "vector_similarity_rrf");
        QVERIFY(redacted["response"]["examples"].toArray().isEmpty());
    }

    void summaryFallbackAndErrors()
    {
        auto q = lookup();
        q.settings.models.clear();
        q.settings.reasoningEfforts["gemini"] = "low";
        auto request = factory.create(q);
        QVERIFY(request);
        QSignalSpy finished(request->get(), &Requester::finished);
        (*request)->start();
        QVERIFY(network.request.url().path().contains("gemini-flash-latest:"));
        network.reply->respond(R"({"error":{"message":"include_thoughts not supported"}})", 400);
        QCOMPARE((*request)->usage().requests, 2);
        QVERIFY(thinking()["includeThoughts"].isUndefined());
        QCOMPARE(thinking()["thinkingBudget"].toInt(), 1024);
        network.reply->respond(R"({"error":{"message":"Invalid thinking_budget"}})", 400);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished.first()[0].value<LookupResult>().error(), qtTrId("error.reasoningEffort"));
    }

    void rejectedResponses_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<int>("code");
        QTest::addColumn<bool>("retry");
        QTest::newRow("no-stop") << frame({translation()}) << 200 << true;
        QTest::newRow("invalid") << QByteArray("data: {bad}\n\n") << 200 << true;
        QTest::newRow("safety") << frame({translation()}, "SAFETY") << 200 << false;
        QTest::newRow("blocked") << QByteArray(R"({"promptFeedback":{"blockReason":"SAFETY"}})") << 200 << false;
        QTest::newRow("text-only") << response({QJsonObject{{"text", "not a result"}}}) << 200 << false;
        QTest::newRow("unknown") << response({dictionary()}) << 200 << false;
        QTest::newRow("duplicate") << response({translation(), translation()}) << 200 << false;
        QTest::newRow("malformed") << response({call("write_translation", {{"translation", 1}})}) << 200 << false;
        QTest::newRow("rate-limit") << QByteArray("data: {\"error\":{\"code\":429}}\n\n") << 200 << false;
        QTest::newRow("auth") << QByteArray(R"({"error":{"details":[{"reason":"API_KEY_INVALID"}]}})") << 400 << false;
        QTest::newRow("server") << QByteArray("{}") << 503 << true;
    }

    void rejectedResponses()
    {
        QFETCH(QByteArray, bytes);
        QFETCH(int, code);
        QFETCH(bool, retry);
        auto request = factory.create(lookup());
        QVERIFY(request);
        QSignalSpy finished(request->get(), &Requester::finished);
        (*request)->start();
        network.reply->respond(bytes, code);
        QCOMPARE(finished.size(), 1);
        QVERIFY(!finished.first()[0].value<LookupResult>());
        QCOMPARE(finished.first()[1].toBool(), retry);
        QVERIFY((*request)->usage().failureReason);
    }
};

QTEST_GUILESS_MAIN(GeminiTests)
#include "test_gemini.moc"
