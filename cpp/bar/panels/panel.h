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
    /// Re-read the live mail config after a `mail`-tier change (no rebuild).
    std::function<void()> mailConfigChanged;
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

/// Build a panel from its config, or nullopt for an unknown type. Header/clock,
/// metric panels and the sampler-driven mail/weather panels are implemented;
/// the taskbar and tray land with the platform integrations.
std::optional<Panel> buildPanel(const PanelConfig &config, const PanelContext &context);

} // namespace xerotop
