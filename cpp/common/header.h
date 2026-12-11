// Header icon buttons: the glyph palette, command-based fallback glyphs and the
// default slots, shared by the bar and the prefs editor.

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "config.h"

namespace xerotop {

/// Sentinel command that opens the power popover (logout/reboot/shutdown).
inline constexpr std::string_view HEADER_MENU = "@menu";

struct GlyphInfo {
    std::string name;
    std::string glyph;
};

const std::vector<GlyphInfo> &headerGlyphs();

/// Best-guess glyph for a command when the icon is blank.
std::string defaultGlyph(std::string_view command);

/// Power-menu left of the time, lock right of the time.
std::vector<HeaderButton> defaultHeaderButtons(const Actions &actions);

} // namespace xerotop
