// Graph drawing palette. Kept toolkit-free so themes can produce it without
// the bar.

#pragma once

namespace xerotop {

/// Linear RGBA, components in 0.0..=1.0.
struct Rgba {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    double a = 1.0;

    bool operator==(const Rgba &) const = default;
};

struct Palette {
    Rgba green;
    Rgba cyan;
    Rgba amber;
    Rgba red;
    Rgba violet;

    bool operator==(const Palette &) const = default;
};

Palette defaultPalette();

} // namespace xerotop
