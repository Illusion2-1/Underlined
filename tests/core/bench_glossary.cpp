#include "core/domain/glossary.h"
#include <QElapsedTimer>
#include <algorithm>
#include <cstdio>

namespace {
template<class Work>
double median(Work work)
{
    work();
    QList<qint64> samples;
    for (int i = 0; i < 9; ++i) {
        QElapsedTimer timer;
        timer.start();
        work();
        samples.append(timer.nsecsElapsed());
    }
    std::sort(samples.begin(), samples.end());
    return samples.at(4) / 1e6;
}
}

int main(int argc, char **argv)
{
    const int count = argc > 1 ? QByteArray(argv[1]).toInt() : 10000;
    if (count < 3)
        return 1;
    QList<GlossaryTerm> rows;
    for (int i = 0; i < count; ++i)
        rows.append({i + 1, QString("unit %1 sensor").arg(i), "传感器"});
    GlossarySnapshot book;
    book.active.id = 1;
    QElapsedTimer timer;
    timer.start();
    book.setEntries(rows);
    std::printf("%d terms, initial build %.3f ms\n", count, timer.nsecsElapsed() / 1e6);
    const auto sparse = QString("unit 0 sensors ") + QString("sample article. ").repeated(500);
    const auto measure = [&](const char *name, const QString &text) {
        qsizetype hits = 0;
        const auto ms = median([&] { hits = book.lookup(text).matches.size(); });
        std::printf("%s (%lld units, %lld hits) %.4f ms\n", name, qlonglong(text.size()), qlonglong(hits), ms);
    };
    measure("short", sparse.left(200));
    measure("long", sparse.left(8000));
    measure("miss", QString("unit unknown sensor ").repeated(400));
    measure("dense", QString("unit 1 sensor unit 2 sensors ").repeated(300).left(8000));
    measure("mixed", QString("🚀测试unit 0 sensorsとunit 1 sensor。").repeated(300).left(8000));
    const double references = median([&] { book.references("unit 0 sensors", {sparse.left(200)}); });
    std::printf("references %.3f ms\n", references);

    rows.last().translation = "new";
    const double rebuild = median([&] { book.setEntries(rows); });
    std::printf("rebuild %.3f ms\n", rebuild);

    // Spread initial letters and lengths so most offsets require several hash probes.
    for (int i = 0; i < count; ++i) {
        const auto initial = QChar('a' + i % 26);
        rows[i].source = QString(1 + (i / 26) % 30, initial) + QString::number(i);
    }
    book.setEntries(rows);
    measure("varied", QString("abcdefghijklmnopqrstuvwxyz ").repeated(300).left(8000));
}
