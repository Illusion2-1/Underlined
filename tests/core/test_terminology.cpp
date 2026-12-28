#include "core/domain/glossary.h"
#include <QtTest>

class TerminologyTests : public QObject
{
    Q_OBJECT
private slots:
    void inflectedSpans()
    {
        GlossarySnapshot state;
        state.active.id = 1;
        const QList<QPair<QString, QString>> pairs{
            {"widget", "widgets"}, {"power supply", "power supplies"}, {"box", "boxes"},
            {"boss", "bosses"}, {"brush", "brushes"}, {"key", "keys"}, {"status", "statuses"},
            {"analysis", "analyses"}, {"matrix", "matrices"}, {"mouse", "mice"},
            {"index", "indexes"}, {"indices", "indexes"}, {"database index", "database indices"},
            {"child", "children"}, {"API", "APIs"}, {"check-point", "check-points"}
        };
        for (const auto &pair : pairs) {
            for (const bool reverse : {false, true}) {
                const auto &key = reverse ? pair.second : pair.first;
                const auto &other = reverse ? pair.first : pair.second;
                state.setEntries({{1, key, "译法"}});
                const auto matches = state.lookup("中" + other + ", " + key + ".").matches;
                QCOMPARE(matches.size(), 2);
                QCOMPARE(matches.first().source, other);
                QCOMPARE(matches.first().key(), key);
                QCOMPARE(matches.first().offset, 1);
                QCOMPARE(matches.first().rendering(), "译法");
                QCOMPARE(matches.last().offset, other.size() + 3);
            }
        }
        state.setEntries({{1, "new", "新"}, {2, "cat", "猫"}, {3, "bus", "车"}, {4, "Eos", "星"}});
        QVERIFY(state.lookup("news category bobcats cat_id Cat bu Eo").matches.isEmpty());
        state.setEntries({{1, "magic crystal", "魔晶"}, {2, "crystals", "晶体"}});
        const auto longest = state.lookup("magic crystals, crystal").matches;
        QCOMPARE(longest.size(), 2);
        QCOMPARE(longest.first().source, "magic crystals");
        QCOMPARE(longest.first().rendering(), "魔晶");
        QCOMPARE(longest.last().rendering(), "晶体");
        state.setEntries({{1, "widget", "widget"}, {2, "child", {}}});
        const auto kept = state.lookup("widgets and children").matches;
        QCOMPARE(kept.size(), 2);
        QCOMPARE(kept.first().rendering(), "widgets");
        QCOMPARE(kept.last().rendering(), "children");
    }

    void existingVariantsRespectManualChoices()
    {
        GlossarySnapshot state;
        state.active.id = 1;
        state.setEntries({{2, "crystals", "水晶", true}, {1, "crystal", "晶体", true}});
        auto matches = state.lookup("crystal crystals").matches;
        QCOMPARE(matches.size(), 2);
        QCOMPARE(matches.first().rendering(), "晶体");
        QCOMPARE(matches.last().rendering(), "晶体");
        QCOMPARE(state.references("crystal shard", {}), (QMap<QString, QString>{{"crystal", "晶体"}}));
        auto rows = state.entries();
        rows.first().automatic = false;
        state.setEntries(rows);
        matches = state.lookup("crystal crystals").matches;
        QCOMPARE(matches.first().rendering(), "水晶");
        QCOMPARE(matches.last().rendering(), "水晶");
        rows.last().automatic = false;
        state.setEntries(rows);
        matches = state.lookup("crystal crystals").matches;
        QCOMPARE(matches.first().rendering(), "晶体");
        QCOMPARE(matches.last().rendering(), "水晶");
    }

    void replacingRowsKeepsEarlierSnapshotsIndependent()
    {
        GlossarySnapshot state;
        state.active.id = 1;
        state.setEntries({{2, "analyses", {}}, {1, "analysis", "first", true}});
        const auto previous = state;
        const auto hits = state.lookup(QString("analyses")).matches;
        state.setEntries({{3, "mouse", "second"}});
        QVERIFY(!state.effective("analyses"));
        QCOMPARE(state.effective("mice"), state.find("mouse"));
        QVERIFY(!state.find("mice"));
        QCOMPARE(previous.effective("analyses"), previous.find("analysis"));
        QVERIFY(previous.find("analyses")->translation.isEmpty());
        state.setEntries({});
        QVERIFY(state.lookup("mice").matches.isEmpty());
        QCOMPARE(hits.first().source, "analyses");
        QCOMPARE(hits.first().translation, "first");
    }

