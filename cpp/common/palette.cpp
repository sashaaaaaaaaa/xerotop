#include "palette.h"

namespace xerotop {

Palette defaultPalette() {
    return Palette{
        .green = Rgba{0.40, 1.0, 0.40, 0.9},
        .cyan = Rgba{0.40, 0.8, 1.0, 0.9},
        .amber = Rgba{1.0, 0.75, 0.30, 0.9},
        .red = Rgba{1.0, 0.45, 0.40, 0.9},
        .violet = Rgba{0.78, 0.55, 1.0, 0.9},
    };
}

} // namespace xerotop
