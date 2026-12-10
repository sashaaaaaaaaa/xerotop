//! Graph drawing palette. Lives here (rather than in `panels`) so themes can
//! produce it without the UI toolkit.

/// Linear RGBA, components in 0.0..=1.0.
pub type Rgba = (f64, f64, f64, f64);

/// Graph drawing palette — a named set of colors reused across panels. Comes
/// from the active theme; the defaults reproduce the original look.
#[derive(Clone, Copy)]
pub struct Palette {
    pub green: Rgba,
    pub cyan: Rgba,
    pub amber: Rgba,
    pub red: Rgba,
    pub violet: Rgba,
}

impl Default for Palette {
    fn default() -> Self {
        Self {
            green: (0.40, 1.0, 0.40, 0.9),
            cyan: (0.40, 0.8, 1.0, 0.9),
            amber: (1.0, 0.75, 0.30, 0.9),
            red: (1.0, 0.45, 0.40, 0.9),
            violet: (0.78, 0.55, 1.0, 0.9),
        }
    }
}
