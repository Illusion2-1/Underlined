#include "screencapture.h"
#include "core/log.h"
#include "desktop/desktop.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QCursor>
#include <QGuiApplication>
#include <QMetaEnum>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <utility>

void ScreenCapture::start(quint64 next, CaptureMode requested, const QString &ocrLanguages)
{
    cancel();
    id = next;
    mode = requested;
    languages = ocrLanguages;
    operation = new QObject(this);
    output = Desktop::activeScreen();
    if (!output) {
        Log::write(Log::Warning, "capture.no_screen", {{"session", qint64(id)}});
        return emit cancelled(id);
    }
    connect(output, &QObject::destroyed, operation, [this] {
        Log::write(Log::Warning, "capture.screen_lost", {{"session", qint64(id)}});
        emit cancelled(id);
    });
    dragging = true;
    if (mode == CaptureMode::Text && watchText()) {
        native = true;
        Log::write(Log::Debug, "capture.native", {{"session", qint64(id)}});
        QTimer::singleShot(15000, operation, [this] {
            if (awaitingSelection()) {
                Log::write(Log::Info, "capture.selection_timeout", {{"session", qint64(id)}});
                emit cancelled(id);
            }
        });
        return;
    }
    Log::write(Log::Debug, "capture.overlay", {{"session", qint64(id)},
               {"backend", mode == CaptureMode::Text ? "accessibility" : "tesseract"}});
    emit selecting(mode == CaptureMode::Ocr);
}

bool ScreenCapture::watchText()
{
#ifdef Q_OS_LINUX
    const auto selection = Desktop::watchSelection(operation, output, [this](QPoint point, TextResult result) {
        if (!awaitingSelection())
            return;
        dragging = false;
        emit selectionEnded();
        emit reading(id, point);
        complete(std::move(result));
    });
    if (selection == Desktop::SelectionMode::Range)
        return false;
    if (selection == Desktop::SelectionMode::Native)
        emit nativeHint();
#elif defined(Q_OS_WIN)
    if (QGuiApplication::platformName() == "offscreen")
        return false;
    // Leave mouse and keyboard focus in the source application for native selection.
    auto *timer = new QTimer(operation);
    connect(timer, &QTimer::timeout, operation, [this, timer, down = false, start = QPoint{}]() mutable {
        const auto buttons = Desktop::pointerButtons();
        if (buttons.testFlag(Qt::RightButton))
            return emit cancelled(id);
        const auto position = QCursor::pos() - output->geometry().topLeft();
        if (buttons.testFlag(Qt::LeftButton)) {
            if (!down)
                start = position;
            down = true;
        } else if (down) {
            timer->stop();
            emit selectionEnded();
            select(start, position);
        }
    });
    timer->start(16);
    emit nativeHint();
#endif
    return true;
}

void ScreenCapture::cancel()
{
    dragging = false;
    native = false;
    if (auto *work = std::exchange(operation, nullptr)) {
        if (auto *process = work->findChild<QProcess *>()) {
            process->disconnect(work);
            process->kill();
        }
        delete work;
    }
}

void ScreenCapture::select(QPoint a, QPoint b)
{
    if (!dragging || !output)
        return;
    dragging = false;
    const auto bounds = QRect(QPoint(), output->size());
    const bool inBounds = bounds.contains(a) && bounds.contains(b);
    if (!inBounds || (a - b).manhattanLength() < 4) {
        Log::write(Log::Debug, "capture.selection_ignored", {{"session", qint64(id)},
                   {"reason", inBounds ? "too_short" : "out_of_bounds"}});
        return emit cancelled(id);
    }
    emit reading(id, output->geometry().topLeft() + b);
    // Let the compositor remove our surface before hit-testing or grabbing pixels.
    QTimer::singleShot(120, operation, [this, a, b] { read(a, b); });
}

