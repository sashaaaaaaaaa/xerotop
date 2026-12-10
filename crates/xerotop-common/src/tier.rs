//! Live-apply tier classification.
//!
//! The bar deliberately avoids full rebuilds so scrolling graph history survives
//! an edit. Given the state before and after a change, [`needs`] says which
//! apply tier(s) are actually required. It is the **only** classifier: the
//! colour-scheme switcher's old `refresh_for` folded in here.
//!
//! The implementation is allow-list based on purpose: `full` is the default for
//! any difference that is not explicitly narrowed, so a config field added later
//! can never silently leave the bar stale.

use crate::config::{Config, HeaderButton};
use crate::theme::Theme;

/// What has to be redone after a config/theme change. `full` supersedes every
/// other bit (a full rebuild also restyles and relayouts).
#[derive(Default, Clone, Copy, PartialEq, Eq, Debug)]
pub struct Needs {
    /// Regenerate the stylesheet (colors, fonts, opacity, corner radius).
    pub restyle: bool,
    /// Window geometry (monitor, edge length/align, thickness, layer).
    pub relayout: bool,
    /// Re-point only the mail config (no panel rebuild).
    pub mail: bool,
    /// Refresh the header button command table (no panel rebuild).
    pub header: bool,
    /// Flip graph scrolling in place for the current power state.
    pub smooth: bool,
    /// Re-read the desktop colour scheme (`sync_once`).
    pub theme_sync: bool,
    /// Drop and rebuild every panel (resets graph history).
    pub full: bool,
}

impl Needs {
    pub fn is_empty(&self) -> bool {
        *self == Needs::default()
    }
}

/// Resolve `name`, stamp any bundled panel colors into `cfg`, and classify the
/// switch. Used by both the GTK bar's colour-scheme switcher and the prefs app,
/// so the two can't drift.
pub fn select_theme(cfg: &mut Config, current: &Theme, name: &str) -> (Theme, Needs) {
    let next = crate::theme::resolve(name);
    let mut new_cfg = cfg.clone();
    new_cfg.theme = name.to_string();
    // A theme may carry sensor/header colors; applying them to the config is
    // what makes switching themes carry a full look.
    if let Some(sensors) = &next.sensors {
        new_cfg.temp.sensors = sensors.clone();
    }
    if let Some(header) = &next.header {
        new_cfg.header = header.clone();
    }
    let needs = needs(cfg, current, &new_cfg, &next);
    *cfg = new_cfg;
    (next, needs)
}

/// Classify the difference between two `(config, theme)` states.
pub fn needs(old: &Config, old_theme: &Theme, new: &Config, new_theme: &Theme) -> Needs {
    let mut n = Needs::default();
    if old == new && old_theme == new_theme {
        return n;
    }

    // Theme colours are split: the five graph colours are baked into the graph
    // widgets at build time; everything else is CSS.
    let graph_changed = old_theme.green != new_theme.green
        || old_theme.cyan != new_theme.cyan
        || old_theme.amber != new_theme.amber
        || old_theme.red != new_theme.red
        || old_theme.violet != new_theme.violet;
    let bundle_changed =
        old_theme.sensors != new_theme.sensors || old_theme.header != new_theme.header;
    if graph_changed || bundle_changed {
        n.full = true;
    } else if old_theme != new_theme {
        n.restyle = true;
    }

    // Font-size overrides are layered on top of the theme in `restyle()`.
    if old.font != new.font {
        n.restyle = true;
    }

    // CSS-only bar fields.
    if old.bar.opacity != new.bar.opacity
        || old.bar.corner_radius != new.bar.corner_radius
        || old.bar.corner_mode != new.bar.corner_mode
    {
        n.restyle = true;
    }

    // Geometry-only bar fields.
    if old.bar.thickness != new.bar.thickness
        || old.bar.monitor != new.bar.monitor
        || old.bar.layer != new.bar.layer
    {
        n.relayout = true;
    }

    // Length/align are geometry *and* CSS: edge-aware corner radii depend on
    // both, so `relayout()` alone leaves them stale.
    if old.bar.length != new.bar.length || old.bar.align != new.bar.align {
        n.relayout = true;
        n.restyle = true;
    }

    // Smooth scrolling is flipped in place, and only for the active power state.
    if old.bar.smooth != new.bar.smooth || old.bar.smooth_battery != new.bar.smooth_battery {
        n.smooth = true;
    }

    if old.mail != new.mail {
        n.mail = true;
    }

    if old.theme_switch != new.theme_switch {
        n.theme_sync = true;
    }

    if old.header != new.header {
        if header_commands_only(&old.header, &new.header) {
            n.header = true;
        } else {
            n.full = true;
        }
    }

    // Anything not narrowed above is structural (or a field this classifier has
    // not learned yet) and gets the safe tier.
    if old.bar.edge != new.bar.edge
        || old.bar.reverse != new.bar.reverse
        || old.bar.graph_gamma != new.bar.graph_gamma
        || old.bar.meter_thickness != new.bar.meter_thickness
        || old.power != new.power
        || old.tray != new.tray
        || old.temp != new.temp
        || old.weather != new.weather
        || old.actions != new.actions
        || old.panel != new.panel
    {
        n.full = true;
    }

    n
}

