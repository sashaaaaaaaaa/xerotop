#include "theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "toml_util.h"

namespace xerotop {
namespace {

using toml_util::Reader;

std::string trim(std::string_view text) {
    const auto begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string_view::npos)
        return {};
    const auto end = text.find_last_not_of(" \t\r\n");
    return std::string(text.substr(begin, end - begin + 1));
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

} // namespace

const std::array<ColorField, 11> COLOR_FIELDS = {{
    {"background", "Background", false},
    {"foreground", "Foreground", false},
    {"label", "Header / accent", false},
    {"muted", "Muted", false},
    {"green", "Graph green", true},
    {"cyan", "Graph cyan", true},
    {"amber", "Graph amber", true},
    {"red", "Graph red", true},
    {"violet", "Graph violet", true},
    {"led_on", "Keyboard LED", false},
    {"graph_background", "Graph background", false},
}};

Theme defaultTheme() { return Theme{}; }

Palette Theme::palette() const {
    return Palette{
        .green = rgbaFromHex(green, 0.9),
        .cyan = rgbaFromHex(cyan, 0.9),
        .amber = rgbaFromHex(amber, 0.9),
        .red = rgbaFromHex(red, 0.9),
        .violet = rgbaFromHex(violet, 0.9),
    };
}

const std::string &themeColor(const Theme &theme, std::string_view key) {
    static const std::string empty;
    if (key == "background") return theme.background;
    if (key == "foreground") return theme.foreground;
    if (key == "label") return theme.label;
    if (key == "muted") return theme.muted;
    if (key == "green") return theme.green;
    if (key == "cyan") return theme.cyan;
    if (key == "amber") return theme.amber;
    if (key == "red") return theme.red;
    if (key == "violet") return theme.violet;
    if (key == "led_on") return theme.ledOn;
    if (key == "graph_background") return theme.graphBackground;
    return empty;
}

void setThemeColor(Theme &theme, std::string_view key, std::string value) {
    if (key == "background") theme.background = std::move(value);
    else if (key == "foreground") theme.foreground = std::move(value);
    else if (key == "label") theme.label = std::move(value);
    else if (key == "muted") theme.muted = std::move(value);
    else if (key == "green") theme.green = std::move(value);
    else if (key == "cyan") theme.cyan = std::move(value);
    else if (key == "amber") theme.amber = std::move(value);
    else if (key == "red") theme.red = std::move(value);
    else if (key == "violet") theme.violet = std::move(value);
    else if (key == "led_on") theme.ledOn = std::move(value);
    else if (key == "graph_background") theme.graphBackground = std::move(value);
}

std::array<int, 3> parseHex(std::string_view text) {
    std::string value = trim(text);
    if (!value.empty() && value.front() == '#')
        value.erase(value.begin());
    if (value.size() == 6) {
        const int r = (hexDigit(value[0]) << 4) | hexDigit(value[1]);
        const int g = (hexDigit(value[2]) << 4) | hexDigit(value[3]);
        const int b = (hexDigit(value[4]) << 4) | hexDigit(value[5]);
        if (r >= 0 && g >= 0 && b >= 0)
            return {r, g, b};
    }
    return {128, 128, 128};
}

std::string normalizeHex(std::string_view text) {
    const auto [r, g, b] = parseHex(text);
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "#%02x%02x%02x", r, g, b);
    return buffer;
}

std::string lightenHex(std::string_view text, double factor) {
    const auto [r, g, b] = parseHex(text);
    const auto mix = [factor](int c) {
        return static_cast<int>(std::lround(static_cast<double>(c) +
                                            (255.0 - static_cast<double>(c)) * factor));
    };
    const int rr = std::clamp(mix(r), 0, 255);
    const int gg = std::clamp(mix(g), 0, 255);
    const int bb = std::clamp(mix(b), 0, 255);
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "#%02x%02x%02x", rr, gg, bb);
    return buffer;
}

