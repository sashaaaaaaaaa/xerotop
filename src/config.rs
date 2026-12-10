//! Compatibility shim: the TOML schema lives in `xerotop-common` so the bar and
//! the Qt prefs app share one definition. Existing `crate::config::…` paths keep
//! working.

pub use xerotop_common::config::*;
