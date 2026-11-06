#include "ui/painter.hpp"

#include "ui/fonts.hpp"

#include <algorithm>
#include <cmath>

namespace mf::ui {

namespace {

constexpr int kAtlasSize = 2048;

void put(float* dst, const Color& c) {
    dst[0] = c.r;
    dst[1] = c.g;
    dst[2] = c.b;
    dst[3] = c.a;
}

}  // namespace

Painter::Painter() {
    atlas_.size = kAtlasSize;
    atlas_.alpha.assign(size_t(kAtlasSize) * kAtlasSize, 0);
    list_.atlas = &atlas_;
    setFont(FontRole::Ui, bundledSans(), 13);
    setFont(FontRole::Mono, bundledMono(), 13);
}

void Painter::setFont(FontRole role, std::shared_ptr<Font> font, float px) {
    auto& slot = fonts_[int(role)];
    if (slot.font == font && slot.px == px) return;
    slot.font = std::move(font);
    slot.px = px;
    slot.metrics = slot.font ? slot.font->metrics(px) : FontMetrics{};
    atlasFull_ = true;  // reset on the next begin(); old entries are keyed by the old font
}

void Painter::begin(int width, int height) {
    list_.reset(width, height);
    clips_.clear();
    if (atlasFull_) {
        glyphs_.clear();
        std::fill(atlas_.alpha.begin(), atlas_.alpha.end(), 0);
        ++atlas_.version;
        shelfX_ = shelfY_ = shelfH_ = 0;
        atlasFull_ = false;
    }
}

Image Painter::rasterize() const {
    Image out;
    mf::ui::rasterize(list_, out);
    return out;
}

Shape Painter::shape(ShapeKind kind, float x0, float y0, float x1, float y1, const Color& c) const {
    Shape s{};
    s.x0 = x0;
    s.y0 = y0;
    s.x1 = x1;
    s.y1 = y1;
    put(s.fill0, c);
    put(s.fill1, c);
    s.kind = float(uint32_t(kind));
    Rect cr = clip();
    s.cx0 = std::floor(cr.x);
    s.cy0 = std::floor(cr.y);
    s.cx1 = std::ceil(cr.r());
    s.cy1 = std::ceil(cr.b());
    return s;
}

void Painter::fill(const Rect& r, const Color& c) {
    if (r.empty() || c.a <= 0) return;
    list_.add(shape(ShapeKind::Box, r.x, r.y, r.r(), r.b(), c));
}

void Painter::hline(float x0, float x1, float y, const Color& c) { fill({x0, y, x1 - x0, 1}, c); }
void Painter::vline(float x, float y0, float y1, const Color& c) { fill({x, y0, 1, y1 - y0}, c); }

void Painter::outline(const Rect& r, const Color& c) {
    if (r.empty()) return;
    hline(r.x, r.r(), r.y, c);
    hline(r.x, r.r(), r.b() - 1, c);
    vline(r.x, r.y + 1, r.b() - 1, c);
    vline(r.r() - 1, r.y + 1, r.b() - 1, c);
}

void Painter::line(Vec a, Vec b, const Color& c, float width) {
    if (c.a <= 0) return;
    float m = width * 0.5f + 1;
    Shape s = shape(ShapeKind::Line, std::min(a.x, b.x) - m, std::min(a.y, b.y) - m, std::max(a.x, b.x) + m,
                    std::max(a.y, b.y) + m, c);
    s.u0 = a.x;
    s.v0 = a.y;
    s.u1 = b.x;
    s.v1 = b.y;
    s.width = width;
    list_.add(s);
}

void Painter::polyline(std::span<const Vec> pts, const Color& c, float width) {
    if (c.a <= 0) return;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        Vec a = pts[i], b = pts[i + 1];
        float m = width * 0.5f + 1;
        Shape s = shape(ShapeKind::Line, std::min(a.x, b.x) - m, std::min(a.y, b.y) - m, std::max(a.x, b.x) + m,
                        std::max(a.y, b.y) + m, c);
        s.u0 = a.x;
        s.v0 = a.y;
        s.u1 = b.x;
        s.v1 = b.y;
        s.width = width;
        s.round = 1;
        list_.add(s);
    }
}

void Painter::diamond(Vec c, float rad, const Color& col) {
    if (col.a <= 0) return;
    list_.add(shape(ShapeKind::Diamond, c.x - rad, c.y - rad, c.x + rad, c.y + rad, col));
}

