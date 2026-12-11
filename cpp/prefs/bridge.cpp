#include "bridge.h"

#include <filesystem>
#include <fstream>
#include <sstream>

#include <toml.hpp>

#include "config.h"
#include "header.h"
#include "merge.h"
#include "panel_kinds.h"
#include "sensors.h"
#include "theme.h"

namespace xerotop {
namespace fs = std::filesystem;

std::string defaultConfigText() { return std::string(xerotop::defaultConfigToml()); }

std::string defaultPanelText(std::string_view kind) { return xerotop::defaultPanelToml(kind); }

LoadedConfig readConfigText() {
    const fs::path path = configPath();
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        (void)loadConfig();
        std::ifstream fresh(path, std::ios::binary);
        std::ostringstream created;
        created << fresh.rdbuf();
        return {created.str(), false};
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    const std::string text = buffer.str();

    Diagnostics strict;
    (void)parseConfigText(text, &strict, true);
    if (strict.ok())
        return {text, false};

    // The bar would have salvaged this on load. Show the same normalised form;
    // loadConfig() already copied the original to the backup path.
    (void)loadConfig();
    Diagnostics lenient;
    const Config salvaged = parseConfigText(text, &lenient, false);
    return {toTomlText(salvaged), true};
}

std::string loadConfigText() {
    const Config config = loadConfig();
    return toTomlText(config);
}

PrefsSaveResult saveConfigFile(std::string_view originalToml, std::string_view editedToml) {
    // Validate the edited document, then write its values over the original
    // text so comments and layout survive. The merger falls back to `edited`
    // when the original cannot be parsed, matching the Rust prefs save path.
    const std::string merged = mergeConfigText(originalToml, editedToml);
    const SaveResult result = xerotop::saveConfigText(merged);
    return {result.ok, result.error, result.path.string()};
}

namespace {

PrefsSaveResult writeThemeFile(std::string_view name, const Theme &theme) {
    PrefsSaveResult out;
    if (name == "default") {
        out.error = "theme name 'default' is reserved";
        return out;
    }
    if (!isValidThemeName(name)) {
        out.error = "use only letters, digits, '-' or '_'";
        return out;
    }
    std::error_code ec;
    fs::create_directories(themesDir(), ec);
    const fs::path path = themesDir() / (std::string(name) + ".toml");
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        out.error = "cannot write theme";
        return out;
    }
    file << toTomlText(theme);
    if (!file) {
        out.error = "cannot write theme";
        return out;
    }
    out.ok = true;
    out.path = path.string();
    return out;
}

} // namespace

PrefsSaveResult saveThemeFile(std::string_view name, std::string_view themeToml) {
    Diagnostics diag;
    const Theme theme = parseThemeText(themeToml, &diag, true);
    if (!diag.ok())
        return {false, "theme: " + (diag.errors.empty() ? std::string("invalid")
                                                        : diag.errors.front()),
                {}};
    return writeThemeFile(name, theme);
}

PrefsSaveResult saveThemeWithPanels(std::string_view configToml, std::string_view themeToml,
                                    std::string_view name) {
    Diagnostics configDiag;
    const Config config = parseConfigText(configToml, &configDiag, true);
    if (!configDiag.ok())
        return {false, "config: " + configDiag.errors.front(), {}};

    Diagnostics themeDiag;
    Theme theme = parseThemeText(themeToml, &themeDiag, true);
    if (!themeDiag.ok())
        return {false, "theme: " + themeDiag.errors.front(), {}};

    theme.sensors = config.temp.sensors;
    theme.header = config.header;
    return writeThemeFile(name, theme);
}

std::vector<std::string> themeNamesList() { return listThemeNames(); }

std::string resolveThemeToml(std::string_view name) { return toTomlText(resolveTheme(name)); }

ThemeSelection selectThemeBundle(std::string_view name) {
    const Theme theme = resolveTheme(name);
    ThemeSelection selection;
    selection.themeToml = toTomlText(theme);

    toml::table patch;
    patch.insert("theme", std::string(name));
    if (theme.sensors) {
        toml::table temp;
        toml::array sensors;
        for (const TempSensor &sensor : *theme.sensors)
            sensors.push_back(toToml(sensor));
        temp.insert("sensor", std::move(sensors));
        patch.insert("temp", std::move(temp));
    }
    if (theme.header) {
        toml::array buttons;
        for (const HeaderButton &button : *theme.header)
            buttons.push_back(toToml(button));
        patch.insert("header_button", std::move(buttons));
    }
    selection.patchToml = toTomlText(patch);
    return selection;
}

std::vector<PrefsColorField> themeColorFields() {
    std::vector<PrefsColorField> out;
    for (const auto &field : COLOR_FIELDS)
        out.push_back({std::string(field.key), std::string(field.label), field.graph});
    return out;
}

std::vector<PanelKindInfo> panelKindsList() {
    std::vector<PanelKindInfo> out;
    for (const auto &kind : panelKinds())
        out.push_back({std::string(kind.id), std::string(kind.label), kind.graph,
                       kind.labelToggle});
    return out;
}

std::vector<PrefsGlyphInfo> headerGlyphsList() {
    std::vector<PrefsGlyphInfo> out;
    for (const auto &glyph : headerGlyphs())
        out.push_back({glyph.name, glyph.glyph});
    return out;
}

std::string defaultGlyphForCommand(std::string_view command) { return defaultGlyph(command); }

std::string headerMenuCommand() { return std::string(HEADER_MENU); }

std::vector<HeaderButtonRow> defaultHeaderButtonsFor(std::string_view lockCommand) {
    Actions actions;
    actions.lock = std::string(lockCommand);
    std::vector<HeaderButtonRow> out;
    for (const auto &button : defaultHeaderButtons(actions))
        out.push_back({std::string(tomlName(button.slot)), button.icon, button.command,
                       button.color});
    return out;
}

std::vector<SensorRow> defaultSensorRows() {
    std::vector<SensorRow> out;
    for (const auto &sensor : defaultSensors())
        out.push_back({sensor.chip, sensor.input, sensor.label, sensor.color, sensor.fanMax});
    return out;
}

SensorRow averageSensorRow() {
    return {std::string(AVG_CHIP), "", "avg", std::string(SENSOR_COLORS[0]), 0.0};
}

std::vector<std::string> sensorColorsList() {
    std::vector<std::string> out;
    for (const auto color : SENSOR_COLORS)
        out.push_back(std::string(color));
    return out;
}

std::vector<DiscoveredSensor> discoveredSensorsList() {
    std::vector<DiscoveredSensor> out;
    for (const auto &sensor : listSensors()) {
        const std::string kind = sensor.kind == SensorKind::Fan
                                     ? "fan"
                                     : (sensor.kind == SensorKind::Voltage ? "voltage" : "temp");
        out.push_back({sensor.chip, sensor.input, sensor.label.value_or(""), kind, sensor.value});
    }
    return out;
}

std::string configFilePath() { return configPath().string(); }
std::string backupFilePath() { return backupPath().string(); }
std::string themesDirPath() { return themesDir().string(); }

} // namespace xerotop