std::string sanitizeFont(std::string_view name) {
    std::string out;
    out.reserve(name.size());
    for (char c : name) {
        if (c == '"' || c == '\\' || c == ';' || c == '{' || c == '}' || c == '\n' ||
            c == '\r')
            continue;
        out.push_back(c);
    }
    return out;
}

Rgba rgbaFromHex(std::string_view text, double alpha) {
    const auto [r, g, b] = parseHex(text);
    return Rgba{static_cast<double>(r) / 255.0, static_cast<double>(g) / 255.0,
                static_cast<double>(b) / 255.0, alpha};
}

std::vector<std::string> embeddedThemeNames() {
    std::vector<std::string> names;
    names.reserve(embeddedThemes().size());
    for (const EmbeddedTheme &theme : embeddedThemes())
        names.emplace_back(theme.name);
    return names;
}

bool isValidThemeName(std::string_view name) {
    if (name.empty())
        return false;
    return std::all_of(name.begin(), name.end(), [](char c) {
        const bool alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        const bool digit = c >= '0' && c <= '9';
        return alpha || digit || c == '_' || c == '-';
    });
}

std::vector<std::string> listThemeNames() {
    std::vector<std::string> names{"default"};
    std::error_code error;
    const std::filesystem::path dir = themesDir();
    if (std::filesystem::is_directory(dir, error)) {
        std::vector<std::string> found;
        for (const auto &entry : std::filesystem::directory_iterator(dir, error)) {
            if (!entry.is_regular_file())
                continue;
            if (entry.path().extension() != ".toml")
                continue;
            std::string stem = entry.path().stem().string();
            if (stem != "default")
                found.push_back(std::move(stem));
        }
        std::sort(found.begin(), found.end());
        names.insert(names.end(), found.begin(), found.end());
    }
    for (std::string &name : embeddedThemeNames()) {
        if (std::find(names.begin(), names.end(), name) == names.end())
            names.push_back(std::move(name));
    }
    return names;
}

Theme resolveTheme(std::string_view name) {
    std::string requested = name.empty() ? std::string("default") : std::string(name);
    if (!isValidThemeName(requested)) {
        std::fprintf(stderr, "xerotop-qt: invalid theme name '%s'; using default\n",
                     requested.c_str());
        return defaultTheme();
    }

    // 1. Filesystem override.
    std::ifstream input(themesDir() / (requested + ".toml"), std::ios::binary);
    if (input) {
        std::ostringstream buffer;
        buffer << input.rdbuf();
        Diagnostics diagnostics;
        Theme theme = parseThemeText(buffer.str(), &diagnostics, true);
        if (diagnostics.ok())
            return theme;
        std::fprintf(stderr, "xerotop-qt: theme '%s' in themes dir parse error; trying embedded\n",
                     requested.c_str());
    }

    // 2. Embedded preset.
    for (const EmbeddedTheme &embedded : embeddedThemes()) {
        if (embedded.name != requested)
            continue;
        Diagnostics diagnostics;
        Theme theme = parseThemeText(embedded.text, &diagnostics, true);
        if (diagnostics.ok())
            return theme;
        std::fprintf(stderr, "xerotop-qt: embedded theme '%s' parse error; using default\n",
                     requested.c_str());
        return defaultTheme();
    }

    // 3. Built-in default.
    if (requested != "default")
        std::fprintf(stderr, "xerotop-qt: theme '%s' not found; using built-in default\n",
                     requested.c_str());
    return defaultTheme();
}

