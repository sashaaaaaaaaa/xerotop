#include "header.h"

#include <algorithm>
#include <cctype>

namespace xerotop {
namespace {

bool contains(const std::string &haystack, std::string_view needle) {
    return haystack.find(needle) != std::string::npos;
}

} // namespace

const std::vector<GlyphInfo> &headerGlyphs() {
    static const std::vector<GlyphInfo> glyphs = {
        {"power", "\uF011"},      {"lock", "\uF023"},       {"logout", "\uF08B"},
        {"reboot", "\uF021"},     {"terminal", "\uF489"},   {"files", "\uF07B"},
        {"browser", "\uF0AC"},    {"search", "\uF002"},     {"settings", "\uF013"},
        {"home", "\uF015"},       {"music", "\uF001"},      {"camera", "\uF030"},
        {"volume", "\uF028"},     {"brightness", "\uF185"}, {"calendar", "\uF073"},
        {"keyboard", "\uF11C"},   {"display", "\uF108"},    {"bluetooth", "\uF293"},
        {"wifi", "\uF1EB"},       {"bell", "\uF0F3"},
    };
    return glyphs;
}

std::string defaultGlyph(std::string_view command) {
    std::string lower;
    lower.reserve(command.size());
    for (char c : command)
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));

    if (command == HEADER_MENU || contains(lower, "poweroff") || contains(lower, "shutdown"))
        return "\uF011";
    if (contains(lower, "lock"))
        return "\uF023";
    if (contains(lower, "logout") || contains(lower, "terminate-session"))
        return "\uF08B";
    if (contains(lower, "reboot"))
        return "\uF021";
    if (contains(lower, "term") || contains(lower, "foot") || contains(lower, "kitty") ||
        contains(lower, "alacritty") || contains(lower, "ghostty"))
        return "\uF489";
    return {};
}

std::vector<HeaderButton> defaultHeaderButtons(const Actions &actions) {
    return {
        HeaderButton{HeaderSlot::TimeLeft, "\uF011", std::string(HEADER_MENU), "#5fd75f"},
        HeaderButton{HeaderSlot::TimeRight, "\uF023", actions.lock, "#d4af37"},
    };
}

} // namespace xerotop