void Painter::triangle(Vec a, Vec b, Vec c, const Color& col) {
    if (col.a <= 0) return;
    Shape s = shape(ShapeKind::Triangle, std::min({a.x, b.x, c.x}), std::min({a.y, b.y, c.y}), std::max({a.x, b.x, c.x}),
                    std::max({a.y, b.y, c.y}), col);
    s.u0 = a.x;
    s.v0 = a.y;
    s.u1 = b.x;
    s.v1 = b.y;
    s.p2x = c.x;
    s.p2y = c.y;
    list_.add(s);
}

void Painter::circle(Vec c, float rad, const Color& col) { roundFill({c.x - rad, c.y - rad, 2 * rad, 2 * rad}, rad, col); }

void Painter::box(const Rect& r, const BoxStyle& st) {
    if (!r.empty()) list_.add(boxShape(r, st));
}

void Painter::boxAt(size_t mark, const Rect& r, const BoxStyle& st) {
    if (!r.empty()) list_.insert(mark, boxShape(r, st));
}

Shape Painter::boxShape(const Rect& r, const BoxStyle& st) const {
    Shape s = shape(ShapeKind::Box, r.x, r.y, r.r(), r.b(), st.top);
    put(s.fill1, st.bottom);
    put(s.stroke, st.stroke);
    s.strokeWidth = st.stroke.a > 0 ? st.strokeWidth : 0;
    s.rTL = st.corners & CornerTL ? st.radius : 0;
    s.rTR = st.corners & CornerTR ? st.radius : 0;
    s.rBR = st.corners & CornerBR ? st.radius : 0;
    s.rBL = st.corners & CornerBL ? st.radius : 0;
    return s;
}

void Painter::roundFill(const Rect& r, float radius, const Color& c, uint8_t corners) {
    if (c.a <= 0) return;
    box(r, {c, c, {0, 0, 0, 0}, 0, radius, corners});
}

void Painter::roundOutline(const Rect& r, float radius, const Color& c, float width, uint8_t corners) {
    if (c.a <= 0) return;
    box(r, {{0, 0, 0, 0}, {0, 0, 0, 0}, c, width, radius, corners});
}

void Painter::cornerMask(const Rect& r, float radius, const Color& c, uint8_t corners) {
    radius = std::min({radius, r.w / 2, r.h / 2});
    if (r.empty() || radius <= 0 || c.a <= 0) return;
    float k = std::ceil(radius);
    struct {
        uint8_t bit;
        float x, y;
    } cs[4] = {{CornerTL, r.x, r.y}, {CornerTR, r.r() - k, r.y}, {CornerBR, r.r() - k, r.b() - k}, {CornerBL, r.x, r.b() - k}};
    for (const auto& q : cs) {
        if (!(corners & q.bit)) continue;
        Shape s = shape(ShapeKind::Corner, q.x, q.y, q.x + k, q.y + k, c);
        s.rTL = s.rTR = s.rBR = s.rBL = radius;
        s.u0 = r.x, s.v0 = r.y, s.u1 = r.r(), s.v1 = r.b();
        list_.add(s);
    }
}

void Painter::shadow(const Rect& r, float radius, float soft, const Color& c) {
    if (r.empty() || c.a <= 0) return;
    Shape s = shape(ShapeKind::Shadow, r.x, r.y, r.r(), r.b(), c);
    s.rTL = s.rTR = s.rBR = s.rBL = radius;
    s.soft = soft;
    list_.add(s);
}

const Painter::AtlasGlyph* Painter::glyph(FontRole role, uint32_t cp) {
    auto& slot = fonts_[int(role)];
    if (!slot.font) return nullptr;
    uint64_t key = (uint64_t(role) << 56) | (uint64_t(std::lround(slot.px * 4)) << 32) | cp;
    if (auto it = glyphs_.find(key); it != glyphs_.end()) return &it->second;
    if (atlasFull_) return nullptr;
    const Glyph& g = slot.font->glyph(cp, slot.px);
    AtlasGlyph a{0, 0, 0, 0, g.w, g.h, g.left, g.top, g.advance};
    if (g.w > 0 && g.h > 0) {
        const int size = atlas_.size;
        if (shelfX_ + g.w + 1 > size) {
            shelfX_ = 0;
            shelfY_ += shelfH_ + 1;
            shelfH_ = 0;
        }
        if (shelfY_ + g.h + 1 > size || g.w + 1 > size) {
            atlasFull_ = true;
            return nullptr;
        }
        for (int y = 0; y < g.h; ++y)
            std::copy_n(&g.alpha[size_t(y) * g.w], g.w, &atlas_.alpha[size_t(shelfY_ + y) * size + shelfX_]);
        ++atlas_.version;
        float s = 1.0f / size;
        a.u0 = shelfX_ * s;
        a.v0 = shelfY_ * s;
        a.u1 = (shelfX_ + g.w) * s;
        a.v1 = (shelfY_ + g.h) * s;
        shelfX_ += g.w + 1;
        shelfH_ = std::max(shelfH_, g.h);
    }
    return &glyphs_.emplace(key, a).first->second;
}

