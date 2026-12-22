#include "quickmenu.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <utility>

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
namespace {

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

constexpr const char *kPadA = "\xE2\x86\xA7", *kPadB = "\xE2\x86\xA6", *kPadLB = "\xE2\x86\x98", *kPadRB = "\xE2\x86\x99";
constexpr const char *kSonyCross = "\xE2\x87\xA3", *kSonyCircle = "\xE2\x87\xA2", *kSonyL1 = "\xE2\x86\xB0", *kSonyR1 = "\xE2\x86\xB1";

}  // namespace

// --- what is highlighted ---

void Menu::open() {
    open_ = true;
    quit_armed_ = capturing_ = pad_column_ = dragging_ = list_open_ = false;
    message_.clear();
    tab_ = selected_ = 0;
    scroll_ = 0;
    hits_.clear();
}

void Menu::set_tabs(std::vector<Tab> tabs) {
    tabs_ = std::move(tabs);
    if (tabs_.empty()) tabs_.push_back({});
    tab_ = std::clamp(tab_, 0, static_cast<int>(tabs_.size()) - 1);
    const std::vector<Row> &rows = tabs_[static_cast<std::size_t>(tab_)].rows;
    selected_ = std::min(selected_, static_cast<int>(rows.size()) - 1);
    if (selected_ >= 0 && rows[static_cast<std::size_t>(selected_)].kind == Row::Kind::heading) move(1);
}

const Row *Menu::row() const {
    if (selected_ < 0 || tabs_.empty()) return nullptr;
    const std::vector<Row> &rows = tabs_[static_cast<std::size_t>(tab_)].rows;
    return selected_ < static_cast<int>(rows.size()) ? &rows[static_cast<std::size_t>(selected_)] : nullptr;
}

float Menu::row_height(const Row &r) {
    switch (r.kind) {
    case Row::Kind::heading: return 46;
    case Row::Kind::button: return 58;
    case Row::Kind::binding: return 44;
    default: return 82;
    }
}

float Menu::row_top(int index) const {
    float y = kPadding;
    for (int i = 0; i < index; ++i) y += row_height(tabs_[static_cast<std::size_t>(tab_)].rows[static_cast<std::size_t>(i)]);
    return y;
}

void Menu::clamp_scroll() {
    const float total = row_top(static_cast<int>(tabs_[static_cast<std::size_t>(tab_)].rows.size())) + kPadding;
    scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, total - body_height_));
}

void Menu::keep_visible() {
    const Row *r = row();
    if (!r) {
        scroll_ = 0;
        return;
    }
    const float top = row_top(selected_), height = row_height(*r);
    const bool titled = selected_ > 0 && tabs_[static_cast<std::size_t>(tab_)].rows[static_cast<std::size_t>(selected_ - 1)].kind == Row::Kind::heading;
    scroll_ = std::min(scroll_, top - kPadding - (titled ? 46.0f : 0.0f));  // a heading comes into view with its first row
    scroll_ = std::max(scroll_, top + height + kPadding - body_height_);
    clamp_scroll();
}

void Menu::turn_tab(int step) {
    if (tabs_.empty()) return;
    list_open_ = false;
    const int n = static_cast<int>(tabs_.size());
    tab_ = (tab_ + step + n) % n;
    quit_armed_ = false;
    message_.clear();
    scroll_ = 0;
    selected_ = -1;
    move(1);
}

void Menu::move(int step) {
    if (tabs_.empty()) return;
    const std::vector<Row> &rows = tabs_[static_cast<std::size_t>(tab_)].rows;
    const int n = static_cast<int>(rows.size());
    if (list_open_ && row()) {
        const int items = std::max(1, static_cast<int>(row()->options.size()));
        list_at_ = (list_at_ + step + items) % items;
        return;
    }
    quit_armed_ = false;
    message_.clear();
    do {
        selected_ += step;
        if (selected_ < -1) selected_ = n - 1;
        if (selected_ >= n) selected_ = -1;
    } while (selected_ >= 0 && rows[static_cast<std::size_t>(selected_)].kind == Row::Kind::heading);
    header_ = 0;
    const Row *r = row();
    if (!r || r->pad_fixed || r->kind != Row::Kind::binding) pad_column_ = pad_column_ && r && r->kind == Row::Kind::binding && !r->pad_fixed;
    keep_visible();
}

