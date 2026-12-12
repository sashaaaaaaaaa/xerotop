#pragma once

#include <QString>
#include <string>
#include <string_view>
#include <vector>

namespace xerotop {

inline QString qs(std::string_view s) {
    return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()));
}
inline QString qs(const std::string &s) { return qs(std::string_view(s)); }
inline QString qs(const QString &s) { return s; }

struct PrefsColorField {
    std::string key;
    std::string label;
    bool graph = false;
};
struct PanelKindInfo {
    std::string id;
    std::string label;
    bool graph = false;
    bool labelToggle = false;
};
struct PrefsGlyphInfo {
    std::string name;
    std::string glyph;
};
struct HeaderButtonRow {
    std::string slot;
    std::string icon;
    std::string command;
    std::string color;
};
struct SensorRow {
    std::string chip;
    std::string input;
    std::string label;
    std::string color;
    double fanMax = 0.0;
};
struct DiscoveredSensor {
    std::string chip;
    std::string input;
    std::string label;
    std::string kind;
    double value = 0.0;
};
struct ThemeSelection {
    std::string themeToml;
    std::string patchToml;
};
struct LoadedConfig {
    std::string text;
    bool salvaged = false;
};
struct PrefsSaveResult {
    bool ok = false;
    std::string error;
    std::string path;
};

std::string defaultConfigText();
std::string defaultPanelText(std::string_view kind);
LoadedConfig readConfigText();
std::string loadConfigText();
PrefsSaveResult saveConfigFile(std::string_view originalToml, std::string_view editedToml);
PrefsSaveResult saveThemeFile(std::string_view name, std::string_view themeToml,
                              std::string_view sourceName = {});
PrefsSaveResult saveThemeWithPanels(std::string_view configToml, std::string_view themeToml,
                                    std::string_view name, std::string_view sourceName = {});
/// True when the named theme is a pack with image surfaces (read-only in prefs).
bool themeHasSurfaces(std::string_view name);
std::vector<std::string> themeNamesList();
std::string resolveThemeToml(std::string_view name);
ThemeSelection selectThemeBundle(std::string_view name);
std::vector<PrefsColorField> themeColorFields();
std::vector<PanelKindInfo> panelKindsList();
std::vector<PrefsGlyphInfo> headerGlyphsList();
std::string defaultGlyphForCommand(std::string_view command);
std::string headerMenuCommand();
std::vector<HeaderButtonRow> defaultHeaderButtonsFor(std::string_view lockCommand);
std::vector<SensorRow> defaultSensorRows();
SensorRow averageSensorRow();
std::vector<std::string> sensorColorsList();
std::vector<DiscoveredSensor> discoveredSensorsList();
std::string configFilePath();
std::string backupFilePath();
std::string themesDirPath();

} // namespace xerotop
