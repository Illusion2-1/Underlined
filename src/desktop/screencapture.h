#pragma once

#include "core/ports/capture.h"
#include <QPointer>
#include <QScreen>

class ScreenCapture final : public Capture
{
    Q_OBJECT
public:
    ~ScreenCapture() override { cancel(); }
    void start(quint64 id, CaptureMode mode, const QString &languages) override;
    void cancel() override;
    void select(QPoint from, QPoint to);
    bool awaitingSelection() const { return native && dragging; }
    QScreen *screen() const { return output; }
signals:
    void selecting(bool ocr);
    void nativeHint();
    void selectionEnded();
private:
    bool watchText();
    void read(QPoint a, QPoint b);
    void recognize(const QImage &image);
    void run(const QString &program, const QStringList &args, const QByteArray &input);
    void fail(const char *errorId);
    void complete(TextResult result);

    quint64 id = 0;
    CaptureMode mode = CaptureMode::Text;
    QString languages;
    QPointer<QScreen> output;
    QObject *operation = nullptr;
    bool dragging = false;
    bool native = false;
};