float Painter::text(float x, float y, std::string_view s, const Color& c, FontRole role) {
    const auto& slot = fonts_[int(role)];
    float baseline = std::round(y + slot.metrics.ascent);
    float pen = std::round(x);
    Rect cr = clip();
    for (size_t i = 0; i < s.size();) {
        uint32_t cp = nextCodepoint(s, i);
        if (cp == '\t') cp = ' ';
        const AtlasGlyph* g = glyph(role, cp);
        if (!g) continue;
        if (g->w > 0 && c.a > 0) {
            float x0 = std::round(pen) + g->left, y0 = baseline - g->top;
            float x1 = x0 + g->w, y1 = y0 + g->h;
            if (x1 > cr.x && x0 < cr.r() && y1 > cr.y && y0 < cr.b()) {
                Shape sh = shape(ShapeKind::Glyph, x0, y0, x1, y1, c);
                sh.u0 = g->u0;
                sh.v0 = g->v0;
                sh.u1 = g->u1;
                sh.v1 = g->v1;
                list_.add(sh);
            }
        }
        pen += g->advance;
    }
    return pen - std::round(x);
}

float Painter::measure(std::string_view s, FontRole role) {
    float w = 0;
    for (size_t i = 0; i < s.size();) {
        uint32_t cp = nextCodepoint(s, i);
        if (cp == '\t') cp = ' ';
        if (const AtlasGlyph* g = glyph(role, cp)) w += g->advance;
    }
    return w;
}

std::vector<float> Painter::caretStops(std::string_view s, FontRole role) {
    std::vector<float> stops(s.size() + 1, 0);
    float w = 0;
    for (size_t i = 0; i < s.size();) {
        size_t start = i;
        uint32_t cp = nextCodepoint(s, i);
        if (cp == '\t') cp = ' ';
        for (size_t k = start; k < i; ++k) stops[k] = w;
        if (const AtlasGlyph* g = glyph(role, cp)) w += g->advance;
    }
    stops[s.size()] = w;
    return stops;
}

float Painter::lineHeight(FontRole role) const { return std::ceil(fonts_[int(role)].metrics.lineHeight); }

void Painter::textIn(const Rect& r, std::string_view s, const Color& c, Align align, FontRole role) {
    float y = r.y + std::floor((r.h - lineHeight(role)) / 2);
    float w = measure(s, role);
    std::string clipped;
    if (w > r.w) {
        // Trim whole code points until the text plus an ellipsis fits.
        const std::string_view ell = "\xE2\x80\xA6";
        float ew = measure(ell, role);
        auto stops = caretStops(s, role);
        size_t n = s.size();
        while (n > 0 && stops[n] + ew > r.w) {
            --n;
            while (n > 0 && (uint8_t(s[n]) & 0xC0) == 0x80) --n;
        }
        clipped = std::string(s.substr(0, n)) + std::string(ell);
        s = clipped;
        w = stops[n] + ew;
        align = Align::Left;
    }
    float x = r.x;
    if (align == Align::Center) x = r.x + std::floor((r.w - w) / 2);
    else if (align == Align::Right) x = r.r() - w;
    pushClip(r);
    text(x, y, s, c, role);
    popClip();
}

void Painter::image(const Texture& t, const Rect& dst) {
    if (!t.valid() || dst.empty()) return;
    Shape s = shape(ShapeKind::Image, dst.x, dst.y, dst.r(), dst.b(), {1, 1, 1, 1});
    s.u0 = s.v0 = 0;
    s.u1 = s.v1 = 1;
    list_.add(s, &t);
}

void Painter::pushClip(const Rect& r) { clips_.push_back(clip().intersect(r)); }

void Painter::popClip() {
    if (!clips_.empty()) clips_.pop_back();
}

}  // namespace mf::ui
