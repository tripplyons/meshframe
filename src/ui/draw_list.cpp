#include "ui/draw_list.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace mf::ui {

namespace {

std::atomic<uint64_t> g_nextTexture{1};

}  // namespace

Texture::Texture() : id_(g_nextTexture++) {}

void Texture::update(const Image& img) {
    if (img.empty()) return;
    img_.w = img.w;
    img_.h = img.h;
    img_.px.assign(img.px.begin(), img.px.end());
    ++version_;
}

void DrawList::reset(int w, int h) {
    width = w;
    height = h;
    clear = {0, 0, 0, 1};
    shapes.clear();
    batches.clear();
}

void DrawList::add(const Shape& s, const Texture* image) {
    // Shapes without an image share a batch with any image batch; an image
    // shape starts a new batch when the texture changes.
    if (batches.empty() || (image && batches.back().image && batches.back().image != image)) {
        batches.push_back({image, uint32_t(shapes.size()), 0});
    } else if (image && !batches.back().image) {
        batches.back().image = image;
    }
    shapes.push_back(s);
    ++batches.back().count;
}

void DrawList::insert(size_t at, const Shape& s) {
    if (at >= shapes.size()) return add(s);
    size_t b = 0;
    while (b + 1 < batches.size() && batches[b + 1].first <= at) ++b;
    ++batches[b].count;
    for (size_t k = b + 1; k < batches.size(); ++k) ++batches[k].first;
    shapes.insert(shapes.begin() + ptrdiff_t(at), s);
}

// ---- coverage ----------------------------------------------------------------------
//
// Everything below mirrors the fragment shader in gpu_renderer.cpp.

