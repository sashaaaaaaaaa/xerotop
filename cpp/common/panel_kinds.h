// The canonical panel-kind table. One list drives the prefs add menu and the
// "is this toggle meaningful?" checks.

#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

#include "config.h"

namespace xerotop {

struct PanelKind {
    std::string_view id;
    std::string_view label;
    bool graph;
    bool labelToggle;
};

const std::array<PanelKind, 19> &panelKinds();
const PanelKind *panelKind(std::string_view id);
bool hasGraph(std::string_view id);
bool hasLabelToggle(std::string_view id);

/// The TOML a newly added panel starts from.
std::string defaultPanelToml(std::string_view id);

/// Defaults for a newly added panel. Unknown ids clamp to `header`.
PanelConfig defaultPanel(std::string_view id);

} // namespace xerotop
