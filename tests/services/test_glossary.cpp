#include "core/appsettings.h"
#include "services/providers.h"
#include "support/fakenetwork.h"
#include "support/fakes.h"
#include <QJsonArray>
#include <QtTest>

namespace {
Settings config()
{
    Settings result;
    result.translator = result.dictionary = "openai-responses";
    result.apiKeys["OPENAI_API_KEY"] = "test-key";
    result.apiKeys["DEEPL_AUTH_KEY"] = "deepl-key";
    return result;
}

QByteArray response(const QString &name, QJsonObject args, bool stream = false)
{
    const QJsonObject call{{"type", "function_call"}, {"name", name}, {"status", "completed"},
        {"call_id", "call-1"}, {"arguments", QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact))}};
    const QJsonObject reasoning{{"type", "reasoning"}, {"encrypted_content", "opaque"}};
    const QJsonObject root{{"status", "completed"}, {"output", QJsonArray{reasoning, call}},
                           {"usage", QJsonObject{{"total_tokens", 10}}}};
    if (!stream)
        return QJsonDocument(root).toJson();
    return "data: " + QJsonDocument(QJsonObject{{"type", "response.completed"}, {"response", root}})
        .toJson(QJsonDocument::Compact) + "\n\n";
}

QByteArray discovery(const QString &context)
{
    const QJsonObject term{{"term", "Eos"}, {"context", context}};
    return response("glossary", {{"terms", QJsonArray{term, term,
        QJsonObject{{"term", "invented"}, {"context", "not in the passage"}},
        QJsonObject{{"term", "Port"}, {"context", "known"}}}}}, true);
}

QVariantMap bySource(const Glossary &glossary, const QString &source)
{
    const auto entries = glossary.state()["entries"].toList();
    for (const auto &item : entries)
        if (item.toMap()["source"] == source)
            return item.toMap();
    return {};
}
}

