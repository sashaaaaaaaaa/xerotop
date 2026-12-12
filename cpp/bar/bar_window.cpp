#include "bar_window.h"

#include <algorithm>
#include <iostream>

#include <LayerShellQt/window.h>

#include <QApplication>
#include <QBoxLayout>
#include <QContextMenuEvent>
#include <QGuiApplication>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

#include "panels/panel.h"
#include "panels/panel_util.h"
#include "platform/power.h"
#include "platform/taskbar.h"
#include "platform/tray.h"
#include "style.h"
#include "widgets/meter_widgets.h"

namespace xerotop {
namespace {

bool isHorizontal(Edge edge) { return edge == Edge::Top || edge == Edge::Bottom; }

/// Clockwise rounded path with independent corner radii.
QPainterPath roundedPath(const QRectF &rect, BarCorners corners) {
    const qreal maxRadius = std::min(rect.width(), rect.height()) / 2.0;
    const qreal tl = std::clamp<qreal>(corners.topLeft, 0, maxRadius);
    const qreal tr = std::clamp<qreal>(corners.topRight, 0, maxRadius);
    const qreal bl = std::clamp<qreal>(corners.bottomLeft, 0, maxRadius);
    const qreal br = std::clamp<qreal>(corners.bottomRight, 0, maxRadius);

    const qreal left = rect.left();
    const qreal top = rect.top();
    const qreal right = rect.right();
    const qreal bottom = rect.bottom();

    QPainterPath path;
    path.moveTo(left + tl, top);
    path.lineTo(right - tr, top);
    if (tr > 0)
        path.arcTo(QRectF(right - 2 * tr, top, 2 * tr, 2 * tr), 90, -90);
    path.lineTo(right, bottom - br);
    if (br > 0)
        path.arcTo(QRectF(right - 2 * br, bottom - 2 * br, 2 * br, 2 * br), 0, -90);
    path.lineTo(left + bl, bottom);
    if (bl > 0)
        path.arcTo(QRectF(left, bottom - 2 * bl, 2 * bl, 2 * bl), 270, -90);
    path.lineTo(left, top + tl);
    if (tl > 0)
        path.arcTo(QRectF(left, top, 2 * tl, 2 * tl), 180, -90);
    path.closeSubpath();
    return path;
}

LayerShellQt::Window::Layer shellLayer(Layer layer) {
    switch (layer) {
    case Layer::Background: return LayerShellQt::Window::LayerBackground;
    case Layer::Bottom: return LayerShellQt::Window::LayerBottom;
    case Layer::Top: return LayerShellQt::Window::LayerTop;
    case Layer::Overlay: return LayerShellQt::Window::LayerOverlay;
    }
    return LayerShellQt::Window::LayerTop;
}

} // namespace

BarWindow::BarWindow(BarController *controller, QWidget *parent)
    : QWidget(parent), m_controller(controller), m_scheduler(this) {
    setObjectName(QStringLiteral("barRoot"));
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_StyledBackground);
    setAttribute(Qt::WA_NoSystemBackground);

    m_layout = new QBoxLayout(QBoxLayout::TopToBottom, this);
    m_layout->setContentsMargins(6, 6, 6, 6);
    m_layout->setSpacing(2);

    connect(m_controller, &BarController::stateChanged, this, &BarWindow::onControllerChanged);
    connect(&m_scheduler, &PanelScheduler::ticked, this, &BarWindow::onTick);

    // Create the native window now so layer-shell can attach before the first
    // show: scope is consumed when the shell surface is created.
    winId();
    if (QWindow *handle = windowHandle()) {
        connect(handle, &QWindow::screenChanged, this, &BarWindow::relayout);
    }
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &BarWindow::relayout);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &BarWindow::relayout);

    apply();
}

BarWindow::~BarWindow() { m_scheduler.stop(); }

void BarWindow::showBar() {
    winId();
    configureShell();
    show();
}

