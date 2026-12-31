#include "trayicon.hpp"

#include <algorithm>
#include <cmath>

#include <qdir.h>
#include <qfileinfo.h>
#include <qhash.h>
#include <qlist.h>

namespace qs::service::sni {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr int k_size = 64;
// Mean difference per channel, of 255. Allows for another way of scaling, not for a badge
constexpr double k_same = 5;

struct Candidate {
    QImage small;
    QImage large;
};

const wchar_t* wide(const QString& text) {
    return reinterpret_cast<const wchar_t*>(text.utf16());
}

QImage loadIcon(HMODULE module, const wchar_t* name, int size) {
    auto* const icon = static_cast<HICON>(
        LoadImageW(module, name, IMAGE_ICON, size, size, module ? LR_DEFAULTCOLOR : LR_LOADFROMFILE));
    if (!icon)
        return {};
    const auto image = QImage::fromHICON(icon).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    DestroyIcon(icon);
    return image;
}

/// All icons in the program and next to it
QList<Candidate> candidates(const QString& program, int size) {
    static QHash<QString, QList<Candidate>> s_cache;
    const auto key = program + u'|' + QString::number(size);
    if (const auto it = s_cache.constFind(key); it != s_cache.cend())
        return *it;

    QList<Candidate> found;
    const auto add = [&](HMODULE module, const wchar_t* name) {
        const auto small = loadIcon(module, name, size);
        if (!small.isNull())
            found << Candidate{ small, loadIcon(module, name, k_size) };
    };
    const auto path = QDir::toNativeSeparators(program);
    if (auto* const module = LoadLibraryExW(wide(path), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)) {
        struct Context {
            decltype(add)& add;
            int left = 60;
        } context{ add };
        EnumResourceNamesW(
            module, RT_GROUP_ICON,
            [](HMODULE module, LPCWSTR, LPWSTR name, LONG_PTR param) -> BOOL {
                auto& context = *reinterpret_cast<Context*>(param);
                context.add(module, name);
                return --context.left > 0;
            },
            reinterpret_cast<LONG_PTR>(&context));
        FreeLibrary(module);
    }
    const auto folder = QFileInfo(program).absolutePath();
    for (const auto* const sub : { u"", u"/resources", u"/resources/assets", u"/assets" }) {
        const auto files = QDir(folder + QString(sub)).entryInfoList({ u"*.ico"_s }, QDir::Files);
        for (const auto& file : files.first(std::min<qsizetype>(files.size(), 40)))
            add(nullptr, wide(QDir::toNativeSeparators(file.filePath())));
    }
    return s_cache.insert(key, found).value();
}

double difference(const QImage& a, const QImage& b) {
    if (a.size() != b.size())
        return 255;
    qint64 sum = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto* const left = a.constScanLine(y);
        const auto* const right = b.constScanLine(y);
        for (int x = 0; x < a.width() * 4; ++x)
            sum += std::abs(left[x] - right[x]);
    }
    return static_cast<double>(sum) / (a.width() * a.height() * 4.0);
}

/// Catmull-Rom, with the soft slope between two pixels made steeper. Stays within the values around it, so there
/// are no halos.
QImage enlarge(const QImage& from) {
    constexpr float k_steep = 1.8F;
    const int factor = std::max(1, k_size / std::max(from.width(), from.height()));
    QImage to(from.size() * factor, QImage::Format_ARGB32_Premultiplied);
    const auto at = [&](int x, int y, int channel) {
        if (x < 0 || y < 0 || x >= from.width() || y >= from.height())
            return 0.0F;
        return static_cast<float>(from.constScanLine(y)[x * 4 + channel]);
    };
    const auto cubic = [](float a, float b, float c, float d, float t) {
        return b + 0.5F * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
    };
    for (int y = 0; y < to.height(); ++y) {
        auto* const line = to.scanLine(y);
        const float v = (static_cast<float>(y) + 0.5F) / static_cast<float>(factor) - 0.5F;
        const int row = static_cast<int>(std::floor(v));
        for (int x = 0; x < to.width(); ++x) {
            const float u = (static_cast<float>(x) + 0.5F) / static_cast<float>(factor) - 0.5F;
            const int column = static_cast<int>(std::floor(u));
            int pixel[4];
            for (int channel = 0; channel < 4; ++channel) {
                float rows[4];
                for (int i = 0; i < 4; ++i) {
                    const int j = row - 1 + i;
                    rows[i] = cubic(at(column - 1, j, channel), at(column, j, channel), at(column + 1, j, channel),
                        at(column + 2, j, channel), u - static_cast<float>(column));
                }
                const float value = cubic(rows[0], rows[1], rows[2], rows[3], v - static_cast<float>(row));
                const auto [low, high] = std::minmax({ at(column, row, channel), at(column + 1, row, channel),
                    at(column, row + 1, channel), at(column + 1, row + 1, channel) });
                const float middle = (low + high) / 2;
                pixel[channel] = static_cast<int>(std::clamp(middle + (value - middle) * k_steep, low, high) + 0.5F);
            }
            for (int channel = 0; channel < 4; ++channel)
                line[x * 4 + channel] = static_cast<uchar>(std::min(pixel[channel], pixel[3]));
        }
    }
    return to;
}

} // namespace

QImage sharpTrayIcon(HICON icon, const QString& program) {
    const auto image = QImage::fromHICON(icon).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (image.isNull() || image.width() >= 40)
        return image;
    if (image.width() == image.height() && !program.isEmpty()) {
        double best = k_same;
        QImage large;
        for (const auto& candidate : candidates(program, image.width())) {
            const auto now = difference(image, candidate.small);
            if (now < best && !candidate.large.isNull()) {
                best = now;
                large = candidate.large;
            }
        }
        if (!large.isNull())
            return large;
    }
    return enlarge(image);
}

} // namespace qs::service::sni
