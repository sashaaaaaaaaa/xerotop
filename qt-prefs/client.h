#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QString>

namespace xerotop {

struct State {
    QString config;
    QString theme;
    QString themeName;
    quint64 rev = 0;
};

/// Thin client for the bar's `cc.xeron.xerotop.Bar` interface.
class Client : public QObject {
    Q_OBJECT
public:
    explicit Client(QObject *parent = nullptr);

    /// Cheap liveness probe (short timeout).
    bool ping(QString *error = nullptr) const;

    bool getState(State *state, QString *error = nullptr) const;

    /// Returns true on success and writes the new revision. On failure `error`
    /// holds the bar's message ("stale" for a rejected base revision) or the
    /// transport error.
    bool apply(const QString &config,
               const QString &theme,
               quint64 baseRev,
               quint64 *newRev,
               QString *error = nullptr) const;

    static QString serviceName();
    static QString objectPath();
    static QString interfaceName();

signals:
    void stateChanged(const QString &config,
                      const QString &theme,
                      const QString &themeName,
                      quint64 rev);

private slots:
    void onStateChanged(QString config, QString theme, QString themeName, qulonglong rev);

private:
    QDBusMessage call(const QString &method, const QVariantList &args, int timeoutMs,
                      bool *ok, QString *error) const;

    QDBusConnection m_bus;
};

} // namespace xerotop
