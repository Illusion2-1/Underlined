#include "support/fakes.h"
#include "support/fakenetwork.h"
#include "services/network/http.h"
#include "services/providers.h"
#include <QtTest>

static auto recordInputs(QList<InferenceInput> &inputs)
{
    return [&inputs](const InferenceInput &input) {
        inputs << input;
        return std::unique_ptr<Requester>(new FakeRequester);
    };
}

static Settings deepLSettings()
{
    Settings settings{"deepl-free", "free-dictionary"};
    settings.apiKeys = {{"DEEPL_AUTH_KEY", "test"}, {"OPENAI_API_KEY", "other"}};
    return settings;
}

class Tests : public QObject
{
    Q_OBJECT
private slots:
    void modelCatalogs()
    {
        FakeNetwork network;
        const auto factory = makeApiFactory(network);
        const auto base = parseBaseUrl("https://proxy.example/llm/v1");
        const auto openai = factory.catalog().find(View::Translation, "openai-responses")->models;
        const auto gemini = factory.catalog().find(View::Translation, "gemini")->models;
        QVERIFY(openai && gemini);
        openai->load(base, "secret", false);
        QCOMPARE(network.operation, QNetworkAccessManager::GetOperation);
        QCOMPARE(network.request.url(), QUrl("https://proxy.example/llm/v1/models"));
        QCOMPARE(network.request.rawHeader("Authorization"), "Bearer secret");
        QVERIFY(!network.request.hasRawHeader("x-goog-api-key"));
        auto *old = network.reply;
        openai->load(base, "next", false);
        QVERIFY(old->aborted);
        old->respond(R"({"data":[{"id":"stale"}]})");
        network.reply->respond(R"({"data":[{"id":"plain"},{"id":"custom","context_length":32000,
            "top_provider":{"max_completion_tokens":2048}}],"has_more":true,"last_id":"custom"})");
        QCOMPARE(network.request.url().query(), "after=custom");
        network.reply->respond(R"({"data":[{"id":"custom"},{"id":"extra","max_input_tokens":9000}]})");
        QCOMPARE(openai->state()["models"].toList().size(), 3);
        QCOMPARE(openai->find(base, "next", "plain").output, 0);
        QCOMPARE(openai->find(base, "next", "custom").context, 32000);
        QCOMPARE(openai->find(base, "next", "extra").input, 9000);
        QCOMPARE(openai->find(base, "secret", "custom").output, 0);
        QCOMPARE(openai->find(parseBaseUrl("https://other.example"), "next", "custom").output, 0);
        Lookup q{View::Translation, "source", {}};
        q.settings.translator = "openai-responses";
        q.settings.baseUrls[q.settings.translator] = base.toString();
        q.settings.apiKeys["OPENAI_API_KEY"] = "next";
        q.settings.model = "custom";
        auto request = factory.create(q);
        QVERIFY(request);
        (*request)->start();
        QCOMPARE(QJsonDocument::fromJson(network.body)["max_output_tokens"].toInt(), 2048);
        gemini->load(base, "google", false);
        QCOMPARE(network.request.rawHeader("x-goog-api-key"), "google");
        QVERIFY(!network.request.hasRawHeader("Authorization"));
        network.reply->respond(R"({"models":[{"name":"models/embed","supportedGenerationMethods":["embedContent"]}],
            "nextPageToken":"two"})");
        QCOMPARE(network.request.url().query(), "pageToken=two");
        network.reply->respond(R"({"models":[{"name":"models/flash","displayName":"Flash",
            "supportedGenerationMethods":["generateContent"],"inputTokenLimit":100000,"outputTokenLimit":4096}]})");
        QCOMPARE(gemini->state()["models"].toList().size(), 1);
        QCOMPARE(gemini->find(base, "google", "models/flash").input, 100000);
        QCOMPARE(gemini->find(base, "google", "flash").label, "Flash");
        q.settings.translator = "gemini";
        q.settings.baseUrls[q.settings.translator] = base.toString();
        q.settings.apiKeys["GEMINI_API_KEY"] = "google";
        q.settings.model = "flash";
        auto google = factory.create(q);
        QVERIFY(google);
        (*google)->start();
        QCOMPARE(QJsonDocument::fromJson(network.body)["generationConfig"]["maxOutputTokens"].toInt(), 4096);
        gemini->load(base, "google", true);
        network.reply->respond("{}", 503);
        QVERIFY(gemini->state()["failed"].toBool());
        QCOMPARE(gemini->find(base, "google", "flash").output, 4096);
        gemini->load(base, {}, false);
        QVERIFY(gemini->state()["models"].toList().isEmpty());
    }

    void streamContract_data()
    {
        QTest::addColumn<QString>("service");
        QTest::addColumn<QByteArray>("draft");
        QTest::newRow("responses") << QString("openai-responses")
            << QByteArray(R"({"type":"response.output_text.delta","delta":"part"})");
        QTest::newRow("gemini") << QString("gemini")
            << QByteArray(R"({"candidates":[{"content":{"parts":[{"text":"part"}]}}]})");
    }

    void streamContract()
    {
        QFETCH(QString, service);
        QFETCH(QByteArray, draft);
        QFile version(QFINDTESTDATA("../../VERSION"));
        QVERIFY(version.open(QIODevice::ReadOnly));
        const auto expectedVersion = version.readAll().trimmed();
        QCoreApplication::setApplicationVersion(QString::fromLatin1(expectedVersion));
        FakeNetwork network;
        const auto factory = makeApiFactory(network);
        Lookup query{View::Translation, "source", {}};
        query.settings.translator = service;
        const auto *info = factory.catalog().find(View::Translation, service);
        QVERIFY(info);
        query.settings.apiKeys[info->keyEnv] = "test";
        auto request = factory.create(query);
        QVERIFY(request);
        QSignalSpy preview(request->get(), &Requester::preview);
        QSignalSpy done(request->get(), &Requester::finished);
        (*request)->start();
        auto *reply = network.reply;
        QCOMPARE(network.request.rawHeader("Accept"), "text/event-stream");
        QCOMPARE(network.request.rawHeader("User-Agent"), "Underlined/" + expectedVersion);
        QCOMPARE(network.request.rawHeader("Content-Type"), "application/json");
        QCOMPARE(Http::translationStream.deadlineMs, 0);
        QCOMPARE(network.request.transferTimeout(), 180000);
        QCOMPARE(network.request.attribute(QNetworkRequest::RedirectPolicyAttribute).toInt(),
                 int(QNetworkRequest::ManualRedirectPolicy));

        // Multi-line event split across reads, followed by a second event in the same read.
        reply->chunk(": keep-alive\r\ndata: {\r\nda");
        QVERIFY(preview.isEmpty());
        reply->chunk("ta: " + draft.mid(1) + "\r\n\r\ndata: " + draft + "\n\n");
        QCOMPARE(preview.size(), 1);
        QCOMPARE(preview.first().first().toString(), "partpart");
        QVERIFY(done.isEmpty());

        reply->chunk("data: invalid\n\ndata: " + draft + "\n\n");
        QCOMPARE(done.size(), 1);
        QVERIFY(!done.first().first().value<LookupResult>());
        QCOMPARE((*request)->usage().failureReason, "invalid_event");
        QVERIFY(reply->aborted);
        reply->respond("data: " + draft + "\n\n");
        QCOMPARE(done.size(), 1);
        QCOMPARE(preview.size(), 1);
    }

    void independentAdaptersWithSameId()
    {
        ApiFactory factory;
        QPointer<FakeRequester> translation, dictionary;
        QVERIFY(factory.addTranslation({"shared", "Translator"}, [&](const TranslationInput &) {
            translation = new FakeRequester;
            return std::unique_ptr<Requester>(translation.data());
        }));
        QVERIFY(factory.addDictionary({"shared", "Dictionary"}, [&](const DictionaryInput &) {
            dictionary = new FakeRequester;
            return std::unique_ptr<Requester>(dictionary.data());
        }));
        FakeCapture capture;
        Session session(capture, factory);
        session.begin(CaptureMode::Text, {"shared", "shared"});
        capture.select("stone");
        QVERIFY(translation && translation->started && !dictionary);
        QSignalSpy presentations(&session, &Session::present);
        emit translation->preview("unsupported");
        QVERIFY(presentations.isEmpty());
        session.toggle();
        QVERIFY(!translation && dictionary && dictionary->started);
    }

    void limitedInferenceCapabilities()
    {
        ApiFactory factory;
        QList<InferenceInput> inputs;
        const auto infer = recordInputs(inputs);
        const ApiInfo info{"limited", "Limited"};
        QVERIFY(!factory.addInference(info, infer, Capability::Translation | Capability::CombinedLookup));
        QVERIFY(!factory.addInference(info, infer, Capability::Dictionary | Capability::GlossaryResolution));
        QVERIFY(factory.catalog().services.isEmpty());
        QVERIFY(factory.addInference(info, infer, Capability::Translation | Capability::Dictionary));
        Settings settings{info.id, info.id};
        settings.reasoningEfforts[info.id] = "high";
        Lookup query{View::Translation, "stone", settings};
        query.glossary = {true, "private", {{0, "stone", "石头"}}};
        QVERIFY(factory.create(query));
        QCOMPARE(inputs.last().task, InferenceTask::Translation);
        QVERIFY(inputs.last().reasoningEffort.isEmpty());
        QVERIFY(!inputs.last().glossary.enabled && inputs.last().glossary.description.isEmpty());
        QVERIFY(inputs.last().glossary.matches.isEmpty());
        query.resolution = TermResolutionInput{"private", {"summary"}, "editor"};
        QVERIFY(!factory.create(query));
        QCOMPARE(inputs.size(), 1);

        FakeCapture capture;
        Session session(capture, factory);
        session.begin(CaptureMode::Text, settings);
        capture.select("stone");
        session.toggle();
        QCOMPARE(inputs.size(), 3);
        QCOMPARE(inputs.last().task, InferenceTask::Dictionary);
        QVERIFY(factory.addInference({"single", "Translation only"}, infer, Capability::Translation));
        QVERIFY(!factory.catalog().find(View::Dictionary, "single"));
        QVERIFY(factory.addDictionary({"single", "Independent"}, [](const DictionaryInput &) {
            return std::unique_ptr<Requester>(new FakeRequester);
        }));
        QVERIFY(!factory.catalog().capabilities(View::Dictionary, "single").testFlag(Capability::Inference));
    }

    void customAdapters()
    {
        ApiFactory factory;
        QList<InferenceInput> prompts;
        const auto infer = recordInputs(prompts);
        ApiInfo info{"other-model", "Other", "OTHER_KEY", "Other"};
        QVERIFY(factory.addInference(info, infer));
        QVERIFY(!factory.addInference(info, infer));
        QVERIFY(!factory.addTranslation(info, [](const TranslationInput &) {
            return std::unique_ptr<Requester>(new FakeRequester);
        }));
        QCOMPARE(factory.catalog().services.size(), 1);
        QCOMPARE(factory.catalog().count(View::Translation), 1);
        QCOMPARE(factory.catalog().count(View::Dictionary), 1);

        Lookup query{View::Translation, "stone", {}};
        query.settings.translator = query.settings.dictionary = info.id;
        query.settings.apiKeys = {{"OTHER_KEY", "selected"}, {"OPENAI_API_KEY", "unrelated"}};
        query.settings.model = "another-model";
        query.settings.sourceLanguage = "FR";
        query.settings.language = "JA";
        query.settings.reasoningEfforts[info.id] = "low";
        query.settings.translationPolicy.sequentialThinking = true;
        query.glossary.enabled = true;
        QVERIFY(factory.create(query));
        query.view = View::Dictionary;
        QVERIFY(factory.create(query));
        QCOMPARE(prompts.size(), 2);
        QCOMPARE(prompts.first().input, "stone");
        QCOMPARE(prompts.first().apiKey, "selected");
        QCOMPARE(prompts.first().model, "another-model");
        QCOMPARE(prompts.first().sourceLanguage, "FR");
        QCOMPARE(prompts.first().language, "JA");
        QCOMPARE(prompts.first().task, InferenceTask::Both);
        QCOMPARE(prompts.first().reasoningEffort, "low");
        QVERIFY(prompts.first().glossary.enabled && prompts.first().policy.sequentialThinking);
        QCOMPARE(prompts.last().task, InferenceTask::Dictionary);
        QVERIFY(prompts.last().reasoningEffort.isEmpty() && !prompts.last().glossary.enabled);
        QVERIFY(!prompts.last().policy.sequentialThinking);
        query.settings.dictionary = "unknown";
        QVERIFY(!factory.create(query));
        QCOMPARE(prompts.size(), 2);
    }

    void deepLSourceLanguage()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        auto settings = deepLSettings();
        settings.language = "FR";
        for (const auto *source : {"AUTO", "EN-US", "ZH-HANT", "JA"}) {
            settings.sourceLanguage = source;
            auto request = factory.create({View::Translation, "test", settings});
            QVERIFY(request);
            (*request)->start();
            const auto body = QJsonDocument::fromJson(network.body).object();
            QCOMPARE(body["target_lang"].toString(), "FR");
            if (settings.sourceLanguage == "AUTO")
                QVERIFY(!body.contains("source_lang"));
            else
                QCOMPARE(body["source_lang"].toString(), settings.sourceLanguage.left(2));
        }
    }

    void resolutionIsAnIndependentTask()
    {
        ApiFactory factory;
        QList<InferenceInput> inputs;
        const auto infer = recordInputs(inputs);
        QVERIFY(factory.addInference({"test", "Test"}, infer));
        QVERIFY(factory.addInference({"simple", "Simple"}, infer,
                                     Capability::Translation | Capability::GlossaryResolution));
        Settings settings{"test", "test"};
        settings.models["test"] = "translation-model";
        settings.reasoningEfforts["test"] = "high";
        Lookup query{View::Translation, "Eos", settings};
        query.resolution = TermResolutionInput{"Voyage", {"a ship"}, "editor"};
        QVERIFY(!query.wantsBoth(factory.translationCapabilities(settings.translator)));
        QVERIFY(factory.create(query));
        QCOMPARE(inputs.first().task, InferenceTask::Glossary);
        QCOMPARE(inputs.first().model, "editor");
        QCOMPARE(inputs.first().resolution.contexts, QStringList{"a ship"});
        QVERIFY(inputs.first().reasoningEffort.isEmpty());
        query.resolution->model.clear();
        query.resolution->reasoningEffort = "invalid";
        QVERIFY(factory.create(query));
        QCOMPARE(inputs.last().model, "translation-model");
        QVERIFY(inputs.last().reasoningEffort.isEmpty());
        query.settings.translator = "simple";
        query.resolution->reasoningEffort = "medium";
        QVERIFY(factory.create(query));
        QVERIFY(inputs.last().reasoningEffort.isEmpty());
        QVERIFY(inputs.last().resolution.reasoningEffort.isEmpty());
        query.view = View::Dictionary;
        QVERIFY(!factory.create(query));
        query.view = View::Translation;
        query.resolution->contexts.clear();
        QVERIFY(!factory.create(query));
        QCOMPARE(inputs.size(), 3);
    }

    void configurableBaseUrls()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        auto settings = deepLSettings();
        settings.dictionary = "openai-responses";
        settings.baseUrls = {{"deepl-free", " https://gateway.example/translate/v2/ "},
                             {"deepl-pro", "https://pro.example///"},
                             {"openai-responses", "http://127.0.0.1:8080/proxy/v1"}};
        const auto check = [&](View view, const QString &url, const QByteArray &auth) {
            auto request = factory.create({view, "stone", settings});
            QVERIFY(request);
            (*request)->start();
            QCOMPARE(network.request.url(), QUrl(url));
            QCOMPARE(network.request.rawHeader("Authorization"), auth);
        };
        check(View::Translation, "https://gateway.example/translate/v2/translate", "DeepL-Auth-Key test");
        check(View::Dictionary, "http://127.0.0.1:8080/proxy/v1/responses", "Bearer other");
        settings.translator = "deepl-pro";
        check(View::Translation, "https://pro.example/translate", "DeepL-Auth-Key test");
        settings.translator = "openai-responses";
        check(View::Translation, "http://127.0.0.1:8080/proxy/v1/responses", "Bearer other");
        settings.baseUrls[settings.translator] = "  ";
        check(View::Translation, "https://api.openai.com/v1/responses", "Bearer other");
        for (const auto *url : {"http://remote.example/v1", "ftp://example.com", "localhost:8000",
                                "https://user:pass@example.com", "https:///v1", "https://example.com?a=b",
                                "https://example.com/#frag", "https://example.com:0"}) {
            settings.baseUrls[settings.translator] = url;
            QVERIFY2(!factory.create({View::Translation, "stone", settings}), url);
        }
    }

    void retryNetworkFailures()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        Presentation latest{};
        connect(&session, &Session::present, this, [&](Presentation data) { latest = data; });
        RequestUsage usage;
        connect(&session, &Session::measured, this, [&](RequestUsage value) { usage = value; });
        session.begin(CaptureMode::Text, deepLSettings());
        capture.select("stone");
        const auto body = network.body;
        network.reply->fail(QNetworkReply::HostNotFoundError);
        QVERIFY(latest.state == ResultState::Failed && latest.retryable);
        QCOMPARE(usage.failureReason, "network_error");
        session.retry();
        QVERIFY(latest.state == ResultState::Waiting && !latest.retryable);
        QCOMPARE(network.body, body);
        auto *retry = network.reply;
        session.retry();
        QCOMPARE(network.reply, retry);
        retry->respond(R"({"translations":[{"text":"石头"}]})");
        QCOMPARE(latest.content, "石头");
        QVERIFY(!usage.failureReason);
        session.toggle();
        const auto url = network.request.url();
        network.reply->fail(QNetworkReply::OperationCanceledError);
        QVERIFY(latest.retryable);
        QCOMPARE(usage.failureReason, "timeout");
        QCOMPARE(usage.view, View::Dictionary);
        session.retry();
        QCOMPARE(network.request.url(), url);
        QCOMPARE(latest.view, View::Dictionary);
        network.reply->respond({}, 408);
        QVERIFY(latest.retryable);
        QCOMPARE(usage.failureReason, "timeout");
        session.retry();
        auto *last = network.reply;
        last->respond({}, 404);
        QVERIFY(latest.state == ResultState::Failed && !latest.retryable);
        QCOMPARE(usage.failureReason, "not_found");
        session.retry();
        session.toggle();
        QCOMPARE(latest.content, "石头");
        QCOMPARE(network.reply, last);
    }

    void deepLAndDictionary()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        Presentation latest{};
        connect(&session, &Session::present, this, [&](Presentation data) { latest = data; });
        auto settings = deepLSettings();
        session.begin(CaptureMode::Text, settings);
        capture.select("stone");
        QVERIFY(network.reply);
        QCOMPARE(network.request.url().host(), "api-free.deepl.com");
        QCOMPARE(network.request.rawHeader("Authorization"), "DeepL-Auth-Key test");
        QCOMPARE(network.request.rawHeader("Content-Type"), "application/json");
        QCOMPARE(network.request.attribute(QNetworkRequest::RedirectPolicyAttribute).toInt(),
                 int(QNetworkRequest::ManualRedirectPolicy));
        auto *cancelled = network.reply;
        settings.translator = "deepl-pro";
        session.begin(CaptureMode::Text, settings);
        QVERIFY(cancelled->aborted);
        capture.select("stone");
        QCOMPARE(network.request.url().host(), "api.deepl.com");
        cancelled->respond(R"({"translations":[{"text":"late"}]})");
        network.reply->respond(R"({"translations":[{"text":"石头"}]})");
        QCOMPARE(latest.content, "石头");
        session.toggle();
        QCOMPARE(network.operation, QNetworkAccessManager::GetOperation);
        QVERIFY(!network.request.hasRawHeader("Authorization"));
        QVERIFY(!network.request.hasRawHeader("Content-Type"));
        network.reply->respond(R"([{"word":"stone","meanings":[
            {"partOfSpeech":"noun","definitions":[{"definition":"rock"},{"definition":"weight"}]}]}])");
        QCOMPARE(latest.entries.size(), 1);
        QCOMPARE(latest.entries.first().senses.size(), 2);
        QCOMPARE(latest.entries.first().senses.first().definition, "rock");
        QCOMPARE(latest.entries.first().senses.last().definition, "weight");
        session.toggle();
        QCOMPARE(latest.content, "石头");
        QVERIFY(!factory.create({View::Dictionary, "two words", settings}));
        settings.dictionary = "deepl-free";
        QVERIFY(!factory.create({View::Dictionary, "stone", settings}));
        settings.translator = "free-dictionary";
        QVERIFY(!factory.create({View::Translation, "stone", settings}));
    }
};

QTEST_GUILESS_MAIN(Tests)
#include "test_services.moc"
