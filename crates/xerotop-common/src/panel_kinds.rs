//! The canonical panel-kind table.
//!
//! Before this module the same list existed three times — `PANEL_TYPES`,
//! `GRAPH_TYPES` and `LABEL_TYPES` in the prefs GUI, plus a hand-written
//! add-panel literal. Adding a panel type meant updating all of them (and the
//! add-panel literal silently drifted when `PanelConfig` gained a field).
//! `default_panel()` now builds a panel through serde, exactly as if the config
//! file contained only `type = "<id>"`, so new `PanelConfig` fields need no
//! upkeep here.

use crate::config::PanelConfig;

pub struct PanelKind {
    pub id: &'static str,
    /// Human label for the prefs UI (the id is what goes in the TOML).
    pub label: &'static str,
    /// Draws a history graph, so the `graph` toggle is meaningful.
    pub graph: bool,
    /// Builds the shared label/value header row, so `show_label` is meaningful.
    pub label_toggle: bool,
}

pub const PANEL_KINDS: [PanelKind; 19] = [
    PanelKind {
        id: "header",
        label: "Header / clock",
        graph: false,
        label_toggle: false,
    },
    PanelKind {
        id: "clock",
        label: "Clock",
        graph: false,
        label_toggle: false,
    },
    PanelKind {
        id: "cpu",
        label: "CPU",
        graph: true,
        label_toggle: true,
    },
    PanelKind {
        id: "cores",
        label: "Per-core bars",
        graph: false,
        label_toggle: true,
    },
    PanelKind {
        id: "memory",
        label: "Memory",
        graph: true,
        label_toggle: true,
    },
    PanelKind {
        id: "gpu",
        label: "GPU",
        graph: true,
        label_toggle: true,
    },
    PanelKind {
        id: "disk",
        label: "Disk",
        graph: true,
        label_toggle: true,
    },
    PanelKind {
        id: "net",
        label: "Network",
        graph: true,
        label_toggle: true,
    },
    PanelKind {
        id: "sensors",
        label: "Sensors",
        graph: true,
        label_toggle: false,
    },
    PanelKind {
        id: "weather",
        label: "Weather",
        graph: false,
        label_toggle: false,
    },
    PanelKind {
        id: "mail",
        label: "Mail",
        graph: false,
        label_toggle: false,
    },
    PanelKind {
        id: "uptime",
        label: "Uptime",
        graph: false,
        label_toggle: false,
    },
    PanelKind {
        id: "keyboard",
        label: "Keyboard LEDs",
        graph: false,
        label_toggle: false,
    },
    PanelKind {
        id: "battery",
        label: "Battery",
        graph: false,
        label_toggle: false,
    },
    PanelKind {
        id: "volume",
        label: "Volume",
        graph: false,
        label_toggle: false,
    },
    PanelKind {
        id: "brightness",
        label: "Brightness",
        graph: false,
        label_toggle: false,
    },
    PanelKind {
        id: "top",
        label: "Top processes",
        graph: false,
        label_toggle: false,
    },
    PanelKind {
        id: "tasks",
        label: "Tasks",
        graph: false,
        label_toggle: false,
    },
    PanelKind {
        id: "tray",
        label: "Tray",
        graph: false,
        label_toggle: false,
    },
];

pub fn panel_kind(id: &str) -> Option<&'static PanelKind> {
    PANEL_KINDS.iter().find(|k| k.id == id)
}

pub fn has_graph(id: &str) -> bool {
    panel_kind(id).is_some_and(|k| k.graph)
}

pub fn has_label_toggle(id: &str) -> bool {
    panel_kind(id).is_some_and(|k| k.label_toggle)
}

/// The TOML a newly added panel starts from.
pub fn default_panel_toml(id: &str) -> String {
    format!("type = {id:?}")
}

/// Defaults for a newly added panel. `PanelConfig` has no `Default` impl, but a
/// document containing only `type` parses into exactly the serde defaults. An
/// unknown id would build nothing (`panels` ignores it), so clamp to `header`.
pub fn default_panel(id: &str) -> PanelConfig {
    let id = if panel_kind(id).is_some() {
        id
    } else {
        "header"
    };
    let text = default_panel_toml(id);
    toml::from_str(&text).expect("panel defaults must parse")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ids_are_unique() {
        for (i, a) in PANEL_KINDS.iter().enumerate() {
            for b in &PANEL_KINDS[i + 1..] {
                assert_ne!(a.id, b.id, "duplicate panel id");
            }
        }
    }

    #[test]
    fn every_kind_builds_a_panel() {
        for k in &PANEL_KINDS {
            let p = default_panel(k.id);
            assert_eq!(p.kind, k.id);
            assert!(p.graph, "graph defaults on");
            assert!(p.show_label, "label defaults on");
            assert_eq!(p.interval, 1.0);
            assert_eq!(p.core, -1);
        }
    }

    #[test]
    fn unknown_kind_falls_back_to_a_valid_panel() {
        let p = default_panel("not-a-panel");
        assert_eq!(p.kind, "header");
    }

    #[test]
    fn flag_helpers_match_the_table() {
        assert!(has_graph("cpu"));
        assert!(!has_graph("clock"));
        assert!(has_label_toggle("cores"));
        assert!(!has_label_toggle("tray"));
        assert!(!has_graph("not-a-panel"));
    }
}
