// Visual theme: colors + font, separate from structural config. Themes can be
// loaded from `~/.config/xerotop-qt/themes/<name>.toml`; the built-in default
// reproduces the original dark look, and four presets are embedded in the
// binary.

#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <toml.hpp>

#include "config.h"
#include "palette.h"

namespace xerotop {

struct Theme {
    std::string fontFamily = "FiraCode Nerd Font Mono";
    std::string background = "#101014";
    std::string foreground = "#ccddee";
    std::string label = "#99aabb";
    std::string muted = "#667788";
    int fontSmall = 10;
    int fontNormal = 12;
    int fontLarge = 18;
    std::string green = "#66ff66";
    std::string cyan = "#66ccff";
    std::string amber = "#ffbf4d";
    std::string red = "#ff7366";
    std::string violet = "#c78cff";
    std::string ledOn = "#5fd75f";
    std::string graphBackground = "#000000";
    double graphBackgroundOpacity = 0.25;
    std::optional<std::vector<TempSensor>> sensors;
    std::optional<std::vector<HeaderButton>> header;

    Palette palette() const;

    bool operator==(const Theme &) const = default;
};

Theme defaultTheme();

struct ColorField {
    std::string_view key;
    std::string_view label;
    bool graph;
};

extern const std::array<ColorField, 11> COLOR_FIELDS;

/// The editable colour for a TOML field name, or an empty string.
const std::string &themeColor(const Theme &theme, std::string_view key);
/// Write an editable colour by TOML field name. Unknown keys are ignored.
void setThemeColor(Theme &theme, std::string_view key, std::string value);

/// `#rrggbb` (or `rrggbb`) -> 0..255 components; malformed falls back to mid grey.
std::array<int, 3> parseHex(std::string_view text);
std::string normalizeHex(std::string_view text);
std::string lightenHex(std::string_view text, double factor);
std::string sanitizeFont(std::string_view name);
Rgba rgbaFromHex(std::string_view text, double alpha);

/// One built-in theme. Defined by a generated translation unit that embeds
/// `themes/*.toml`, mirroring the Rust `include_str!` list.
struct EmbeddedTheme {
    std::string_view name;
    std::string_view text;
};

const std::vector<EmbeddedTheme> &embeddedThemes();
std::vector<std::string> embeddedThemeNames();

/// Strict slug so a name cannot escape the themes directory.
bool isValidThemeName(std::string_view name);

/// Resolve a theme: filesystem -> embedded -> built-in default.
Theme resolveTheme(std::string_view name);

/// "default", then filesystem theme stems sorted, then embedded names.
std::vector<std::string> listThemeNames();

Theme parseTheme(const toml::table &root, Diagnostics *diagnostics = nullptr,
                 bool strict = false);
Theme parseThemeText(std::string_view text, Diagnostics *diagnostics = nullptr,
                     bool strict = false);

toml::table toToml(const Theme &theme);
std::string toTomlText(const Theme &theme);

} // namespace xerotop
