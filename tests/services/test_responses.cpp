#include "services/providers.h"
#include "services/inference/openai/codec.h"
#include "support/fakes.h"
#include "support/fakenetwork.h"
#include <QJsonArray>
#include <QtTest>

namespace {
Settings settings()
{
    Settings config;
    config.translator = config.dictionary = "openai-responses";
    config.apiKeys["OPENAI_API_KEY"] = "test";
    return config;
}

QJsonObject call(const QString &name, const QJsonObject &arguments)
{
    return {{"type", "function_call"}, {"name", name}, {"status", "completed"},
            {"arguments", QString::fromUtf8(QJsonDocument(arguments).toJson(QJsonDocument::Compact))}};
}

QJsonObject translation()
{
    return call("write_translation", {{"translation", "石头"}});
}

QJsonObject dictionary()
{
    const QJsonObject sense{{"part_of_speech", "名词"}, {"definition", "石块"},
                            {"example", "a smooth stone"}, {"example_translation", "一块光滑的石头"}};
    return call("write_dictionary", {{"term", "stone"}, {"pronunciation", "/stəʊn/"},
                                     {"senses", QJsonArray{sense}},
                                     {"collocations", QJsonArray{"precious stone"}}});
}

QJsonDocument response(const QJsonArray &output)
{
    return QJsonDocument(QJsonObject{{"status", "completed"}, {"output", output}});
}

QByteArray frame(const QJsonObject &event)
{
    return "data: " + QJsonDocument(event).toJson(QJsonDocument::Compact) + "\r\n\r\n";
}

QJsonObject message()
{
    const QJsonObject part{{"type", "output_text"}, {"text", "ignore this"}};
    return {{"type", "message"}, {"content", QJsonArray{part}}};
}
}

