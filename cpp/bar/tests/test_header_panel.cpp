// Header clock tests: AM/PM formatting, baseline alignment and the panel
// label/value font sizing. Builds the panels offscreen, so no compositor is
// required.

#include <cstdlib>
#include <ctime>
#include <iostream>
#include <string>

#include <QApplication>
#include <QFontMetrics>
#include <QLabel>
#include <QPoint>
#include <QString>
#include <QToolButton>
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

int centerDoubledIn(QWidget *root, QWidget *widget) {
    return 2 * widget->mapTo(root, QPoint(0, 0)).y() + widget->height();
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

    check(std::abs(centerDoubledIn(root, time) - centerDoubledIn(root, ampm)) <= 1,
          "AM/PM is vertically centred on the clock text");
    check(ampm->fontMetrics().height() < time->fontMetrics().height(),
          "AM/PM keeps the smaller suffix font");

    // The bar is only as wide as its thickness, so the centred clock and the
    // edge-aligned header buttons share a narrow row. QToolButton's style adds
    // enough padding that the glyphs end up nearly touching the clock text;
    // keep a visible gap around the clock like the GTK bar.
    {
        root->resize(136, 120);
        QApplication::processEvents();
        QWidget *timeWidget = time->parentWidget();
        const QPoint timePos = timeWidget->mapTo(root, QPoint(0, 0));
        QList<QToolButton *> buttons;
        for (QToolButton *button : root->findChildren<QToolButton *>()) {
            if (button->property("role").toString() == QLatin1String("hbtn"))
                buttons.push_back(button);
        }
        check(buttons.size() == 2, "header builds the power and lock buttons");
        for (QToolButton *button : buttons) {
            const QPoint pos = button->mapTo(root, QPoint(0, 0));
            if (pos.x() < timePos.x()) {
                check(pos.x() + button->width() + 2 <= timePos.x(),
                      "power button clears the clock text");
            } else {
                check(pos.x() >= timePos.x() + timeWidget->width() + 2,
                      "lock button clears the clock text");
            }
        }
    }

    // QSS text rules must carry the theme's font size. Setting only the family
    // leaves qlabels at Qt's default 10 pt, silently ignoring `[font] normal`
    // and making every panel row taller than the GTK bar.
    {
        xerotop::PanelConfig cpuConfig;
        cpuConfig.kind = "cpu";
        auto cpu = xerotop::buildPanel(cpuConfig, context);
        check(cpu.has_value(), "cpu panel builds");
        if (cpu) {
            cpu->update();
            QWidget *cpuRoot = cpu->widget;
            cpuRoot->setStyleSheet(xerotop::buildStylesheet(theme, config));
            cpuRoot->show();
            QApplication::processEvents();
            QLabel *name = labelWithRole(cpuRoot, "label");
            QLabel *value = labelWithRole(cpuRoot, "value");
            check(name && name->font().pixelSize() == theme.fontNormal,
                  "panel labels use the theme's normal font size");
            check(value && value->font().pixelSize() == theme.fontNormal,
                  "panel values use the theme's normal font size");
        }
    }

    if (failures == 0)
        std::cout << "header panel tests passed\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
