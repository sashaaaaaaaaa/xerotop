#include "theme_switch.h"

#include <iostream>
#include <optional>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

#include "bar_controller.h"

namespace xerotop {
namespace {

constexpr int readTimeoutMs = 1000;
constexpr auto portalService = "org.freedesktop.portal.Desktop";
constexpr auto portalPath = "/org/freedesktop/portal/desktop";
constexpr auto portalInterface = "org.freedesktop.portal.Settings";
constexpr auto appearanceGroup = "org.freedesktop.appearance";
constexpr auto colorSchemeKey = "color-scheme";

/// Portal replies and signals nest the colour-scheme payload in varying
/// numbers of variant layers, so peel them all off.
QVariant unbox(QVariant value) {
    while (value.userType() == qMetaTypeId<QDBusVariant>())
        value = value.value<QDBusVariant>().variant();
    return value;
}

std::optional<bool> isDarkValue(const QVariant &value) {
    const QVariant peeled = unbox(value);
    if (peeled.typeId() != QMetaType::UInt)
        return std::nullopt;
    return peeled.toUInt() == 1;
}

} // namespace

ThemeSwitchHost::ThemeSwitchHost(BarController *controller, QObject *parent)
    : QObject(parent), m_controller(controller) {}

void ThemeSwitchHost::start() {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    bus.connect(QString::fromLatin1(portalService), QString::fromLatin1(portalPath),
                QString::fromLatin1(portalInterface), QStringLiteral("SettingChanged"), this,
                SLOT(onSettingChanged(QString, QString, QDBusVariant)));
    sync();
}

void ThemeSwitchHost::sync() {
    if (!m_controller || !m_controller->config().themeSwitch.autoSwitch)
        return;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;

    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(portalService), QString::fromLatin1(portalPath),
        QString::fromLatin1(portalInterface), QStringLiteral("Read"));
    call << QString::fromLatin1(appearanceGroup) << QString::fromLatin1(colorSchemeKey);

    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call, readTimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher *pending) {
                pending->deleteLater();
                // Auto switching may have been turned off while the read was in
                // flight.
                if (!m_controller || !m_controller->config().themeSwitch.autoSwitch)
                    return;
                if (pending->isError())
                    return;
                const QList<QVariant> arguments = pending->reply().arguments();
                if (arguments.isEmpty())
                    return;
                if (const auto dark = isDarkValue(arguments.value(0)))
                    apply(*dark);
            });
}

void ThemeSwitchHost::onSettingChanged(const QString &group, const QString &key,
                                       const QDBusVariant &value) {
    if (group != QLatin1String(appearanceGroup) || key != QLatin1String(colorSchemeKey))
        return;
    if (!m_controller || !m_controller->config().themeSwitch.autoSwitch)
        return;
    if (const auto dark = isDarkValue(value.variant()))
        apply(*dark);
}

void ThemeSwitchHost::apply(bool dark) {
    const ThemeSwitcher &switcher = m_controller->config().themeSwitch;
    const std::string &name = dark ? switcher.dark : switcher.light;
    // Changing the *inactive* selection (e.g. the light name while dark is
    // active) must not touch the bar.
    if (name == m_controller->config().theme)
        return;
    const ApplyResult result = m_controller->switchTheme(name);
    if (!result.ok)
        std::cerr << "xerotop-qt: theme switch failed: " << result.error << '\n';
}

} // namespace xerotop
