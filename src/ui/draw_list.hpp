#pragma once

#include "core/value.hpp"
#include "render/image.hpp"
#include "ui/geometry.hpp"

#include <cstdint>
#include <vector>

namespace mf::ui {

// What a shape instance draws. The GPU shader and the CPU raster both read
// this list, so their numbers must match.
enum class ShapeKind : uint32_t {
    Box = 0,       // rounded rect with a vertical gradient and an inner stroke
    Shadow = 1,    // rounded rect with a soft edge `soft` pixels wide
    Line = 2,      // segment from p0 to p1, `width` wide; round caps when `round`
    Triangle = 3,  // p0, p1, p2
    Diamond = 4,   // rect's inscribed diamond
    Glyph = 5,     // alpha from the glyph atlas at uv, tinted by fill0
    Image = 6,     // premultiplied texture at uv, times fill0's alpha
    Corner = 7,    // fill0 inside rect but outside the rounded box at uv (x0, y0, x1, y1)
};

// One instance: 32 floats, laid out as eight float4 vertex attributes.
struct Shape {
    float x0, y0, x1, y1;        // shape rect (Box, Shadow, Diamond, Glyph, Image), or the bounds
    float rTL, rTR, rBR, rBL;    // corner radii
    float fill0[4];              // straight-alpha RGBA at the top
    float fill1[4];              // straight-alpha RGBA at the bottom
    float stroke[4];             // straight-alpha RGBA of the inner stroke
    float strokeWidth, kind, soft, round;
    float cx0, cy0, cx1, cy1;    // clip rect; pixels whose center falls outside are skipped
    float u0, v0, u1, v1;        // uv, or p0 and p1 for lines and triangles
    float p2x, p2y, width, pad;  // triangle's third point; line width
};
static_assert(sizeof(Shape) == 36 * 4);

// A texture that mirrors an Image (premultiplied RGBA8). Renderers upload it
// when its version changes.
class Texture {
public:
    Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    void update(const Image& img);
    bool valid() const { return !img_.empty(); }
    int w() const { return img_.w; }
    int h() const { return img_.h; }
    uint64_t id() const { return id_; }
    uint64_t version() const { return version_; }
    const Image& image() const { return img_; }

private:
    uint64_t id_;
    uint64_t version_ = 0;
    Image img_;
};

// The glyph atlas: one alpha byte per pixel. Grows a version when glyphs are added.
struct Atlas {
    int size = 0;
    std::vector<uint8_t> alpha;
    uint64_t version = 0;
};

// A run of shapes that share one image texture.
struct Batch {
    const Texture* image = nullptr;
    uint32_t first = 0, count = 0;
};

// Everything one frame draws, in order.
struct DrawList {
    int width = 0, height = 0;
    Color clear;
    std::vector<Shape> shapes;
    std::vector<Batch> batches;
    const Atlas* atlas = nullptr;

    void reset(int w, int h);
    void add(const Shape& s, const Texture* image = nullptr);
    // Inserts a shape without an image before shape `at`, so it draws under
    // shapes added after that point.
    void insert(size_t at, const Shape& s);
};

// Rasterizes a draw list on the CPU into a premultiplied RGBA8 image, with the
// same coverage math as the GPU shader. Used by tests, screenshots, and as the
// fallback when no GPU device is available.
void rasterize(const DrawList& list, Image& out);

}  // namespace mf::ui
