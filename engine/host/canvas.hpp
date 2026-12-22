#pragma once

// Drawing on the CPU for the PC options (quickmenu.cpp) and the setup screen (launcher/setup_window.cpp): boxes, text in the menu's fonts.

#include "quickmenu.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_truetype.h"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

extern "C" {
extern const unsigned char ps2_font_regular[], ps2_font_bold[], ps2_font_symbols[];
}

namespace quickmenu {
namespace {  // a copy per file that draws

// Sizes are in dp: 1 dp is one pixel in a window 720 pixels high.
constexpr float kHeader = 66, kFooter = 60, kPadding = 14;

struct Color {
    std::uint8_t r, g, b, a = 255;
};
constexpr Color kPanel{8, 12, 22, 228}, kShade{3, 6, 12, 60}, kLine{34, 43, 61}, kWhite{255, 255, 255}, kText{223, 229, 239}, kSoft{179, 189, 207},
    kDim{143, 155, 178}, kFaint{93, 104, 128}, kAccent{79, 179, 255}, kNote{143, 208, 255}, kTrack{40, 48, 68}, kGold{240, 165, 40};

Color with_alpha(Color c, int a) {
    c.a = static_cast<std::uint8_t>(a);
    return c;
}

enum Face { kRegular, kBold, kSymbols, kFaces };

const stbtt_fontinfo &font(Face f) {
    static const std::vector<stbtt_fontinfo> fonts = [] {
        std::vector<stbtt_fontinfo> v(kFaces);
        const unsigned char *data[kFaces] = {ps2_font_regular, ps2_font_bold, ps2_font_symbols};
        for (int i = 0; i < kFaces; ++i) stbtt_InitFont(&v[static_cast<std::size_t>(i)], data[i], 0);
        return v;
    }();
    return fonts[f];
}

struct Glyph {
    int x = 0, y = 0, w = 0, h = 0;
    float advance = 0;
    std::vector<unsigned char> pixels;
};

const Glyph &glyph(Face face, int size, int code) {  // size in quarter pixels
    static std::map<std::tuple<int, int, int>, Glyph> cache;
    if (cache.size() > 4000) cache.clear();  // (a window dragged through many sizes)
    const auto [it, fresh] = cache.try_emplace({face, size, code});
    if (fresh) {
        const stbtt_fontinfo &f = font(face);
        const float scale = stbtt_ScaleForMappingEmToPixels(&f, static_cast<float>(size) / 4.0f);
        int advance = 0, bearing = 0;
        stbtt_GetCodepointHMetrics(&f, code, &advance, &bearing);
        Glyph &g = it->second;
        g.advance = static_cast<float>(advance) * scale;
        if (unsigned char *bits = stbtt_GetCodepointBitmap(&f, scale, scale, code, &g.w, &g.h, &g.x, &g.y)) {
            g.pixels.assign(bits, bits + g.w * g.h);
            stbtt_FreeBitmap(bits, nullptr);
        }
    }
    return it->second;
}

std::vector<int> codes(const std::string &s) {
    std::vector<int> out;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const int more = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
        int code = more == 0 ? c : c & (0x3F >> more);
        for (int k = 1; k <= more && i + static_cast<std::size_t>(k) < s.size(); ++k) code = code << 6 | (static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]) & 0x3F);
        out.push_back(code);
        i += static_cast<std::size_t>(more) + 1;
    }
    return out;
}

std::string upper(std::string s) {
    for (char &c : s)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    return s;
}

class Canvas {
public:
    Canvas(Picture &p, float unit) : p_(p), u_(unit) { no_clip(); }

    void clip(float x, float y, float w, float h) { cx0_ = px(x), cy0_ = px(y), cx1_ = px(x + w), cy1_ = px(y + h); }
    void no_clip() { cx0_ = cy0_ = 0, cx1_ = p_.width, cy1_ = p_.height; }

    void box(float x, float y, float w, float h, Color c, float radius = 0) { shape(x, y, w, h, radius, 0, c); }
    void frame(float x, float y, float w, float h, Color c, float radius, float thick) { shape(x, y, w, h, radius, thick, c); }

    float width(const std::string &s, float size, Face face = kRegular, float spacing = 0) const {
        const int q = quarter(size);
        float w = 0;
        for (int c : codes(s)) w += glyph(face, q, c).advance + spacing * u_;
        return s.empty() ? 0 : w / u_ - spacing;
    }

    // y is the middle of the line; returns where the text ends
    float text(float x, float y, const std::string &s, float size, Color c, Face face = kRegular, float spacing = 0) {
        const int q = quarter(size);
        float at = x * u_;
        const float base = std::round(y * u_ + size * u_ * 0.36f);
        for (int code : codes(s)) {
            const Glyph &g = glyph(face, q, code);
            const int gx = static_cast<int>(std::lround(at)) + g.x, gy = static_cast<int>(base) + g.y;
            for (int j = std::max(0, cy0_ - gy); j < g.h && gy + j < cy1_; ++j)
                for (int i = std::max(0, cx0_ - gx); i < g.w && gx + i < cx1_; ++i)
                    if (const unsigned char v = g.pixels[static_cast<std::size_t>(j * g.w + i)]) blend(gx + i, gy + j, c, v / 255.0f);
            at += g.advance + spacing * u_;
        }
        return at / u_;
    }
    float centred(float x, float y, float w, const std::string &s, float size, Color c, Face face = kRegular, float spacing = 0) {
        return text(x + (w - width(s, size, face, spacing)) / 2, y, s, size, c, face, spacing);
    }

