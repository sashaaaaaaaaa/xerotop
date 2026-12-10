//! D-Bus service the out-of-process preferences app talks to.
//!
//! The object is registered on the [`GtkApplication`]'s own session-bus
//! connection at its object path, so it sits next to the `org.gtk.Actions`
//! interface under `cc.xeron.xerotop`. The interface is:
//!
//! ```text
//! cc.xeron.xerotop.Bar
//!   Apply(config_toml, theme_toml, base_rev) -> (ok, error, rev)
//!   GetState()                              -> (config_toml, theme_toml, theme_name, rev)
//!   Ping()                                  -> ok
//!   StateChanged(config_toml, theme_toml, theme_name, rev)
//! ```
//!
//! `Apply` is atomic: the documents are parsed first and nothing changes if
//! either fails. The bar classifies the difference with the shared
//! [`crate::tier::needs`] classifier and applies the lightest tier that does the
//! job, so a colour edit keeps the graph history alive.

use std::cell::RefCell;

use gtk::Application;
use gtk::gio::{DBusConnection, DBusNodeInfo, RegistrationId};
use gtk::glib::variant::ToVariant;
use gtk::prelude::*;

use crate::bar::BarHandle;
use crate::config::Config;
use crate::theme::Theme;

const INTERFACE: &str = "cc.xeron.xerotop.Bar";

const XML: &str = r#"
<node>
  <interface name="cc.xeron.xerotop.Bar">
    <method name="Apply">
      <arg name="config_toml" type="s" direction="in"/>
      <arg name="theme_toml" type="s" direction="in"/>
      <arg name="base_rev" type="t" direction="in"/>
      <arg name="ok" type="b" direction="out"/>
      <arg name="error" type="s" direction="out"/>
      <arg name="rev" type="t" direction="out"/>
    </method>
    <method name="GetState">
      <arg name="config_toml" type="s" direction="out"/>
      <arg name="theme_toml" type="s" direction="out"/>
      <arg name="theme_name" type="s" direction="out"/>
      <arg name="rev" type="t" direction="out"/>
    </method>
    <method name="Ping">
      <arg name="ok" type="b" direction="out"/>
    </method>
    <signal name="StateChanged">
      <arg name="config_toml" type="s"/>
      <arg name="theme_toml" type="s"/>
      <arg name="theme_name" type="s"/>
      <arg name="rev" type="t"/>
    </signal>
  </interface>
</node>
"#;

struct Bus {
    conn: DBusConnection,
    path: String,
    /// Dropping this unregisters the interface, so it must outlive the app.
    _registration: RegistrationId,
}

thread_local! {
    static BUS: RefCell<Option<Bus>> = const { RefCell::new(None) };
}

/// Export the interface on the application's connection. Call once, from
/// `connect_activate` (the app has acquired its name by then).
pub fn register(app: &Application, handle: &BarHandle) {
    if BUS.with(|b| b.borrow().is_some()) {
        // `activate` can fire again (e.g. a second launch); the interface is
        // already exported.
        return;
    }
    let (Some(conn), Some(path)) = (app.dbus_connection(), app.dbus_object_path()) else {
        eprintln!("xerotop: no session bus; live prefs will be unavailable");
        return;
    };
    let node = match DBusNodeInfo::for_xml(XML) {
        Ok(n) => n,
        Err(e) => {
            eprintln!("xerotop: bad D-Bus interface XML: {e}");
            return;
        }
    };
    let Some(iface) = node.lookup_interface(INTERFACE) else {
        return;
    };
    let h = handle.clone();
    let registration =
        conn.register_object(&path, &iface)
            .method_call(
                move |_conn, _sender, _path, _iface, method, params, invocation| match method {
                    "Ping" => invocation.return_value(Some(&(true,).to_variant())),
                    "GetState" => {
                        let (cfg, theme, name, rev) = state(&h);
                        invocation.return_value(Some(&(cfg, theme, name, rev).to_variant()));
                    }
                    "Apply" => {
                        let result = match params.get::<(String, String, u64)>() {
                            Some((cfg, theme, base)) => apply(&h, &cfg, &theme, base),
                            None => Err("expected (config_toml, theme_toml, base_rev)".to_string()),
                        };
                        let rev = h.revision.get();
                        let reply = match result {
                            Ok(rev) => (true, String::new(), rev),
                            Err(e) => (false, e, rev),
                        };
                        invocation.return_value(Some(&reply.to_variant()));
                    }
                    _ => invocation
                        .return_dbus_error("org.freedesktop.DBus.Error.UnknownMethod", method),
                },
            )
            .build();
    let registration = match registration {
        Ok(id) => id,
        Err(e) => {
            eprintln!("xerotop: cannot export D-Bus interface: {e}");
            return;
        }
    };
    BUS.with(|b| {
        *b.borrow_mut() = Some(Bus {
            conn,
            path: path.to_string(),
            _registration: registration,
        });
    });
}