void ScreenCapture::read(QPoint a, QPoint b)
{
    if (mode == CaptureMode::Text) {
        const auto native = [this](QPoint point) {
#ifdef Q_OS_WIN
            point *= output->devicePixelRatio();
#endif
            return point + output->geometry().topLeft();
        };
        const auto start = native(a), end = native(b);
        return run(QCoreApplication::applicationFilePath(),
                   {"--read-range", QString::number(start.x()), QString::number(start.y()),
                    QString::number(end.x()), QString::number(end.y())}, {});
    }
    const auto rect = QRect(a, b).normalized();
    if (rect.width() < 5 || rect.height() < 5)
        return fail("error.area");
    Log::write(Log::Debug, "capture.screenshot_requested", {{"session", qint64(id)}});
    Desktop::screenshot(operation, output, rect, [this](QImage image) { recognize(image); });
}

void ScreenCapture::recognize(const QImage &image)
{
    if (image.isNull())
        return fail("error.screen");
    const auto path = QStandardPaths::findExecutable("tesseract");
    if (path.isEmpty())
        return fail("error.tesseract");
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    const auto prepared = image.height() < 100 ? image.scaledToHeight(image.height() * 2, Qt::SmoothTransformation)
                                               : image;
    if (!prepared.save(&buffer, "PNG"))
        return fail("error.image");
    run(path, {"stdin", "stdout", "-l", languages, "--psm", "6"}, buffer.data());
}

void ScreenCapture::run(const QString &program, const QStringList &args, const QByteArray &input)
{
    auto *process = new QProcess(operation);
    auto env = QProcessEnvironment::systemEnvironment();
    env.remove("OPENAI_API_KEY");
    env.remove("GEMINI_API_KEY");
    env.remove("DEEPL_AUTH_KEY");
    process->setProcessEnvironment(env);
    const bool ocr = mode == CaptureMode::Ocr;
    Log::write(Log::Debug, "capture.reader_started", {{"session", qint64(id)}, {"ocr", ocr}});
    connect(process, &QProcess::errorOccurred, operation, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            fail("error.reader");
    });
    connect(process, &QProcess::finished, operation, [this, process, ocr](int code, QProcess::ExitStatus status) {
        const auto text = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
        QJsonObject fields{{"session", qint64(id)}, {"code", code},
                           {"crashed", status == QProcess::CrashExit}, {"empty", text.isEmpty()}};
#ifdef Q_OS_WIN
        if (!ocr && status == QProcess::NormalExit && code != 0) {
            if (const auto *reason = QMetaEnum::fromType<WindowsSelection::Failure>().valueToKey(code))
                fields["reason"] = reason;
        }
#endif
        Log::write(Log::Debug, "capture.reader_exit", fields);
        if (code == 0 && status == QProcess::NormalExit && !text.isEmpty())
            return complete(text);
        if (ocr)
            return fail("error.ocr");
#ifdef Q_OS_WIN
        fail(status == QProcess::NormalExit ? WindowsSelection::errorId(WindowsSelection::Failure(code))
                                            : "error.windowsSelection");
#else
        fail("error.accessibility");
#endif
    });
    QTimer::singleShot(ocr ? 15000 : 4000, process, [process, session = qint64(id)] {
        if (process->state() != QProcess::NotRunning) {
            Log::write(Log::Warning, "capture.reader_timeout", {{"session", session}});
            process->kill();
        }
    });
    process->start(program, args);
    if (!input.isEmpty())
        process->write(input);
    process->closeWriteChannel();
}

void ScreenCapture::fail(const char *errorId)
{
    Log::write(Log::Warning, "capture.reader_failed", {{"session", qint64(id)}, {"reason", errorId}});
    complete(tl::make_unexpected(qtTrId(errorId)));
}

void ScreenCapture::complete(TextResult result)
{
    if (auto *finishedWork = std::exchange(operation, nullptr)) {
        finishedWork->deleteLater();
        emit finished(id, std::move(result));
    }
}
