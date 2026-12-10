// xerotop — a gkrellm-style, battery-conscious Wayland system monitor.
// Single process: native /proc & /sys metrics, GTK4 + layer-shell, TOML config,
// one central battery-aware scheduler. No subprocesses, no fork storm.

mod bar;
mod config;
mod dbus;
mod mail;
mod metrics;
mod panels;
mod power;
mod prefs;
mod taskbar;
mod theme;
mod theme_switch;
mod tier;
mod tray;
mod weather;
mod widgets;
mod x11_lookup;

use gtk::Application;
use gtk::glib;
use gtk::prelude::*;

const APP_ID: &str = "cc.xeron.xerotop";

fn main() -> glib::ExitCode {
    // Open the prefs window on launch with `xerotop --prefs`. Read from env so
    // GApplication's own option parser doesn't choke on the flag. Prefer the
    // separate `xerotop-prefs` app; fall back to the in-process window until it
    // is installed.
    let open_prefs = std::env::args().any(|a| a == "--prefs");
    if open_prefs && spawn_prefs() {
        return glib::ExitCode::SUCCESS;
    }

    let app = Application::builder().application_id(APP_ID).build();
    app.connect_activate(move |app| {
        let bar = bar::build(app, config::load());
        dbus::register(app, &bar);
        theme_switch::init(&bar);
        if open_prefs {
            prefs::open(&bar);
        }
    });
    // Pass no args through to GApplication (we handled them above).
    app.run_with_args::<&str>(&[])
}

/// Launch the separate preferences app. Returns false if it is not installed
/// (the caller then falls back to the in-process GTK window).
pub(crate) fn spawn_prefs() -> bool {
    // Prefer a sibling binary (a build tree or `/usr/bin`), then `PATH`.
    let sibling = std::env::current_exe()
        .ok()
        .and_then(|p| p.parent().map(|d| d.join("xerotop-prefs")))
        .filter(|p| p.is_file());
    let mut candidates: Vec<std::ffi::OsString> = Vec::new();
    if let Some(p) = sibling {
        candidates.push(p.into_os_string());
    }
    candidates.push("xerotop-prefs".into());
    for exe in candidates {
        if std::process::Command::new(&exe).spawn().is_ok() {
            return true;
        }
    }
    false
}