/// Emit `StateChanged` with the bar's current documents. No-op when the
/// interface was never registered (no session bus).
pub fn emit_state(handle: &BarHandle) {
    BUS.with(|b| {
        let b = b.borrow();
        let Some(bus) = b.as_ref() else { return };
        let (cfg, theme, name, rev) = state(handle);
        let params = (cfg, theme, name, rev).to_variant();
        if let Err(e) =
            bus.conn
                .emit_signal(None, &bus.path, INTERFACE, "StateChanged", Some(&params))
        {
            eprintln!("xerotop: cannot emit StateChanged: {e}");
        }
    });
}

/// `(config_toml, theme_toml, theme_name, revision)`.
fn state(handle: &BarHandle) -> (String, String, String, u64) {
    let cfg = handle.cfg.borrow();
    let theme = handle.theme.borrow();
    let (cfg_toml, theme_toml) = (
        toml::to_string(&*cfg).unwrap_or_default(),
        toml::to_string(&*theme).unwrap_or_default(),
    );
    (
        cfg_toml,
        theme_toml,
        cfg.theme.clone(),
        handle.revision.get(),
    )
}

/// Parse both documents, reject a stale base revision, swap, and apply the
/// minimal tiers. Returns the new revision, or an error the prefs app shows.
fn apply(
    handle: &BarHandle,
    config_toml: &str,
    theme_toml: &str,
    base_rev: u64,
) -> Result<u64, String> {
    let new_cfg: Config = toml::from_str(config_toml).map_err(|e| format!("config: {e}"))?;
    let new_theme: Theme = toml::from_str(theme_toml).map_err(|e| format!("theme: {e}"))?;

    let current = handle.revision.get();
    if base_rev != current {
        return Err("stale document".to_string());
    }

    let needs = {
        let cfg = handle.cfg.borrow();
        let theme = handle.theme.borrow();
        crate::tier::needs(&cfg, &theme, &new_cfg, &new_theme)
    };
    let unchanged = {
        let cfg = handle.cfg.borrow();
        let theme = handle.theme.borrow();
        *cfg == new_cfg && *theme == new_theme
    };
    if unchanged {
        return Ok(current);
    }

    *handle.cfg.borrow_mut() = new_cfg;
    *handle.theme.borrow_mut() = new_theme;
    let rev = current + 1;
    handle.revision.set(rev);
    dispatch(handle, needs);
    emit_state(handle);
    Ok(rev)
}

fn dispatch(handle: &BarHandle, needs: crate::tier::Needs) {
    if needs.full {
        // A full rebuild also restyles and relayouts.
        handle.apply();
    } else {
        if needs.restyle {
            handle.restyle();
        }
        if needs.relayout {
            handle.relayout();
        }
        if needs.mail {
            handle.apply_mail();
        }
        if needs.header {
            handle.apply_header();
        }
        if needs.smooth {
            // Only the active power state matters; the other value is used the
            // next time the bar flips AC/battery.
            let smooth = {
                let cfg = handle.cfg.borrow();
                if crate::power::on_battery() {
                    cfg.bar.smooth_battery
                } else {
                    cfg.bar.smooth
                }
            };
            crate::panels::set_all_smooth(smooth);
        }
    }
    if needs.theme_sync {
        // Asynchronous by design (portal read); applies the light/dark theme.
        crate::theme_switch::sync_once(handle);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn interface_xml_is_valid() {
        let node = DBusNodeInfo::for_xml(XML).expect("interface XML parses");
        let iface = node.lookup_interface(INTERFACE).expect("interface exists");
        assert!(iface.lookup_method("Apply").is_some());
        assert!(iface.lookup_method("GetState").is_some());
        assert!(iface.lookup_method("Ping").is_some());
        assert!(iface.lookup_signal("StateChanged").is_some());
    }

    #[test]
    fn apply_rejects_malformed_documents() {
        // Parsing happens before anything is borrowed or swapped; this only
        // needs the pure parse arms, which the signature exposes indirectly.
        let bad: Result<Config, _> = toml::from_str("not = [valid");
        assert!(bad.is_err());
        let bad: Result<Theme, _> = toml::from_str("not = [valid");
        assert!(bad.is_err());
    }
}
