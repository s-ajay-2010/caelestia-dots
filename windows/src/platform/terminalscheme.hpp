#pragma once

#include <qcolor.h>
#include <qlist.h>

namespace caelestia::win {

/// Updates the "Caelestia" colour scheme in Windows Terminal's settings. Does nothing
/// unless the installer has added that scheme, so no other setup is ever touched.
void setTerminalScheme(
    const QList<QColor>& palette, const QColor& background, const QColor& foreground, const QColor& cursor);

} // namespace caelestia::win
