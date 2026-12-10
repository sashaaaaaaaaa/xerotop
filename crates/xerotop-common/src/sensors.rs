//! hwmon discovery shared by the bar's sampler and the prefs sensor editor.
//!
//! The bar uses [`hwmon_dirs`] / [`input_kind`] to resolve configured sensors to
//! files; the prefs app uses [`list_sensors`] / [`default_sensors`] to offer the
//! same rows the panel would auto-pick. Keeping this here means "which sensors
//! exist" and "which ones are the defaults" cannot drift between the two
//! binaries.

use std::fs;
use std::path::{Path, PathBuf};

/// Sentinel chip name for the averaging row.
pub const AVG_CHIP: &str = "@avg";

/// Palette assigned to newly added sensor rows, cycled by row index.
pub const SENSOR_COLORS: [&str; 5] = ["#ff7366", "#c78cff", "#66ccff", "#66ff66", "#ffbf4d"];

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SensorKind {
    Temp,
    Fan,
    Voltage,
}

/// A discovered hwmon sensor (temperature, fan or voltage input).
pub struct SensorInfo {
    pub chip: String,          // hwmon `name`, e.g. "k10temp"
    pub input: String,         // e.g. "temp1" or "fan1"
    pub label: Option<String>, // hwmon `<input>_label`, e.g. "Tctl"
    pub kind: SensorKind,
    pub value: f64, // °C / V for temps/volts, rpm for fans
}

pub fn input_kind(input: &str) -> SensorKind {
    if input.starts_with("fan") {
        SensorKind::Fan
    } else if input.starts_with("in") {
        SensorKind::Voltage // hwmon `inN_input`, in millivolts
    } else {
        SensorKind::Temp
    }
}

fn read_input(dir: &Path, input: &str) -> Option<f64> {
    let v: f64 = fs::read_to_string(dir.join(format!("{input}_input")))
        .ok()?
        .trim()
        .parse()
        .ok()?;
    Some(match input_kind(input) {
        SensorKind::Temp | SensorKind::Voltage => v / 1000.0, // m°C / mV → °C / V
        SensorKind::Fan => v,
    })
}

/// Sorted `/sys/class/hwmon/hwmonN` directories.
pub fn hwmon_dirs() -> Vec<PathBuf> {
    let mut dirs: Vec<_> = fs::read_dir("/sys/class/hwmon")
        .into_iter()
        .flatten()
        .flatten()
        .map(|e| e.path())
        .collect();
    dirs.sort();
    dirs
}

/// Enumerate every readable hwmon temp/fan/voltage input with its chip + label.
pub fn list_sensors() -> Vec<SensorInfo> {
    let mut out = Vec::new();
    for dir in hwmon_dirs() {
        let chip = fs::read_to_string(dir.join("name"))
            .unwrap_or_default()
            .trim()
            .to_string();
        if chip.is_empty() {
            continue;
        }
        let Ok(rd) = fs::read_dir(&dir) else { continue };
        let mut inputs: Vec<String> = rd
            .flatten()
            .filter_map(|e| e.file_name().into_string().ok())
            .filter(|n| {
                (n.starts_with("temp") || n.starts_with("fan") || n.starts_with("in"))
                    && n.ends_with("_input")
            })
            .map(|n| n.trim_end_matches("_input").to_string())
            .collect();
        inputs.sort();
        for input in inputs {
            let Some(value) = read_input(&dir, &input) else {
                continue;
            };
            let label = fs::read_to_string(dir.join(format!("{input}_label")))
                .ok()
                .map(|s| s.trim().to_string())
                .filter(|s| !s.is_empty());
            out.push(SensorInfo {
                chip: chip.clone(),
                kind: input_kind(&input),
                input,
                label,
                value,
            });
        }
    }
    out
}

/// The auto-detected default TEMP sensors (chip, input, label, color hex) — the
/// same set the panel shows when no sensors are configured. Used to seed the
/// prefs list so the defaults are visible/editable instead of starting blank.
pub fn default_sensors() -> Vec<(String, String, &'static str, &'static str)> {
    let all = list_sensors();
    let first_temp = |chips: &[&str]| -> Option<(String, String)> {
        all.iter()
            .find(|s| s.kind == SensorKind::Temp && chips.contains(&s.chip.as_str()))
            .map(|s| (s.chip.clone(), s.input.clone()))
    };
    let mut out = Vec::new();
    let mut push = |sel: Option<(String, String)>, label, color| {
        if let Some((chip, input)) = sel {
            out.push((chip, input, label, color));
        }
    };
    push(
        first_temp(&["k10temp", "coretemp", "zenpower"]),
        "cpu",
        SENSOR_COLORS[0],
    );
    push(
        first_temp(&["amdgpu", "radeon", "nouveau", "nvidia"]),
        "gpu",
        SENSOR_COLORS[1],
    );
    push(first_temp(&["nvme", "drivetemp"]), "ssd", SENSOR_COLORS[2]);
    let fan = all
        .iter()
        .find(|s| s.kind == SensorKind::Fan && s.value > 0.0)
        .map(|s| (s.chip.clone(), s.input.clone()));
    push(fan, "fan", SENSOR_COLORS[4]);
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn input_kind_classifies_hwmon_inputs() {
        assert_eq!(input_kind("temp1"), SensorKind::Temp);
        assert_eq!(input_kind("fan2"), SensorKind::Fan);
        assert_eq!(input_kind("in0"), SensorKind::Voltage);
        assert_eq!(input_kind("power1"), SensorKind::Temp);
    }

    #[test]
    fn defaults_use_the_shared_palette() {
        for (_, _, _, color) in default_sensors() {
            assert!(SENSOR_COLORS.contains(&color));
        }
    }
}