    // a triangle that points down (or up), y is its middle
    void arrow(float x, float y, float w, bool up, Color c) {
        const int steps = std::max(3, px(w / 2));
        for (int i = 0; i < steps; ++i) {
            const int yy = px(y) - steps / 2 + (up ? steps - 1 - i : i);
            for (int xx = px(x) + i; xx < px(x) + 2 * steps - i; ++xx)
                if (xx >= cx0_ && xx < cx1_ && yy >= cy0_ && yy < cy1_) blend(xx, yy, c, 1);
        }
    }

    // words that go to the next line at `w`; *stars* make bold. Returns the height used.
    float paragraph(float x, float y, float w, const std::string &s, float size, Color c, float line) {
        float at = x, top = y;
        bool bold = false;
        std::string word;
        const auto put = [&] {
            if (word.empty()) return;
            std::string plain;
            for (char ch : word)
                if (ch != '*') plain += ch;
            if (at > x && at + width(plain, size, bold ? kBold : kRegular) > x + w) at = x, top += line;
            std::string part;
            for (char ch : word + '\0') {
                if (ch != '*' && ch != '\0') {
                    part += ch;
                    continue;
                }
                at = text(at, top + line / 2, part, size, bold ? kWhite : c, bold ? kBold : kRegular);
                part.clear();
                if (ch == '*') bold = !bold;
            }
            at += size * 0.28f;
            word.clear();
        };
        for (char ch : s) {
            if (ch == ' ') put();
            else if (ch == '\n') put(), at = x, top += line;
            else word += ch;
        }
        put();
        return top + line - y;
    }

private:
    int px(float v) const { return static_cast<int>(std::lround(v * u_)); }
    int quarter(float size) const { return std::max(8, static_cast<int>(std::lround(size * u_ * 4))); }

    static std::uint32_t over(std::uint32_t under, Color c, float cover) {
        const float sa = c.a / 255.0f * cover, da = static_cast<float>(under >> 24) / 255.0f, keep = da * (1 - sa), a = sa + keep;
        if (a <= 0) return 0;
        const auto mix = [&](int s, std::uint32_t d) { return static_cast<std::uint32_t>((static_cast<float>(s) * sa + static_cast<float>(d) * keep) / a + 0.5f); };
        return mix(c.r, under & 255) | mix(c.g, under >> 8 & 255) << 8 | mix(c.b, under >> 16 & 255) << 16 | static_cast<std::uint32_t>(a * 255 + 0.5f) << 24;
    }
    void blend(int x, int y, Color c, float cover) {
        std::uint32_t &d = p_.rgba[static_cast<std::size_t>(y) * static_cast<std::size_t>(p_.width) + static_cast<std::size_t>(x)];
        d = over(d, c, cover);
    }

    // a rectangle with round corners, filled (thick 0) or only its edge
    void shape(float x, float y, float w, float h, float radius, float thick, Color c) {
        const float x0 = std::round(x * u_), y0 = std::round(y * u_), x1 = std::max(x0 + 1, std::round((x + w) * u_)), y1 = std::max(y0 + 1, std::round((y + h) * u_));
        const float r = std::min({radius * u_, (x1 - x0) / 2, (y1 - y0) / 2}), t = thick > 0 ? std::max(1.0f, std::round(thick * u_)) : 0;
        const float mx = (x0 + x1) / 2, my = (y0 + y1) / 2, hx = (x1 - x0) / 2 - r, hy = (y1 - y0) / 2 - r;
        const int left = std::max(cx0_, static_cast<int>(x0)), right = std::min(cx1_, static_cast<int>(x1));
        const int inner0 = static_cast<int>(std::ceil(x0 + r + t)), inner1 = static_cast<int>(std::floor(x1 - r - t));
        std::uint32_t seen = 0, made = over(0, c, 1);  // most pixels of a box lie on one colour
        for (int j = std::max(cy0_, static_cast<int>(y0)); j < std::min(cy1_, static_cast<int>(y1)); ++j) {
            const float fy = static_cast<float>(j) + 0.5f;
            const bool band = fy < y0 + t || fy > y1 - t;  // the top or bottom edge itself
            std::uint32_t *line = &p_.rgba[static_cast<std::size_t>(j) * static_cast<std::size_t>(p_.width)];
            for (int i = left; i < right; ++i) {
                const bool middle = i >= inner0 && i < inner1;
                if (middle && t > 0 && !band) {
                    i = inner1 - 1;
                    continue;
                }
                if (middle || (r <= 0 && t <= 0)) {
                    if (line[i] != seen) seen = line[i], made = over(seen, c, 1);
                    line[i] = made;
                    continue;
                }
                const float qx = std::fabs(static_cast<float>(i) + 0.5f - mx) - hx, qy = std::fabs(fy - my) - hy;
                const float d = std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
                float cover = std::clamp(0.5f - d, 0.0f, 1.0f);
                if (t > 0) cover -= std::clamp(0.5f - (d + t), 0.0f, 1.0f);
                if (cover > 0) line[i] = over(line[i], c, cover);
            }
        }
    }

    Picture &p_;
    float u_;
    int cx0_ = 0, cy0_ = 0, cx1_ = 0, cy1_ = 0;
};


}  // namespace
}  // namespace quickmenu