Event Menu::side(int step) {
    const Row *r = row();
    if (!r) {
        header_ = step > 0 ? 1 : 0;
        quit_armed_ = false;
        return {};
    }
    if (r->kind == Row::Kind::binding) {
        pad_column_ = step > 0 && !r->pad_fixed;
        return {};
    }
    if (list_open_ || (r->kind != Row::Kind::choice && r->kind != Row::Kind::slider && r->kind != Row::Kind::dropdown)) return {};
    const int last = r->kind != Row::Kind::slider ? static_cast<int>(r->options.size()) - 1 : r->steps;
    const int now = r->chosen < 0 && step < 0 ? r->chosen : std::clamp(r->chosen + step, 0, last);
    if (now == r->chosen) return {};
    message_.clear();
    return {r->id, now, r->action, false};
}

Event Menu::choose() {
    const Row *r = row();
    if (!r) {
        if (header_ == 1) return {Id::close};
        if (quit_armed_) return {Id::quit};
        quit_armed_ = true;
        return {};
    }
    message_.clear();
    switch (r->kind) {
    case Row::Kind::button: return {r->id};
    case Row::Kind::choice: return {r->id, (r->chosen + 1) % std::max(1, static_cast<int>(r->options.size())), r->action, false};
    case Row::Kind::dropdown:
        list_open_ = !list_open_;
        if (!list_open_) return list_at_ == r->chosen ? Event{} : Event{r->id, list_at_};
        list_at_ = std::max(0, r->chosen);
        return {};
    case Row::Kind::binding:
        capturing_ = true;
        return {Id::capture, 0, r->action, pad_column_};
    default: return {};
    }
}

bool Menu::back() { return std::exchange(list_open_, false); }

// --- the pointer ---

const Menu::Hit *Menu::at(int x, int y) const {
    for (auto h = hits_.rbegin(); h != hits_.rend(); ++h)  // the small ones were put last
        if (static_cast<float>(x) >= h->x && static_cast<float>(x) < h->x + h->w && static_cast<float>(y) >= h->y && static_cast<float>(y) < h->y + h->h) return &*h;
    return nullptr;
}

int Menu::slider_value(const Hit &h, int x) const {
    const int steps = tabs_[static_cast<std::size_t>(tab_)].rows[static_cast<std::size_t>(h.index)].steps;
    return static_cast<int>(std::lround(std::clamp((static_cast<float>(x) - h.x) / h.w, 0.0f, 1.0f) * static_cast<float>(steps)));
}

bool Menu::hover(int x, int y) {
    const Hit *h = at(x, y);
    if (list_open_) return h && h->what == Hit::What::item && std::exchange(list_at_, h->option) != h->option;
    if (!h || h->what == Hit::What::tab) return false;
    const int was = selected_, header = header_;
    const bool column = pad_column_;
    if (h->what == Hit::What::quit || h->what == Hit::What::close) {
        selected_ = -1;
        header_ = h->what == Hit::What::close;
    } else {
        selected_ = h->index;
        if (h->what == Hit::What::key) pad_column_ = false;
        if (h->what == Hit::What::pad) pad_column_ = true;
    }
    const bool changed = was != selected_ || header != header_ || column != pad_column_;
    if (changed) quit_armed_ = false, message_.clear();
    return changed;
}

Event Menu::click(int x, int y) {
    const Hit *found = at(x, y);
    if (list_open_) {  // a click beside the list only closes it
        if (found && found->what == Hit::What::item) return list_at_ = found->option, choose();
        list_open_ = false;
        return {};
    }
    if (!found) return {};
    const Hit h = *found;
    hover(x, y);
    switch (h.what) {
    case Hit::What::tab: turn_tab(h.index - tab_); return {};
    case Hit::What::close: return {Id::close};
    case Hit::What::option: return {row()->id, h.option, row()->action, false};
    case Hit::What::slider:
        dragging_ = true;
        drag_row_ = h.index;
        return {row()->id, slider_value(h, x), 0, false};
    case Hit::What::row:  // beside the words: only the highlight, unless the row is a button
        return row()->kind == Row::Kind::button ? choose() : Event{};
    default: return choose();
    }
}

