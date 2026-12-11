// Metric panel builders: CPU, memory, GPU, disk, net, uptime, keyboard, cores,
// top, and the battery/volume/brightness level meters. Ported from the
// per-kind branches of src/panels.rs.

#pragma once

#include <optional>

#include "panel.h"

namespace xerotop {

/// Build a metric panel, or nullopt when the kind is handled elsewhere.
std::optional<Panel> buildMetricPanel(const PanelConfig &config, const PanelContext &context);

} // namespace xerotop
