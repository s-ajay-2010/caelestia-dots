#pragma once

#include "commands.hpp"

namespace caelestia::win {

/// Stand-ins for the Linux tools the config calls.
void registerBuiltins();
/// nmcli, over the Windows WLAN and IP helper APIs.
void registerNetwork();
/// brightnessctl and ddcutil.
void registerBrightness();

/// Files below /sys/class/net/<name>, e.g. "speed" or "statistics/rx_bytes".
[[nodiscard]] QByteArray interfaceValue(const QString& name, const QString& file);
[[nodiscard]] bool isPhysicalInterface(const QString& name);

} // namespace caelestia::win
