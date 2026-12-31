#pragma once

#include <qquickimageprovider.h>
#include <qstring.h>

namespace caelestia::win {

/// Icon names are either a freedesktop name ("folder", "image-png"), which maps to the
/// matching Windows icon, or one of the ids below.
///   app-<hex>    an entry of the Apps folder, by its parsing name
///   file-<hex>   the icon of a file, usually an exe
[[nodiscard]] QString appIcon(const QString& parsingName);
[[nodiscard]] QString fileIcon(const QString& path);
[[nodiscard]] bool hasIcon(const QString& name);
[[nodiscard]] QString iconUrl(const QString& name);

/// Registers a picture that lives in memory, such as a tray icon. Returns its URL.
[[nodiscard]] QString storeImage(const QString& key, const QImage& image);

/// image://icon/<name>
class IconProvider : public QQuickImageProvider {
public:
    IconProvider();
    QImage requestImage(const QString& id, QSize* size, const QSize& requested) override;
};

} // namespace caelestia::win
