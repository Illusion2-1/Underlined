#include "desktop/desktop.h"
#include "desktop/importlinks.h"
#include "desktop/screencapture.h"
#include "desktop/windows/selection.h"
#include <QFileOpenEvent>
#include <QGuiApplication>
#include <QPainter>
#include <QProcess>
#include <QRasterWindow>
#include <QStandardPaths>
#include <QtTest>

namespace {
using WindowsSelection::Access;
struct Node {
    QString text;
    Node *parent = nullptr;
    Access state = Access::Readable;
};
struct SelectionReader {
    bool active() const { return !switched; }
    bool contains(Node *node) const { return node != outside; }
    Node *at(Node *node) const { return node; }
    Node *focusedElement() const { return focused; }
    Access access(Node *node) const { return node->state; }
    QString selectedText(Node *node) const { return node->text; }
    Node *parent(Node *node) const { return node->parent; }
    QString copy() { ++copies; return "copied"; }
    bool canRetry() const { return true; }
    void waitForPage()
    {
        ++waits;
        if (onRedraw)
            onRedraw();
    }
    QString fail(WindowsSelection::Failure reason) { failure = reason; return {}; }
    WindowsSelection::Failure failure = WindowsSelection::Failure::no_selection;
    Node *focused = nullptr;
    Node *outside = nullptr;
    std::function<void()> onRedraw;
    bool switched = false;
    int copies = 0;
    int waits = 0;
};
}

class Tests : public QObject
{
    Q_OBJECT
private slots:
    void protocolActivation()
    {
        ImportLinks receiver;
        QSignalSpy links(&receiver, &ImportLinks::received);
        QVERIFY(!receiver.forwardOrListen({}));
        const QString link = "underlined://import?translationId=deepl-free&language=JA";
        QProcess sender;
        QSignalSpy finished(&sender, &QProcess::finished);
        sender.start(QCoreApplication::applicationFilePath(), {"--forward", link});
        QVERIFY2(finished.wait(5000), qPrintable(sender.errorString()));
        QCOMPARE(sender.exitStatus(), QProcess::NormalExit);
        QCOMPARE(sender.exitCode(), 0);
        QTRY_COMPARE(links.size(), 1);
        QCOMPARE(links.takeFirst().first().toString(), link);
        QFileOpenEvent open{QUrl(link)};
        QCoreApplication::sendEvent(qApp, &open);
        QCOMPARE(links.size(), 1);
        QCOMPARE(links.takeFirst().first().toString(), link);
    }

    void crop()
    {
        QCOMPARE(Desktop::scaleCrop({5, 10, 40, 15}, {100, 50}, {200, 100}), QRect(10, 20, 80, 30));
        QVERIFY(Desktop::scaleCrop({200, 200, 20, 20}, {100, 50}, {100, 50}).isEmpty());
    }

    void windowsSelection()
    {
        SelectionReader reader;
        Node document{"document"}, start{"native", &document}, end{"end"}, focus{"focused"};
        reader.focused = &focus;
        const auto read = [&] { return WindowsSelection::read(&start, &end, reader); };
        QCOMPARE(read(), "native");
        start.text = "  ";
        QCOMPARE(read(), "document");
        document.text.clear();
        QCOMPARE(read(), "end");
        end.text.clear();
        QCOMPARE(read(), "focused");
        QCOMPARE(reader.copies, 0);
        QCOMPARE(reader.waits, 0);
    }

    void windowsDelayedSelection()
    {
        SelectionReader reader;
        Node start, end, focus;
        reader.focused = &focus;
        const auto read = [&] { return WindowsSelection::read(&start, &end, reader); };
        reader.onRedraw = [&] { focus.text = "settled"; };
        QCOMPARE(read(), "settled");
        QCOMPARE(reader.copies, 0);
        QCOMPARE(reader.waits, 1);
        reader.onRedraw = {};
        focus.text.clear();
        QCOMPARE(read(), "copied");
        QCOMPARE(reader.copies, 1);
        QCOMPARE(reader.waits, 2);

        start.state = Access::Unavailable;
        reader.onRedraw = [&] {
            start.state = Access::Readable;
            start.text = "refreshed";
        };
        QCOMPARE(read(), "refreshed");
        QCOMPARE(reader.copies, 1);
    }

