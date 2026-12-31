#pragma once

class QQmlEngine;

namespace caelestia::win {

/// Only for --preview: a pipe that runs QML code, and sends pointer and key input to the
/// shell's own windows, without touching the real pointer. See tools/try.sh.
void startTesting(QQmlEngine* engine);

} // namespace caelestia::win
