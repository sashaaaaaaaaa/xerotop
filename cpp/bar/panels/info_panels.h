// Info panels that are driven by background samplers rather than the central
// tick: mail counts from a Maildir and weather from wttr.in. Ported from the
// mail/weather branches of src/panels.rs.

#pragma once

#include <optional>

#include "panel.h"

namespace xerotop {

/// Build the mail or weather panel, or nullopt for other kinds.
std::optional<Panel> buildInfoPanel(const PanelConfig &config, const PanelContext &context);

} // namespace xerotop
