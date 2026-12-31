#pragma once

#include <qjsonobject.h>

#include <optional>

namespace caelestia::win {

/// The browser extension in windows/extension. The browser starts `caelestia.exe` for it, which takes requests
/// on this pipe and passes them on. Nothing else can reach the extension.
///   {"type": "open", "url": …}       -> {"title", "browser": <process id>}
///   {"type": "reviews", "site"?: …}  -> {"sites": [{"site", "rows" | "error", "url"}]}
///   {"type": "quit"}                 ends the connection
inline constexpr auto k_browserPipe = "caelestia-browser";
/// What the extension's id follows from is "key" in its manifest.json
inline constexpr auto k_extensionOrigin = "chrome-extension://jlenooacnabpnahbjlhaijeaoamgjihn/";

/// Blocks. Nothing when no browser with the extension is running.
[[nodiscard]] std::optional<QJsonObject> askBrowser(const QJsonObject& request, int timeout);
/// Tells Chromium browsers which program to start for the extension. For this user only.
bool registerBrowserHost();
[[nodiscard]] QString extensionDir();

} // namespace caelestia::win
