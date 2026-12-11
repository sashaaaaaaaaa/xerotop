// Single-instance guard: the first process listens on a per-user local socket;
// a second launch forwards its intent ("prefs", "activate") and exits.

#pragma once

#include <QObject>
#include <QString>

class QLocalServer;

namespace xerotop {

class SingleInstance : public QObject {
    Q_OBJECT

public:
    explicit SingleInstance(QString name, QObject *parent = nullptr);

    /// Try to become the primary instance. Returns false when another process
    /// is already listening.
    bool tryAcquire();

    /// Forward `message` to the running instance. Returns false when nobody is
    /// listening.
    bool sendToRunning(const QString &message);

signals:
    void messageReceived(const QString &message);

private:
    QString m_name;
    QLocalServer *m_server = nullptr;
};

/// Per-user socket name, e.g. `xerotop-qt-1000`.
QString defaultInstanceName();

} // namespace xerotop
