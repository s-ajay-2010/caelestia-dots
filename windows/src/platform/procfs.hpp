#pragma once

namespace caelestia::win {

/// Serves the /proc, /sys and /etc files the shell reads, filled in from Win32.
void installProcFs();

} // namespace caelestia::win
