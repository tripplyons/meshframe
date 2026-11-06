#pragma once

#include "core/value.hpp"
#include "render/font.hpp"
#include "render/image.hpp"
#include "ui/draw_list.hpp"
#include "ui/geometry.hpp"

#include <memory>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace mf::ui {

enum class FontRole { Ui, Mono };
enum class Align { Left, Center, Right };

// Which corners of a box are rounded.
enum Corners : uint8_t {
    CornerTL = 1,
    CornerTR = 2,
    CornerBR = 4,
    CornerBL = 8,
    CornersTop = CornerTL | CornerTR,
    CornersBottom = CornerBL | CornerBR,
    CornersLeft = CornerTL | CornerBL,
    CornersRight = CornerTR | CornerBR,
    CornersAll = 15,
};

// The look of a rounded box.
struct BoxStyle {
    Color top;           // fill at the top edge
    Color bottom;        // fill at the bottom edge
    Color stroke{0, 0, 0, 0};
    float strokeWidth = 0;
    float radius = 0;
    uint8_t corners = CornersAll;
};

// Records UI primitives and text in physical pixels into a draw list, which a
// renderer then draws: the GPU renderer in the app, the CPU raster in tests
// and screenshots. Text comes from a glyph atlas filled on demand.
class Painter {
public:
    Painter();
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    void setFont(FontRole role, std::shared_ptr<Font> font, float px);
    float fontPx(FontRole role) const { return fonts_[int(role)].px; }

    // Starts a frame: clears the draw list and clipping, and resets the atlas if it filled up.
    void begin(int width, int height);
    int width() const { return list_.width; }
    int height() const { return list_.height; }
    const DrawList& drawList() const { return list_; }
    // The color the frame starts from.
    void setClearColor(const Color& c) { list_.clear = c; }
    // Rasterizes this frame's draw list on the CPU.
    Image rasterize() const;

    void fill(const Rect& r, const Color& c);
    // 1 px lines.
    void hline(float x0, float x1, float y, const Color& c);
    void vline(float x, float y0, float y1, const Color& c);
    void outline(const Rect& r, const Color& c);
    // An anti-aliased line with square ends.
    void line(Vec a, Vec b, const Color& c, float width = 1);
    // Joined segments with round ends.
    void polyline(std::span<const Vec> pts, const Color& c, float width = 1);
    void diamond(Vec center, float radius, const Color& c);
    void triangle(Vec a, Vec b, Vec c, const Color& col);
    void circle(Vec center, float radius, const Color& c);

    // A rounded box with a vertical gradient and an inner stroke.
    void box(const Rect& r, const BoxStyle& s);
    // The position of the next shape, and a box inserted there later, so it
    // draws under everything recorded since the mark.
    size_t mark() const { return list_.shapes.size(); }
    void boxAt(size_t mark, const Rect& r, const BoxStyle& s);
    void roundFill(const Rect& r, float radius, const Color& c, uint8_t corners = CornersAll);
    // A stroke only, inside r.
    void roundOutline(const Rect& r, float radius, const Color& c, float width = 1, uint8_t corners = CornersAll);
    // Fills the corners of r that lie outside its rounding, so content drawn
    // before shows with rounded corners over a background of color c.
    void cornerMask(const Rect& r, float radius, const Color& c, uint8_t corners = CornersAll);
    // A soft shadow around r that fades out over `soft` pixels.
    void shadow(const Rect& r, float radius, float soft, const Color& c);

    // Draws a single line of text with its line box's top at y. Returns the advance.
    float text(float x, float y, std::string_view s, const Color& c, FontRole role = FontRole::Ui);
    // Vertically centered in r, clipped with an ellipsis when too wide.
    void textIn(const Rect& r, std::string_view s, const Color& c, Align align = Align::Left, FontRole role = FontRole::Ui);
    float measure(std::string_view s, FontRole role = FontRole::Ui);
    float lineHeight(FontRole role = FontRole::Ui) const;
    // x offset of each byte boundary in s (size s.size() + 1), for caret placement.
    std::vector<float> caretStops(std::string_view s, FontRole role = FontRole::Ui);

    void image(const Texture& t, const Rect& dst);

    void pushClip(const Rect& r);
    void popClip();
    Rect clip() const { return clips_.empty() ? Rect{0, 0, float(list_.width), float(list_.height)} : clips_.back(); }

private:
    struct FontSlot {
        std::shared_ptr<Font> font;
        float px = 13;
        FontMetrics metrics;
    };
    struct AtlasGlyph {
        float u0, v0, u1, v1;
        int w, h, left, top;
        float advance;
    };
    const AtlasGlyph* glyph(FontRole role, uint32_t cp);
    Shape shape(ShapeKind kind, float x0, float y0, float x1, float y1, const Color& c) const;
    Shape boxShape(const Rect& r, const BoxStyle& s) const;

    DrawList list_;
    Atlas atlas_;
    int shelfX_ = 0, shelfY_ = 0, shelfH_ = 0;
    bool atlasFull_ = false;
    std::unordered_map<uint64_t, AtlasGlyph> glyphs_;
    FontSlot fonts_[2];
    std::vector<Rect> clips_;
};

}  // namespace mf::ui