class GlossaryTests : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void cleanup() { QDir(AppSettings::directory()).removeRecursively(); }

    void persistenceAndIsolation()
    {
        FakeFactory factory;
        auto settings = config();
        int first = 0;
        {
            Glossary glossary(factory);
            glossary.configure(settings, true);
            QVERIFY(!glossary.lookup("foo").enabled);
            QVERIFY(glossary.saveBook(0, "Game", "Keep names", 3, settings.translator, "editor"));
            first = glossary.state()["active"].toInt();
            QVERIFY(first);
            QVERIFY(glossary.saveTerm(0, "Nova", "诺瓦"));
            QVERIFY(!glossary.saveTerm(0, " Nova ", "duplicate"));
            QVERIFY(glossary.saveTerm(0, "Nova Prime", "新星城"));
            QVERIFY(glossary.saveTerm(0, "新星", "Nova"));
            const auto matches = glossary.lookup("Nova Prime, SuperNova, Nova. 到新星城").matches;
            QCOMPARE(matches.size(), 3);
            QCOMPARE(matches[0].rendering(), "新星城");
            QCOMPARE(matches[1].rendering(), "诺瓦");
            QCOMPARE(matches[2].rendering(), "Nova");
            QVERIFY(glossary.saveBook(0, "Space", {}, 2, settings.translator, {}));
            QVERIFY(glossary.lookup("Nova").matches.isEmpty());
            QVERIFY(glossary.saveTerm(0, "Nova", "新星"));
            QVERIFY(glossary.activate(first));
            QCOMPARE(glossary.lookup("Nova").matches.first().rendering(), "诺瓦");
            QVERIFY(glossary.activate(0));
            QVERIFY(!glossary.lookup("Nova").enabled);
            QVERIFY(glossary.activate(first));
        }
        Glossary restored(factory);
        restored.configure(settings, true);
        QCOMPARE(restored.state()["book"].toMap()["apiModel"].toString(), "editor");
        QCOMPARE(restored.lookup("Nova").description, "Keep names");
        settings.language = "FR";
        restored.configure(settings, true);
        QVERIFY(restored.lookup("Nova").matches.isEmpty());
        QVERIFY(restored.saveTerm(0, "Nova", "French"));
        settings.translator = "bergamot";
        restored.configure(settings, false);
        QCOMPARE(restored.lookup("Nova").matches.first().rendering(), "诺瓦");
        restored.record("Nova was here", {{"here", "Place"}});
        QVERIFY(bySource(restored, "here").isEmpty());
        QVERIFY(restored.removeBook(first));
        QVERIFY(!restored.lookup("Nova").enabled);
        QCOMPARE(restored.state()["books"].toList().size(), 1);
    }

    void queuedWorkAndEdits()
    {
        FakeFactory factory;
        const auto settings = config();
        Glossary glossary(factory);
        glossary.configure(settings, true);
        QVERIFY(glossary.saveBook(0, "A", "old", 2, settings.translator, {}));
        const auto first = glossary.state()["active"].toInt();
        glossary.record("Eos", {{"Eos", "a ship"}});
        const auto term = bySource(glossary, "Eos")["id"].toInt();
        QVERIFY(glossary.saveBook(0, "B", "separate", 1, settings.translator, {}));
        glossary.record("Nova", {{"Nova", "pilot"}});
        QVERIFY(glossary.activate(first));
        QCoreApplication::processEvents();
        QVERIFY(factory.calls.isEmpty());
        QCOMPARE(glossary.contexts(term), QStringList{"a ship"});
        QVERIFY(glossary.saveBook(first, "A", "new", 1, settings.translator, {}));
        QTRY_COMPARE(factory.calls.size(), 1);
        QCOMPARE(factory.calls.first().glossary.description, "new");
        QVERIFY(glossary.saveTerm(term, "Eos", "my translation"));
        QVERIFY(!factory.current);
        QCoreApplication::processEvents();
        QCOMPARE(factory.calls.size(), 1);
        QVERIFY(glossary.saveTerm(term, "Eos", {}));
        QVERIFY(glossary.contexts(term).isEmpty());
        glossary.record("Eos again", {{"Eos", "fresh start"}});
        QVERIFY(glossary.removeTerm(term));
        QCoreApplication::processEvents();
        QCOMPARE(factory.calls.size(), 1);
        QVERIFY(glossary.contexts(term).isEmpty());
    }

    void learningLoop()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        auto &glossary = session.glossary;
        const auto settings = config();
        glossary.configure(settings, true);
        QVERIFY(glossary.saveBook(0, "Voyage", "Greek myths", 2, settings.translator, "editor-model"));
        QVERIFY(glossary.saveTerm(0, "Port", "港口"));
        QVERIFY(glossary.saveTerm(0, "Unrelated", "private"));
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation p) { last = p; });
        QSignalSpy measured(&session, &Session::measured);
        QSignalSpy translated(&session, &Session::translated);
        const auto begin = [&](const QString &text, const QString &summary) {
            session.begin(CaptureMode::Text, settings);
            capture.select(text);
            auto body = QJsonDocument::fromJson(network.body);
            QCOMPARE(body["tools"][0]["name"].toString(), "glossary");
            QCOMPARE(body["tools"].toArray().size(), 1);
            QVERIFY(body["input"].toString().contains("Greek myths"));
            QVERIFY(!network.body.contains("Unrelated"));
            auto *initial = network.reply;
            initial->chunk("data: {\"type\":\"response.output_text.delta\",\"delta\":\"private\"}\n\n");
            QVERIFY(!last.preview);
            initial->chunk(discovery(summary));
            QVERIFY(network.reply != initial);
            body = QJsonDocument::fromJson(network.body);
            QCOMPARE(body["tools"][0]["name"].toString(), "write_translation");
            QCOMPARE(body["tools"][1]["name"].toString(), "write_dictionary");
            QCOMPARE(body["input"][1]["encrypted_content"].toString(), "opaque");
            QCOMPARE(body["input"][3]["type"].toString(), "function_call_output");
            QCOMPARE(body["input"][3]["call_id"].toString(), "call-1");
            QVERIFY(body["input"][3]["output"].toString().contains("港口"));
            QVERIFY(!body["input"][3]["output"].toString().contains("invented"));
        };
        const auto finish = [&] {
            network.reply->respond(response("write_translation", {{"translation", "Eos 在港口。"}}));
            QCOMPARE(last.content, "Eos 在港口。");
        };
        begin("Eos left Port", "dawn goddess");
        QVERIFY(bySource(glossary, "Eos").isEmpty());
        session.dismiss();
        QVERIFY(network.reply->aborted);
        QVERIFY(bySource(glossary, "Eos").isEmpty());
        begin("Eos left Port", "dawn goddess");
        finish();
        QCOMPARE(measured[0][0].value<RequestUsage>().tokens, 20);
        QCOMPARE(measured[0][0].value<RequestUsage>().requests, 2);
        QCOMPARE(measured[0][0].value<RequestUsage>().tokenReports, 2);
        QCOMPARE(glossary.contexts(bySource(glossary, "Eos")["id"].toInt()), QStringList{"dawn goddess"});
        begin("Eos left Port", "same selection");
        finish();
        QCOMPARE(glossary.contexts(bySource(glossary, "Eos")["id"].toInt()).size(), 1);
        begin("Eos arrived at Port", "sister of Helios");
        auto *final = network.reply;
        finish();
        session.dismiss();
        QTRY_VERIFY(network.reply != final);
        const auto editor = QJsonDocument::fromJson(network.body);
        QCOMPARE(editor["model"].toString(), "editor-model");
        QCOMPARE(editor["tools"].toArray().size(), 1);
        QCOMPARE(editor["tools"][0]["name"].toString(), "write_glossary");
        const auto prompt = QJsonDocument::fromJson(editor["input"].toString().toUtf8());
        QCOMPARE(prompt["term"].toString(), "Eos");
        QCOMPARE(prompt["description"].toString(), "Greek myths");
        QCOMPARE(prompt["contexts"].toArray(), (QJsonArray{"dawn goddess", "sister of Helios"}));
        QVERIFY(!network.body.contains("arrived") && !network.body.contains("Port"));
        network.reply->respond(response("write_glossary", {{"translation", "厄俄斯"}}));
        QCOMPARE(measured.size(), 4);
        QCOMPARE(translated.size(), 3);
        QVERIFY(bySource(glossary, "Eos")["automatic"].toBool());
        begin("Eos returns to Port", "should not be saved");
        QVERIFY(QJsonDocument::fromJson(network.body)["input"][3]["output"].toString().contains("厄俄斯"));
        network.reply->respond(response("write_translation", {{"translation", "厄俄斯回到港口。"}}));
        QCOMPARE(last.content, "厄俄斯回到港口。");
        QCOMPARE(glossary.contexts(bySource(glossary, "Eos")["id"].toInt()).size(), 2);
        QVERIFY(glossary.contexts(bySource(glossary, "Port")["id"].toInt()).isEmpty());
        QVERIFY(bySource(glossary, "invented").isEmpty());
        session.toggle();
        QCOMPARE(QJsonDocument::fromJson(network.body)["tools"][0]["name"].toString(), "write_dictionary");
        QVERIFY(!network.body.contains("Greek myths"));
    }

    void malformedAndMissingTerms()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        auto &glossary = session.glossary;
        const auto settings = config();
        glossary.configure(settings, true);
        QVERIFY(glossary.saveBook(0, "Voyage", {}, 2, settings.translator, {}));
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation p) { last = p; });
        session.begin(CaptureMode::Text, settings);
        capture.select("Eos left");
        network.reply->respond(response("glossary", {{"terms", "bad"}}));
        QVERIFY(last.error);
        session.begin(CaptureMode::Text, settings);
        capture.select("Eos left");
        network.reply->respond(discovery("a goddess"));
        const auto missing = response("write_translation", {{"translation", "她走了。"}});
        auto *first = network.reply;
        first->respond(missing);
        QVERIFY(network.reply != first);
        network.reply->respond(missing);
        QVERIFY(last.error && last.retryable);
        QVERIFY(bySource(glossary, "Eos").isEmpty());
        session.retry();
        network.reply->respond(discovery("a goddess"));
        network.reply->respond(response("write_translation", {{"translation", "Eos 走了。"}}));
        QCOMPARE(last.content, "Eos 走了。");
    }

    void humanWinsAndFailuresCanRetry()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        Glossary glossary(factory);
        const auto settings = config();
        glossary.configure(settings, true);
        QVERIFY(glossary.saveBook(0, "Game", {}, 1, settings.translator, {}));
        glossary.record("Nova and Eos", {{"Eos", "pilot"}, {"Nova", "ship"}});
        QTRY_VERIFY(network.reply);
        network.reply->fail(QNetworkReply::RemoteHostClosedError);
        QTRY_VERIFY(glossary.state()["resolving"].toInt());
        network.reply->respond(response("write_translation", {{"translation", "wrong tool"}}));
        QVERIFY(glossary.state()["failed"].toBool());
        QCOMPARE(glossary.state()["resolving"].toInt(), 0);
        glossary.retry();
        QTRY_VERIFY(glossary.state()["resolving"].toInt());
        auto *stale = network.reply;
        const auto id = glossary.state()["resolving"].toInt();
        const auto source = QJsonDocument::fromJson(QJsonDocument::fromJson(network.body)["input"]
                                                    .toString().toUtf8())["term"].toString();
        QVERIFY(glossary.saveTerm(id, source, "my choice"));
        QVERIFY(stale->aborted);
        stale->respond(response("write_glossary", {{"translation", "late"}}));
        QCOMPARE(bySource(glossary, source)["translation"].toString(), "my choice");
        QVERIFY(!bySource(glossary, source)["automatic"].toBool());
        QVERIFY(glossary.removeTerm(id));
        QVERIFY(bySource(glossary, source).isEmpty());
        glossary.retry();
        QTRY_VERIFY(glossary.state()["resolving"].toInt());
        auto *pending = network.reply;
        QVERIFY(glossary.activate(0));
        QVERIFY(pending->aborted);
    }

    void deepLProtectsTerms()
    {
        FakeNetwork network;
        auto factory = makeApiFactory(network);
        FakeCapture capture;
        Session session(capture, factory);
        auto settings = config();
        settings.translator = "deepl-free";
        session.glossary.configure(settings, false);
        QVERIFY(session.glossary.saveBook(0, "Book", "private", 3, settings.translator, {}));
        QVERIFY(session.glossary.saveTerm(0, "Nova", "新星"));
        QVERIFY(session.glossary.saveTerm(0, "Eos", {}));
        Presentation last{};
        connect(&session, &Session::present, this, [&](Presentation p) { last = p; });
        session.begin(CaptureMode::Text, settings);
        capture.select("Nova & Eos");
        auto body = QJsonDocument::fromJson(network.body);
        QCOMPARE(body["tag_handling"].toString(), "xml");
        QVERIFY(body["text"][0].toString().contains("&amp;"));
        QVERIFY(!network.body.contains("private"));
        const QJsonObject translated{{"text", "<text><term id='1'>Eos</term> 和 <term id='0'>Nova</term></text>"}};
        network.reply->respond(QJsonDocument(QJsonObject{{"translations", QJsonArray{translated}}}).toJson());
        QCOMPARE(last.content, "Eos 和 新星");
        session.begin(CaptureMode::Text, settings);
        capture.select("Novas");
        QVERIFY(!network.body.contains("tag_handling"));
    }
};

QTEST_GUILESS_MAIN(GlossaryTests)
#include "test_glossary.moc"
