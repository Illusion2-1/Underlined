#pragma once

#include "core/ports/capture.h"
#include <QRectF>
#include <QUrl>

// Java owns the decoded bitmap. A preview token binds a crop to that exact image.
class AndroidInput final : public Capture
{
    Q_OBJECT
public:
    bool attach(); // True when a pending import takes precedence over first-run setup.
    void start(quint64 id, CaptureMode mode, const QString &languages) override;
    void cancel() override { activeRequest = 0; }

    Q_INVOKABLE void pick(bool camera);
    Q_INVOKABLE void pickGlossary(const QUrl &suggestion);
    Q_INVOKABLE void clearImage();
    Q_INVOKABLE void returnToSource();
    Q_INVOKABLE void translate(const QString &text);
    Q_INVOKABLE void crop(int token, QRectF area, bool direct);

signals:
    void importLink(QString link);
    void glossaryDocument(bool saving, QUrl file);
    void requested(CaptureMode mode);
    void received(QString text, int token, QString preview, bool external);
    void problem(QString message);
    void recognized(QString text);

private:
    QString selection;
    QRectF region;
    int imageToken = 0;
    quint64 activeRequest = 0;
    bool sendingImage = false;
};
