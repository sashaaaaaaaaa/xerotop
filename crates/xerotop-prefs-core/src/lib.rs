//! Rust core for the Qt preferences app.
//!
//! The Qt window edits TOML text, but Rust stays the schema authority: every
//! document is parsed here before it is written, and the theme resolver, panel
//! table and defaults all come from `xerotop-common`. Keeping this in Rust is
//! what lets the bar and the prefs app share one file format.
//!
//! The C++ surface is intentionally string-based: a value is fetched/saved as
//! text so adding a config field never touches the `cxx` bridge.

use std::fs;
use std::path::Path;

use xerotop_common::{config, header, panel_kinds, sensors, theme};

#[cxx::bridge(namespace = "xerotop")]
mod ffi {
    /// One colour the theme editor exposes (`key` is a `Theme` field name).
    struct ColorField {
        key: String,
        label: String,
        graph: bool,
    }

    /// One panel kind the layout/panels pages may add.
    struct PanelKindInfo {
        id: String,
        label: String,
        graph: bool,
        label_toggle: bool,
    }

    /// One curated header glyph (name for the picker, glyph to store).
    struct GlyphInfo {
        name: String,
        glyph: String,
    }

    /// A header button as the editor displays it (slot in kebab-case).
    struct HeaderButtonRow {
        slot: String,
        icon: String,
        command: String,
        color: String,
    }

    /// One configured/seedable sensor row in `temp.sensor`.
    struct SensorRow {
        chip: String,
        input: String,
        label: String,
        color: String,
        fan_max: f64,
    }

    /// A live hwmon sensor the add menu can offer.
    struct DiscoveredSensor {
        chip: String,
        input: String,
        label: String,
        /// "temp", "fan" or "voltage".
        kind: String,
        value: f64,
    }

    /// A resolved theme plus the config keys it should stamp (only `theme`, and
    /// `temp.sensor` / `header_button` when the theme bundles panel colors).
    struct ThemeSelection {
        theme_toml: String,
        patch_toml: String,
    }

    /// The config document as the window should display it.
    struct LoadedConfig {
        text: String,
        /// True when the on-disk file did not parse strictly and `text` is the
        /// normalised salvage instead of the original bytes.
        salvaged: bool,
    }

    struct SaveResult {
        ok: bool,
        error: String,
        path: String,
    }

    extern "Rust" {
        fn default_config_toml() -> String;
        fn default_panel_toml(kind: &str) -> String;
        fn read_config_text() -> LoadedConfig;
        fn load_config_text() -> String;
        fn save_config_text(original_toml: &str, edited_toml: &str) -> SaveResult;
        fn save_theme_file(name: &str, theme_toml: &str) -> SaveResult;
        fn save_theme_with_panels(
            config_toml: &str,
            theme_toml: &str,
            name: &str,
        ) -> SaveResult;
        fn list_theme_names() -> Vec<String>;
        fn resolve_theme(name: &str) -> String;
        fn select_theme(name: &str) -> ThemeSelection;
        fn color_fields() -> Vec<ColorField>;
        fn panel_kinds() -> Vec<PanelKindInfo>;
        fn header_glyphs() -> Vec<GlyphInfo>;
        fn default_glyph(command: &str) -> String;
        fn header_menu_command() -> String;
        fn default_header_buttons(lock_command: &str) -> Vec<HeaderButtonRow>;
        fn default_sensor_rows() -> Vec<SensorRow>;
        fn average_sensor_row() -> SensorRow;
        fn sensor_colors() -> Vec<String>;
        fn discovered_sensors() -> Vec<DiscoveredSensor>;
        fn config_file_path() -> String;
        fn backup_file_path() -> String;
        fn themes_dir_path() -> String;
    }
}

// ---- defaults and raw documents -------------------------------------------

pub fn default_config_toml() -> String {
    config::DEFAULT_TOML.to_string()
}

pub fn default_panel_toml(kind: &str) -> String {
    panel_kinds::default_panel_toml(kind)
}

