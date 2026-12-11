#pragma once

#include "panel.h"

namespace xerotop {

std::optional<Panel> buildHeaderPanel(const PanelConfig &config, const PanelContext &context);

} // namespace xerotop
