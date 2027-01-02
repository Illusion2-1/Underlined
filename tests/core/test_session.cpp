#include "core/domain/textpreprocessor.h"
#include "support/fakes.h"
#include <QtTest>

class Tests : public QObject
{
    Q_OBJECT
private slots:
    void preprocessing_data()
    {
        QTest::addColumn<QString>("script");
        QTest::addColumn<QString>("input");
        QTest::addColumn<QString>("expected");
        QTest::newRow("disabled") << QString(" # keep\n") << QString(" a\r\n  b ") << QString("a\r\n  b");
        QTest::newRow("paragraphs") << QString(" # PDF\r\ndehyphenate\r\njoin\nsqueeze")
            << QString(" An inter- \r\n national\t team\r arrived.\n \t\n\nNext\u2028line\u2029End ")
            << QString("An international team arrived.\n\nNext line\n\nEnd");
        QTest::newRow("tight") << QString("join-tight") << QString("第 一\n 行\n\n 第二\n行")
            << QString("第 一行\n\n第二行");
        QTest::newRow("hyphens") << QString("dehyphenate")
            << QString("A-\nB\n2-\nway\nhy-\n\nphen\nco\u00ad\noperate")
            << QString("A-\nB\n2-\nway\nhy-\n\nphen\ncooperate");
        QTest::newRow("literal-and-order") << QString("replace \"[.*]\", \"\"\nreplace \"\\n\", \", \"\njoin")
            << QString("a[.*]\r\nb[.*]") << QString("a, b");
        QTest::newRow("non-overlapping") << QString("replace \"aa\", \"aaa\"")
            << QString("aaaaa") << QString("aaaaaaa");
        QTest::newRow("escapes") << QString("replace \"\\\\\", \"\\t\"\nreplace \"\\\"\", \"\"")
            << QString("a\\\"b") << QString("a\tb");
    }

    void preprocessing()
    {
        QFETCH(QString, script);
        QFETCH(QString, input);
        QFETCH(QString, expected);
        const auto program = TextPreprocessor::parse(script);
        QVERIFY(program);
        const auto result = program->apply(input);
        QVERIFY(result);
        QCOMPARE(*result, expected);
    }

    void preprocessingLimits()
    {
        QVERIFY(!TextPreprocessor::parse("join\nunknown"));
        QVERIFY(!TextPreprocessor::parse("replace \"\", \"x\""));
        QVERIFY(!TextPreprocessor::parse("replace \"a\", 1"));
        QVERIFY(!TextPreprocessor::parse("replace \"\\s\", \"\""));
        QVERIFY(!TextPreprocessor::parse("replace \"a\", \"b\" extra"));
        QVERIFY(!TextPreprocessor::parse(QString(4097, '#')));
        QVERIFY(!TextPreprocessor::parse(QString("join\n").repeated(65)));
        const auto expand = TextPreprocessor::parse("replace \"x\", \"xx\"");
        QVERIFY(expand);
        QVERIFY(expand->apply(QString(4000, 'x')));
        QCOMPARE(expand->apply(QString(16000, 'x'))->size(), 32000);
        QCOMPARE(expand->apply(QString(16000, 'a'))->size(), 16000);
        const auto runaway = TextPreprocessor::parse(QString("replace \"x\", \"xx\"\n").repeated(20));
        QVERIFY(runaway && !runaway->apply("x"));
    }

    void preprocessOncePerCapture()
    {
        FakeCapture capture;
        FakeFactory factory;
        Session session(capture, factory);
        Settings settings;
        settings.preprocessingScript = "join\nreplace \"x\", \"xx\"";
        session.begin(CaptureMode::Text, settings);
        settings.preprocessingScript = "replace \"x\", \"\"";
        capture.select("x\ny");
        QCOMPARE(factory.calls.last().text, "xx y");
        emit factory.current->finished(tl::make_unexpected(QString("timeout")), true);
        session.retry();
        QCOMPARE(factory.calls.size(), 2);
        QCOMPARE(factory.calls.last().text, "xx y");
        QSignalSpy translated(&session, &Session::translated);
        emit factory.current->finished(LookupOutput{"ok", {}});
        QCOMPARE(translated.first().first().toString(), "xx y");
        session.toggle();
        QCOMPARE(factory.calls.size(), 3);
        QCOMPARE(factory.calls.last().text, "xx y");

        Presentation latest{};
        connect(&session, &Session::present, this, [&](Presentation value) { latest = value; });
        session.begin(CaptureMode::Ocr, settings);
        capture.select("x");
        QCOMPARE(latest.state, ResultState::Failed);
        QVERIFY(!latest.switchable);
        settings.preprocessingScript = "invalid";
        session.begin(CaptureMode::Text, settings);
        capture.select("private");
        QCOMPARE(factory.calls.size(), 3);

        factory.features = Capability::ImageInput;
        session.begin(CaptureMode::Image, settings);
        emit capture.reading(capture.current, {});
        emit capture.imageReady(capture.current, "jpeg");
        QCOMPARE(factory.calls.last().jpeg, "jpeg");
    }

    void cacheAndCancellation()
    {
        FakeCapture capture;
        FakeFactory factory;
        Session session(capture, factory);
        Presentation latest{};
        connect(&session, &Session::present, this, [&](Presentation value) { latest = value; });
        session.begin(CaptureMode::Text, {});
        capture.select("  about ");
        QCOMPARE(factory.calls.last().text, "about");
        QCOMPARE(latest.state, ResultState::Waiting);
        QCOMPARE(latest.anchor, QPoint(33, 77));
        emit factory.current->finished(LookupOutput{"关于", {}});
        QCOMPARE(latest.state, ResultState::Complete);
        session.toggle();
        QCOMPARE(factory.calls.last().view, View::Dictionary);
        const auto late = factory.current;
        session.toggle();
        QCOMPARE(latest.state, ResultState::Complete);
        QVERIFY(late.isNull());
        QCOMPARE(latest.content, "关于");
        session.toggle();
        emit factory.current->finished(LookupOutput{{}, {sampleEntry()}});
        session.toggle();
        session.toggle();
        QCOMPARE(latest.entries.first().term, "underlined");
        QCOMPARE(factory.calls.size(), 3);
        session.begin(CaptureMode::Ocr, {});
        capture.select(" ");
        QVERIFY(latest.state == ResultState::Failed && !latest.switchable);
        QCOMPARE(factory.calls.size(), 3);
    }

    void newSelectionWins()
    {
        FakeCapture capture;
        FakeFactory factory;
        Session session(capture, factory);
        QSignalSpy spy(&session, &Session::translated);
        session.begin(CaptureMode::Ocr, {});
        capture.select("old");
        const auto first = factory.current;
        const auto oldId = capture.current;
        session.begin(CaptureMode::Text, {});
        emit capture.finished(oldId, QString("stale"));
        QVERIFY(first.isNull());
        QCOMPARE(factory.calls.size(), 1);
        QCOMPARE(spy.count(), 0);
        capture.select("second");
        emit factory.current->finished(LookupOutput{"第二", {}});
        QCOMPARE(spy.count(), 1);
        session.dismiss();
        session.toggle();
        QCOMPARE(factory.calls.size(), 2);
    }
};

QTEST_GUILESS_MAIN(Tests)
#include "test_session.moc"
