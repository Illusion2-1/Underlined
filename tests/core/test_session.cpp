#include "support/fakes.h"
#include <QtTest>

class Tests : public QObject
{
    Q_OBJECT
private slots:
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
