#include "power.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace xerotop {
namespace {

std::optional<std::string> readFile(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    if (!input)
        return std::nullopt;
    std::ostringstream buffer;
    buffer << input.rdbuf();
    std::string text = buffer.str();
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ' ||
                             text.back() == '\t'))
        text.pop_back();
    return text;
}

} // namespace

bool onBattery() {
    std::error_code error;
    bool sawAc = false;
    for (const auto &entry :
         std::filesystem::directory_iterator("/sys/class/power_supply", error)) {
        if (error)
            break;
        auto type = readFile(entry.path() / "type");
        if (!type || *type != "Mains")
            continue;
        sawAc = true;
        auto online = readFile(entry.path() / "online");
        if (online && *online == "1")
            return false;
    }
    return sawAc;
}

std::optional<BatteryState> battery() {
    std::error_code error;
    for (const auto &entry :
         std::filesystem::directory_iterator("/sys/class/power_supply", error)) {
        if (error)
            break;
        auto type = readFile(entry.path() / "type");
        if (!type || *type != "Battery")
            continue;
        auto capacity = readFile(entry.path() / "capacity");
        if (!capacity)
            return std::nullopt;
        try {
            BatteryState state;
            state.percent = std::stod(*capacity);
            state.status = readFile(entry.path() / "status").value_or("");
            return state;
        } catch (const std::exception &) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

} // namespace xerotop
