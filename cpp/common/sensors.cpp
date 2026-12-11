#include "sensors.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>

namespace xerotop {
namespace {

std::optional<std::string> readFile(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    if (!input)
        return std::nullopt;
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

std::string trim(std::string_view text) {
    const auto begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string_view::npos)
        return {};
    const auto end = text.find_last_not_of(" \t\r\n");
    return std::string(text.substr(begin, end - begin + 1));
}

std::optional<double> readInput(const std::filesystem::path &dir, std::string_view input) {
    auto text = readFile(dir / (std::string(input) + "_input"));
    if (!text)
        return std::nullopt;
    try {
        const double value = std::stod(trim(*text));
        switch (inputKind(input)) {
        case SensorKind::Temp:
        case SensorKind::Voltage:
            return value / 1000.0;
        case SensorKind::Fan:
            return value;
        }
    } catch (const std::exception &) {
        return std::nullopt;
    }
    return std::nullopt;
}

} // namespace

SensorKind inputKind(std::string_view input) {
    const auto starts = [input](std::string_view prefix) {
        return input.size() >= prefix.size() && input.substr(0, prefix.size()) == prefix;
    };
    if (starts("fan"))
        return SensorKind::Fan;
    if (starts("in"))
        return SensorKind::Voltage;
    return SensorKind::Temp;
}

std::vector<std::filesystem::path> hwmonDirs() {
    std::vector<std::filesystem::path> dirs;
    std::error_code error;
    for (const auto &entry : std::filesystem::directory_iterator("/sys/class/hwmon", error)) {
        dirs.push_back(entry.path());
    }
    std::sort(dirs.begin(), dirs.end());
    return dirs;
}

std::vector<SensorInfo> listSensors() {
    std::vector<SensorInfo> result;
    for (const std::filesystem::path &dir : hwmonDirs()) {
        auto name = readFile(dir / "name");
        if (!name)
            continue;
        const std::string chip = trim(*name);
        if (chip.empty())
            continue;

        std::vector<std::string> inputs;
        std::error_code error;
        for (const auto &entry : std::filesystem::directory_iterator(dir, error)) {
            if (!entry.is_regular_file())
                continue;
            const std::string filename = entry.path().filename().string();
            const bool candidate = (filename.rfind("temp", 0) == 0 ||
                                    filename.rfind("fan", 0) == 0 ||
                                    filename.rfind("in", 0) == 0);
            if (!candidate)
                continue;
            constexpr std::string_view suffix = "_input";
            if (filename.size() <= suffix.size() ||
                filename.compare(filename.size() - suffix.size(), suffix.size(), suffix) != 0)
                continue;
            inputs.push_back(filename.substr(0, filename.size() - suffix.size()));
        }
        std::sort(inputs.begin(), inputs.end());

        for (const std::string &input : inputs) {
            auto value = readInput(dir, input);
            if (!value)
                continue;
            std::optional<std::string> label;
            if (auto text = readFile(dir / (input + "_label"))) {
                std::string trimmed = trim(*text);
                if (!trimmed.empty())
                    label = std::move(trimmed);
            }
            result.push_back(SensorInfo{
                .chip = chip,
                .input = input,
                .label = std::move(label),
                .kind = inputKind(input),
                .value = *value,
            });
        }
    }
    return result;
}

std::vector<DefaultSensorRow> defaultSensors() {
    const std::vector<SensorInfo> all = listSensors();
    const auto firstTemp = [&all](const std::vector<std::string_view> &chips)
        -> std::optional<std::pair<std::string, std::string>> {
        for (const SensorInfo &sensor : all) {
            if (sensor.kind != SensorKind::Temp)
                continue;
            if (std::find(chips.begin(), chips.end(), sensor.chip) != chips.end())
                return std::make_pair(sensor.chip, sensor.input);
        }
        return std::nullopt;
    };

    std::vector<DefaultSensorRow> rows;
    const auto push = [&rows](std::optional<std::pair<std::string, std::string>> selected,
                              std::string label, std::string_view color) {
        if (!selected)
            return;
        rows.push_back(DefaultSensorRow{
            .chip = std::move(selected->first),
            .input = std::move(selected->second),
            .label = std::move(label),
            .color = std::string(color),
            .fanMax = 0.0,
        });
    };

    push(firstTemp({"k10temp", "coretemp", "zenpower"}), "cpu", SENSOR_COLORS[0]);
    push(firstTemp({"amdgpu", "radeon", "nouveau", "nvidia"}), "gpu", SENSOR_COLORS[1]);
    push(firstTemp({"nvme", "drivetemp"}), "ssd", SENSOR_COLORS[2]);

    std::optional<std::pair<std::string, std::string>> fan;
    for (const SensorInfo &sensor : all) {
        if (sensor.kind == SensorKind::Fan && sensor.value > 0.0) {
            fan = std::make_pair(sensor.chip, sensor.input);
            break;
        }
    }
    push(std::move(fan), "fan", SENSOR_COLORS[4]);
    return rows;
}

} // namespace xerotop
