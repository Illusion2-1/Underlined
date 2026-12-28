#include "core/log.h"
#include "services/inference/openai/codec.h"
#include "services/providers.h"
#include "support/fakenetwork.h"
#include "support/fakes.h"
#include <QtTest>

namespace {
// Run in a child so we exercise the real stdout stream without capturing Qt Test.
int probe()
{
    Log::write(Log::Error, "probe.before_init");
    Log::initialize();
    Log::write(Log::Debug, "probe.debug", {{"sample", "第一行\n第二行"}});
    Log::write(Log::Error, "probe.error");

    FakeNetwork network;
    ApiFactory factory;
    registerDeepL(factory, network);
    registerFreeDictionary(factory, network);
    FakeCapture capture;
    Session session(capture, factory);
    Settings settings;
    settings.translator = "deepl-free";
    settings.dictionary = "free-dictionary";
    settings.apiKeys["DEEPL_AUTH_KEY"] = "secret-key";
    settings.baseUrls["deepl-free"] = "https://secret-proxy.example/secret-path";
    for (const auto *body : {"secret-not-json", R"({"secret-field":"secret-value"})"}) {
        session.begin(CaptureMode::Text, settings);
        capture.select("secretword");
        network.reply->respond(body);
    }
    session.begin(CaptureMode::Text, settings);
    capture.select("secretword");
    network.reply->respond("secret-response", 503);
    session.retry();
    network.reply->respond(R"({"translations":[{"text":"secret-translation"}]})");
    session.toggle();
    session.toggle();
    session.dismiss();
    session.begin(CaptureMode::Ocr, settings);
    emit capture.reading(capture.current, {});
    emit capture.finished(capture.current, tl::make_unexpected(QString("secret-error")));
    emit capture.finished(capture.current, QString("secret-late-result"));
    const auto invalid = QJsonDocument::fromJson(
        R"({"status":"completed","output":[{"type":"function_call","name":"secret-tool","arguments":"secret-data"}]})");
    InferenceInput input{};
    input.task = InferenceTask::Both;
    OpenAI::Codec codec(input, OpenAI::Route::ApiKey);
    return std::holds_alternative<Inference::Failure>(codec.complete(invalid)) ? 0 : 1;
}
}

class Tests : public QObject
{
    Q_OBJECT
private slots:
    void startupTrace()
    {
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("UNDERLINED_LOG_LEVEL", "debug");
        env.insert("QT_QPA_PLATFORM", "offscreen");
        env.insert("QT_QUICK_BACKEND", "software");
        QProcess child;
        child.setProcessEnvironment(env);
        child.start(UNDERLINED_APP_PATH, {"--smoke-test"});
        QVERIFY(child.waitForFinished(10000));
        QCOMPARE(child.exitStatus(), QProcess::NormalExit);
        QCOMPARE(child.exitCode(), 0);
        QHash<QString, QJsonObject> events;
        for (const auto &line : child.readAllStandardOutput().split('\n')) {
            if (line.isEmpty())
                continue;
            const auto entry = QJsonDocument::fromJson(line).object();
            const auto event = entry["event"].toString();
            QVERIFY(!event.isEmpty());
            events.insert(event, entry);
        }
        QCOMPARE(events["app.started"]["log_level"].toString(), "debug");
        QCOMPARE(events["settings.loaded"]["level"].toString(), "info");
        qint64 elapsed = 0;
        for (const QString &stage : QStringList{"app.initialized", "services.initialized", "desktop.initialized",
                                                "app.qml_loading", "app.ready"}) {
            const auto entry = events.value(stage);
            QCOMPARE(entry["level"].toString(), stage == "app.ready" ? "info" : "debug");
            QVERIFY(entry["elapsed_ms"].toInteger(-1) >= elapsed);
            elapsed = entry["elapsed_ms"].toInteger();
        }
        QVERIFY(events["app.exiting"]["uptime_ms"].toInteger(-1) >= elapsed);
    }

    void liveLevel()
    {
        for (const QString &override : QStringList{"", "unknown", "info", "off"}) {
            QProcess child;
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert("UNDERLINED_LOG_LEVEL", override);
            child.setProcessEnvironment(env);
            child.start(QCoreApplication::applicationFilePath(), {"--live-level"});
            QVERIFY(child.waitForFinished(5000));
            QCOMPARE(child.exitStatus(), QProcess::NormalExit);
            QCOMPARE(child.exitCode(), 0);
            const auto output = child.readAllStandardOutput();
            QCOMPARE(output.contains("probe.start"), override == "info");
            QCOMPARE(output.contains("probe.verbose"), override.isEmpty() || override == "unknown");
            QCOMPARE(output.contains("probe.quiet"), override == "info");
            QCOMPARE(output.contains("probe.final"), override != "off");
        }
    }

