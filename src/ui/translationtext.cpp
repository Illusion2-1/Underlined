#include "translationtext.h"
#include <QGuiApplication>
#include <QPainter>
#include <QQuickWindow>
#include <algorithm>

namespace {
const QColor ink("#17182b");
const QColor lightInk("#a9abba");
}

TranslationText::TranslationText(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    clock.start();
    layout.setCacheEnabled(true);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    connect(this, &QQuickItem::widthChanged, this, &TranslationText::layoutText);
    connect(this, &QQuickItem::yChanged, this, [this] { update(); });
}

qreal TranslationText::deviceScale() const
{
    // On Wayland a screen can report 2 while the window renders at e.g. 1.7.
    return window() ? window()->effectiveDevicePixelRatio() : 1;
}

void TranslationText::itemChange(ItemChange change, const ItemChangeData &data)
{
    QQuickPaintedItem::itemChange(change, data);
    if (change == ItemSceneChange || change == ItemDevicePixelRatioHasChanged)
        emit deviceScaleChanged();
}

void TranslationText::display(const QString &text, bool animate)
{
    if (animate) {
        if (reveal.starts.isEmpty())
            reveal = {};
        reveal.revise(text, clock.elapsed());
    } else {
        reveal = {text, {}};
    }
    layoutText();
    advance();
    emit textChanged();
}

void TranslationText::advance()
{
    now = clock.elapsed();
    const bool active = reveal.active(now);
    if (running != active) {
        running = active;
        emit animatingChanged();
    }
    // Keep time for offscreen glyphs, but only repaint if the last visible
    // frame still contained an animation. Layout and scrolling update separately.
    if (viewportAnimating)
        update();
}

void TranslationText::layoutText()
{
    if (width() <= 0 || reveal.text.isEmpty()) {
        layout.setText({});
        layout.clearLayout();
        setImplicitHeight(0);
        update();
        return;
    }
    auto font = QGuiApplication::font();
    font.setPixelSize(17);
    layout.setFont(font);
    auto plain = reveal.text;
    layout.setText(plain.replace('\n', QChar::LineSeparator));
    qreal top = 0;
    layout.beginLayout();
    while (true) {
        auto line = layout.createLine();
        if (!line.isValid())
            break;
        line.setLineWidth(width());
        line.setPosition({0, top});
        top += line.height() * 1.35;
    }
    layout.endLayout();
    setImplicitHeight(qCeil(top));
    update();
}

void TranslationText::paint(QPainter *painter)
{
    // Qt rounds the backing texture to whole pixels. Keep glyphs at the window's
    // scale instead of stretching them differently as the viewport changes size.
    if (window()) {
        const auto scale = deviceScale();
        const auto transform = painter->deviceTransform();
        painter->scale(scale / transform.m11(), scale / transform.m22());
    }
    // The texture covers the viewport, even for very long translations.
    painter->translate(0, -y());
    painter->setPen(ink);
    viewportAnimating = false;
    for (int i = 0; i < layout.lineCount(); ++i) {
        const auto line = layout.lineAt(i);
        if (line.y() > y() + height())
            break;
        if (line.y() + line.height() + 6 < y())
            continue;
        const auto active = [this](qreal start) { return now - start < TextReveal::delay + TextReveal::rise; };
        if (!running || std::none_of(reveal.starts.cbegin() + line.textStart(),
                                     reveal.starts.cbegin() + line.textStart() + line.textLength(), active)) {
            line.draw(painter, {});
            continue;
        }
        viewportAnimating = true;
        const auto runs = line.glyphRuns(-1, -1, QTextLayout::DefaultRetrievalFlags | QTextLayout::RetrieveStringIndexes);
        for (const auto &run : runs)
            drawRun(*painter, line, run);
    }
}

void TranslationText::drawRun(QPainter &painter, const QTextLine &line, const QGlyphRun &run) const
{
    // Both layers use the very same shaped glyphs, including ligatures and RTL.
    auto indexes = run.stringIndexes();
    const auto glyphs = run.glyphIndexes();
    const auto positions = run.positions();
    if (positions.isEmpty())
        return;
    // A font fallback within a script (e.g. CJK punctuation) can report the
    // script's first index for every glyph. Recover those positions from the line.
    if (indexes.size() != positions.size() || indexes.first() == indexes.last()) {
        indexes.resize(positions.size());
        for (int i = 0; i < positions.size(); ++i) {
            const auto at = line.xToCursor(positions[i].x() + 0.5, QTextLine::CursorOnCharacter);
            indexes[i] = qBound(0, at, int(reveal.starts.size()) - 1);
        }
    }
    QGlyphRun group;
    group.setRawFont(run.rawFont());
    group.setFlags(run.flags());
    for (int first = 0, end; first < indexes.size(); first = end) {
        const auto start = reveal.starts.at(indexes[first]);
        const auto age = now - start;
        const bool settled = age >= TextReveal::delay + TextReveal::rise;
        end = first + 1;
        while (end < indexes.size()) {
            const auto other = reveal.starts.at(indexes[end]);
            if (other != start && !(settled && now - other >= TextReveal::delay + TextReveal::rise))
                break;
            ++end;
        }
        if (age < 0)
            continue;
        group.setRawData(glyphs.constData() + first, positions.constData() + first, end - first);
        if (settled) {
            painter.drawGlyphRun({}, group);
            continue;
        }
        const auto t = qMax(0., (age - TextReveal::delay) / TextReveal::rise);
        const auto opacity = t * t * (3 - 2 * t);
        painter.setPen(lightInk);
        painter.setOpacity(1 - opacity);
        painter.drawGlyphRun({}, group);
        painter.setPen(ink);
        painter.setOpacity(opacity);
        painter.drawGlyphRun({0, 4.5 * (1 - t) * (1 - t)}, group);
        painter.setOpacity(1);
    }
}
