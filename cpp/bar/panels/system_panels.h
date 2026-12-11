// Taskbar and tray panels. Both are rendered from process-lifetime host
// snapshots (wayland / D-Bus) instead of the central tick: the host signals a
// new list and the panel just repopulates its row of buttons.

#pragma once

#include <optional>

#include "panel.h"

namespace xerotop {

/// Build the taskbar (`tasks`) or tray panel, or nullopt for other kinds.
std::optional<Panel> buildSystemPanel(const PanelConfig &config,
                                      const PanelContext &context);

} // namespace xerotop