void BarWindow::clearPanels() {
    m_scheduler.stop();
    m_panels.clear();
    while (QLayoutItem *item = m_layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
}

/// GTK allocates each panel its natural size and lets the bar overflow when the
/// content is taller than the surface. Qt's QBoxLayout instead squeezes the
/// widgets below their size hints when space runs out, which clips glyphs
/// *inside* a panel (e.g. the TOP rows). Tighten the gap between panels first,
/// down to zero, so their contents keep their natural height. This still fits
/// the whole panel set when it is only slightly taller than the bar.
void BarWindow::updatePanelSpacing() {
    constexpr int preferredSpacing = 2;
    const QMargins margins = m_layout->contentsMargins();
    const bool horizontal = m_layout->direction() == QBoxLayout::LeftToRight;
    const int available = horizontal ? width() - margins.left() - margins.right()
                                     : height() - margins.top() - margins.bottom();

    int needed = 0;
    for (Panel &panel : m_panels) {
        panel.widget->ensurePolished();
        const QSize hint = panel.widget->sizeHint();
        needed += horizontal ? hint.width() : hint.height();
    }

    int spacing = preferredSpacing;
    const int gaps = std::max(0, static_cast<int>(m_panels.size()) - 1);
    while (spacing > 0 && needed + spacing * gaps > available)
        --spacing;
    m_layout->setSpacing(spacing);
}

void BarWindow::refreshPanelLayouts() {
    for (Panel &panel : m_panels) {
        if (panel.relayout)
            panel.relayout();
    }
}

void BarWindow::applyThemeStyles() {
    const Theme &theme = m_controller->theme();
    const Config &config = m_controller->config();

    const int meterHeight = config.bar.meterThickness > 0
                                ? std::max(2, config.bar.meterThickness)
                                : std::max(2, theme.metrics.meterHeight > 0
                                                   ? theme.metrics.meterHeight
                                                   : 7);
    for (Graph *graph : findChildren<Graph *>()) {
        graph->setThemeAssets(&m_assets);
        graph->setThemeStyle(theme);
    }
    for (BarMeter *meter : findChildren<BarMeter *>()) {
        meter->setThemeAssets(&m_assets);
        meter->setThemeStyle(theme);
        meter->setMeterHeight(meterHeight);
    }
    for (CoresMeter *meter : findChildren<CoresMeter *>())
        meter->setThemeStyle(theme);
    for (PanelFrame *panel : findChildren<PanelFrame *>())
        panel->setTheme(theme, &m_assets);

    const int padding = std::max(0, theme.metrics.panelPadding);
    const int spacing = std::max(0, theme.metrics.panelSpacing);
    for (QWidget *panel : findChildren<QWidget *>()) {
        if (panel->property("role").toString() != QLatin1String("panel"))
            continue;
        if (auto *layout = qobject_cast<QVBoxLayout *>(panel->layout())) {
            layout->setContentsMargins(padding, 0, padding, 0);
            layout->setSpacing(spacing);
        }
    }
}

void BarWindow::apply() {
    m_scheduler.stop();
    clearPanels();
    restyle();
    relayout();
    rebuildPanels();
}

void BarWindow::restyle() {
    const Config &config = m_controller->config();
    const Theme &theme = m_controller->theme();
    setFont(barFont(theme, config));
    setStyleSheet(buildStylesheet(theme, config));
    m_assets.setTheme(theme);
    // Theme metrics and meter/chart styles apply to the existing widgets, so a
    // metrics-only edit never rebuilds the panels (and never drops graph
    // history).
    applyThemeStyles();
    // A font-size/theme edit changes both the panel size hints and the row
    // metrics (icons, value widths); let width-aware rows re-measure before
    // the panel spacing is recomputed.
    refreshPanelLayouts();
    updatePanelSpacing();
    // The root fill is painted by paintEvent; a color/opacity/corner change is
    // not necessarily visible to the style engine, so request a repaint.
    update();
}

void BarWindow::relayout() {
    const BarConfig &bar = m_controller->config().bar;
    m_layout->setDirection(isHorizontal(bar.edge) ? QBoxLayout::LeftToRight
                                                  : QBoxLayout::TopToBottom);
    // A length/thickness edit changes how much room the panels have. The
    // per-tick relayout is a no-op when the shell geometry is unchanged.
    if (configureShell()) {
        refreshPanelLayouts();
        updatePanelSpacing();
    }
}

QScreen *BarWindow::targetScreen() const {
    const std::string &monitor = m_controller->config().bar.monitor;
    const QList<QScreen *> screens = QGuiApplication::screens();
    if (monitor != "auto") {
        const QString wanted = QString::fromStdString(monitor);
        for (QScreen *screen : screens) {
            if (screen->name() == wanted)
                return screen;
        }
    }
    if (QWindow *handle = windowHandle()) {
        if (QScreen *screen = handle->screen())
            return screen;
    }
    return screens.isEmpty() ? nullptr : screens.front();
}

bool BarWindow::configureShell() {
    QWindow *handle = windowHandle();
    if (!handle) {
        winId();
        handle = windowHandle();
    }
    if (!handle)
        return false;

    auto *shell = LayerShellQt::Window::get(handle);
    if (!shell) {
        std::cerr << "xerotop-qt: layer-shell is unavailable; falling back to a normal window\n";
        return false;
    }

    const BarConfig &bar = m_controller->config().bar;
    const bool horizontal = isHorizontal(bar.edge);
    QScreen *screen = targetScreen();

    const int thickness = std::max(1, bar.thickness);
    int length = std::max(1, bar.length.px);
    if (bar.length.full) {
        length = screen ? (horizontal ? screen->geometry().width() : screen->geometry().height())
                        : thickness;
        length = std::max(1, length);
    }
    const QSize desired = horizontal ? QSize(length, thickness) : QSize(thickness, length);

    LayerShellQt::Window::Anchors anchors;
    LayerShellQt::Window::Anchor main = LayerShellQt::Window::AnchorNone;
    LayerShellQt::Window::Anchor start = LayerShellQt::Window::AnchorNone;
    LayerShellQt::Window::Anchor end = LayerShellQt::Window::AnchorNone;
    switch (bar.edge) {
    case Edge::Right:
        main = LayerShellQt::Window::AnchorRight;
        start = LayerShellQt::Window::AnchorTop;
        end = LayerShellQt::Window::AnchorBottom;
        break;
    case Edge::Left:
        main = LayerShellQt::Window::AnchorLeft;
        start = LayerShellQt::Window::AnchorTop;
        end = LayerShellQt::Window::AnchorBottom;
        break;
    case Edge::Top:
        main = LayerShellQt::Window::AnchorTop;
        start = LayerShellQt::Window::AnchorLeft;
        end = LayerShellQt::Window::AnchorRight;
        break;
    case Edge::Bottom:
        main = LayerShellQt::Window::AnchorBottom;
        start = LayerShellQt::Window::AnchorLeft;
        end = LayerShellQt::Window::AnchorRight;
        break;
    }
    anchors |= main;
    if (bar.length.full) {
        anchors |= start;
        anchors |= end;
    } else {
        switch (bar.align) {
        case Align::Start: anchors |= start; break;
        case Align::End: anchors |= end; break;
        case Align::Center: break;
        }
    }

    const LayerShellQt::Window::Layer layer = shellLayer(bar.layer);
    const int zone = (bar.layer == Layer::Top || bar.layer == Layer::Overlay) ? thickness : 0;

    const bool unchanged = m_shellValid &&
                           static_cast<int>(anchors.toInt()) == m_shellAnchors &&
                           static_cast<int>(layer) == m_shellLayer && zone == m_shellZone &&
                           desired == m_shellSize && screen == m_shellScreen;
    if (!unchanged) {
        shell->setScope(QStringLiteral("xerotop-qt"));
        shell->setCloseOnDismissed(false);
        shell->setActivateOnShow(false);
        shell->setKeyboardInteractivity(
            LayerShellQt::Window::KeyboardInteractivityNone);
        shell->setLayer(layer);
        shell->setAnchors(anchors);
        shell->setExclusiveZone(zone);
        shell->setWantsToBeOnActiveScreen(false);
        if (screen)
            shell->setScreen(screen);
        shell->setDesiredSize(desired);

        m_shellValid = true;
        m_shellAnchors = anchors.toInt();
        m_shellLayer = static_cast<int>(layer);
        m_shellZone = zone;
        m_shellSize = desired;
        m_shellScreen = screen;
    }

    setFixedSize(desired);
    return !unchanged;
}

void BarWindow::rebuildPanels() {
    const Config &config = m_controller->config();
    const Theme &theme = m_controller->theme();
    const bool horizontal = isHorizontal(config.bar.edge);
    const bool smooth = onBattery() ? config.bar.smoothBattery : config.bar.smooth;

    bool wantsTaskbar = false;
    bool wantsTray = false;
    for (const PanelConfig &panel : config.panel) {
        if (panel.kind == "tasks")
            wantsTaskbar = true;
        else if (panel.kind == "tray")
            wantsTray = true;
    }
    if (wantsTaskbar && !m_taskbarHost)
        m_taskbarHost = std::make_unique<TaskbarHost>();
    if (wantsTray && !m_trayHost)
        m_trayHost = std::make_unique<TrayHost>();

    PanelContext context{config, theme, horizontal, smooth, {}};
    context.currentConfig = [this]() -> const Config & { return m_controller->config(); };
    context.taskbar = m_taskbarHost.get();
    context.tray = m_trayHost.get();
    context.assets = &m_assets;

    const auto build = [&](const PanelConfig &panelConfig) {
        if (auto panel = buildPanel(panelConfig, context)) {
            m_layout->addWidget(panel->widget);
            m_panels.push_back(std::move(*panel));
        }
    };
    if (config.bar.reverse) {
        for (auto it = config.panel.rbegin(); it != config.panel.rend(); ++it)
            build(*it);
    } else {
        for (const PanelConfig &panelConfig : config.panel)
            build(panelConfig);
    }

    // GTK packs panels at the start of the box; the remainder of a full-length
    // bar stays empty instead of stretching the panels to fill it.
    m_layout->addStretch(1);

    // Prime once so the bar is not blank before the first tick.
    for (Panel &panel : m_panels) {
        if (panel.update)
            panel.update();
    }

    updatePanelSpacing();

    // Panels only receive their real width once the bar layout has run. Queue
    // one re-measure so narrow rows settle before the first paint (the resize
    // events usually do this already, but a panel whose hint fits exactly may
    // never be resized).
    QTimer::singleShot(0, this, [this] {
        refreshPanelLayouts();
        updatePanelSpacing();
    });

    m_scheduler.start(&m_panels, config.power.batteryIntervalMultiplier, config.bar.smooth,
                      config.bar.smoothBattery);
}

void BarWindow::onTick() {
    // Cheap: configureShell caches identical requests, and this keeps the bar
    // pinned when outputs are added, removed or resized.
    relayout();
}

void BarWindow::onControllerChanged() {
    const Needs needs = m_controller->pendingNeeds();
    if (needs.full) {
        apply();
        return;
    }
    if (needs.restyle)
        restyle();
    if (needs.relayout)
        relayout();
    // `mail` and `header` edits are read live by their panels (the header
    // command is resolved at click time), so they need no rebuild here.
    if (needs.mail) {
        for (Panel &panel : m_panels) {
            if (panel.mailConfigChanged)
                panel.mailConfigChanged();
        }
    }
    if (needs.smooth) {
        const BarConfig &bar = m_controller->config().bar;
        const bool smooth = onBattery() ? bar.smoothBattery : bar.smooth;
        for (Panel &panel : m_panels) {
            if (panel.setSmooth)
                panel.setSmooth(smooth);
        }
    }
    // themeSync is driven by the app-level theme switcher (Phase 5).
}

void BarWindow::requestPreferences() { emit preferencesRequested(); }

void BarWindow::paintEvent(QPaintEvent *) {
    const BarConfig &bar = m_controller->config().bar;
    const Theme &theme = m_controller->theme();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QPainterPath path = roundedPath(QRectF(rect()), barCorners(bar));

    if (theme.surfaces.bar) {
        painter.save();
        painter.setClipPath(path);
        if (!m_assets.paint(painter, QRectF(rect()), *theme.surfaces.bar))
            painter.fillPath(path, barBackground(theme, m_controller->config()));
        painter.restore();
        return;
    }
    painter.fillPath(path, barBackground(theme, m_controller->config()));
}

void BarWindow::contextMenuEvent(QContextMenuEvent *event) {
    // Only dead space: interactive panels own their right-clicks.
    bool interactive = false;
    for (QWidget *widget = childAt(event->pos()); widget && widget != this;
         widget = widget->parentWidget()) {
        if (widget->property("interactive").toBool()) {
            interactive = true;
            break;
        }
    }
    if (interactive) {
        event->ignore();
        return;
    }

    QMenu menu(this);
    menu.setProperty("role", "ctx-menu");
    QAction *preferences = menu.addAction(tr("Preferences"));
    menu.addSeparator();
    QAction *quit = menu.addAction(tr("Quit xerotop-qt"));
    QAction *chosen = menu.exec(event->globalPos());
    if (chosen == preferences)
        requestPreferences();
    else if (chosen == quit)
        emit quitRequested();
    event->accept();
}

} // namespace xerotop
