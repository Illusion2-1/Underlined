#include "app/desktopactions.h"
#include "storage/usagestore.h"
#include "storage/sqliteglossary.h"
#include "storage/sqlitehistory.h"
#include "core/application/glossaryservice.h"
#include "support/fakes.h"
#include "support/fakenetwork.h"
#include "support/testvault.h"
#include "storage/appsettings.h"
#include "services/providers.h"
#include "services/inference/chatgpt/profiles.h"
#include "ui/controller.h"
#include "ui/presets.h"
#include "ui/translationtext.h"
#include <QClipboard>
#include <QFontMetrics>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QQuickItem>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QtTest>

// Repeater delegates belong to the visual tree, not necessarily QObject's child list.
static QQuickItem *findItem(QQuickItem *root, const QString &name)
{
    if (root->objectName() == name)
        return root;
    for (auto *child : root->childItems())
        if (auto *item = findItem(child, name))
            return item;
    return nullptr;
}

class TestShortcuts final : public Shortcuts
{
public:
    TestShortcuts() : Shortcuts(nullptr) {}
    QString editor() const override { return "kde"; }
    bool configure() override { opened = true; return true; }
    void bind() override { emit bindings("Ctrl+Alt+Z", "Ctrl+Alt+X", "shortcuts.enabled"); }
    bool opened = false;
};

class MobileInput final : public QObject
{
    Q_OBJECT
public:
    bool returned = false;
    QString selected;
    QUrl glossarySuggestion;
    Q_INVOKABLE void pickGlossary(const QUrl &suggestion) { glossarySuggestion = suggestion; }
    int imageToken = 0;
    QRectF area;
    Q_INVOKABLE void crop(int token, QRectF region, bool direct)
    {
        imageToken = token;
        area = region;
        emit requested(direct ? CaptureMode::Image : CaptureMode::Ocr);
    }
    Q_INVOKABLE void clearImage() {}
    Q_INVOKABLE void returnToSource() { returned = true; }
    Q_INVOKABLE void translate(const QString &value) { selected = value; }
signals:
    void glossaryDocument(bool saving, QUrl file);
    void requested(CaptureMode mode);
    void received(QString text, int token, QString preview, bool external);
    void recognized(QString text);
    void problem(QString message);
};

static QQuickWindow *loadDesktop(QQmlApplicationEngine &engine, Controller &controller, DesktopActions &desktop)
{
    engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)},
                                 {"desktop", QVariant::fromValue(&desktop)}});
    engine.loadFromModule("Underlined", "Main");
    return qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
}

static QQuickWindow *loadMobile(QQmlApplicationEngine &engine, Controller &controller, MobileInput &input)
{
    engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)},
                                 {"mobile", QVariant::fromValue(&input)}, {"width", 320}, {"height", 568}});
    engine.load(QUrl("qrc:/qt/qml/Underlined/Mobile.qml"));
    return qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
}

static auto panelClick(QQuickWindow *root, bool mobile = false)
{
    return [root, mobile](const QString &name) {
        auto *button = findItem(root->contentItem(), name);
        QVERIFY2(button && button->isVisible() && button->isEnabled(), qPrintable(name));
        if (mobile)
            QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        else
            QTest::mouseClick(root, Qt::LeftButton, {}, button->mapToScene(button->boundingRect().center()).toPoint());
    };
}

static auto panelPreview(QQuickWindow *root, int delay = 100)
{
    return [root, delay](const QString &path) {
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
            QTest::qWait(delay);
            root->grabWindow().save(path);
        }
    };
}

static void platformRows()
{
    QTest::addColumn<bool>("mobile");
    QTest::newRow("desktop") << false;
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    QTest::newRow("mobile") << true;
#endif
}

class Tests : public QObject
{
    Q_OBJECT
    QTemporaryDir directory;
private slots:
    void initTestCase()
    {
        QVERIFY2(QFontMetrics(QGuiApplication::font()).inFont('A'),
                 "Offscreen UI tests need a usable font; check QT_QPA_FONTDIR");
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(directory.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
        qunsetenv("OPENAI_API_KEY");
        qunsetenv("DEEPL_AUTH_KEY");
        qunsetenv("GEMINI_API_KEY");
        qunsetenv("UNDERLINED_VECTOR_API_KEY");
        QCoreApplication::setOrganizationName("UnderlinedTests");
        QCoreApplication::setApplicationName("UnderlinedTests");
    }

    void cleanup()
    {
        AppSettings().clear();
        QFile::remove(AppSettings::directory() + "/chatgpt.json");
        QFile::remove(AppSettings::directory() + "/glossaries.sqlite");
        QFile::remove(AppSettings::directory() + "/history.sqlite");
        QSettings().clear();
        qunsetenv("OPENAI_API_KEY");
    }

    void migratePreferencesOnce()
    {
        QSettings previous;
        previous.setValue("translator", 1);
        previous.setValue("language", "KO");
        previous.setValue("english", true);
        previous.setValue("baseUrls/deepl-free", "https://gateway.example/v2");
        previous.setValue("baseUrls/openai-responses", "https://proxy.example/?token=secret");
        previous.setValue("OPENAI_API_KEY", "secret");
        previous.setValue("usage/2026-01-02", QVariantMap{{"requests", 3}, {"text", "secret"}});
        previous.sync();
        AppSettings saved;
        QVERIFY(saved.fileName().endsWith("/.Underlined/settings.ini"));
        QCOMPARE(saved.value("language").toString(), "KO");
        QCOMPARE(saved.value("translator").toInt(), 1);
        QVERIFY(saved.value("english").toBool());
        QCOMPARE(saved.value("baseUrls/deepl-free").toString(), "https://gateway.example/v2");
        QVERIFY(!saved.contains("baseUrls/openai-responses"));
        QVERIFY(!saved.contains("OPENAI_API_KEY"));
        const auto usage = saved.value("usage/2026-01-02").toMap();
        QCOMPARE(usage["requests"].toInt(), 3);
        QVERIFY(!usage.contains("text"));
        saved.remove("baseUrls/deepl-free");
        saved.sync();
        QVERIFY(!AppSettings().contains("baseUrls/deepl-free"));
        QVERIFY(previous.contains("baseUrls/deepl-free"));
    }

    void presetValidation()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        Languages languages;
        const auto parse = [&](const QString &url) {
            return Presets::fromLink(url, factory.catalog(), languages);
        };
        const QString prefix = "underlined://import?translationId=";
        const auto fields = parse(prefix + "deepl-free&dictionaryId=openai-responses&model=custom%2Bmini"
            "&baseUrl=https%3A%2F%2Fgateway.example%2Fv2&dictionaryBaseUrl=http://localhost:8080/v1"
            "&ocr=eng%2Bchi_sim&sourceLanguage=ES&language=KO&uiLanguage=en&closeOnClickOutside=false");
        QCOMPARE(fields["sourceLanguage"].toString(), "ES");
        QCOMPARE(fields["model"].toString(), "custom+mini");
        QCOMPARE(fields["ocr"].toString(), "eng+chi_sim");
        QCOMPARE(fields["closeOnClickOutside"].typeId(), QMetaType::Bool);
        const auto urls = fields["baseUrls"].toMap();
        QCOMPARE(urls["deepl-free"].toString(), "https://gateway.example/v2");
        QCOMPARE(urls["openai-responses"].toString(), "http://localhost:8080/v1");
        QVERIFY(!fields.contains("keys"));
        QVERIFY(!fields.contains("baseUrl"));
        QVERIFY(!parse(prefix + "bergamot&offlineModel=zh-Hans_en").isEmpty());
        QVERIFY(!parse(prefix + "chatgpt&dictionaryId=chatgpt&reasoningEffort=high").isEmpty());
        for (const QString &link : QStringList{"https://import?translationId=chatgpt",
                 "underlined://import/path?translationId=chatgpt", "underlined://user@import?translationId=chatgpt",
                 "underlined://import:123?translationId=chatgpt", "underlined://import?model=test",
                 "underlined://other?translationId=chatgpt", prefix + "chatgpt#fragment",
                 prefix + "free-dictionary", prefix + "chatgpt&translationId=bergamot",
                 prefix + "bergamot&offlineModel=bad", prefix + "bergamot&dictionaryId=chatgpt",
                 prefix + "bergamot&sourceLanguage=AUTO", prefix + "deepl-pro&sourceLanguage=bad",
                 prefix + "chatgpt&language=AUTO",
                 prefix + "deepl-free&dictionaryId=deepl-pro", prefix + "chatgpt&baseUrl=https://example.org",
                 prefix + "deepl-free&reasoningEffort=low", prefix + "chatgpt&reasoningEffort=bad",
                 prefix + "deepl-pro&baseUrl=http://example.org", prefix + "deepl-free&baseUrl=https://user@host",
                 prefix + "deepl-free&baseUrl=https://host%3Fkey=bad", prefix + "deepl-free&dictionaryBaseUrl=https://other",
                 prefix + "openai-responses&dictionaryId=openai-responses&baseUrl=https://one&dictionaryBaseUrl=https://two",
                 prefix + "openai-responses&model=invalid%0Aname", prefix + "openai-responses&language=xx",
                 prefix + "openai-responses&sourceTolerance=bad", prefix + "openai-responses&loopConfirm=yes",
                 prefix + "openai-responses&glossaryStrategy=bad", prefix + "chatgpt&uiLanguage=xx",
                 prefix + "chatgpt&ocr=xx", prefix + "chatgpt&remember=true", prefix + "chatgpt&removeKeys=x",
                 prefix + "openai-responses&keys=secret", prefix + "openai-responses&OPENAI_API_KEY=secret",
                 prefix + "openai-responses&key=secret", prefix + QString(8192, 'a')})
            QVERIFY2(parse(link).isEmpty(), qPrintable(link.left(150)));
    }

    void setupAndImport_data() { platformRows(); }

    void setupAndImport()
    {
        QFETCH(bool, mobile);
        ScreenCapture screen;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(screen, factory, &glossary);
        TestShortcuts keys;
        auto vault = std::make_shared<TestVault>();
        Controller controller(session, glossary, factory.catalog(), vault);
        DesktopActions desktop(controller, screen, keys);
        QTRY_VERIFY(!controller.keyringBusy());
        MobileInput input;
        QQmlApplicationEngine engine;
        auto *root = mobile ? loadMobile(engine, controller, input) : loadDesktop(engine, controller, desktop);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        auto *setup = root->findChild<QObject *>("setup");
        QVERIFY(setup);
        const auto item = [&](const QString &name) { return findItem(root->contentItem(), name); };
        const auto field = [&](const QString &name) { return findItem(item("setupEditor"), name); };
        const auto preview = [&](const QString &name) {
            if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
                QTest::qWait(120);
                root->grabWindow().save(name + (mobile ? "-mobile.png" : ".png"));
            }
        };
        QSignalSpy requested(&controller, &Controller::setupRequested);
        controller.startSetup();
        QFile bundle(":/presets.json");
        QVERIFY(bundle.open(QIODevice::ReadOnly));
        const auto modes = QJsonDocument::fromJson(bundle.readAll()).array();
        if (!modes.isEmpty()) {
            QCOMPARE(requested.size(), 1);
            QCOMPARE(requested[0][0].toList().size(), modes.size());
            QTRY_VERIFY(setup->property("visible").toBool());
            preview("setup");
            QVERIFY(item("setupMode-0"));
            QVERIFY(QMetaObject::invokeMethod(item("setupMode-0"), "clicked"));
            QTRY_VERIFY(item("setupEditor"));
            QVERIFY(field("provider"));
            QCOMPARE(field("provider")->property("currentValue").toString(), modes[0]["translationId"].toString());
            preview("setup-details");
            QVERIFY(QMetaObject::invokeMethod(item("setupBack"), "clicked"));
            QVERIFY(!AppSettings().contains("translationId"));
            QVERIFY(QMetaObject::invokeMethod(item("setupBack"), "clicked"));
            QVERIFY(AppSettings().value("setupSkipped").toBool());
        }
        requested.clear();
        controller.startSetup();
        QCOMPARE(requested.size(), 0);
        QVERIFY(!setup->property("visible").toBool());

        controller.importLink("underlined://import?translationId=chatgpt&key=secret");
        QTRY_VERIFY(setup->property("visible").toBool());
        QVERIFY(!setup->property("problem").toString().isEmpty());
        QVERIFY(QMetaObject::invokeMethod(item("setupBack"), "clicked"));
        const QString url = "underlined://import?translationId=openai-responses&dictionaryId=free-dictionary"
            "&model=custom-model&baseUrl=https%3A%2F%2Fgateway.example%2Fv1&language=JA&ocr=jpn"
            "&glossaryStrategy=reader&reasoningEffort=low&sequentialThinking=true&loopConfirm=true"
            "&sourceTolerance=strict&uiLanguage=en&closeOnClickOutside=true";
        controller.importLink(url);
        QTRY_VERIFY(item("setupEditor"));
        QVERIFY(field("modelName-OPENAI_API_KEY"));
        QCOMPARE(field("modelName-OPENAI_API_KEY")->property("text").toString(), "custom-model");
        QCOMPARE(field("reasoningEffort")->property("currentValue").toString(), "low");
        QCOMPARE(field("language")->property("currentValue").toString(), "JA");
        QCOMPARE(field("baseUrl-openai-responses")->property("text").toString(), "https://gateway.example/v1");
        QVERIFY(field("OPENAI_API_KEY")->property("text").toString().isEmpty());
        QVERIFY(field("trust-openai-responses")->isVisible());
        preview("setup-import");
        field("OPENAI_API_KEY")->setProperty("text", "discarded");
        QVERIFY(QMetaObject::invokeMethod(item("setupBack"), "clicked"));
        QVERIFY(!AppSettings().contains("translationId"));
        QCOMPARE(vault->writes, 0);
        QCOMPARE(controller.preferences()["language"].toString(), "ZH-HANS");

