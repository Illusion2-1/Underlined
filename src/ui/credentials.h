#pragma once

#include "core/ports/credentialstore.h"
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <functional>
#include <memory>
#include <optional>
#include <tl/expected.hpp>

struct ApiCatalog;

// The vault contains a single JSON item. Only successfully written values replace its snapshot.
class Credentials final : public QObject
{
    Q_OBJECT
public:
    using Keys = QHash<QString, QString>;
    using Result = tl::expected<Keys, QString>;

    struct Changes {
        Keys supplied;
        QStringList removed;
        std::optional<bool> remember;

        static Changes fromForm(const QVariantMap &values);
    };

    Credentials(const ApiCatalog &catalog, std::shared_ptr<CredentialStore> vault);
    bool available() const { return bool(vault); }
    bool needsLoad() const { return vault && !loaded; }
    bool busy() const { return working; }
    Keys initialKeys() const;
    bool managed(const QString &name, const QString &value) const;
    bool stored(const QString &name, const QString &value) const;

    void load(std::function<void()> finished);
    void update(Keys keys, const Changes &changes, std::function<void(Result)> finished);

signals:
    void keysLoaded();
    void busyChanged();

private:
    void setBusy(bool busy);

    std::shared_ptr<CredentialStore> vault;
    Keys environment;
    QJsonObject storedKeys;
    bool loaded = false;
    bool working = false;
};