Event Menu::drag(int x, int) {
    if (!dragging_) return {};
    for (const Hit &h : hits_) {
        if (h.what != Hit::What::slider || h.index != drag_row_) continue;
        const Row &r = tabs_[static_cast<std::size_t>(tab_)].rows[static_cast<std::size_t>(h.index)];
        const int now = slider_value(h, x);
        return now == r.chosen ? Event{} : Event{r.id, now, 0, false};
    }
    return {};
}

void Menu::wheel(int step) {
    if (list_open_) return move(-step);
    scroll_ -= static_cast<float>(step) * 60;
    clamp_scroll();
}

// --- the picture ---

void Menu::draw(int window_width, int window_height, Picture &out) {
    out.x = out.y = 0;
    out.width = std::max(window_width, 1);
    out.height = std::max(window_height, 1);
    out.rgba.assign(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height), kShade.r | kShade.g << 8 | kShade.b << 16 | static_cast<std::uint32_t>(kShade.a) << 24);
    hits_.clear();
    if (tabs_.empty()) return;
    const float u = std::max(0.4f, std::min(static_cast<float>(out.height) / 720.0f, static_cast<float>(out.width) / 1080.0f));
    const float ww = static_cast<float>(out.width) / u, wh = static_cast<float>(out.height) / u;
    Canvas c(out, u);
    const auto hit = [&](Hit::What what, int index, int option, float x, float y, float w, float h) { hits_.push_back({what, index, option, x * u, y * u, w * u, h * u}); };

    const float pw = std::min(ww * 0.88f, 1340.0f), ph = wh * 0.86f, x0 = (ww - pw) / 2, y0 = wh * 0.06f;
    c.box(x0, y0, pw, ph, kPanel, 16);

    // the tabs
    float x = x0 + 14;
    const float mid = y0 + kHeader / 2;
    for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) {
        const std::string &name = tabs_[static_cast<std::size_t>(i)].name;
        const float w = c.width(name, 25, kRegular, 1) + 40;
        c.text(x + 20, mid, name, 25, i == tab_ ? kWhite : kDim, kRegular, 1);
        if (i == tab_) c.box(x, y0 + kHeader - 2, w, 2, kAccent);
        hit(Hit::What::tab, i, 0, x, y0, w, kHeader);
        x += w;
    }
    const bool on_close = selected_ < 0 && header_ == 1, on_quit = selected_ < 0 && header_ == 0;
    const float close_x = x0 + pw - 14 - 44;
    if (on_close) c.box(close_x, mid - 22, 44, 44, with_alpha(kAccent, 40), 22);
    c.centred(close_x, mid, 44, "\xC3\x97", 32, on_close ? kWhite : Color{196, 205, 222});
    hit(Hit::What::close, 0, 0, close_x, mid - 22, 44, 44);
    const std::string quit = quit_armed_ ? "Press again to quit" : "Quit Game";
    const float quit_w = c.width(quit, 17, kRegular, 1) + 36, quit_x = close_x - 14 - quit_w;
    if (on_quit) c.box(quit_x, mid - 20, quit_w, 40, Color{240, 120, 110, 40}, 10);
    c.frame(quit_x, mid - 20, quit_w, 40, on_quit ? Color{240, 138, 131} : Color{90, 47, 54}, 10, 2);
    c.centred(quit_x, mid, quit_w, quit, 17, on_quit ? kWhite : Color{240, 163, 157}, kRegular, 1);
    hit(Hit::What::quit, 0, 0, quit_x, mid - 20, quit_w, 40);
    c.box(x0, y0 + kHeader, pw, 1, kLine);

    // the rows
    const float body_y = y0 + kHeader + 1, rows_w = std::floor(pw * 0.6f);
    body_height_ = ph - kHeader - kFooter - 2;
    clamp_scroll();
    const std::vector<Row> &rows = tabs_[static_cast<std::size_t>(tab_)].rows;
    const float keys_x = x0 + rows_w * 0.47f, pads_x = x0 + rows_w * 0.76f;
    c.clip(x0, body_y, rows_w, body_height_);
    float y = body_y + kPadding - scroll_, list_x = 0, list_y = 0, list_w = 0;
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const Row &r = rows[static_cast<std::size_t>(i)];
        const float h = row_height(r), top = y;
        y += h;
        if (top + h <= body_y || top >= body_y + body_height_) continue;
        const float hit_y = std::max(top, body_y), hit_h = std::min(top + h, body_y + body_height_) - hit_y;
        const bool here = i == selected_;
        const float left = x0 + 29;
        if (r.kind == Row::Kind::heading) {
            const float line = top + h - 16;
            c.text(left, line, upper(r.label), 13, kFaint, kBold, 2);
            if (i + 1 < static_cast<int>(rows.size()) && rows[static_cast<std::size_t>(i) + 1].kind == Row::Kind::binding) {
                c.text(keys_x, line, "KEYBOARD, MOUSE", 13, kFaint, kBold, 1.5f);
                c.text(pads_x, line, "CONTROLLER", 13, kFaint, kBold, 1.5f);
            }
            continue;
        }
        if (here) {
            c.box(x0, top, rows_w, h, with_alpha(kAccent, 26));
            c.box(x0, top, 3, h, kAccent);
        }
        hit(Hit::What::row, i, 0, x0, hit_y, rows_w, hit_h);
        if (r.kind == Row::Kind::button) {
            c.text(left, top + h / 2, r.label, 21, here ? kWhite : kText, kBold, 0.6f);
            continue;
        }
        if (r.kind == Row::Kind::binding) {
            float at = left;
            if (!r.symbol.empty()) at = std::max(c.text(left, top + h / 2, r.symbol, 25, here ? kWhite : kSoft, kSymbols), left + 40);
            c.text(at, top + h / 2, r.label, 16, here ? kWhite : kText);
            const auto cell = [&](float cx, float cw, const std::vector<Chip> &chips, bool pad) {
                const bool cursor = here && pad_column_ == pad;
                if (cursor && capturing_) {
                    c.box(cx - 8, top + 4, cw, h - 8, with_alpha(kGold, 60), 8);
                    c.frame(cx - 8, top + 4, cw, h - 8, kGold, 8, 1.5f);
                    c.text(cx + 2, top + h / 2, pad ? "Press a button" : "Press a key", 14, kWhite, kBold);
                    return;
                }
                if (cursor && !(pad && r.pad_fixed)) c.frame(cx - 8, top + 4, cw, h - 8, kAccent, 8, 1.5f);
                float ex = cx;
                bool first = true;
                for (const Chip &chip : chips) {
                    const float w = chip.symbol ? c.width(chip.text, 24, kSymbols) + 6 : c.width(chip.text, 13.5f, kBold) + 14;
                    if (!first && ex + w > cx - 8 + cw - 4) {
                        c.text(ex, top + h / 2, "\xE2\x80\xA6", 15, kDim);
                        break;
                    }
                    if (chip.symbol) {
                        c.text(ex, top + h / 2, chip.text, 24, kSoft, kSymbols);
                    } else {
                        c.box(ex, top + h / 2 - 12, w, 24, Color{31, 39, 56}, 6);
                        c.centred(ex, top + h / 2, w, chip.text, 13.5f, kText, kBold);
                    }
                    ex += w + 5;
                    first = false;
                }
                if (chips.empty()) c.text(cx, top + h / 2, "\xE2\x80\x93", 16, kFaint);
            };
            const float keys_w = pads_x - keys_x - 8, pads_w = x0 + rows_w - pads_x;
            cell(keys_x, keys_w, r.keys, false);
            cell(pads_x, pads_w, r.pads, true);
            hit(Hit::What::key, i, 0, keys_x - 8, hit_y, keys_w, hit_h);
            if (!r.pad_fixed) hit(Hit::What::pad, i, 0, pads_x - 8, hit_y, pads_w, hit_h);
            continue;
        }
        const float title_y = top + 24, value_y = top + 56;
        const float after = c.text(left, title_y, r.label, 20, here ? kWhite : kText, kBold, 0.6f);
        if (!r.badge.empty()) {
            const float w = c.width(r.badge, 12, kBold) + 14;
            c.box(after + 12, title_y - 9, w, 19, kLine, 5);
            c.text(after + 19, title_y, r.badge, 12, Color{174, 184, 202}, kBold);
        }
        if (r.kind == Row::Kind::slider) {
            const float w = 300, part = static_cast<float>(r.chosen) / static_cast<float>(std::max(1, r.steps));
            c.box(left, value_y - 4, w, 8, kTrack, 4);
            c.box(left, value_y - 4, std::max(8.0f, w * part), 8, kAccent, 4);
            c.box(left + w * part - 8, value_y - 8, 16, 16, kWhite, 8);
            c.text(left + w + 24, value_y, r.value, 16, kWhite, kBold, 0.6f);
            hit(Hit::What::slider, i, 0, left, value_y - 16, w, 32);
            continue;
        }
        if (r.kind == Row::Kind::dropdown) {
            const float w = 340, box_h = 36, box_y = value_y - 18;
            const bool open = here && list_open_;
            c.box(left, box_y, w, box_h, Color{31, 39, 56}, 8);
            c.frame(left, box_y, w, box_h, here ? kAccent : Color{58, 68, 92}, 8, 1.5f);
            const std::string word = r.chosen >= 0 && r.chosen < static_cast<int>(r.options.size()) ? r.options[static_cast<std::size_t>(r.chosen)] : "";
            c.text(left + 14, value_y, word, 16, kWhite, kBold, 0.4f);
            c.arrow(left + w - 26, value_y, 12, open, here ? kAccent : kDim);
            hit(Hit::What::box, i, 0, left, box_y, w, box_h);
            if (open) list_y = box_y + box_h + 4, list_x = left, list_w = w;
            continue;
        }
        // the choices: smaller when they would not fit in one line
        float size = 15.5f, gap = 30, total = 0;
        for (;; size -= 0.75f, gap -= 3) {
            total = 0;
            for (const std::string &o : r.options) total += c.width(upper(o), size, kBold, 1.7f) + gap;
            if (total - gap <= rows_w - 46 || size < 10) break;
        }
        float ox = left + 2;
        for (int k = 0; k < static_cast<int>(r.options.size()); ++k) {
            const std::string word = upper(r.options[static_cast<std::size_t>(k)]);
            const float w = c.width(word, size, kBold, 1.7f);
            const bool on = k == r.chosen;
            c.text(ox, value_y - 2, word, size, on ? kWhite : kDim, kBold, 1.7f);
            if (on) c.box(ox - 2, value_y + 13, w + 4, 2, here ? kAccent : kWhite);
            hit(Hit::What::option, i, k, ox - gap / 2, value_y - 18, w + gap, 36);
            ox += w + gap;
        }
    }
    const float total = y - (body_y - scroll_) + kPadding;
    if (total > body_height_ + 1) {
        const float bar = std::max(30.0f, body_height_ * body_height_ / total), way = body_height_ - bar;
        c.box(x0 + rows_w - 5, body_y + way * scroll_ / (total - body_height_), 3, bar, with_alpha(kDim, 110), 1.5f);
    }
    c.no_clip();
    if (list_open_ && list_w > 0) {
        const std::vector<std::string> &options = row()->options;
        const float item = 34, h = item * static_cast<float>(options.size()) + 12;
        const float ly = std::max(body_y + 6, std::min(list_y, body_y + body_height_ - h - 8));
        c.box(list_x, ly, list_w, h, Color{20, 26, 40, 252}, 10);
        c.frame(list_x, ly, list_w, h, Color{58, 68, 92}, 10, 1.5f);
        for (int k = 0; k < static_cast<int>(options.size()); ++k) {
            const float iy = ly + 6 + item * static_cast<float>(k);
            if (k == list_at_) c.box(list_x + 6, iy, list_w - 12, item, with_alpha(kAccent, 60), 6);
            c.text(list_x + 16, iy + item / 2, options[static_cast<std::size_t>(k)], 16, k == list_at_ || k == row()->chosen ? kWhite : kSoft, k == row()->chosen ? kBold : kRegular, 0.4f);
            if (k == row()->chosen) c.box(list_x + list_w - 26, iy + item / 2 - 4, 8, 8, kAccent, 4);
            hit(Hit::What::item, selected_, k, list_x, iy, list_w, item);
        }
    }

    // the right side: about the highlighted row
    c.box(x0 + rows_w, body_y, 1, body_height_, kLine);
    const float dx = x0 + rows_w + 34, dw = pw - rows_w - 62;
    float dy = body_y + 20;
    const Row *r = row();
    const std::string title = r ? r->label : header_ == 1 ? "Back to the game" : "Quit Game";
    c.text(dx, dy + 13, title, 21, kWhite, kBold, 0.8f);
    dy += 42;
    std::string text = r ? r->text : header_ == 1 ? "" : "Ends the game. The memory card is written first. Progress since the last save is lost, unless you make a quick save.";
    if (capturing_ && r) text = pad_column_ ? "Press the button of your controller that should be *" + r->label + "*.\n\nEsc leaves it as it is." : "Press the key or mouse button that should be *" + r->label + "*.\n\nEsc leaves it as it is.";
    if (!text.empty()) dy += c.paragraph(dx, dy, dw, text, 16.5f, kSoft, 25.5f) + 14;
    const std::string &note = !message_.empty() ? message_ : r ? r->note : message_;
    if (!note.empty()) c.paragraph(dx, dy, dw, note, 15, kNote, 22);

    // the bottom line
    const float fy = y0 + ph - kFooter;
    c.box(x0, fy, pw, 1, kLine);
    const float fm = fy + kFooter / 2;
    float fx = x0 + 28;
    const auto prompt = [&](std::initializer_list<const char *> buttons, const char *what) {
        for (const char *b : buttons) {
            if (device_ == Device::keyboard) {
                const float w = std::max(24.0f, c.width(b, 12.5f, kBold) + 14);
                c.frame(fx, fm - 12, w, 24, kFaint, 6, 1.3f);
                c.centred(fx, fm, w, b, 12.5f, kText, kBold);
                fx += w + 5;
            } else {
                fx = c.text(fx, fm, b, 26, kText, kSymbols) + 5;
            }
        }
        fx = c.text(fx + 4, fm, what, 16, kDim) + 26;
    };
    if (device_ == Device::keyboard) prompt({"Enter"}, "Select"), prompt({"Esc"}, "Close"), prompt({"Q", "E"}, "Tabs");
    else if (device_ == Device::playstation) prompt({kSonyCross}, "Select"), prompt({kSonyCircle}, "Close"), prompt({kSonyL1, kSonyR1}, "Tabs");
    else prompt({kPadA}, "Select"), prompt({kPadB}, "Close"), prompt({kPadLB, kPadRB}, "Tabs");
    const std::string mark = "WILD ARMS 3  RECOMPILED";
    c.text(x0 + pw - 28 - c.width(mark, 12, kBold, 2), fm, mark, 12, with_alpha(kGold, 190), kBold, 2);
}

void Menu::draw_note(int window_width, int window_height, const std::string &text, Picture &out) {
    const float u = std::max(0.4f, std::min(static_cast<float>(window_height) / 720.0f, static_cast<float>(window_width) / 1080.0f));
    out.rgba.clear();
    out.width = out.height = 1;
    Canvas measure(out, u);
    const float w = std::min(measure.width(text, 17, kBold, 0.6f) + 44, static_cast<float>(window_width) / u - 20), h = 46;
    out.width = static_cast<int>(w * u);
    out.height = static_cast<int>(h * u);
    out.x = (window_width - out.width) / 2;
    out.y = static_cast<int>(28 * u);
    out.rgba.assign(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height), 0);
    Canvas c(out, u);
    c.box(0, 0, w, h, kPanel, 12);
    c.centred(0, h / 2, w, text, 17, kWhite, kBold, 0.6f);
}

}  // namespace quickmenu
