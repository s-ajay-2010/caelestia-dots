#pragma once

#include <qquickimageprovider.h>

namespace caelestia::win {

/// The wallpaper cropped to size and blurred, at a quarter of that size
[[nodiscard]] QImage blurredWallpaper(const QString& path, const QSize& size);

/// image://blur/<width>x<height>/<path>
///
/// The wallpaper as it looks through the frame. Windows can only blur behind whole
/// windows, so the shell draws this under its tint instead. It is made once at a quarter
/// of the size, which nobody can see after a blur this strong.
class BlurProvider : public QQuickImageProvider {
public:
    BlurProvider()
        : QQuickImageProvider(Image, ForceAsynchronousImageLoading) {}
    QImage requestImage(const QString& id, QSize* size, const QSize& requested) override;
};

} // namespace caelestia::win
