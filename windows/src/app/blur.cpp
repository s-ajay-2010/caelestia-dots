#include "blur.hpp"

#include <qimagereader.h>

namespace caelestia::win {

namespace {

constexpr int k_scale = 4;
// About 25 px at full size, the look of Hyprland's blur with size 8 and two passes
constexpr int k_radius = 6;

/// One box blur over each line, with the edges extended outwards. Three of these are
/// very close to a Gaussian.
void blurLines(const QImage& from, QImage& to, bool vertical) {
    const int length = vertical ? from.height() : from.width();
    const int lines = vertical ? from.width() : from.height();
    const auto step = vertical ? from.bytesPerLine() : 4;
    const auto next = vertical ? 4 : from.bytesPerLine();
    constexpr int k_width = k_radius * 2 + 1;
    for (int line = 0; line < lines; ++line) {
        const auto* const in = from.constBits() + line * next;
        auto* const out = to.bits() + line * next;
        for (int channel = 0; channel < 3; ++channel) {
            const auto at = [&](int i) { return int(in[std::clamp(i, 0, length - 1) * step + channel]); };
            int sum = 0;
            for (int i = -k_radius; i <= k_radius; ++i)
                sum += at(i);
            for (int i = 0; i < length; ++i) {
                out[i * step + channel] = static_cast<uchar>((sum + k_width / 2) / k_width);
                sum += at(i + k_radius + 1) - at(i - k_radius);
            }
        }
    }
}

/// Hyprland's settings: contrast 0.89, brightness 0.96, vibrancy 0.17.
void grade(QImage& image) {
    for (int y = 0; y < image.height(); ++y) {
        auto* const line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const float grey = static_cast<float>(qGray(line[x]));
            const auto apply = [&](int value) {
                const float vivid = grey + (static_cast<float>(value) - grey) * 1.17F;
                return std::clamp(static_cast<int>(((vivid - 127.5F) * 0.89F + 127.5F) * 0.96F + 0.5F), 0, 255);
            };
            line[x] = qRgb(apply(qRed(line[x])), apply(qGreen(line[x])), apply(qBlue(line[x])));
        }
    }
}

} // namespace

QImage blurredWallpaper(const QString& path, const QSize& size) {
    const QSize target = size / k_scale;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    auto image = reader.read();
    if (image.isNull() || target.isEmpty())
        return {};
    // Cropped to fill, like the wallpaper itself
    image = image.scaled(target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    image = image.copy((image.width() - target.width()) / 2, (image.height() - target.height()) / 2, target.width(),
                     target.height())
                .convertToFormat(QImage::Format_RGB32);
    auto other = image.copy();
    for (int i = 0; i < 3; ++i) {
        blurLines(image, other, false);
        blurLines(other, image, true);
    }
    grade(image);
    return image;
}

QImage BlurProvider::requestImage(const QString& id, QSize* size, const QSize&) {
    const auto dimensions = id.section(u'/', 0, 0).split(u'x');
    auto image = blurredWallpaper(id.section(u'/', 1), { dimensions.value(0).toInt(), dimensions.value(1).toInt() });
    if (size)
        *size = image.size();
    return image;
}

} // namespace caelestia::win
