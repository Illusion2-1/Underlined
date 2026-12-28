#include "desktop/desktop.h"
#include "core/log.h"
#include <QCursor>
#include <QGuiApplication>
#include <QPixmap>
#include <QTimer>
#include <QUuid>
#include <QtDBus>

namespace {
constexpr auto service = "org.freedesktop.portal.Desktop";
constexpr auto path = "/org/freedesktop/portal/desktop";
constexpr auto shortcuts = "org.freedesktop.portal.GlobalShortcuts";
constexpr auto request = "org.freedesktop.portal.Request";
using Binding = std::pair<QString, QVariantMap>;
using Bindings = QList<Binding>;

QString token()
{
    return "underlined" + QUuid::createUuid().toString(QUuid::Id128);
}

class PortalRequest final : public QObject
{
    Q_OBJECT
public:
    using Callback = std::function<void(QVariantMap)>;
    PortalRequest(QObject *parent, QString interface, QString method, QVariantList args,
                  QVariantMap options, Callback onReply)
        : QObject(parent), operation(method), callback(std::move(onReply))
    {
        // Subscribe before making the call. A portal may reply immediately.
        auto bus = QDBusConnection::sessionBus();
        Log::write(Log::Debug, "portal.requested", {{"operation", operation}, {"bus_connected", bus.isConnected()}});
        const auto id = token();
        handle = QString("/org/freedesktop/portal/desktop/request/%1/%2")
                     .arg(bus.baseService().mid(1).replace('.', '_'), id);
        bus.connect(service, handle, request, "Response", this, SLOT(response(uint,QVariantMap)));
        options.insert("handle_token", id);
        args << options;
        auto call = QDBusMessage::createMethodCall(service, path, interface, method);
        call.setArguments(args);
        auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
            if (watcher->isError())
                response(2, {});
        });
        QTimer::singleShot(120000, this, [this] {
            // Keep the handle so the destructor closes the timed-out portal request.
            if (callback) {
                Log::write(Log::Warning, "portal.timeout", {{"operation", operation}});
                deleteLater();
                auto done = std::exchange(callback, {});
                done({});
            }
        });
    }
    ~PortalRequest() override
    {
        if (!handle.isEmpty())
            QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(service, handle, request, "Close"));
    }
private slots:
    void response(uint code, QVariantMap data)
    {
        if (!callback)
            return;
        Log::write(code > 1 ? Log::Warning : Log::Debug, "portal.response",
                   {{"operation", operation}, {"code", int(code)}});
        handle.clear();
        deleteLater();
        auto done = std::exchange(callback, {});
        done(code == 0 ? data : QVariantMap{});
    }
private:
    QString operation;
    QString handle;
    Callback callback;
};

class PortalShortcuts final : public Shortcuts
{
    Q_OBJECT
public:
    explicit PortalShortcuts(QObject *parent) : Shortcuts(parent) {}
    ~PortalShortcuts() override
    {
        if (!session.path().isEmpty())
            QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
                service, session.path(), "org.freedesktop.portal.Session", "Close"));
    }

    QString editor() const override { return "portal"; }
    bool configure() override
    {
        if (session.path().isEmpty())
            return false;
        auto message = QDBusMessage::createMethodCall(service, path, shortcuts, "ConfigureShortcuts");
        message.setArguments({QVariant::fromValue(session), QString(), QVariantMap{}});
        auto *reply = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
        connect(reply, &QDBusPendingCallWatcher::finished, this, [this, reply] {
            reply->deleteLater();
            if (reply->isError())
                emit configurationFailed();
        });
        return true;
    }

    void bind() override
    {
        qDBusRegisterMetaType<Binding>();
        qDBusRegisterMetaType<Bindings>();
        auto bus = QDBusConnection::sessionBus();
        bus.connect(service, path, shortcuts, "Activated", this, SLOT(pressed(QDBusObjectPath,QString)));
        bus.connect(service, path, shortcuts, "ShortcutsChanged", this, SLOT(changed(QDBusObjectPath,Bindings)));
        new PortalRequest(this, shortcuts, "CreateSession", {}, {{"session_handle_token", token()}},
                          [this](QVariantMap data) {
            const auto handle = data.value("session_handle").toString();
            if (handle.isEmpty())
                return report({});
            session = QDBusObjectPath(handle);
            const Bindings wanted{
                {"text", {{"description", qtTrId("capture.text")}, {"preferred_trigger", "CTRL+ALT+z"}}},
                {"ocr", {{"description", qtTrId("capture.ocr")}, {"preferred_trigger", "CTRL+ALT+x"}}}
            };
            new PortalRequest(this, shortcuts, "BindShortcuts",
                              {QVariant::fromValue(session), QVariant::fromValue(wanted), QString()}, {},
                              [this](QVariantMap result) {
                report(qdbus_cast<Bindings>(result.value("shortcuts")));
            });
        });
    }
