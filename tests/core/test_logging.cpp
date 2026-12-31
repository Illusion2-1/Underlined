#include "core/log.h"
#include "services/inference/openai/codec.h"
#include "services/providers.h"
#include "support/fakenetwork.h"
#include "support/fakes.h"
#include <QtTest>

namespace {
void streamProbe()
{
    Log::initialize();
    FakeNetwork network;
    ApiFactory factory;
    registerOpenAI(factory, network);
    FakeCapture capture;
    Session session(capture, factory);
    Settings settings;
    settings.translator = "openai-responses";
    settings.apiKeys["OPENAI_API_KEY"] = "secret-key";
    settings.model = "secret-model";
    settings.translationPolicy.sequentialThinking = true;
    settings.translationPolicy.sourceTolerance = "unchecked";
    const auto start = [&] {
        session.begin(CaptureMode::Text, settings);
        capture.select("secret-source");
    };
    const auto send = [&](const QJsonObject &event) {
        network.reply->chunk("data: " + QJsonDocument(event).toJson(QJsonDocument::Compact) + "\n\n");
    };
    const auto call = [&](const QString &name, const QJsonObject &arguments) {
        QJsonObject item{{"type", "function_call"}, {"name", name}, {"call_id", "secret-id"},
                         {"arguments", QString::fromUtf8(QJsonDocument(arguments).toJson(QJsonDocument::Compact))}};
        send({{"type", "response.output_item.added"}, {"output_index", 0}, {"item", item}});
        send({{"type", "response.output_item.done"}, {"output_index", 0}, {"item", item}});
        send({{"type", "response.completed"}, {"response", QJsonObject{{"status", "completed"},
              {"output", QJsonArray{item}}, {"usage", QJsonObject{{"total_tokens", 42}}}}}});
    };
    start();
    send({{"type", "response.reasoning_summary_text.delta"}, {"delta", "secret-summary"}});
    call("sequential_thinking", {{"thought", "secret-note"}, {"thoughtNumber", 1},
                                 {"totalThoughts", 1}, {"nextThoughtNeeded", false}});
    call("write_translation", {{"translation", "secret-translation"}});
    start();
    call("secret-tool", {{"secret-argument", "secret"}});
    start();
    session.dismiss();
}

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
    void streamTrace()
    {
        QProcess child;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("UNDERLINED_LOG_LEVEL", "debug");
        child.setProcessEnvironment(env);
        child.start(QCoreApplication::applicationFilePath(), {"--stream-probe"});
        QVERIFY(child.waitForFinished(5000));
        QCOMPARE(child.exitCode(), 0);
        const auto output = child.readAllStandardOutput();
        QVERIFY(!output.contains("secret"));
        QHash<QString, QList<QJsonObject>> events;
        for (const auto &line : output.split('\n')) {
            if (line.isEmpty())
                continue;
            const auto entry = QJsonDocument::fromJson(line).object();
            QVERIFY(entry.contains("event"));
            events[entry["event"].toString()].append(entry);
        }
        QCOMPARE(events["network.started"].size(), 4);
        QCOMPARE(events["network.finished"].size(), 4);
        QCOMPARE(events["network.first_byte"].size(), 3);
        QCOMPARE(events["tools.call_started"].size(), 3);
        QCOMPARE(events["tools.call"].size(), 3);
        QCOMPARE(events["stream.preview_started"].size(), 1);
        QCOMPARE(events["stream.summary_started"].size(), 1);
        const auto trace = events["lookup.started"].first()["trace"].toInteger();
        QVERIFY(trace > 0);
        for (const auto &event : {"network.started", "network.finished", "tools.call_started", "tools.call"}) {
            const auto rows = events[event];
            QCOMPARE(rows[0]["trace"].toInteger(), trace);
            QCOMPARE(rows[0]["turn"].toInt(), 1);
            QCOMPARE(rows[1]["trace"].toInteger(), trace);
            QCOMPARE(rows[1]["turn"].toInt(), 2);
            QVERIFY(rows[2]["trace"].toInteger() != trace);
        }
        const auto calls = events["tools.call"];
        QCOMPARE(calls[0]["tool"].toString(), "sequential_thinking");
        QCOMPARE(calls[1]["tool"].toString(), "write_translation");
        QCOMPARE(calls[2]["tool"].toString(), "unknown");
        const auto rows = events["network.finished"];
        QCOMPARE(rows[0]["outcome"].toString(), "tool_reply");
        QCOMPARE(rows[1]["outcome"].toString(), "completed");
        QCOMPARE(rows[1]["http_status"].toInt(), 200);
        QCOMPARE(rows[1]["tokens"].toInt(), 42);
        QVERIFY(rows[1]["first_byte_ms"].toInteger(-1) >= 0);
        QVERIFY(rows[1]["elapsed_ms"].toInteger() >= rows[1]["first_byte_ms"].toInteger());
        const auto lookup = events["lookup.finished"].first();
        for (const auto *field : {"sent_bytes", "received_bytes", "tokens"})
            QCOMPARE(rows[0][field].toInteger() + rows[1][field].toInteger(), lookup[field].toInteger());
        QCOMPARE(rows[2]["reason"].toString(), "invalid_tool_call");
        QCOMPARE(rows[3]["outcome"].toString(), "cancelled");
    }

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
        QFile version(QFINDTESTDATA("../../VERSION"));
        QVERIFY(version.open(QIODevice::ReadOnly));
        QCOMPARE(events["app.started"]["version"].toString(), QString::fromLatin1(version.readAll().trimmed()));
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
    if (app.arguments().contains("--stream-probe")) {
        streamProbe();
        return 0;
    }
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
