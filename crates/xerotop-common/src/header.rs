//! Header icon buttons: the glyph palette, command-based fallback glyphs and the
//! default slots. Shared so the bar renders and the prefs editor offers exactly
//! the same buttons.

use crate::config::{Actions, HeaderButton, HeaderSlot};

/// Sentinel command that opens the power popover (logout/reboot/shutdown).
pub const HEADER_MENU: &str = "@menu";

/// Curated Nerd Font glyphs offered in the glyph picker (label, glyph).
pub const HEADER_GLYPHS: &[(&str, &str)] = &[
    ("power", "\u{f011}"),
    ("lock", "\u{f023}"),
    ("logout", "\u{f08b}"),
    ("reboot", "\u{f021}"),
    ("terminal", "\u{f489}"),
    ("files", "\u{f07b}"),
    ("browser", "\u{f0ac}"),
    ("search", "\u{f002}"),
    ("settings", "\u{f013}"),
    ("home", "\u{f015}"),
    ("music", "\u{f001}"),
    ("camera", "\u{f030}"),
    ("volume", "\u{f028}"),
    ("brightness", "\u{f185}"),
    ("calendar", "\u{f073}"),
    ("keyboard", "\u{f11c}"),
    ("display", "\u{f108}"),
    ("bluetooth", "\u{f293}"),
    ("wifi", "\u{f1eb}"),
    ("bell", "\u{f0f3}"),
];

/// Best-guess glyph for a header command when its icon is left blank, so a
/// button never renders empty. Matches the power popover and a few common
/// commands by keyword.
pub fn default_glyph(command: &str) -> &'static str {
    let c = command.to_lowercase();
    if command == HEADER_MENU || c.contains("poweroff") || c.contains("shutdown") {
        "\u{f011}" // power
    } else if c.contains("lock") {
        "\u{f023}"
    } else if c.contains("logout") || c.contains("terminate-session") {
        "\u{f08b}"
    } else if c.contains("reboot") {
        "\u{f021}"
    } else if c.contains("term")
        || c.contains("foot")
        || c.contains("kitty")
        || c.contains("alacritty")
        || c.contains("ghostty")
    {
        "\u{f489}" // terminal
    } else {
        "" // unknown / blank → no glyph (don't force a placeholder dot)
    }
}

/// The default header buttons (power-menu left of time, lock right of time),
/// used when nothing is configured.
pub fn default_header_buttons(actions: &Actions) -> Vec<HeaderButton> {
    vec![
        HeaderButton {
            slot: HeaderSlot::TimeLeft,
            icon: "\u{f011}".into(), // power
            command: HEADER_MENU.into(),
            color: "#5fd75f".into(), // green
        },
        HeaderButton {
            slot: HeaderSlot::TimeRight,
            icon: "\u{f023}".into(), // lock
            command: actions.lock.clone(),
            color: "#d4af37".into(), // brass
        },
    ]
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn glyphs_have_unique_labels() {
        for (i, (name, glyph)) in HEADER_GLYPHS.iter().enumerate() {
            assert!(!glyph.is_empty());
            for (other, _) in &HEADER_GLYPHS[i + 1..] {
                assert_ne!(name, other);
            }
        }
    }

    #[test]
    fn default_glyph_follows_the_command() {
        assert_eq!(default_glyph(HEADER_MENU), "\u{f011}");
        assert_eq!(default_glyph("systemctl reboot"), "\u{f021}");
        assert_eq!(default_glyph("loginctl lock-session"), "\u{f023}");
        assert_eq!(default_glyph(""), "");
    }

    #[test]
    fn default_buttons_use_the_lock_action() {
        let actions = Actions {
            lock: "my-lock".into(),
            ..Actions::default()
        };
        let buttons = default_header_buttons(&actions);
        assert_eq!(buttons.len(), 2);
        assert_eq!(buttons[1].slot, HeaderSlot::TimeRight);
        assert_eq!(buttons[1].command, "my-lock");
    }
}
