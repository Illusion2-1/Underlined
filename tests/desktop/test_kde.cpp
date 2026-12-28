#include "app/desktopactions.h"
#include "storage/sqliteglossary.h"
#include "core/application/glossaryservice.h"
#include "desktop/desktop.h"
#include "desktop/screencapture.h"
#include "support/fakes.h"
#include "ui/controller.h"
#include <QClipboard>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTextEdit>
#include <QtTest>
#include <xcb/xtest.h>

class KdeTests : public QObject
{
    Q_OBJECT
    xcb_connection_t *display = nullptr;
    void input(int type, int detail, int x = 0, int y = 0)
    {
        xcb_test_fake_input(display, type, detail, XCB_CURRENT_TIME, XCB_NONE, x, y, 0);
        xcb_flush(display);
        QTest::qWait(35);
    }

    void hotkey(int key)
    {
        // Xvfb's default keyboard layout.
        for (int code : {37, 64, key})
            input(XCB_KEY_PRESS, code);
        for (int code : {key, 64, 37})
            input(XCB_KEY_RELEASE, code);
    }

private slots:
    void initTestCase()
    {
        QFile id(qEnvironmentVariable("XDG_RUNTIME_DIR") + "/display");
        QVERIFY(qgetenv("WAYLAND_DISPLAY") == "underlined-test" && id.open(QIODevice::ReadOnly));
        QCOMPARE(qgetenv("DISPLAY"), ":" + id.readAll().trimmed());
        display = xcb_connect(nullptr, nullptr);
        QVERIFY(!xcb_connection_has_error(display));
    }
    void cleanupTestCase()
    {
        if (display)
            xcb_disconnect(display);
    }

