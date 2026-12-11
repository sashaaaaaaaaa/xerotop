#include "icons.h"

#include <algorithm>
#include <cstring>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QPixmap>
#include <QSet>
#include <QStringList>
#include <QtGlobal>

#include <xcb/xcb.h>

namespace xerotop {
namespace {

QHash<QString, QString> &iconNameCache() {
    static QHash<QString, QString> cache;
    return cache;
}

QSet<QString> &iconNameQueried() {
    static QSet<QString> queried;
    return queried;
}

QHash<QString, QString> &x11Cache() {
    static QHash<QString, QString> cache;
    return cache;
}

QSet<QString> &x11Queried() {
    static QSet<QString> queried;
    return queried;
}

QStringList desktopDirs() {
    QStringList dirs;
    const QString home = QDir::homePath();
    dirs << home + QStringLiteral("/.local/share/applications");
    const QString xdg = qEnvironmentVariable("XDG_DATA_DIRS",
                                             QStringLiteral("/usr/local/share:/usr/share"));
    for (const QString &dir : xdg.split(QLatin1Char(':'), Qt::SkipEmptyParts))
        dirs << dir + QStringLiteral("/applications");
    return dirs;
}

/// Find a .desktop file matching `want`/`tail`/`short` and return its Icon=.
/// Exact matches (filename stem / StartupWMClass) first, then fuzzy, mirroring
/// the Rust desktop_icon helper.
QString desktopIcon(const QString &want, const QString &tail, const QString &shortName) {
    for (const bool fuzzy : {false, true}) {
        for (const QString &dir : desktopDirs()) {
            const QDir directory(dir);
            const QFileInfoList entries =
                directory.entryInfoList({QStringLiteral("*.desktop")}, QDir::Files);
            for (const QFileInfo &entry : entries) {
                const QString stem = entry.completeBaseName().toLower();
                QFile file(entry.absoluteFilePath());
                if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
                    continue;
                QString icon;
                QString wmClass;
                while (!file.atEnd()) {
                    const QString line = QString::fromUtf8(file.readLine());
                    if (line.startsWith(QLatin1String("Icon="))) {
                        if (icon.isEmpty())
                            icon = line.mid(5).trimmed();
                    } else if (line.startsWith(QLatin1String("StartupWMClass="))) {
                        wmClass = line.mid(15).trimmed().toLower();
                    }
                }
                const bool hit =
                    fuzzy ? (stem.contains(want) || stem.contains(tail) ||
                             (!shortName.isEmpty() && stem.contains(shortName)))
                          : (stem == want || stem == tail || stem == shortName ||
                             (!wmClass.isEmpty() &&
                              (wmClass == want || wmClass == tail || wmClass == shortName)));
                if (hit && !icon.isEmpty())
                    return icon;
            }
        }
    }
    return {};
}

/// For an XWayland-reported app_id, ask X11 for the WM_CLASS of a matching
/// window and return its *class* portion. Cached per instance.
QString x11ClassForInstance(const QString &instance) {
    if (instance.isEmpty())
        return {};
    if (x11Queried().contains(instance))
        return x11Cache().value(instance);

    const QString result = [&instance]() -> QString {
        if (qEnvironmentVariableIsEmpty("DISPLAY"))
            return {};
        xcb_connection_t *connection = xcb_connect(nullptr, nullptr);
        if (!connection)
            return {};
        if (xcb_connection_has_error(connection)) {
            xcb_disconnect(connection);
            return {};
        }

        const auto atom = [connection](const char *name) -> xcb_atom_t {
            xcb_intern_atom_reply_t *reply = xcb_intern_atom_reply(
                connection,
                xcb_intern_atom(connection, 0, static_cast<quint16>(std::strlen(name)), name),
                nullptr);
            if (!reply)
                return XCB_ATOM_NONE;
            const xcb_atom_t value = reply->atom;
            free(reply);
            return value;
        };
        const xcb_atom_t clientList = atom("_NET_CLIENT_LIST");
        if (clientList == XCB_ATOM_NONE) {
            xcb_disconnect(connection);
            return {};
        }

        const xcb_setup_t *setup = xcb_get_setup(connection);
        xcb_screen_iterator_t iterator = xcb_setup_roots_iterator(setup);
        if (!iterator.rem) {
            xcb_disconnect(connection);
            return {};
        }
        const xcb_window_t root = iterator.data->root;

        xcb_get_property_reply_t *list = xcb_get_property_reply(
            connection,
            xcb_get_property(connection, 0, root, clientList, XCB_ATOM_WINDOW, 0, UINT32_MAX),
            nullptr);
        if (!list) {
            xcb_disconnect(connection);
            return {};
        }
        const auto *windows = static_cast<xcb_window_t *>(xcb_get_property_value(list));
        const int count = xcb_get_property_value_length(list) / sizeof(xcb_window_t);

        QString found;
        for (int i = 0; i < count && found.isEmpty(); ++i) {
            xcb_get_property_reply_t *property = xcb_get_property_reply(
                connection,
                xcb_get_property(connection, 0, windows[i], XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 0,
                                 UINT32_MAX),
                nullptr);
            if (!property)
                continue;
            const int length = xcb_get_property_value_length(property);
            if (length > 0) {
                const char *data = static_cast<const char *>(xcb_get_property_value(property));
                const QByteArray value(data, length);
                const int first = value.indexOf('\0');
                if (first > 0) {
                    const int second = value.indexOf('\0', first + 1);
                    const QByteArray windowInstance = value.left(first);
                    const QByteArray windowClass =
                        second > first ? value.mid(first + 1, second - first - 1) : QByteArray();
                    if (!windowClass.isEmpty() &&
                        QString::fromUtf8(windowInstance).compare(instance,
                                                                  Qt::CaseInsensitive) == 0) {
                        found = QString::fromUtf8(windowClass);
                    }
                }
            }
            free(property);
        }
        free(list);
        xcb_disconnect(connection);
        return found;
    }();

    x11Queried().insert(instance);
    x11Cache().insert(instance, result);
    return result;
}

} // namespace

void addIconThemePath(const QString &path) {
    if (path.isEmpty())
        return;
    static QSet<QString> added;
    if (added.contains(path))
        return;
    added.insert(path);
    QStringList paths = QIcon::themeSearchPaths();
    if (!paths.contains(path)) {
        paths << path;
        QIcon::setThemeSearchPaths(paths);
    }
}

QString computeIconName(const QString &appId) {
    if (appId.isEmpty())
        return {};
    if (iconNameQueried().contains(appId))
        return iconNameCache().value(appId);

    const QString lower = appId.toLower();
    const QString tail = appId.section(QLatin1Char('.'), -1).toLower();
    const QString shortName = tail.section(QLatin1Char('_'), 0, 0);

    QString resolved;
    for (const QString &candidate : {appId, lower, tail, shortName}) {
        if (!candidate.isEmpty() && QIcon::hasThemeIcon(candidate)) {
            resolved = candidate;
            break;
        }
    }
    if (resolved.isEmpty())
        resolved = desktopIcon(lower, tail, shortName);
    if (resolved.isEmpty()) {
        const QString klass = x11ClassForInstance(appId);
        if (!klass.isEmpty()) {
            const QString klassLower = klass.toLower();
            for (const QString &candidate : {klass, klassLower}) {
                if (QIcon::hasThemeIcon(candidate)) {
                    resolved = candidate;
                    break;
                }
            }
            if (resolved.isEmpty())
                resolved = desktopIcon(klassLower, klassLower, klassLower);
        }
    }

    iconNameQueried().insert(appId);
    iconNameCache().insert(appId, resolved);
    return resolved;
}

QIcon resolveAppIcon(const QString &appId, int size) {
    const QString name = computeIconName(appId);
    QIcon icon;
    if (!name.isEmpty()) {
        icon = name.startsWith(QLatin1Char('/')) ? QIcon(name) : QIcon::fromTheme(name);
    }
    (void)size;
    return icon;
}

QIcon trayItemIcon(const QString &iconName, const QString &iconThemePath,
                   const QImage &pixmap, int size) {
    if (!iconThemePath.isEmpty())
        addIconThemePath(iconThemePath);

    QIcon icon;
    if (!iconName.isEmpty()) {
        icon = iconName.startsWith(QLatin1Char('/')) ? QIcon(iconName)
                                                     : QIcon::fromTheme(iconName);
    }
    if (icon.isNull() && !pixmap.isNull()) {
        QPixmap scaled = QPixmap::fromImage(
            pixmap.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        icon = QIcon(scaled);
    }
    if (icon.isNull())
        icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));
    return icon;
}

} // namespace xerotop
