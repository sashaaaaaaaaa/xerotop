// AC/battery detection and the battery level, shared by the scheduler and the
// battery panel. Both read /sys/class/power_supply directly (no daemons).

#pragma once

#include <optional>
#include <string>

namespace xerotop {

struct BatteryState {
    double percent = 0.0;
    std::string status;
};

/// True when a Mains adapter exists and none is online. Machines without an AC
/// adapter (desktops) count as "on AC".
bool onBattery();

/// The first battery's capacity + status, if any.
std::optional<BatteryState> battery();

} // namespace xerotop
