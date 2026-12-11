// QSS generation and background painting for the bar surface. The theme
// palette is shared with the common library; this file only maps it onto Qt
// style rules and the rounded background path.

#pragma once

#include <QColor>
#include <QFont>
#include <QString>

#include "config.h"
#include "theme.h"

namespace xerotop {

/// Per-corner radii after applying the edge/align/length rules.
struct BarCorners {
    int topLeft = 0;
    int topRight = 0;
    int bottomLeft = 0;
    int bottomRight = 0;
};

BarCorners barCorners(const BarConfig &bar);

/// The bar fill (theme background at the configured opacity).
QColor barBackground(const Theme &theme, const Config &config);

/// The effective font (config overrides win over theme defaults).
QFont barFont(const Theme &theme, const Config &config);

/// The stylesheet applied to the bar window only (not the prefs window).
QString buildStylesheet(const Theme &theme, const Config &config);

} // namespace xerotop
