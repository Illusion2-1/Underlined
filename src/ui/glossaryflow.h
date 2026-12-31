#pragma once

#include "core/domain/glossary.h"
#include <QUrl>
#include <QVariantMap>
#include <optional>

class GlossaryService;
class Languages;

// A preview belongs to the editor, not to the active glossary or its repository.
class GlossaryFlow final
{
public:
    GlossaryFlow(GlossaryService &terms, const Languages &languages) : terms(terms), languages(languages) {}
    QVariantMap preview(const QUrl &file);
    void discard() { pending.reset(); }
    bool save(int id, const QString &name, const QString &description, int threshold,
              const QString &model, const QString &effort, const QString &rules, bool importing, int contextSource = 0);
    QUrl exportUrl() const;
    QString exportTo(const QUrl &file) const;

private:
    GlossaryService &terms;
    const Languages &languages;
    std::optional<QList<SharedTerm>> pending;
};
