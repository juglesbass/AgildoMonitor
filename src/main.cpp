#include "system_monitor_backend.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QThreadPool>
#include <QWindow>

#include <cstdio>
#include <unistd.h>

#ifndef AGILDO_MONITOR_VERSION
#define AGILDO_MONITOR_VERSION "2.0.0"
#endif

namespace {

QString singleInstanceSocketName()
{
    return QStringLiteral("agildomonitor-ipc-%1").arg(static_cast<qulonglong>(::getuid()));
}

bool tryActivateExistingInstance()
{
    QLocalSocket sock;
    sock.connectToServer(singleInstanceSocketName(), QIODevice::WriteOnly);
    if (!sock.waitForConnected(150)) {
        return false;
    }
    sock.write("raise\n");
    sock.flush();
    sock.waitForBytesWritten(150);
    sock.disconnectFromServer();
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--version") == 0 || qstrcmp(argv[i], "-v") == 0) {
            std::printf("AgildoMonitor %s\n", AGILDO_MONITOR_VERSION);
            return 0;
        }
    }

    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("AgildoSoft"));
    app.setApplicationName(QStringLiteral("AgildoMonitor"));
    app.setApplicationDisplayName(QStringLiteral("Agildo Monitor"));
    app.setApplicationVersion(QStringLiteral(AGILDO_MONITOR_VERSION));
    app.setDesktopFileName(QStringLiteral("agildomonitor"));

    if (tryActivateExistingInstance()) {
        return 0;
    }

    if (QThreadPool *pool = QThreadPool::globalInstance()) {
        pool->setMaxThreadCount(2);
        pool->setExpiryTimeout(15000);
    }

    QIcon appIcon = QIcon::fromTheme(QStringLiteral("agildomonitor"));
    if (appIcon.isNull()) {
        appIcon = QIcon(QStringLiteral(":/icons/agildomonitor.png"));
    }
    if (!appIcon.isNull()) {
        app.setWindowIcon(appIcon);
    }

    QLocalServer ipcServer;
    QLocalServer::removeServer(singleInstanceSocketName());
    ipcServer.listen(singleInstanceSocketName());

    SystemMonitorBackend backend;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("monitor"), &backend);
    const QUrl mainUrl(QStringLiteral("qrc:/qt/qml/AgildoMonitor/Main.qml"));
    engine.load(mainUrl);

    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    QWindow *mainWindow = qobject_cast<QWindow *>(engine.rootObjects().constFirst());
    if (mainWindow && !appIcon.isNull()) {
        mainWindow->setIcon(appIcon);
    }

    QObject::connect(&ipcServer, &QLocalServer::newConnection, &app, [&ipcServer, mainWindow]() {
        while (QLocalSocket *client = ipcServer.nextPendingConnection()) {
            client->deleteLater();
        }
        if (mainWindow) {
            mainWindow->show();
            mainWindow->raise();
            mainWindow->requestActivate();
        }
    });

    return app.exec();
}
