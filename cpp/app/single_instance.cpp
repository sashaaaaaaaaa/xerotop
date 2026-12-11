#include "single_instance.h"

#include <iostream>
#include <utility>

#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStandardPaths>

#include <unistd.h>

namespace xerotop {

SingleInstance::SingleInstance(QString name, QObject *parent)
    : QObject(parent), m_name(std::move(name)) {}

QString defaultInstanceName() {
    // Use an explicit absolute path: a bare name lets the Qt local-socket
    // backend pick its own (per-process) location, which breaks rendezvous.
    QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty())
        runtime = QDir::tempPath();
    return QDir(runtime).filePath(QStringLiteral("xerotop-qt-%1.sock").arg(::getuid()));
}

bool SingleInstance::tryAcquire() {
    // Probe first: on Unix, listening on an existing socket path can succeed by
    // unlinking it, which would silently steal the name from a live instance.
    QLocalSocket probe;
    probe.connectToServer(m_name);
    if (probe.waitForConnected(200)) {
        probe.disconnectFromServer();
        return false;
    }

    // Nobody answered: drop a stale socket left by a crashed instance.
    QLocalServer::removeServer(m_name);

    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(m_name)) {
        std::cerr << "xerotop-qt: cannot listen on local socket '" << m_name.toStdString()
                  << "': " << m_server->errorString().toStdString() << '\n';
        delete m_server;
        m_server = nullptr;
        return false;
    }

    connect(m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *socket = m_server->nextPendingConnection()) {
            connect(socket, &QLocalSocket::readyRead, socket, [this, socket] {
                const QString message = QString::fromUtf8(socket->readAll()).trimmed();
                if (!message.isEmpty())
                    emit messageReceived(message);
            });
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
    return true;
}

bool SingleInstance::sendToRunning(const QString &message) {
    QLocalSocket socket;
    socket.connectToServer(m_name);
    if (!socket.waitForConnected(500))
        return false;
    socket.write(message.toUtf8());
    socket.write("\n");
    socket.flush();
    socket.waitForBytesWritten(500);
    socket.disconnectFromServer();
    return true;
}

} // namespace xerotop