Theme parseTheme(const toml::table &root, Diagnostics *diagnostics, bool strict) {
    Theme theme;
    Reader r(root, diagnostics, "", strict);
    theme.fontFamily = r.string("font_family", theme.fontFamily);
    theme.background = r.string("background", theme.background);
    theme.foreground = r.string("foreground", theme.foreground);
    theme.label = r.string("label", theme.label);
    theme.muted = r.string("muted", theme.muted);
    theme.fontSmall = r.intValue("font_small", theme.fontSmall);
    theme.fontNormal = r.intValue("font_normal", theme.fontNormal);
    theme.fontLarge = r.intValue("font_large", theme.fontLarge);
    theme.green = r.string("green", theme.green);
    theme.cyan = r.string("cyan", theme.cyan);
    theme.amber = r.string("amber", theme.amber);
    theme.red = r.string("red", theme.red);
    theme.violet = r.string("violet", theme.violet);
    theme.ledOn = r.string("led_on", theme.ledOn);
    theme.graphBackground = r.string("graph_background", theme.graphBackground);
    theme.graphBackgroundOpacity =
        r.number("graph_background_opacity", theme.graphBackgroundOpacity);

    if (const toml::array *items = r.array("sensors")) {
        std::vector<TempSensor> sensors;
        std::size_t index = 0;
        for (const toml::node &item : *items) {
            const toml::table *entry = item.as_table();
            if (!entry) {
                if (strict && diagnostics)
                    diagnostics->add("sensors[" + std::to_string(index) +
                                     "]: expected a table");
                ++index;
                continue;
            }
            const std::string prefix = "sensors[" + std::to_string(index) + "]";
            if (auto sensor = parseTempSensor(*entry, prefix, diagnostics, strict))
                sensors.push_back(std::move(*sensor));
            ++index;
        }
        theme.sensors = std::move(sensors);
    }

    if (const toml::array *items = r.array("header")) {
        std::vector<HeaderButton> buttons;
        std::size_t index = 0;
        for (const toml::node &item : *items) {
            const toml::table *entry = item.as_table();
            if (!entry) {
                if (strict && diagnostics)
                    diagnostics->add("header[" + std::to_string(index) +
                                     "]: expected a table");
                ++index;
                continue;
            }
            const std::string prefix = "header[" + std::to_string(index) + "]";
            if (auto button = parseHeaderButton(*entry, prefix, diagnostics, strict))
                buttons.push_back(std::move(*button));
            ++index;
        }
        theme.header = std::move(buttons);
    }
    return theme;
}

Theme parseThemeText(std::string_view text, Diagnostics *diagnostics, bool strict) {
    try {
        const toml::table root = toml::parse(text, "theme.toml");
        return parseTheme(root, diagnostics, strict);
    } catch (const toml::parse_error &error) {
        if (strict && diagnostics)
            diagnostics->add(std::string(error.description()));
        return defaultTheme();
    }
}

toml::table toToml(const Theme &theme) {
    toml::table table;
    table.insert("font_family", theme.fontFamily);
    table.insert("background", theme.background);
    table.insert("foreground", theme.foreground);
    table.insert("label", theme.label);
    table.insert("muted", theme.muted);
    table.insert("font_small", theme.fontSmall);
    table.insert("font_normal", theme.fontNormal);
    table.insert("font_large", theme.fontLarge);
    table.insert("green", theme.green);
    table.insert("cyan", theme.cyan);
    table.insert("amber", theme.amber);
    table.insert("red", theme.red);
    table.insert("violet", theme.violet);
    table.insert("led_on", theme.ledOn);
    table.insert("graph_background", theme.graphBackground);
    table.insert("graph_background_opacity", theme.graphBackgroundOpacity);
    if (theme.sensors) {
        toml::array sensors;
        for (const TempSensor &sensor : *theme.sensors)
            sensors.push_back(::xerotop::toToml(sensor));
        table.insert("sensors", std::move(sensors));
    }
    if (theme.header) {
        toml::array header;
        for (const HeaderButton &button : *theme.header)
            header.push_back(::xerotop::toToml(button));
        table.insert("header", std::move(header));
    }
    return table;
}

std::string toTomlText(const Theme &theme) {
    std::ostringstream out;
    out << toToml(theme);
    return out.str();
}

} // namespace xerotop
