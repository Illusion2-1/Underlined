#include "core/application/glossaryservice.h"
#include "core/application/session.h"
#include "services/providers.h"
#include "storage/appsettings.h"
#include "storage/sqliteglossary.h"
#include "support/fakenetwork.h"
#include "support/fakes.h"
#include "ui/presets.h"
#include "ui/settingsflow.h"
#include "ui/usagetracker.h"
#include <QtTest>

class SettingsTests : public QObject
{
    Q_OBJECT
    QTemporaryDir directory;
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(directory.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
        QCoreApplication::setOrganizationName("UnderlinedTests");
        QCoreApplication::setApplicationName("SettingsTests");
        qunsetenv("OPENAI_API_KEY");
        qunsetenv("GEMINI_API_KEY");
        qunsetenv("DEEPL_AUTH_KEY");
    }

    void cleanup() { AppSettings().clear(); }

    void partialChanges()
    {
        AppSettings store;
        store.setValue("translationId", "openai-responses");
        store.setValue("sourceLanguage", "FR");
        store.setValue("loopConfirm", true);
        store.setValue("baseUrls/openai-responses", "https://example.org");
        store.setValue("reasoningEffort/openai-responses", "low");
        store.sync();
        FakeNetwork network;
        const auto factory = makeApiFactory(network);
        UserSettings settings(factory.catalog(), {});
        const auto quick = SettingsPatch::fromForm({{"language", "JA"}});
        QVERIFY(!quick.loopConfirm && !quick.reasoningEffort && quick.baseUrls.isEmpty());
        const auto next = settings.edited(quick, nullptr);
        QVERIFY(next);
        QCOMPARE(next->language, "JA");
        QCOMPARE(next->sourceLanguage, "FR");
        QCOMPARE(next->baseUrls, settings.current().baseUrls);
        QCOMPARE(next->reasoningEfforts, settings.current().reasoningEfforts);
        QVERIFY(next->translationPolicy.loopConfirm);

        const auto clear = SettingsPatch::fromForm({{"loopConfirm", false}, {"reasoningEffort", "default"},
            {"baseUrls", QVariantMap{{"openai-responses", "  "}}}});
        QVERIFY(clear.loopConfirm && !*clear.loopConfirm);
        const auto reset = settings.edited(clear, nullptr);
        QVERIFY(reset);
        QVERIFY(!reset->translationPolicy.loopConfirm);
        QVERIFY(!reset->reasoningEfforts.contains("openai-responses"));
        QVERIFY(reset->baseUrls.value("openai-responses").isEmpty());
        QCOMPARE(settings.current().baseUrls.value("openai-responses"), "https://example.org");
    }

    void independentInferenceModels()
    {
        AppSettings store;
        store.setValue("model", "existing-model");
        FakeNetwork network;
        const auto factory = makeApiFactory(network);
        const auto &catalog = factory.catalog();
        FakeCapture capture;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        Credentials credentials(catalog, {});
        UserSettings config(catalog, credentials.initialKeys());
        UsageTracker tracker(catalog);
        SettingsFlow flow(config, credentials, session, glossary, tracker);
        flow.start(nullptr, nullptr);
        QCOMPARE(config.current().modelFor("openai-responses"), "existing-model");
        QCOMPARE(config.current().modelFor("gemini"), "gemini-flash-latest");
        const auto preset = Presets::fromLink("underlined://import?translationId=gemini&dictionaryId=openai-responses"
                                              "&model=gemini-3-flash-preview&reasoningEffort=low",
                                              catalog, config.languages());
        flow.apply(SettingsPatch::fromForm(preset), {});
        QCOMPARE(config.current().modelFor("openai-responses"), "existing-model");
        QCOMPARE(config.current().modelFor("gemini"), "gemini-3-flash-preview");
        const QVariantMap models{{"gemini", "gemini-2.5-pro"}, {"openai-responses", "new-model"}};
        flow.apply(SettingsPatch::fromForm({{"models", models}}), {});
        UserSettings restored(catalog, {{"OPENAI_API_KEY", "one"}, {"GEMINI_API_KEY", "two"}});
        QCOMPARE(restored.current().reasoningEfforts.value("gemini"), "low");
        auto translate = factory.create({View::Translation, "word", restored.current()});
        QVERIFY(translate);
        (*translate)->start();
        QVERIFY(network.request.url().path().endsWith("/models/gemini-2.5-pro:streamGenerateContent"));
        QCOMPARE(network.request.rawHeader("x-goog-api-key"), "two");
        auto define = factory.create({View::Dictionary, "word", restored.current()});
        QVERIFY(define);
        (*define)->start();
        QCOMPARE(QJsonDocument::fromJson(network.body)["model"].toString(), "new-model");
        QCOMPARE(network.request.rawHeader("Authorization"), "Bearer one");
        QVERIFY(!network.request.hasRawHeader("x-goog-api-key"));
    }

