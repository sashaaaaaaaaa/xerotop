// Desktop colour-scheme auto switching through the XDG desktop portal. Mirrors
// src/theme_switch.rs: read `org.freedesktop.appearance color-scheme`, subscribe
// to `SettingChanged`, and apply the configured light/dark theme through the
// controller (so the usual restyle/full tiers keep graph history).

#pragma once

#include <QDBusVariant>
#include <QObject>
#include <QString>

namespace xerotop {

class BarController;

class ThemeSwitchHost : public QObject {
    Q_OBJECT

public:
    explicit ThemeSwitchHost(BarController *controller, QObject *parent = nullptr);

    /// Subscribe to portal changes and apply the current scheme immediately.
    void start();

public slots:
    /// Read the current colour scheme if auto switching is enabled.
    void sync();
    void onSettingChanged(const QString &group, const QString &key,
                          const QDBusVariant &value);

private:
    void apply(bool dark);

    BarController *m_controller = nullptr;
};

} // namespace xerotop
