//! Compatibility shim: theme resolution lives in `xerotop-common` so the bar and
//! the Qt prefs app share one implementation. Existing `crate::theme::…` paths
//! keep working.

pub use xerotop_common::theme::*;
