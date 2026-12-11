// hwmon discovery shared by the bar's sampler and the prefs sensor editor, so
// "which sensors exist" and "which ones are the defaults" cannot drift.

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace xerotop {

/// Sentinel chip name for the averaging row.
inline constexpr std::string_view AVG_CHIP = "@avg";

/// Palette assigned to newly added sensor rows, cycled by row index.
inline constexpr std::string_view SENSOR_COLORS[] = {"#ff7366", "#c78cff", "#66ccff",
                                                    "#66ff66", "#ffbf4d"};

enum class SensorKind { Temp, Fan, Voltage };

struct SensorInfo {
    std::string chip;
    std::string input;
    std::optional<std::string> label;
    SensorKind kind = SensorKind::Temp;
    double value = 0.0;
};

/// One auto-detected default row (chip, input, label, color).
struct DefaultSensorRow {
    std::string chip;
    std::string input;
    std::string label;
    std::string color;
    double fanMax = 0.0;
};

SensorKind inputKind(std::string_view input);

/// Sorted `/sys/class/hwmon/hwmonN` directories.
std::vector<std::filesystem::path> hwmonDirs();

/// Every readable hwmon temp/fan/voltage input with its chip + label.
std::vector<SensorInfo> listSensors();

/// The same set the panel auto-picks when no sensors are configured.
std::vector<DefaultSensorRow> defaultSensors();

} // namespace xerotop
