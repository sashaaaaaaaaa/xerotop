// xerotop-qt entry point: one QApplication owns the layer-shell bar and the
// in-process preferences window. Single-instance activation forwards `--prefs`
// to an already-running process instead of starting a second bar.

#include <iostream>

#include <QApplication>
#include <QCommandLineParser>
#include <QPointer>
#include <QTimer>

#include "bar_controller.h"
#include "bar_window.h"
#include "config.h"
#include "platform/theme_switch.h"
#include "prefs_window.h"
#include "single_instance.h"
#include "theme.h"

using namespace xerotop;

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("xerotop-qt"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QApplication::setOrganizationName(QStringLiteral("xeron"));
    QApplication::setOrganizationDomain(QStringLiteral("xeron.cc"));
    QApplication::setDesktopFileName(QStringLiteral("cc.xeron.xerotop-qt"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("gkrellm-style, battery-conscious Wayland system monitor"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption prefsOption(QStringLiteral("prefs"),
                                         QStringLiteral("Open the preferences window."));
    parser.addOption(prefsOption);
    parser.process(app);

    const bool wantPrefs = parser.isSet(prefsOption);

    SingleInstance instance(defaultInstanceName());
    if (!instance.tryAcquire()) {
        if (!instance.sendToRunning(wantPrefs ? QStringLiteral("prefs")
                                              : QStringLiteral("activate"))) {
            std::cerr << "xerotop-qt: another instance appears to be running but did not "
                         "accept the activation request\n";
        }
        return 0;
    }

    if (importLegacyConfig())
        std::cerr << "xerotop-qt: imported ~/.config/xerotop into ~/.config/xerotop-qt\n";

    Diagnostics diagnostics;
    Config config = loadConfig(&diagnostics);
    for (const std::string &error : diagnostics.errors)
        std::cerr << "xerotop-qt: config: " << error << '\n';

    Theme theme = resolveTheme(config.theme);

    BarController controller(config, theme);
    BarWindow bar(&controller);
    ThemeSwitchHost themeSwitch(&controller);
    // `theme_switch.auto` edits trigger the same portal read the Rust bar ran
    // from its Apply handler.
    QObject::connect(&controller, &BarController::stateChanged, &themeSwitch, [&controller,
                                                                              &themeSwitch] {
        if (controller.pendingNeeds().themeSync)
            themeSwitch.sync();
    });

    QPointer<PrefsWindow> prefsWindow;
    const auto openPreferences = [&] {
        if (!prefsWindow) {
            prefsWindow = new PrefsWindow(&controller);
            prefsWindow->setAttribute(Qt::WA_DeleteOnClose);
        }
        prefsWindow->show();
        prefsWindow->raise();
        prefsWindow->activateWindow();
    };

    QObject::connect(&bar, &BarWindow::preferencesRequested, &app, openPreferences);
    QObject::connect(&bar, &BarWindow::quitRequested, &app, &QApplication::quit);
    QObject::connect(
        &instance, &SingleInstance::messageReceived, &app, [&](const QString &message) {
            if (message == QLatin1String("prefs"))
                openPreferences();
            // "activate": the bar is already visible; nothing else to do.
        });

    bar.showBar();
    themeSwitch.start();
    if (wantPrefs)
        QTimer::singleShot(0, &app, openPreferences);

    return app.exec();
}
