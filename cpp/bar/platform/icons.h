// Icon lookup shared by the taskbar and the tray: themed icons, a .desktop
// scan (mirroring the Rust app_icon helper), and the XWayland WM_CLASS fallback
// for app_ids that arrive as the X11 instance name.

#pragma once

#include <QIcon>
#include <QString>

namespace xerotop {

/// Resolve an application icon from a foreign-toplevel app_id. Returns a null
/// icon when nothing matches, so the taskbar can fall back to a text label.
QIcon resolveAppIcon(const QString &appId, int size);

/// Resolve a StatusNotifier icon: themed name first, then the supplied ARGB
/// pixmap, then a generic executable fallback.
QIcon trayItemIcon(const QString &iconName, const QString &iconThemePath,
                   const QImage &pixmap, int size);

/// Register an extra icon theme search path once (used by SNI items).
void addIconThemePath(const QString &path);

/// The .desktop-derived icon name for an app_id, or an empty string.
QString computeIconName(const QString &appId);

} // namespace xerotop