    void presetSchema_data();

    void presetSchema()
    {
        QFETCH(QByteArray, json);
        QFETCH(bool, valid);
        QFile file(directory.filePath("presets.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(json), json.size());
        file.close();

        QProcess cmake;
        cmake.start(TEST_CMAKE, {"-DUNDERLINED_SETUP_PRESETS=" + file.fileName(), "-P", TEST_PRESET_VALIDATOR});
        QVERIFY(cmake.waitForFinished());
        QCOMPARE(cmake.exitStatus(), QProcess::NormalExit);
        QCOMPARE(cmake.exitCode() == 0, valid);

        FakeNetwork network;
        const auto factory = makeApiFactory(network);
        Languages languages;
        const auto modes = Presets::bundled(factory.catalog(), languages, file.fileName());
        QCOMPARE(!modes.isEmpty(), valid);
    }

    void syncFailureIsReportedAfterActivation()
    {
        FakeNetwork network;
        const auto factory = makeApiFactory(network);
        FakeCapture capture;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        const auto &catalog = factory.catalog();
        Credentials credentials(catalog, {});
        UserSettings config(catalog, credentials.initialKeys());
        UsageTracker tracker(catalog);
        SettingsFlow flow(config, credentials, session, glossary, tracker);
        flow.start(nullptr, nullptr);
        QStringList events;
        connect(&session, &Session::hidden, this, [&] { events << "hidden"; });
        connect(&glossary, &GlossaryService::snapshotChanged, this, [&] { events << "glossary"; });
        connect(&config, &UserSettings::changed, this, [&] { events << config.current().language; });
        connect(&flow, &SettingsFlow::saveFinished, this, [&](const QString &error) { events << error; });

        // A directory in place of the temporary INI file also fails when running as root.
        const auto path = AppSettings().fileName();
        QVERIFY(QFile::remove(path));
        QVERIFY(QDir().mkdir(path));
        const auto restore = qScopeGuard([&] { QDir().rmdir(path); });
        flow.apply(SettingsPatch::fromForm({{"language", "JA"}}), {});
        QCOMPARE(events, QStringList({"hidden", "glossary", "JA", qtTrId("settings.writeError")}));
        QCOMPARE(glossary.snapshot().language, "JA");
    }
};

void SettingsTests::presetSchema_data()
{
    QTest::addColumn<QByteArray>("json");
    QTest::addColumn<bool>("valid");
    QTest::newRow("inference") << QByteArray(R"([{
        "name":"Demo","description":"Example","translationId":"openai-responses","baseUrl":"",
        "model":"test","sourceLanguage":"AUTO","language":"JA","ocr":"jpn","uiLanguage":"en","reasoningEffort":"default",
        "glossaryStrategy":"reader","sourceTolerance":"strict","sequentialThinking":true,
        "loopConfirm":false,"closeOnClickOutside":false}])") << true;
    QTest::newRow("mixed") << QByteArray(R"([{"translationId":"chatgpt","chatgptModel":"custom",
        "dictionaryId":"openai-responses","dictionaryBaseUrl":"https://example.org/v1"}])") << true;
    QTest::newRow("offline") << QByteArray(R"([{"translationId":"bergamot","offlineModel":"en_zh-Hans"}])") << true;
    QTest::newRow("missing") << QByteArray(R"([{"language":"JA"}])") << false;
    QTest::newRow("flag") << QByteArray(R"([{"translationId":"chatgpt","loopConfirm":"false"}])") << false;
    QTest::newRow("text") << QByteArray(R"([{"translationId":"chatgpt","language":true}])") << false;
    QTest::newRow("metadata") << QByteArray(R"([{"translationId":"chatgpt","name":123}])") << false;
    QTest::newRow("keys") << QByteArray(R"([{"translationId":"chatgpt","keys":"forbidden"}])") << false;
    QTest::newRow("nested") << QByteArray(R"([{"translationId":"chatgpt","baseUrls":{}}])") << false;
    QTest::newRow("userinfo") << QByteArray(R"([{"translationId":"deepl-free","baseUrl":"https://u@x"}])") << false;
    QTest::newRow("query") << QByteArray(R"([{"translationId":"deepl-free","baseUrl":"https://x/?k"}])") << false;
    QTest::newRow("fragment") << QByteArray(R"([{"translationId":"deepl-free","baseUrl":"https://x/#k"}])") << false;
}

QTEST_GUILESS_MAIN(SettingsTests)
#include "test_settings.moc"
