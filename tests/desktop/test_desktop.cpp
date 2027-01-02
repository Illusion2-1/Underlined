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
#ifdef Q_OS_WIN
#include "desktop/windows/clipboarddata.h"
#endif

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

    void windowsClipboardFormats()
    {
        using WindowsSelection::Failure;
        constexpr quint32 ansi = 1, unicode = 13, emf = 14, html = 0xc001, rtf = 0xc002, custom = 0xc003;
        const QList<quint32> formats{html, rtf, unicode, ansi, emf, custom};
        QList<quint32> saved;
        auto failure = Failure::no_selection;
        quint64 customSize = 128;
        bool canCopy = true;
        const auto read = [&](quint32 id) {
            return std::make_pair(id, id == custom ? customSize : quint64(16));
        };
        const auto save = [&](quint32 id, quint32 data) {
            saved.append(data);
            return id != custom || canCopy;
        };
        const auto backup = [&] {
            saved.clear();
            return WindowsSelection::backupFormats(formats, read, save, failure);
        };
        QVERIFY(backup());
        QCOMPARE(saved, formats);

        // Plain text alone must never authorize replacing a rich clipboard.
        customSize = 0;
        QVERIFY(!backup());
        QVERIFY(failure == Failure::clipboard_unreadable);
        QVERIFY(!saved.contains(custom));
        customSize = 32 * 1024 * 1024;
        QVERIFY(!backup());
        QVERIFY(failure == Failure::clipboard_too_large);
        QVERIFY(!saved.contains(custom));
        customSize = 128;
        canCopy = false;
        QVERIFY(!backup());
        QVERIFY(failure == Failure::clipboard_backup);
        QVERIFY(WindowsSelection::backupFormats({}, read, save, failure));
    }

#ifdef Q_OS_WIN
    void windowsClipboardPictures()
    {
        using namespace WindowsSelection;
        // Exercise ownership and duplication without opening the user's clipboard.
        HDC dc = CreateEnhMetaFileW(nullptr, nullptr, nullptr, nullptr);
        QVERIFY(dc);
        Rectangle(dc, 0, 0, 10, 10);
        ClipboardData emf(CloseEnhMetaFile(dc), ReleaseClipboardData{CF_ENHMETAFILE});
        QVERIFY(emf);
        const auto emfSize = clipboardDataSize(CF_ENHMETAFILE, emf.get());
        QVERIFY(emfSize > 0);
        auto copy = duplicateClipboardData(CF_ENHMETAFILE, emf.get());
        QVERIFY(copy && copy.get() != emf.get());
        emf.reset();
        QCOMPARE(clipboardDataSize(CF_ENHMETAFILE, copy.get()), emfSize);

        ClipboardData block(GlobalAlloc(GHND, sizeof(METAFILEPICT)), ReleaseClipboardData{CF_METAFILEPICT});
        QVERIFY(block);
        auto *picture = static_cast<METAFILEPICT *>(GlobalLock(block.get()));
        QVERIFY(picture);
        dc = CreateMetaFileW(nullptr);
        if (dc) {
            Rectangle(dc, 0, 0, 10, 10);
            picture->mm = MM_TEXT;
            picture->hMF = CloseMetaFile(dc);
        }
        GlobalUnlock(block.get());
        const auto size = clipboardDataSize(CF_METAFILEPICT, block.get());
        QVERIFY(size > sizeof(METAFILEPICT));
        copy = duplicateClipboardData(CF_METAFILEPICT, block.get());
        QVERIFY(copy && copy.get() != block.get());
        block.reset();
        QCOMPARE(clipboardDataSize(CF_METAFILEPICT, copy.get()), size);

        const auto palette = GetStockObject(DEFAULT_PALETTE);
        copy = duplicateClipboardData(CF_PALETTE, palette);
        QVERIFY(copy && copy.get() != palette);
        QVERIFY(clipboardDataSize(CF_PALETTE, copy.get()) > 0);
    }
