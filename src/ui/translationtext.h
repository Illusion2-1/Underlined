#pragma once

#include "textreveal.h"
#include <QElapsedTimer>
#include <QQuickPaintedItem>
#include <QTextLayout>
#include <QtQml/qqmlregistration.h>

class TranslationText : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString text READ text NOTIFY textChanged)
    Q_PROPERTY(bool animating READ animating NOTIFY animatingChanged)
    Q_PROPERTY(bool mobile READ mobile WRITE setMobile NOTIFY mobileChanged)
    Q_PROPERTY(qreal deviceScale READ deviceScale NOTIFY deviceScaleChanged)
public:
    explicit TranslationText(QQuickItem *parent = nullptr);
    QString text() const { return reveal.text; }
    bool animating() const { return running; }
    bool mobile() const { return touch; }
    qreal deviceScale() const;
    void setMobile(bool value);
    Q_INVOKABLE void display(const QString &text, bool animate);
    Q_INVOKABLE void advance();
    void paint(QPainter *painter) override;

signals:
    void textChanged();
    void animatingChanged();
    void mobileChanged();
    void deviceScaleChanged();

private:
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    void layoutText();
    void drawRun(QPainter &painter, const QTextLine &line, const QGlyphRun &run) const;
    TextReveal reveal;
    QTextLayout layout;
    QElapsedTimer clock;
    qint64 now = 0;
    bool running = false;
    bool touch = false;
};
