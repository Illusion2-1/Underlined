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
        book.setEntries({{1, "crystal", "水晶"}, {2, "magic crystal", "魔力水晶"}});
        InferenceInput input{};
        input.input = "one crystal, two crystals and a magic crystal";
        input.glossary = book.lookup(input.input);
        InferenceRun run(input);
        const auto context = QJsonDocument::fromJson(run.plan().content.toUtf8());
        QCOMPARE(context["matches"]["crystals"].toString(), "水晶");
        QCOMPARE(context["headwords"]["crystals"].toString(), "crystal");
        const QJsonArray terms{QJsonObject{{"term", "crystals"}, {"kind", "name"}, {"context", "already known"}}};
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

    void pendingOrdinaryFormsMustBeTranslated()
    {
        InferenceInput input{};
        input.input = "widget and widgets";
        input.language = "ZH-HANS";
        input.policy.strategy = "innovator";
        input.glossary.enabled = true;
        InferenceRun run(input);
        const QJsonArray terms{QJsonObject{{"term", "widget"}, {"kind", "term"}, {"context", "one concept"}},
                               QJsonObject{{"term", "widgets"}, {"kind", "term"}, {"context", "duplicate"}}};
        QVERIFY(std::holds_alternative<Continue>(run.advance({{"glossary", {{"terms", terms}}}})));
        const auto result = QJsonDocument::fromJson(run.plan().toolOutput.toUtf8());
        QCOMPARE(result["translate_now"].toArray(), (QJsonArray{"widget", "widgets"}));
        const ToolCall omitted{"write_translation", {{"translation", "widgets 和 widgets"}}};
        QVERIFY(std::holds_alternative<Continue>(run.advance({omitted})));
        const auto outcome = run.advance({{"write_translation", {{"translation", "一个组件和多个组件"}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(outcome));
        QCOMPARE(std::get<LookupOutput>(outcome).observations,
                 (QList<TermObservation>{{"widget", "one concept"}}));
    }

    void modelMayReturnALemma()
    {
        InferenceInput input{};
        input.input = "two widgets";
        input.language = "ZH-HANS";
        input.policy.strategy = "innovator";
        input.glossary.enabled = true;
        InferenceRun run(input);
        const QJsonArray terms{QJsonObject{{"term", "widget"}, {"kind", "term"}, {"context", "pair of devices"}},
                               QJsonObject{{"term", "gadget"}, {"kind", "term"}, {"context", "not in selection"}}};
        QVERIFY(std::holds_alternative<Continue>(run.advance({{"glossary", {{"terms", terms}}}})));
        const auto result = QJsonDocument::fromJson(run.plan().toolOutput.toUtf8());
        QCOMPARE(result["translate_now"].toArray(), QJsonArray{"widgets"});
        const auto outcome = run.advance({{"write_translation", {{"translation", "两个组件"}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(outcome));
        QCOMPARE(std::get<LookupOutput>(outcome).observations,
                 (QList<TermObservation>{{"widgets", "pair of devices"}}));
    }

    void collectionStrategies_data()
    {
        QTest::addColumn<QString>("strategy");
        QTest::addColumn<QStringList>("expected");
        QTest::newRow("reader") << QString("reader") << QStringList{"widgets"};
        QTest::newRow("default") << QString{} << QStringList{"widgets", "Eos"};
        QTest::newRow("innovator") << QString("innovator") << QStringList{"widgets", "Eos", "schema", "odd"};
    }

    void collectionStrategies()
    {
        QFETCH(QString, strategy);
        QFETCH(QStringList, expected);
        InferenceInput input;
        input.input = "widgets Eos schema odd Port";
        input.language = "ZH-HANS";
        GlossarySnapshot book;
        book.active.id = 1;
        book.setEntries({{1, "widget", {}}, {2, "Port", "港口"}});
        input.glossary = book.lookup(input.input);
        if (!strategy.isEmpty())
            input.policy.strategy = strategy;
        InferenceRun run(input);
        const QJsonArray terms{
            QJsonObject{{"term", "widgets"}, {"kind", "term"}, {"context", "devices"}},
            QJsonObject{{"term", "Eos"}, {"kind", "name"}, {"context", "ship"}},
            QJsonObject{{"term", "schema"}, {"kind", "term"}, {"context", "data model"}},
            QJsonObject{{"term", "odd"}, {"kind", "uncertain"}, {"context", "unsure"}},
            QJsonObject{{"term", "Port"}, {"kind", "name"}, {"context", "already settled"}}};
        QVERIFY(std::holds_alternative<Continue>(run.advance({{"glossary", {{"terms", terms}}}})));
        const auto result = QJsonDocument::fromJson(run.plan().toolOutput.toUtf8());
        QCOMPARE(result["allowed_verbatim"].toArray().contains("Eos"), strategy != "reader");
        QVERIFY(result["translate_now"].toArray().contains("widgets"));
        const auto out = run.advance({{"write_translation", {{"translation", "组件、曙光号、模式、奇特、港口"}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(out));
        QStringList seen;
        for (const auto &item : std::get<LookupOutput>(out).observations)
            seen << item.source;
        QCOMPARE(seen, expected);
    }

    void sourceTolerance()
    {
        InferenceInput input;
        input.language = "ZH-HANS";
        input.input = "Eos at Port";
        input.glossary = {true, {}, {{0, "Eos", {}}, {7, "Port", "港口"}}};
        const ToolCall discover{"glossary", {{"terms", QJsonArray{
            QJsonObject{{"term", "Eos"}, {"kind", "name"}, {"context", "a ship"}}}}}};
        const ToolCall named{"write_translation", {{"translation", "Eos 在港口"}}};
        const ToolCall leaked{"write_translation", {{"translation", "Eos at 港口"}}};
        InferenceRun normal(input);
        normal.advance({discover});
        QVERIFY(std::holds_alternative<Continue>(normal.advance({leaked})));
        QVERIFY(std::holds_alternative<LookupOutput>(normal.advance({named})));
        InferenceRun unknown(input);
        unknown.advance({{"glossary", {{"terms", QJsonArray{}}}}});
        QVERIFY(std::holds_alternative<Continue>(unknown.advance({named})));
        const auto denied = unknown.advance({named});
        QVERIFY(std::holds_alternative<Failure>(denied));
        QCOMPARE(QString(std::get<Failure>(denied).reason), "untranslated_source");

        input.policy.sourceTolerance = "strict";
        InferenceRun strict(input);
        strict.advance({discover});
        QVERIFY(std::holds_alternative<Continue>(strict.advance({named})));
        auto out = strict.advance({{"write_translation", {{"translation", "曙光号在港口，12 月。"}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(out));
        QCOMPARE(std::get<LookupOutput>(out).observations.size(), 1);
        input.glossary.matches[0].translation = "Eos";
        InferenceRun literal(input);
        literal.advance({discover});
        QVERIFY(std::holds_alternative<LookupOutput>(
            literal.advance({{"write_translation", {{"translation", "曙光号在港口"}}}})));
        input.policy.sourceTolerance = "unchecked";
        InferenceRun unchecked(input);
        unchecked.advance({discover});
        QVERIFY(std::holds_alternative<Continue>(
            unchecked.advance({{"write_translation", {{"translation", "Eos at Port"}}}})));
        QVERIFY(std::holds_alternative<LookupOutput>(unchecked.advance({leaked})));
    }

    void reviewBranches()
    {
        InferenceInput input;
        input.language = "ZH-HANS";
        input.policy.loopConfirm = true;
        InferenceRun run(input);
        QCOMPARE(run.plan().preview, PreviewMode::TranslationOnly);
        const auto send = [&](const ToolCall &call) {
            const auto outcome = run.advance({call});
            QVERIFY(std::holds_alternative<Continue>(outcome));
            QVERIFY(std::get<Continue>(outcome).appendReply);
        };
        const auto result = [&] { return QJsonDocument::fromJson(run.plan().toolOutput.toUtf8()); };
        send({"write_translation", {{"translation", "foreign text"}}});
        QCOMPARE(run.plan().preview, PreviewMode::None);
        QCOMPARE(run.plan().reviewDraft, "foreign text");
        const auto root = result()["uuid"].toString();
        QVERIFY(!QUuid(root).isNull());
        send({"confirm-uuid", {{"uuid", root}}});
        QCOMPARE(result()["validation"].toString(), "untranslated_source");
        send({"edit-uuid", {{"uuid", root}, {"translation", "初版"}}});
        const auto first = result()["uuid"].toString();
        QVERIFY(first != root);
        QCOMPARE(result()["parent_uuid"].toString(), root);
        send({"edit-uuid", {{"uuid", root}, {"translation", "另一版"}}});
        QCOMPARE(result()["parent_uuid"].toString(), root);
        QVERIFY(result()["uuid"].toString() != first);
        send({"write_translation", {{"translation", "全新版本"}}});
        QVERIFY(result()["parent_uuid"].isUndefined());
        send({"view-uuid", {{"uuid", first}}});
        QCOMPARE(result()["translation"].toString(), "初版");
        QCOMPARE(run.plan().reviewDraft, "全新版本");
        send({"view-uuid", {{"uuid", QUuid::createUuid().toString(QUuid::WithoutBraces)}}});
        QCOMPARE(result()["error"].toString(), "unknown_uuid");
        QCOMPARE(run.plan().reviewDraft, "全新版本");
        const auto confirmed = run.advance({{"confirm-uuid", {{"uuid", first}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(confirmed));
        QCOMPARE(std::get<LookupOutput>(confirmed).translation, "初版");

        InferenceRun fresh(input);
        QVERIFY(std::holds_alternative<Failure>(fresh.advance({{"confirm-uuid", {{"uuid", first}}}})));
        InferenceRun endless(input);
        const ToolCall write{"write_translation", {{"translation", "草稿"}}};
        for (int i = 0; i < 11; ++i)
            QVERIFY(std::holds_alternative<Continue>(endless.advance({write})));
        const auto failure = endless.advance({write});
        QVERIFY(std::holds_alternative<Failure>(failure));
        QCOMPARE(QString(std::get<Failure>(failure).reason), "review_limit");
    }

    void checkpointsAreBounded()
    {
        InferenceInput input;
        input.policy.sequentialThinking = true;
        InferenceRun run(input);
        for (int i = 1; i <= maxThinkingSteps; ++i) {
            QCOMPARE(run.plan().tools.specs.first()->name, "sequential_thinking");
            const ToolCall step{"sequential_thinking", {{"thought", "Terminology checked"}, {"thoughtNumber", i},
                                                       {"totalThoughts", maxThinkingSteps}, {"nextThoughtNeeded", true}}};
            QVERIFY(std::holds_alternative<Continue>(run.advance({step})));
        }
        QCOMPARE(run.plan().tools.specs.first()->name, "write_translation");
        InferenceRun bad(input);
        const ToolCall skipped{"sequential_thinking", {{"thought", "Test"}, {"thoughtNumber", 2},
                                                      {"totalThoughts", 2}, {"nextThoughtNeeded", false}}};
        QVERIFY(std::holds_alternative<Failure>(bad.advance({skipped})));
    }

    void checkpointsShareTranslationRules()
    {
        InferenceInput input;
        input.input = "Eos";
        input.language = "ZH-HANS";
        input.glossary = {true, {}, {{0, "Eos", {}}}};
        input.policy.sequentialThinking = true;
        const ToolCall discover{"glossary", {{"terms", QJsonArray{
            QJsonObject{{"term", "Eos"}, {"kind", "name"}, {"context", "a ship"}}}}}};
        const ToolCall step{"sequential_thinking", {{"thought", "ship name"}, {"thoughtNumber", 1},
                                                     {"totalThoughts", 1}, {"nextThoughtNeeded", false}}};
        for (const auto &mode : TranslationPolicy::tolerances) {
            input.policy.sourceTolerance = mode;
            InferenceRun run(input);
            QVERIFY(std::holds_alternative<Continue>(run.advance({discover})));
            const auto checkpoint = run.plan().instructions;
            QVERIFY(std::holds_alternative<Continue>(run.advance({step})));
            const auto writing = run.plan().instructions;
            for (const auto &instructions : {checkpoint, writing}) {
                QVERIFY(instructions.contains("required_counts"));
                QCOMPARE(instructions.contains("allowed_verbatim"), mode == "names");
                QCOMPARE(instructions.contains("Chinese characters"), mode != "unchecked");
            }
        }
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
            QJsonObject{{"term", "Eos"}, {"kind", "name"}, {"context", "  a  ship "}},
            QJsonObject{{"term", "Eos"}, {"kind", "name"}, {"context", "duplicate"}},
            QJsonObject{{"term", "Port"}, {"kind", "name"}, {"context", "fragment"}},
            QJsonObject{{"term", "invented"}, {"kind", "name"}, {"context", "unrelated"}}};
        QVERIFY(std::holds_alternative<Continue>(run.advance({{"glossary", {{"terms", terms}}}})));
        QCOMPARE(run.plan().preview, PreviewMode::TranslationOnly);
        QVERIFY(!run.plan().tools.requiresReply());
        const auto reply = QJsonDocument::fromJson(run.plan().toolOutput.toUtf8());
        QCOMPARE(reply["allowed_verbatim"].toArray(), QJsonArray{"Eos"});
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
