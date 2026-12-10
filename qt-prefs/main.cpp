#include <QApplication>
#include <QIcon>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QStringList>

#include "client.h"
#include "prefs_window.h"

namespace {

enum class ThemeMode { Auto, Native, Fallback };

/// Pull `--theme=native|fallback|auto` out of argv before Qt parses it.
ThemeMode takeThemeMode(int &argc, char **argv) {
    ThemeMode mode = ThemeMode::Auto;
    for (int i = 1; i < argc; ++i) {
        const QString argument = QString::fromLocal8Bit(argv[i]);
        if (argument == QLatin1String("--theme=native"))
            mode = ThemeMode::Native;
        else if (argument == QLatin1String("--theme=fallback"))
            mode = ThemeMode::Fallback;
        else if (argument == QLatin1String("--theme=auto"))
            mode = ThemeMode::Auto;
        else
            continue;
        for (int j = i; j + 1 < argc; ++j)
            argv[j] = argv[j + 1];
        --argc;
        --i;
    }
    return mode;
}

/// True when Qt is already following something the user chose: a platform
/// theme plugin, a style override, an explicit -style argument, or a non-stock
/// style plugin (Kvantum, Breeze, Oxygen, ...). In that case the prefs window
/// must not touch the style or palette.
bool followsUserTheme(const QApplication &app) {
    if (!qEnvironmentVariableIsEmpty("QT_QPA_PLATFORMTHEME"))
        return true;
    if (!qEnvironmentVariableIsEmpty("QT_STYLE_OVERRIDE"))
        return true;
    for (const QString &argument : QCoreApplication::arguments()) {
        if (argument.startsWith(QLatin1String("-style"))
            || argument.startsWith(QLatin1String("--style"))
            || argument.startsWith(QLatin1String("-platformtheme"))
            || argument.startsWith(QLatin1String("--platformtheme")))
            return true;
    }
    const QString styleClass = QString::fromLatin1(app.style()->metaObject()->className());
    return styleClass != QLatin1String("QFusionStyle")
           && styleClass != QLatin1String("QCommonStyle")
           && styleClass != QLatin1String("QWindowsStyle")
           && styleClass != QLatin1String("QWindowsVistaStyle");
}

QPalette darkPalette() {
    const QColor window(53, 53, 53);
    const QColor base(35, 35, 35);
    const QColor text(220, 220, 220);
    const QColor highlight(61, 174, 233);
    const QColor disabled(127, 127, 127);

    QPalette palette;
    palette.setColor(QPalette::Window, window);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, QColor(45, 45, 45));
    palette.setColor(QPalette::ToolTipBase, base);
    palette.setColor(QPalette::ToolTipText, text);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::PlaceholderText, disabled);
    palette.setColor(QPalette::Button, window);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::BrightText, QColor(255, 80, 80));
    palette.setColor(QPalette::Link, highlight);
    palette.setColor(QPalette::Highlight, highlight);
    palette.setColor(QPalette::HighlightedText, Qt::black);
    palette.setColor(QPalette::Disabled, QPalette::Text, disabled);
    palette.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
    palette.setColor(QPalette::Disabled, QPalette::Highlight, QColor(80, 80, 80));
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText, disabled);
    return palette;
}

void applySchemePalette(QApplication &app) {
    switch (app.styleHints()->colorScheme()) {
    case Qt::ColorScheme::Dark:
        app.setPalette(darkPalette());
        break;
    case Qt::ColorScheme::Light:
        app.setPalette(app.style()->standardPalette());
        break;
    case Qt::ColorScheme::Unknown:
        // No portal, no guess: keep whatever Qt picked.
        break;
    }
}

void applyFallbackTheme(QApplication &app) {
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    applySchemePalette(app);
    QObject::connect(app.styleHints(), &QStyleHints::colorSchemeChanged, &app,
                     [&app](Qt::ColorScheme) { applySchemePalette(app); });
}

} // namespace

int main(int argc, char **argv) {
    const ThemeMode mode = takeThemeMode(argc, argv);

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("xerotop-prefs"));
    QApplication::setApplicationDisplayName(QStringLiteral("xerotop preferences"));
    QApplication::setOrganizationName(QStringLiteral("xerotop"));
    QApplication::setDesktopFileName(QStringLiteral("xerotop-prefs"));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("preferences-system")));

    const bool fallback =
        mode == ThemeMode::Fallback
        || (mode == ThemeMode::Auto && !followsUserTheme(app));
    if (fallback)
        applyFallbackTheme(app);

    xerotop::Client client;
    xerotop::PrefsWindow window(&client);
    // The Panels tab is the widest page: a 660 px window leaves the header
    // glyph/command/colour row and the long action commands squeezed. Keep the
    // default comfortable and the minimum large enough to stay usable.
    window.resize(840, 800);
    window.setMinimumSize(700, 520);
    window.show();
    return app.exec();
}
