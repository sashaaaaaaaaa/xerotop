//! Toolkit-agnostic pieces shared by the GTK bar and (later) the Qt prefs app:
//! the TOML schema, theme resolution, the graph palette and the live-apply
//! tier classifier. Nothing here may depend on GTK or Qt.

pub mod config;
pub mod header;
pub mod palette;
pub mod panel_kinds;
pub mod sensors;
pub mod theme;
pub mod tier;
