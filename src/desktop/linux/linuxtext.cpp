#include <atspi/atspi.h>
#include "desktop/desktop.h"
#include <climits>
#include <memory>

namespace {
template<class T>
auto adopt(T *object)
{
    return std::unique_ptr<T, decltype(&g_object_unref)>(object, g_object_unref);
}

// Some Qt editors expose character rectangles but return -1 for GetOffsetAtPoint.
// For left-to-right layouts, locate a matching glyph in O(log n) bounded IPC calls.
int offset(AtspiText *text, QPoint point)
{
    constexpr auto coords = ATSPI_COORD_TYPE_SCREEN;
    const int hit = atspi_text_get_offset_at_point(text, point.x(), point.y(), coords, nullptr);
    if (hit >= 0)
        return hit;
    int lo = 0, hi = atspi_text_get_character_count(text, nullptr);
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        std::unique_ptr<AtspiRect, decltype(&g_free)> glyph(
            atspi_text_get_character_extents(text, mid, coords, nullptr), g_free);
        if (!glyph || glyph->height <= 0)
            break;
        const QRect rect(glyph->x, glyph->y, glyph->width, glyph->height);
        if (rect.contains(point))
            return mid;
        if (point.y() < rect.top() || (point.y() <= rect.bottom() && point.x() < rect.left()))
            hi = mid;
        else
            lo = mid + 1;
    }
    return -1;
}

// Never search through obscured windows for a plausible string.
QString hitTest(AtspiAccessible *node, QPoint from, QPoint to, int depth)
{
    if (!node || depth > 48 || atspi_accessible_get_role(node, nullptr) == ATSPI_ROLE_PASSWORD_TEXT)
        return {};
    auto text = adopt(atspi_accessible_get_text_iface(node));
    if (text) {
        int a = offset(text.get(), from);
        int b = offset(text.get(), to);
        if (a > b)
            std::swap(a, b);
        if (a >= 0 && b >= a && b < INT_MAX) {
            auto *value = atspi_text_get_text(text.get(), a, b + 1, nullptr);
            const auto selected = QString::fromUtf8(value);
            g_free(value);
            if (!selected.trimmed().isEmpty())
                return selected;
        }
    }
    auto component = adopt(atspi_accessible_get_component_iface(node));
    if (!component)
        return {};
    auto child = adopt(atspi_component_get_accessible_at_point(
        component.get(), from.x(), from.y(), ATSPI_COORD_TYPE_SCREEN, nullptr));
    return child.get() == node ? QString{} : hitTest(child.get(), from, to, depth + 1);
}

QString activeText(QPoint from, QPoint to)
{
    auto desktop = adopt(atspi_get_desktop(0));
    if (!desktop)
        return {};
    const int apps = atspi_accessible_get_child_count(desktop.get(), nullptr);
    for (int i = 0; i < apps; ++i) {
        auto app = adopt(atspi_accessible_get_child_at_index(desktop.get(), i, nullptr));
        if (!app)
            continue;
        const int windows = atspi_accessible_get_child_count(app.get(), nullptr);
        for (int j = 0; j < windows; ++j) {
            auto window = adopt(atspi_accessible_get_child_at_index(app.get(), j, nullptr));
            if (!window)
                continue;
            auto state = adopt(atspi_accessible_get_state_set(window.get()));
            if (state && atspi_state_set_contains(state.get(), ATSPI_STATE_ACTIVE))
                return hitTest(window.get(), from, to, 0);
        }
    }
    return {};
}
}

QString Desktop::textBetween(QPoint start, QPoint end)
{
    if (atspi_init() != 0)
        return {};
    atspi_set_timeout(300, 500);
    const auto result = activeText(start, end);
    atspi_exit();
    return result;
}