    void referencePriorityAndBudget()
    {
        GlossarySnapshot state;
        QList<GlossaryTerm> rows;
        for (int i = 0; i < 10; ++i)
            rows.append({i + 1, "mana " + QString::number(i), "example"});
        rows.append({11, "Eos", "曙光"});
        rows.append({12, "mana", "魔力"});
        rows.append({13, "crystal", "水晶"});
        state.setEntries(rows);
        const auto hints = state.references("mana crystals", {"与曙光同船"});
        QCOMPARE(hints.size(), 8);
        QCOMPARE(hints.value("mana"), "魔力");
        QCOMPARE(hints.value("crystal"), "水晶");
        QCOMPARE(hints.value("Eos"), "曙光");
        QVERIFY(hints.contains("mana 4"));
        QVERIFY(!hints.contains("mana 5"));
        for (auto &entry : rows)
            entry.translation = QString(320, 'a');
        state.setEntries(rows);
        const auto limited = state.references("mana crystals", {});
        QCOMPARE(limited.size(), 3);
        QVERIFY(limited.contains("mana 0"));
    }

    void referencesIncludeOverlappingComponents()
    {
        GlossarySnapshot state;
        state.active.id = 1;
        state.setEntries({{1, "power", "力量"}, {2, "power crystal", "能源水晶"},
                          {3, "crystal", "水晶"}, {4, "crystals", "结晶", true}});
        QCOMPARE(state.lookup("power crystals").matches.size(), 1);
        const QMap<QString, QString> expected{{"power", "力量"}, {"power crystal", "能源水晶"}, {"crystal", "水晶"}};
        QCOMPARE(state.references("power crystals", {}), expected);
        QCOMPARE(state.references("Eos", {"power crystals"}), expected);
    }

    void boundariesAndOverlaps()
    {
        GlossarySnapshot state;
        state.active = {1, "book", "description"};
        state.setEntries({{1, "星", "a"}, {2, "星海", "b"}, {3, "海港", "c"},
                          {4, "crystal", "d"}, {5, "crystal ball", "e"}, {6, "🚀", "f"}});
        const auto result = state.lookup("🚀星海港星crystal balloon crystals' _crystal crystal2");
        QVERIFY(result.enabled);
        QCOMPARE(result.description, state.active.description);
        const auto &hits = result.matches;
        QCOMPARE(hits.size(), 5);
        QCOMPARE(hits.at(0).source, "🚀");
        QCOMPARE(hits.at(1).offset, 2);
        QCOMPARE(hits.at(1).source, "星海");
        QCOMPARE(hits.at(2).offset, 5);
        QCOMPARE(hits.at(3).source, "crystal"); // Longer candidate fails the right boundary.
        QCOMPARE(hits.at(4).source, "crystals");
        QCOMPARE(hits.at(4).headword, "crystal");
        QCOMPARE(TermMatch::withoutPossessive("crystals’"), "crystals");
        QCOMPARE(TermMatch::withoutPossessive("crystal's"), "crystal");
        state.active = {};
        QVERIFY(!state.lookup("星").enabled);
    }

    void compareWithPerFormSearch()
    {
        // Independent oracle for the previous search order, with no conflicting aliases.
        GlossarySnapshot state;
        state.active.id = 1;
        const QStringList keys{"词", "术语", "术语表", "表词", "a", "a b", "index", "API",
                               "mouse", "cat", "cat fish", "魚", "🐈", "e\u0301", "ABC-123", "C++"};
        QList<GlossaryTerm> rows;
        int id = 0;
        for (const auto &key : keys) {
            ++id;
            rows.append({id, key, QString::number(id)});
        }
        state.setEntries(rows);
        const QStringList tokens = keys + QStringList{" ", "_", "-", ",", "123", "indices", "mice",
                                                       "cats", "APIs", "日本語", "カナ", "猫", "𠀀"};
        QRandomGenerator random(42);
        for (int run = 0; run < 80; ++run) {
            QString text;
            for (int n = 0; n < 60; ++n)
                text += tokens.at(random.bounded(int(tokens.size())));
            QMap<qsizetype, TermMatch> longest;
            for (const auto &term : std::as_const(rows)) {
                const auto forms = TermMatch::forms(term.source);
                for (const auto &form : forms) {
                    for (auto at = TermMatch::find(text, form); at >= 0; at = TermMatch::find(text, form, at + 1))
                        if (form.size() > longest[at].source.size())
                            longest[at] = {at, form, term.translation, term.source};
                }
            }
            const auto hits = state.lookup(text).matches;
            qsizetype next = 0, i = 0;
            for (const auto &expected : std::as_const(longest)) {
                if (expected.offset < next)
                    continue;
                QVERIFY(i < hits.size());
                const auto &actual = hits.at(i++);
                QCOMPARE(actual.offset, expected.offset);
                QCOMPARE(actual.source, expected.source);
                QCOMPARE(actual.headword, expected.headword);
                QCOMPARE(actual.translation, expected.translation);
                next = expected.offset + expected.source.size();
            }
            QCOMPARE(i, hits.size());
        }
    }
};

QTEST_GUILESS_MAIN(TerminologyTests)
#include "test_terminology.moc"
