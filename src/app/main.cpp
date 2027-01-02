#include "storage/appsettings.h"
#include "storage/sqliteglossary.h"
#include "core/log.h"
#include "ui/controller.h"
#include "platform/credentials.h"
#include "services/providers.h"
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QStandardPaths>
#include <QTimer>

#ifdef Q_OS_ANDROID
#include "android/androidinput.h"
#else
#include "desktop/importlinks.h"
#include "desktopactions.h"
#include <QApplication>
#include <QIcon>
#include <QMenu>
#include <QSystemTrayIcon>
namespace {
int readRange(int &argc, char **argv)
{
    QCoreApplication helper(argc, argv);
    const auto args = helper.arguments();
    const QPoint start(args[2].toInt(), args[3].toInt()), end(args[4].toInt(), args[5].toInt());
#ifdef Q_OS_WIN
    auto failure = WindowsSelection::Failure::no_selection;
    const auto text = Desktop::textBetween(start, end, failure);
    if (text.isEmpty())
        return int(failure);
#else
    const auto text = Desktop::textBetween(start, end);
#endif
    QFile output;
    if (text.isEmpty() || !output.open(stdout, QIODevice::WriteOnly))
        return 1;
    return output.write(text.toUtf8()) < 0 ? 1 : 0;
}
}
#endif

int main(int argc, char *argv[])
{
#ifndef Q_OS_ANDROID
    if (argc == 6 && QByteArray(argv[1]) == "--read-range")
        return readRange(argc, argv);
#endif
#ifdef Q_OS_WIN
    Desktop::detachPrivateConsole();
#endif

    QElapsedTimer lifetime;
    lifetime.start();
    QCoreApplication::setOrganizationName("Underlined");
    QCoreApplication::setApplicationName("Underlined");
    QCoreApplication::setApplicationVersion(UNDERLINED_VERSION);
    QGuiApplication::setDesktopFileName("io.underlined.Underlined");
#ifdef Q_OS_ANDROID
    QGuiApplication app(argc, argv);
#else
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
#endif
    const bool smokeTest = app.arguments().contains("--smoke-test");
    if (smokeTest)
        QStandardPaths::setTestModeEnabled(true);
#ifndef Q_OS_ANDROID
    app.setWindowIcon(QIcon(QStringLiteral(":/qt/qml/Underlined/underlined.svg")));
    ImportLinks links;
    QString link;
    for (const auto &argument : app.arguments())
        if (argument.startsWith("underlined:", Qt::CaseInsensitive))
            link = argument;
    if (!smokeTest && links.forwardOrListen(link))
        return 0;
    // FileOpen may arrive while the QML engine is starting.
    const auto pending = QObject::connect(&links, &ImportLinks::received, &app,
                                          [&](const QString &url) { link = url; });
#endif
    {
        AppSettings store;
        const auto level = store.logLevel();
        Log::initialize(level);
        const auto overrideLevel = Log::levelOverride();
        Log::write(Log::Info, "app.started", {{"version", app.applicationVersion()}, {"platform", app.platformName()},
                   {"qt", qVersion()}, {"smoke_test", smokeTest},
                   {"log_level", overrideLevel.isEmpty() ? level : overrideLevel}});
        if (store.status() != QSettings::NoError)
            Log::write(Log::Error, "settings.open_failed", {{"status", int(store.status())}});
        else if (store.contains("logLevel") && store.value("logLevel").toString() != level)
            Log::write(Log::Warning, "settings.invalid_log_level", {{"fallback", level}});
        Log::write(Log::Debug, "app.initialized", {{"elapsed_ms", lifetime.elapsed()},
                   {"screens", app.screens().size()}, {"log_override", !overrideLevel.isEmpty()}});
    }

#ifdef Q_OS_ANDROID
    AndroidInput capture;
#else
    ScreenCapture capture;
#endif
    QNetworkAccessManager network;
    auto factory = makeApiFactory(network);
    Log::write(Log::Debug, "services.initialized", {{"translators", factory.catalog().count(View::Translation)},
               {"dictionaries", factory.catalog().count(View::Dictionary)}, {"elapsed_ms", lifetime.elapsed()}});
    SqliteGlossary repository;
    GlossaryService glossary(factory, repository);
    Session session(capture, factory, &glossary);
#ifdef Q_OS_ANDROID
    Controller controller(session, glossary, factory.catalog(), systemCredentialStore());
    QObject::connect(&capture, &AndroidInput::requested, &controller, &Controller::begin);
    QObject::connect(&capture, &AndroidInput::importLink, &controller, &Controller::importLink);
#else
    auto *keys = Shortcuts::create(&app);
    Controller controller(session, glossary, factory.catalog(), smokeTest ? nullptr : systemCredentialStore());
    DesktopActions desktop(controller, capture, *keys);
    Log::write(Log::Debug, "desktop.initialized", {{"ocr_available", desktop.hasOcr()},
               {"shortcut_backend", keys->editor().isEmpty() ? QStringLiteral("native") : keys->editor()},
               {"elapsed_ms", lifetime.elapsed()}});
#endif
    QQmlApplicationEngine engine;
    Log::write(Log::Debug, "app.qml_loading", {{"elapsed_ms", lifetime.elapsed()}});
#ifdef Q_OS_ANDROID
    engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)},
                                 {"mobile", QVariant::fromValue(&capture)}});
    engine.loadFromModule("Underlined", "Mobile");
