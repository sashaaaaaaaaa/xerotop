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
    // Launch the separate Qt preferences app with `xerotop --prefs` and exit.
    // Read from the environment so GApplication's option parser doesn't see it.
    if std::env::args().any(|a| a == "--prefs") {
        if spawn_prefs() {
            return glib::ExitCode::SUCCESS;
        }
        eprintln!("xerotop: cannot find xerotop-prefs");
        return glib::ExitCode::FAILURE;
    }

    let app = Application::builder().application_id(APP_ID).build();
    app.connect_activate(move |app| {
        let bar = bar::build(app, config::load());
        dbus::register(app, &bar);
        theme_switch::init(&bar);
    });
    // Pass no args through to GApplication (we handled them above).
    app.run_with_args::<&str>(&[])
}

/// Launch the separate Qt preferences app. Returns false if it is not
/// installed next to the bar or in `PATH`.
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
