//! Compatibility shim: the TOML schema lives in `xerotop-common` so the (future)
//! Qt prefs app can share it. Existing `crate::config::…` paths keep working.

pub use xerotop_common::config::*;
pub use xerotop_common::panel_kinds::{PANEL_KINDS, default_panel, has_graph, has_label_toggle};
