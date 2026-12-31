// A small BC3 (DXT5) block encoder with the two calls the shell uses from rgbcx.
// Colour endpoints come from the block's principal axis, then get one least-squares
// refinement. Good enough for cached wallpaper previews and thumbnails.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace rgbcx {

enum class bc1_approx_mode { cBC1Ideal };

inline void init(bc1_approx_mode = bc1_approx_mode::cBC1Ideal) {}

namespace detail {

using Vec = std::array<float, 3>;

inline uint16_t pack565(const Vec& c) {
    const auto q = [](float v, float max) {
        return static_cast<uint16_t>(std::clamp(v / 255.0f * max + 0.5f, 0.0f, max));
    };
    return static_cast<uint16_t>((q(c[0], 31) << 11) | (q(c[1], 63) << 5) | q(c[2], 31));
}

inline Vec unpack565(uint16_t c) {
    const int r = c >> 11;
    const int g = (c >> 5) & 63;
    const int b = c & 31;
    return { static_cast<float>((r << 3) | (r >> 2)), static_cast<float>((g << 2) | (g >> 4)),
        static_cast<float>((b << 3) | (b >> 2)) };
}

struct Colours {
    uint16_t a;
    uint16_t b;
    uint32_t selectors;
    float error;
};

inline Colours match(const uint8_t* px, uint16_t a, uint16_t b) {
    // BC3 always decodes four colours, but keep the order BC1 decoders expect
    if (a < b)
        std::swap(a, b);
    const Vec ca = unpack565(a);
    const Vec cb = unpack565(b);
    std::array<Vec, 4> palette{ ca, cb };
    for (size_t i = 0; i < 3; ++i) {
        palette[2][i] = (2 * ca[i] + cb[i]) / 3;
        palette[3][i] = (ca[i] + 2 * cb[i]) / 3;
    }
    Colours out{ a, b, 0, 0 };
    for (int p = 0; p < 16; ++p) {
        float best = std::numeric_limits<float>::max();
        uint32_t index = 0;
        for (uint32_t s = 0; s < 4; ++s) {
            float d = 0;
            for (size_t i = 0; i < 3; ++i) {
                const float diff = static_cast<float>(px[p * 4 + static_cast<int>(i)]) - palette[s][i];
                d += diff * diff;
            }
            if (d < best) {
                best = d;
                index = s;
            }
        }
        out.selectors |= index << (p * 2);
        out.error += best;
    }
    return out;
}

inline Colours refine(const uint8_t* px, const Colours& in) {
    constexpr float k_weight[4] = { 1.0f, 0.0f, 2.0f / 3.0f, 1.0f / 3.0f };
    float aa = 0, ab = 0, bb = 0;
    Vec ax{}, bx{};
    for (int p = 0; p < 16; ++p) {
        const float w = k_weight[(in.selectors >> (p * 2)) & 3];
        const float v = 1 - w;
        aa += w * w;
        ab += w * v;
        bb += v * v;
        for (size_t i = 0; i < 3; ++i) {
            const auto c = static_cast<float>(px[p * 4 + static_cast<int>(i)]);
            ax[i] += w * c;
            bx[i] += v * c;
        }
    }
    const float det = aa * bb - ab * ab;
    if (std::abs(det) < 1e-4f)
        return in;
    Vec a{}, b{};
    for (size_t i = 0; i < 3; ++i) {
        a[i] = (ax[i] * bb - bx[i] * ab) / det;
        b[i] = (bx[i] * aa - ax[i] * ab) / det;
    }
    const auto next = match(px, pack565(a), pack565(b));
    return next.error < in.error ? next : in;
}

inline void encodeColour(uint8_t* dst, const uint8_t* px) {
    Vec mean{};
    for (int p = 0; p < 16; ++p) {
        for (size_t i = 0; i < 3; ++i)
            mean[i] += static_cast<float>(px[p * 4 + static_cast<int>(i)]) / 16.0f;
    }
    float cov[6]{};
    for (int p = 0; p < 16; ++p) {
        const float r = static_cast<float>(px[p * 4]) - mean[0];
        const float g = static_cast<float>(px[p * 4 + 1]) - mean[1];
        const float b = static_cast<float>(px[p * 4 + 2]) - mean[2];
        cov[0] += r * r;
        cov[1] += r * g;
        cov[2] += r * b;
        cov[3] += g * g;
        cov[4] += g * b;
        cov[5] += b * b;
    }
    Vec axis{ 0.9f, 1.0f, 0.7f };
    for (int i = 0; i < 6; ++i) {
        const Vec next{ axis[0] * cov[0] + axis[1] * cov[1] + axis[2] * cov[2],
            axis[0] * cov[1] + axis[1] * cov[3] + axis[2] * cov[4],
            axis[0] * cov[2] + axis[1] * cov[4] + axis[2] * cov[5] };
        const float size = std::max({ std::abs(next[0]), std::abs(next[1]), std::abs(next[2]) });
        if (size < 1e-6f)
            break;
        axis = { next[0] / size, next[1] / size, next[2] / size };
    }
    const float length = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
    float low = 0;
    float high = 0;
    for (int p = 0; p < 16; ++p) {
        float t = 0;
        for (size_t i = 0; i < 3; ++i)
            t += (static_cast<float>(px[p * 4 + static_cast<int>(i)]) - mean[i]) * axis[i];
        t /= length;
        low = std::min(low, t);
        high = std::max(high, t);
    }
    Vec a{}, b{};
    for (size_t i = 0; i < 3; ++i) {
        a[i] = mean[i] + axis[i] * high;
        b[i] = mean[i] + axis[i] * low;
    }
    auto best = match(px, pack565(a), pack565(b));
    best = refine(px, refine(px, best));
    dst[0] = static_cast<uint8_t>(best.a);
    dst[1] = static_cast<uint8_t>(best.a >> 8);
    dst[2] = static_cast<uint8_t>(best.b);
    dst[3] = static_cast<uint8_t>(best.b >> 8);
    for (int i = 0; i < 4; ++i)
        dst[4 + i] = static_cast<uint8_t>(best.selectors >> (i * 8));
}

inline void encodeAlpha(uint8_t* dst, const uint8_t* px) {
    int low = 255;
    int high = 0;
    for (int p = 0; p < 16; ++p) {
        low = std::min<int>(low, px[p * 4 + 3]);
        high = std::max<int>(high, px[p * 4 + 3]);
    }
    dst[0] = static_cast<uint8_t>(high);
    dst[1] = static_cast<uint8_t>(low);
    uint64_t bits = 0;
    if (high > low) {
        for (int p = 0; p < 16; ++p) {
            // 0 is the high end, 1 the low end, 2..7 step down between them
            const int step = ((high - px[p * 4 + 3]) * 14 + (high - low)) / (2 * (high - low));
            const auto index = static_cast<uint64_t>(step == 0 ? 0 : step == 7 ? 1 : step + 1);
            bits |= index << (p * 3);
        }
    }
    for (int i = 0; i < 6; ++i)
        dst[2 + i] = static_cast<uint8_t>(bits >> (i * 8));
}

} // namespace detail

/// pixels: 16 RGBA texels in row order. dst: 16 bytes.
inline void encode_bc3(uint32_t /*level*/, void* dst, const uint8_t* pixels) {
    auto* const out = static_cast<uint8_t*>(dst);
    detail::encodeAlpha(out, pixels);
    detail::encodeColour(out + 8, pixels);
}

} // namespace rgbcx
