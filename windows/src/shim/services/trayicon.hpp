#pragma once

#include <qimage.h>
#include <qstring.h>

#include <windows.h>

namespace qs::service::sni {

/// Apps give the taskbar an icon of 16 pixels, and the bar shows it larger. This looks for the same picture in
/// the app's own files, which mostly hold it in larger sizes too, and else enlarges it with sharp edges.
[[nodiscard]] QImage sharpTrayIcon(HICON icon, const QString& program);

} // namespace qs::service::sni