    void popup()
    {
        QTextEdit editor;
        editor.showFullScreen();
        QVERIFY(QTest::qWaitForWindowActive(&editor));
        ScreenCapture screen;
        FakeCapture capture;
        FakeFactory factory;
        SqliteGlossary repository;
        GlossaryService glossary(factory, repository);
        Session session(capture, factory, &glossary);
        std::unique_ptr<Shortcuts> keys(Shortcuts::create(nullptr));
        Controller controller(session, glossary, {});
        DesktopActions desktop(controller, screen, *keys);
        controller.apply({{"closeOnClickOutside", true}});
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)},
                                     {"desktop", QVariant::fromValue(&desktop)}});
        engine.loadFromModule("Underlined", "Result");
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        desktop.begin(false);
        capture.select("stone");
        QVERIFY(window && QTest::qWaitForWindowActive(window));
        const auto start = window->mask().boundingRect().topLeft();
        input(XCB_MOTION_NOTIFY, 0, start.x() + 80, start.y() + 20);
        input(XCB_BUTTON_PRESS, 1);
        input(XCB_MOTION_NOTIFY, 0, start.x() + 280, start.y() + 120);
        input(XCB_MOTION_NOTIFY, 0, start.x() + 480, start.y() + 220);
        input(XCB_BUTTON_RELEASE, 1);
        const auto moved = start + QPoint(400, 200);
        QTRY_COMPARE(window->mask().boundingRect().topLeft(), moved);
        emit factory.current->finished(LookupOutput{QString("stone\n").repeated(6), {}});
        QTRY_VERIFY(window->mask().boundingRect().height() > 160);
        QCOMPARE(window->mask().boundingRect().topLeft(), moved);
        input(XCB_MOTION_NOTIFY, 0, moved.x() + 80, moved.y() + 70);
        input(XCB_BUTTON_PRESS, 3);
        input(XCB_BUTTON_RELEASE, 3);
        QTRY_COMPARE(factory.calls.size(), 2);
        input(XCB_MOTION_NOTIFY, 0, start.x() + 80, start.y() + 20);
        input(XCB_BUTTON_PRESS, 1);
        input(XCB_BUTTON_RELEASE, 1);
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(!factory.current);
        QVERIFY(editor.isActiveWindow());
    }

    void nativeSelection()
    {
        QTextEdit editor;
        editor.setFont(QFont("DejaVu Sans", 24));
        editor.setText("Hello selection testing\nHere is some sample text");
        editor.showFullScreen();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        input(XCB_MOTION_NOTIFY, 0, 8, 20);
        auto *clipboard = QGuiApplication::clipboard();
        clipboard->setText("old selection", QClipboard::Selection);
        QTest::qWait(120);
        std::unique_ptr<Shortcuts> keys(Shortcuts::create(nullptr));
        QSignalSpy activated(keys.get(), &Shortcuts::activated);
        QSignalSpy labels(keys.get(), &Shortcuts::bindings);
        keys->bind();
        QCOMPARE(labels.size(), 1);
        QCOMPARE(labels.first().at(0).toString(), "Ctrl+Alt+Z");
        QCOMPARE(labels.first().at(1).toString(), "Ctrl+Alt+X");
        hotkey(53);
        QTRY_COMPARE(activated.size(), 1);
        QCOMPARE(activated.takeFirst().first().value<CaptureMode>(), CaptureMode::Ocr);

        ScreenCapture capture;
        QSignalSpy reading(&capture, &Capture::reading);
        QSignalSpy finished(&capture, &Capture::finished);
        connect(keys.get(), &Shortcuts::activated, &capture, [&](CaptureMode mode) {
            capture.start(1, mode, "eng");
        });
        hotkey(52);
        QTRY_VERIFY(capture.awaitingSelection());
        clipboard->setText("ordinary clipboard");
        QTest::qWait(100);
        QCOMPARE(reading.size(), 0);

        input(XCB_BUTTON_PRESS, 1);
        input(XCB_MOTION_NOTIFY, 0, 102, 20);
        QTRY_VERIFY(editor.textCursor().hasSelection());
        clipboard->setText("partial", QClipboard::Selection);
        QTest::qWait(180);
        input(XCB_MOTION_NOTIFY, 0, 235, 20);
        QTest::qWait(120);
        QCOMPARE(reading.size(), 0);
        input(XCB_BUTTON_RELEASE, 1);
        // No further movement. KWin must deliver the release position even here.
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(reading.size(), 1);
        QCOMPARE(reading.first().at(1).toPoint(), QPoint(235, 20));
        auto result = finished.first().last().value<TextResult>();
        QVERIFY(result);
        QCOMPARE(*result, editor.textCursor().selectedText());
        QCOMPARE(clipboard->text(), "ordinary clipboard");

        // A reverse drag across a line break, with no intermediate PRIMARY value.
        hotkey(52);
        QTRY_VERIFY(capture.awaitingSelection());
        input(XCB_MOTION_NOTIFY, 0, 185, 62);
        input(XCB_BUTTON_PRESS, 1);
        input(XCB_MOTION_NOTIFY, 0, 42, 20);
        input(XCB_BUTTON_RELEASE, 1);
        QTRY_COMPARE(finished.size(), 2);
        QCOMPARE(reading.last().at(1).toPoint(), QPoint(42, 20));
        result = finished.last().last().value<TextResult>();
        QVERIFY(result);
        QVERIFY(result->contains('\n'));
        QCOMPARE(*result, editor.textCursor().selectedText().replace(QChar::ParagraphSeparator, '\n'));

        hotkey(52);
        QTRY_VERIFY(capture.awaitingSelection());
        capture.cancel();
        clipboard->setText("after cancel", QClipboard::Selection);
        QTest::qWait(120);
        QCOMPARE(finished.size(), 2);

        // Exercise the same daemon notification as Apply in KCM. Only the
        // temporary D-Bus session in kde-session.sh receives this change.
        const QStringList update{"call", "--session", "--dest", "org.kde.kglobalaccel",
            "--object-path", "/kglobalaccel", "--method", "org.kde.KGlobalAccel.setForeignShortcutKeys",
            "['Underlined','text','Underlined','Text']", "[([201326657],)]"};
        QCOMPARE(QProcess::execute("gdbus", update), 0);
        QTRY_COMPARE(labels.last().first().toString(), "Ctrl+Alt+A");
        keys->bind();
        QCOMPARE(labels.last().first().toString(), "Ctrl+Alt+A");
    }
};

QTEST_MAIN(KdeTests)
#include "test_kde.moc"