/// The document the prefs window should open. Normally the raw file (comments
/// intact). If the file does not parse strictly, the bar would have salvaged it
/// on load, so show that normalised form instead; the original was already
/// copied to `config.toml.bak` by `config::load()`.
pub fn read_config_text() -> ffi::LoadedConfig {
    let path = config::config_path();
    let read = fs::read_to_string(&path);
    match read {
        Ok(text) => {
            if toml::from_str::<config::Config>(&text).is_ok() {
                ffi::LoadedConfig {
                    text,
                    salvaged: false,
                }
            } else {
                ffi::LoadedConfig {
                    text: load_config_text(),
                    salvaged: true,
                }
            }
        }
        // First run (or unreadable file): `config::load()` writes the starter
        // file when it can, so the window matches what the bar is showing.
        Err(_) => {
            let _ = config::load();
            ffi::LoadedConfig {
                text: fs::read_to_string(&path).unwrap_or_else(|_| config::DEFAULT_TOML.into()),
                salvaged: false,
            }
        }
    }
}

/// `config::load()` serialised back to TOML (normalised, post-salvage).
pub fn load_config_text() -> String {
    let cfg = config::load();
    toml::to_string_pretty(&cfg).unwrap_or_else(|e| {
        eprintln!("xerotop-prefs: cannot serialise config: {e}");
        config::DEFAULT_TOML.to_string()
    })
}

/// Validate the edited document, then merge its values into the **original
/// text** so comments and layout survive. `toml_edit` keeps the untouched
/// bytes; only values whose TOML representation actually changed are replaced.
pub fn save_config_text(original_toml: &str, edited_toml: &str) -> ffi::SaveResult {
    if let Err(e) = toml::from_str::<config::Config>(edited_toml) {
        return fail(format!("config: {e}"));
    }
    let body = merge_into_original(original_toml, edited_toml);
    let path = config::config_path();
    let result = (|| -> std::io::Result<()> {
        if path.exists() {
            let _ = fs::copy(&path, config::backup_path());
        }
        atomic_write(&path, &body)
    })();
    done(result.map(|_| path))
}

/// Apply every value of `edited` to `original` while keeping `original`'s
/// comments and formatting. Returns `edited` unchanged if the original cannot
/// be parsed (there is nothing to preserve).
fn merge_into_original(original: &str, edited: &str) -> String {
    let Ok(mut doc) = original.parse::<toml_edit::DocumentMut>() else {
        return edited.to_string();
    };
    let Ok(new) = toml::from_str::<toml::Table>(edited) else {
        return edited.to_string();
    };
    let old = toml::from_str::<toml::Table>(original).unwrap_or_default();
    merge_table(doc.as_table_mut(), &old, &new);
    doc.to_string()
}

fn merge_table(dst: &mut toml_edit::Table, old: &toml::Table, new: &toml::Table) {
    for (key, value) in new {
        let unchanged = old.get(key) == Some(value);
        match value {
            toml::Value::Table(sub) if dst.get(key).is_some_and(|i| i.is_table()) => {
                let empty = toml::Table::new();
                let old_sub = match old.get(key) {
                    Some(toml::Value::Table(t)) => t,
                    _ => &empty,
                };
                if let Some(item) = dst.get_mut(key)
                    && let Some(t) = item.as_table_mut()
                {
                    merge_table(t, old_sub, sub);
                }
            }
            _ if unchanged => {}
            _ => {
                if let Some(mut item) = value_item(value) {
                    // Replacing `key = []` with `[[key]]` blocks keeps the
                    // value's key decor, whose trailing space would render as
                    // `[[temp.sensor ]]`. Drop it.
                    if item.is_array_of_tables()
                        && let Some((mut key, _)) = dst.get_key_value_mut(key)
                    {
                        key.leaf_decor_mut().set_suffix("");
                    }
                    match dst.get_mut(key) {
                        // Keep the key (and any comment above it); replace only
                        // the value's own representation.
                        Some(existing) => {
                            // The file's top comment lives on the first table of
                            // an array-of-tables, so carry it over when the
                            // panel order (and therefore the first table) moves.
                            {
                                if let (Some(old), Some(new)) = (
                                    existing.as_array_of_tables(),
                                    item.as_array_of_tables_mut(),
                                ) && let (Some(old_first), Some(new_first)) =
                                    (old.iter().next(), new.iter_mut().next())
                                {
                                    *new_first.decor_mut() = old_first.decor().clone();
                                }
                            }
                            *existing = item;
                        }
                        None => {
                            dst.insert(key, item);
                        }
                    }
                }
            }
        }
    }
}

