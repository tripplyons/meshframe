#include "ui/style.hpp"

#include <algorithm>
#include <cmath>

namespace mf::ui {

Color shade(const Color& c, float v) {
    return {std::clamp(c.r + v, 0.0f, 1.0f), std::clamp(c.g + v, 0.0f, 1.0f), std::clamp(c.b + v, 0.0f, 1.0f), c.a};
}

Color withAlpha(const Color& c, float a) { return {c.r, c.g, c.b, c.a * a}; }

Color hoverColor(const Color& c) {
    // RGB to HSL.
    float mx = std::max({c.r, c.g, c.b}), mn = std::min({c.r, c.g, c.b});
    float l = (mx + mn) / 2, d = mx - mn, h = 0, sat = 0;
    if (d > 0) {
        sat = d / (1 - std::abs(2 * l - 1));
        if (mx == c.r) h = std::fmod((c.g - c.b) / d + 6, 6.0f);
        else if (mx == c.g) h = (c.b - c.r) / d + 2;
        else h = (c.r - c.g) / d + 4;
    }
    // Blender's widget_active_color: saturation x1.15 and lightness x1.2.
    l = std::min(l * 1.2f, 1.0f);
    sat = std::min(sat * 1.15f, 1.0f);
    // HSL to RGB.
    float ch = (1 - std::abs(2 * l - 1)) * sat, x = ch * (1 - std::abs(std::fmod(h, 2.0f) - 1)), m = l - ch / 2;
    float rgb[3] = {0, 0, 0};
    int k = int(h) % 6;
    const int order[6][3] = {{0, 1, 2}, {1, 0, 2}, {2, 0, 1}, {2, 1, 0}, {1, 2, 0}, {0, 2, 1}};
    float vals[3] = {ch, x, 0};
    for (int i = 0; i < 3; ++i) rgb[i] = vals[order[k][i]];
    return {rgb[0] + m, rgb[1] + m, rgb[2] + m, c.a};
}

Color widgetInner(const Color& base, bool hovered, bool held) {
    if (held) return hoverColor(hoverColor(base));
    if (hovered) return hoverColor(base);
    return base;
}

Rect widgetBox(Context& ui, const Rect& r, const Color& inner, uint8_t corners, bool emboss) {
    // Rows are one widget unit tall and stacked widgets share their outline
    // gap, as in Blender, so only the sides are inset.
    Rect b = r.inset(ui.dp(1), 0);
    if (b.empty()) return b;
    float radius = widgetRadius(ui);
    // Blender's default theme draws widgets flat, with an outline and a faint emboss line.
    if (emboss) ui.painter.roundFill({b.x, b.y + ui.dp(1), b.w, b.h}, radius, ui.col(Slot::Emboss), corners);
    ui.painter.box(b, {inner, inner, ui.col(Slot::Border), std::max(1.0f, ui.dp(1)), radius, corners});
    return b;
}

void popupBox(Context& ui, const Rect& r) {
    float radius = popupRadius(ui);
    ui.painter.shadow({r.x, r.y + ui.dp(2), r.w, r.h}, radius, ui.dp(8), ui.col(Slot::Shadow));
    ui.painter.box(r, {ui.col(Slot::Menu), ui.col(Slot::Menu), shade(ui.col(Slot::Menu), 0.09f), std::max(1.0f, ui.dp(1) * 0.5f), radius});
}

void colorSwatch(Context& ui, const Rect& r, const Color& c) {
    Rect b = r.inset(ui.dp(1));
    float radius = widgetRadius(ui);
    ui.painter.roundFill(b, radius, {c.r, c.g, c.b, 1});
    ui.painter.roundOutline(b, radius, ui.col(Slot::Border), std::max(1.0f, ui.dp(0.5f)));
}

void checkMark(Context& ui, const Rect& r, const Color& c) {
    float s = std::min(r.w, r.h);
    float x = r.x + (r.w - s) / 2, y = r.y + (r.h - s) / 2;
    Vec pts[3] = {{x + s * 0.22f, y + s * 0.52f}, {x + s * 0.42f, y + s * 0.72f}, {x + s * 0.78f, y + s * 0.30f}};
    ui.painter.polyline(pts, c, std::max(1.5f, s * 0.14f));
}

void disclosure(Context& ui, Vec c, float size, bool open, const Color& col) {
    // A stroked chevron, as Blender 4 and BUI draw panel and menu arrows.
    float h = size * 0.5f, w = std::max(1.0f, ui.dp(1.25f));
    Vec down[3] = {{c.x - size, c.y - h}, {c.x, c.y + h}, {c.x + size, c.y - h}};
    Vec right[3] = {{c.x - h, c.y - size}, {c.x + h, c.y}, {c.x - h, c.y + size}};
    ui.painter.polyline(open ? down : right, col, w);
}

}  // namespace mf::ui
