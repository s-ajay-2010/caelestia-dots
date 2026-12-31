#include "icons.hpp"

#include <qcache.h>
#include <qdir.h>
#include <qmutex.h>

#include <windows.h>
#include <commctrl.h>
#include <commoncontrols.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

namespace caelestia::win {

using Microsoft::WRL::ComPtr;
using Qt::StringLiterals::operator""_s;

namespace {

QMutex s_mutex;
QCache<QString, QImage> s_cache(48 * 1024); // KiB
QHash<QString, QImage> s_stored;

const wchar_t* wide(const QString& s) {
    return reinterpret_cast<const wchar_t*>(s.utf16());
}

QString unhex(const QString& s) {
    return QString::fromUtf8(QByteArray::fromHex(s.toLatin1()));
}

struct ComScope {
    ComScope() { ok = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)); }
    ~ComScope() {
        if (ok)
            CoUninitialize();
    }
    bool ok;
};

QImage fromBitmap(HBITMAP bitmap) {
    BITMAP info{};
    GetObjectW(bitmap, sizeof(info), &info);
    QImage image(info.bmWidth, std::abs(info.bmHeight), QImage::Format_ARGB32_Premultiplied);
    BITMAPINFO header{};
    header.bmiHeader.biSize = sizeof(header.bmiHeader);
    header.bmiHeader.biWidth = info.bmWidth;
    header.bmiHeader.biHeight = -image.height();
    header.bmiHeader.biPlanes = 1;
    header.bmiHeader.biBitCount = 32;
    header.bmiHeader.biCompression = BI_RGB;
    auto* const dc = GetDC(nullptr);
    GetDIBits(dc, bitmap, 0, static_cast<UINT>(image.height()), image.bits(), &header, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    return image;
}

QImage shellIcon(const QString& parsingName, int size) {
    const ComScope com;
    ComPtr<IShellItemImageFactory> factory;
    if (FAILED(SHCreateItemFromParsingName(wide(parsingName), nullptr, IID_PPV_ARGS(&factory))))
        return {};
    HBITMAP bitmap = nullptr;
    if (FAILED(factory->GetImage({ size, size }, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &bitmap)))
        return {};
    auto image = fromBitmap(bitmap);
    DeleteObject(bitmap);
    return image;
}

/// File extension or folder that carries the icon of a freedesktop name
QString typeFor(const QString& name) {
    static const QHash<QString, QString> k_types{
        { u"application-pdf"_s, u".pdf"_s },
        { u"application-zip"_s, u".zip"_s },
        { u"application-json"_s, u".json"_s },
        { u"application-x-zerosize"_s, u".bin"_s },
        { u"application-x-executable"_s, u".exe"_s },
        { u"image-missing"_s, u".exe"_s },
        { u"text-plain"_s, u".txt"_s },
        { u"text-html"_s, u".html"_s },
        { u"text-markdown"_s, u".md"_s },
        { u"audio-mpeg"_s, u".mp3"_s },
        { u"audio-flac"_s, u".flac"_s },
        { u"video-mp4"_s, u".mp4"_s },
        { u"video-x-matroska"_s, u".mkv"_s },
        { u"image-jpeg"_s, u".jpg"_s },
    };
    if (name == u"inode-directory" || name == u"folder" || name.startsWith(u"folder-"))
        return u"folder"_s;
    if (const auto it = k_types.constFind(name); it != k_types.cend())
        return *it;
    for (const auto* const kind : { u"image-", u"video-", u"audio-", u"text-" }) {
        if (name.startsWith(QStringView(kind)))
            return u'.' + name.section(u'-', -1);
    }
    return {};
}

QImage typeIcon(const QString& type, int size) {
    const ComScope com;
    const bool folder = type == u"folder";
    SHFILEINFOW info{};
    if (!SHGetFileInfoW(folder ? L"folder" : wide(type), folder ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL,
            &info, sizeof(info), SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX))
        return {};
    ComPtr<IImageList> list;
    if (FAILED(SHGetImageList(size > 48 ? SHIL_JUMBO : SHIL_EXTRALARGE, IID_PPV_ARGS(&list))))
        return {};
    HICON icon = nullptr;
    if (FAILED(list->GetIcon(info.iIcon, ILD_TRANSPARENT, &icon)))
        return {};
    auto image = QImage::fromHICON(icon);
    DestroyIcon(icon);
    return image;
}

} // namespace

QString appIcon(const QString& parsingName) {
    return u"app-"_s + QString::fromLatin1(parsingName.toUtf8().toHex());
}

QString fileIcon(const QString& path) {
    return u"file-"_s + QString::fromLatin1(path.toUtf8().toHex());
}

bool hasIcon(const QString& name) {
    return name.startsWith(u"app-") || name.startsWith(u"file-") || name.startsWith(u"stored-") ||
           !typeFor(name).isEmpty();
}

QString iconUrl(const QString& name) {
    return u"image://icon/"_s + name;
}

QString storeImage(const QString& key, const QImage& image) {
    // The contents are part of the URL, or Image would keep showing the old picture
    const auto hash = qHashBits(image.constBits(), static_cast<size_t>(image.sizeInBytes()));
    const auto name = u"stored-%1-%2"_s.arg(key, QString::number(hash, 16));
    const QMutexLocker lock(&s_mutex);
    s_stored.removeIf([prefix = u"stored-"_s + key + u'-', &name](auto entry) {
        return entry.key().startsWith(prefix) && entry.key() != name;
    });
    s_stored.insert(name, image);
    return iconUrl(name);
}

IconProvider::IconProvider()
    : QQuickImageProvider(QQmlImageProviderBase::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading) {}

QImage IconProvider::requestImage(const QString& id, QSize* size, const QSize& requested) {
    const auto name = id.section(u'?', 0, 0);
    const int want = std::clamp(std::max(requested.width(), requested.height()), 16, 256);
    // Windows' own sizes look best, so pick the next one up
    const int source = want <= 32 ? 32 : want <= 48 ? 48 : want <= 64 ? 64 : want <= 128 ? 128 : 256;
    const auto key = u"%1@%2"_s.arg(name).arg(source);

    QImage image;
    {
        const QMutexLocker lock(&s_mutex);
        if (const auto stored = s_stored.constFind(name); stored != s_stored.cend())
            image = *stored;
        else if (const auto* const cached = s_cache.object(key))
            image = *cached;
    }
    if (image.isNull()) {
        if (name.startsWith(u"app-"))
            image = shellIcon(u"shell:AppsFolder\\"_s + unhex(name.sliced(4)), source);
        else if (name.startsWith(u"file-"))
            image = shellIcon(QDir::toNativeSeparators(unhex(name.sliced(5))), source);
        else if (const auto type = typeFor(name); !type.isEmpty())
            image = typeIcon(type, source);
        if (!image.isNull()) {
            const QMutexLocker lock(&s_mutex);
            s_cache.insert(key, new QImage(image), image.sizeInBytes() / 1024);
        }
    }
    if (size)
        *size = image.size();
    if (!image.isNull() && requested.isValid() && !requested.isEmpty() && image.size() != requested)
        image = image.scaled(requested, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}

} // namespace caelestia::win