/// Convert a `toml::Value` into a `toml_edit::Item` by round-tripping its TOML
/// representation. Works for scalars, arrays and inline tables.
fn value_item(value: &toml::Value) -> Option<toml_edit::Item> {
    // An array of tables is written back as `[[key]]` blocks instead of one
    // giant inline array, which keeps `[[panel]]` and `[[temp.sensor]]` readable
    // after a layout or sensor edit.
    if let toml::Value::Array(items) = value
        && !items.is_empty()
        && items.iter().all(toml::Value::is_table)
    {
        let mut tables = toml_edit::ArrayOfTables::new();
        for item in items {
            let parsed = parse_item(item)?;
            let inline = parsed.as_value()?.as_inline_table()?.clone();
            tables.push(inline.into_table());
        }
        return Some(toml_edit::Item::ArrayOfTables(tables));
    }
    parse_item(value)
}

fn parse_item(value: &toml::Value) -> Option<toml_edit::Item> {
    let snippet = format!("__xerotop = {value}\n");
    let mut doc: toml_edit::DocumentMut = snippet.parse().ok()?;
    doc.remove("__xerotop")
}

// ---- themes ----------------------------------------------------------------

pub fn save_theme_file(name: &str, theme_toml: &str) -> ffi::SaveResult {
    if let Err(e) = check_theme_name(name) {
        return fail(e);
    }
    let t = match toml::from_str::<theme::Theme>(theme_toml) {
        Ok(t) => t,
        Err(e) => return fail(format!("theme: {e}")),
    };
    write_theme(name, &t)
}

/// "Save + panel colors": bundle the config's current sensor colors and header
/// buttons into the theme, so selecting it later restores the whole look.
pub fn save_theme_with_panels(
    config_toml: &str,
    theme_toml: &str,
    name: &str,
) -> ffi::SaveResult {
    if let Err(e) = check_theme_name(name) {
        return fail(e);
    }
    let cfg = match toml::from_str::<config::Config>(config_toml) {
        Ok(c) => c,
        Err(e) => return fail(format!("config: {e}")),
    };
    let mut t = match toml::from_str::<theme::Theme>(theme_toml) {
        Ok(t) => t,
        Err(e) => return fail(format!("theme: {e}")),
    };
    t.sensors = Some(cfg.temp.sensors);
    t.header = Some(cfg.header);
    write_theme(name, &t)
}

fn check_theme_name(name: &str) -> Result<(), String> {
    if name == "default" {
        return Err("theme name 'default' is reserved".into());
    }
    if !theme::is_valid_name(name) {
        return Err("use only letters, digits, '-' or '_'".into());
    }
    Ok(())
}

fn write_theme(name: &str, t: &theme::Theme) -> ffi::SaveResult {
    let body = match toml::to_string_pretty(t) {
        Ok(b) => b,
        Err(e) => return fail(format!("theme: {e}")),
    };
    let path = theme::themes_dir().join(format!("{name}.toml"));
    done(atomic_write(&path, &body).map(|_| path))
}

pub fn list_theme_names() -> Vec<String> {
    let mut names = vec!["default".to_string()];
    if let Ok(entries) = fs::read_dir(theme::themes_dir()) {
        let mut found: Vec<String> = entries
            .flatten()
            .filter_map(|e| {
                let p = e.path();
                if p.extension().is_some_and(|x| x == "toml") {
                    p.file_stem().and_then(|s| s.to_str()).map(str::to_string)
                } else {
                    None
                }
            })
            .filter(|n| n != "default")
            .collect();
        found.sort();
        names.extend(found);
    }
    for name in theme::embedded_theme_names() {
        if !names.iter().any(|n| n == name) {
            names.push(name.to_string());
        }
    }
    names
}

pub fn resolve_theme(name: &str) -> String {
    match toml::to_string_pretty(&theme::resolve(name)) {
        Ok(s) => s,
        Err(e) => {
            eprintln!("xerotop-prefs: cannot serialise theme '{name}': {e}");
            String::new()
        }
    }
}

/// Resolve a theme and return the config patch that selecting it implies.
/// C++ merges `patch_toml` into its document, so the user's comments survive a
/// theme pick.
pub fn select_theme(name: &str) -> ffi::ThemeSelection {
    let t = theme::resolve(name);
    let theme_toml = toml::to_string_pretty(&t).unwrap_or_default();

    let mut patch = toml::Table::new();
    patch.insert("theme".into(), toml::Value::String(name.to_string()));
    if let Some(sensors) = &t.sensors {
        let mut temp = toml::Table::new();
        temp.insert("sensor".into(), values(sensors));
        patch.insert("temp".into(), toml::Value::Table(temp));
    }
    if let Some(header) = &t.header {
        patch.insert("header_button".into(), values(header));
    }
    let patch_toml = toml::to_string(&toml::Value::Table(patch)).unwrap_or_default();
    ffi::ThemeSelection {
        theme_toml,
        patch_toml,
    }
}

