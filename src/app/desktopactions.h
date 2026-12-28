#pragma once

#include "desktop/desktop.h"
#include "desktop/screencapture.h"
#include <QWindow>

class Controller;

// The desktop shell owns native selection, shortcut and window behavior.
class DesktopActions final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList shortcuts READ shortcuts NOTIFY shortcutsChanged)
    Q_PROPERTY(QString shortcutEditor READ shortcutEditor CONSTANT)
    Q_PROPERTY(bool hasOcr READ hasOcr CONSTANT)
public:
    DesktopActions(Controller &controller, ScreenCapture &capture, Shortcuts &keys);
    QStringList shortcuts() const;
    bool hasOcr() const;
    QString shortcutEditor() const { return hotkeys.editor(); }
    Q_INVOKABLE void configureShortcuts();
    Q_INVOKABLE void begin(bool ocr);
    Q_INVOKABLE void showHint(QWindow *window);
    Q_INVOKABLE void showOverlay(QWindow *window);
    Q_INVOKABLE void select(QPoint from, QPoint to) { capture.select(from, to); }
    Q_INVOKABLE QRect place(QWindow *window, QSize size, QSize minimum, bool moved, QPoint delta, Qt::Edges edges);

signals:
    void shortcutsChanged();
    void shortcutConfigurationFailed();
    void nativeHint();
    void selectionEnded();
    void selecting(bool ocr);

private:
    Controller &controller;
    ScreenCapture &capture;
    Shortcuts &hotkeys;
    QStringList labels{"", "", "shortcuts.registering"};
};
