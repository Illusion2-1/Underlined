#include "services/inference/inferencerun.h"
#include "core/domain/glossary.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QtTest>

using namespace Inference;

class InferenceTests : public QObject
{
    Q_OBJECT
private slots:
    void toolsForTask_data()
    {
        QTest::addColumn<InferenceTask>("task");
        QTest::addColumn<QStringList>("names");
        QTest::newRow("translation") << InferenceTask::Translation << QStringList{"write_translation"};
        QTest::newRow("dictionary") << InferenceTask::Dictionary << QStringList{"write_dictionary"};
        QTest::newRow("combined") << InferenceTask::Both << QStringList{"write_translation", "write_dictionary"};
        QTest::newRow("resolution") << InferenceTask::Glossary << QStringList{"write_glossary"};
    }

    void toolsForTask()
    {
        QFETCH(InferenceTask, task);
        QFETCH(QStringList, names);
        InferenceInput input{};
        input.task = task;
        InferenceRun run(input);
        const auto &tools = run.plan().tools;
        QStringList declared;
        for (const auto *spec : tools.specs)
            declared << spec->name;
        QCOMPARE(declared, names);
        QVERIFY(!tools.requiresReply());
        QVERIFY(!tools.decode({}));
        QVERIFY(!tools.decode({{"glossary", {{"terms", QJsonArray{}}}}}));
        const ToolCall translation{"write_translation", {{"translation", "  text\n"}}};
        const ToolCall term{"write_glossary", translation.arguments};
        QCOMPARE(bool(tools.decode({translation})), names.contains(translation.name));
        QCOMPARE(bool(tools.decode({term})), names.contains(term.name));
        QVERIFY(!tools.decode({translation, translation}));
        QVERIFY(!tools.decode({translation, term}));
    }

    void distinctTextOutputs()
    {
        const QJsonObject args{{"translation", "  text\n"}};
        const auto text = writeTranslation().decode(args);
        const auto term = writeGlossary().decode(args);
        QVERIFY(text && term);
        QVERIFY(std::holds_alternative<Translation>(*text));
        QVERIFY(std::holds_alternative<GlossaryTranslation>(*term));
        QCOMPARE(std::get<Translation>(*text).text, "  text\n");
        QVERIFY(!writeGlossary().decode({{"translation", " "}}));
        QVERIFY(!writeGlossary().decode({{"translation", "text"}, {"extra", 1}}));
    }

    void everyInflectedMentionIsRequired()
    {
        GlossarySnapshot book;
        book.active.id = 1;
        book.entries = {{1, "crystal", "水晶"}, {2, "magic crystal", "魔力水晶"}};
        InferenceInput input{};
        input.input = "one crystal, two crystals and a magic crystal";
        input.glossary = book.lookup(input.input);
        InferenceRun run(input);
        const auto context = QJsonDocument::fromJson(run.plan().content.toUtf8());
        QCOMPARE(context["matches"]["crystals"].toString(), "水晶");
        QCOMPARE(context["headwords"]["crystals"].toString(), "crystal");
        const QJsonArray terms{QJsonObject{{"term", "crystals"}, {"context", "already known"}}};
        QVERIFY(std::holds_alternative<Continue>(run.advance({{"glossary", {{"terms", terms}}}})));
        const auto result = QJsonDocument::fromJson(run.plan().toolOutput.toUtf8());
        QCOMPARE(result["translations"]["crystal"].toString(), "水晶");
        QCOMPARE(result["translations"]["crystals"].toString(), "水晶");
        QCOMPARE(result["required_counts"]["水晶"].toInt(), 2);
        QCOMPARE(result["required_counts"]["魔力水晶"].toInt(), 1);
        const ToolCall wrong{"write_translation", {{"translation", "一颗水晶、两颗晶石和一颗魔力水晶"}}};
        QVERIFY(std::holds_alternative<Continue>(run.advance({wrong})));
        const ToolCall corrected{"write_translation", {{"translation", "一颗水晶、两颗水晶和一颗魔力水晶"}}};
        const auto outcome = run.advance({corrected});
        QVERIFY(std::holds_alternative<LookupOutput>(outcome));
        QVERIFY(std::get<LookupOutput>(outcome).observations.isEmpty());
    }

