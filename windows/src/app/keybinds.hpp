#pragma once

namespace caelestia::win {

class WorkspaceSlide;

/// Loads the shortcuts from ~/.config/caelestia/keybinds.json, or the ones that came with
/// the shell, and again whenever the file changes. The slide follows swipes on the touchpad.
void startKeybinds(WorkspaceSlide* slide);

} // namespace caelestia::win
