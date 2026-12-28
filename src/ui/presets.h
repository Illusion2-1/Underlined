#pragma once

#include <QVariant>

struct ApiCatalog;
class Languages;

namespace Presets {
// Both sources produce non-secret drafts for the settings form. An empty draft is invalid.
QVariantList bundled(const ApiCatalog &catalog, const Languages &languages,
                     const QString &path = QStringLiteral(":/presets.json"));
QVariantMap fromLink(const QString &link, const ApiCatalog &catalog, const Languages &languages);
}
