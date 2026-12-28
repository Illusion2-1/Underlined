#include "storage/sqliteglossary.h"
#include "core/application/glossaryservice.h"
#include "services/providers.h"
#include "services/translation/bergamot/models.h"
#include "storage/appsettings.h"
#include "support/fakenetwork.h"
#include "support/fakes.h"
#include <QStandardPaths>
#include <QtTest>

class Tests : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void manualOnly()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        const auto *info = factory.catalog().find(View::Translation, "bergamot");
        QVERIFY(info && info->offline);
        auto models = info->offline;
        QVERIFY(!models->pairs().isEmpty());
        QVERIFY(!QDir(AppSettings::directory() + "/models").exists());
        Settings settings;
        settings.translator = "bergamot";
        settings.dictionary = "free-dictionary";
        FakeCapture capture;
        Session session(capture, factory);
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation value) { last = value; });
        session.begin(CaptureMode::Text, settings);
        capture.select("hello");
        QVERIFY(last.state == ResultState::Failed && !last.switchable);
        QCOMPARE(last.content, "offline.missing");
        session.toggle();
        QVERIFY(!factory.create({View::Dictionary, "hello", settings}));
        models->download("../bad");
        QVERIFY(!network.reply);

        models->download(settings.offlineModel);
        QVERIFY(network.reply);
        QCOMPARE(network.operation, QNetworkAccessManager::GetOperation);
        QCOMPARE(network.request.url().scheme(), "https");
        QCOMPARE(network.request.url().host(), "firefox-settings-attachments.cdn.mozilla.net");
        QVERIFY(!network.request.hasRawHeader("Authorization"));
        QVERIFY(network.body.isEmpty());
        models->cancel();
        QVERIFY(network.reply->aborted);
        QVERIFY(!models->installed(settings.offlineModel));
        QVERIFY(models->active().isEmpty());
    }

    void stagingAndIntegrity()
    {
        FakeNetwork network;
        QTemporaryDir dir;
        const auto digest = [](const QByteArray &bytes) {
            return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
        };
        const Bergamot::Pack pack{{"en", "de", 7}, dir.filePath("en_de"),
            {{"model", "test.bin", 4, digest("data")}, {"lex", "lex.bin", 3, digest("lex")}}};
        Bergamot::Models models(network, {pack});
        const auto id = pack.pair.id();
        models.download(id);
        auto *cancelled = network.reply;
        models.cancel();
        models.download(id);
        cancelled->respond("data");
        network.reply->respond("bad!");
        QCOMPARE(models.error(), "offline.integrityError");
        QVERIFY(QDir(dir.path()).isEmpty());
        models.download(id);
        network.reply->respond("", 403);
        QCOMPARE(models.error(), "offline.networkError");
        models.download(id);
        network.reply->respond("data");
        QVERIFY(!models.installed(id));
        QCOMPARE(models.progress(), 57);
        network.reply->respond("lex");
        QVERIFY(models.error().isEmpty());
        QVERIFY(models.installed(id));
        QVERIFY(Bergamot::Models(network, {pack}).installed(id));
        models.remove("../bad");
        QVERIFY(models.installed(id));
        // Same size, different contents. This must fail before entering Marian.
        QFile file(pack.directory + "/model");
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("oops"), 4);
        file.close();
        auto request = models.create(id, "test");
        QVERIFY(request);
        QString error;
        connect(request->get(), &Requester::finished, this, [&](LookupResult result) {
            QVERIFY(!result);
            error = result.error();
        });
        (*request)->start();
        QTRY_COMPARE(error, "offline.inferenceError");
        QCOMPARE((*request)->usage().failureReason, "offline_inference");
        models.remove(id);
        QVERIFY(QDir(dir.path()).isEmpty());

        {
            Bergamot::Models exiting(network, {pack});
            exiting.download(id);
            network.reply->respond("data");
            QVERIFY(!exiting.active().isEmpty());
        }
        QVERIFY(network.reply->aborted);
        QVERIFY(QDir(dir.path()).isEmpty());
    }

    void nativeTranslation()
    {
        // Explicit integration test only. The temporary model is deleted on exit.
        const auto id = qEnvironmentVariable("UNDERLINED_TEST_MODEL");
        if (id.isEmpty())
            QSKIP("Set UNDERLINED_TEST_MODEL to a language pair to test a real download.");
        QNetworkAccessManager network;
        auto factory = makeApiFactory(network);
        const auto *info = factory.catalog().find(View::Translation, "bergamot");
        QVERIFY(info && info->offline);
        auto models = info->offline;
        const auto fixture = qEnvironmentVariable("UNDERLINED_TEST_MODEL_DIR");
        if (!fixture.isEmpty()) {
            for (const auto &pack : Bergamot::catalog()) {
                if (pack.pair.id() != id)
                    continue;
                QVERIFY(QDir().mkpath(pack.directory));
                for (const auto &part : pack.files)
                    QVERIFY(QFile::copy(fixture + "/" + part.name, pack.directory + "/" + part.name));
            }
        } else {
            models->download(id);
        }
        QTRY_VERIFY_WITH_TIMEOUT(models->active().isEmpty(), 180000);
        QVERIFY2(models->installed(id), qPrintable(models->error()));
        models.reset();
        FakeNetwork disconnected;
        auto offline = makeApiFactory(disconnected);
        FakeCapture capture;
        SqliteGlossary repository;
        GlossaryService glossary(offline, repository);
        Session session(capture, offline, &glossary);
        Settings settings;
        settings.translator = "bergamot";
        settings.dictionary = "free-dictionary";
        settings.offlineModel = id;
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation value) { last = value; });
        QSignalSpy measured(&session, &Session::measured);
        const auto first = QString("Hello, how are you?");
        for (const auto &text : {first, QString("This is an offline translation.")}) {
            if (text != first) {
                session.begin(CaptureMode::Text, settings);
                capture.select(QString("A long sentence for cancellation. ").repeated(200));
                QTest::qSleep(15);
                session.dismiss();
                QVERIFY(measured.isEmpty());
            }
            session.begin(CaptureMode::Text, settings);
            capture.select(id.startsWith("en_") ? text : QString("今天天气很好。"));
            QVERIFY(!last.switchable);
            session.toggle();
            QTRY_VERIFY_WITH_TIMEOUT(!measured.isEmpty(), 30000);
            QCOMPARE(measured.size(), 1);
            QVERIFY2(last.state == ResultState::Complete, qPrintable(last.content));
            QVERIFY(!last.content.isEmpty());
            QVERIFY(!last.switchable);
            qInfo() << id << last.content;
            const auto usage = measured.takeLast().first().value<RequestUsage>();
            QVERIFY(!usage.failureReason);
            QCOMPARE(usage.sent + usage.received, 0);
            QVERIFY(!disconnected.reply);
        }
        if (id.startsWith("en_")) {
            glossary.configure(settings);
            QVERIFY(glossary.saveBook(0, "Voyage", {}, 3, {}));
            QVERIFY(glossary.saveTerm(0, "Eos", "★"));
            QVERIFY(glossary.saveTerm(0, "Nova", {}));
            QVERIFY(glossary.saveTerm(0, "crystal", "◆"));
            session.begin(CaptureMode::Text, settings);
            capture.select("I saw Eos and two Novas with a crystal and three crystals today.");
            QTRY_COMPARE_WITH_TIMEOUT(measured.size(), 1, 30000);
            QVERIFY2(last.state == ResultState::Complete, qPrintable(last.content));
            QVERIFY(last.content.contains("★") && last.content.contains("Novas"));
            QCOMPARE(last.content.count("◆"), 2);
            QVERIFY(!disconnected.reply);
            measured.clear();
        }
        const auto *registered = offline.catalog().find(View::Translation, "bergamot");
        QVERIFY(registered && registered->offline);
        const auto local = registered->offline;
        local->unload();
        session.begin(CaptureMode::Text, settings);
        capture.select(id.startsWith("en_") ? first : QString("今天天气很好。"));
        QTRY_COMPARE_WITH_TIMEOUT(measured.size(), 1, 30000);
        QVERIFY2(last.state == ResultState::Complete, qPrintable(last.content));
        QVERIFY(!disconnected.reply);
        local->remove(id);
        QVERIFY(!local->installed(id));
    }
};

QTEST_GUILESS_MAIN(Tests)
#include "test_offline.moc"
