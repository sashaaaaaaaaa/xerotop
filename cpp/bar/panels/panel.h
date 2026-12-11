// A panel: its widget, its base update interval, and the callback the central
// scheduler invokes when the panel is due. Builders live in panels/.

#pragma once

#include <functional>
#include <optional>

#include <QWidget>

#include "config.h"
#include "theme.h"

namespace xerotop {

struct Panel {
    QWidget *widget = nullptr;
    double interval = 1.0;
    std::function<void()> update;
    /// Toggle per-frame graph scrolling in place (AC<->battery transitions).
    std::function<void(bool)> setSmooth;
};

struct PanelContext {
    const Config &config;
    const Theme &theme;
    bool horizontal = false;
    bool smooth = true;
    /// Resolve the controller's current config at call time. Header buttons use
    /// this so command-only edits apply live (the `header` tier).
    std::function<const Config &()> currentConfig;
};

/// Build a panel from its config, or nullopt for an unknown type. Phase 3
/// implements the header/clock and a placeholder for the metric panels; the
/// remaining builders land with the metrics port.
std::optional<Panel> buildPanel(const PanelConfig &config, const PanelContext &context);

} // namespace xerotop
