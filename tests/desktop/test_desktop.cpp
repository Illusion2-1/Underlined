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
        struct Node {
            QString text;
            Node *parent = nullptr;
            bool password = false;
        };
        struct Reader {
            bool readable(Node *node) const { return !node->password; }
            QString selectedText(Node *node) const { return node->text; }
            Node *parent(Node *node) const { return node->parent; }
            QString copy() { ++copies; return "copied"; }
            int copies = 0;
        } reader;
        Node document{"document"}, start{"native", &document}, end{"end"}, focus{"focused"};
        const auto read = [&] { return WindowsSelection::read(&start, &end, &focus, reader); };
        QCOMPARE(read(), "native");
        start.text = "  ";
        QCOMPARE(read(), "document");
        document.text.clear();
        QCOMPARE(read(), "end");
        end.text.clear();
        QCOMPARE(read(), "focused");
        QCOMPARE(reader.copies, 0);

        focus.text.clear();
        QCOMPARE(read(), "copied");
        QCOMPARE(reader.copies, 1);
        start.password = true;
        QVERIFY(read().isEmpty());
        start.password = false;
        document.password = true;
        QVERIFY(read().isEmpty());
        document.password = false;
        focus.password = true;
        QVERIFY(read().isEmpty());
        QVERIFY(WindowsSelection::read(&start, &end, static_cast<Node *>(nullptr), reader).isEmpty());
        QCOMPARE(reader.copies, 1);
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