namespace {

struct V2 {
    float x, y;
};
V2 operator-(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
V2 operator*(V2 a, float s) { return {a.x * s, a.y * s}; }
float dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
float len(V2 a) { return std::sqrt(dot(a, a)); }
float cross(V2 a, V2 b) { return a.x * b.y - a.y * b.x; }
float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

// Signed distance to a rounded rect; y grows downward.
float sdRoundBox(V2 p, const Shape& s, float x0, float y0, float x1, float y1) {
    V2 c{(x0 + x1) * 0.5f, (y0 + y1) * 0.5f};
    V2 b{(x1 - x0) * 0.5f, (y1 - y0) * 0.5f};
    V2 q = p - c;
    float r = q.x > 0 ? (q.y > 0 ? s.rBR : s.rTR) : (q.y > 0 ? s.rBL : s.rTL);
    r = std::min(r, std::min(b.x, b.y));
    V2 a{std::abs(q.x) - b.x + r, std::abs(q.y) - b.y + r};
    V2 m{std::max(a.x, 0.0f), std::max(a.y, 0.0f)};
    return len(m) + std::min(std::max(a.x, a.y), 0.0f) - r;
}
float sdRoundBox(V2 p, const Shape& s) { return sdRoundBox(p, s, s.x0, s.y0, s.x1, s.y1); }

float sdSegment(V2 p, V2 a, V2 b, float hw, bool round) {
    V2 ab = b - a;
    float l = len(ab);
    if (l < 1e-5f) return len(p - a) - hw;
    V2 dir = ab * (1 / l);
    V2 ap = p - a;
    if (round) {
        float t = std::clamp(dot(ap, dir), 0.0f, l);
        return len(ap - dir * t) - hw;
    }
    float along = dot(ap, dir);
    float dx = std::max(-along, along - l);
    float dy = std::abs(cross(dir, ap)) - hw;
    V2 m{std::max(dx, 0.0f), std::max(dy, 0.0f)};
    return len(m) + std::min(std::max(dx, dy), 0.0f);
}

float sdTriangle(V2 p, V2 p0, V2 p1, V2 p2) {
    V2 e0 = p1 - p0, e1 = p2 - p1, e2 = p0 - p2;
    V2 v0 = p - p0, v1 = p - p1, v2 = p - p2;
    V2 pq0 = v0 - e0 * clamp01(dot(v0, e0) / dot(e0, e0));
    V2 pq1 = v1 - e1 * clamp01(dot(v1, e1) / dot(e1, e1));
    V2 pq2 = v2 - e2 * clamp01(dot(v2, e2) / dot(e2, e2));
    float s = e0.x * e2.y - e0.y * e2.x > 0 ? 1.0f : -1.0f;
    float dx = std::min({dot(pq0, pq0), dot(pq1, pq1), dot(pq2, pq2)});
    float dy = std::min({s * (v0.x * e0.y - v0.y * e0.x), s * (v1.x * e1.y - v1.y * e1.x), s * (v2.x * e2.y - v2.y * e2.x)});
    return -std::sqrt(dx) * (dy > 0 ? 1.0f : -1.0f) * (dy == 0 ? 0.0f : 1.0f);
}

float sdDiamond(V2 p, const Shape& s) {
    float hx = (s.x1 - s.x0) * 0.5f, hy = (s.y1 - s.y0) * 0.5f;
    if (hx <= 0 || hy <= 0) return 1e9f;
    V2 q{std::abs(p.x - (s.x0 + s.x1) * 0.5f), std::abs(p.y - (s.y0 + s.y1) * 0.5f)};
    return (q.x / hx + q.y / hy - 1) * (hx * hy / std::sqrt(hx * hx + hy * hy));
}

float coverage(float d) { return clamp01(0.5f - d); }

struct Px {
    float r, g, b, a;  // premultiplied
};

Px premul(const float* c, float cov) {
    float a = c[3] * cov;
    return {c[0] * a, c[1] * a, c[2] * a, a};
}

Px sampleImage(const Image& img, float u, float v) {
    float x = u * img.w - 0.5f, y = v * img.h - 0.5f;
    int ix = int(std::floor(x)), iy = int(std::floor(y));
    float fx = x - ix, fy = y - iy;
    auto at = [&](int px, int py) {
        px = std::clamp(px, 0, img.w - 1);
        py = std::clamp(py, 0, img.h - 1);
        const uint8_t* p = &img.px[(size_t(py) * img.w + px) * 4];
        return Px{p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f, p[3] / 255.0f};
    };
    Px a = at(ix, iy), b = at(ix + 1, iy), c = at(ix, iy + 1), d = at(ix + 1, iy + 1);
    auto mix = [](Px p, Px q, float t) {
        return Px{p.r + (q.r - p.r) * t, p.g + (q.g - p.g) * t, p.b + (q.b - p.b) * t, p.a + (q.a - p.a) * t};
    };
    return mix(mix(a, b, fx), mix(c, d, fx), fy);
}

// The premultiplied color a shape puts on the pixel whose center is p.
Px shade(const Shape& s, V2 p, const Atlas* atlas, const Texture* image) {
    switch (ShapeKind(uint32_t(s.kind))) {
    case ShapeKind::Box: {
        float d = sdRoundBox(p, s);
        float outer = coverage(d);
        if (outer <= 0) return {};
        float inner = s.strokeWidth > 0 ? coverage(d + s.strokeWidth) : outer;
        float t = s.y1 > s.y0 ? clamp01((p.y - s.y0) / (s.y1 - s.y0)) : 0;
        float f[4];
        for (int i = 0; i < 4; ++i) f[i] = s.fill0[i] + (s.fill1[i] - s.fill0[i]) * t;
        Px a = premul(f, inner), b = premul(s.stroke, outer - inner);
        return {a.r + b.r, a.g + b.g, a.b + b.b, a.a + b.a};
    }
    case ShapeKind::Shadow: {
        float d = sdRoundBox(p, s);
        float t = s.soft > 0 ? clamp01(d / s.soft) : (d > 0 ? 1.0f : 0.0f);
        float k = (1 - t) * (1 - t);
        return premul(s.fill0, k);
    }
    case ShapeKind::Line:
        return premul(s.fill0, coverage(sdSegment(p, {s.u0, s.v0}, {s.u1, s.v1}, s.width * 0.5f, s.round > 0)));
    case ShapeKind::Triangle:
        return premul(s.fill0, coverage(sdTriangle(p, {s.u0, s.v0}, {s.u1, s.v1}, {s.p2x, s.p2y})));
    case ShapeKind::Diamond: return premul(s.fill0, coverage(sdDiamond(p, s)));
    case ShapeKind::Glyph: {
        if (!atlas || p.x < s.x0 || p.y < s.y0 || p.x >= s.x1 || p.y >= s.y1) return {};
        float u = s.u0 + (p.x - s.x0) / (s.x1 - s.x0) * (s.u1 - s.u0);
        float v = s.v0 + (p.y - s.y0) / (s.y1 - s.y0) * (s.v1 - s.v0);
        int ax = std::clamp(int(u * atlas->size), 0, atlas->size - 1);
        int ay = std::clamp(int(v * atlas->size), 0, atlas->size - 1);
        return premul(s.fill0, atlas->alpha[size_t(ay) * atlas->size + ax] / 255.0f);
    }
    case ShapeKind::Image: {
        if (!image || !image->valid() || p.x < s.x0 || p.y < s.y0 || p.x >= s.x1 || p.y >= s.y1) return {};
        float u = s.u0 + (p.x - s.x0) / (s.x1 - s.x0) * (s.u1 - s.u0);
        float v = s.v0 + (p.y - s.y0) / (s.y1 - s.y0) * (s.v1 - s.v0);
        Px c = sampleImage(image->image(), u, v);
        float k = s.fill0[3];
        return {c.r * k, c.g * k, c.b * k, c.a * k};
    }
    case ShapeKind::Corner:
        if (p.x < s.x0 || p.y < s.y0 || p.x >= s.x1 || p.y >= s.y1) return {};
        return premul(s.fill0, 1 - coverage(sdRoundBox(p, s, s.u0, s.v0, s.u1, s.v1)));
    }
    return {};
}

// How far past its rect a shape can draw.
float shapeMargin(const Shape& s) { return 1 + (ShapeKind(uint32_t(s.kind)) == ShapeKind::Shadow ? s.soft : 0); }

}  // namespace

void rasterize(const DrawList& list, Image& out) {
    out.resize(list.width, list.height);
    if (out.empty()) return;
    auto to8 = [](float v) { return uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); };
    {
        const Color& c = list.clear;
        uint8_t px[4] = {to8(c.r * c.a), to8(c.g * c.a), to8(c.b * c.a), to8(c.a)};
        for (size_t i = 0; i < out.px.size(); i += 4) std::copy(px, px + 4, &out.px[i]);
    }
    for (const Batch& b : list.batches) {
        for (uint32_t i = b.first; i < b.first + b.count; ++i) {
            const Shape& s = list.shapes[i];
            float m = shapeMargin(s);
            float bx0 = std::max({s.x0 - m, s.cx0, 0.0f}), by0 = std::max({s.y0 - m, s.cy0, 0.0f});
            float bx1 = std::min({s.x1 + m, s.cx1, float(list.width)}), by1 = std::min({s.y1 + m, s.cy1, float(list.height)});
            int x0 = int(std::floor(bx0)), y0 = int(std::floor(by0));
            int x1 = int(std::ceil(bx1)), y1 = int(std::ceil(by1));
            for (int y = y0; y < y1; ++y) {
                float py = y + 0.5f;
                if (py < s.cy0 || py >= s.cy1) continue;
                for (int x = x0; x < x1; ++x) {
                    float px = x + 0.5f;
                    if (px < s.cx0 || px >= s.cx1) continue;
                    Px c = shade(s, {px, py}, list.atlas, b.image);
                    if (c.a <= 0) continue;
                    uint8_t* d = &out.px[(size_t(y) * out.w + x) * 4];
                    float k = 1 - c.a;
                    d[0] = to8(c.r + d[0] / 255.0f * k);
                    d[1] = to8(c.g + d[1] / 255.0f * k);
                    d[2] = to8(c.b + d[2] / 255.0f * k);
                    d[3] = to8(c.a + d[3] / 255.0f * k);
                }
            }
        }
    }
}

}  // namespace mf::ui