fn values<T: serde::Serialize + Clone>(items: &[T]) -> toml::Value {
    toml::Value::Array(
        items
            .iter()
            .filter_map(|v| toml::Value::try_from(v.clone()).ok())
            .collect(),
    )
}

// ---- tables the UI renders -------------------------------------------------

pub fn color_fields() -> Vec<ffi::ColorField> {
    theme::COLOR_FIELDS
        .iter()
        .map(|f| ffi::ColorField {
            key: f.key.to_string(),
            label: f.label.to_string(),
            graph: f.graph,
        })
        .collect()
}

pub fn panel_kinds() -> Vec<ffi::PanelKindInfo> {
    panel_kinds::PANEL_KINDS
        .iter()
        .map(|k| ffi::PanelKindInfo {
            id: k.id.to_string(),
            label: k.label.to_string(),
            graph: k.graph,
            label_toggle: k.label_toggle,
        })
        .collect()
}

pub fn header_glyphs() -> Vec<ffi::GlyphInfo> {
    header::HEADER_GLYPHS
        .iter()
        .map(|(name, glyph)| ffi::GlyphInfo {
            name: name.to_string(),
            glyph: glyph.to_string(),
        })
        .collect()
}

pub fn default_glyph(command: &str) -> String {
    header::default_glyph(command).to_string()
}

pub fn header_menu_command() -> String {
    header::HEADER_MENU.to_string()
}

pub fn default_header_buttons(lock_command: &str) -> Vec<ffi::HeaderButtonRow> {
    let actions = config::Actions {
        lock: lock_command.to_string(),
        ..config::Actions::default()
    };
    header::default_header_buttons(&actions)
        .into_iter()
        .map(|b| ffi::HeaderButtonRow {
            slot: slot_name(b.slot).to_string(),
            icon: b.icon,
            command: b.command,
            color: b.color,
        })
        .collect()
}

fn slot_name(slot: config::HeaderSlot) -> &'static str {
    match slot {
        config::HeaderSlot::TimeLeft => "time-left",
        config::HeaderSlot::TimeRight => "time-right",
        config::HeaderSlot::DateLeft => "date-left",
        config::HeaderSlot::DateRight => "date-right",
    }
}

pub fn default_sensor_rows() -> Vec<ffi::SensorRow> {
    sensors::default_sensors()
        .into_iter()
        .map(|(chip, input, label, color)| ffi::SensorRow {
            chip,
            input,
            label: label.to_string(),
            color: color.to_string(),
            fan_max: 0.0,
        })
        .collect()
}

pub fn average_sensor_row() -> ffi::SensorRow {
    ffi::SensorRow {
        chip: sensors::AVG_CHIP.to_string(),
        input: String::new(),
        label: "avg".to_string(),
        color: sensors::SENSOR_COLORS[0].to_string(),
        fan_max: 0.0,
    }
}

pub fn sensor_colors() -> Vec<String> {
    sensors::SENSOR_COLORS
        .iter()
        .map(|c| c.to_string())
        .collect()
}

pub fn discovered_sensors() -> Vec<ffi::DiscoveredSensor> {
    sensors::list_sensors()
        .into_iter()
        .map(|s| ffi::DiscoveredSensor {
            chip: s.chip,
            input: s.input,
            label: s.label.unwrap_or_default(),
            kind: match s.kind {
                sensors::SensorKind::Temp => "temp",
                sensors::SensorKind::Fan => "fan",
                sensors::SensorKind::Voltage => "voltage",
            }
            .to_string(),
            value: s.value,
        })
        .collect()
}

pub fn config_file_path() -> String {
    config::config_path().display().to_string()
}

pub fn backup_file_path() -> String {
    config::backup_path().display().to_string()
}

pub fn themes_dir_path() -> String {
    theme::themes_dir().display().to_string()
}

// ---- helpers ---------------------------------------------------------------

fn done(result: std::io::Result<std::path::PathBuf>) -> ffi::SaveResult {
    match result {
        Ok(path) => ffi::SaveResult {
            ok: true,
            error: String::new(),
            path: path.display().to_string(),
        },
        Err(e) => fail(e.to_string()),
    }
}

