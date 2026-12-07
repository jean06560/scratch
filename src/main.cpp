// scratch — a quiet tabbed scratchpad that follows the Omarchy theme.

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QStandardPaths>
#include <QStyleFactory>

#include "mainwindow.h"
#include "portalfilepicker.h"
#include "store.h"
#include "theme.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("scratch");
    app.setApplicationVersion("0.1.0");
    app.setDesktopFileName("scratch");
    app.setWindowIcon(QIcon::fromTheme("scratch"));
    app.setStyle(QStyleFactory::create("Fusion"));

    QStringList files;
    for (const QString &argument : app.arguments().mid(1))
        files << QFileInfo(argument).absoluteFilePath();

    // Every instance shares one state directory, so a second launch hands its
    // files to the first and leaves, rather than two windows fighting over it.
    const QString socketPath = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/scratch.sock";
    QLocalSocket probe;
    probe.connectToServer(socketPath);
    if (probe.waitForConnected(200)) {
        probe.write(files.join('\n').toUtf8());
        probe.waitForBytesWritten(500);
        probe.disconnectFromServer();
        QProcess::startDetached("omarchy-launch-or-focus", {"^scratch$", "true"});
        return 0;
    }
    QLocalServer::removeServer(socketPath);
    QLocalServer server;
    server.listen(socketPath);

    Theme theme;
    Store store;
    PortalFilePicker picker;
    MainWindow window(store, theme, picker);
    QObject::connect(&app, &QApplication::aboutToQuit, &store, &Store::flush);
    QObject::connect(&server, &QLocalServer::newConnection, &window, [&] {
        while (QLocalSocket *client = server.nextPendingConnection()) {
            QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            QObject::connect(client, &QLocalSocket::readyRead, &window, [&window, client] {
                const QStringList paths = QString::fromUtf8(client->readAll()).split('\n', Qt::SkipEmptyParts);
                if (!paths.isEmpty())
                    window.openPaths(paths);
            });
        }
    });

    window.show();
    if (!files.isEmpty())
        window.openPaths(files);
    return app.exec();
}