private slots:
    void pressed(QDBusObjectPath id, QString action)
    {
        if (id == session && (action == "text" || action == "ocr"))
            emit activated(action == "text" ? CaptureMode::Text : CaptureMode::Ocr);
    }
    void changed(QDBusObjectPath id, Bindings items)
    {
        if (id == session)
            report(items);
    }
private:
    void report(const Bindings &items)
    {
        QMap<QString, QString> labels;
        for (const auto &[id, details] : items) {
            const auto label = details.value("trigger_description").toString();
            if (!label.isEmpty())
                labels.insert(id, label);
        }
        emit bindings(labels.value("text"), labels.value("ocr"),
                      labels.size() == 2 ? "shortcuts.enabled" : "shortcuts.permission");
    }
    QDBusObjectPath session;
};
}

Shortcuts *createKdeShortcuts(QObject *parent);

Shortcuts *Shortcuts::create(QObject *parent)
{
    if (qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':').contains("KDE", Qt::CaseInsensitive)
        && !qEnvironmentVariableIsSet("FLATPAK_ID") && !qEnvironmentVariableIsSet("SNAP"))
        return createKdeShortcuts(parent);
    return new PortalShortcuts(parent);
}

QScreen *Desktop::activeScreen()
{
    if (QGuiApplication::platformName().startsWith("wayland") &&
        qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("KDE")) {
        const auto call = QDBusMessage::createMethodCall("org.kde.KWin", "/KWin", "org.kde.KWin", "activeOutputName");
        QDBusReply<QString> active = QDBusConnection::sessionBus().call(call, QDBus::Block, 150);
        for (auto *screen : QGuiApplication::screens())
            if (screen->name() == active.value())
                return screen;
    }
    auto *screen = QGuiApplication::screenAt(QCursor::pos());
    return screen ? screen : QGuiApplication::primaryScreen();
}

void Desktop::screenshot(QObject *context, QScreen *screen, QRect rect, ImageCallback done)
{
    if (!QGuiApplication::platformName().startsWith("wayland")) {
        done(screen->grabWindow(0, rect.x(), rect.y(), rect.width(), rect.height()).toImage());
        return;
    }
    const auto desktop = screen->virtualGeometry();
    rect.translate(screen->geometry().topLeft() - desktop.topLeft());
    new PortalRequest(context, "org.freedesktop.portal.Screenshot", "Screenshot", {QString()},
                      {{"interactive", false}}, [rect, desktop, done](QVariantMap data) {
        const QUrl url(data.value("uri").toString());
        QImage image;
        if (url.isLocalFile())
            image.load(url.toLocalFile());
        // A user-selected window or a single monitor is not the expected desktop.
        // Avoid sending text from a different area if the portal changed the frame.
        if (image.isNull() || qAbs(qreal(image.width()) / desktop.width()
                                    - qreal(image.height()) / desktop.height()) > 0.01)
            return done({});
        const QRect crop = scaleCrop(rect, desktop.size(), image.size());
        done(crop.isEmpty() ? QImage{} : image.copy(crop));
    });
}

#include "linuxdesktop.moc"