fn fail(error: impl Into<String>) -> ffi::SaveResult {
    ffi::SaveResult {
        ok: false,
        error: error.into(),
        path: String::new(),
    }
}

/// Write via a sibling temp file + rename so a crash mid-save never leaves a
/// truncated config or theme behind.
fn atomic_write(path: &Path, body: &str) -> std::io::Result<()> {
    if let Some(dir) = path.parent() {
        fs::create_dir_all(dir)?;
    }
    let name = path
        .file_name()
        .map(|n| n.to_string_lossy().into_owned())
        .unwrap_or_else(|| "xerotop".into());
    let tmp = path.with_file_name(format!(".{name}.tmp"));
    fs::write(&tmp, body)?;
    fs::rename(&tmp, path).inspect_err(|_| {
        let _ = fs::remove_file(&tmp);
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn default_config_parses_strictly() {
        toml::from_str::<config::Config>(&default_config_toml()).expect("DEFAULT_TOML is valid");
    }

    #[test]
    fn every_panel_kind_has_a_template() {
        for k in panel_kinds() {
            let doc = default_panel_toml(&k.id);
            toml::from_str::<toml::Table>(&doc).expect("panel template is valid TOML");
        }
    }

    #[test]
    fn theme_names_start_with_default() {
        assert_eq!(list_theme_names().first().map(String::as_str), Some("default"));
    }

    #[test]
    fn theme_selection_patch_is_a_toml_document() {
        let sel = select_theme("default");
        let patch: toml::Table = toml::from_str(&sel.patch_toml).unwrap();
        assert_eq!(
            patch.get("theme").and_then(|v| v.as_str()),
            Some("default")
        );
        let t: theme::Theme = toml::from_str(&sel.theme_toml).unwrap();
        assert_eq!(t, theme::Theme::default());
    }

    #[test]
    fn reserved_theme_name_is_rejected() {
        assert!(check_theme_name("default").is_err());
        assert!(check_theme_name("../evil").is_err());
        assert!(check_theme_name("my_theme-2").is_ok());
    }

    #[test]
    fn save_merge_keeps_comments_and_updates_only_changed_values() {
        let original = "\
# header comment stays
[bar]
# how opaque the bar is
opacity = 0.88
thickness = 150
edge = \"right\"
";
        let edited = "\
[bar]
opacity = 0.5
thickness = 150
edge = \"left\"
";
        let merged = merge_into_original(original, edited);
        assert!(merged.contains("# header comment stays"), "{merged}");
        assert!(merged.contains("# how opaque the bar is"), "{merged}");
        assert!(merged.contains("opacity = 0.5"), "{merged}");
        assert!(merged.contains("thickness = 150"), "{merged}");
        assert!(merged.contains("edge = \"left\""), "{merged}");
        // The merged document is still valid and normalises back to the edit.
        let parsed: config::Config = toml::from_str(&merged).unwrap();
        assert_eq!(parsed.bar.opacity, 0.5);
        assert_eq!(parsed.bar.edge, config::Edge::Left);
    }

    #[test]
    fn reordered_panels_stay_block_arrays() {
        let original = "\
# keep the bar comment
[[panel]]
type = \"header\"

[[panel]]
type = \"cpu\"
";
        let edited = "\
[[panel]]
type = \"cpu\"

[[panel]]
type = \"header\"
";
        let merged = merge_into_original(original, edited);
        assert!(merged.contains("# keep the bar comment"), "{merged}");
        assert_eq!(merged.matches("[[panel]]").count(), 2, "{merged}");
        let parsed: config::Config = toml::from_str(&merged).unwrap();
        let kinds: Vec<_> = parsed.panel.iter().map(|p| p.kind.as_str()).collect();
        assert_eq!(kinds, ["cpu", "header"]);
    }

    #[test]
    fn empty_value_becoming_table_array_has_a_clean_header() {
        let original = "\
[temp]
sensor = []
";
        let edited = "\
[temp]

[[temp.sensor]]
chip = \"coretemp\"
input = \"temp1\"
";
        let merged = merge_into_original(original, edited);
        assert!(merged.contains("[[temp.sensor]]"), "{merged}");
        assert!(!merged.contains("[[temp.sensor ]]"), "{merged}");
        let parsed: config::Config = toml::from_str(&merged).unwrap();
        assert_eq!(parsed.temp.sensors.len(), 1);
        assert_eq!(parsed.temp.sensors[0].chip, "coretemp");
    }
}
