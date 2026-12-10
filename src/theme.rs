//! Compatibility shim: theme resolution lives in `xerotop-common` so the
//! (future) Qt prefs app can share it. Existing `crate::theme::…` paths keep
//! working.

pub use xerotop_common::theme::*;