#else
    engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)},
                                 {"desktop", QVariant::fromValue(&desktop)},
                                 {"trayAvailable", QSystemTrayIcon::isSystemTrayAvailable()}});
    engine.loadFromModule("Underlined", "Main");
#endif
    if (engine.rootObjects().isEmpty()) {
        Log::write(Log::Error, "app.qml_load_failed", {{"elapsed_ms", lifetime.elapsed()}});
        return 1;
    }
#ifdef Q_OS_ANDROID
    if (!capture.attach())
        controller.startSetup();
#else
    auto *window = qobject_cast<QWindow *>(engine.rootObjects().first());
    const auto restore = [window] {
        if (window->windowState() == Qt::WindowMinimized)
            window->showNormal();
        else
            window->show();
        window->raise();
        window->requestActivate();
    };
    QMenu menu;
    QSystemTrayIcon tray(app.windowIcon());
    tray.setToolTip(app.applicationName());
    tray.setContextMenu(&menu);
    auto *open = menu.addAction(qtTrId("tray.open"), window, restore);
    menu.addSeparator();
    auto *quit = menu.addAction(qtTrId("tray.quit"), &app, [] { QCoreApplication::exit(); });
    quit->setMenuRole(QAction::NoRole);
    QObject::connect(&menu, &QMenu::aboutToShow, &menu, [open, quit] {
        open->setText(qtTrId("tray.open"));
        quit->setText(qtTrId("tray.quit"));
    });
    QObject::connect(&tray, &QSystemTrayIcon::activated, window, [restore](auto reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
            restore();
    });
    if (!smokeTest)
        tray.show();
    QObject::connect(&controller, &Controller::importRequested, window, restore);
    QObject::disconnect(pending);
    QObject::connect(&links, &ImportLinks::received, &controller, &Controller::importLink);
    if (!link.isEmpty())
        controller.importLink(link);
    else
        controller.startSetup();
    if (smokeTest) {
        QTimer::singleShot(150, &app, [&] {
            app.exit(window && window->isVisible() ? 0 : 1);
        });
    } else {
        Log::write(Log::Debug, "shortcuts.binding", {{"elapsed_ms", lifetime.elapsed()}});
        keys->bind();
    }
#endif
    Log::write(Log::Info, "app.ready", {{"elapsed_ms", lifetime.elapsed()}});
    const int code = app.exec();
    Log::write(code ? Log::Error : Log::Info, "app.exiting", {{"code", code}, {"uptime_ms", lifetime.elapsed()}});
    return code;
}