        // Importing from an open, clean form uses a separate editor.
        if (mobile)
            QVERIFY(QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QString, QString()), Q_ARG(QString, QString())));
        else
            root->setProperty("editing", true);
        auto *underlying = item("modelName-OPENAI_API_KEY");
        QVERIFY(underlying);
        const auto originalModel = underlying->property("text");
        controller.importLink(url);
        QCOMPARE(underlying->property("text"), originalModel);
        const auto save = [&] { return QMetaObject::invokeMethod(mobile ? item("setupSave") : field("save"), "clicked"); };
        QVERIFY(field("OPENAI_API_KEY")->property("text").toString().isEmpty());
        QVERIFY(save());
        QVERIFY(!AppSettings().contains("translationId"));
        field("trust-openai-responses")->setProperty("checked", true);
        QVERIFY(save());
        QVERIFY(!AppSettings().contains("translationId"));
        field("OPENAI_API_KEY")->setProperty("text", "entered-secret");
        field("modelName-OPENAI_API_KEY")->setProperty("text", "edited-model");
        field("baseUrl-openai-responses")->setProperty("text", "https://changed.example/v1");
        QVERIFY(!field("trust-openai-responses")->property("checked").toBool());
        QVERIFY(save());
        QCOMPARE(vault->writes, 0);
        field("trust-openai-responses")->setProperty("checked", true);
        vault->locked = true;
        QVERIFY(save());
        QTRY_VERIFY(!controller.keyringBusy());
        QVERIFY(!AppSettings().contains("translationId"));
        QCOMPARE(field("OPENAI_API_KEY")->property("text").toString(), "entered-secret");
        vault->locked = false;
        QVERIFY(save());
        QTRY_VERIFY(!setup->property("visible").toBool());
        QVERIFY(!root->property(mobile ? "settings" : "editing").toBool());
        QVERIFY(vault->data->contains("entered-secret"));
        AppSettings store;
        QCOMPARE(store.value("translationId").toString(), "openai-responses");
        QCOMPARE(store.value("dictionaryId").toString(), "free-dictionary");
        QCOMPARE(store.value("language").toString(), "JA");
        QCOMPARE(store.value("ocr").toString(), "jpn");
        QCOMPARE(store.value("uiLanguage").toString(), "en");
        QCOMPARE(store.value("model").toString(), "edited-model");
        QCOMPARE(store.value("baseUrls/openai-responses").toString(), "https://changed.example/v1");
        QCOMPARE(store.value("reasoningEffort/openai-responses").toString(), "low");
        QCOMPARE(store.value("glossaryStrategy").toString(), "reader");
        QCOMPARE(store.value("sourceTolerance").toString(), "strict");
        QVERIFY(store.value("sequentialThinking").toBool());
        QVERIFY(store.value("loopConfirm").toBool());
        QVERIFY(store.value("closeOnClickOutside").toBool());
        for (const auto &key : store.allKeys())
            QVERIFY(!store.value(key).toString().contains("secret"));
        store.remove("setupSkipped");
        controller.startSetup();
        QCOMPARE(requested.size(), 0);
        controller.apply({{"language", "KO"}, {"model", "later-edit"}});
        QCOMPARE(store.value("language").toString(), "KO");
        QCOMPARE(store.value("model").toString(), "later-edit");

        // An incoming link cannot overwrite an unfinished ordinary draft.
        if (mobile)
            QVERIFY(QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QString, QString()), Q_ARG(QString, QString())));
        else
            root->setProperty("editing", true);
        auto *model = item("modelName-OPENAI_API_KEY");
        QVERIFY(model);
        QCOMPARE(model->property("text").toString(), "later-edit");
        model->setProperty("text", "unsaved-model");
        QVERIFY(QMetaObject::invokeMethod(model, "textEdited"));
        controller.importLink(url);
        QTRY_VERIFY(setup->property("visible").toBool());
        QCOMPARE(setup->property("problem").toString(), qtTrId("setup.unsaved"));
        QVERIFY(QMetaObject::invokeMethod(item("setupBack"), "clicked"));
        QCOMPARE(model->property("text").toString(), "unsaved-model");
        QCOMPARE(store.value("model").toString(), "later-edit");
        QCOMPARE(vault->writes, 2);
    }

    void providerSettingsAndGlossary()
    {
        ApiFactory factory;
        const auto infer = [](const InferenceInput &) {
            return std::unique_ptr<Requester>(new FakeRequester);
        };
        QVERIFY(factory.addInference({"openai-responses", "First"}, infer));
        QVERIFY(factory.addInference({"custom", "Second"}, infer,
                                     Capability::Translation | Capability::GlossaryResolution));
        QVERIFY(factory.addInference({"lexicon", "Dictionary", "TEST_KEY", "Key", "https://dict.example"},
                                     infer, Capability::Dictionary));
        FakeCapture capture;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        const QString url = "https://proxy.example/dict";
        {
            Controller controller(session, glossary, factory.catalog());
            const auto model = [&] { return controller.glossary()["book"].toMap()["model"].toString(); };
            QVERIFY(controller.saveGlossary(0, "Voyage", {}, 2, "first-editor"));
            const auto id = controller.glossary()["active"].toInt();
            QCOMPARE(model(), "first-editor");
            controller.apply({{"translationId", "custom"}, {"dictionaryId", "lexicon"},
                              {"reasoningEffort", "high"}, {"baseUrls", QVariantMap{{"lexicon", url}}}});
            QVERIFY(model().isEmpty());
            QVERIFY(controller.glossary()["resolution"].toBool());
            QVERIFY(!controller.glossary()["supportsEffort"].toBool());
            QVERIFY(!controller.glossary()["discovery"].toBool());
            const auto config = controller.preferences();
            QCOMPARE(config["translators"].toList().size(), 2);
            QCOMPARE(config["dictionaries"].toList().size(), 2);
            QCOMPARE(config["endpoints"].toList().size(), 1);
            QCOMPARE(config["quotaServices"].toList().size(), 2);
            QVERIFY(!config["translators"].toList().last().toMap()["supportsEffort"].toBool());
            QVERIFY(!AppSettings().contains("reasoningEffort/custom"));
            QVERIFY(controller.saveGlossary(id, "Voyage", {}, 2, "second-editor"));
            QCOMPARE(model(), "second-editor");
            controller.apply({{"translationId", "openai-responses"}});
            QCOMPARE(model(), "first-editor");
        }
        Controller restored(session, glossary, factory.catalog());
        QCOMPARE(restored.preferences()["baseUrls"].toMap()["lexicon"].toString(), url);
        restored.apply({{"translationId", "custom"}});
        QCOMPARE(restored.glossary()["book"].toMap()["model"].toString(), "second-editor");
    }

    void keyringLifecycle()
    {
        qputenv("OPENAI_API_KEY", "env-secret");
        FakeCapture capture;
        FakeFactory factory;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        FakeNetwork network;
        const auto catalog = makeApiFactory(network).catalog();
        auto vault = std::make_shared<TestVault>();
        {
            Controller controller(session, glossary, catalog, vault);
            QTRY_VERIFY(!controller.keyringBusy());
            controller.apply({{"keys", QVariantMap{{"DEEPL_AUTH_KEY", "stored-secret"}, {"BAD", "unused"}}}});
            QTRY_VERIFY(!controller.keyringBusy());
            QCOMPARE(vault->writes, 1);
            const auto stored = QJsonDocument::fromJson(*vault->data).object();
            QCOMPARE(stored.size(), 1);
            QCOMPARE(stored.value("DEEPL_AUTH_KEY").toString(), "stored-secret");
        }
        Controller controller(session, glossary, catalog, vault);
        QTRY_VERIFY(!controller.keyringBusy());
        QVERIFY(!QJsonDocument::fromVariant(controller.preferences()).toJson().contains("secret"));
        controller.apply({{"keys", QVariantMap{{"DEEPL_AUTH_KEY", " "}}}});
        QCOMPARE(vault->writes, 1);
        controller.begin(CaptureMode::Text);
        capture.select("word");
        QCOMPARE(factory.calls.last().settings.apiKeys.value("DEEPL_AUTH_KEY"), "stored-secret");
        QCOMPARE(factory.calls.last().settings.apiKeys.value("OPENAI_API_KEY"), "env-secret");
        QSignalSpy saved(&controller, &Controller::saveFinished);
        QSignalSpy hidden(&controller, &Controller::hidden);
        vault->locked = true;
        controller.apply({{"keys", QVariantMap{{"DEEPL_AUTH_KEY", "new-secret"}}}, {"language", "JA"}});
        QTRY_COMPARE(saved.size(), 1);
        QVERIFY(!saved.takeFirst().first().toString().isEmpty());
        QCOMPARE(controller.preferences()["language"].toString(), "ZH-HANS");
        QVERIFY(vault->data->contains("stored-secret"));
        QCOMPARE(hidden.size(), 0);
        controller.apply({{"keys", QVariantMap{{"OPENAI_API_KEY", "session-secret"}}}, {"remember", false}});
        controller.begin(CaptureMode::Text);
        capture.select("word");
        QCOMPARE(factory.calls.last().settings.apiKeys.value("OPENAI_API_KEY"), "session-secret");
        QCOMPARE(vault->writes, 2);
        vault->locked = false;
        controller.apply({{"removeKeys", QStringList{"DEEPL_AUTH_KEY"}}});
        QTRY_VERIFY(!controller.keyringBusy());
        QVERIFY(vault->data->isEmpty());
        QCOMPARE(vault->writes, 3);
        for (const auto &key : AppSettings().allKeys())
            QVERIFY(!AppSettings().value(key).toString().contains("secret"));
        vault->data = std::nullopt;
        Controller unavailable(session, glossary, catalog, vault);
        QTRY_VERIFY(!unavailable.keyringBusy());
        QVERIFY(!unavailable.preferences().value("storeAvailable").toBool());
        unavailable.apply({{"keys", QVariantMap{{"OPENAI_API_KEY", "temporary"}}}});
        QCOMPARE(vault->writes, 3);
    }

    void vectorCredentials()
    {
        AppSettings store;
        store.setValue("translationId", "chatgpt");
        store.setValue("dictionaryId", "free-dictionary");
        store.setValue("history/embeddingModel", "embed");
        store.setValue("history/rerankModel", "rank");
        FakeCapture capture;
        FakeFactory factory;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        FakeNetwork network;
        const auto services = makeApiFactory(network);
        auto vault = std::make_shared<TestVault>();
        vault->data = R"({"OPENAI_API_KEY":"translator-secret"})";
        {
            Controller controller(session, glossary, services.catalog(), vault);
            QSignalSpy saved(&controller, &Controller::saveFinished);
            const QVariantMap keys{{VectorConfig::keyEnv, "search-secret"}};
            controller.apply({{"vectorBaseUrl", "http://remote.example"}, {"keys", keys}});
            QCOMPARE(saved.size(), 1);
            QVERIFY(!saved.takeFirst().first().toString().isEmpty());
            QCOMPARE(vault->reads, 0);
            QCOMPARE(vault->writes, 0);
            controller.apply({{"vectorBaseUrl", " https://search.example/v2 "}, {"keys", keys}});
            QTRY_COMPARE(saved.size(), 1);
            QVERIFY(saved.takeFirst().first().toString().isEmpty());
            QCOMPARE(store.value("vector/baseUrl").toString(), "https://search.example/v2");
            QCOMPARE(store.value("vector/embeddingModel").toString(), "embed");
            QCOMPARE(store.value("vector/rerankModel").toString(), "rank");
            QCOMPARE(vault->writes, 1);
            for (const auto &name : store.allKeys())
                QVERIFY(!store.value(name).toString().contains("secret"));
        }
        Controller restored(session, glossary, services.catalog(), vault);
        QTRY_VERIFY(!restored.keyringBusy());
        QVERIFY(restored.preferences()["vectorCredential"].toMap()["stored"].toBool());
        QVERIFY(!QJsonDocument::fromVariant(restored.preferences()).toJson().contains("secret"));
        restored.apply({{"translationId", "openai-responses"}, {"language", "JA"}});
        restored.begin(CaptureMode::Text);
        capture.select("stone");
        const auto settings = factory.calls.last().settings;
        QCOMPARE(settings.vector.baseUrl, "https://search.example/v2");
        QCOMPARE(settings.vector.embeddingModel, "embed");
        QCOMPARE(settings.vector.rerankModel, "rank");
        QCOMPARE(settings.apiKeys.value(VectorConfig::keyEnv), "search-secret");
        QCOMPARE(settings.apiKeys.value("OPENAI_API_KEY"), "translator-secret");
        restored.apply({{"removeKeys", QStringList{VectorConfig::keyEnv}}, {"vectorBaseUrl", ""}, {"rerankModel", ""}});
        QTRY_VERIFY(!restored.keyringBusy());
        QCOMPARE(*vault->data, QByteArray(R"({"OPENAI_API_KEY":"translator-secret"})"));
        QVERIFY(restored.preferences()["vectorBaseUrl"].toString().isEmpty());
        QVERIFY(!restored.preferences()["vectorCredential"].toMap()["ready"].toBool());
        UserSettings cleared(services.catalog(), {});
        QVERIFY(cleared.current().vector.rerankModel.isEmpty());
    }

    void deferredOnlineSettings()
    {
        AppSettings().setValue("translationId", "bergamot");
        ScreenCapture screen;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(screen, factory, &glossary);
        TestShortcuts keys;
        auto vault = std::make_shared<TestVault>();
        vault->data = R"({"DEEPL_AUTH_KEY":"other-secret"})";
        Controller controller(session, glossary, factory.catalog(), vault);
        DesktopActions desktop(controller, screen, keys);
        QSignalSpy saved(&controller, &Controller::saveFinished);
        controller.apply({{"translationId", "openai-responses"},
                          {"baseUrls", QVariantMap{{"openai-responses", "http://remote.example"}}}});
        QCOMPARE(saved.size(), 1);
        QVERIFY(!saved.takeFirst().first().toString().isEmpty());
        QCOMPARE(vault->reads, 0);

        QStringList events;
        connect(&controller, &Controller::keyringBusyChanged, this, [&] {
            events << (controller.keyringBusy() ? "busy" : "idle");
        });
        connect(&controller, &Controller::glossaryChanged, this, [&] { events << "glossary"; });
        connect(&controller, &Controller::settingsChanged, this, [&] {
            events << controller.preferences()["translationId"].toString();
        });
        connect(&controller, &Controller::hidden, this, [&] { events << "hidden"; });
        connect(&controller, &Controller::quotasChanged, this, [&] { events << "quotas"; });
        connect(&desktop, &DesktopActions::shortcutsChanged, this, [&] { events << "shortcuts"; });
        connect(&controller, &Controller::saveFinished, this, [&] { events << "saved"; });

        // A programmatic switch can occur without opening the settings page first.
        controller.apply({{"translationId", "openai-responses"}, {"language", "JA"},
                          {"keys", QVariantMap{{"OPENAI_API_KEY", "new-secret"}}}});
        QVERIFY(controller.keyringBusy());
        emit keys.activated(CaptureMode::Text);
        QVERIFY(!events.contains("hidden"));
        controller.apply({{"language", "FR"}});
        controller.prepareOnline();
        QTRY_COMPARE(saved.size(), 1);
        QVERIFY(saved.takeFirst().first().toString().isEmpty());
        QCOMPARE(events, QStringList({"busy", "glossary", "idle", "bergamot", "busy", "idle",
                                      "hidden", "quotas", "glossary", "openai-responses", "shortcuts", "saved"}));
        QCOMPARE(vault->reads, 1);
        QCOMPARE(vault->writes, 1);
        QCOMPARE(QJsonDocument::fromJson(*vault->data).object().size(), 2);
        QCOMPARE(AppSettings().value("language").toString(), "JA");
        QCOMPARE(glossary.snapshot().language, "JA");
        QVERIFY(!QJsonDocument::fromVariant(controller.preferences()).toJson().contains("secret"));
        QCOMPARE(network.operation, QNetworkAccessManager::GetOperation);
        QCOMPARE(network.request.url(), QUrl("https://api.openai.com/v1/models"));
        QCOMPARE(network.request.rawHeader("Authorization"), "Bearer new-secret");
    }

    void quotaRefresh()
    {
        FakeCapture capture;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        Controller controller(session, glossary, factory.catalog());
        controller.apply({{"translationId", "deepl-free"}, {"keys", QVariantMap{{"DEEPL_AUTH_KEY", "test"}}},
                          {"baseUrls", QVariantMap{{"deepl-free", "https://proxy.example/deepl/v2"}}}});
        QVERIFY(!network.reply);
        const auto quota = [&] { return controller.quotas()["deepl-free"].toMap(); };
        controller.refreshQuota();
        QVERIFY(quota()["loading"].toBool());
        QCOMPARE(network.operation, QNetworkAccessManager::GetOperation);
        QCOMPARE(network.request.url(), QUrl("https://proxy.example/deepl/v2/usage"));
        QCOMPARE(network.request.rawHeader("Authorization"), "DeepL-Auth-Key test");
        QCOMPARE(network.request.attribute(QNetworkRequest::RedirectPolicyAttribute).toInt(),
                 int(QNetworkRequest::ManualRedirectPolicy));
        network.reply->respond(R"({"character_count":412,"character_limit":1000000000000,
                                  "api_key_character_count":350,"api_key_character_limit":1000})");
        const auto rows = quota()["rows"].toList();
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows.first().toMap().value("used").toInt(), 412);
        QCOMPARE(rows.first().toMap().value("limit").toInt(), -1);
        QCOMPARE(rows.last().toMap().value("limit").toInt(), 1000);
        controller.refreshQuota();
        network.reply->respond("{}", 403);
        QCOMPARE(quota()["error"].toString(), qtTrId("error.auth"));
        controller.refreshQuota();
        network.reply->respond("{}");
        QCOMPARE(quota()["error"].toString(), qtTrId("quota.invalid"));
        controller.refreshQuota();
        auto *old = network.reply;
        controller.refreshQuota();
        QCOMPARE(network.reply, old);
        controller.apply({{"language", "JA"}});
        QVERIFY(!old->aborted && quota()["loading"].toBool());
        controller.apply({{"translationId", "deepl-pro"}});
        QVERIFY(old->aborted);
        old->respond(R"({"character_count":20,"character_limit":50})");
        QVERIFY(controller.quotas().isEmpty());
        QCOMPARE(controller.usage().last().toMap().value("requests").toInt(), 0);
    }

    void usageHistory()
    {
        const QDate today(2026, 1, 2);
        RequestUsage sample;
        sample.characters = 4;
        sample.sent = 120;
        sample.received = 260;
        sample.dictionary = true;
        sample.tokens = 33;
        Usage::record(sample, today.addDays(-30));
        Usage::record(sample, today.addDays(-29));
        Usage::record(sample, today);
        RequestUsage failure;
        failure.failed = true;
        failure.sent = 45;
        Usage::record(failure, today);
        const auto days = Usage::history(today);
        QCOMPARE(days.size(), 30);
        QCOMPARE(days.first().toMap()["date"].toString(), "12/04");
        QCOMPARE(days[1].toMap()["traffic"].toInt(), 0);
        const auto last = days.last().toMap();
        QCOMPARE(last["requests"].toInt(), 2);
        QCOMPARE(last["failed"].toInt(), 1);
        QCOMPARE(last["tokens"].toInt(), 33);
        QCOMPARE(last["tokenReports"].toInt(), 1);
        QCOMPARE(last["traffic"].toInt(), 425);
        QCOMPARE(last["characters"].toInt(), 4);
        QCOMPARE(last["dictionaries"].toInt(), 1);
        QCOMPARE(last["translations"].toInt(), 1);
        QVERIFY(!AppSettings().contains("usage/2025-12-03"));
    }

    void settingsDoNotPersistSecrets()
    {
        FakeCapture capture;
        AppSettings saved;
        saved.setValue("translator", 2);
        saved.setValue("english", true);
        FakeFactory factory;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        FakeNetwork network;
        Controller controller(session, glossary, makeApiFactory(network).catalog());
        auto values = controller.preferences();
        QCOMPARE(values["credentials"].toList().size(), 3);
        values.insert("keys", QVariantMap{{"OPENAI_API_KEY", "demo-secret"}, {"DEEPL_AUTH_KEY", "demo-secret"},
                                         {"GEMINI_API_KEY", "demo-secret"}});
        values.insert("language", "JA");
        controller.apply(values);
        QCOMPARE(saved.value("translationId").toString(), "deepl-pro");
        QCOMPARE(saved.value("dictionaryId").toString(), "free-dictionary");
        QCOMPARE(saved.value("language").toString(), "JA");
        for (const auto &key : saved.allKeys())
            QVERIFY(!saved.value(key).toString().contains("demo-secret"));
        QVERIFY(controller.preferences()["credentials"].toList().first().toMap()["ready"].toBool());
        QVERIFY(!QJsonDocument::fromVariant(controller.preferences()).toJson().contains("demo-secret"));
        saved.clear();
    }

    void languageResources()
    {
        const auto load = [](const QString &name) {
            QFile file(":/i18n/" + name + ".json");
            if (!file.open(QIODevice::ReadOnly))
                return QJsonObject{};
            return QJsonDocument::fromJson(file.readAll()).object();
        };
        const auto catalog = load("languages");
        const auto locales = catalog["ui"].toArray();
        QVERIFY(locales.size() >= 2);
        const auto base = load(locales.first()["id"].toString());
        QVERIFY(!base.isEmpty());
        for (const QJsonValue locale : locales) {
            const auto messages = load(locale["id"].toString());
            QCOMPARE(messages.keys(), base.keys());
            for (const auto &key : base.keys()) {
                const auto value = messages[key].toString();
                QVERIFY2(!value.isEmpty(), qPrintable(key));
                QCOMPARE(value.count("%1"), base[key].toString().count("%1"));
            }
        }
        for (const auto *group : {"targets", "ocr"}) {
            const auto options = catalog[group].toArray();
            QVERIFY(!options.isEmpty());
            for (const QJsonValue option : options)
                QVERIFY(base.contains(option["labelId"].toString()));
        }
    }

    void languageAndUrlSettings()
    {
        ScreenCapture capture;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        std::unique_ptr<Shortcuts> keys(Shortcuts::create(nullptr));
        AppSettings store;
        store.setValue("uiLanguage", "unknown");
        store.setValue("language", "JA");
        store.setValue("ocr", "jpn");
        const QString baseUrl = "https://gateway.example/v1";
        {
            Controller controller(session, glossary, factory.catalog());
            DesktopActions desktop(controller, capture, *keys);
            QCOMPARE(controller.preferences()["uiLanguage"].toString(), "zh-CN");
            emit keys->bindings({}, {}, "shortcuts.failed");
            QCOMPARE(desktop.shortcuts().first(), "未绑定");
            const QVariantMap urls{{"openai-responses", baseUrl}};
            controller.apply({{"uiLanguage", "en"}, {"baseUrls", urls}});
            QCOMPARE(desktop.shortcuts().first(), "Unassigned");
            QCOMPARE(desktop.shortcuts().last(), "Couldn’t register shortcuts");
            QCOMPARE(controller.preferences()["language"].toString(), "JA");
            QCOMPARE(controller.preferences()["ocr"].toString(), "jpn");
            QCOMPARE(store.value("baseUrls/openai-responses").toString(), baseUrl);
        }
        Controller restored(session, glossary, factory.catalog());
        const auto prefs = restored.preferences();
        QCOMPARE(prefs["uiLanguage"].toString(), "en");
        QCOMPARE(prefs["baseUrls"].toMap()["openai-responses"].toString(), baseUrl);
        QMap<QString, QString> dictionaryLabels;
        for (const auto &option : prefs["dictionaries"].toList()) {
            const auto service = option.toMap();
            dictionaryLabels.insert(service["id"].toString(), service["label"].toString());
        }
        QCOMPARE(dictionaryLabels.value("free-dictionary"), "Free Dictionary · English");
        QCOMPARE(dictionaryLabels.value("gemini"), "Gemini API (AI Studio)");
        auto missing = factory.create({View::Translation, "word", {}});
        QVERIFY(!missing);
        QCOMPARE(missing.error(), "Service unavailable. Choose another service in settings.");
        const QVariantMap reset{{"openai-responses", ""}};
        restored.apply({{"uiLanguage", "zh-CN"}, {"baseUrls", reset}});
        QVERIFY(!store.contains("baseUrls/openai-responses"));
        QCOMPARE(qtTrId("nav.settings"), "设置");
        store.clear();
    }

    void systemSettings()
    {
        AppSettings store;
        store.setValue("logLevel", "off");
        ScreenCapture capture;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        TestShortcuts keys;
        {
            Controller controller(session, glossary, factory.catalog());
            DesktopActions desktop(controller, capture, keys);
            QCOMPARE(controller.logLevels(), QStringList({"debug", "info", "warn", "error"}));
            QCOMPARE(controller.logLevel(), "info");
            QVERIFY(!controller.setLogLevel("off"));
            QVERIFY(!controller.setLogLevel("unknown"));
            QQmlApplicationEngine engine;
            auto *root = loadDesktop(engine, controller, desktop);
            QVERIFY(root && QTest::qWaitForWindowExposed(root));
            root->setProperty("editing", true);
            QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
            const auto item = [root](const QString &id) { return findItem(root->contentItem(), id); };
            const auto click = [root](QQuickItem *button) {
                QTest::mouseClick(root, Qt::LeftButton, {}, button->mapToScene(button->boundingRect().center()).toPoint());
            };
            auto *link = item("section-system");
            auto *secret = item("OPENAI_API_KEY");
            auto *info = item("logLevel-info");
            auto *save = item("save");
            QVERIFY(link && secret && info && save);
            QVERIFY(link->isVisible() && !info->isVisible());
            secret->setProperty("text", "unsaved-key");
            QSignalSpy generalChanges(&controller, &Controller::settingsChanged);
            click(link);
            QTRY_VERIFY(info->isVisible() && info->property("checked").toBool());
            QVERIFY(!save->isVisible() && !secret->isVisible() && !item("logLevel-off"));
            if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
                QTest::qWait(200);
                root->grabWindow().save("settings-system.png");
            }
            root->resize(root->minimumSize());
            QTest::qWait(80);
            for (const auto &level : controller.logLevels()) {
                auto *option = item("logLevel-" + level);
                QVERIFY(option && option->isVisible());
                click(option);
                QCOMPARE(controller.logLevel(), level);
                QCOMPARE(store.value("logLevel").toString(), level);
                for (const auto &other : controller.logLevels())
                    QCOMPARE(item("logLevel-" + other)->property("checked").toBool(), other == level);
            }
            QCOMPARE(generalChanges.count(), 0);
            QVERIFY(!store.contains("translationId"));
            click(item("section-general"));
            QTRY_VERIFY(save->isVisible());
            QCOMPARE(item("OPENAI_API_KEY")->property("text").toString(), "unsaved-key");
            controller.apply({{"uiLanguage", "en"}});
            QTRY_COMPARE(link->property("text").toString(), "System settings");
            if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
                root->setProperty("editing", true);
                QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
                click(link);
                QTest::qWait(200);
                root->grabWindow().save("settings-system-en-small.png");
            }
        }
        Controller restored(session, glossary, factory.catalog());
        QCOMPARE(restored.logLevel(), "error");
    }

    void preprocessingSettings_data() { platformRows(); }

    void preprocessingSettings()
    {
        QFETCH(bool, mobile);
        AppSettings store;
        store.setValue("uiLanguage", "en");
        FakeCapture capture;
        FakeFactory factory;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        FakeNetwork network;
        const auto services = makeApiFactory(network);
        Controller controller(session, glossary, services.catalog());
        ScreenCapture screen;
        TestShortcuts keys;
        DesktopActions desktop(controller, screen, keys);
        MobileInput input;
        QQmlApplicationEngine engine;
        auto *root = mobile ? loadMobile(engine, controller, input) : loadDesktop(engine, controller, desktop);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        if (mobile) {
            QVERIFY(QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QString, QString()), Q_ARG(QString, QString())));
        } else {
            root->resize(730, 580);
            root->setProperty("editing", true);
            QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
        }
        const auto item = [root](const QString &id) { return findItem(root->contentItem(), id); };
        const auto click = panelClick(root, mobile);
        auto *key = item("OPENAI_API_KEY");
        QVERIFY(key && key->isVisible());
        key->setProperty("text", "unsaved-key");
        QVERIFY(QMetaObject::invokeMethod(key, "textEdited"));
        click(mobile ? "openPreprocessing" : "section-preprocessing");
        auto *script = item("preprocessingScript");
        auto *sample = item("preprocessingSample");
        auto *output = item("preprocessingOutput");
        const auto saveName = mobile ? "saveSettings" : "savePreprocessing";
        QVERIFY(script && sample && output && item(saveName));
        QTRY_VERIFY(script->isVisible() && script->width() > 0);
        auto *save = item(saveName);
        QTRY_VERIFY(save->mapToScene({0, save->height()}).y() <= root->height());
        click("preprocessingExample");
        QTRY_COMPARE(output->property("text").toString(), "An international team arrived.\n\nNext paragraph.");
        panelPreview(root)(mobile ? "preprocessing-mobile.png" : "preprocessing-desktop.png");
        script->setProperty("text", "join\nbad");
        QVERIFY(!item(saveName)->isEnabled());
        QVERIFY(controller.setPreprocessingScript("join\nbad").contains("2"));
        QVERIFY(!store.contains("preprocessingScript"));
        const QString rules = "join-tight\nreplace \"abc\", \"xyz\"";
        script->setProperty("text", rules);
        sample->setProperty("text", "ab\nc");
        QCOMPARE(output->property("text").toString(), "xyz");
        QVERIFY(factory.calls.isEmpty());
        click(saveName);
        QCOMPARE(controller.preprocessingScript(), rules);
        QVERIFY(!store.contains("translationId"));
        if (!mobile)
            click("section-general");
        QTRY_VERIFY(key->isVisible());
        QCOMPARE(key->property("text").toString(), "unsaved-key");
        controller.begin(CaptureMode::Text);
        capture.select("ab\nc");
        QCOMPARE(factory.calls.last().text, "xyz");
        UserSettings restored(services.catalog(), {});
        QCOMPARE(restored.current().preprocessingScript, rules);
        QVERIFY(!restored.setPreprocessingScript("invalid").isEmpty());
        QCOMPARE(store.value("preprocessingScript").toString(), rules);
        QVERIFY(restored.setPreprocessingScript("").isEmpty());
        QVERIFY(store.value("preprocessingScript").toString().isEmpty());
    }

    void resultActions_data() { platformRows(); }

    void resultActions()
    {
        QFETCH(bool, mobile);
        FakeCapture capture;
        FakeFactory factory;
        factory.features = Capability::CombinedLookup | Capability::Streaming;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        FakeNetwork network;
        Controller controller(session, glossary, makeApiFactory(network).catalog());
        ScreenCapture screen;
        TestShortcuts keys;
        DesktopActions desktop(controller, screen, keys);
        MobileInput input;
        QQmlApplicationEngine engine;
        auto *root = mobile ? loadMobile(engine, controller, input) : loadDesktop(engine, controller, desktop);
        QVERIFY(root);
        auto *window = mobile ? root : root->findChild<QQuickWindow *>("popup");
        QVERIFY(window);
        auto *copy = findItem(window->contentItem(), "copyResult");
        auto *retry = findItem(window->contentItem(), "retry");
        auto *progress = findItem(window->contentItem(), "resultProgress");
        auto *body = findItem(window->contentItem(), "resultText");
        QVERIFY(copy && retry && progress && body);
        QVERIFY(!controller.result().active());

        controller.begin(CaptureMode::Text);
        capture.select("underlined");
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QVERIFY(controller.result().switchable());
        emit session.status(qtTrId("status.done"));
        QVERIFY(!copy->isVisible() && !retry->isVisible());
        const QStringList lines{"Refining"};
        emit factory.current->preview({}, lines);
        if (mobile)
            QCOMPARE(body->property("text").toString(), qtTrId("status.translating"));
        else
            QTRY_VERIFY(progress->height() > 0 && progress->isVisible());
        QVERIFY(!controller.result().preview() && !copy->isVisible());
        emit factory.current->preview("草稿", lines);
        QVERIFY(controller.result().preview() && !copy->isVisible());
        controller.toggle();
        QVERIFY(controller.result().dictionary() && !copy->isVisible());
        QVERIFY(controller.result().progress().isEmpty());
        controller.toggle();
        QCOMPARE(body->property("text").toString(), "草稿");
        QCOMPARE(controller.result().progress(), lines);
        QCOMPARE(factory.calls.size(), 1);

        emit factory.current->finished(tl::make_unexpected(QString("retry later")), true);
        QVERIFY(retry->isVisible() && !copy->isVisible());
        QVERIFY(QMetaObject::invokeMethod(retry, "clicked"));
        QCOMPARE(factory.calls.size(), 2);
        QVERIFY(!retry->isVisible() && !copy->isVisible());
        const auto translation = QString("完整译文").repeated(20);
        emit factory.current->finished(LookupOutput{translation, {sampleEntry()}});
        emit session.status("unrelated");
        QVERIFY(copy->isVisible() && !retry->isVisible());
        QCOMPARE(body->property("text").toString(), translation);
        if (!mobile)
            QVERIFY(body->property("animating").toBool());
        QVERIFY(QMetaObject::invokeMethod(copy, "clicked"));
        QCOMPARE(QGuiApplication::clipboard()->text(), translation);
        controller.toggle();
        QVERIFY(controller.result().dictionary() && copy->isVisible());
        QVERIFY(QMetaObject::invokeMethod(copy, "clicked"));
        const auto entry = QGuiApplication::clipboard()->text();
        QVERIFY(entry.startsWith("underlined") && entry.contains("标有下划线的"));
        controller.toggle();
        QCOMPARE(controller.result().content(), translation);
        QCOMPARE(factory.calls.size(), 2);
        controller.dismiss();
        QVERIFY(!controller.result().active() && !copy->isVisible());
    }

    void reviewAnimation()
    {
        ScreenCapture screen;
        FakeCapture capture;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        TestShortcuts keys;
        Controller controller(session, glossary, factory.catalog());
        DesktopActions desktop(controller, screen, keys);
        QQmlApplicationEngine engine;
        auto *root = loadDesktop(engine, controller, desktop);
        QVERIFY(root);
        auto *popup = root->findChild<QQuickWindow *>("popup");
        QVERIFY(popup);
        auto *body = findItem(popup->contentItem(), "resultText");
        auto *copy = findItem(popup->contentItem(), "copyResult");
        QVERIFY(body && copy);
        Settings settings;
        settings.translator = "openai-responses";
        settings.apiKeys["OPENAI_API_KEY"] = "test";
        settings.translationPolicy.loopConfirm = true;
        session.begin(CaptureMode::Text, settings);
        capture.select("A misty morning by the lake.");
        QVERIFY(QTest::qWaitForWindowExposed(popup));
        const auto send = [&](const QJsonObject &event) {
            network.reply->chunk("data: " + QJsonDocument(event).toJson(QJsonDocument::Compact) + "\n\n");
        };
        const auto announce = [&](const QString &name) {
            send({{"type", "response.output_item.added"}, {"output_index", 0},
                  {"item", QJsonObject{{"type", "function_call"}, {"name", name}}}});
        };
        int sequence = 0;
        const auto finish = [&](const QString &name, const QJsonObject &args) {
            const QJsonObject call{{"type", "function_call"}, {"name", name}, {"call_id", QString::number(++sequence)},
                {"arguments", QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact))}};
            send({{"type", "response.completed"}, {"response", QJsonObject{{"status", "completed"},
                 {"output", QJsonArray{call}}}}});
        };
        const auto uuid = [&] {
            const auto history = QJsonDocument::fromJson(network.body)["input"].toArray();
            return QJsonDocument::fromJson(history.last()["output"].toString().toUtf8())["uuid"].toString();
        };
        const auto running = [&] { return body->property("animating").toBool(); };
        const QString first = "清晨，薄雾笼罩着湖面。\n远处的山峰慢慢变得清晰。\n一只白鹭悄悄掠过水面。";
        announce("write_translation");
        send({{"type", "response.function_call_arguments.delta"}, {"output_index", 0},
              {"delta", "{\"translation\":\"清晨，薄雾"}});
        QVERIFY(running() && !copy->isVisible());
        finish("write_translation", {{"translation", first}});
        QCOMPARE(body->property("text").toString(), first);
        QTRY_VERIFY(!running());
        auto version = first;
        const auto revise = [&](const QString &before, const QString &after) {
            announce("edit-uuid");
            QVERIFY(!running());
            const QJsonObject edit{{"old", before}, {"new", after}, {"occurrence", 0}};
            finish("edit-uuid", {{"uuid", uuid()}, {"edits", QJsonArray{edit}}});
            version.replace(before, after);
            QCOMPARE(body->property("text").toString(), version);
            QVERIFY(running() && !copy->isVisible());
            QTRY_VERIFY(!running());
        };
        revise("山峰慢慢变得清晰", "山峦渐渐显出轮廓");
        revise("悄悄掠过", "无声地掠过");
        announce("confirm-uuid");
        finish("confirm-uuid", {{"uuid", uuid()}});
        QVERIFY(!running() && copy->isVisible());
        QCOMPARE(body->property("text").toString(), version);
        QCOMPARE(controller.count(), 1);
        controller.dismiss();
        QVERIFY(body->property("text").toString().isEmpty());
    }

    void translationPreview()
    {
        ScreenCapture screen;
        FakeCapture capture;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        TestShortcuts keys;
        AppSettings store;
        store.setValue("reasoningEffort/openai-responses", "invalid");
        store.setValue("reasoningEffort/chatgpt", "low");
        Controller controller(session, glossary, factory.catalog());
        DesktopActions desktop(controller, screen, keys);
        QQmlApplicationEngine engine;
        auto *root = loadDesktop(engine, controller, desktop);
        QVERIFY(root);
        root->setProperty("editing", true);
        QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
        const auto item = [root](const QString &id) { return findItem(root->contentItem(), id); };
        auto *effort = item("reasoningEffort");
        QVERIFY(effort && effort->isVisible());
        auto *strategy = item("glossaryStrategy");
        auto *tolerance = item("sourceTolerance");
        auto *thinking = item("sequentialThinking");
        auto *review = item("loopConfirm");
        QVERIFY(strategy && tolerance && thinking && review);
        QCOMPARE(strategy->property("currentValue").toString(), "translator");
        QCOMPARE(tolerance->property("currentValue").toString(), "names");
        QVERIFY(!thinking->property("checked").toBool() && !review->property("checked").toBool());
        QCOMPARE(effort->property("currentValue").toString(), "default");
        effort->setProperty("currentIndex", 5);
        QCOMPARE(effort->property("currentValue").toString(), "high");
        item("modelName-OPENAI_API_KEY")->setProperty("text", "example-reasoning-model");
        item("OPENAI_API_KEY")->setProperty("text", "test");
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
            QTest::qWait(100);
            root->grabWindow().save("settings-reasoning.png");
        }
        QVERIFY(QMetaObject::invokeMethod(item("save"), "clicked"));
        QCOMPARE(store.value("reasoningEffort/openai-responses").toString(), "high");
        QCOMPARE(store.value("reasoningEffort/chatgpt").toString(), "low");

        auto *popup = root->findChild<QQuickWindow *>("popup");
        QVERIFY(popup);
        auto *body = findItem(popup->contentItem(), "resultText");
        auto *copy = findItem(popup->contentItem(), "copyResult");
        QVERIFY(body && copy);
        desktop.begin(false);
        capture.select("A quiet morning by the lake.");
        QCOMPARE(QJsonDocument::fromJson(network.body)["reasoning"]["effort"].toString(), "high");
        const auto send = [&](QJsonObject event) {
            network.reply->chunk("data: " + QJsonDocument(event).toJson(QJsonDocument::Compact) + "\n\n");
        };
        auto *progress = findItem(popup->contentItem(), "resultProgress");
        QVERIFY(progress);
        send({{"type", "response.reasoning_summary_text.delta"}, {"delta", "**Refining the wording**\n\nDetails"}});
        send({{"type", "response.output_item.added"}, {"output_index", 1},
              {"item", QJsonObject{{"type", "function_call"}, {"name", "write_translation"}}}});
        QVERIFY(QTest::qWaitForWindowExposed(popup));
        QTRY_VERIFY(progress->height() > 0);
        QVERIFY(!copy->isVisible() && body->property("text").toString().isEmpty());
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
            QTest::qWait(300);
            popup->grabWindow().save("popup-progress.png");
        }
        const auto write = [&](const QString &text) {
            send({{"type", "response.function_call_arguments.delta"}, {"output_index", 1}, {"delta", text}});
        };
        write("{\"translation\":\"湖畔的清晨");
        QVERIFY(popup->property("preview").toBool() && !copy->isVisible());
        QCOMPARE(body->property("text").toString(), "湖畔的清晨");
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
            QTest::qWait(80);
            popup->grabWindow().save("popup-preview.png");
        }
        write(QString("长句\\n").repeated(40));
        QTRY_VERIFY(popup->height() >= 400);
        auto *scroll = findItem(popup->contentItem(), "resultScroll");
        QVERIFY(scroll);
        QTRY_VERIFY(!scroll->property("atYEnd").toBool());
        QCOMPARE(scroll->property("contentY").toInt(), 0);
        const auto end = scroll->property("contentHeight").toReal() - scroll->height();
        scroll->setProperty("contentY", end);
        QVERIFY(scroll->property("atYEnd").toBool());
        const auto position = scroll->property("contentY").toReal();
        write("倒数第二句\\n");
        QCOMPARE(scroll->property("contentY").toReal(), position);
        scroll->setProperty("contentY", 10);
        write("尾句");
        QCOMPARE(scroll->property("contentY").toInt(), 10);
        const QJsonObject call{{"type", "function_call"}, {"name", "write_translation"},
                               {"arguments", R"({"translation":"湖畔的清晨，静谧安宁。"})"}};
        const QJsonObject response{{"status", "completed"}, {"output", QJsonArray{call}}};
        send({{"type", "response.completed"}, {"response", response}});
        QVERIFY(!popup->property("preview").toBool() && copy->isVisible());
        QTRY_COMPARE(progress->height(), 0);
        QCOMPARE(body->property("text").toString(), "湖畔的清晨，静谧安宁。");
        QCOMPARE(controller.count(), 1);
        QTRY_VERIFY(popup->height() < 200);
        QCOMPARE(scroll->property("contentY").toInt(), 0);
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
            QTRY_VERIFY(!body->property("animating").toBool());
            popup->grabWindow().save("popup-complete.png");
        }
        controller.dismiss();
        QVERIFY(body->property("text").toString().isEmpty());
        controller.apply({{"reasoningEffort", "default"}});
        QVERIFY(!store.contains("reasoningEffort/openai-responses"));
        QCOMPARE(store.value("reasoningEffort/chatgpt").toString(), "low");
        root->setProperty("editing", true);
        QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
        strategy->setProperty("currentIndex", 0);
        tolerance->setProperty("currentIndex", 0);
        thinking->setProperty("checked", true);
        review->setProperty("checked", true);
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
            auto *form = item("serviceSettings");
            form->setProperty("contentY", form->property("contentHeight").toReal() - form->height());
            QTest::qWait(100);
            root->grabWindow().save("translation-policy.png");
        }
        QVERIFY(QMetaObject::invokeMethod(item("save"), "clicked"));
        UserSettings loaded(factory.catalog(), {});
        QCOMPARE(loaded.current().translationPolicy.strategy, "reader");
        QCOMPARE(loaded.current().translationPolicy.sourceTolerance, "strict");
        QVERIFY(loaded.current().translationPolicy.sequentialThinking && loaded.current().translationPolicy.loopConfirm);
        controller.apply({{"glossaryStrategy", "invalid"}, {"sourceTolerance", "unknown"}});
        QCOMPARE(controller.preferences()["glossaryStrategy"].toString(), "reader");
        QCOMPARE(controller.preferences()["sourceTolerance"].toString(), "strict");
    }

    void chatGptPreferences()
    {
        ChatGpt::Profiles profiles(AppSettings::directory());
        QVERIFY(profiles.begin());
        profiles.data["active"] = "oaiapp_12345678";
        const QJsonObject tokens{{"access_token", "only-oauth"}, {"saved_at", QDateTime::currentSecsSinceEpoch()},
                                 {"expires_in", 3600}, {"scope", "resource.invoke chatgpt.tokens.use.direct"}};
        profiles.put("oaiapp_12345678", {{"sub", "account"}, {"email", "user@example.com"}, {"tokens", tokens}});
        QVERIFY(profiles.save());
        profiles.end();
        AppSettings store;
        store.setValue("translationId", "chatgpt");
        store.setValue("dictionaryId", "chatgpt");
        store.setValue("baseUrls/chatgpt", "https://proxy.example");
        store.setValue("model", "api-model");
        store.setValue("reasoningEffort/openai-responses", "high");
        ScreenCapture screen;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(screen, factory, &glossary);
        TestShortcuts keys;
        auto vault = std::make_shared<TestVault>();
        Controller controller(session, glossary, factory.catalog(), vault);
        DesktopActions desktop(controller, screen, keys);
        QCOMPARE(vault->reads, 0);
        QCOMPARE(network.request.url(), QUrl("https://api.openai.com/v1/models"));
        QCOMPARE(network.request.rawHeader("Authorization"), "Bearer only-oauth");
        QQmlApplicationEngine engine;
        auto *root = loadDesktop(engine, controller, desktop);
        QVERIFY(root);
        const auto item = [&](const char *name) { return findItem(root->contentItem(), name); };
        root->setProperty("editing", true);
        QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
        network.reply->respond(R"({"models":[{"slug":"one","display_name":"Model One","visibility":"list"},
                                             {"slug":"two","display_name":"Model Two","visibility":"list"}]})");
        auto *picker = item("chatGptModels");
        QVERIFY(picker && picker->isVisible());
        QCOMPARE(picker->property("currentText").toString(), "Model One");
        picker->setProperty("currentIndex", 1);
        QVERIFY(QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, 1)));
        QCOMPARE(controller.chatgpt()["model"].toString(), "two");
        auto *effort = item("reasoningEffort");
        QVERIFY(effort && effort->isVisible());
        effort->setProperty("currentIndex", 3);
        QVERIFY(QMetaObject::invokeMethod(effort, "activated", Q_ARG(int, 3)));
        QCOMPARE(effort->property("currentValue").toString(), "low");
        auto *provider = item("provider");
        const auto chatGptIndex = provider->property("currentIndex");
        provider->setProperty("currentIndex", 0);
        auto *apiEffort = item("reasoningEffort");
        QVERIFY(apiEffort && apiEffort != effort);
        QCOMPARE(apiEffort->property("currentValue").toString(), "high");
        apiEffort->setProperty("currentIndex", 1);
        QVERIFY(QMetaObject::invokeMethod(apiEffort, "activated", Q_ARG(int, 1)));
        provider->setProperty("currentIndex", chatGptIndex);
        QCOMPARE(item("reasoningEffort")->property("currentValue").toString(), "low");
        provider->setProperty("currentIndex", 0);
        QCOMPARE(item("reasoningEffort")->property("currentValue").toString(), "none");
        provider->setProperty("currentIndex", chatGptIndex);
        QVERIFY(!QJsonDocument::fromVariant(controller.chatgpt()).toJson().contains("only-oauth"));
        QVERIFY(!controller.preferences()["baseUrls"].toMap().contains("chatgpt"));
        QVERIFY(item("chatGptAccounts")->isVisible() && !item("chatGptSignIn")->isVisible());
        QVERIFY(!item("remember")->isVisible() && !item("baseUrl-openai-responses")->isVisible());
        QVERIFY(item("vectorBaseUrl")->isVisible() && item("embeddingModel")->isVisible());
        QVERIFY(item("UNDERLINED_VECTOR_API_KEY")->isVisible() && item("rerankModel")->isVisible());
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
            QTest::qWait(120);
            root->grabWindow().save("settings-chatgpt-connected.png");
        }
        auto *save = item("save");
        QVERIFY(save->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(save, "clicked"));
        QCOMPARE(store.value("model").toString(), "api-model");
        QCOMPARE(store.value("reasoningEffort/chatgpt").toString(), "low");
        QCOMPARE(store.value("reasoningEffort/openai-responses").toString(), "high");
        QCOMPARE(vault->reads, 0);
        QVERIFY(item("dashboard")->property("ready").toBool());
        const QString link = "underlined://import?translationId=chatgpt&dictionaryId=chatgpt&chatgptModel=one";
        controller.importLink(link);
        auto *editor = item("setupEditor");
        QVERIFY(editor);
        QCOMPARE(findItem(editor, "chatGptModels")->property("currentValue").toString(), "one");
        QCOMPARE(controller.chatgpt()["model"].toString(), "two");
        QVERIFY(QMetaObject::invokeMethod(item("setupBack"), "clicked"));
        QCOMPARE(controller.chatgpt()["model"].toString(), "two");
        controller.importLink(link);
        QVERIFY(QMetaObject::invokeMethod(findItem(item("setupEditor"), "save"), "clicked"));
        QCOMPARE(controller.chatgpt()["model"].toString(), "one");
        QCOMPARE(store.value("model").toString(), "api-model");
        controller.signOutChatGpt();
        QVERIFY(!item("dashboard")->property("ready").toBool());
        QVERIFY(!save->isEnabled());
    }

    void languagePickers_data() { platformRows(); }

    void languagePickers()
    {
        QFETCH(bool, mobile);
        ScreenCapture screen;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(screen, factory, &glossary);
        Controller controller(session, glossary, factory.catalog());
        TestShortcuts keys;
        DesktopActions desktop(controller, screen, keys);
        MobileInput input;
        QQmlApplicationEngine engine;
        auto *root = mobile ? loadMobile(engine, controller, input) : loadDesktop(engine, controller, desktop);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        if (mobile) {
            QVERIFY(QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QString, QString()), Q_ARG(QString, QString())));
        } else {
            root->setProperty("editing", true);
            QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
        }
        const auto item = [root](const QString &name) { return findItem(root->contentItem(), name); };
        const auto choose = [&](const QString &field, const QString &query, const QString &id) {
            auto *picker = item(field);
            QVERIFY(picker);
            QTRY_VERIFY(picker->width() > 10);
            QTest::mouseClick(root, Qt::LeftButton, {}, picker->mapToScene(picker->boundingRect().center()).toPoint());
            QTRY_VERIFY_WITH_TIMEOUT(item("languageSearch"), 1000);
            auto *search = item("languageSearch");
            QVERIFY(search->property("text").toString().isEmpty());
            if (mobile)
                search->forceActiveFocus();
            QTRY_VERIFY_WITH_TIMEOUT(search->hasActiveFocus(), 1000);
            search->setProperty("text", "no such language");
            QTest::keyClick(root, Qt::Key_Return);
            QVERIFY(search->isVisible());
            search->setProperty("text", query);
            if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
                QTest::qWait(300);
                root->grabWindow().save((mobile ? "mobile-" : "desktop-") + field + ".png");
            }
            if (field == "language") {
                QTRY_VERIFY(search->mapToScene({0, search->height() + 32}).y() < root->height());
                const auto result = search->mapToScene({search->width() / 2, search->height() + 28});
                QTest::mouseClick(root, Qt::LeftButton, {}, result.toPoint());
            } else {
                QTest::keyClick(root, Qt::Key_Return);
            }
            QTRY_COMPARE_WITH_TIMEOUT(picker->property("currentValue").toString(), id, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!item("languageSearch"), 1000);
        };
        QCOMPARE(item("sourceLanguage")->property("currentValue").toString(), "AUTO");
        choose("sourceLanguage", "JPnS", "JA");
        choose("language", "xbyy", "ES");
        QCOMPARE(controller.preferences()["sourceLanguage"].toString(), "AUTO");
        QVERIFY(QMetaObject::invokeMethod(item(mobile ? "saveSettings" : "save"), "clicked"));
        QCOMPARE(AppSettings().value("sourceLanguage").toString(), "JA");
        QCOMPARE(AppSettings().value("language").toString(), "ES");
        if (mobile) {
            auto *link = item("sourceLink");
            QVERIFY(link && link->isVisible());
            QVERIFY(QMetaObject::invokeMethod(link, "clicked"));
            QTRY_VERIFY(item("languageSearch"));
            auto *search = item("languageSearch");
            search->setProperty("text", "自动");
            QVERIFY(QMetaObject::invokeMethod(search, "accepted"));
            QCOMPARE(controller.preferences()["sourceLanguage"].toString(), "AUTO");
            QCOMPARE(controller.preferences()["language"].toString(), "ES");
        } else {
            QTRY_COMPARE(root->property("slide").toDouble(), 0.0);
            choose("homeTarget", "法语", "FR");
            QCOMPARE(controller.preferences()["language"].toString(), "FR");
            QCOMPARE(controller.preferences()["sourceLanguage"].toString(), "JA");

            const auto click = panelClick(root);
            click("tab-settings");
            QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
            auto *key = item("OPENAI_API_KEY");
            QVERIFY(key && key->isVisible());
            key->setProperty("text", "unsaved-key");
            QVERIFY(QMetaObject::invokeMethod(key, "textEdited"));
            QVERIFY(item("preferences")->property("dirty").toBool());
            click("tab-home");
            QTRY_COMPARE(root->property("slide").toDouble(), 0.0);
            for (const auto *name : {"homeSource", "homeTarget"}) {
                auto *picker = item(name);
                QVERIFY2(picker && picker->isVisible() && !picker->isEnabled(), name);
            }
            QCOMPARE(controller.preferences()["language"].toString(), "FR");
            QCOMPARE(controller.preferences()["sourceLanguage"].toString(), "JA");
            click("tab-settings");
            QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
            QCOMPARE(item("OPENAI_API_KEY")->property("text").toString(), "unsaved-key");
        }
    }

    void offlinePreferences()
    {
        AppSettings().setValue("sourceLanguage", "FR");
        AppSettings().setValue("language", "ES");
        ScreenCapture screen;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(screen, factory, &glossary);
        TestShortcuts keys;
        {
            Controller controller(session, glossary, factory.catalog());
            DesktopActions desktop(controller, screen, keys);
            QQmlApplicationEngine engine;
            auto *root = loadDesktop(engine, controller, desktop);
            QVERIFY(root);
            root->setProperty("editing", true);
            QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
            const auto item = [&](const char *name) { return findItem(root->contentItem(), name); };
            auto *provider = item("provider");
            auto *source = item("sourceLanguage");
            auto *target = item("language");
            auto *action = item("modelAction");
            auto *save = item("save");
            auto *closeOutside = item("closeOnClickOutside");
            QVERIFY(provider && source && target && action && save && closeOutside);
            QVERIFY(!closeOutside->property("checked").toBool());
            QCOMPARE(source->property("currentValue").toString(), "FR");
            QVERIFY(!action->isVisible());
            provider->setProperty("currentIndex", 4);
            QCOMPARE(provider->property("currentValue").toString(), "bergamot");
            QVERIFY(source->isVisible() && target->isVisible() && action->isVisible() && save->isEnabled());
            QVERIFY(!item("OPENAI_API_KEY")->isVisible() && !item("dictionary")->isVisible());
            QCOMPARE(source->property("currentValue").toString(), "EN-US");
            QCOMPARE(target->property("currentValue").toString(), "ZH-HANS");
            QCOMPARE(source->property("count"), target->property("count"));
            QCOMPARE(action->property("text").toString(), "下载模型");
            QTRY_VERIFY(closeOutside->isVisible());
            QTest::mouseClick(root, Qt::LeftButton, {}, closeOutside->mapToScene({10, 10}).toPoint());
            QVERIFY(closeOutside->property("checked").toBool());
            if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
                QTest::qWait(120);
                root->grabWindow().save("settings-offline.png");
                root->resize(root->minimumSize());
                QTest::qWait(120);
                root->grabWindow().save("settings-offline-small.png");
            }
            QVERIFY(QMetaObject::invokeMethod(target, "activated", Q_ARG(int, 3)));
            QCOMPARE(target->property("currentValue").toString(), "JA");
            QCOMPARE(source->property("currentValue").toString(), "EN-US");
            QVERIFY(QMetaObject::invokeMethod(source, "activated", Q_ARG(int, 0)));
            QCOMPARE(source->property("currentValue").toString(), "ZH-HANS");
            QCOMPARE(target->property("currentValue").toString(), "EN-US");
            QVERIFY(!network.reply);
            QVERIFY(QMetaObject::invokeMethod(action, "clicked"));
            QVERIFY(network.reply);
            QCOMPARE(controller.offline()["active"].toString(), "zh-Hans_en");
            QCOMPARE(action->property("text").toString(), "取消下载");
            QVERIFY(QMetaObject::invokeMethod(action, "clicked"));
            QVERIFY(network.reply->aborted);
            QCOMPARE(source->property("currentValue").toString(), "ZH-HANS");
            QVERIFY(QMetaObject::invokeMethod(save, "clicked"));
            QVERIFY(!root->property("editing").toBool());
            QVERIFY(!item("dashboard")->property("ready").toBool());
            if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
                QTest::qWait(320);
                root->grabWindow().save("dashboard-offline.png");
            }
            QTRY_COMPARE(root->property("slide").toDouble(), 0.0);
            QVERIFY(QMetaObject::invokeMethod(item("homeTarget"), "activated", Q_ARG(int, 3)));
            QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
            QCOMPARE(target->property("currentValue").toString(), "JA");
            QCOMPARE(controller.preferences()["offlineModel"].toString(), "zh-Hans_en");
        }
        FakeNetwork disconnected;
        auto vault = std::make_shared<TestVault>();
        vault->data = R"({"OPENAI_API_KEY":"stored"})";
        Controller restored(session, glossary, makeApiFactory(disconnected).catalog(), vault);
        DesktopActions desktop(restored, screen, keys);
        QVERIFY(!restored.keyringBusy());
        QCOMPARE(restored.preferences()["translationId"].toString(), "bergamot");
        QCOMPARE(restored.preferences()["offlineModel"].toString(), "zh-Hans_en");
        QCOMPARE(restored.preferences()["sourceLanguage"].toString(), "FR");
        QCOMPARE(restored.preferences()["language"].toString(), "ES");
        QVERIFY(restored.preferences()["closeOnClickOutside"].toBool());
        restored.refreshQuota();
        QVERIFY(!disconnected.reply);
        restored.apply({{"keys", QVariantMap{{"OPENAI_API_KEY", "unused"}}}});
        QCOMPARE(vault->reads, 0);
        QCOMPARE(vault->writes, 0);

        QQmlApplicationEngine engine;
        auto *root = loadDesktop(engine, restored, desktop);
        QVERIFY(root);
        root->setProperty("editing", true);
        auto *provider = findItem(root->contentItem(), "provider");
        QVERIFY(provider);
        QCOMPARE(provider->property("currentValue").toString(), "bergamot");
        provider->setProperty("currentIndex", 0);
        QVERIFY(QMetaObject::invokeMethod(provider, "activated", Q_ARG(int, 0)));
        QTRY_VERIFY(!restored.keyringBusy());
        QCOMPARE(vault->reads, 1);
        QCOMPARE(provider->property("currentValue").toString(), "openai-responses");
        QCOMPARE(findItem(root->contentItem(), "sourceLanguage")->property("currentValue").toString(), "FR");
        QCOMPARE(findItem(root->contentItem(), "language")->property("currentValue").toString(), "ES");
        QVERIFY(restored.preferences()["translators"].toList().first().toMap()["ready"].toBool());
        QVERIFY(!disconnected.reply);
    }

    void offscreenReveal()
    {
        struct CountedText : TranslationText {
            int paints = 0;
            void paint(QPainter *painter) override
            {
                ++paints;
                TranslationText::paint(painter);
            }
        };
        QQuickWindow window;
        window.resize(200, 80);
        CountedText body;
        body.setParentItem(window.contentItem());
        body.setSize({180, 18});
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const auto settled = [&] {
            body.advance();
            return !body.animating();
        };

        body.display("A\n", true);
        QTRY_VERIFY(settled());
        const auto first = window.grabWindow();
        QVERIFY(!first.isNull());
        body.display("A\nSecond line", true);
        QCOMPARE(window.grabWindow(), first);
        const int initialPaints = body.paints;
        body.advance();
        QCOMPARE(window.grabWindow(), first);
        QCOMPARE(body.paints, initialPaints);

        // Scrolling to the new line must resume painting, including its final frame.
        body.setY(body.implicitHeight() / 2);
        window.grabWindow();
        QVERIFY(body.paints > initialPaints);
        const auto scrolled = body.paints;
        QTRY_VERIFY(settled());
        const auto last = window.grabWindow();
        QVERIFY(body.paints > scrolled);
        body.display(body.text(), false);
        QCOMPARE(window.grabWindow(), last);
    }

    void popupResize()
    {
        ScreenCapture screen;
        FakeCapture capture;
        FakeFactory factory;
        factory.features = Capability::Streaming | Capability::CombinedLookup;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        TestShortcuts keys;
        Controller controller(session, glossary, {});
        DesktopActions desktop(controller, screen, keys);
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)},
                                     {"desktop", QVariant::fromValue(&desktop)}});
        engine.loadFromModule("Underlined", "Result");
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *popup = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(popup);
        auto *body = findItem(popup->contentItem(), "resultText");
        auto *scroll = findItem(popup->contentItem(), "resultScroll");
        auto *progress = findItem(popup->contentItem(), "resultProgress");
        QVERIFY(body && scroll && progress);
        controller.begin(CaptureMode::Text);
        capture.select("morning");
        QVERIFY(QTest::qWaitForWindowExposed(popup));
        const auto card = [popup] {
            return popup->mask().isEmpty() ? popup->geometry() : popup->mask().boundingRect();
        };
        const auto original = card();
        const auto drag = [popup](QPoint point, QPoint delta) {
            point += popup->mask().boundingRect().topLeft();
            const auto start = popup->position();
            QTest::mousePress(popup, Qt::LeftButton, {}, point);
            QTest::mouseMove(popup, point + delta);
            QTest::mouseRelease(popup, Qt::LeftButton, {}, point + delta + start - popup->position());
        };
        const auto corner = [&] { return QRect({}, card().size()).bottomRight() - QPoint(8, 8); };
        const QString draft = "湖畔的清晨 Morning";
        const auto text = draft.repeated(60);
        emit factory.current->preview(text, {});
        QTRY_VERIFY(card().height() > 300);
        const auto adjusted = card().adjusted(0, 0, -13, -113);
        drag(corner(), {-13, -113});
        QCOMPARE(card(), adjusted);
        emit factory.current->preview(draft, {"Refining"});
        QTRY_VERIFY(!body->property("animating").toBool());
        QCOMPARE(card(), adjusted);
        QVERIFY(!body->smooth());
        const auto scale = popup->effectiveDevicePixelRatio();
        const auto origin = [&] { return body->mapToScene({0, 0}) * scale; };
        QCOMPARE(origin(), QPointF(origin().toPoint()));
        // The same line should rasterize identically at different viewport sizes,
        // even with QT_SCALE_FACTOR=1.7 where both texture dimensions round.
        const auto firstLine = [&] {
            return popup->grabWindow().copy(QRect(origin().toPoint(), QSize(180, 28) * scale));
        };
        const auto line = firstLine();
        QVERIFY(!line.isNull() && !line.allGray());
        drag({8, 8}, {47, 29});
        const auto resized = adjusted.adjusted(47, 29, 0, 0);
        QCOMPARE(card(), resized);
        QCOMPARE(origin(), QPointF(origin().toPoint()));
        QCOMPARE(firstLine(), line);
        emit factory.current->preview(text, {"Refining", "Writing"});
        QTRY_VERIFY(scroll->property("contentHeight").toReal() > scroll->height());
        const auto narrowHeight = body->implicitHeight();
        drag({2, 80}, {-73, 0});
        QTRY_VERIFY(body->implicitHeight() < narrowHeight);
        const auto wide = card();
        QCOMPARE(wide.bottomRight(), resized.bottomRight());
        emit factory.current->preview(text, {});
        QTRY_COMPARE(progress->height(), 0);
        drag(corner(), {-300, -200});
        QCOMPARE(card().size(), QSize(280, 112));
        emit factory.current->preview(text, {"Refining", "Writing"});
        QTRY_VERIFY(card().height() > 112 && scroll->height() >= 32);
        emit factory.current->finished(LookupOutput{text, {sampleEntry()}});
        QTRY_COMPARE(card().size(), QSize(280, 112));
        controller.toggle();
        QCOMPARE(card().size(), QSize(280, 112));
        QTest::mouseDClick(popup, Qt::LeftButton, {}, corner() + popup->mask().boundingRect().topLeft());
        QTRY_COMPARE(card().width(), original.width());
        QTRY_VERIFY(card().height() > original.height());
        drag(corner(), {-24, -16});
        const auto saved = card().size();
        QCOMPARE(saved.width(), original.width() - 24);
        controller.dismiss();

        controller.begin(CaptureMode::Text);
        capture.select("again");
        QVERIFY(QTest::qWaitForWindowExposed(popup));
        QCOMPARE(card().size(), saved);
        controller.dismiss();
    }

    void independentPopup()
    {
        ScreenCapture screen;
        FakeCapture capture;
        FakeNetwork network;
        const auto services = makeApiFactory(network);
        FakeFactory factory;
        factory.features = ApiFactory::defaultInference;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        TestShortcuts keys;
        Controller controller(session, glossary, services.catalog());
        DesktopActions desktop(controller, screen, keys);
        QQmlApplicationEngine engine;
        auto *root = loadDesktop(engine, controller, desktop);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        auto *popup = root->findChild<QQuickWindow *>("popup");
        QVERIFY(controller.saveGlossary(0, "Original", {}, 2, {}));
        desktop.begin(false);
        capture.select("Eos");
        QVERIFY(popup && QTest::qWaitForWindowExposed(popup));
        QVERIFY(factory.calls.last().glossary.enabled);
        auto pending = factory.current;
        QSignalSpy hidden(&controller, &Controller::hidden);
        QVERIFY(root->close());
        QVERIFY(!root->isVisible() && popup->isVisible());
        QVERIFY(controller.clearHistory());
        QVERIFY(controller.setHistory(30, "FIFO", true));
        QVERIFY(controller.saveGlossary(0, "New", {}, 2, {}));
        QVERIFY(pending && pending == factory.current);
        emit pending->finished(LookupOutput{"曙光", {}, {{"Eos", "old context"}}});
        QVERIFY(glossary.snapshot().entries().isEmpty());
        QCOMPARE(controller.historyEntries().size(), 1);
        QVERIFY(controller.result().complete());
        root->show();
        QVERIFY(QTest::qWaitForWindowExposed(root));
        const auto id = controller.historyEntries().first().toMap()["id"].toLongLong();
        QVERIFY(controller.updateHistory(id, "Eos", "黎明", 5));
        QVERIFY(controller.removeHistory(id));
        QVERIFY(controller.saveTerm(0, "Eos", "曙光"));
        QVERIFY(popup->isVisible() && hidden.isEmpty());
        QVERIFY(controller.result().complete());
    }

    void modelPicker()
    {
        qputenv("OPENAI_API_KEY", "secret");
        FakeCapture capture;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        Controller controller(session, glossary, factory.catalog());
        ScreenCapture screen;
        TestShortcuts keys;
        DesktopActions desktop(controller, screen, keys);
        QQmlApplicationEngine engine;
        auto *root = loadDesktop(engine, controller, desktop);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        auto item = [root](const QString &name) { return findItem(root->contentItem(), name); };
        const auto click = panelClick(root);
        click("tab-settings");
        QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
        QCOMPARE(network.request.url(), QUrl("https://api.openai.com/v1/models"));
        network.reply->respond(R"({"data":[{"id":"gpt-4.1-mini"},{"id":"other","max_output_tokens":512}]})");
        auto *field = item("modelChoices-OPENAI_API_KEY");
        QTRY_VERIFY(field && field->isVisible());
        QCOMPARE(field->property("currentValue").toString(), "gpt-4.1-mini");
        QVERIFY(QMetaObject::invokeMethod(field, "activated", Q_ARG(int, 1)));
        auto *limits = item("modelLimits-OPENAI_API_KEY");
        QTRY_VERIFY(limits && limits->isVisible() && limits->property("text").toString().contains("512"));
        panelPreview(root)("model-picker.png");
        click("save");
        QCOMPARE(controller.settings().current().modelFor("openai-responses"), "other");
        QVERIFY(!QJsonDocument::fromVariant(controller.modelCatalogs()).toJson().contains("secret"));
        auto *previous = network.reply;
        controller.refreshModels("openai-responses", "https://unconfirmed.example/v1", {});
        QCOMPARE(network.reply, previous);
    }

    void popupActions()
    {
        ScreenCapture screen;
        FakeCapture capture;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        TestShortcuts keys;
        Controller controller(session, glossary, factory.catalog());
        DesktopActions desktop(controller, screen, keys);
        controller.apply({{"translationId", "deepl-free"}, {"keys", QVariantMap{{"DEEPL_AUTH_KEY", "test"}}}});
        QQmlApplicationEngine engine;
        auto *root = loadDesktop(engine, controller, desktop);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        auto *popup = root->findChild<QQuickWindow *>("popup");
        QVERIFY(popup);
        auto *retry = findItem(popup->contentItem(), "retry");
        QVERIFY(retry);
        desktop.begin(false);
        capture.select("stone");
        QVERIFY(QTest::qWaitForWindowActive(popup));
        const QPoint start = popup->position();
        QTest::mousePress(popup, Qt::LeftButton, {}, {90, 22});
        QTest::mouseMove(popup, {150, 52});
        QTest::mouseRelease(popup, Qt::LeftButton, {}, {90, 22});
        const QPoint dragged = start + QPoint(60, 30);
        QTRY_COMPARE(popup->position(), dragged);
        QVERIFY(!retry->isVisible());
        network.reply->fail(QNetworkReply::HostNotFoundError);
        QTRY_VERIFY(retry->isVisible() && retry->width() > 0);
        // The action row gains a button between the pending and failed states.
        retry->parentItem()->ensurePolished();
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW"))
            popup->grabWindow().save("popup-retry.png");
        QTest::mouseClick(popup, Qt::LeftButton, {}, retry->mapToScene({14, 14}).toPoint());
        QVERIFY(!retry->isVisible() && !network.reply->isFinished());
        network.reply->respond({}, 503);
        QTRY_VERIFY(retry->isVisible());
        retry->parentItem()->ensurePolished();
        QTest::mouseClick(popup, Qt::LeftButton, {}, retry->mapToScene({14, 14}).toPoint());
        QVERIFY(!retry->isVisible() && !network.reply->isFinished());
        network.reply->respond(R"({"translations":[{"text":"石头\n石块\n岩石"}]})");
        QTRY_VERIFY(popup->height() > 140);
        QCOMPARE(popup->position(), dragged);
        root->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(root));
        QVERIFY(popup->isVisible());

        controller.apply({{"closeOnClickOutside", true}});
        desktop.begin(false);
        capture.select("another");
        QVERIFY(QTest::qWaitForWindowActive(popup));
        QCOMPARE(popup->position(), start);
        QPointer<FakeReply> pending = network.reply;
        root->requestActivate();
        QTRY_VERIFY(!popup->isVisible());
        QVERIFY(!pending || pending->aborted);
    }

    void glossaryStatusKeepsFilteredRows()
    {
        FakeFactory factory;
        factory.features = ApiFactory::defaultInference;
        FakeCapture capture;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        Controller controller(session, glossary, {});
        QVERIFY(controller.saveGlossary(0, "Book", {}, 1, {}));
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)}});
        engine.loadFromModule("Underlined", "GlossaryPanel");
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *panel = engine.rootObjects().first();
        glossary.record("two boats", {{"boats", "ships"}});
        QVERIFY(panel->property("hasCandidates").toBool());
        QSignalSpy snapshots(&controller, &Controller::glossaryChanged);
        QSignalSpy filtered(panel, SIGNAL(filteredChanged()));
        QVERIFY(filtered.isValid());
        const auto status = [panel] { return panel->property("status").toMap(); };
        QTRY_COMPARE(factory.calls.size(), 1);
        QCOMPARE(status()["resolving"].toInt(), glossary.snapshot().find("boats")->id);
        emit factory.current->finished(tl::make_unexpected(QString("unavailable")));
        QVERIFY(status()["failed"].toBool());
        QCOMPARE(status()["error"].toString(), "unavailable");
        controller.retryGlossary();
        QTRY_COMPARE(factory.calls.size(), 2);
        QVERIFY(!status()["failed"].toBool());
        QCOMPARE(snapshots.count(), 0);
        QCOMPARE(filtered.count(), 0);
        emit factory.current->finished(LookupOutput{"船"});
        QCOMPARE(snapshots.count(), 1);
        QCOMPARE(filtered.count(), 1);
        QCOMPARE(status()["resolving"].toInt(), 0);
        QVERIFY(!panel->property("hasCandidates").toBool());
        QCOMPARE(glossary.lookup("boat").matches.first().translation, "船");
    }

    void glossaryScrollPosition_data() { platformRows(); }

    void glossaryScrollPosition()
    {
        QFETCH(bool, mobile);
        ScreenCapture screen;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(screen, factory, &glossary);
        Controller controller(session, glossary, factory.catalog());
        QList<SharedTerm> terms;
        for (int i = 0; i < 60; ++i)
            terms.append({glossary.snapshot().language, QString("Term %1").arg(i), "Original"});
        QVERIFY(glossary.saveBook(0, "Book", {}, 3, {}, {}, {}, terms));
        TestShortcuts keys;
        DesktopActions desktop(controller, screen, keys);
        MobileInput input;
        QQmlApplicationEngine engine;
        auto *root = mobile ? loadMobile(engine, controller, input) : loadDesktop(engine, controller, desktop);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        const auto click = panelClick(root, mobile);
        const auto item = [root](const QString &name) { return findItem(root->contentItem(), name); };
        click(mobile ? "openGlossary" : "tab-glossary");
        if (!mobile)
            QTRY_COMPARE(root->property("slide").toDouble(), 1.0);
        QTRY_VERIFY(item("termList") && item("termList")->height() > 0);
        auto *list = item("termList");
        QSignalSpy rendered(root, &QQuickWindow::frameSwapped);
        root->update();
        QTRY_VERIFY(!rendered.isEmpty());
        const auto term = glossary.snapshot().entries().at(30);
        const auto name = QString("term-%1").arg(term.id);
        QVERIFY(QMetaObject::invokeMethod(list, "positionViewAtIndex", Q_ARG(int, 30), Q_ARG(int, 0)));
        QTRY_VERIFY(item(name));
        const auto offset = list->property("contentY").toReal() - 17;
        QVERIFY(offset > 0);
        list->setProperty("contentY", offset);
        click(name);
        QTRY_VERIFY(item("termTranslation"));
        item("termTranslation")->setProperty("text", "Updated");
        item("termMeaning")->setProperty("text", "main use");
        click("addSense");
        QTRY_VERIFY(item("senseMeaning-0") && item("senseTranslation-0"));
        item("senseMeaning-0")->setProperty("text", "other use");
        item("senseTranslation-0")->setProperty("text", "Alternate");
        click("saveTerm");
        QTRY_COMPARE(glossary.snapshot().find(term.source)->translation, "Updated");
        const TermUsage expected{"main use", {{"other use", "Alternate"}}};
        QVERIFY(glossary.snapshot().find(term.source)->usage == expected);
        list->ensurePolished();
        QCOMPARE(list->property("contentY").toReal(), offset);
        QTRY_VERIFY(item(name));
        click(name);
        QTRY_VERIFY(item("senseMeaning-0") && item("senseTranslation-0"));
        QCOMPARE(item("termMeaning")->property("text").toString(), "main use");
        QCOMPARE(item("senseMeaning-0")->property("text").toString(), "other use");
        QCOMPARE(item("senseTranslation-0")->property("text").toString(), "Alternate");
        panelPreview(root, mobile ? 100 : 220)(mobile ? "mobile-glossary-senses.png" : "glossary-senses.png");
        click("removeSense-0");
        click("saveTerm");
        QTRY_VERIFY(glossary.snapshot().find(term.source)->usage.alternatives.isEmpty());
        list->ensurePolished();
        QCOMPARE(list->property("contentY").toReal(), offset);
        QVERIFY(controller.removeTerm(term.id));
        list->ensurePolished();
        QCOMPARE(list->property("contentY").toReal(), offset);
        QVERIFY(QMetaObject::invokeMethod(list, "positionViewAtEnd"));
        QVERIFY(controller.removeTerm(glossary.snapshot().entries().last().id));
        list->ensurePolished();
        QVERIFY(list->property("atYEnd").toBool());
        item("termSearch")->setProperty("text", "Term");
        QTRY_VERIFY(list->property("atYBeginning").toBool());
    }

    void historySearchPreview()
    {
        SqliteHistory data;
        QVERIFY(data.record("Eos sent one last signal.", "曙光号发出了最后一个信号。", "AUTO", "ZH-HANS"));
        QVERIFY(data.record("The radio signal faded.", "无线电信号逐渐减弱。", "AUTO", "ZH-HANS"));
        QVERIFY(data.record("Sign the contract.", "签署合同。", "AUTO", "ZH-HANS"));
        QVERIFY(data.record("last signal", "dernier signal", "AUTO", "FR"));
        qputenv("OPENAI_API_KEY", "test");
        ScreenCapture screen;
        FakeCapture capture;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        Controller controller(session, glossary, factory.catalog());
        TestShortcuts keys;
        DesktopActions desktop(controller, screen, keys);
        QQmlApplicationEngine engine;
        auto *root = loadDesktop(engine, controller, desktop);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        auto item = [root](const QString &name) { return findItem(root->contentItem(), name); };
        const auto click = panelClick(root);
        const auto screenshot = panelPreview(root, 220);
        click("tab-history");
        QTRY_COMPARE(root->property("slide").toDouble(), 2.0);
        click("historyPreview");
        QTRY_VERIFY(item("historyPreviewQuery") && item("historyPreviewQuery")->isVisible());
        item("historyPreviewQuery")->setProperty("text", "last signal");
        QSignalSpy preview(&controller, &Controller::historyPreviewReady);
        click("historyPreviewRun");
        QTRY_COMPARE(preview.size(), 1);
        const auto examples = preview.first().first().toMap()["examples"].toList();
        QCOMPARE(examples.size(), 3);
        QCOMPARE(examples.first().toMap()["source"].toString(), "Eos sent one last signal.");
        QCOMPARE(examples.last().toMap()["keyword"].toInt(), 0);
        // The active API may have loaded its model catalog. Local search never sends history.
        QVERIFY(!network.reply || network.request.url().path().endsWith("/models"));
        QVERIFY(controller.lastHistoryCall().isEmpty());
        QTRY_VERIFY(item("historyHit-0"));
        screenshot("history-preview.png");
        click("closeHistoryPreview");
        QVERIFY(controller.setHistory(500, "FIFO", true));
        controller.begin(CaptureMode::Text);
        capture.select("We heard the last signal.");
        QVERIFY(network.reply);
        const QJsonObject tool{{"type", "function_call"}, {"call_id", "1"}, {"name", "vector_similarity_rrf"},
                               {"arguments", R"({"query":"last signal"})"}};
        network.reply->respond(QJsonDocument(QJsonObject{{"status", "completed"}, {"output", QJsonArray{tool}}}).toJson());
        QTRY_COMPARE(controller.lastHistoryCall()["query"].toString(), "last signal");
        QCOMPARE(controller.lastHistoryCall()["examples"].toList(), examples);
        const auto output = QJsonDocument::fromJson(network.body)["input"][2]["output"].toString();
        const auto sent = QJsonDocument::fromJson(output.toUtf8())["examples"].toArray();
        QCOMPARE(sent.size(), examples.size());
        for (int i = 0; i < sent.size(); ++i) {
            const auto row = examples[i].toMap();
            const QJsonObject expected{{"source", row["source"].toString()}, {"translation", row["translation"].toString()},
                                       {"source_language", "AUTO"}, {"rating", QJsonValue::Null},
                                       {"user_edited", false}, {"truncated", false}};
            QCOMPARE(sent.at(i).toObject(), expected);
        }
        controller.dismiss();
        root->resize(730, 580);
        QTRY_COMPARE(item("historyPanel")->width(), 658);
        click("historyPreview");
        QTRY_VERIFY(item("historyRecent") && item("historyRecent")->isVisible());
        click("historyRecent");
        QTRY_VERIFY(item("historyToolQuery")->property("text").toString().contains("last signal"));
        screenshot("history-recent.png");
        QVERIFY(controller.clearHistory());
        QVERIFY(controller.lastHistoryCall().isEmpty());
        QTRY_VERIFY(!item("historyHit-0"));
    }

    void translationHistory()
    {
        const auto original = QGuiApplication::palette();
        const auto restore = qScopeGuard([original] { QGuiApplication::setPalette(original); });
        auto dark = original;
        for (auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText})
            dark.setColor(role, Qt::white);
        for (auto role : {QPalette::Base, QPalette::Window, QPalette::Button})
            dark.setColor(role, Qt::black);
        QGuiApplication::setPalette(dark);

        FakeCapture capture;
        FakeFactory factory;
        FakeNetwork network;
        const auto services = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        Controller controller(session, glossary, services.catalog());
        QVERIFY(!controller.historySettings()["allowModel"].toBool());
        controller.begin(CaptureMode::Text);
        capture.select("ignored");
        QVERIFY(!factory.calls.last().history);
        emit factory.current->finished(tl::make_unexpected(QString("failure")));
        QVERIFY(controller.historyEntries().isEmpty());
        controller.begin(CaptureMode::Text);
        capture.select("stone");
        emit factory.current->finished(LookupOutput{"石头"});
        controller.begin(CaptureMode::Ocr);
        capture.select("Eos sent one last signal.");
        emit factory.current->finished(LookupOutput{"曙光号发出了最后一个信号。"});
        controller.dismiss();
        QCOMPARE(controller.historyEntries().size(), 2);

        ScreenCapture screen;
        TestShortcuts keys;
        DesktopActions desktop(controller, screen, keys);
        QQmlApplicationEngine engine;
        auto *root = loadDesktop(engine, controller, desktop);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        auto item = [root](const QString &name) { return findItem(root->contentItem(), name); };
        const auto click = panelClick(root);
        const auto preview = panelPreview(root, 220);
        QCOMPARE(controller.latestTranslation()["source"].toString(), "Eos sent one last signal.");
        QCOMPARE(controller.latestTranslation()["translation"].toString(), "曙光号发出了最后一个信号。");
        preview("dashboard-latest.png");
        click("tab-history");
        QTRY_COMPARE(root->property("slide").toDouble(), 2.0);
        auto *search = item("historySearch");
        auto *list = item("historyList");
        QVERIFY(search && list);
        search->setProperty("text", "STONE");
        QTRY_COMPARE(list->property("count").toInt(), 1);
        click("tab-home");
        QVERIFY(!list->isVisible());
        click("tab-history");
        QVERIFY(list->isVisible());
        QCOMPARE(search->property("text").toString(), "STONE");
        QTRY_COMPARE(list->property("count").toInt(), 1);
        QTRY_COMPARE(item("historyTranslation")->property("text").toString(), "石头");
        click("tab-home");
        QTRY_COMPARE(root->property("slide").toDouble(), 0.0);
        click("latestTranslation");
        QTRY_COMPARE(root->property("slide").toDouble(), 2.0);
        QVERIFY(search->property("text").toString().isEmpty());
        QCOMPARE(list->property("count").toInt(), 2);
        QCOMPARE(list->property("currentIndex").toInt(), 0);
        QVERIFY(list->property("atYBeginning").toBool());
        QCOMPARE(item("historyTranslation")->property("text").toString(), "曙光号发出了最后一个信号。");
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW"))
            root->grabWindow().save("history.png");
        root->resize(730, 580);
        QTRY_COMPARE(item("historyPanel")->width(), 658);
        search->setProperty("text", "STONE");
        QTRY_COMPARE(list->property("count").toInt(), 1);
        QTRY_COMPARE(item("historyTranslation")->property("text").toString(), "石头");
        click("editHistory");
        QTRY_VERIFY(item("historyEditTranslation") && item("historyEditTranslation")->isVisible());
        item("historyEditTranslation")->setProperty("text", "岩石");
        click("historyRating-5");
        preview("history-editor.png");
        click("historyEditSave");
        QTRY_COMPARE(item("historyTranslation")->property("text").toString(), "岩石");
        QCOMPARE(controller.historyEntries().last().toMap()["rating"].toInt(), 5);
        click("historySettings");
        QTRY_VERIFY(item("historyLimit") && item("historyLimit")->isVisible());
        for (const auto *name : {"historyLimit", "historyEviction", "historyAllowModel"}) {
            auto *content = item(name)->property("contentItem").value<QQuickItem *>();
            QVERIFY(content);
            const auto ink = content->property("color").value<QColor>();
            QVERIFY2(ink.isValid() && ink.lightness() < 128, name);
        }
        item("historyLimit")->setProperty("value", 1);
        item("historyEviction")->setProperty("currentIndex", 1);
        item("historyAllowModel")->setProperty("checked", true);
        preview("history-settings.png");
        click("historySave");
        QTRY_COMPARE(controller.historyEntries().size(), 1);
        QCOMPARE(controller.historySettings()["eviction"].toString(), "LRU");
        controller.begin(CaptureMode::Text);
        capture.select("stone");
        QVERIFY(factory.calls.last().history);
        controller.dismiss();
        click("tab-settings");
        QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
        QVERIFY(item("embeddingModel")->isVisible());
        item("vectorBaseUrl")->setProperty("text", "https://search.example/v1");
        item("UNDERLINED_VECTOR_API_KEY")->setProperty("text", "vector-secret");
        item("embeddingModel")->setProperty("text", "embed");
        item("rerankModel")->setProperty("text", "rank");
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
            auto *scroll = item("serviceSettings");
            scroll->setProperty("contentY", scroll->property("contentHeight").toReal() - scroll->height());
            QTest::qWait(100);
            root->grabWindow().save("vector-settings.png");
        }
        click("save");
        QTRY_COMPARE(controller.preferences()["embeddingModel"].toString(), "embed");
        QVERIFY(controller.preferences()["vectorCredential"].toMap()["ready"].toBool());
        QVERIFY(item("UNDERLINED_VECTOR_API_KEY")->property("text").toString().isEmpty());
        QTRY_COMPARE(root->property("slide").toDouble(), 0.0);
        controller.apply({{"uiLanguage", "en"}});
        click("tab-history");
        QTRY_COMPARE(root->property("slide").toDouble(), 2.0);
        click("historySettings");
        QTRY_VERIFY(item("historySave") && item("historySave")->isVisible());
        preview("history-settings-en.png");
        QVERIFY(item("historySave")->mapToScene({0, item("historySave")->height()}).y() < root->height());
        UserSettings restored(services.catalog(), {});
        QCOMPARE(restored.current().vector.baseUrl, "https://search.example/v1");
        QCOMPARE(restored.current().vector.rerankModel, "rank");
        QCOMPARE(restored.current().history.limit, 1);
        QVERIFY(restored.current().history.allowModel);
        click("historySave");
        click("tab-home");
        QTRY_COMPARE(root->property("slide").toDouble(), 0.0);
        root->resize(1120, 760);
        QTRY_VERIFY(item("latestTranslation")->isVisible());
        QVERIFY(controller.setHistory(2, "FIFO", false));
        controller.begin(CaptureMode::Text);
        capture.select("private");
        QVERIFY(!factory.calls.last().history);
        QVERIFY(controller.clearHistory());
        QVERIFY(controller.historyEntries().isEmpty());
        QVERIFY(controller.latestTranslation().isEmpty());
        QVERIFY(!item("latestTranslation")->isVisible());
    }

    void glossaries()
    {
        ScreenCapture screen;
        FakeCapture capture;
        TestShortcuts keys;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        Controller controller(session, glossary, factory.catalog());
        DesktopActions desktop(controller, screen, keys);
        QQmlApplicationEngine engine;
        auto *root = loadDesktop(engine, controller, desktop);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        auto item = [root](const QString &name) { return findItem(root->contentItem(), name); };
        const auto click = panelClick(root);
        const auto preview = panelPreview(root, 220);
        click("tab-glossary");
        QTRY_COMPARE(root->property("slide").toDouble(), 1.0);
        QVERIFY(item("glossaryPanel")->isVisible());
        QVERIFY(item("importGlossary")->isVisible());
        QVERIFY(!item("exportGlossary")->isVisible());
        preview("glossary-empty.png");
        click("newGlossary");
        QTRY_VERIFY(item("glossaryName"));
        item("glossaryName")->setProperty("text", "星海航行");
        item("glossaryDescription")->setProperty("text", "科幻小说。船名意译，人物名用音译。");
        QVERIFY(item("glossaryRules"));
        item("glossaryRules")->setProperty("text", QString(2001, 'a'));
        QVERIFY(!item("saveGlossary")->isEnabled());
        const QString rules = "将英制单位换算为公制。\n时间使用 24 小时制。";
        item("glossaryRules")->setProperty("text", rules);
        auto *effort = item("glossaryEffort");
        QVERIFY(effort && effort->isVisible());
        auto *modelField = item("glossaryModel");
        QVERIFY(modelField && modelField->isVisible());
        QTRY_VERIFY(modelField->width() > 180 && effort->width() > 120);
        QVERIFY(modelField->mapToScene({modelField->width(), 0}).x() < effort->mapToScene({0, 0}).x());
        QCOMPARE(effort->property("currentValue").toString(), "default");
        effort->setProperty("currentIndex", 5);
        QCOMPARE(effort->property("currentValue").toString(), "high");
        preview("glossary-create.png");
        click("saveGlossary");
        QTRY_VERIFY(controller.glossary()["active"].toInt());
        QCOMPARE(controller.glossary()["book"].toMap()["threshold"].toInt(), 3);
        QCOMPARE(controller.glossary()["book"].toMap()["reasoningEffort"].toString(), "high");
        QCOMPARE(controller.glossary()["book"].toMap()["description"].toString(), "科幻小说。船名意译，人物名用音译。");
        QCOMPARE(controller.glossary()["book"].toMap()["rules"].toString(), rules);
        QTRY_VERIFY(item("newTerm")->isVisible());
        click("newTerm");
        QTRY_VERIFY(item("termSource"));
        item("termSource")->setProperty("text", "Nova");
        item("termTranslation")->setProperty("text", "新星号");
        click("saveTerm");
        QTRY_COMPARE(item("termList")->property("count").toInt(), 1);
        QVERIFY(controller.saveTerm(0, "Helios", "赫利俄斯"));
        glossary.record("Eos sails", {{"Eos", "领航员，与赫利俄斯同船。"}});
        QTRY_COMPARE(item("termList")->property("count").toInt(), 3);
        preview("glossary.png");
        QTRY_VERIFY(item("term-3"));
        // A new delegate can already exist while ListView is still laying out its rows.
        QSignalSpy rendered(root, &QQuickWindow::frameSwapped);
        root->update();
        QTRY_VERIFY(!rendered.isEmpty());
        click("term-3");
        QTRY_VERIFY(item("termContexts"));
        QCOMPARE(item("termContexts")->property("count").toInt(), 1);
        preview("glossary-term.png");
        item("termTranslation")->setProperty("text", "厄俄斯");
        click("saveTerm");
        QTRY_COMPARE(glossary.lookup("Eos").matches.first().translation, "厄俄斯");
        item("termSearch")->setProperty("text", "新星");
        QTRY_COMPARE(item("termList")->property("count").toInt(), 1);
        item("termSearch")->setProperty("text", "");
        QVERIFY(controller.saveGlossary(0, "New project", {}, 5, "editor"));
        QVERIFY(glossary.lookup("a mile").rules.isEmpty());
        QCOMPARE(item("termList")->property("count").toInt(), 0);
        glossary.record("Nova sails", {{"Nova", "ship"}});
        QVERIFY(controller.saveTerm(glossary.snapshot().find("Nova")->id, "Nova", "新星号"));
        QVERIFY(controller.activateGlossary(1));
        QTRY_COMPARE(item("termList")->property("count").toInt(), 3);
        controller.apply({{"uiLanguage", "en"}});
        root->resize(730, 580);
        preview("glossary-small-en.png");
        click("editGlossary");
        QTRY_VERIFY(item("glossaryName"));
        QCOMPARE(item("glossaryEffort")->property("currentValue").toString(), "high");
        QCOMPARE(item("glossaryRules")->property("text").toString(), rules);
        preview("glossary-edit-en.png");
        QCOMPARE(item("contextSource")->property("currentValue").toInt(), 0);
        item("contextSource")->setProperty("currentIndex", 1);
        QCOMPARE(item("contextSource")->property("currentValue").toInt(), 2);
        click("saveGlossary");
        QTRY_COMPARE(glossary.contexts(glossary.snapshot().find("Nova")->id), QStringList{"ship"});
        QVERIFY(controller.saveTerm(0, "Novas", {}));
        const auto variant = controller.glossary()["entries"].toList().first().toMap();
        QCOMPARE(variant["inheritedFrom"].toString(), "Nova");
        QCOMPARE(variant["translation"].toString(), "新星号");
        QVERIFY(variant["savedTranslation"].toString().isEmpty());
        QVERIFY(item("exportGlossary")->isVisible());
        QVERIFY(controller.glossaryExportUrl().fileName().endsWith("星海航行.json"));
        auto *saveFile = root->findChild<QObject *>("saveGlossaryFile");
        auto *openFile = root->findChild<QObject *>("openGlossaryFile");
        QVERIFY(saveFile && openFile);
        const auto file = QUrl::fromLocalFile(directory.filePath("星海 #1.json"));
        click("exportGlossary");
        QTRY_VERIFY(saveFile->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(saveFile, "reject"));
        QTRY_VERIFY(!saveFile->property("visible").toBool());
        root->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(root));
        // An open native picker owns its path. Supply the accepted selection
        // directly so the export can only target the temporary directory.
        QVERIFY(saveFile->setProperty("selectedFile", file));
        QCOMPARE(saveFile->property("selectedFile").toUrl(), file);
        QVERIFY(QMetaObject::invokeMethod(saveFile, "accepted"));
        QVERIFY(QFileInfo::exists(file.toLocalFile()));
        QVERIFY(item("glossaryFeedback")->isVisible());
        QVERIFY(controller.activateGlossary(0));
        click("importGlossary");
        QTRY_VERIFY(openFile->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(openFile, "reject"));
        QTRY_VERIFY(!openFile->property("visible").toBool());
        root->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(root));
        QVERIFY(openFile->setProperty("selectedFile", file));
        QVERIFY(QMetaObject::invokeMethod(openFile, "accepted"));
        QTRY_VERIFY(item("glossaryImportSummary") && item("glossaryImportSummary")->isVisible());
        QCOMPARE(item("glossaryName")->property("text").toString(), "星海航行 (2)");
        QCOMPARE(item("glossaryRules")->property("text").toString(), rules);
        QCOMPARE(item("glossaryEffort")->property("currentValue").toString(), "default");
        QCOMPARE(item("glossaryImportSummary")->property("text").toString(), "Simplified Chinese (4)");
        // Let the dialog close and the overlay take focus before sending Escape.
        rendered.clear();
        root->update();
        QTRY_VERIFY(!rendered.isEmpty());
        preview("glossary-import-en.png");
        QTest::keyClick(root, Qt::Key_Escape);
        QTRY_VERIFY(!item("glossaryImportSummary") || !item("glossaryImportSummary")->isVisible());
        QCOMPARE(glossary.snapshot().active.id, 0);
        QCOMPARE(glossary.snapshot().books.size(), 2);
        QVERIFY(!controller.saveGlossary(0, "Cancelled", {}, 2, {}, "default", {}, true));
        QVERIFY(QMetaObject::invokeMethod(openFile, "accepted"));
        QTRY_VERIFY(item("glossaryName"));
        QVERIFY(QFile::remove(file.toLocalFile()));
        item("glossaryName")->setProperty("text", "Shared");
        item("glossaryRules")->setProperty("text", "Use metric.");
        click("saveGlossary");
        QTRY_COMPARE(glossary.snapshot().active.name, "Shared");
        QCOMPARE(glossary.lookup("a mile").rules, "Use metric.");
        QVERIFY(!controller.saveGlossary(0, "Repeated", {}, 2, {}, "default", {}, true));
        QCOMPARE(glossary.snapshot().entries().size(), 4);
        QVERIFY(glossary.snapshot().active.reasoningEfforts.isEmpty());
        QVERIFY(glossary.snapshot().find("Novas")->translation.isEmpty());
        QCOMPARE(glossary.lookup("Novas").matches.first().rendering(), "新星号");
        QCOMPARE(glossary.snapshot().find("Eos")->contextCount, 0);
        QVERIFY(controller.activateGlossary(1));
        QCOMPARE(glossary.snapshot().find("Eos")->contextCount, 1);
        const auto sample = QUrl::fromLocalFile(QFINDTESTDATA("../../examples/glossary.json"));
        const auto summary = controller.previewGlossary(sample);
        QCOMPARE(summary["termCount"].toInt(), 4);
        QCOMPARE(summary["languages"].toString(), "Simplified Chinese (3)  ·  French (1)");
        controller.discardGlossaryImport();
        click("tab-settings");
        QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
        QVERIFY(!item("glossaryPanel")->isVisible());
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    void mobileHistory()
    {
        FakeCapture capture;
        FakeFactory factory;
        factory.features = ApiFactory::defaultInference;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        FakeNetwork network;
        Controller controller(session, glossary, makeApiFactory(network).catalog());
        emit session.translated("Eos sent one last signal.", "曙光号发出了最后一个信号。");
        emit session.translated("A misty morning by the lake.", "湖畔的清晨，薄雾弥漫。");
        const auto entries = controller.historyEntries();
        QCOMPARE(entries.size(), 2);

        MobileInput input;
        QQmlApplicationEngine engine;
        auto *root = loadMobile(engine, controller, input);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        const auto item = [root](const QString &name) { return findItem(root->contentItem(), name); };
        const auto click = panelClick(root, true);
        const auto back = [root] { QVERIFY(QMetaObject::invokeMethod(root, "back")); };
        const auto choose = [root](const QString &sheet, const QString &option) {
            auto *actions = root->findChild<QObject *>(sheet);
            QVERIFY(actions && actions->property("visible").toBool());
            QVERIFY(QMetaObject::invokeMethod(actions, "close"));
            QVERIFY(QMetaObject::invokeMethod(actions, "chosen", Q_ARG(QString, option)));
        };
        const auto preview = panelPreview(root, 200);
        item("mobileSource")->setProperty("text", "Unfinished draft");
        click("openHistory");
        QTRY_VERIFY(item("historyList"));
        QCOMPARE(item("historyList")->property("count").toInt(), 2);
        preview("mobile-history.png");
        item("historySearch")->setProperty("text", "SIGNAL");
        QTRY_COMPARE(item("historyList")->property("count").toInt(), 1);
        const auto first = "historyRow-" + entries.last().toMap()["id"].toString();
        QTRY_VERIFY(item(first));
        click(first);
        QCOMPARE(item("historyTranslation")->property("text").toString(), "曙光号发出了最后一个信号。");
        preview("mobile-history-detail.png");
        click("copyHistory");
        QCOMPARE(QGuiApplication::clipboard()->text(), "曙光号发出了最后一个信号。");
        click("editHistory");
        QTRY_VERIFY(item("historyEditTranslation"));
        click("historyRating-4");
        item("historyEditTranslation")->setProperty("text", "曙光号发出最后的信号。");
        preview("mobile-history-editor.png");
        click("historyEditSave");
        QTRY_COMPARE(item("historyTranslation")->property("text").toString(), "曙光号发出最后的信号。");
        QCOMPARE(controller.historyEntries().last().toMap()["rating"].toInt(), 4);
        back();
        QCOMPARE(item("historySearch")->property("text").toString(), "SIGNAL");
        click("historyPreview");
        QTRY_VERIFY(item("historyHit-0"));
        preview("mobile-history-preview.png");
        click("historyRecent");
        QVERIFY(!item("historyHit-0"));
        back();
        click("historySettings");
        QVERIFY(item("historyLimit"));
        item("historyLimit")->setProperty("text", "9999");
        QVERIFY(!item("historySave")->isEnabled());
        item("historyLimit")->setProperty("text", "20");
        click("historyEviction");
        choose("historyActions", "LFU");
        item("historyAllowModel")->setProperty("checked", true);
        preview("mobile-history-settings.png");
        click("historySave");
        QCOMPARE(controller.historySettings()["limit"].toInt(), 20);
        QCOMPARE(controller.historySettings()["eviction"].toString(), "LFU");
        back();
        QCOMPARE(item("mobileSource")->property("text").toString(), "Unfinished draft");
        controller.begin(CaptureMode::Text);
        capture.select("signal");
        QVERIFY(factory.calls.last().history);
        emit factory.current->historySearched({"vector_similarity_rrf", "signal", "ZH-HANS",
                                              {{1, "signal", "信号", 0.7, 3, 0.032}}});
        controller.dismiss();
        controller.apply({{"uiLanguage", "en"}});
        click("openHistory");
        click("historyPreview");
        click("historyRecent");
        QTRY_VERIFY(item("historyHit-0"));
        QVERIFY(item("historyToolQuery")->property("text").toString().contains("signal"));
        preview("mobile-history-recent-en.png");
        root->resize(720, 360);
        QTRY_VERIFY(item("historyHit-0")->width() > 500);
        back();
        QTRY_VERIFY(item(first));
        click(first);
        click("deleteHistory");
        choose("historyDeleteConfirm", "delete");
        QCOMPARE(controller.historyEntries().size(), 1);
        QVERIFY(controller.lastHistoryCall().isEmpty());
        click("historySettings");
        item("historyLimit")->setProperty("text", "0");
        click("historySave");
        QCOMPARE(controller.historyEntries().size(), 1);
        choose("historyActions", "trim");
        QVERIFY(controller.historyEntries().isEmpty());
        QVERIFY(!controller.historySettings()["allowModel"].toBool());
        emit input.received("new selection", 0, {}, true);
        QVERIFY(root->property("tool").toString().isEmpty());
        QCOMPARE(item("mobileSource")->property("text").toString(), "new selection");
    }

    void mobileDashboard()
    {
        FakeCapture capture;
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        Controller controller(session, glossary, factory.catalog());
        MobileInput input;
        QQmlApplicationEngine engine;
        auto *root = loadMobile(engine, controller, input);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        const auto item = [root](const QString &name) { return findItem(root->contentItem(), name); };
        item("mobileSource")->setProperty("text", "Voyage");
        RequestUsage usage;
        usage.service = "openai-responses";
        usage.characters = 27;
        usage.tokens = 620;
        usage.sent = 400;
        usage.received = 2500;
        usage.quotas.tokens = {7300, 12000};
        Usage::record(usage, QDate::currentDate().addDays(-8));
        QVERIFY(QMetaObject::invokeMethod(item("openDashboard"), "clicked"));
        auto *panel = item("usagePanel");
        auto *chart = item("usageChart");
        QVERIFY(panel && chart);
        QTRY_VERIFY(chart->width() > 180 && chart->height() > 80);
        QCOMPARE(panel->property("peak").toInt(), 0);
        emit session.measured(usage);
        QCOMPARE(panel->property("peak").toInt(), 2900);
        QVERIFY(QMetaObject::invokeMethod(item("metric-tokens"), "clicked"));
        QCOMPARE(panel->property("peak").toInt(), 620);
        QVERIFY(QMetaObject::invokeMethod(item("days-30"), "clicked"));
        QCOMPARE(panel->property("period").toInt(), 30);
        QCOMPARE(item("metric-tokens")->property("text").toString(), "Tokens " + QLocale(
            controller.preferences()["uiLanguage"].toString()).toString(1240));
        QTRY_VERIFY(chart->mapToScene({chart->width(), chart->height()}).y() < root->height());
        QTest::mouseClick(root, Qt::LeftButton, {}, chart->mapToScene({chart->width() - 5, 12}).toPoint());
        QTRY_COMPARE(panel->property("cursor").toInt(), 29);
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW"))
            root->grabWindow().save("mobile-dashboard.png");
        QVERIFY(QMetaObject::invokeMethod(item("days-7"), "clicked"));
        QCOMPARE(panel->property("cursor").toInt(), -1);
        controller.apply({{"uiLanguage", "en"}});
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
            QTest::qWait(80);
            root->grabWindow().save("mobile-dashboard-en.png");
        }
        root->resize(720, 360);
        QTRY_VERIFY(chart->width() > 500);
        QVERIFY(QMetaObject::invokeMethod(root, "back"));
        QVERIFY(!item("usagePanel"));
        QCOMPARE(item("mobileSource")->property("text").toString(), "Voyage");
    }

    void mobileGlossary()
    {
        FakeCapture capture;
        FakeFactory factory;
        factory.features = ApiFactory::defaultInference;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        FakeNetwork network;
        Controller controller(session, glossary, makeApiFactory(network).catalog());
        MobileInput input;
        QQmlApplicationEngine engine;
        auto *root = loadMobile(engine, controller, input);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        const auto item = [root](const QString &name) { return findItem(root->contentItem(), name); };
        const auto click = panelClick(root, true);
        const auto preview = panelPreview(root);
        preview("mobile-home-tools.png");
        emit input.received("Nova", 0, {}, false);
        emit session.present({{}, View::Translation, "新星号", ResultState::Complete, true});
        preview("mobile-collect.png");
        click("collectTerm");
        QTRY_VERIFY(item("newGlossary"));
        preview("mobile-glossary-empty.png");
        click("newGlossary");
        QVERIFY(item("glossaryName"));
        item("glossaryName")->setProperty("text", "星海航行");
        item("glossaryModel")->setProperty("text", "editor");
        item("glossaryThreshold")->setProperty("value", 2);
        QVERIFY(item("glossaryRules"));
        item("glossaryRules")->setProperty("text", "将英制单位换算为公制。");
        preview("mobile-glossary-create.png");
        click("saveGlossary");
        QCOMPARE(glossary.snapshot().active.threshold, 2);
        QCOMPARE(glossary.snapshot().active.rules, "将英制单位换算为公制。");
        QCOMPARE(glossary.snapshot().active.models.value("openai-responses"), "editor");
        QTRY_VERIFY(item("termSource"));
        QCOMPARE(item("termSource")->property("text").toString(), "Nova");
        QCOMPARE(item("termTranslation")->property("text").toString(), "新星号");
        click("saveTerm");
        QCOMPARE(glossary.lookup("Nova").matches.first().translation, "新星号");
        glossary.record("Eos sails", {{"Eos", "领航员，与赫利俄斯同船。"}});
        QTRY_COMPARE(item("termList")->property("count").toInt(), 2);
        preview("mobile-glossary.png");
        item("termSearch")->setProperty("text", "新星");
        QCOMPARE(item("termList")->property("count").toInt(), 1);
        item("termSearch")->setProperty("text", "");
        item("onlyPending")->setProperty("checked", true);
        QCOMPARE(item("termList")->property("count").toInt(), 1);
        QTRY_VERIFY(item("term-2"));
        click("term-2");
        QVERIFY(item("termContexts"));
        QCOMPARE(item("termContexts")->property("count").toInt(), 1);
        preview("mobile-glossary-term.png");
        item("termTranslation")->setProperty("text", "曙光号");
        click("saveTerm");
        QCOMPARE(item("termList")->property("count").toInt(), 0);
        QCOMPARE(glossary.lookup("Eos").matches.first().translation, "曙光号");
        click("newTerm");
        item("termSource")->setProperty("text", "Eos");
        click("saveTerm");
        QCOMPARE(glossary.error(), qtTrId("glossary.duplicate"));
        QVERIFY(QMetaObject::invokeMethod(root, "back"));
        QTRY_COMPARE(root->findChildren<QObject *>("editorActions").size(), 1);
        auto *actions = root->findChild<QObject *>("editorActions");
        QVERIFY(actions->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(actions, "chosen", Q_ARG(QString, "discard")));
        QVERIFY(!item("termSource"));
        QVERIFY(QMetaObject::invokeMethod(root, "back"));
        QTRY_VERIFY(!root->findChild<QObject *>("bookActions"));
        controller.apply({{"uiLanguage", "en"}});
        click("openGlossary");
        auto *books = root->findChild<QObject *>("bookActions");
        QVERIFY(books);
        const auto choose = [books](const QString &action) {
            QVERIFY(QMetaObject::invokeMethod(books, "chosen", Q_ARG(QString, action)));
        };
        choose("export");
        QCOMPARE(input.glossarySuggestion, controller.glossaryExportUrl());
        const auto output = QUrl::fromLocalFile(directory.filePath("mobile-glossary.json"));
        emit input.glossaryDocument(true, output);
        QVERIFY(QFileInfo::exists(output.toLocalFile()));
        choose("import");
        QVERIFY(input.glossarySuggestion.isEmpty());
        const auto sample = QUrl::fromLocalFile(QFINDTESTDATA("../../examples/glossary.json"));
        emit input.glossaryDocument(false, sample);
        QVERIFY(item("glossaryImportSummary") && item("glossaryImportSummary")->isVisible());
        QVERIFY(item("glossaryRules")->property("text").toString().isEmpty());
        preview("mobile-import-en.png");
        click("saveGlossary");
        QCOMPARE(glossary.snapshot().books.size(), 2);
        QCOMPARE(glossary.snapshot().entries().size(), 3);
        preview("mobile-glossary-en.png");
        click("glossaryPicker");
        QVERIFY(books->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(books, "close"));
        choose("export");
        choose("1");
        const auto stale = QUrl::fromLocalFile(directory.filePath("stale-export.json"));
        emit input.glossaryDocument(true, stale);
        QVERIFY(!QFileInfo::exists(stale.toLocalFile()));
        QCOMPARE(glossary.snapshot().active.id, 1);
        QCOMPARE(item("termList")->property("count").toInt(), 2);
        choose("import");
        emit input.glossaryDocument(false, sample);
        emit input.received("next", 0, {}, true);
        QVERIFY(root->property("tool").toString().isEmpty());
        QVERIFY(!controller.saveGlossary(0, "Cancelled", {}, 2, {}, "default", {}, true));
        QCOMPARE(glossary.snapshot().books.size(), 2);
    }

    void mobileNavigation()
    {
        FakeCapture capture;
        qputenv("OPENAI_API_KEY", "test-key");
        FakeFactory factory;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        FakeNetwork network;
        Controller controller(session, glossary, makeApiFactory(network).catalog());
        MobileInput input;
        QQmlApplicationEngine engine;
        auto *root = loadMobile(engine, controller, input);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        auto *source = findItem(root->contentItem(), "mobileSource");
        QVERIFY(source);
        auto *title = findItem(root->contentItem(), "serviceTitle");
        QVERIFY(title && title->isEnabled() && title->isVisible());
        emit input.received("train", 0, {}, true);
        QCOMPARE(input.selected, "train");
        const QStringList lines{"思考中… Refining the wording", "工具调用 #1 · write_translation"};
        emit session.present({{}, View::Translation, {}, ResultState::Waiting, true, {}, false, lines});
        auto *body = findItem(root->contentItem(), "resultText");
        auto *progress = findItem(root->contentItem(), "resultProgress");
        auto *resultScroll = findItem(root->contentItem(), "resultScroll");
        QVERIFY(body && progress && resultScroll);
        QCOMPARE(progress->height(), 0);
        QCOMPARE(body->property("text").toString(), qtTrId("status.translating"));
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
            QTest::qWait(80);
            root->grabWindow().save("mobile-progress.png");
        }
        const auto longDraft = QString("火车\n").repeated(40);
        emit session.present({{}, View::Translation, longDraft, ResultState::Preview, true, {}, false, lines});
        QTRY_VERIFY(resultScroll->height() > 100 && !resultScroll->property("atYEnd").toBool());
        QCOMPARE(resultScroll->property("contentY").toInt(), 0);
        resultScroll->setProperty("contentY", 50);
        // The text moves with the content. A painted viewport pinned to contentY
        // would stay at the origin and have to redraw on every scroll frame.
        QVERIFY(body->height() > resultScroll->height());
        QCOMPARE(body->mapToItem(resultScroll, QPointF()).y(), -50);
        emit session.present({{}, View::Translation, longDraft + "末尾", ResultState::Preview, true, {}, false, lines});
        QCOMPARE(body->property("text").toString(), longDraft + "末尾");
        QCOMPARE(resultScroll->property("contentY").toInt(), 50);
        const auto revised = QString(longDraft).replace(9, 2, "列车") + "末尾";
        emit session.present({{}, View::Translation, revised, ResultState::Preview, true, {}, false, lines});
        QCOMPARE(body->property("text").toString(), revised);
        QCOMPARE(resultScroll->property("contentY").toInt(), 50);
        emit session.present({{}, View::Translation, revised, ResultState::Complete, true, {}, false, {}, true});
        QTRY_COMPARE(progress->height(), 0);
        QCOMPARE(resultScroll->property("contentY").toInt(), 50);
        QCOMPARE(body->mapToItem(resultScroll, QPointF()).y(), -50);
        QTRY_VERIFY(resultScroll->mapToScene({0, resultScroll->height()}).y() > root->height() - 100);
        emit session.present({{}, View::Translation, "火车", ResultState::Complete, true});
        QCOMPARE(body->property("text").toString(), "火车");
        QCOMPARE(resultScroll->property("contentY").toInt(), 0);
        QVERIFY(root->property("showing").toBool());
        QVERIFY(!title->isVisible());
        auto *adjust = findItem(root->contentItem(), "adjustInput");
        QVERIFY(adjust && adjust->isVisible());
        QVERIFY(QMetaObject::invokeMethod(adjust, "clicked"));
        QVERIFY(!root->property("showing").toBool());
        QCOMPARE(source->property("text").toString(), "train");
        QVERIFY(!input.returned);
        QVERIFY(title->isEnabled() && title->isVisible());
        emit input.received("train", 0, {}, true);
        emit session.present({{}, View::Translation, "火车", ResultState::Complete, true});
        QVERIFY(QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QString, QString()), Q_ARG(QString, QString())));
        auto *save = findItem(root->contentItem(), "saveSettings");
        QVERIFY(save && save->isEnabled() && save->isVisible());
        QCOMPARE(save->property("text").toString(), qtTrId("mobile.close"));
        QVERIFY(QMetaObject::invokeMethod(save, "clicked"));
        QVERIFY(!root->property("settings").toBool());
        QVERIFY(QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QString, QString()), Q_ARG(QString, QString())));
        auto *provider = findItem(root->contentItem(), "provider");
        QVERIFY(provider);
        QCOMPARE(provider->property("currentValue").toString(), "openai-responses");
        auto *loop = findItem(root->contentItem(), "loopConfirm");
        auto *thinking = findItem(root->contentItem(), "sequentialThinking");
        QVERIFY(loop && !loop->isVisible() && thinking && !thinking->isVisible());
        auto *preferences = root->property("preferences").value<QObject *>();
        QVERIFY(preferences && preferences->setProperty("advanced", true));
        QVERIFY(loop && loop->isVisible() && thinking && thinking->isVisible());
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
            auto *scroll = loop->parentItem();
            while (scroll && !scroll->property("interactive").toBool())
                scroll = scroll->parentItem();
            QVERIFY(scroll);
            QTest::qWait(80);
            scroll->setProperty("contentY", loop->mapToItem(scroll, {0, 0}).y() - scroll->height() + 76);
            QTest::qWait(80);
            root->grabWindow().save("mobile-policy.png");
        }
        QVERIFY(QMetaObject::invokeMethod(root, "back"));
        QVERIFY(root->property("settings").toBool());
        QVERIFY(!preferences->property("advanced").toBool());
        QVERIFY(!loop->isVisible() && !thinking->isVisible());
        auto *language = findItem(root->contentItem(), "language");
        QVERIFY(language);
        QCOMPARE(language->property("currentValue").toString(), "ZH-HANS");
        QVERIFY(QMetaObject::invokeMethod(root, "back"));
        QVERIFY(!root->property("settings").toBool());
        QVERIFY(root->property("showing").toBool());
        QVERIFY(!input.returned);
        QVERIFY(QMetaObject::invokeMethod(root, "back"));
        QVERIFY(input.returned);
        QVERIFY(!root->property("showing").toBool());
        QVERIFY(source->property("text").toString().isEmpty());
        root->resize(720, 360);
        QTRY_VERIFY(source->width() > 240);

        auto *sheet = root->findChild<QObject *>("quickChoices");
        QVERIFY(sheet);
        const auto before = controller.preferences();
        QVERIFY(QMetaObject::invokeMethod(sheet, "targets"));
        QVERIFY(QMetaObject::invokeMethod(sheet, "chosen", Q_ARG(QString, "JA")));
        auto expected = before;
        expected["language"] = "JA";
        QCOMPARE(controller.preferences(), expected);
        QCOMPARE(AppSettings().value("language").toString(), "JA");
        QVERIFY(QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QString, QString()), Q_ARG(QString, QString())));
        language = findItem(root->contentItem(), "language");
        QVERIFY(language);
        const int next = language->property("currentIndex").toInt() == 0 ? 1 : 0;
        language->setProperty("currentIndex", next);
        QVERIFY(QMetaObject::invokeMethod(language, "activated", Q_ARG(int, next)));
        QCOMPARE(save->property("text").toString(), qtTrId("mobile.save"));
    }

    void mobileAdvancedSettings()
    {
        AppSettings store;
        store.setValue("glossaryStrategy", "reader");
        store.setValue("sourceTolerance", "strict");
        store.setValue("loopConfirm", true);
        store.setValue("reasoningEffort/openai-responses", "high");
        FakeCapture capture;
        FakeFactory factory;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        FakeNetwork network;
        auto vault = std::make_shared<TestVault>();
        Controller controller(session, glossary, makeApiFactory(network).catalog(), vault);
        QTRY_VERIFY(!controller.keyringBusy());
        MobileInput input;
        QQmlApplicationEngine engine;
        auto *root = loadMobile(engine, controller, input);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        QVERIFY(QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QString, QString()), Q_ARG(QString, QString())));
        auto *language = findItem(root->contentItem(), "language");
        auto *save = findItem(root->contentItem(), "saveSettings");
        QVERIFY(language && language->isVisible() && save);
        const int next = language->property("currentIndex").toInt() == 0 ? 1 : 0;
        language->setProperty("currentIndex", next);
        QVERIFY(QMetaObject::invokeMethod(language, "activated", Q_ARG(int, next)));
        const auto chosen = language->property("currentValue").toString();
        QVERIFY(QMetaObject::invokeMethod(save, "clicked"));
        QTRY_VERIFY(!root->property("settings").toBool());
        QCOMPARE(store.value("language").toString(), chosen);
        QCOMPARE(store.value("glossaryStrategy").toString(), "reader");
        QCOMPARE(store.value("sourceTolerance").toString(), "strict");
        QVERIFY(store.value("loopConfirm").toBool());
        QCOMPARE(store.value("reasoningEffort/openai-responses").toString(), "high");

        QVERIFY(QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QString, QString()), Q_ARG(QString, QString())));
        auto *key = findItem(root->contentItem(), "OPENAI_API_KEY");
        QVERIFY(key && key->isVisible());
        key->setProperty("text", "new-test-key");
        QVERIFY(QMetaObject::invokeMethod(key, "textEdited"));
        QVERIFY(QMetaObject::invokeMethod(findItem(root->contentItem(), "advancedSettings"), "clicked"));
        auto *strategy = findItem(root->contentItem(), "glossaryStrategy");
        auto *tolerance = findItem(root->contentItem(), "sourceTolerance");
        QVERIFY(strategy && strategy->isVisible() && tolerance && tolerance->isVisible());
        QCOMPARE(strategy->property("currentValue").toString(), "reader");
        QCOMPARE(tolerance->property("currentValue").toString(), "strict");
        auto *embedding = findItem(root->contentItem(), "embeddingModel");
        auto *rerank = findItem(root->contentItem(), "rerankModel");
        QVERIFY(embedding && embedding->isVisible() && rerank && rerank->isVisible());
        auto *address = findItem(root->contentItem(), "vectorBaseUrl");
        auto *vectorKey = findItem(root->contentItem(), "UNDERLINED_VECTOR_API_KEY");
        QVERIFY(address && address->isVisible() && vectorKey && vectorKey->isVisible());
        address->setProperty("text", "https://search.example/v1");
        vectorKey->setProperty("text", "search-secret");
        embedding->setProperty("text", "embed");
        rerank->setProperty("text", "rank");
        QVERIFY(QMetaObject::invokeMethod(embedding, "textEdited"));
        strategy->setProperty("currentIndex", 2);
        tolerance->setProperty("currentIndex", 1);
        QVERIFY(QMetaObject::invokeMethod(strategy, "activated", Q_ARG(int, 2)));
        QVERIFY(QMetaObject::invokeMethod(tolerance, "activated", Q_ARG(int, 1)));
        QVERIFY(QMetaObject::invokeMethod(root, "back"));
        QVERIFY(!embedding->isVisible() && !rerank->isVisible());
        QVERIFY(QMetaObject::invokeMethod(save, "clicked"));
        QTRY_VERIFY(!root->property("settings").toBool());
        QCOMPARE(store.value("glossaryStrategy").toString(), "innovator");
        QCOMPARE(store.value("sourceTolerance").toString(), "names");
        QCOMPARE(store.value("vector/embeddingModel").toString(), "embed");
        QCOMPARE(store.value("vector/rerankModel").toString(), "rank");
        QCOMPARE(store.value("vector/baseUrl").toString(), "https://search.example/v1");
        const auto stored = QJsonDocument::fromJson(*vault->data);
        QCOMPARE(stored["OPENAI_API_KEY"].toString(), "new-test-key");
        QCOMPARE(stored[VectorConfig::keyEnv].toString(), "search-secret");
    }

    void mobileSheet()
    {
        FakeCapture capture;
        FakeFactory factory;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        FakeNetwork network;
        Controller controller(session, glossary, makeApiFactory(network).catalog());
        MobileInput input;
        QQmlApplicationEngine engine;
        auto *root = loadMobile(engine, controller, input);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        auto *sheet = root->findChild<QObject *>("quickChoices");
        QVERIFY(sheet);
        const auto before = controller.preferences();
        const auto bottom = [&] { return sheet->property("y").toReal() + sheet->property("height").toReal(); };
        const auto drag = [&](int distance) {
            QVERIFY(QMetaObject::invokeMethod(sheet, "targets"));
            QTRY_VERIFY(sheet->property("opened").toBool());
            QCOMPARE(bottom(), qreal(root->height()));
            const QPoint start(root->width() / 2, sheet->property("y").toInt() + 36);
            const auto end = start + QPoint(0, distance);
            QTest::mousePress(root, Qt::LeftButton, {}, start);
            QTest::mouseMove(root, end);
            QCOMPARE(bottom(), qreal(root->height() + distance));
            QTest::mouseRelease(root, Qt::LeftButton, {}, end);
        };
        drag(120);
        QTRY_VERIFY(!sheet->property("visible").toBool());
        QCOMPARE(controller.preferences(), before);
        drag(30);
        QTRY_COMPARE(bottom(), qreal(root->height()));
        QVERIFY(sheet->property("opened").toBool());
        QCOMPARE(controller.preferences(), before);
    }

    void mobileImageNavigation()
    {
        qputenv("OPENAI_API_KEY", "test-key");
        qputenv("DEEPL_AUTH_KEY", "test-key");
        FakeCapture capture;
        FakeFactory factory;
        factory.features = Capability::ImageInput;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        FakeNetwork network;
        Controller controller(session, glossary, makeApiFactory(network).catalog());
        qunsetenv("DEEPL_AUTH_KEY");
        MobileInput input;
        connect(&input, &MobileInput::requested, &controller, &Controller::begin);
        QQmlApplicationEngine engine;
        auto *root = loadMobile(engine, controller, input);
        QVERIFY(root && QTest::qWaitForWindowExposed(root));
        auto *source = findItem(root->contentItem(), "mobileSource");
        auto *picture = findItem(root->contentItem(), "imageSelection");
        auto *scan = findItem(root->contentItem(), "scanSelection");
        auto *direct = findItem(root->contentItem(), "sendSelection");
        QVERIFY(source && picture && scan && direct);
        // Android delivers system Back to the window as a close request.
        const auto back = [&] { return !root->close() && root->isVisible(); };
        QImage sample(200, 100, QImage::Format_RGB32);
        sample.fill(Qt::white);
        const auto file = directory.filePath("selection.png");
        QVERIFY(sample.save(file));
        const auto url = QUrl::fromLocalFile(file).toString();
        source->setProperty("text", "local draft");
        emit input.received({}, 41, url, false);
        QTRY_VERIFY(scan->isVisible() && scan->isEnabled());
        QTRY_VERIFY(direct->width() > scan->width() && scan->height() >= 48);
        QVERIFY(direct->property("primary").toBool());
        QVERIFY(!scan->property("primary").toBool());
        const auto fullImage = direct->property("text").toString();
        const QRectF area(0.2, 0.1, 0.6, 0.4);
        picture->setProperty("area", area);
        QVERIFY(direct->property("text").toString() != fullImage);
        if (qEnvironmentVariableIsSet("UNDERLINED_PREVIEW")) {
            QTest::qWait(80);
            root->grabWindow().save("mobile-crop.png");
        }
        QVERIFY(QMetaObject::invokeMethod(scan, "clicked"));
        QCOMPARE(input.imageToken, 41);
        QCOMPARE(input.area, area);
        const auto first = capture.current;
        emit capture.reading(first, {});
        QVERIFY(root->property("showing").toBool());
        auto *body = findItem(root->contentItem(), "resultText");
        QVERIFY(body);
        QCOMPARE(body->property("text").toString(), qtTrId("mobile.recognizing"));
        QVERIFY(back());
        QVERIFY(scan->isVisible() && !input.returned);
        QCOMPARE(picture->property("area").toRectF(), area);

        // A new request on the same bitmap must reject the old OCR completion.
        QVERIFY(QMetaObject::invokeMethod(scan, "clicked"));
        QCOMPARE(input.imageToken, 41);
        QVERIFY(capture.current != first);
        emit capture.reading(capture.current, {});
        emit capture.finished(first, QString("stale"));
        QVERIFY(factory.calls.isEmpty());
        emit input.recognized("new");
        emit capture.finished(capture.current, QString("new"));
        QCOMPARE(factory.calls.size(), 1);
        QCOMPARE(factory.calls.first().text, "new");
        emit factory.current->finished(LookupOutput{"新", {}});
        QVERIFY(QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QString, QString()), Q_ARG(QString, QString())));
        QVERIFY(back());
        QVERIFY(controller.result().complete() && root->property("showing").toBool());
        QVERIFY(QMetaObject::invokeMethod(root, "openSettings", Q_ARG(QString, QString()), Q_ARG(QString, QString())));
        auto *language = findItem(root->contentItem(), "language");
        QVERIFY(language);
        const int next = language->property("currentIndex").toInt() == 0 ? 1 : 0;
        language->setProperty("currentIndex", next);
        QVERIFY(QMetaObject::invokeMethod(language, "activated", Q_ARG(int, next)));
        const auto chosen = language->property("currentValue").toString();
        auto *preferences = root->property("preferences").value<QObject *>();
        QVERIFY(preferences && preferences->property("dirty").toBool());
        QVERIFY(QMetaObject::invokeMethod(preferences, "saveChanges"));
        QTRY_VERIFY(!root->property("settings").toBool());
        QCOMPARE(controller.preferences()["language"].toString(), chosen);
        QVERIFY(!controller.result().active() && scan->isVisible());
        QCOMPARE(picture->property("area").toRectF(), area);
        QVERIFY(back());
        QVERIFY(!input.returned);
        QCOMPARE(source->property("text").toString(), "local draft");

        emit input.received({}, 42, url, true);
        QTRY_VERIFY(direct->isVisible() && direct->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(direct, "clicked"));
        QCOMPARE(input.imageToken, 42);
        const auto oldImage = capture.current;
        emit capture.reading(oldImage, {});
        QCOMPARE(body->property("text").toString(), qtTrId("mobile.preparing"));
        emit input.received({}, 43, url, true);
        QVERIFY(QMetaObject::invokeMethod(direct, "clicked"));
        QCOMPARE(input.imageToken, 43);
        QCOMPARE(input.area, QRectF(0, 0, 1, 1));
        emit capture.reading(capture.current, {});
        emit capture.imageReady(oldImage, "old");
        QCOMPARE(factory.calls.size(), 1);
        emit capture.imageReady(capture.current, "new");
        QCOMPARE(factory.calls.size(), 2);
        QCOMPARE(factory.calls.last().jpeg, "new");
        QVERIFY(back());
        QVERIFY(!input.returned && factory.current.isNull() && direct->isVisible());
        QVERIFY(back());
        QVERIFY(input.returned && source->property("text").toString().isEmpty());

        controller.apply({{"translationId", "deepl-free"}});
        emit input.received({}, 44, url, false);
        QTRY_VERIFY(!findItem(root->contentItem(), "sendSelection"));
        auto *ocr = findItem(root->contentItem(), "scanSelection");
        QVERIFY(ocr && ocr->isVisible() && ocr->isEnabled() && ocr->property("primary").toBool());
        QSignalSpy requests(&input, &MobileInput::requested);
        QVERIFY(QMetaObject::invokeMethod(ocr, "clicked"));
        QCOMPARE(requests.size(), 1);
        QCOMPARE(requests.first().first().value<CaptureMode>(), CaptureMode::Ocr);
    }

    void mobileCrop()
    {
        QImage sample(200, 100, QImage::Format_RGB32);
        sample.fill(Qt::white);
        const QString path = directory.filePath("crop.png");
        QVERIFY(sample.save(path));
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"width", 320}, {"height", 400}, {"source", QUrl::fromLocalFile(path)}});
        engine.load(QUrl("qrc:/qt/qml/Underlined/ImageSelection.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        QQuickWindow window;
        window.resize(320, 400);
        auto *preview = qobject_cast<QQuickItem *>(engine.rootObjects().first());
        QVERIFY(preview);
        preview->setParentItem(window.contentItem());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const auto drag = [&](QPoint from, QPoint to) {
            QTest::mousePress(&window, Qt::LeftButton, {}, from);
            QTest::mouseMove(&window, to);
            QTest::mouseRelease(&window, Qt::LeftButton, {}, to);
        };
        const auto area = [&] { return preview->property("area").toRectF(); };
        // The image occupies y=120..280. Drags starting in the letterbox must not select it.
        drag({10, 60}, {80, 160});
        QCOMPARE(area(), QRectF(0, 0, 1, 1));
        drag({240, 240}, {80, 160});
        QCOMPARE(area(), QRectF(0.25, 0.25, 0.5, 0.5));
        drag({160, 200}, {200, 220});
        QCOMPARE(area(), QRectF(0.375, 0.375, 0.5, 0.5));
        drag({120, 180}, {80, 160});
        QCOMPARE(area(), QRectF(0.25, 0.25, 0.625, 0.625));
        preview->setSize({400, 320});
        QCOMPARE(area(), QRectF(0.25, 0.25, 0.625, 0.625));
        QVERIFY(QMetaObject::invokeMethod(preview, "reset"));
        QCOMPARE(area(), QRectF(0, 0, 1, 1));
    }
#endif

    void gui()
    {
        ScreenCapture capture;
        FakeFactory factory;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        auto keys = std::make_unique<TestShortcuts>();
        FakeNetwork network;
        auto vault = std::make_shared<TestVault>();
        Controller controller(session, glossary, makeApiFactory(network).catalog(), vault);
        DesktopActions desktop(controller, capture, *keys);
        QTRY_VERIFY(!controller.keyringBusy());
        keys->bind();
        QQmlApplicationEngine engine;
        auto *root = loadDesktop(engine, controller, desktop);
        QVERIFY(root);
        auto *overlay = root->findChild<QQuickWindow *>("overlay");
        auto *popup = root->findChild<QQuickWindow *>("popup");
        QVERIFY(overlay && popup);
        QVERIFY(QTest::qWaitForWindowExposed(root));
        const bool preview = qEnvironmentVariableIsSet("UNDERLINED_PREVIEW");
        auto *panel = findItem(root->contentItem(), "usagePanel");
        auto *dashboard = findItem(root->contentItem(), "dashboard");
        auto *preferences = findItem(root->contentItem(), "preferences");
        auto *indicator = findItem(root->contentItem(), "navIndicator");
        QVERIFY(panel && dashboard && preferences && indicator);
        auto *chart = findItem(root->contentItem(), "usageChart");
        auto *month = findItem(root->contentItem(), "days-30");
        auto *week = findItem(root->contentItem(), "days-7");
        auto *traffic = findItem(root->contentItem(), "metric-traffic");
        auto *requests = findItem(root->contentItem(), "metric-requests");
        QVERIFY(chart && month && week && traffic && requests);
        if (preview) {
            QTest::qWait(100);
            root->grabWindow().save("dashboard-empty.png");
            controller.apply({{"keys", QVariantMap{{"OPENAI_API_KEY", "test-key"}}}});
            QTRY_VERIFY(!controller.keyringBusy());
            int offset = -6;
            for (const int count : {6, 13, 8, 16, 11, 18, 12}) {
                RequestUsage sample;
                sample.service = "openai-responses";
                sample.sent = 2433;
                sample.received = 1805;
                sample.characters = 27;
                sample.tokens = 620;
                sample.quotas.requests = {24, 100};
                sample.quotas.tokens = {7300, 12000};
                for (int n = 0; n < count; ++n) {
                    sample.dictionary = n % 2 == 0;
                    if (offset == 0 && n == count - 1)
                        emit session.measured(sample);
                    else
                        Usage::record(sample, QDate::currentDate().addDays(offset));
                }
                ++offset;
            }
            QTest::qWait(260);
            root->grabWindow().save("dashboard.png");
        }
        QVERIFY(QMetaObject::invokeMethod(month, "clicked"));
        QVERIFY(QMetaObject::invokeMethod(requests, "clicked"));
        QCOMPARE(panel->property("period").toInt(), 30);
        QCOMPARE(panel->property("field").toString(), "requests");
        QTest::mouseMove(root, chart->mapToScene({5, 20}).toPoint());
        QTRY_COMPARE(panel->property("cursor").toInt(), 0);
        QTest::mouseMove(root, {5, 5});
        QTRY_COMPARE(panel->property("cursor").toInt(), -1);
        QVERIFY(QMetaObject::invokeMethod(week, "clicked"));
        QVERIFY(QMetaObject::invokeMethod(traffic, "clicked"));
        QCOMPARE(panel->property("period").toInt(), 7);
        QCOMPARE(panel->property("field").toString(), "traffic");
        auto *glossaryPanel = findItem(root->contentItem(), "glossaryPanel");
        auto *historyPanel = findItem(root->contentItem(), "historyPanel");
        QVERIFY(glossaryPanel && historyPanel);
        QVERIFY(!glossaryPanel->isVisible() && !historyPanel->isVisible());
        QSignalSpy glossaryVisibility(glossaryPanel, &QQuickItem::visibleChanged);
        QSignalSpy historyVisibility(historyPanel, &QQuickItem::visibleChanged);
        const auto gutter = root->property("gutter").toInt();
        root->setProperty("editing", true);
        QVERIFY(!dashboard->isVisible() && preferences->isVisible());
        QCOMPARE(preferences->x(), gutter + 16);
        QTRY_VERIFY_WITH_TIMEOUT(root->property("slide").toDouble() > 0, 500);
        const double progress = root->property("slide").toDouble() / 3.0;
        QVERIFY(qAbs(preferences->x() - (gutter + 16 * (1 - progress))) < 0.001);
        QVERIFY(qAbs(preferences->parentItem()->opacity() - progress) < 0.001);
        QTRY_COMPARE(root->property("slide").toDouble(), 3.0);
        QVERIFY(glossaryVisibility.isEmpty() && historyVisibility.isEmpty());
        QCOMPARE(preferences->x(), gutter);
        QCOMPARE(preferences->parentItem()->opacity(), 1.0);
        auto *settingsTab = findItem(root->contentItem(), "tab-settings");
        QVERIFY(settingsTab);
        const auto tab = settingsTab->mapRectToItem(indicator, settingsTab->boundingRect());
        QVERIFY(tab.left() >= 0 && tab.right() <= indicator->width());
        QCOMPARE(tab.center(), indicator->boundingRect().center());
        QVERIFY(!dashboard->isVisible() && preferences->isVisible());
        if (preview)
            root->grabWindow().save("settings.png");
        auto *shortcuts = findItem(root->contentItem(), "section-shortcuts");
        auto *open = findItem(root->contentItem(), "configureShortcuts");
        auto *textKey = findItem(root->contentItem(), "binding-0");
        auto *ocrKey = findItem(root->contentItem(), "binding-1");
        QVERIFY(shortcuts && open && textKey && ocrKey);
        QVERIFY(QMetaObject::invokeMethod(shortcuts, "clicked"));
        QTRY_VERIFY(open->isVisible());
        QCOMPARE(textKey->property("text").toString(), "Ctrl+Alt+Z");
        QCOMPARE(ocrKey->property("text").toString(), "Ctrl+Alt+X");
        if (preview) {
            QTest::qWait(200);
            root->grabWindow().save("shortcuts.png");
        }
        QVERIFY(QMetaObject::invokeMethod(open, "clicked"));
        QVERIFY(keys->opened);
        emit keys->bindings("Meta+Z", "", "shortcuts.check");
        QCOMPARE(textKey->property("text").toString(), "Meta+Z");
        QCOMPARE(ocrKey->property("text").toString(), "未绑定");
        keys->bind();
        QVERIFY(QMetaObject::invokeMethod(findItem(root->contentItem(), "section-general"), "clicked"));
        auto *provider = findItem(root->contentItem(), "provider");
        auto *dictionary = findItem(root->contentItem(), "dictionary");
        auto *save = findItem(root->contentItem(), "save");
        auto *secret = findItem(root->contentItem(), "DEEPL_AUTH_KEY");
        QVERIFY(provider);
        QVERIFY(dictionary);
        QVERIFY(save);
        QVERIFY(secret);
        QCOMPARE(provider->property("count").toInt(), 6);
        QCOMPARE(dictionary->property("count").toInt(), 4);
        auto *openAI = findItem(root->contentItem(), "OPENAI_API_KEY");
        auto *url = findItem(root->contentItem(), "baseUrl-openai-responses");
        auto *model = findItem(root->contentItem(), "modelName-OPENAI_API_KEY");
        QVERIFY(openAI && model && url);
        QVERIFY(!secret->isVisible() && openAI->isVisible() && model->isVisible());
        model->setProperty("text", "");
        QVERIFY(!save->isEnabled());
        model->setProperty("text", "gpt-4.1-mini");
        QVERIFY(save->isEnabled());
        provider->setProperty("currentIndex", 5);
        auto *gemini = findItem(root->contentItem(), "modelName-GEMINI_API_KEY");
        QVERIFY(gemini && gemini->isVisible() && model->isVisible());
        QCOMPARE(gemini->property("text").toString(), "gemini-flash-latest");
        gemini->setProperty("text", "");
        QVERIFY(!save->isEnabled());
        gemini->setProperty("text", "gemini-3-flash-preview");
        QCOMPARE(model->property("text").toString(), "gpt-4.1-mini");
        provider->setProperty("currentIndex", 0);
        QVERIFY(!gemini->isVisible() && save->isEnabled());
        provider->setProperty("currentIndex", 5);
        QCOMPARE(gemini->property("text").toString(), "gemini-3-flash-preview");
        provider->setProperty("currentIndex", 0);
        url->setProperty("text", "invalid-hidden-draft");
        provider->setProperty("currentIndex", 1);
        QVERIFY(secret->isVisible() && openAI->isVisible() && model->isVisible());
        QVERIFY(!findItem(root->contentItem(), "reasoningEffort"));
        QCOMPARE(url->property("text").toString(), "invalid-hidden-draft");
        url->setProperty("text", "");
        if (preview) {
            QTest::qWait(120);
            root->grabWindow().save("settings-mixed.png");
        }
        url->setProperty("text", "invalid-hidden-draft");
        dictionary->setProperty("currentIndex", 1);
        provider->setProperty("currentIndex", 3);
        QCOMPARE(provider->property("currentValue").toString(), "chatgpt");
        QCOMPARE(dictionary->property("currentValue").toString(), "chatgpt");
        auto *login = findItem(root->contentItem(), "chatGptSignIn");
        QVERIFY(login && login->isVisible() && login->isEnabled());
        QVERIFY(!findItem(root->contentItem(), "baseUrl-chatgpt"));
        QVERIFY(!secret->isVisible() && !openAI->isVisible() && !model->isVisible() && !url->isVisible());
        QVERIFY(!save->isEnabled());
        QVERIFY(!controller.preferences()["baseUrls"].toMap().contains("chatgpt"));
        if (preview) {
            QTest::qWait(120);
            root->grabWindow().save("settings-chatgpt.png");
        }
        provider->setProperty("currentIndex", 1);
        QVERIFY(secret->isVisible() && login->isVisible() && !url->isVisible());
        dictionary->setProperty("currentIndex", 2);
        QVERIFY(!login->isVisible());
        QVERIFY(secret->isVisible() && !openAI->isVisible() && !model->isVisible() && !url->isVisible());
        auto *pro = findItem(root->contentItem(), "baseUrl-deepl-pro");
        QVERIFY(pro && !pro->isVisible());
        provider->setProperty("currentIndex", 2);
        QVERIFY(pro->isVisible());
        provider->setProperty("currentIndex", 1);
        secret->setProperty("text", "temporary");
        auto *uiLanguage = findItem(root->contentItem(), "uiLanguage");
        auto *address = findItem(root->contentItem(), "baseUrl-deepl-free");
        QVERIFY(uiLanguage && address);
        QCOMPARE(save->property("text").toString(), "保存设置");
        uiLanguage->setProperty("currentIndex", 1);
        QCOMPARE(address->property("placeholderText").toString(), "https://api-free.deepl.com/v2");
        address->setProperty("text", "https://user:pass@example.com/v2");
        QVERIFY(QMetaObject::invokeMethod(save, "clicked"));
        QVERIFY(root->property("editing").toBool());
        QCOMPARE(controller.preferences()["uiLanguage"].toString(), "zh-CN");
        QCOMPARE(secret->property("text").toString(), "temporary");
        QVERIFY(!AppSettings().contains("baseUrls/deepl-free"));
        address->setProperty("text", "https://proxy.example/v2");
        QVERIFY(QMetaObject::invokeMethod(save, "clicked"));
        QTRY_VERIFY(!root->property("editing").toBool());
        QVERIFY(vault->data->contains("temporary"));
        QVERIFY(!AppSettings().contains("baseUrls/openai-responses"));
        QTRY_COMPARE_WITH_TIMEOUT(save->property("text").toString(), "Save settings", 1000);
        QVERIFY(findItem(root->contentItem(), "DEEPL_AUTH_KEY")->property("text").toString().isEmpty());
        QCOMPARE(provider->property("currentValue").toString(), "deepl-free");
        QCOMPARE(dictionary->property("currentValue").toString(), "free-dictionary");
        QCOMPARE(uiLanguage->property("currentValue").toString(), "en");
        QCOMPARE(findItem(root->contentItem(), "language")->property("currentText").toString(), "Simplified Chinese");
        QCOMPARE(findItem(root->contentItem(), "ocr")->property("currentText").toString(), "English + Simplified Chinese");
        if (preview) {
            QTest::qWait(320);
            controller.refreshQuota();
            network.reply->respond(R"({"character_count":218532,"character_limit":500000})");
            QTest::qWait(250);
            root->grabWindow().save("dashboard-en.png");
            const auto full = root->size();
            root->resize(root->minimumSize());
            QTest::qWait(120);
            root->grabWindow().save("dashboard-small.png");
            root->resize(full);
            root->setProperty("editing", true);
            QTest::qWait(320);
            root->grabWindow().save("settings-en.png");
            root->resize(root->minimumSize());
            QTest::qWait(120);
            root->grabWindow().save("settings-en-small.png");
            root->resize(full);
            root->setProperty("editing", false);
        }
        root->setProperty("editing", true);
        QVERIFY(QMetaObject::invokeMethod(save, "clicked"));
        QCOMPARE(controller.preferences().value("uiLanguage").toString(), "en");
        QCOMPARE(controller.preferences().value("translationId").toString(), "deepl-free");
        QCOMPARE(controller.preferences().value("dictionaryId").toString(), "free-dictionary");
        QSignalSpy reading(&capture, &Capture::reading);
        desktop.begin(false);
        QVERIFY(QTest::qWaitForWindowExposed(overlay));
        QTest::keyClick(overlay, Qt::Key_Escape);
        QTRY_VERIFY(!overlay->isVisible());
        emit keys->activated(CaptureMode::Text);
        QVERIFY(QTest::qWaitForWindowExposed(overlay));
        QTest::mousePress(overlay, Qt::LeftButton, {}, {50, 80});
        QTest::mouseMove(overlay, {155, 80});
        QTest::mouseRelease(overlay, Qt::LeftButton, {}, {155, 80});
        QCOMPARE(reading.count(), 1);
        QVERIFY(!overlay->isVisible());
        capture.cancel(); // Supply a synthetic selection instead of reading the desktop.
        emit capture.finished(reading.first().first().toULongLong(), QString("underlined"));
        QCOMPARE(factory.calls.size(), 1);
        QCOMPARE(factory.calls.first().settings.apiKeys.value("DEEPL_AUTH_KEY"), "temporary");
        QCOMPARE(factory.calls.first().settings.baseUrls.value("deepl-free"), "https://proxy.example/v2");
        QCOMPARE(controller.status(), "Translating…");
        QVERIFY(factory.current->started);
        emit factory.current->finished(LookupOutput{"加下划线的", {}});
        QVERIFY(QTest::qWaitForWindowExposed(popup));
        QVERIFY(popup->x() > 155 && popup->y() > 80);
        if (preview)
            popup->grabWindow().save("popup.png");
        QTest::mouseClick(popup, Qt::RightButton, {}, {100, 65});
        QCOMPARE(factory.calls.size(), 2);
        QCOMPARE(factory.calls.last().view, View::Dictionary);
        emit factory.current->finished(LookupOutput{{}, {sampleEntry()}});
        auto *view = findItem(popup->contentItem(), "dictionaryView");
        QVERIFY(view && view->isVisible());
        QTRY_VERIFY(popup->height() > 220);
        QVariant copied;
        QVERIFY(QMetaObject::invokeMethod(view, "plainText", Q_RETURN_ARG(QVariant, copied)));
        QVERIFY(copied.toString().contains("阅读带下划线的文字。"));
        QVERIFY(copied.toString().contains("underlined words"));
        if (preview) {
            QTest::qWait(180);
            popup->grabWindow().save("dictionary.png");
        }
        QTest::mouseClick(popup, Qt::RightButton, {}, {100, 65});
        QCOMPARE(popup->property("dictionary").toBool(), false);
        const auto switchView = panelClick(popup);
        switchView("viewDictionary");
        QVERIFY(controller.result().dictionary());
        switchView("viewTranslation");
        QVERIFY(!controller.result().dictionary());
        QCOMPARE(factory.calls.size(), 2);
        QTest::keyClick(popup, Qt::Key_Escape);
        QTRY_VERIFY(!popup->isVisible());
        desktop.begin(true);
        QVERIFY(QTest::qWaitForWindowExposed(overlay));
        QTest::mouseClick(overlay, Qt::RightButton, {}, {42, 20});
        QVERIFY(!overlay->isVisible());
        auto *remove = findItem(root->contentItem(), "remove-DEEPL_AUTH_KEY");
        root->setProperty("editing", true);
        QVERIFY(remove && remove->isVisible());
        QVERIFY(QMetaObject::invokeMethod(remove, "clicked"));
        QVERIFY(QMetaObject::invokeMethod(save, "clicked"));
        QTRY_VERIFY(!controller.keyringBusy());
        QVERIFY(!vault->data->contains("temporary"));
    }
};

QTEST_MAIN(Tests)
#include "test_ui.moc"