    void pendingFormsStayVerbatim()
    {
        InferenceInput input{};
        input.input = "widget and widgets";
        input.glossary.enabled = true;
        InferenceRun run(input);
        const QJsonArray terms{QJsonObject{{"term", "widget"}, {"context", "one concept"}},
                               QJsonObject{{"term", "widgets"}, {"context", "duplicate"}}};
        QVERIFY(std::holds_alternative<Continue>(run.advance({{"glossary", {{"terms", terms}}}})));
        const auto result = QJsonDocument::fromJson(run.plan().toolOutput.toUtf8());
        QCOMPARE(result["keep_verbatim"].toArray(), (QJsonArray{"widget", "widgets"}));
        const ToolCall omitted{"write_translation", {{"translation", "widgets 和 widgets"}}};
        QVERIFY(std::holds_alternative<Continue>(run.advance({omitted})));
        const auto outcome = run.advance({{"write_translation", {{"translation", "widget 和 widgets"}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(outcome));
        QCOMPARE(std::get<LookupOutput>(outcome).observations,
                 (QList<TermObservation>{{"widget", "one concept"}}));
    }

    void modelMayReturnALemma()
    {
        InferenceInput input{};
        input.input = "two widgets";
        input.glossary.enabled = true;
        InferenceRun run(input);
        const QJsonArray terms{QJsonObject{{"term", "widget"}, {"context", "pair of devices"}},
                               QJsonObject{{"term", "gadget"}, {"context", "not in selection"}}};
        QVERIFY(std::holds_alternative<Continue>(run.advance({{"glossary", {{"terms", terms}}}})));
        const auto result = QJsonDocument::fromJson(run.plan().toolOutput.toUtf8());
        QCOMPARE(result["keep_verbatim"].toArray(), QJsonArray{"widgets"});
        const auto outcome = run.advance({{"write_translation", {{"translation", "两个 widgets"}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(outcome));
        QCOMPARE(std::get<LookupOutput>(outcome).observations,
                 (QList<TermObservation>{{"widgets", "pair of devices"}}));
    }

    void discoveryAndCorrection()
    {
        InferenceInput input{};
        input.task = InferenceTask::Both;
        input.input = "Eos sails to Port City";
        input.glossary = {true, "Voyage", {{13, "Port City", "港城"}}};
        InferenceRun run(input);
        QCOMPARE(run.plan().preview, PreviewMode::None);
        QVERIFY(run.plan().tools.requiresReply());
        QCOMPARE(run.plan().tools.specs.first()->name, "glossary");
        const QJsonArray terms{
            QJsonObject{{"term", "Eos"}, {"context", "  a  ship "}},
            QJsonObject{{"term", "Eos"}, {"context", "duplicate"}},
            QJsonObject{{"term", "Port"}, {"context", "fragment"}},
            QJsonObject{{"term", "invented"}, {"context", "unrelated"}}};
        QVERIFY(std::holds_alternative<Continue>(run.advance({{"glossary", {{"terms", terms}}}})));
        QCOMPARE(run.plan().preview, PreviewMode::TranslationOnly);
        QVERIFY(!run.plan().tools.requiresReply());
        const auto reply = QJsonDocument::fromJson(run.plan().toolOutput.toUtf8());
        QCOMPARE(reply["keep_verbatim"].toArray(), QJsonArray{"Eos"});
        QCOMPARE(reply["translations"]["Port City"].toString(), "港城");
        const ToolCall missing{"write_translation", {{"translation", "Eos 前往港口"}}};
        QVERIFY(std::holds_alternative<Continue>(run.advance({missing})));
        QCOMPARE(QJsonDocument::fromJson(run.plan().toolOutput.toUtf8()), reply);
        const auto outcome = run.advance({{"write_translation", {{"translation", "Eos 前往港城"}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(outcome));
        const auto &out = std::get<LookupOutput>(outcome);
        QCOMPARE(out.translation, "Eos 前往港城");
        QCOMPARE(out.observations, (QList<TermObservation>{{"Eos", "a ship"}}));
    }
};

QTEST_GUILESS_MAIN(InferenceTests)
#include "test_inference.moc"
