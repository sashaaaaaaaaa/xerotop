// Theme painting tests: the [graph], [meter] and [metrics] theme sections must
// reach the existing widgets without a rebuild. Glossy and flat meters really
// paint differently, grid lines show up, and re-styling a chart never drops its
// history. Everything is rendered offscreen.

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include <QApplication>
#include <QColor>
#include <QImage>
#include <QLayout>
#include <QPainter>
#include <QVBoxLayout>
#include <QWidget>

#include "bar_controller.h"
#include "bar_window.h"
#include "panels/panel_util.h"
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

QImage render(QWidget &widget) {
    QImage image(std::max(1, widget.width()), std::max(1, widget.height()),
                 QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    widget.render(&painter);
    return image;
}

QColor pixel(const QImage &image, int x, int y) {
    return image.pixelColor(std::clamp(x, 0, image.width() - 1),
                            std::clamp(y, 0, image.height() - 1));
}

xerotop::Theme themedTheme() {
    xerotop::Theme theme = xerotop::defaultTheme();
    theme.graphBackground = "#000000";
    theme.graphBackgroundOpacity = 1.0;
    theme.graph.gridColor = "#ff0000";
    theme.graph.gridOpacity = 1.0;
    theme.graph.lineWidth = 1;
    theme.graph.fillOpacity = 0.0;
    theme.metrics.chartGridLines = 2;
    theme.metrics.chartGridWidth = 2;
    theme.meter.track = "#0000ff";
    theme.meter.trackOpacity = 1.0;
    theme.meter.indicator = "#00ff00";
    return theme;
}

void testGraphGrid() {
    const xerotop::Theme theme = themedTheme();
    xerotop::Graph graph(24, xerotop::GraphScale::Fixed, 1.0,
                         {{xerotop::rgbaFromHex("#ffffff", 1.0), false}}, 1.0, false, 0.0, 0.0,
                         Qt::black);
    graph.resize(120, 24);
    graph.setThemeStyle(theme);

    // No samples: only the background and the two grid lines are painted.
    const QImage plain = render(graph);
    const QColor gridPixel = pixel(plain, 60, 8);
    check(gridPixel.red() > 200 && gridPixel.green() < 40 && gridPixel.blue() < 40,
          "chart grid line uses the theme grid colour");
    const QColor gapPixel = pixel(plain, 60, 4);
    check(gapPixel.red() < 40 && gapPixel.green() < 40 && gapPixel.blue() < 40,
          "chart background stays black between grid lines");

    // A theme without grid lines paints a plain background.
    xerotop::Theme noGrid = theme;
    noGrid.metrics.chartGridLines = 0;
    graph.setThemeStyle(noGrid);
    const QImage bare = render(graph);
    const QColor noGridPixel = pixel(bare, 60, 8);
    check(noGridPixel.red() < 40, "disabling grid lines removes them");

    graph.setThemeStyle(theme);
    graph.push({50.0});
    graph.push({60.0});
    const std::size_t samples = graph.sampleCount();
    check(samples == 2, "graph recorded samples");
    graph.setThemeStyle(noGrid);
    check(graph.sampleCount() == samples, "re-styling the chart keeps its history");

    // Standard charts follow the theme height once the widget is flagged.
    xerotop::Graph following(24, xerotop::GraphScale::Fixed, 1.0,
                             {{xerotop::rgbaFromHex("#ffffff", 1.0), false}}, 1.0, false, 0.0,
                             0.0, Qt::black, true);
    xerotop::Theme taller = theme;
    taller.metrics.chartHeight = 30;
    following.setThemeStyle(taller);
    check(following.minimumHeight() == 30, "graph takes the theme chart height");
}

void testMeterStyles() {
    const xerotop::Theme glossy = themedTheme();
    xerotop::Theme flat = glossy;
    flat.meter.style = xerotop::MeterStyle::Flat;

    xerotop::BarMeter meter(8, 100.0, xerotop::rgbaFromHex("#00ff00", 1.0));
    meter.resize(80, 8);
    meter.setValue(100.0);

    meter.setThemeStyle(glossy);
    const QImage glossyImage = render(meter);
    const QColor glossyPixel = pixel(glossyImage, 40, 2);

    meter.setThemeStyle(flat);
    const QImage flatImage = render(meter);
    const QColor flatPixel = pixel(flatImage, 40, 2);

    check(flatPixel.green() > 200 && flatPixel.red() < 20,
          "flat meter is a solid indicator colour");
    check(glossyPixel.red() > flatPixel.red() + 20,
          "glossy meter paints a lighter highlight than flat");
    check(glossyImage != flatImage, "glossy and flat meters render differently");

    // The track colour is theme-owned too (empty meter shows only the track).
    meter.setValue(0.0);
    meter.setThemeStyle(flat);
    const QImage trackImage = render(meter);
    const QColor trackPixel = pixel(trackImage, 40, 4);
    check(trackPixel.blue() > 200 && trackPixel.red() < 20,
          "meter track uses the theme track colour");

    xerotop::CoresMeter cores(24, xerotop::rgbaFromHex("#00ff00", 1.0));
    cores.resize(40, 24);
    cores.setValues({100.0});
    cores.setThemeStyle(glossy);
    const QImage coresGlossy = render(cores);
    cores.setThemeStyle(flat);
    const QImage coresFlat = render(cores);
    check(coresGlossy != coresFlat, "cores meter honours the meter style");
}

void testPanelMetrics() {
    const xerotop::Theme defaults = xerotop::defaultTheme();
    QWidget *box = xerotop::panelBox();
    auto *layout = qobject_cast<QVBoxLayout *>(box->layout());
    check(layout != nullptr, "panel box has a vertical layout");
    if (layout) {
        check(layout->contentsMargins().left() == defaults.metrics.panelPadding,
              "default panel padding");
        check(layout->spacing() == defaults.metrics.panelSpacing, "default panel spacing");
    }
    delete box;

    xerotop::ThemeMetrics metrics;
    metrics.panelPadding = 9;
    metrics.panelSpacing = 5;
    box = xerotop::panelBox(metrics);
    layout = qobject_cast<QVBoxLayout *>(box->layout());
    check(layout != nullptr, "themed panel box has a vertical layout");
    if (layout) {
        check(layout->contentsMargins().left() == 9, "theme panel padding applies");
        check(layout->contentsMargins().right() == 9, "theme panel padding is symmetric");
        check(layout->spacing() == 5, "theme panel spacing applies");
    }
    delete box;
}

void testLiveRestyle() {
    xerotop::Config config = xerotop::defaultConfig();
    config.panel.clear();
    // Keep the bar to meter panels only: no taskbar/tray hosts are created.
    for (const char *kind : {"cpu", "memory", "volume", "battery"}) {
        xerotop::PanelConfig panel = xerotop::defaultPanelConfig();
        panel.kind = kind;
        panel.graph = true;
        panel.showLabel = true;
        config.panel.push_back(panel);
    }
    config.bar.meterThickness = 0; // let the theme choose the meter height

    xerotop::Theme theme = xerotop::defaultTheme();
    xerotop::BarController controller(config, theme);
    xerotop::BarWindow window(&controller);

    const auto graphs = window.findChildren<xerotop::Graph *>();
    check(!graphs.empty(), "bar built meter charts");
    if (graphs.empty())
        return;
    // The bar primes every panel once when it is built, so start from the
    // current sample count and only assert that the new samples are kept.
    std::vector<std::size_t> counts;
    for (xerotop::Graph *graph : graphs) {
        const std::size_t before = graph->sampleCount();
        graph->push({40.0});
        graph->push({55.0});
        graph->push({70.0});
        counts.push_back(graph->sampleCount());
        check(counts.back() == before + 3, "bar chart recorded samples");
    }

    const auto meters = window.findChildren<xerotop::BarMeter *>();
    check(!meters.empty(), "bar built level meters");
    const int beforeHeight = meters.empty() ? 0 : meters.front()->minimumHeight();
    check(beforeHeight == 7, "fallback meter height is 7 px");

    xerotop::Theme styled = theme;
    styled.meter.style = xerotop::MeterStyle::Flat;
    styled.metrics.chartGridLines = 2;
    styled.metrics.chartHeight = 30;
    styled.metrics.meterHeight = 11;
    styled.metrics.panelPadding = 9;
    styled.metrics.panelSpacing = 5;

    const xerotop::ApplyResult result = controller.apply(config, styled);
    check(result.ok, "metrics-only theme edit applies");
    check(result.needs.restyle && !result.needs.full,
          "metrics-only theme edit is a restyle, not a rebuild");

    bool historyKept = true;
    for (qsizetype i = 0; i < graphs.size(); ++i)
        historyKept = historyKept && graphs[i]->sampleCount() == counts[i];
    check(historyKept, "theme restyle keeps chart history");
    check(graphs.front()->minimumHeight() == 30, "theme restyle changes chart height");
    check(!meters.empty() && meters.front()->minimumHeight() == 11,
          "theme restyle changes meter height");

    bool paddingApplied = true;
    int panels = 0;
    for (QWidget *widget : window.findChildren<QWidget *>()) {
        if (widget->property("role").toString() != QLatin1String("panel"))
            continue;
        ++panels;
        if (auto *layout = qobject_cast<QVBoxLayout *>(widget->layout()))
            paddingApplied = paddingApplied && layout->contentsMargins().left() == 9 &&
                             layout->spacing() == 5;
    }
    check(panels > 0, "panel boxes exist on the bar");
    check(paddingApplied, "theme restyle changes panel padding/spacing");
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);

    testGraphGrid();
    testMeterStyles();
    testPanelMetrics();
    testLiveRestyle();

    if (failures == 0)
        std::cout << "theme style tests passed\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