class ResponsesTests : public QObject
{
    Q_OBJECT
private slots:
    void segmentedStream()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        Presentation latest{};
        connect(&session, &Session::present, this, [&](Presentation data) { latest = data; });
        QSignalSpy translated(&session, &Session::translated);
        QSignalSpy measured(&session, &Session::measured);
        session.begin(CaptureMode::Text, settings());
        capture.select(QString(18000, 'x'));
        const auto body = [&] { return QJsonDocument::fromJson(network.body); };
        QCOMPARE(body()["input"].toString().size(), 18000);
        const auto truncated = frame({{"type", "response.incomplete"},
            {"response", QJsonObject{{"incomplete_details", QJsonObject{{"reason", "max_output_tokens"}}}}}});
        network.reply->respond(truncated);
        QVERIFY(body()["instructions"].toString().contains("shorter segment"));
        auto part = call("append_translation", {{"translation", "第一行\n"}});
        part["call_id"] = "seg-1";
        network.reply->respond(response({part}).toJson());
        QCOMPARE(latest.content, "第一行\n");
        QCOMPARE(latest.state, ResultState::Preview);
        QCOMPARE(body()["input"][2]["call_id"].toString(), "seg-1");
        const auto history = body()["input"];
        network.reply->respond(truncated);
        QCOMPARE(body()["input"], history);
        QCOMPARE(latest.content, "第一行\n");
        QVERIFY(translated.isEmpty());
        network.reply->respond(response({dictionary(), translation()}).toJson());
        QCOMPARE(latest.content, "第一行\n石头");
        QCOMPARE(latest.state, ResultState::Complete);
        QCOMPARE(translated.size(), 1);
        QCOMPARE(measured.first().first().value<RequestUsage>().requests, 4);
        session.toggle();
        QCOMPARE(latest.entries.size(), 1);
    }

    void segmentCorrection()
    {
        for (const auto route : {OpenAI::Route::ApiKey, OpenAI::Route::ChatGpt}) {
            InferenceInput input;
            input.input = "stone";
            input.language = "ZH-HANS";
            OpenAI::Codec codec(input, route);
            const auto original = codec.requestBody().value("input");
            auto part = call("append_translation", {{"translation", "wrong"}});
            QVERIFY(std::holds_alternative<Inference::Failure>(codec.complete(response({part}))));
            QVERIFY(codec.plan().prefix.isEmpty());
            part["call_id"] = "1";
            QVERIFY(std::holds_alternative<Inference::ToolReply>(codec.complete(response({part}))));
            QVERIFY(std::holds_alternative<Inference::Correction>(codec.complete(response({translation()}))));
            QCOMPARE(codec.requestBody()["input"], original);
            QCOMPARE(std::get<LookupOutput>(codec.complete(response({translation()}))).translation, "石头");
        }
    }

    void correctionReusesHistory()
    {
        for (const auto route : {OpenAI::Route::ApiKey, OpenAI::Route::ChatGpt}) {
            InferenceInput input;
            input.input = "stone";
            input.language = "ZH-HANS";
            input.glossary = {true, {}, {{0, "stone", "石头"}}};
            OpenAI::Codec codec(input, route);
            auto terms = call("glossary", {{"terms", QJsonArray{}}});
            const auto missingId = codec.complete(response({terms}));
            QVERIFY(std::holds_alternative<Inference::Failure>(missingId));
            QCOMPARE(QString(std::get<Inference::Failure>(missingId).reason), "invalid_glossary_call");
            QCOMPARE(codec.plan().stage, Inference::Stage::Discovery);

            terms["call_id"] = "terms";
            const auto discovery = codec.complete(response({terms}));
            QVERIFY(std::holds_alternative<Inference::ToolReply>(discovery));
            const auto before = codec.requestBody();
            QCOMPARE(before["input"].toArray().size(), 3);
            const auto wrong = call("write_translation", {{"translation", "石块"}});
            const auto correction = codec.complete(response({wrong}));
            QVERIFY(std::holds_alternative<Inference::Correction>(correction));
            const auto after = codec.requestBody();
            QCOMPARE(after["input"], before["input"]);
            QCOMPARE(after["tools"], before["tools"]);
            QVERIFY(after["instructions"] != before["instructions"]);
            QVERIFY(std::holds_alternative<LookupOutput>(codec.complete(response({translation()}))));
        }
    }

    void imageHistoryWithCheckpointsAndReview()
    {
        for (const auto route : {OpenAI::Route::ApiKey, OpenAI::Route::ChatGpt}) {
            InferenceInput input;
            input.jpeg = "sample";
            input.language = "ZH-HANS";
            input.policy.sequentialThinking = true;
            input.policy.loopConfirm = true;
            OpenAI::Codec codec(input, route);
            auto send = [&](const QString &name, const QString &id, QJsonObject args) {
                auto item = call(name, args);
                item["call_id"] = id;
                if (route == OpenAI::Route::ChatGpt)
                    item["namespace"] = "underlined";
                return codec.complete(response({item}));
            };
            const auto original = codec.requestBody()["input"][0];
            QCOMPARE(original["content"][1]["type"].toString(), "input_image");
            auto step = send("sequential_thinking", "thought", {{"thought", "Photo label"}, {"thoughtNumber", 1},
                             {"totalThoughts", 1}, {"nextThoughtNeeded", false}});
            QVERIFY(std::holds_alternative<Inference::ToolReply>(step));
            QCOMPARE(codec.requestBody()["input"][0], original);
            auto draft = send("write_translation", "draft", {{"translation", "标签"}});
            QVERIFY(std::holds_alternative<Inference::ToolReply>(draft));
            const auto body = codec.requestBody();
            QCOMPARE(body["input"].toArray().size(), 5);
            QCOMPARE(body["input"][0], original);
            QCOMPARE(body["input"][2]["call_id"].toString(), "thought");
            QCOMPARE(body["input"][4]["call_id"].toString(), "draft");
            QCOMPARE(body["tool_choice"].toString(), "required");
            QVERIFY(body["parallel_tool_calls"].toBool());
            const auto output = QJsonDocument::fromJson(body["input"][4]["output"].toString().toUtf8());
            const auto result = send("confirm-uuid", "confirm", {{"uuid", output["uuid"]}});
            QVERIFY(std::holds_alternative<LookupOutput>(result));
            QCOMPARE(std::get<LookupOutput>(result).translation, "标签");
        }
    }

    void parallelEditHistory()
    {
        for (const auto route : {OpenAI::Route::ApiKey, OpenAI::Route::ChatGpt}) {
            InferenceInput input;
            input.policy.loopConfirm = true;
            input.language = "ZH-HANS";
            OpenAI::Codec codec(input, route);
            const auto tool = [&](const QString &name, const QString &id, const QJsonObject &args) {
                auto item = call(name, args);
                item["call_id"] = id;
                if (route == OpenAI::Route::ChatGpt)
                    item["namespace"] = "underlined";
                return item;
            };
            QVERIFY(!codec.requestBody()["parallel_tool_calls"].toBool());
            const auto saved = codec.complete(response({tool("write_translation", "draft", {{"translation", "山和水"}})}));
            const auto parent = std::get<Inference::ToolReply>(saved).output["uuid"];
            const auto before = codec.requestBody();
            QVERIFY(before["parallel_tool_calls"].toBool());
            const auto edit = [&](const QString &id, const QString &oldText, const QString &newText) {
                const QJsonObject patch{{"old", oldText}, {"new", newText}, {"occurrence", 0}};
                return tool("edit-uuid", id, {{"uuid", parent}, {"edits", QJsonArray{patch}}});
            };
            const auto first = edit("a", "山", "青山");
            const auto second = edit("b", "水", "绿水");
            for (const auto &id : {QString{}, QString("b")}) {
                auto invalid = first;
                invalid["call_id"] = id;
                const auto failure = codec.complete(response({invalid, second}));
                QVERIFY(std::holds_alternative<Inference::Failure>(failure));
                QCOMPARE(codec.requestBody()["input"], before["input"]);
                QCOMPARE(codec.plan().reviewDraft, "山和水");
            }
            const QJsonObject reasoning{{"type", "reasoning"}, {"id", "r"}};
            const auto edited = codec.complete(response({reasoning, first, second}));
            QVERIFY(std::holds_alternative<Inference::ToolReply>(edited));
            const auto history = codec.requestBody()["input"].toArray();
            QCOMPARE(history.size(), 8);
            QCOMPARE(history[3].toObject(), reasoning);
            QCOMPARE(history[4].toObject(), first);
            QCOMPARE(history[5].toObject(), second);
            const auto child = std::get<Inference::ToolReply>(edited).output;
            QCOMPARE(child["parent_uuid"], parent);
            QCOMPARE(child["remaining_calls"].toInt(), Inference::DraftHistory::maxTurns - 2);
            for (int i = 6; i < 8; ++i) {
                QCOMPARE(history[i]["type"].toString(), "function_call_output");
                QCOMPARE(history[i]["call_id"], history[i - 2]["call_id"]);
                QCOMPARE(QJsonDocument::fromJson(history[i]["output"].toString().toUtf8()).object(), child);
            }
            const auto confirmed = codec.complete(response({tool("confirm-uuid", "done", {{"uuid", child["uuid"]}})}));
            QVERIFY(std::holds_alternative<LookupOutput>(confirmed));
            QCOMPARE(std::get<LookupOutput>(confirmed).translation, "青山和绿水");
        }
    }

    void resumeInterruptedReview()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation data) { last = data; });
        QSignalSpy measured(&session, &Session::measured);
        QSignalSpy translated(&session, &Session::translated);
        auto config = settings();
        config.translationPolicy.loopConfirm = true;
        session.begin(CaptureMode::Text, config);
        capture.select("stone");
        const auto send = [&](QJsonObject item, const QString &id) {
            item["call_id"] = id;
            network.reply->respond(frame({{"type", "response.completed"}, {"response", response({item}).object()}}));
        };
        const auto output = [&] {
            const auto input = QJsonDocument::fromJson(network.body)["input"].toArray();
            return QJsonDocument::fromJson(input.last()["output"].toString().toUtf8());
        };
        send(translation(), "write");
        const auto parent = output()["uuid"];
        QVERIFY(parent.isString());
        const auto review = network.body;
        network.reply->chunk(frame({{"type", "response.output_item.added"}, {"item", call("edit-uuid", {})}})
                             + "data: {\"type\":");
        network.reply->fail(QNetworkReply::OperationCanceledError);
        QVERIFY(last.state == ResultState::Preview && !last.retryable);
        QCOMPARE(last.content, "石头");
        QVERIFY(last.progress.join(" ").contains("result.retryReview"));
        QVERIFY(measured.isEmpty() && translated.isEmpty());
        network.reply = nullptr;
        QTRY_VERIFY(network.reply);
        QCOMPARE(network.body, review);

        const QJsonObject edit{{"old", "石头"}, {"new", "石块"}, {"occurrence", 0}};
        send(call("edit-uuid", {{"uuid", parent}, {"edits", QJsonArray{edit}}}), "edit");
        const auto child = output()["uuid"];
        QCOMPARE(output()["parent_uuid"], parent);
        QCOMPARE(output()["remaining_calls"].toInt(), Inference::DraftHistory::maxTurns - 2);
        QCOMPARE(last.content, "石块");
        const auto confirmation = network.body;

        // A successful edit starts a new retry budget. Neither an early EOF nor
        // a gateway error may replay the edit or consume another review turn.
        network.reply->respond(frame({{"type", "response.created"}}));
        network.reply = nullptr;
        QTRY_VERIFY(network.reply);
        QCOMPARE(network.body, confirmation);
        network.reply->respond({}, 504);
        network.reply = nullptr;
        QTRY_VERIFY(network.reply);
        QCOMPARE(network.body, confirmation);
        QVERIFY(measured.isEmpty() && translated.isEmpty());
        network.reply->fail(QNetworkReply::TimeoutError);
        QVERIFY(last.state == ResultState::Failed && last.retryable);
        QVERIFY(last.content.contains("error.reviewPaused"));
        QCOMPARE(measured.size(), 1);
        const auto failed = measured.first().first().value<RequestUsage>();
        QCOMPARE(failed.requests, 6);
        QCOMPARE(failed.failureReason, "timeout");
        QVERIFY(failed.failed && translated.isEmpty());

        session.retry();
        QCOMPARE(network.body, confirmation);
        QVERIFY(last.state == ResultState::Preview && !last.retryable);
        QCOMPARE(last.content, "石块");
        send(call("confirm-uuid", {{"uuid", child}}), "confirm");
        QVERIFY(last.state == ResultState::Complete);
        QCOMPARE(last.content, "石块");
        QCOMPARE(translated.size(), 1);
        QCOMPARE(measured.size(), 2);
        const auto resumed = measured.last().first().value<RequestUsage>();
        QCOMPARE(resumed.requests, 1);
        QCOMPARE(resumed.sent, confirmation.size());
        QVERIFY(!resumed.failed && !resumed.failureReason);
    }

    void cancelReviewBackoff()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        auto config = settings();
        config.translationPolicy.loopConfirm = true;
        session.begin(CaptureMode::Text, config);
        capture.select("stone");
        auto draft = translation();
        draft["call_id"] = "write";
        network.reply->respond(response({draft}).toJson());
        network.reply->fail(QNetworkReply::RemoteHostClosedError);
        session.dismiss();
        network.reply = nullptr;
        QTest::qWait(1200);
        QVERIFY(!network.reply);
    }

    void imageTranslation()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        Presentation latest{};
        RequestUsage usage;
        connect(&session, &Session::present, this, [&](Presentation data) { latest = data; });
        connect(&session, &Session::measured, this, [&](RequestUsage data) { usage = data; });

        const QByteArray jpeg = QByteArray::fromHex("ffd8ff00f1ffd9");
        session.begin(CaptureMode::Image, settings());
        emit capture.reading(capture.current, {});
        emit capture.imageReady(capture.current, jpeg);
        const auto request = QJsonDocument::fromJson(network.body);
        const auto parts = request["input"][0]["content"].toArray();
        QCOMPARE(parts.size(), 2);
        QCOMPARE(parts[0]["type"].toString(), "input_text");
        QCOMPARE(parts[1]["type"].toString(), "input_image");
        QCOMPARE(parts[1]["image_url"].toString().toLatin1(), "data:image/jpeg;base64," + jpeg.toBase64());
        QCOMPARE(request["tools"].toArray().size(), 2);
        QCOMPARE(request["tools"][0]["name"].toString(), "write_translation");
        QVERIFY(!request["store"].toBool() && !latest.switchable);
        auto *first = network.reply;
        session.toggle();
        QCOMPARE(network.reply, first);
        first->respond("{}", 503);
        QVERIFY(latest.retryable);
        session.retry();
        QVERIFY(first != network.reply);
        QCOMPARE(QJsonDocument::fromJson(network.body), request);
        network.reply->respond(response({translation()}).toJson());
        QCOMPARE(latest.content, "石头");
        QVERIFY(!latest.switchable && usage.imageTranslated);
        QCOMPARE(usage.characters, 0);

        InferenceInput input;
        input.jpeg = jpeg;
        const auto chat = OpenAI::Codec(input, OpenAI::Route::ChatGpt).requestBody();
        QCOMPARE(chat["input"][0]["content"].toArray(), parts);
        QCOMPARE(chat["tools"][0]["name"].toString(), "underlined");

        session.begin(CaptureMode::Ocr, settings());
        capture.select("stone");
        QCOMPARE(QJsonDocument::fromJson(network.body)["input"].toString(), "stone");
        QVERIFY(latest.switchable);
    }

    void imageInputRequiresExplicitSupport()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        const QByteArray image("image");
        auto config = settings();
        session.begin(CaptureMode::Image, config);
        const auto stale = capture.current;
        emit capture.reading(stale, {});
        session.begin(CaptureMode::Ocr, config);
        emit capture.reading(capture.current, {});
        emit capture.imageReady(stale, image);
        emit capture.imageReady(capture.current, image);
        QVERIFY(!network.reply);
        config.translator = "deepl-free";
        config.apiKeys["DEEPL_AUTH_KEY"] = "test";
        session.begin(CaptureMode::Image, config);
        QCOMPARE(capture.current, stale + 1);
        Lookup query{View::Translation, {}, config};
        query.jpeg = image;
        QVERIFY(!factory.create(query));
        query.settings = settings();
        query.view = View::Dictionary;
        QVERIFY(!factory.create(query));
        QVERIFY(!network.reply);
    }

    void requestUsage()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        QList<RequestUsage> records;
        connect(&session, &Session::measured, this, [&](RequestUsage usage) { records << usage; });
        session.begin(CaptureMode::Text, settings());
        capture.select("stone🌱");
        const auto sent = network.body.size();
        auto data = response({translation(), dictionary()}).object();
        data.insert("usage", QJsonObject{{"input_tokens", 21}, {"output_tokens", 19}, {"total_tokens", 40}});
        const auto bytes = QJsonDocument(data).toJson();
        network.reply->header("x-ratelimit-limit-requests", "100");
        network.reply->header("x-ratelimit-remaining-requests", "75");
        network.reply->header("x-ratelimit-limit-tokens", "12000");
        network.reply->header("x-ratelimit-remaining-tokens", "9500");
        network.reply->respond(bytes);
        session.toggle();
        session.toggle();
        QCOMPARE(records.size(), 1);
        const auto entry = records.first();
        QCOMPARE(entry.service, "openai-responses");
        QCOMPARE(entry.characters, 6);
        QVERIFY(entry.dictionary && !entry.failed);
        QCOMPARE(entry.sent, sent);
        QCOMPARE(entry.received, bytes.size());
        QCOMPARE(entry.tokens, 40);
        QCOMPARE(entry.quotas.requests.used, 25);
        QCOMPARE(entry.quotas.tokens.limit, 12000);
        QCOMPARE(entry.quotas.tokens.used, 2500);

        session.begin(CaptureMode::Text, settings());
        capture.select("cancelled");
        session.dismiss();
        QCOMPARE(records.size(), 1);
        session.begin(CaptureMode::Ocr, settings());
        capture.select("another");
        network.reply->header("x-ratelimit-limit-requests", "10");
        network.reply->header("x-ratelimit-remaining-requests", "0");
        network.reply->header("x-ratelimit-limit-tokens", "invalid");
        network.reply->respond("{}", 429);
        QCOMPARE(records.size(), 2);
        const auto failure = records.last();
        QVERIFY(failure.failed && !failure.dictionary);
        QCOMPARE(failure.characters, 0);
        QCOMPARE(failure.received, 2);
        QCOMPARE(failure.tokens, -1);
        QCOMPARE(failure.quotas.requests.used, 10);
        QCOMPARE(failure.quotas.tokens.used, -1);
    }

    void twoToolsOneRequest()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        QSignalSpy count(&session, &Session::translated);
        Presentation latest{};
        connect(&session, &Session::present, this, [&](Presentation value) { latest = value; });
        session.begin(CaptureMode::Text, settings());
        capture.select("stone");
        QVERIFY(network.reply);
        QCOMPARE(network.operation, QNetworkAccessManager::PostOperation);
        QCOMPARE(network.request.url().path(), "/v1/responses");
        QCOMPARE(network.request.rawHeader("Authorization"), "Bearer test");
        const auto body = QJsonDocument::fromJson(network.body).object();
        QCOMPARE(body["input"].toString(), "stone");
        QCOMPARE(body["store"], QJsonValue(false));
        QVERIFY(body["stream"].toBool());
        QCOMPARE(body["reasoning"]["summary"].toString(), "auto");
        QVERIFY(body["reasoning"]["effort"].isUndefined());
        QCOMPARE(body["tool_choice"].toString(), "required");
        QVERIFY(body["parallel_tool_calls"].toBool());
        const auto tools = body["tools"].toArray();
        QCOMPARE(tools.size(), 3);
        QCOMPARE(tools.at(0)["name"].toString(), "write_translation");
        QCOMPARE(tools.at(1)["name"].toString(), "write_dictionary");
        for (const QJsonValue tool : tools) {
            QCOMPARE(tool["type"].toString(), "function");
            QVERIFY(tool["strict"].toBool());
            const auto schema = tool["parameters"].toObject();
            QCOMPARE(schema["additionalProperties"], QJsonValue(false));
            QCOMPARE(schema["required"].toArray().size(), schema["properties"].toObject().size());
        }
        const auto sense = tools.at(1)["parameters"]["properties"]["senses"]["items"];
        QCOMPARE(sense["additionalProperties"], QJsonValue(false));
        QCOMPARE(sense["required"].toArray().size(), 4);

        auto *first = network.reply;
        first->respond(response({QJsonObject{{"type", "reasoning"}}, dictionary(), message(), translation()}).toJson());
        QCOMPARE(latest.content, "石头");
        QVERIFY(latest.entries.isEmpty());
        session.toggle();
        QCOMPARE(latest.view, View::Dictionary);
        QCOMPARE(latest.entries.size(), 1);
        const auto entry = latest.entries.first();
        QCOMPARE(entry.term, "stone");
        QCOMPARE(entry.pronunciation, "/stəʊn/");
        QCOMPARE(entry.collocations, QStringList{"precious stone"});
        QCOMPARE(entry.senses.first().partOfSpeech, "名词");
        QCOMPARE(entry.senses.first().definition, "石块");
        QCOMPARE(entry.senses.first().exampleTranslation, "一块光滑的石头");
        session.toggle();
        QCOMPARE(latest.content, "石头");
        QCOMPARE(count.count(), 1);
        QCOMPARE(network.reply, first);
    }

    void retryCombinedRequest()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        session.begin(CaptureMode::Text, settings());
        capture.select("stone");
        const auto body = network.body;
        auto *first = network.reply;
        first->fail(QNetworkReply::RemoteHostClosedError);
        session.retry();
        QVERIFY(network.reply != first);
        QCOMPARE(network.body, body);
        auto *retry = network.reply;
        retry->respond({}, 401);
        session.retry();
        QCOMPARE(network.reply, retry);
    }

    void missingToolIsRequestedOnDemand()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        Presentation latest{};
        connect(&session, &Session::present, this, [&](Presentation value) { latest = value; });
        session.begin(CaptureMode::Text, settings());
        capture.select("stone");
        network.reply->respond(response({translation()}).toJson());
        QCOMPARE(latest.content, "石头");
        session.toggle();
        const auto body = QJsonDocument::fromJson(network.body).object();
        QCOMPARE(body["tools"].toArray().size(), 1);
        QCOMPARE(body["tool_choice"]["name"].toString(), "write_dictionary");
        QCOMPARE(body["parallel_tool_calls"], QJsonValue(false));
        network.reply->respond(response({dictionary()}).toJson());
        QCOMPARE(latest.entries.first().term, "stone");
        session.toggle();
        QCOMPARE(latest.content, "石头");
    }

    void switchWhileWaiting()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        Presentation latest{};
        connect(&session, &Session::present, this, [&](Presentation value) { latest = value; });
        session.begin(CaptureMode::Text, settings());
        capture.select("stone");
        auto *combined = network.reply;
        session.toggle();
        QCOMPARE(network.reply, combined);
        QVERIFY(!combined->aborted);
        combined->respond(response({translation(), dictionary()}).toJson());
        QCOMPARE(latest.view, View::Dictionary);
        QCOMPARE(latest.entries.first().term, "stone");
        session.toggle();
        QCOMPARE(latest.content, "石头");
        QCOMPARE(network.reply, combined);
    }

    void missingTranslationRetriedOnce()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        Presentation latest{};
        connect(&session, &Session::present, this, [&](Presentation value) { latest = value; });
        session.begin(CaptureMode::Text, settings());
        capture.select("stone");
        auto *combined = network.reply;
        combined->respond(response({dictionary()}).toJson());
        auto *retry = network.reply;
        QVERIFY(retry != combined);
        const auto body = QJsonDocument::fromJson(network.body).object();
        QCOMPARE(body["tool_choice"].toString(), "required");
        QCOMPARE(body["tools"][1]["name"].toString(), "append_translation");
        retry->respond(response({message()}).toJson());
        QVERIFY(latest.state == ResultState::Failed);
        session.toggle();
        QCOMPARE(latest.entries.first().term, "stone");
        QCOMPARE(network.reply, retry);
    }

    void mixedProviders()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        Lookup lookup{View::Translation, "stone", settings()};
        lookup.settings.dictionary = "free-dictionary";
        auto request = factory.create(lookup);
        QVERIFY(request);
        (*request)->start();
        const auto body = QJsonDocument::fromJson(network.body).object();
        QCOMPARE(body["tools"].toArray().size(), 2);
        QCOMPARE(body["tool_choice"].toString(), "required");
        QCOMPARE(body["tools"][1]["name"].toString(), "append_translation");
        QSignalSpy finished(request->get(), &Requester::finished);
        network.reply->respond(response({dictionary()}).toJson());
        QCOMPARE(finished.count(), 1);
        QVERIFY(!finished.first().first().value<LookupResult>());
        lookup.settings.apiKeys.clear();
        QVERIFY(!factory.create(lookup));
    }

    void streamingTranslation()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        auto config = settings();
        config.reasoningEfforts = {{"openai-responses", "high"}, {"chatgpt", "low"}};
        config.baseUrls["openai-responses"] = "https://gateway.example/v1";
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation data) { last = data; });
        QSignalSpy measured(&session, &Session::measured);
        QSignalSpy translated(&session, &Session::translated);
        session.begin(CaptureMode::Text, config);
        capture.select("stone");
        QCOMPARE(network.request.url(), QUrl("https://gateway.example/v1/responses"));
        const auto body = QJsonDocument::fromJson(network.body);
        QCOMPARE(body["reasoning"]["effort"].toString(), "high");
        QCOMPARE(body["reasoning"]["summary"].toString(), "auto");
        QVERIFY(body["stream"].toBool() && !body["store"].toBool());
        auto *reply = network.reply;
        reply->header("x-ratelimit-limit-requests", "10");
        reply->header("x-ratelimit-remaining-requests", "7");
        const auto push = [reply](const QJsonObject &event) { reply->chunk(frame(event)); };
        push({{"type", "response.output_item.added"}, {"item", QJsonObject{{"type", "reasoning"}}}});
        QVERIFY(last.state == ResultState::Waiting && last.content.isEmpty());
        QCOMPARE(last.progress, QStringList{"result.thinking"});
        push({{"type", "response.reasoning_text.delta"}, {"delta", "private"}});
        QCOMPARE(last.progress, QStringList{"result.thinking"});
        push({{"type", "response.reasoning_summary_text.delta"}, {"delta", "\n **Refin"}});
        push({{"type", "response.reasoning_summary_text.delta"}, {"delta", "ing context** Inline body\n\nBody"}});
        push({{"type", "response.reasoning_summary_part.done"}});
        QCOMPARE(last.progress, QStringList{"result.thinking Refining context"});
        push({{"type", "response.reasoning_summary_text.delta"}, {"summary_index", 1}, {"delta", "Context"}});
        QCOMPARE(last.progress, QStringList{"result.thinking Context"});
        push({{"type", "response.reasoning_summary_text.done"}, {"summary_index", 1}, {"text", "## Context\nBody"}});
        QCOMPARE(last.progress, QStringList{"result.thinking Context"});
        push({{"type", "response.output_text.delta"}, {"delta", "Draft"}});
        QCOMPARE(last.content, "Draft");
        const auto announce = [&](int index, const QString &name) {
            push({{"type", "response.output_item.added"}, {"output_index", index},
                  {"item", QJsonObject{{"type", "function_call"}, {"name", name},
                                       {"id", QString::number(index)}, {"arguments", ""}}}});
        };
        announce(1, "write_dictionary");
        announce(2, "write_translation");
        const auto progress = last.progress;
        QCOMPARE(progress.size(), 3);
        QVERIFY(progress[1].endsWith("write_dictionary"));
        QVERIFY(progress[2].endsWith("write_translation"));
        const auto delta = [](int index, const QString &fragment) {
            return QJsonObject{{"type", "response.function_call_arguments.delta"},
                               {"output_index", index}, {"item_id", QString::number(index)}, {"delta", fragment}};
        };
        push(delta(1, "dictionary private arguments"));
        QCOMPARE(last.content, "Draft");
        const auto part = frame(delta(2, " { \"translation\" : \"初稿\\"));
        const auto split = part.indexOf("稿") + 1;
        reply->chunk(part.left(split));
        QCOMPARE(last.content, "Draft");
        reply->chunk(part.mid(split));
        QCOMPARE(last.content, "初稿");
        push(delta(2, "n\\\"A\\\"\\uD83D\\uD"));
        QCOMPARE(last.content, "初稿\n\"A\"");
        session.toggle();
        QVERIFY(last.state == ResultState::Waiting && last.view == View::Dictionary);
        QVERIFY(last.progress.isEmpty());
        push(delta(2, "E00"));
        QVERIFY(last.state == ResultState::Waiting && last.view == View::Dictionary);
        session.toggle();
        QCOMPARE(last.content, "初稿\n\"A\"😀");
        QCOMPARE(last.progress, progress);
        QVERIFY(last.state == ResultState::Preview);
        push(delta(1, "\"}"));
        QCOMPARE(last.content, "初稿\n\"A\"😀");
        push({{"type", "response.function_call_arguments.done"}, {"output_index", 2},
              {"arguments", R"({"translation":"临时译文"})"}});
        QCOMPARE(last.content, "临时译文");
        push({{"type", "response.output_item.done"}, {"output_index", 2},
              {"item", QJsonObject{{"type", "function_call"}, {"name", "write_translation"}, {"id", "2"}}}});
        QCOMPARE(last.content, "临时译文");
        QVERIFY(last.state == ResultState::Preview && measured.isEmpty() && translated.isEmpty());

        auto final = response({dictionary(), translation()}).object();
        final["usage"] = QJsonObject{{"total_tokens", 150}};
        reply->chunk(frame({{"type", "response.completed"}, {"response", final}}));
        QVERIFY(last.state == ResultState::Complete);
        QVERIFY(last.progress.isEmpty());
        QCOMPARE(last.content, "石头");
        QCOMPARE(measured.size(), 1);
        QCOMPARE(translated.size(), 1);
        const auto usage = measured.first().first().value<RequestUsage>();
        QCOMPARE(usage.tokens, 150);
        QCOMPARE(usage.quotas.requests.used, 3);
        session.toggle();
        QCOMPARE(last.entries.first().term, "stone");
        session.toggle();
        QCOMPARE(last.content, "石头");
        QCOMPARE(network.reply, reply);
    }

    void progressWithoutDraft()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        auto config = settings();
        config.translationPolicy.sourceTolerance = "strict";
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation data) { last = data; });
        session.begin(CaptureMode::Text, config);
        capture.select("stone");
        const auto push = [&](QJsonObject event) { network.reply->chunk(frame(event)); };
        const auto summary = QJsonObject{{"type", "summary_text"}, {"text", "**Checking**\n\nDetails"}};
        push({{"type", "response.output_item.done"}, {"item", QJsonObject{{"type", "reasoning"},
              {"summary", QJsonArray{summary}}, {"encrypted_content", "private"}}}});
        QCOMPARE(last.progress, QStringList{"result.thinking Checking"});
        push({{"type", "response.reasoning_summary_part.done"}, {"part", QJsonObject{{"text", "Adapting"}}}});
        QCOMPARE(last.progress, QStringList{"result.thinking Adapting"});
        push({{"type", "response.output_item.added"}, {"item", call("private", {})}});
        QCOMPARE(last.progress.size(), 1);
        push({{"type", "response.output_item.added"}, {"output_index", 1}, {"item", translation()}});
        push({{"type", "response.output_text.delta"}, {"delta", "not a translation"}});
        push({{"type", "response.function_call_arguments.done"}, {"output_index", 1},
              {"arguments", R"({"translation":"private"})"}});
        push({{"type", "response.output_item.done"}, {"output_index", 1}, {"item", translation()}});
        QVERIFY(last.state == ResultState::Waiting && last.content.isEmpty());
        QCOMPARE(last.progress.size(), 2);
        QVERIFY(last.progress.last().endsWith("write_translation"));
        network.reply->respond({});
        QVERIFY(last.state == ResultState::Failed && last.progress.isEmpty());
        session.retry();
        QVERIFY(last.progress.isEmpty());
        push({{"type", "response.output_item.added"}, {"item", translation()}});
        QVERIFY(last.progress.last().endsWith("write_translation"));
        push({{"type", "response.completed"}, {"response", response({translation()}).object()}});
        QCOMPARE(last.content, "石头");
        QVERIFY(last.progress.isEmpty());
    }

    void unsupportedSummary()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        auto config = settings();
        config.reasoningEfforts[config.translator] = "high";
        QSignalSpy measured(&session, &Session::measured);
        const auto start = [&] {
            session.begin(CaptureMode::Text, config);
            capture.select("stone");
        };
        start();
        auto *first = network.reply;
        const auto problem = R"({"error":{"code":"unsupported_parameter","param":"reasoning.summary"}})";
        first->respond(problem, 400);
        QVERIFY(first != network.reply && measured.isEmpty());
        const auto retry = QJsonDocument::fromJson(network.body);
        QCOMPARE(retry["reasoning"]["effort"].toString(), "high");
        QVERIFY(retry["reasoning"]["summary"].isUndefined());
        network.reply->respond(response({translation()}).toJson());
        QCOMPARE(measured.size(), 1);
        QCOMPARE(measured[0][0].value<RequestUsage>().requests, 2);
        QVERIFY(!measured[0][0].value<RequestUsage>().failed);
        start();
        network.reply->respond(problem, 422);
        network.reply->respond(frame({{"type", "error"}, {"param", "reasoning.summary"}}));
        QCOMPARE(measured.size(), 2);
        QVERIFY(measured[1][0].value<RequestUsage>().failed);
        config.reasoningEfforts[config.translator] = "none";
        start();
        QVERIFY(QJsonDocument::fromJson(network.body)["reasoning"]["summary"].isUndefined());
    }

    void discardDrafts()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation data) { last = data; });
        QSignalSpy translated(&session, &Session::translated);
        auto config = settings();
        config.dictionary = "free-dictionary";
        config.reasoningEfforts["openai-responses"] = "low";
        session.begin(CaptureMode::Text, config);
        capture.select("stone");
        QCOMPARE(QJsonDocument::fromJson(network.body)["reasoning"]["effort"].toString(), "low");
        const auto draft = frame({{"type", "response.output_text.delta"}, {"delta", "discard me"}});
        network.reply->chunk(draft);
        QVERIFY(last.state == ResultState::Preview);
        network.reply->respond({});
        QVERIFY(last.state == ResultState::Failed && last.retryable);
        session.retry();
        QVERIFY(last.state == ResultState::Waiting && last.content != "discard me");
        network.reply->chunk(draft);
        network.reply->respond(frame({{"type", "response.completed"}, {"response", response({message()}).object()}}));
        QVERIFY(last.state == ResultState::Failed && translated.isEmpty());
        session.begin(CaptureMode::Text, config);
        capture.select("another");
        auto *cancelled = network.reply;
        cancelled->chunk(draft);
        session.dismiss();
        QVERIFY(cancelled->aborted);
        session.begin(CaptureMode::Text, config);
        capture.select("new");
        cancelled->chunk(draft);
        QVERIFY(last.state == ResultState::Waiting && last.content != "discard me");
        network.reply->chunk(draft);
        network.reply->respond(frame({{"type", "response.failed"}, {"response", QJsonObject{
                                 {"error", QJsonObject{{"code", "rate_limit_exceeded"}}}}}}));
        QVERIFY(last.state == ResultState::Failed && translated.isEmpty());
        QCOMPARE(last.content, "error.quota");
        session.begin(CaptureMode::Text, config);
        capture.select("another");
        network.reply->respond(R"({"error":{"code":"unsupported_value","param":"reasoning.effort"}})", 400);
        QVERIFY(last.state == ResultState::Failed && !last.retryable);
        QCOMPARE(last.content, "error.reasoningEffort");
    }

    void invalidCalls()
    {
        const auto invalidResponse = [](const QJsonDocument &body) {
            InferenceInput input{};
            input.task = InferenceTask::Both;
            OpenAI::Codec codec(input, OpenAI::Route::ApiKey);
            return std::holds_alternative<Inference::Failure>(codec.complete(body));
        };
        const auto rejected = [&](const QJsonArray &items) {
            return invalidResponse(response(items));
        };
        QVERIFY(rejected({}));
        QVERIFY(rejected({message()}));
        QVERIFY(rejected({translation(), translation()}));
        QVERIFY(rejected({dictionary(), dictionary()}));
        QVERIFY(rejected({call("other", {})}));
        QVERIFY(rejected({call("write_translation", {{"translation", "  "}})}));
        QVERIFY(rejected({call("write_translation", {{"translation", 42}})}));
        QVERIFY(rejected({call("write_translation", {{"translation", "ok"}, {"extra", true}})}));
        auto invalid = dictionary();
        invalid["arguments"] = "{";
        QVERIFY(rejected({invalid}));
        invalid["arguments"] = R"({"term":"stone","pronunciation":"","senses":[],"collocations":[]})";
        QVERIFY(rejected({invalid}));
        invalid["arguments"] = R"({"term":"stone","pronunciation":"","senses":[{"definition":"石头"}],"collocations":[]})";
        QVERIFY(rejected({invalid}));
        invalid = translation();
        invalid["status"] = "incomplete";
        QVERIFY(rejected({invalid}));
        auto partial = response({translation()}).object();
        partial["status"] = "incomplete";
        QVERIFY(invalidResponse(QJsonDocument(partial)));
    }
};

QTEST_GUILESS_MAIN(ResponsesTests)
#include "test_responses.moc"