#endif

    void windowsDelayedClipboard()
    {
        using WindowsSelection::Failure;
        struct Clipboard {
            quint32 sequence = 12, current = sequence, owner = 7;
            int reads = 0, restores = 0;
            std::function<QString()> render;
            bool unchanged() const { return current == sequence && owner == 7; }
            quint32 writer() const { return owner; }
            quint32 currentSequence() const { return current; }
            QString text() { ++reads; return render(); }
            bool restored = true;
            bool restore() { ++restores; return restored; }
        } clipboard;
        auto failure = Failure::no_selection;
        const auto poll = [&] { return WindowsSelection::pollCopy(clipboard, {24, 42}, true, failure); };
        QVERIFY(!poll());
        QCOMPARE(clipboard.reads, 0);

        // The source takes ownership before rendering. Never use stale text.
        clipboard.owner = 42;
        clipboard.render = [] { return QStringLiteral("old"); };
        QVERIFY(!poll());
        QCOMPARE(clipboard.reads, 1);
        QCOMPARE(clipboard.restores, 0);
        clipboard.render = [&] { ++clipboard.current; return QString{}; };
        QVERIFY(!poll());
        QCOMPARE(clipboard.restores, 0);
        clipboard.render = [&] { ++clipboard.current; return QStringLiteral("selection"); };
        QCOMPARE(poll().value_or(QString{}), "selection");
        QCOMPARE(clipboard.restores, 1);

        // A competing writer must win, including during delayed rendering.
        clipboard.render = [&] { clipboard.owner = 75; return QStringLiteral("unrelated"); };
        QCOMPARE(poll().value_or("pending"), "");
        QVERIFY(failure == Failure::clipboard_changed);
        const int reads = clipboard.reads;
        QCOMPARE(poll().value_or("pending"), "");
        QVERIFY(failure == Failure::clipboard_other_writer);
        QCOMPARE(clipboard.reads, reads);
        QCOMPARE(clipboard.restores, 1);

        clipboard.owner = 24;
        clipboard.render = [] { return QStringLiteral("host"); };
        clipboard.sequence = 0;
        QCOMPARE(poll().value_or("pending"), "");
        QVERIFY(failure == Failure::clipboard_changed);
        clipboard.sequence = 12;
        clipboard.current = 0;
        QCOMPARE(poll().value_or("pending"), "");
        QVERIFY(failure == Failure::clipboard_changed);
        QCOMPARE(clipboard.restores, 1);
        clipboard.current = 15;
        clipboard.restored = false;
        QCOMPARE(poll().value_or("pending"), "");
        QVERIFY(failure == Failure::clipboard_restore);
        QCOMPARE(clipboard.restores, 2);
    }

    void windowsClipboardSource()
    {
        using WindowsSelection::CopySource;
        const CopySource editor{24, 42};
        QVERIFY(editor.accepts(24));
        QVERIFY(editor.accepts(42));
        QVERIFY(!editor.accepts(75));
        QVERIFY(!editor.accepts(0));
        const CopySource missingFocus{24, 0};
        QVERIFY(!missingFocus.accepts(24));
    }

    void windowsClipboardErrors()
    {
        using WindowsSelection::Failure;
        using WindowsSelection::errorId;
        QCOMPARE(errorId(Failure::clipboard_busy), "error.clipboardBusy");
        QCOMPARE(errorId(Failure::clipboard_unsupported), "error.clipboardUnsupported");
        QCOMPARE(errorId(Failure::clipboard_unreadable), "error.clipboardBackup");
        QCOMPARE(errorId(Failure::clipboard_backup), "error.clipboardBackup");
        QCOMPARE(errorId(Failure::clipboard_too_large), "error.clipboardTooLarge");
        QCOMPARE(errorId(Failure::clipboard_restore), "error.clipboardRestore");
        QCOMPARE(errorId(Failure::copy_timeout), "error.windowsSelection");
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