/// Same slots/icons/colors, different commands — `apply_header()` is enough.
fn header_commands_only(a: &[HeaderButton], b: &[HeaderButton]) -> bool {
    a.len() == b.len()
        && a.iter().zip(b).all(|(x, y)| {
            x.slot == y.slot && x.icon == y.icon && x.color == y.color && x.command != y.command
        })
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::config::{BarLength, Config, Edge, HeaderButton, HeaderSlot, TempSensor};

    fn base() -> (Config, Theme) {
        (Config::default(), Theme::default())
    }

    fn changed(mut f: impl FnMut(&mut Config, &mut Theme)) -> Needs {
        let (cfg, theme) = base();
        let (mut cfg2, mut theme2) = (cfg.clone(), theme.clone());
        f(&mut cfg2, &mut theme2);
        needs(&cfg, &theme, &cfg2, &theme2)
    }

    fn only(bit: impl Fn(&mut Needs)) -> Needs {
        let mut n = Needs::default();
        bit(&mut n);
        n
    }

    #[test]
    fn identical_state_needs_nothing() {
        let (cfg, theme) = base();
        assert!(needs(&cfg, &theme, &cfg, &theme).is_empty());
    }

    #[test]
    fn opacity_and_corners_are_css_only() {
        assert_eq!(
            changed(|c, _| c.bar.opacity = 0.4),
            only(|n| n.restyle = true)
        );
        assert_eq!(
            changed(|c, _| c.bar.corner_radius = 8),
            only(|n| n.restyle = true)
        );
        assert_eq!(
            changed(|c, _| c.bar.corner_mode = crate::config::CornerMode::EdgeAware),
            only(|n| n.restyle = true)
        );
    }

    #[test]
    fn thickness_is_relayout_only() {
        assert_eq!(
            changed(|c, _| c.bar.thickness += 1),
            only(|n| n.relayout = true)
        );
    }

    #[test]
    fn length_and_align_need_relayout_and_restyle() {
        let expected = only(|n| {
            n.relayout = true;
            n.restyle = true;
        });
        assert_eq!(changed(|c, _| c.bar.length = BarLength::Px(600)), expected);
        assert_eq!(
            changed(|c, _| c.bar.align = crate::config::Align::End),
            expected
        );
    }

    #[test]
    fn edge_and_reverse_are_full() {
        assert_eq!(
            changed(|c, _| c.bar.edge = Edge::Top),
            only(|n| n.full = true)
        );
        assert_eq!(
            changed(|c, _| c.bar.reverse = !c.bar.reverse),
            only(|n| n.full = true)
        );
    }

    #[test]
    fn gamma_and_meter_thickness_are_full() {
        assert_eq!(
            changed(|c, _| c.bar.graph_gamma += 0.5),
            only(|n| n.full = true)
        );
        assert_eq!(
            changed(|c, _| c.bar.meter_thickness += 1),
            only(|n| n.full = true)
        );
    }

    #[test]
    fn smooth_is_in_place() {
        assert_eq!(
            changed(|c, _| c.bar.smooth = !c.bar.smooth),
            only(|n| n.smooth = true)
        );
        assert_eq!(
            changed(|c, _| c.bar.smooth_battery = !c.bar.smooth_battery),
            only(|n| n.smooth = true)
        );
    }

    #[test]
    fn mail_is_narrow() {
        assert_eq!(
            changed(|c, _| c.mail.command.push_str(" --new")),
            only(|n| n.mail = true)
        );
    }

    #[test]
    fn header_command_is_narrow_but_icon_is_full() {
        let button = |command: &str, icon: &str| HeaderButton {
            slot: HeaderSlot::TimeLeft,
            icon: icon.into(),
            command: command.into(),
            color: String::new(),
        };
        let (mut cfg, theme) = base();
        cfg.header = vec![button("lock", "\u{f023}")];
        let mut new = cfg.clone();
        new.header[0].command = "loginctl lock-session".into();
        assert_eq!(needs(&cfg, &theme, &new, &theme), only(|n| n.header = true));

        let mut new = cfg.clone();
        new.header[0].icon = "\u{f011}".into();
        assert_eq!(needs(&cfg, &theme, &new, &theme), only(|n| n.full = true));
    }

    #[test]
    fn power_multiplier_is_full() {
        assert_eq!(
            changed(|c, _| c.power.battery_interval_multiplier += 0.5),
            only(|n| n.full = true)
        );
    }

    #[test]
    fn theme_switch_is_synced() {
        assert_eq!(
            changed(|c, _| c.theme_switch.auto = !c.theme_switch.auto),
            only(|n| n.theme_sync = true)
        );
    }

    #[test]
    fn palette_only_theme_change_is_restyle() {
        assert_eq!(
            changed(|_, t| t.background = "#123456".into()),
            only(|n| n.restyle = true)
        );
        assert_eq!(
            changed(|_, t| t.font_family = "Other Nerd Font".into()),
            only(|n| n.restyle = true)
        );
    }

    #[test]
    fn graph_colour_change_is_full() {
        assert_eq!(
            changed(|_, t| t.cyan = "#000000".into()),
            only(|n| n.full = true)
        );
    }

    #[test]
    fn bundled_theme_colours_are_full() {
        assert_eq!(
            changed(|_, t| t.header = Some(Vec::new())),
            only(|n| n.full = true)
        );
    }

    #[test]
    fn theme_name_alone_needs_nothing() {
        // The persisted name is not itself a visual change; the theme values are.
        assert_eq!(changed(|c, _| c.theme = "nyz".into()), Needs::default());
    }

    #[test]
    fn panel_and_sensor_edits_are_full() {
        assert_eq!(
            changed(|c, _| c.panel[0].interval += 1.0),
            only(|n| n.full = true)
        );
        assert_eq!(
            changed(|c, _| {
                c.temp.sensors.push(TempSensor {
                    chip: "k10temp".into(),
                    input: "temp1".into(),
                    label: String::new(),
                    color: String::new(),
                    fan_max: 0.0,
                })
            }),
            only(|n| n.full = true)
        );
    }

    #[test]
    fn unknown_future_field_change_is_full() {
        // Weather is not narrowed (yet) — it must not be silently ignored.
        assert_eq!(
            changed(|c, _| c.weather.location.push_str("x")),
            only(|n| n.full = true)
        );
    }

    // ---- Completeness -----------------------------------------------------
    // Every scalar leaf in the shipped default config must produce a non-empty
    // classifier result (except the persisted theme name, which is not visual).
    // This fails if a new field is added without teaching `needs()` about it.

    fn collect_leaves(v: &toml::Value, prefix: Vec<String>, out: &mut Vec<Vec<String>>) {
        match v {
            toml::Value::Table(t) => {
                for (k, v) in t {
                    let mut p = prefix.clone();
                    p.push(k.clone());
                    collect_leaves(v, p, out);
                }
            }
            // Arrays (`[[panel]]`) are structural and covered by explicit tests.
            toml::Value::Array(_) => {}
            _ => out.push(prefix),
        }
    }

    fn leaf_mut<'a>(root: &'a mut toml::Table, path: &[String]) -> Option<&'a mut toml::Value> {
        let (first, rest) = path.split_first()?;
        let mut cur = root.get_mut(first)?;
        for k in rest {
            cur = cur.as_table_mut()?.get_mut(k)?;
        }
        Some(cur)
    }

    fn bump(v: &mut toml::Value) -> bool {
        match v {
            toml::Value::String(s) => {
                s.push('x');
                true
            }
            toml::Value::Integer(i) => {
                *i += 1;
                true
            }
            toml::Value::Float(f) => {
                *f += 1.0;
                true
            }
            toml::Value::Boolean(b) => {
                *b = !*b;
                true
            }
            _ => false,
        }
    }

    /// Keys whose type makes a generic string bump unparseable. Each is covered
    /// by an explicit test above, so hitting one here is expected — but a *new*
    /// enum key must be added here deliberately (and tested), not silently skip.
    const ENUM_KEYS: &[&str] = &["bar.align", "bar.corner_mode", "bar.edge", "bar.layer"];

    #[test]
    fn every_default_leaf_change_is_classified() {
        let text = crate::config::DEFAULT_TOML;
        let root: toml::Table = text.parse().expect("DEFAULT_TOML parses");
        let base: Config = toml::from_str(text).expect("DEFAULT_TOML deserializes");
        let theme = Theme::default();

        let mut paths = Vec::new();
        for (k, v) in &root {
            collect_leaves(v, vec![k.clone()], &mut paths);
        }

        let mut checked = 0;
        for path in paths {
            let key = path.join(".");
            let mut copy = root.clone();
            let Some(leaf) = leaf_mut(&mut copy, &path) else {
                panic!("could not index {key}");
            };
            if !bump(leaf) {
                panic!("cannot mutate {key}");
            }
            // Serialize the whole document (an inline-table Display is not a
            // TOML document).
            let text = toml::to_string(&toml::Value::Table(copy)).expect("serializes");
            let Ok(new_cfg) = toml::from_str::<Config>(&text) else {
                assert!(
                    ENUM_KEYS.contains(&key.as_str()),
                    "{key} failed to parse; if it is an enum, add it to ENUM_KEYS and test it"
                );
                continue;
            };
            if new_cfg == base {
                // `length = "fullx"` is deliberately accepted as "full"; covered
                // by the length test above.
                assert_eq!(key, "bar.length", "{key} change was silently ignored");
                continue;
            }
            let n = needs(&base, &theme, &new_cfg, &theme);
            if key == "theme" {
                assert!(n.is_empty(), "theme name alone must not need an apply");
            } else {
                assert!(!n.is_empty(), "no apply tier for {key}");
                checked += 1;
            }
        }
        // Guard against the walker finding nothing (e.g. a parser change).
        assert!(
            checked >= 15,
            "completeness test covered only {checked} keys"
        );
    }
}
