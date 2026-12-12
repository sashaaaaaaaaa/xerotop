// Header clock tests: AM/PM formatting and baseline alignment. Builds the
// panel offscreen, so no compositor is required.

#include <cstdlib>
#include <ctime>
#include <iostream>
#include <string>

#include <QApplication>
#include <QFontMetrics>
#include <QLabel>
#include <QPoint>
#include <QString>
#include <QWidget>

#include "config.h"
#include "panels/header_panel.h"
#include "style.h"
#include "theme.h"

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

QLabel *labelWithRole(QWidget *root, const char *role) {
    for (QLabel *label : root->findChildren<QLabel *>()) {
        if (label->property("role").toString() == QLatin1String(role))
            return label;
    }
    return nullptr;
}

int ascentCenterDoubledIn(QWidget *root, QLabel *label) {
    return 2 * label->mapTo(root, QPoint(0, 0)).y() + label->fontMetrics().ascent();
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);

    xerotop::Config config = xerotop::defaultConfig();
    config.header.clear();
    config.panel.clear();
    xerotop::PanelConfig panelConfig;
    panelConfig.kind = "header";
    panelConfig.timeFormat = "%I:%M %p";
    panelConfig.dateFormat = "%a %d %b";
    config.panel.push_back(panelConfig);

    const xerotop::Theme theme = xerotop::defaultTheme();
    xerotop::PanelContext context{
        config, theme, false, true,
        [&config]() -> const xerotop::Config & { return config; }, nullptr, nullptr};
    auto panel = xerotop::buildHeaderPanel(panelConfig, context);
    check(panel.has_value(), "header panel builds");
    if (!panel)
        return EXIT_FAILURE;

    panel->update();
    QWidget *root = panel->widget;
    root->setStyleSheet(xerotop::buildStylesheet(theme, config));
    root->show();
    QApplication::processEvents();

    QLabel *time = labelWithRole(root, "clock-time");
    QLabel *ampm = labelWithRole(root, "clock-ampm");
    check(time != nullptr, "clock time label exists");
    check(ampm != nullptr, "clock am/pm label exists");
    if (!time || !ampm)
        return EXIT_FAILURE;

    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    const QString expected = local.tm_hour < 12 ? QStringLiteral("AM") : QStringLiteral("PM");
    check(ampm->text() == expected, "clock renders an uppercase AM/PM suffix");
    check(!time->text().contains(QLatin1Char(' ')),
          "clock splits the suffix out of the time label");

    check(std::abs(ascentCenterDoubledIn(root, time) - ascentCenterDoubledIn(root, ampm)) <= 1,
          "AM/PM is vertically centred on the clock text");
    check(ampm->fontMetrics().height() < time->fontMetrics().height(),
          "AM/PM keeps the smaller suffix font");

    if (failures == 0)
        std::cout << "header panel tests passed\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