    void stdoutLogs_data()
    {
        QTest::addColumn<QString>("level");
        QTest::addColumn<QStringList>("expected");
        const QStringList normal{"error", "info", "warn"};
        QTest::newRow("default") << QString{} << normal;
        QTest::newRow("info") << QString("info") << normal;
        QTest::newRow("unknown") << QString("invalid") << normal;
        QTest::newRow("debug") << QString(" DEBUG ") << QStringList{"debug", "error", "info", "warn"};
        QTest::newRow("warn") << QString("warn") << QStringList{"error", "warn"};
        QTest::newRow("error") << QString("error") << QStringList{"error"};
        QTest::newRow("off") << QString("off") << QStringList{};
    }

    void stdoutLogs()
    {
        QFETCH(QString, level);
        QFETCH(QStringList, expected);
        QProcess child;
        auto env = QProcessEnvironment::systemEnvironment();
        if (level.isEmpty())
            env.remove("UNDERLINED_LOG_LEVEL");
        else
            env.insert("UNDERLINED_LOG_LEVEL", level);
        child.setProcessEnvironment(env);
        child.start(QCoreApplication::applicationFilePath(), {"--probe"});
        QVERIFY(child.waitForFinished(5000));
        QCOMPARE(child.exitStatus(), QProcess::NormalExit);
        QCOMPARE(child.exitCode(), 0);
        const auto output = child.readAllStandardOutput();
        QVERIFY(!output.contains("secret"));
        QVERIFY(!output.contains("before_init"));
        QVERIFY(!child.readAllStandardError().contains("probe."));
        QStringList levels;
        QStringList failureReasons;
        QHash<QString, QJsonObject> events;
        for (const auto &line : output.split('\n')) {
            if (line.isEmpty())
                continue;
            const auto entry = QJsonDocument::fromJson(line).object();
            QVERIFY(QDateTime::fromString(entry["time"].toString(), Qt::ISODateWithMs).isValid());
            QVERIFY(entry["pid"].toInteger() > 0);
            const auto event = entry["event"].toString();
            QVERIFY(!event.isEmpty());
            if (event == "lookup.failed")
                failureReasons.append(entry["reason"].toString());
            levels.append(entry["level"].toString());
            events.insert(event, entry);
        }
        levels.removeDuplicates();
        QCOMPARE(levels, expected);
        if (expected.contains("info")) {
            QCOMPARE(events["lookup.cancelled"]["request"], events["lookup.started"]["request"]);
            QCOMPARE(events["lookup.cancelled"]["reason"].toString(), "view_changed");
            QVERIFY(events["lookup.cancelled"]["elapsed_ms"].toInteger(-1) >= 0);
        }
        if (expected.contains("warn")) {
            QCOMPARE(failureReasons, QStringList({"invalid_json", "invalid_response", "server_error"}));
            QCOMPARE(events["tools.invalid_response"]["reason"].toString(), "error.unexpectedTool");
        }
        if (!expected.contains("debug"))
            return;
        QCOMPARE(events["probe.debug"]["sample"].toString(), "第一行\n第二行");
        QVERIFY(events["capture.reading"]["selection_ms"].toInteger(-1) >= 0);
        QVERIFY(events["capture.finished"]["elapsed_ms"].toInteger(-1) >= 0);
        QCOMPARE(events["capture.result_ignored"]["reason"].toString(), "unexpected_phase");
        QCOMPARE(events["lookup.preparing"]["request"], events["lookup.started"]["request"]);
        QCOMPARE(events["session.presenting"]["session"], events["capture.failed"]["session"]);
        QVERIFY(events["session.presenting"]["error"].toBool());
        const auto failed = events["lookup.failed"];
        const auto finished = events["lookup.finished"];
        QCOMPARE(failed["http_status"].toInt(), 503);
        QVERIFY(failed["retryable"].toBool());
        QCOMPARE(finished["http_status"].toInt(), 200);
        QCOMPARE(finished["service"].toString(), "deepl-free");
        QVERIFY(finished["elapsed_ms"].toInteger(-1) >= 0);
        QVERIFY(finished["session"].toInteger() > 0);
        QCOMPARE(failed["session"], finished["session"]);
        QVERIFY(failed["request"].toInteger() < finished["request"].toInteger());
        QCOMPARE(events["lookup.cache_hit"]["session"], finished["session"]);
        QVERIFY(events["capture.failed"]["session"].toInteger() > finished["session"].toInteger());
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains("--probe"))
        return probe();
    if (app.arguments().contains("--live-level")) {
        Log::initialize("warn");
        Log::write(Log::Info, "probe.start");
        Log::setLevel("debug");
        Log::write(Log::Debug, "probe.verbose");
        Log::setLevel("error");
        Log::write(Log::Warning, "probe.quiet");
        Log::write(Log::Error, "probe.final");
        return 0;
    }
    Tests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "test_logging.moc"
