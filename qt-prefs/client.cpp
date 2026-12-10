#include "client.h"

#include <QDBusMessage>
#include <QVariant>

namespace xerotop {

QString Client::serviceName() {
    return QStringLiteral("cc.xeron.xerotop");
}

QString Client::objectPath() {
    return QStringLiteral("/cc/xeron/xerotop");
}

QString Client::interfaceName() {
    return QStringLiteral("cc.xeron.xerotop.Bar");
}

Client::Client(QObject *parent)
    : QObject(parent), m_bus(QDBusConnection::sessionBus()) {
    m_bus.connect(serviceName(), objectPath(), interfaceName(), QStringLiteral("StateChanged"),
                  this, SLOT(onStateChanged(QString,QString,QString,qulonglong)));
}

QDBusMessage Client::call(const QString &method, const QVariantList &args, int timeoutMs,
                          bool *ok, QString *error) const {
    if (ok)
        *ok = false;
    QDBusMessage message =
        QDBusMessage::createMethodCall(serviceName(), objectPath(), interfaceName(), method);
    if (!args.isEmpty())
        message.setArguments(args);
    const QDBusMessage reply = m_bus.call(message, QDBus::Block, timeoutMs);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        if (error)
            *error = reply.errorMessage();
        return reply;
    }
    if (ok)
        *ok = true;
    return reply;
}

bool Client::ping(QString *error) const {
    bool ok = false;
    const QDBusMessage reply =
        call(QStringLiteral("Ping"), {}, 1200, &ok, error);
    if (!ok)
        return false;
    return reply.arguments().value(0).toBool();
}

bool Client::getState(State *state, QString *error) const {
    bool ok = false;
    const QDBusMessage reply =
        call(QStringLiteral("GetState"), {}, 3000, &ok, error);
    if (!ok)
        return false;
    const QVariantList args = reply.arguments();
    if (args.size() < 4) {
        if (error)
            *error = QStringLiteral("GetState returned %1 arguments").arg(args.size());
        return false;
    }
    if (state) {
        state->config = args.at(0).toString();
        state->theme = args.at(1).toString();
        state->themeName = args.at(2).toString();
        state->rev = args.at(3).toULongLong();
    }
    return true;
}

bool Client::apply(const QString &config, const QString &theme, quint64 baseRev,
                   quint64 *newRev, QString *error) const {
    bool ok = false;
    const QVariantList args{config, theme, QVariant::fromValue<qulonglong>(baseRev)};
    const QDBusMessage reply =
        call(QStringLiteral("Apply"), args, 5000, &ok, error);
    if (!ok)
        return false;
    const QVariantList result = reply.arguments();
    if (result.size() < 3) {
        if (error)
            *error = QStringLiteral("Apply returned %1 arguments").arg(result.size());
        return false;
    }
    const bool accepted = result.at(0).toBool();
    if (!accepted) {
        if (error)
            *error = result.at(1).toString();
        return false;
    }
    if (newRev)
        *newRev = result.at(2).toULongLong();
    return true;
}

void Client::onStateChanged(QString config, QString theme, QString themeName, qulonglong rev) {
    emit stateChanged(config, theme, themeName, static_cast<quint64>(rev));
}

} // namespace xerotop
