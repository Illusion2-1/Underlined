#include "textreveal.h"
#include <QTextBoundaryFinder>
#include <algorithm>

namespace {
QList<QStringView> clusters(const QString &text)
{
    QList<QStringView> result;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    for (int start = 0, end; (end = finder.toNextBoundary()) >= 0; start = end)
        result.append(QStringView(text).sliced(start, end - start));
    return result;
}

// Match unchanged islands between edits with Myers' shortest edit script. Bound
// work for wholesale rewrites, where keeping the shared ends is sufficient.
template<class Match>
void matchEdits(const QList<QStringView> &old, const QList<QStringView> &next, Match keep)
{
    int left = 0, n = old.size(), m = next.size();
    while (left < n && left < m && old[left] == next[left]) {
        keep(left, left);
        ++left;
    }
    while (n > left && m > left && old[n - 1] == next[m - 1])
        keep(--n, --m);
    constexpr int limit = 256;
    if (left == n || left == m || qAbs(n - m) > limit)
        return;

    // For each edit distance, store the furthest old-text position on diagonal x-y.
    const int center = limit + 1;
    QList<int> frontier(2 * limit + 3, left);
    QList<QList<int>> history;
    const auto previous = [](const QList<int> &row, int d, int k) {
        return k == -d || (k != d && row[center + k - 1] < row[center + k + 1]) ? k + 1 : k - 1;
    };
    for (int d = 0; d <= limit; ++d) {
        history.append(frontier);
        for (int k = -d; k <= d; k += 2) {
            const int from = previous(frontier, d, k);
            int x = frontier[center + from] + (from < k);
            int y = x - k;
            while (x < n && y < m && old[x] == next[y]) {
                ++x;
                ++y;
            }
            frontier[center + k] = x;
            if (x < n || y < m)
                continue;
            for (int step = d; step > 0; --step) {
                const auto &row = history.at(step);
                const int diagonal = previous(row, step, x - y);
                const int px = row[center + diagonal], py = px - diagonal;
                while (x > px && y > py)
                    keep(--x, --y);
                x = px;
                y = py;
            }
            return;
        }
    }
}
}

void TextReveal::revise(const QString &next, qint64 now)
{
    if (text == next)
        return;
    const auto parts = clusters(next);
    QList<qreal> times(next.size(), -1);
    if (next.startsWith(text)) {
        // Ordinary SSE appends never need a diff.
        std::copy(starts.cbegin(), starts.cend(), times.begin());
    } else {
        const auto old = clusters(text);
        matchEdits(old, parts, [&](int i, int j) {
            const auto from = old[i].data() - text.constData();
            const auto to = parts[j].data() - next.constData();
            times[to] = starts[from];
        });
    }

    // Only reschedule letters that have not appeared yet. Even a large single
    // network burst should be readable within a fraction of a second.
    int pending = 0;
    qreal latest = -1000;
    for (auto part : parts) {
        const auto start = times.at(part.data() - next.constData());
        if (start < 0 || start > now)
            ++pending;
        else
            latest = qMax(latest, start);
    }
    const auto step = qMin(24., 620. / qMax(1, pending));
    qreal cursor = qMax(qreal(now), latest + step);
    for (auto part : parts) {
        const auto at = part.data() - next.constData();
        auto start = times.at(at);
        if (start < 0 || start > now) {
            start = cursor;
            cursor += step;
        }
        std::fill_n(times.begin() + at, part.size(), start);
        latest = qMax(latest, start);
    }
    text = next;
    starts = std::move(times);
    lastStart = latest;
}