    void windowsSelectionGuards()
    {
        SelectionReader reader;
        Node document, start{{}, &document}, end, focus;
        reader.focused = &focus;
        const auto read = [&] { return WindowsSelection::read(&start, &end, reader); };
        start.state = Access::Blocked;
        QVERIFY(read().isEmpty());
        QVERIFY(reader.failure == WindowsSelection::Failure::protected_control);
        QCOMPARE(reader.waits, 0);
        start.state = Access::Unavailable;
        QVERIFY(read().isEmpty());
        QVERIFY(reader.failure == WindowsSelection::Failure::automation_unavailable);
        start.state = Access::Readable;
        document.state = Access::Blocked;
        QVERIFY(read().isEmpty());
        document.state = Access::Readable;
        focus.state = Access::Blocked;
        QVERIFY(read().isEmpty());
        reader.focused = nullptr;
        QVERIFY(read().isEmpty());
        QVERIFY(reader.failure == WindowsSelection::Failure::focus_unavailable);
        reader.focused = &focus;
        reader.outside = &start;
        QVERIFY(read().isEmpty());
        QVERIFY(reader.failure == WindowsSelection::Failure::source_changed);
        QCOMPARE(reader.copies, 0);
    }

    void windowsPageTurn()
    {
        // A drag past the page edge may finish over an unrelated window.
        SelectionReader reader;
        Node start, end{"other application"}, focus{"both pages"};
        reader.outside = &end;
        reader.focused = &focus;
        const auto read = [&] { return WindowsSelection::read(&start, &end, reader); };
        QCOMPARE(read(), "both pages");
        focus.text.clear();
        QCOMPARE(read(), "copied");
        QCOMPARE(reader.copies, 1);

        // The previous page may disappear before hit testing finishes.
        start.state = Access::Gone;
        Node nextPage{"selection after redraw"};
        reader.onRedraw = [&] { reader.focused = &nextPage; };
        QCOMPARE(read(), "selection after redraw");
        reader.focused = &focus;
        reader.onRedraw = [&] { reader.switched = true; };
        QVERIFY(read().isEmpty());
        QVERIFY(reader.failure == WindowsSelection::Failure::source_changed);
        QCOMPARE(reader.copies, 1);
    }

    void windowsSelectionRanges()
    {
        const auto read = [](const QStringList &parts) {
            return WindowsSelection::rangeText(int(parts.size()), [&](int index, int limit) {
                return parts.at(index).left(limit);
            });
        };
        QCOMPARE(read({"first page", "second page"}), "first page\nsecond page");
        QCOMPARE(read({"one ", "", "sentence"}), "one sentence");
        QVERIFY(read({"partial", QString{}}).isEmpty());
        QCOMPARE(read({QString(7999, 'a'), "longer"}).size(), WindowsSelection::readLimit);
    }

    void windowsClipboardSource()
    {
        using WindowsSelection::copiedBySource;
        QVERIFY(copiedBySource(12, 15, 42, 42));
        QVERIFY(!copiedBySource(12, 12, 42, 42)); // Stale text from the same app.
        QVERIFY(!copiedBySource(12, 15, 42, 75)); // Another app copied in the meantime.
        QVERIFY(!copiedBySource(12, 15, 42, 0));
        QVERIFY(!copiedBySource(0, 15, 42, 42));
        QVERIFY(!copiedBySource(12, 0, 42, 42));
    }

    void localOcr()
    {
        if (QGuiApplication::platformName() != "offscreen" ||
            QStandardPaths::findExecutable("tesseract").isEmpty())
            QSKIP("Needs offscreen QPA and Tesseract");
        struct Page : QRasterWindow {
            void paintEvent(QPaintEvent *) override
            {
                QPainter painter(this);
                painter.fillRect(0, 0, width(), height(), Qt::white);
                QFont font;
                font.setPixelSize(46);
                painter.setFont(font);
                painter.drawText(12, 62, "Translation");
            }
        } page;
        page.setGeometry(20, 20, 420, 110);
        page.show();
        QVERIFY(QTest::qWaitForWindowExposed(&page));
        ScreenCapture capture;
        QSignalSpy spy(&capture, &Capture::finished);
        capture.start(8, CaptureMode::Ocr, "eng");
        capture.select({20, 20}, {439, 129});
        QVERIFY(spy.wait(5000));
        const auto result = spy.first().last().value<TextResult>();
        QVERIFY2(result, qPrintable(result ? QString() : result.error()));
        QCOMPARE(*result, "Translation");
    }
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() == 3 && args.at(1) == "--forward")
        return ImportLinks().forwardOrListen(args.at(2)) ? 0 : 1;
    Tests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "test_desktop.moc"
