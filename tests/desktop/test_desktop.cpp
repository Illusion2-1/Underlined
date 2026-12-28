#include "desktop/desktop.h"
#include "desktop/importlinks.h"
#include "desktop/screencapture.h"
#include <QFileOpenEvent>
#include <QPainter>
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
        ImportLinks sender;
        QVERIFY(sender.forwardOrListen(link));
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

QTEST_MAIN(Tests)
#include "test_desktop.moc"
