#pragma once

/// Runs while a browser with the extension does, which starts it: passes requests from browser.hpp's pipe to the
/// extension over stdin and stdout, as Chromium's native messaging has it.
int browserHost();
