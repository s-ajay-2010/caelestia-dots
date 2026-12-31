#include "caelestia/screenshot/screenshot.hpp"

#include <qbuffer.h>
#include <qdatetime.h>
#include <qguiapplication.h>
#include <qloggingcategory.h>
#include <qscreen.h>

#include <windows.h>

#include "caelestia/utils/cache.hpp"

namespace caelestia::screenshot {

using Qt::StringLiterals::operator""_s;

namespace {

Q_LOGGING_CATEGORY(lcScreenshot, "caelestia.screenshot", QtInfoMsg)

constexpr QStringView k_cacheExt = u".png";
constexpr int k_cacheVersion = 1;

// Copies the composed desktop, so it includes translucent windows and the shell itself
QImage grab(const QRect& rect) {
    if (rect.isEmpty())
        return {};
    HDC screen = GetDC(nullptr);
    HDC memory = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = rect.width();
    info.bmiHeader.biHeight = -rect.height();
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    QImage image;
    if (bitmap) {
        HGDIOBJ previous = SelectObject(memory, bitmap);
        if (BitBlt(memory, 0, 0, rect.width(), rect.height(), screen, rect.x(), rect.y(), SRCCOPY)) {
            GdiFlush();
            image = QImage(static_cast<const uchar*>(bits), rect.width(), rect.height(), QImage::Format_RGB32).copy();
        }
        SelectObject(memory, previous);
        DeleteObject(bitmap);
    }
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    if (image.isNull())
        qCWarning(lcScreenshot) << "Unable to copy" << rect << "from the screen";
    return image;
}

QRect nativeGeometry(const QScreen* screen) {
    return { screen->geometry().topLeft(), screen->geometry().size() * screen->devicePixelRatio() };
}

utils::FileCache& imageCache() {
    static utils::FileCache s_cache(u"screenshots"_s, 512ll * 1024 * 1024, k_cacheExt.toString(), k_cacheVersion);
    return s_cache;
}

} // namespace

bool isSupported() {
    return true;
}

QFuture<QImage> capture() {
    QRect region;
    const auto screens = QGuiApplication::screens();
    for (const auto* screen : screens)
        region |= nativeGeometry(screen);
    return QtFuture::makeReadyValueFuture(grab(region));
}

QFuture<QImage> capture(const QScreen* screen) {
    auto image = screen ? grab(nativeGeometry(screen)) : QImage();
    if (screen)
        image.setDevicePixelRatio(screen->devicePixelRatio());
    return QtFuture::makeReadyValueFuture(image);
}

QFuture<QImage> capture(const QRect& region) {
    return QtFuture::makeReadyValueFuture(grab(region));
}

QFuture<QString> cache(const QImage& image) {
    const auto key = QString::number(QDateTime::currentMSecsSinceEpoch());
    return imageCache()
        .store(key,
            [image] {
                QByteArray bytes;
                QBuffer buffer(&bytes);
                buffer.open(QIODevice::WriteOnly);
                image.save(&buffer, "PNG");
                return bytes;
            })
        .then([key](bool stored) {
            return stored ? imageCache().dir() + u'/' + key + k_cacheExt : QString();
        });
}

} // namespace caelestia::screenshot
