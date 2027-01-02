#include "services/inference/inferencerun.h"
#include "core/domain/glossary.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QtTest>

using namespace Inference;

namespace {
QJsonObject edit(const QString &before, const QString &after, int occurrence = 0)
{
    return {{"old", before}, {"new", after}, {"occurrence", occurrence}};
}
}

class InferenceTests : public QObject
{
    Q_OBJECT
private slots:
    void toolsForTask_data()
    {
        QTest::addColumn<InferenceTask>("task");
        QTest::addColumn<Stage>("stage");
        QTest::addColumn<QStringList>("names");
        QTest::newRow("translation") << InferenceTask::Translation << Stage::Writing
            << QStringList{"write_translation", "append_translation"};
        QTest::newRow("dictionary") << InferenceTask::Dictionary << Stage::Dictionary
            << QStringList{"write_dictionary"};
        QTest::newRow("combined") << InferenceTask::Both << Stage::Writing
            << QStringList{"write_translation", "write_dictionary", "append_translation"};
        QTest::newRow("resolution") << InferenceTask::Glossary << Stage::Resolution
            << QStringList{"write_glossary"};
    }

    void toolsForTask()
    {
        QFETCH(InferenceTask, task);
        QFETCH(Stage, stage);
        QFETCH(QStringList, names);
        InferenceInput input{};
        input.task = task;
        InferenceRun run(input);
        const auto &tools = run.plan().tools;
        QStringList declared;
        for (const auto *spec : tools.specs)
            declared << spec->name;
        QCOMPARE(declared, names);
        QCOMPARE(tools.parallel, task == InferenceTask::Both);
        QCOMPARE(run.plan().stage, stage);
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

    void sourceLanguage()
    {
        InferenceInput input{};
        input.language = "JA";
        QVERIFY(InferenceRun(input).plan().instructions.contains("Detect the source language"));
        input.sourceLanguage = "FR";
        input.jpeg = "image";
        const auto instructions = InferenceRun(input).plan().instructions;
        QVERIFY(instructions.contains("source language is FR"));
        QVERIFY(instructions.contains("Use JA"));
        input.policy.sequentialThinking = true;
        QVERIFY(InferenceRun(input).plan().instructions.contains("source language is FR"));
        input.jpeg.clear();
        input.glossary.enabled = true;
        QVERIFY(InferenceRun(input).plan().instructions.contains("source language is FR"));
    }

    void translationConstraints()
    {
        using Issue = TranslationConstraints::Issue;
        TranslationConstraints rules{"ZH-HANS", "names", {{"水晶", 1}, {"魔力水晶", 1}}, {{"Eos", 1}}};
        QCOMPARE(rules.check("魔力水晶和 Eos"), Issue::Missing);
        QCOMPARE(rules.check("魔力水晶和水晶，Eos 与 Eos"), Issue::Source);
        QCOMPARE(rules.check("魔力水晶和水晶，Eos"), Issue::None);
        QCOMPARE(rules.check("魔力水晶和水晶，Eos"), Issue::None);

        rules = {"JA", "strict"};
        QCOMPARE(rules.check("東京のコーヒー、2 杯"), Issue::None);
        QCOMPARE(rules.check("東京の coffee"), Issue::Source);
        rules.language = "KO";
        QCOMPARE(rules.check("서울 漢字 123"), Issue::None);
        QCOMPARE(rules.check("서울 カフェ"), Issue::Source);
        rules.language = "FR";
        QCOMPARE(rules.check("Café 123"), Issue::None);
        QCOMPARE(rules.check("Café 東京"), Issue::Source);
        rules.language = "RU";
        QCOMPARE(rules.check("Привет"), Issue::None);
        QCOMPARE(rules.check("Hello"), Issue::Source);
        rules.language = "EL";
        QCOMPARE(rules.check("Γεια"), Issue::None);
        rules.language = "AR";
        QCOMPARE(rules.check("مرحبا"), Issue::None);
    }

    void glossaryRulesWithoutMatches()
    {
        GlossarySnapshot book;
        book.active.id = 1;
        book.active.rules = "Convert to metric.\nUse 24-hour time.";
        InferenceInput input;
        input.input = "Walk one mile at 2 pm.";
        input.glossary = book.lookup(input.input);
        input.policy.sequentialThinking = true;
        input.policy.loopConfirm = true;
        InferenceRun run(input);
        const ToolCall discover{"glossary", {{"terms", QJsonArray{}}}};
        const auto outcome = run.advance({discover});
        QVERIFY(std::holds_alternative<ToolReply>(outcome));
        QCOMPARE(std::get<ToolReply>(outcome).output["translation_rules"].toString(), book.active.rules);
        QCOMPARE(run.plan().stage, Stage::Thinking);
        QVERIFY(run.plan().instructions.contains("translation_rules"));
        const ToolCall step{"sequential_thinking", {{"thought", "units"}, {"thoughtNumber", 1},
                                                     {"totalThoughts", 1}, {"nextThoughtNeeded", false}}};
        QVERIFY(std::holds_alternative<ToolReply>(run.advance({step})));
        QCOMPARE(run.plan().stage, Stage::Writing);
        QVERIFY(run.plan().instructions.contains("translation_rules"));
        QVERIFY(!run.plan().instructions.contains(book.active.rules));
        const ToolCall write{"write_translation", {{"translation", "14:00 步行约 1.6 公里。"}}};
        QVERIFY(std::holds_alternative<ToolReply>(run.advance({write})));
        QCOMPARE(run.plan().stage, Stage::Review);
        QVERIFY(run.plan().instructions.contains("translation_rules"));

        input.glossary.rules.clear();
        InferenceRun empty(input);
        QVERIFY(!std::get<ToolReply>(empty.advance({discover})).output.contains("translation_rules"));
        QVERIFY(!empty.plan().instructions.contains("translation_rules"));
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
        const auto discovery = run.advance({{"glossary", {{"terms", terms}}}});
        QVERIFY(std::holds_alternative<ToolReply>(discovery));
        const auto result = std::get<ToolReply>(discovery).output;
        QCOMPARE(result["translations"]["crystal"].toString(), "水晶");
        QCOMPARE(result["translations"]["crystals"].toString(), "水晶");
        QCOMPARE(result["required_counts"]["水晶"].toInt(), 2);
        QCOMPARE(result["required_counts"]["魔力水晶"].toInt(), 1);
        const ToolCall wrong{"write_translation", {{"translation", "一颗水晶、两颗晶石和一颗魔力水晶"}}};
        QVERIFY(std::holds_alternative<Correction>(run.advance({wrong})));
        const ToolCall corrected{"write_translation", {{"translation", "一颗水晶、两颗水晶和一颗魔力水晶"}}};
        const auto outcome = run.advance({corrected});
        QVERIFY(std::holds_alternative<LookupOutput>(outcome));
        QVERIFY(std::get<LookupOutput>(outcome).observations.isEmpty());
    }

    void differentSensesInOneSelection()
    {
        GlossarySnapshot book;
        book.active.id = 1;
        book.setEntries({{1, "covert", "龙营"}, {2, "handler", "驭龙官", true}, {3, "harness", "龙具"}});
        InferenceInput input;
        input.language = "ZH-HANS";
        input.policy.strategy = "reader";
        input.input = "At the covert, the handler saw covert looks from baggage handlers. "
                      "They tried to harness the wind.";
        input.glossary = book.lookup(input.input);
        InferenceRun run(input);
        const QJsonArray exceptions{
            QJsonObject{{"term", "covert"}, {"quote", "covert looks"}},
            QJsonObject{{"term", "handlers"}, {"quote", "baggage handlers"}},
            QJsonObject{{"term", "harness"}, {"quote", "harness the wind"}}};
        const auto discovery = run.advance({{"glossary", {{"terms", QJsonArray{}}, {"other_senses", exceptions}}}});
        QVERIFY(std::holds_alternative<ToolReply>(discovery));
        const auto reply = std::get<ToolReply>(discovery).output;
        QCOMPARE(reply["other_senses"].toArray(), exceptions);
        QCOMPARE(reply["translations"].toObject(), (QJsonObject{{"covert", "龙营"}, {"handler", "驭龙官"}}));
        QCOMPARE(reply["required_counts"].toObject(), (QJsonObject{{"龙营", 1}, {"驭龙官", 1}}));
        QVERIFY(reply["allowed_verbatim"].toArray().isEmpty());
        const auto wrong = run.advance({{"write_translation", {{"translation", "在营地，驭龙官看见有人偷瞄。"}}}});
        QVERIFY(std::holds_alternative<Correction>(wrong));
        const auto done = run.advance({{"write_translation",
            {{"translation", "在龙营，驭龙官发现行李搬运工在偷偷打量他。他们试图利用风力。"}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(done));
        QVERIFY(std::get<LookupOutput>(done).observations.isEmpty());

        InferenceRun next(input);
        const auto normal = next.advance({{"glossary", {{"terms", QJsonArray{}}, {"other_senses", QJsonArray{}}}}});
        const auto counts = std::get<ToolReply>(normal).output["required_counts"].toObject();
        QCOMPARE(counts, (QJsonObject{{"龙营", 2}, {"驭龙官", 2}, {"龙具", 1}}));
    }

    void senseExceptionsRequireUnambiguousFixedSpans()
    {
        GlossarySnapshot book;
        book.active.id = 1;
        book.setEntries({{1, "bank", "银行"}, {2, "bank clerk", "银行职员"}, {3, "Nova", {}}});
        InferenceInput input;
        input.input = "Nova met a bank clerk at the bank near the river bank and the bank.";
        input.language = "ZH-HANS";
        input.glossary = book.lookup(input.input);
        input.policy.strategy = "innovator";
        InferenceRun run(input);
        const QJsonObject river{{"term", "bank"}, {"quote", "river bank"}};
        const QJsonArray exceptions{river, river,
            QJsonObject{{"term", "bank"}, {"quote", "the bank"}},
            QJsonObject{{"term", "bank"}, {"quote", "the bank near the river bank"}},
            QJsonObject{{"term", "bank"}, {"quote", "bank clerk"}},
            QJsonObject{{"term", "bank"}, {"quote", "bank clerk at the bank"}},
            QJsonObject{{"term", "bank"}, {"quote", "north bank"}},
            QJsonObject{{"term", "Nova"}, {"quote", "Nova met"}}};
        const QJsonArray terms{QJsonObject{{"term", "bank"}, {"kind", "name"}, {"context", "not new"}},
                               QJsonObject{{"term", "Nova"}, {"kind", "name"}, {"context", "visitor"}}};
        const auto discovery = run.advance({{"glossary", {{"terms", terms}, {"other_senses", exceptions}}}});
        QVERIFY(std::holds_alternative<ToolReply>(discovery));
        const auto reply = std::get<ToolReply>(discovery).output;
        QCOMPARE(reply["other_senses"].toArray(), QJsonArray{river});
        QCOMPARE(reply["required_counts"].toObject(), (QJsonObject{{"银行", 2}, {"银行职员", 1}}));
        QCOMPARE(reply["allowed_verbatim"].toArray(), QJsonArray{"Nova"});
        const auto done = run.advance({{"write_translation", {{"translation", "Nova 银行职员 银行 河岸 银行"}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(done));
        QCOMPARE(std::get<LookupOutput>(done).observations, (QList<TermObservation>{{"Nova", "visitor"}}));
    }

    void alternateRenderingsAreEnforcedPerQuote()
    {
        GlossarySnapshot book;
        book.active.id = 1;
        const TermUsage usage{"金融机构", {{"河边", "河岸"}, {"湖边", "湖岸"}}};
        book.setEntries({{1, "bank", "银行", false, 0, usage}, {2, "covert", "龙营"}});
        InferenceInput input;
        input.input = "The banks near the river banks and lake banks financed a covert operation.";
        input.language = "ZH-HANS";
        input.glossary = book.lookup(input.input);
        input.glossary.examples.insert("covert", "dragon station");
        InferenceRun run(input);
        const auto payload = QJsonDocument::fromJson(run.plan().content.toUtf8());
        QCOMPARE(payload["headwords"]["banks"].toString(), "bank");
        QCOMPARE(payload["usage"]["bank"].toObject(), usage.toJson());
        QCOMPARE(payload["past_context"]["covert"].toString(), "dragon station");
        const QJsonArray senses{
            QJsonObject{{"term", "banks"}, {"quote", "The banks"}, {"sense", 3}},
            QJsonObject{{"term", "banks"}, {"quote", "river banks"}, {"sense", 1}},
            QJsonObject{{"term", "banks"}, {"quote", "lake banks"}, {"sense", 2}},
            QJsonObject{{"term", "covert"}, {"quote", "covert operation"}, {"sense", 0}}};
        const auto result = run.advance({{"glossary", {{"terms", QJsonArray{}}, {"other_senses", senses}}}});
        QVERIFY(std::holds_alternative<ToolReply>(result));
        const auto reply = std::get<ToolReply>(result).output;
        QCOMPARE(reply["required_counts"].toObject(), (QJsonObject{{"银行", 1}, {"河岸", 1}, {"湖岸", 1}}));
        QCOMPARE(reply["other_senses"].toArray().size(), 3);
        QCOMPARE(reply["other_senses"][0]["translation"].toString(), "河岸");
        QCOMPARE(reply["other_senses"][1]["translation"].toString(), "湖岸");
        QVERIFY(reply["other_senses"][2]["translation"].isUndefined());
        const auto wrong = run.advance({{"write_translation", {{"translation", "河岸和湖边的银行资助了秘密行动。"}}}});
        QVERIFY(std::holds_alternative<Correction>(wrong));
        const auto ok = run.advance({{"write_translation", {{"translation", "河岸和湖岸附近的银行资助了秘密行动。"}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(ok));
    }

    void senseToolArguments()
    {
        const auto &tool = lookupGlossary();
        QVERIFY(tool.parameters["required"].toArray().contains("other_senses"));
        const auto field = tool.parameters["properties"]["other_senses"].toObject();
        const QJsonObject sense{{"term", "bank"}, {"quote", "river bank"}};
        const auto decode = [&](const QJsonValue &value) {
            return tool.decode({{"terms", QJsonArray{}}, {"other_senses", value}});
        };
        QVERIFY(!decode(sense));
        QVERIFY(!decode(QJsonArray{QJsonObject{{"term", "bank"}}}));
        QVERIFY(!decode(QJsonArray{QJsonObject{{"term", "bank"}, {"quote", " "}}}));
        QVERIFY(!decode(QJsonArray{QJsonObject{{"term", "bank"}, {"quote", QString(321, 'x')}}}));
        QJsonArray senses;
        for (int i = 0; i < field["maxItems"].toInt(); ++i)
            senses.append(sense);
        QVERIFY(decode(senses));
        senses.append(sense);
        QVERIFY(!decode(senses));
    }

    void otherSenseInReviewedDraft()
    {
        InferenceInput input;
        input.input = "harness the wind";
        input.language = "ZH-HANS";
        input.policy.sourceTolerance = "strict";
        input.policy.loopConfirm = true;
        input.glossary = {true, {}, {{0, "harness", "龙具"}}};
        InferenceRun run(input);
        const QJsonArray exceptions{QJsonObject{{"term", "harness"}, {"quote", input.input}}};
        const auto discovery = run.advance({{"glossary", {{"terms", QJsonArray{}}, {"other_senses", exceptions}}}});
        QVERIFY(std::holds_alternative<ToolReply>(discovery));
        QVERIFY(std::get<ToolReply>(discovery).output["required_counts"].toObject().isEmpty());
        const auto leaked = run.advance({{"write_translation", {{"translation", "harness 风力"}}}});
        QCOMPARE(std::get<ToolReply>(leaked).output["validation"].toString(), "untranslated_source");
        const auto draft = run.advance({{"write_translation", {{"translation", "利用风力"}}}});
        const auto reply = std::get<ToolReply>(draft).output;
        QCOMPARE(reply["validation"].toString(), "ok");
        const auto done = run.advance({{"confirm-uuid", {{"uuid", reply["uuid"]}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(done));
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
        const auto discovery = run.advance({{"glossary", {{"terms", terms}}}});
        QVERIFY(std::holds_alternative<ToolReply>(discovery));
        const auto result = std::get<ToolReply>(discovery).output;
        QCOMPARE(result["translate_now"].toArray(), (QJsonArray{"widget", "widgets"}));
        const ToolCall omitted{"write_translation", {{"translation", "widgets 和 widgets"}}};
        QVERIFY(std::holds_alternative<Correction>(run.advance({omitted})));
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
        const auto discovery = run.advance({{"glossary", {{"terms", terms}}}});
        QVERIFY(std::holds_alternative<ToolReply>(discovery));
        const auto result = std::get<ToolReply>(discovery).output;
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
        const auto discovery = run.advance({{"glossary", {{"terms", terms}}}});
        QVERIFY(std::holds_alternative<ToolReply>(discovery));
        const auto result = std::get<ToolReply>(discovery).output;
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
        QVERIFY(std::holds_alternative<Correction>(normal.advance({leaked})));
        QVERIFY(std::holds_alternative<LookupOutput>(normal.advance({named})));
        InferenceRun unknown(input);
        unknown.advance({{"glossary", {{"terms", QJsonArray{}}}}});
        QVERIFY(std::holds_alternative<Correction>(unknown.advance({named})));
        const auto denied = unknown.advance({named});
        QVERIFY(std::holds_alternative<Failure>(denied));
        QCOMPARE(QString(std::get<Failure>(denied).reason), "untranslated_source");

        input.policy.sourceTolerance = "strict";
        InferenceRun strict(input);
        strict.advance({discover});
        QVERIFY(std::holds_alternative<Correction>(strict.advance({named})));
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
        QVERIFY(std::holds_alternative<Correction>(
            unchecked.advance({{"write_translation", {{"translation", "Eos at Port"}}}})));
        QVERIFY(std::holds_alternative<LookupOutput>(unchecked.advance({leaked})));
    }

    void segmentedReview()
    {
        InferenceInput input;
        input.policy.loopConfirm = true;
        input.language = "ZH-HANS";
        InferenceRun run(input);
        const ToolCall part{"append_translation", {{"translation", "第一段\n"}}};
        QVERIFY(std::holds_alternative<Failure>(run.advance({part, part})));
        QVERIFY(std::holds_alternative<Failure>(run.advance({{"append_translation", {{"translation", " "}}}})));
        QVERIFY(std::holds_alternative<ToolReply>(run.advance({part})));
        QVERIFY(run.plan().reviewDraft.isEmpty());
        const auto saved = run.advance({{"write_translation", {{"translation", "第二段"}}}});
        const auto uuid = std::get<ToolReply>(saved).output["uuid"].toString();
        QCOMPARE(run.plan().reviewDraft, "第一段\n第二段");
        QVERIFY(!run.plan().tools.find("append_translation"));
        const auto result = run.advance({{"confirm-uuid", {{"uuid", uuid}}}});
        QCOMPARE(std::get<LookupOutput>(result).translation, "第一段\n第二段");
    }

    void reviewBranches()
    {
        InferenceInput input;
        input.language = "ZH-HANS";
        input.task = InferenceTask::Both;
        input.policy.loopConfirm = true;
        InferenceRun run(input);
        QCOMPARE(run.plan().stage, Stage::Writing);
        QCOMPARE(run.plan().tools.specs.size(), 2);
        QVERIFY(!run.plan().tools.parallel);
        QCOMPARE(run.plan().preview, PreviewMode::TranslationOnly);
        QJsonObject result;
        const auto send = [&](const ToolCall &call) {
            const auto outcome = run.advance({call});
            QVERIFY(std::holds_alternative<ToolReply>(outcome));
            result = std::get<ToolReply>(outcome).output;
        };
        send({"write_translation", {{"translation", "foreign text"}}});
        QCOMPARE(run.plan().preview, PreviewMode::None);
        QCOMPARE(run.plan().stage, Stage::Review);
        QVERIFY(run.plan().tools.parallel);
        QCOMPARE(run.plan().reviewDraft, "foreign text");
        const auto root = result["uuid"].toString();
        QVERIFY(!QUuid(root).isNull());
        send({"confirm-uuid", {{"uuid", root}}});
        QCOMPARE(result["validation"].toString(), "untranslated_source");
        send({"edit-uuid", {{"uuid", root}, {"edits", QJsonArray{edit("foreign text", "初版")}}}});
        const auto first = result["uuid"].toString();
        QVERIFY(first != root);
        QCOMPARE(result["parent_uuid"].toString(), root);
        send({"edit-uuid", {{"uuid", root}, {"edits", QJsonArray{edit("foreign text", "另一版")}}}});
        QCOMPARE(result["parent_uuid"].toString(), root);
        QVERIFY(result["uuid"].toString() != first);
        send({"write_translation", {{"translation", "全新版本"}}});
        QVERIFY(!result.contains("parent_uuid"));
        send({"view-uuid", {{"uuid", first}}});
        QCOMPARE(result["translation"].toString(), "初版");
        QCOMPARE(run.plan().reviewDraft, "全新版本");
        send({"view-uuid", {{"uuid", QUuid::createUuid().toString(QUuid::WithoutBraces)}}});
        QCOMPARE(result["error"].toString(), "unknown_uuid");
        QCOMPARE(run.plan().reviewDraft, "全新版本");
        const auto confirmed = run.advance({{"confirm-uuid", {{"uuid", first}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(confirmed));
        QCOMPARE(std::get<LookupOutput>(confirmed).translation, "初版");

        InferenceRun fresh(input);
        QVERIFY(std::holds_alternative<Failure>(fresh.advance({{"confirm-uuid", {{"uuid", first}}}})));
    }

    void draftEditArguments()
    {
        const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto decode = [&](const QJsonArray &edits) {
            return editDraft().decode({{"uuid", id}, {"edits", edits}});
        };
        QVERIFY(!editDraft().decode({{"uuid", id}, {"translation", "full rewrite"}}));
        QVERIFY(!decode({}));
        QVERIFY(!decode({edit("", "insert")}));
        QVERIFY(!decode({edit("a", "b", -1)}));
        QVERIFY(!decode({QJsonObject{{"old", "a"}, {"new", "b"}}}));
        QVERIFY(!decode({QJsonObject{{"old", "a"}, {"new", 1}, {"occurrence", 0}}}));
        QVERIFY(!decode({QJsonObject{{"old", "a"}, {"new", "b"}, {"occurrence", 0}, {"extra", 1}}}));
        QVERIFY(decode({edit("\n", "")}));
        QJsonArray batch;
        for (int i = 1; i <= 32; ++i)
            batch.append(edit("a", "b", i));
        QVERIFY(decode(batch));
        batch.append(edit("a", "b", 33));
        QVERIFY(!decode(batch));
    }

    void draftEditsUseParentPositions()
    {
        InferenceInput input;
        input.policy.loopConfirm = true;
        input.language = "ZH-HANS";
        InferenceRun run(input);
        const QString parent = "  黎明。\r\n\r\n白鹭飞过。\n白鹭飞过。  ";
        const auto saved = run.advance({{"write_translation", {{"translation", parent}}}});
        const auto id = std::get<ToolReply>(saved).output["uuid"].toString();
        const QJsonArray edits{edit("白鹭", "苍鹭", 2), edit("黎明", "黎明时分，白鹭醒来"),
                               edit("飞", "", 1), edit("过", "掠过", 1)};
        const auto outcome = run.advance({{"edit-uuid", {{"uuid", id}, {"edits", edits}}}});
        QVERIFY(std::holds_alternative<ToolReply>(outcome));
        const auto reply = std::get<ToolReply>(outcome).output;
        QCOMPARE(reply["parent_uuid"].toString(), id);
        QCOMPARE(reply["validation"].toString(), "ok");
        QVERIFY(!reply.contains("translation"));
        const QString revised = "  黎明时分，白鹭醒来。\r\n\r\n白鹭掠过。\n苍鹭飞过。  ";
        QCOMPARE(run.plan().reviewDraft, revised);
        const auto viewed = run.advance({{"view-uuid", {{"uuid", id}}}});
        QCOMPARE(std::get<ToolReply>(viewed).output["translation"].toString(), parent);
        const auto confirmed = run.advance({{"confirm-uuid", {{"uuid", reply["uuid"]}}}});
        QCOMPARE(std::get<LookupOutput>(confirmed).translation, revised);
    }

    void rejectedEditsAreAtomic()
    {
        InferenceInput input;
        input.policy.loopConfirm = true;
        input.language = "ZH-HANS";
        InferenceRun run(input);
        const auto saved = run.advance({{"write_translation", {{"translation", "山山山河"}}}});
        const auto id = std::get<ToolReply>(saved).output["uuid"].toString();
        const auto patch = [&](const QJsonArray &edits) {
            return run.advance({{"edit-uuid", {{"uuid", id}, {"edits", edits}}}});
        };
        const auto rejected = [&](const QJsonArray &edits, const QString &reason, int number) {
            const auto outcome = patch(edits);
            QVERIFY(std::holds_alternative<ToolReply>(outcome));
            const auto reply = std::get<ToolReply>(outcome).output;
            QCOMPARE(reply["error"].toString(), reason);
            QCOMPARE(reply["edit_number"].toInt(), number);
            QVERIFY(!reply.contains("uuid"));
            QCOMPARE(run.plan().reviewDraft, "山山山河");
        };
        rejected({edit("山山", "峰")}, "ambiguous_match", 1);
        rejected({edit("河", "海"), edit("海", "湖")}, "match_not_found", 2);
        rejected({edit("山", "峰", 4)}, "match_not_found", 1);
        rejected({edit("山河", "天地"), edit("河", "海")}, "overlapping_edits", 2);
        rejected({edit("山山山河", " ")}, "empty_translation", 0);
        rejected({edit("河", "河")}, "no_change", 0);
        const auto retried = patch({edit("河", "river")});
        const auto reply = std::get<ToolReply>(retried).output;
        QCOMPARE(reply["validation"].toString(), "untranslated_source");
        QCOMPARE(reply["remaining_calls"].toInt(), DraftHistory::maxTurns - 8);
        QCOMPARE(run.plan().reviewDraft, "山山山river");
    }

    void parallelEditsShareOneParent()
    {
        InferenceInput input;
        input.policy.loopConfirm = true;
        input.language = "ZH-HANS";
        InferenceRun run(input);
        const auto saved = run.advance({{"write_translation", {{"translation", "白鹭飞过。\n白鹭落下。"}}}});
        const auto id = std::get<ToolReply>(saved).output["uuid"].toString();
        const auto patch = [&](const QJsonArray &edits) {
            return ToolCall{"edit-uuid", {{"uuid", id}, {"edits", edits}}};
        };
        const auto first = patch({edit("白鹭", "一只白鹭跟着另一只白鹭", 1), edit("飞过", "掠过")});
        const auto second = patch({edit("白鹭", "苍鹭", 2)});
        const auto conflict = run.advance({first, patch({edit("飞", "飘")})});
        QVERIFY(std::holds_alternative<ToolReply>(conflict));
        const auto error = std::get<ToolReply>(conflict).output;
        QCOMPARE(error["error"].toString(), "overlapping_edits");
        QCOMPARE(error["call_number"].toInt(), 2);
        QCOMPARE(error["edit_number"].toInt(), 1);
        QCOMPARE(run.plan().reviewDraft, "白鹭飞过。\n白鹭落下。");

        const auto outcome = run.advance({first, second});
        QVERIFY(std::holds_alternative<ToolReply>(outcome));
        const auto child = std::get<ToolReply>(outcome).output;
        QCOMPARE(child["parent_uuid"].toString(), id);
        QCOMPARE(child["remaining_calls"].toInt(), DraftHistory::maxTurns - 3);
        QCOMPARE(run.plan().reviewDraft, "一只白鹭跟着另一只白鹭掠过。\n苍鹭落下。");

        auto other = second;
        other.arguments["uuid"] = child["uuid"];
        QVERIFY(std::holds_alternative<Failure>(run.advance({first, other})));
        QVERIFY(std::holds_alternative<Failure>(run.advance({first, {"confirm-uuid", {{"uuid", id}}}})));
        QVERIFY(std::holds_alternative<Failure>(run.advance({{"view-uuid", {{"uuid", id}}}, first})));
        QVERIFY(std::holds_alternative<Failure>(run.advance({first, {"write_translation", {{"translation", "重写"}}}})));
        QJsonArray full;
        for (int i = 1; i <= maxDraftEdits; ++i)
            full.append(edit("白鹭", "苍鹭", i));
        QVERIFY(std::holds_alternative<Failure>(run.advance({patch(full), first})));
        QCOMPARE(run.plan().reviewDraft, "一只白鹭跟着另一只白鹭掠过。\n苍鹭落下。");
    }

    void lastReviewTurnOnlyAllowsConfirmation()
    {
        DraftHistory drafts;
        const TranslationConstraints rules{"ZH-HANS", "strict"};
        const auto saved = drafts.apply(Translation{"草稿"}, rules);
        QVERIFY(std::holds_alternative<ToolReply>(saved));
        const auto uuid = std::get<ToolReply>(saved).output["uuid"].toString();
        for (int i = 2; i < 12; ++i) {
            const auto viewed = drafts.apply(DraftAction{DraftAction::View, uuid, {}}, rules);
            QVERIFY(std::holds_alternative<ToolReply>(viewed));
            QCOMPARE(std::get<ToolReply>(viewed).output["remaining_calls"].toInt(), 12 - i);
        }
        auto endless = drafts;
        const auto confirmed = drafts.apply(DraftAction{DraftAction::Confirm, uuid, {}}, rules);
        QVERIFY(std::holds_alternative<LookupOutput>(confirmed));
        QCOMPARE(std::get<LookupOutput>(confirmed).translation, "草稿");
        const auto failure = endless.apply(Translation{"草稿"}, rules);
        QVERIFY(std::holds_alternative<Failure>(failure));
        QCOMPARE(QString(std::get<Failure>(failure).reason), "review_limit");
        QVERIFY(std::get<Failure>(failure).retryable);
    }

    void checkpointsAreBounded()
    {
        InferenceInput input;
        input.policy.sequentialThinking = true;
        InferenceRun run(input);
        for (int i = 1; i <= 4; ++i) {
            QCOMPARE(run.plan().tools.specs.first()->name, "sequential_thinking");
            const ToolCall step{"sequential_thinking", {{"thought", "Terminology checked"}, {"thoughtNumber", i},
                                                       {"totalThoughts", maxThinkingSteps}, {"nextThoughtNeeded", true}}};
            const auto outcome = run.advance({step});
            QVERIFY(std::holds_alternative<ToolReply>(outcome));
            QCOMPARE(std::get<ToolReply>(outcome).output["nextThoughtNeeded"].toBool(), i < 4);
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
            QVERIFY(std::holds_alternative<ToolReply>(run.advance({discover})));
            QCOMPARE(run.plan().stage, Stage::Thinking);
            const auto checkpoint = run.plan().instructions;
            QVERIFY(std::holds_alternative<ToolReply>(run.advance({step})));
            QCOMPARE(run.plan().stage, Stage::Writing);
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
        QCOMPARE(run.plan().stage, Stage::Discovery);
        QVERIFY(!run.plan().tools.parallel);
        QCOMPARE(run.plan().tools.specs.first()->name, "glossary");
        const QJsonArray terms{
            QJsonObject{{"term", "Eos"}, {"kind", "name"}, {"context", "  a  ship "}},
            QJsonObject{{"term", "Eos"}, {"kind", "name"}, {"context", "duplicate"}},
            QJsonObject{{"term", "Port"}, {"kind", "name"}, {"context", "fragment"}},
            QJsonObject{{"term", "invented"}, {"kind", "name"}, {"context", "unrelated"}}};
        const auto discovery = run.advance({{"glossary", {{"terms", terms}}}});
        QVERIFY(std::holds_alternative<ToolReply>(discovery));
        QCOMPARE(run.plan().preview, PreviewMode::TranslationOnly);
        QCOMPARE(run.plan().stage, Stage::Writing);
        QVERIFY(run.plan().tools.parallel);
        const auto reply = std::get<ToolReply>(discovery).output;
        QCOMPARE(reply["allowed_verbatim"].toArray(), QJsonArray{"Eos"});
        QCOMPARE(reply["translations"]["Port City"].toString(), "港城");
        const ToolCall missing{"write_translation", {{"translation", "Eos 前往港口"}}};
        const auto correction = run.advance({missing});
        QVERIFY(std::holds_alternative<Correction>(correction));
        QCOMPARE(QString(std::get<Correction>(correction).reason), "missing_glossary_terms");
        QCOMPARE(run.plan().stage, Stage::Writing);
        const auto outcome = run.advance({{"write_translation", {{"translation", "Eos 前往港城"}}}});
        QVERIFY(std::holds_alternative<LookupOutput>(outcome));
        const auto &out = std::get<LookupOutput>(outcome);
        QCOMPARE(out.translation, "Eos 前往港城");
        QCOMPARE(out.observations, (QList<TermObservation>{{"Eos", "a ship"}}));
    }
};

QTEST_GUILESS_MAIN(InferenceTests)
#include "test_inference.moc"
