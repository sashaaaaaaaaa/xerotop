// The layer-shell bar surface. Owns the panel widgets, the central scheduler
// and the live-apply tiers. Layer-shell is attached to this window only (Qt 6.5
// per-window API), so the prefs window stays a normal xdg-toplevel.

#pragma once

#include <memory>
#include <vector>

#include <QSize>
#include <QWidget>

#include "bar_controller.h"
#include "panels/panel.h"
#include "scheduler.h"
#include "theme_assets.h"

class QBoxLayout;
class QContextMenuEvent;
class QPaintEvent;
class QScreen;

namespace xerotop {

class TaskbarHost;
class TrayHost;

class BarWindow : public QWidget {
    Q_OBJECT

public:
    explicit BarWindow(BarController *controller, QWidget *parent = nullptr);
    ~BarWindow() override;

    /// Configure layer-shell, then map the surface.
    void showBar();

    /// Full rebuild: styling, geometry and every panel (resets graph history).
    void apply();
    /// CSS/font only; panels and graph history survive.
    void restyle();
    /// Window geometry only; panels and graph history survive.
    void relayout();

    void requestPreferences();

signals:
    void preferencesRequested();
    void quitRequested();

protected:
    void contextMenuEvent(QContextMenuEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void onControllerChanged();
    void onTick();
    void clearPanels();
    void rebuildPanels();
    /// Tighten the gap between panels when the bar is too short for their
    /// natural size, so Qt does not squeeze (and clip) the panel contents.
    void updatePanelSpacing();
    /// Re-measure width-dependent panel rows (sensors, meters, elided text).
    void refreshPanelLayouts();
    /// Re-apply theme metrics and graph/meter painting to existing widgets
    /// without rebuilding the panels (keeps graph history).
    void applyThemeStyles();
    /// Apply the shell geometry. Returns true when the geometry changed.
    bool configureShell();
    QScreen *targetScreen() const;

    BarController *m_controller = nullptr;
    QBoxLayout *m_layout = nullptr;
    std::vector<Panel> m_panels;
    PanelScheduler m_scheduler;
    /// Stable image-surface cache for the current theme pack.
    ThemeAssets m_assets;

    // Spawned lazily on the first taskbar/tray panel and kept for the process
    // lifetime, so live rebuilds never create a second Wayland listener or
    // StatusNotifier host.
    std::unique_ptr<TaskbarHost> m_taskbarHost;
    std::unique_ptr<TrayHost> m_trayHost;

    // Cached layer-shell state so the per-tick relayout doesn't spam the
    // compositor with identical requests.
    bool m_shellValid = false;
    int m_shellAnchors = 0;
    int m_shellLayer = -1;
    int m_shellZone = -1;
    QSize m_shellSize;
    QScreen *m_shellScreen = nullptr;
};

} // namespace xerotop
