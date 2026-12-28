#include "storage/appsettings.h"
#include "support/testvault.h"
#include "ui/credentials.h"
#include "ui/settings.h"
#include "ui/uimodels.h"
#include "ui/usagetracker.h"
#include <QtTest>

class UiModelTests : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        qputenv("UNDERLINED_TEST_KEY", "env-secret");
    }

    void cleanup() { AppSettings().clear(); }

    void draftDoesNotChangeRuntimeSettings()
    {
        ApiInfo service{"test", "Test", "UNDERLINED_TEST_KEY", "Test", "https://api.example"};
        service.capabilities = Capability::Translation | Capability::Dictionary | Capability::Inference
                             | Capability::ReasoningEffort;
        const ApiCatalog catalog{{service}};
        Credentials credentials(catalog, {});
        UserSettings config(catalog, credentials.initialKeys());
        const QVariantMap edits{{"translationId", "test"}, {"dictionaryId", "test"},
                                {"language", "JA"}, {"reasoningEffort", "high"}};
        auto draft = config.edited(edits, nullptr);
        QVERIFY(draft);
        QCOMPARE(draft->language, "JA");
        QCOMPARE(draft->reasoningEfforts.value("test"), "high");
        QCOMPARE(config.current.language, "ZH-HANS");
        QVERIFY(config.current.reasoningEfforts.isEmpty());
        QVERIFY(!AppSettings().contains("translationId"));

        const auto model = UiModels::preferences(*draft, catalog, config.languages, credentials, nullptr);
        QCOMPARE(model["translators"].toList(), model["dictionaries"].toList());
        QCOMPARE(model["quotaServices"].toList().size(), 1);
        const auto keys = model["credentials"].toList();
        QCOMPARE(keys.size(), 1);
        QVERIFY(keys.first().toMap()["ready"].toBool());
        QVERIFY(!keys.first().toMap()["managed"].toBool());
        QVERIFY(!QJsonDocument::fromVariant(model).toJson().contains("env-secret"));
    }

    void unreadableVaultKeepsEnvironment()
    {
        const ApiCatalog catalog{{ApiInfo{"test", "Test", "UNDERLINED_TEST_KEY"}}};
        auto vault = std::make_shared<TestVault>();
        vault->data = "invalid json";
        Credentials credentials(catalog, vault);
        bool complete = false;
        credentials.load([&] { complete = true; });
        QTRY_VERIFY(complete);
        QVERIFY(!credentials.available() && !credentials.busy());
        QCOMPARE(credentials.initialKeys().value("UNDERLINED_TEST_KEY"), "env-secret");
        const QVariantMap values{{"keys", QVariantMap{{"UNDERLINED_TEST_KEY", "new-secret"}}}, {"remember", true}};
        bool rejected = false;
        credentials.update(credentials.initialKeys(), values, [&](Credentials::Result result) { rejected = !result; });
        QVERIFY(rejected);
        QCOMPARE(vault->writes, 0);
        QCOMPARE(*vault->data, "invalid json");
    }

    void quotasFollowRequestedView()
    {
        ApiInfo translation{"same", "Translation"};
        translation.capabilities = Capability::Translation;
        ApiInfo dictionary{"same", "Dictionary"};
        dictionary.capabilities = Capability::Dictionary | Capability::Inference;
        const ApiCatalog catalog{{translation, dictionary}};
        UsageTracker tracker(catalog);
        RequestUsage usage;
        usage.service = "same";
        usage.quotas.requests = {3, 10};
        tracker.record(usage);
        QVERIFY(tracker.quotas().isEmpty());
        usage.view = View::Dictionary;
        usage.failed = true;
        tracker.record(usage);
        const auto rows = tracker.quotas()["same"].toMap()["rows"].toList();
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().toMap()["used"].toInt(), 3);
        tracker.invalidate({}, {}, true);
        QVERIFY(tracker.quotas().isEmpty());
        QCOMPARE(tracker.history().last().toMap()["requests"].toInt(), 2);
    }
};

QTEST_GUILESS_MAIN(UiModelTests)
#include "test_uimodels.moc"
