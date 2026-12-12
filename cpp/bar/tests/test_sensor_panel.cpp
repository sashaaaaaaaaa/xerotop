// Sensor panel layout tests: GTK draws each temp row as label, level bar,
// reading, trend graph. Build the panel offscreen, so no compositor is needed.

#include <cstdlib>
#include <iostream>
#include <string>

#include <QApplication>
#include <QLabel>
#include <QString>
#include <QWidget>

#include "config.h"
#include "panels/panel.h"
#include "style.h"
#include "theme.h"
#include "widgets/meter_widgets.h"

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);

    xerotop::Config config = xerotop::defaultConfig();
    config.panel.clear();
    xerotop::PanelConfig panelConfig;
    panelConfig.kind = "sensors";
    panelConfig.graph = true;
    config.panel.push_back(panelConfig);

    const xerotop::Theme theme = xerotop::defaultTheme();
    xerotop::PanelContext context{
        config, theme, false, true,
        [&config]() -> const xerotop::Config & { return config; }, nullptr, nullptr};
    auto panel = xerotop::buildPanel(panelConfig, context);
    check(panel.has_value(), "sensors panel builds");
    if (!panel)
        return EXIT_FAILURE;

    panel->update();
    QWidget *root = panel->widget;
    root->setStyleSheet(xerotop::buildStylesheet(theme, config));
    root->show();
    QApplication::processEvents();

    int rowsChecked = 0;
    for (xerotop::Graph *graph : root->findChildren<xerotop::Graph *>()) {
        QWidget *row = graph->parentWidget();
        if (!row)
            continue;

        xerotop::BarMeter *bar = nullptr;
        for (xerotop::BarMeter *candidate : row->findChildren<xerotop::BarMeter *>())
            bar = candidate;
        QLabel *value = nullptr;
        for (QLabel *candidate : row->findChildren<QLabel *>()) {
            if (candidate->property("role").toString() == QLatin1String("value"))
                value = candidate;
        }

        if (!bar || !value)
            continue; // voltage rows have a reading + graph but no level bar
        check(bar->x() < value->x(), "sensor reading follows the level bar");
        check(value->x() + value->width() <= graph->x(),
              "sensor trend graph follows the reading");
        ++rowsChecked;
    }
    check(rowsChecked > 0, "sensor panel has a temperature row with a graph");

    if (failures == 0)
        std::cout << "sensor panel tests passed\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
