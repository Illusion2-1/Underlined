#include "desktop/desktop.h"
#include <QKeySequence>
#include <QProcess>
#include <QtDBus>

namespace {
constexpr auto service = "org.kde.kglobalaccel";
constexpr auto path = "/kglobalaccel";
constexpr auto interface = "org.kde.KGlobalAccel";
constexpr auto component = "Underlined";
constexpr auto componentInterface = "org.kde.kglobalaccel.Component";

// KGlobalAccel encodes each QKeySequence as a struct containing up to four chords.
struct Sequence { QList<int> keys; };
using Sequences = QList<Sequence>;
QDBusArgument &operator<<(QDBusArgument &arg, const Sequence &sequence)
{
    arg.beginStructure();
    arg << sequence.keys;
    arg.endStructure();
    return arg;
}
const QDBusArgument &operator>>(const QDBusArgument &arg, Sequence &sequence)
{
    arg.beginStructure();
    arg >> sequence.keys;
    arg.endStructure();
    return arg;
}

QString label(const Sequences &bindings)
{
    for (const auto &binding : bindings) {
        const auto &keys = binding.keys;
        if (keys.value(0))
            return QKeySequence(keys.value(0), keys.value(1), keys.value(2), keys.value(3))
                .toString(QKeySequence::NativeText);
    }
    return {};
}

class KdeShortcuts final : public Shortcuts
{
    Q_OBJECT
public:
    explicit KdeShortcuts(QObject *parent) : Shortcuts(parent)
    {
        qDBusRegisterMetaType<Sequence>();
        qDBusRegisterMetaType<Sequences>();
        auto *watch = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(watch, &QDBusServiceWatcher::serviceOwnerChanged, this,
                [this](const QString &, const QString &, const QString &owner) {
            if (!started)
                return;
            if (owner.isEmpty())
                emit bindings({}, {}, "shortcuts.failed");
            else
                bind();
        });
    }

    ~KdeShortcuts() override
    {
        // Keep the user's bindings in KCM, but release the global grabs on exit.
        for (const auto &id : labels.keys()) {
            auto message = QDBusMessage::createMethodCall(service, path, interface, "setInactive");
            message.setAutoStartService(false);
            message << QStringList{component, id, "Underlined", ""};
            bus.send(message);
        }
    }

    QString editor() const override { return "kde"; }
    bool configure() override
    {
        return QProcess::startDetached("kcmshell6", {"kcm_keys"})
            || QProcess::startDetached("systemsettings", {"kcm_keys"});
    }

    void bind() override
    {
        if (!started) {
            started = true;
            bus.connect(service, path, interface, "yourShortcutsChanged", this,
                        SLOT(changed(QStringList,Sequences)));
        }
        const bool text = registerAction("text", "capture.text", Qt::Key_Z);
        const bool ocr = registerAction("ocr", "capture.ocr", Qt::Key_X);
        QDBusReply<QDBusObjectPath> object = call("getComponent", {component});
        if (!object.isValid())
            return emit bindings({}, {}, "shortcuts.failed");
        const auto address = object.value().path();
        if (address != componentPath) {
            if (!componentPath.isEmpty())
                bus.disconnect(service, componentPath, componentInterface, "globalShortcutPressed",
                               this, SLOT(pressed(QString,QString)));
            if (!bus.connect(service, address, componentInterface, "globalShortcutPressed",
                             this, SLOT(pressed(QString,QString))))
                return emit bindings({}, {}, "shortcuts.failed");
            componentPath = address;
        }
        report(text && ocr);
    }

private slots:
    void pressed(QString app, QString id)
    {
        if (app == component && (id == "text" || id == "ocr"))
            emit activated(id == "text" ? CaptureMode::Text : CaptureMode::Ocr);
    }
    void changed(QStringList action, Sequences keys)
    {
        if (action.value(0) != component || !labels.contains(action.value(1)))
            return;
        labels[action[1]] = label(keys);
        report(true);
    }

private:
    QDBusMessage call(const QString &method, const QVariantList &args)
    {
        auto message = QDBusMessage::createMethodCall(service, path, interface, method);
        message.setArguments(args);
        return bus.call(message, QDBus::Block, 800);
    }

    bool registerAction(const QString &id, const char *name, Qt::Key key)
    {
        // SetPresent asks the daemon to load the user's saved binding, including an
        // intentional unassignment. Never use NoAutoloading or steal an existing key.
        constexpr uint setPresent = 2, isDefault = 8;
        const QStringList action{component, id, "Underlined", qtTrId(name)};
        const int chord = QKeyCombination(Qt::CTRL | Qt::ALT, key).toCombined();
        const auto defaults = QVariant::fromValue(Sequences{Sequence{{chord}}});
        call("doRegister", {action});
        QDBusReply<Sequences> active = call("setShortcutKeys", {action, defaults, setPresent});
        call("setShortcutKeys", {action, defaults, isDefault});
        labels[id] = label(active.value());
        return active.isValid();
    }

    void report(bool success)
    {
        const QString text = labels.value("text"), ocr = labels.value("ocr");
        emit bindings(text, ocr, !success ? "shortcuts.failed"
                      : text.isEmpty() || ocr.isEmpty() ? "shortcuts.check" : "shortcuts.enabled");
    }

    QDBusConnection bus = QDBusConnection::sessionBus();
    QString componentPath;
    QMap<QString, QString> labels;
    bool started = false;
};
}

Shortcuts *createKdeShortcuts(QObject *parent) { return new KdeShortcuts(parent); }

#include "kdeshortcuts.moc"
