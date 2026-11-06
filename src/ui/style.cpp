#include "ui/style.hpp"

#include <algorithm>

namespace mf::ui {

Color shade(const Color& c, float v) {
    return {std::clamp(c.r + v, 0.0f, 1.0f), std::clamp(c.g + v, 0.0f, 1.0f), std::clamp(c.b + v, 0.0f, 1.0f), c.a};
}

Color withAlpha(const Color& c, float a) { return {c.r, c.g, c.b, c.a * a}; }

Color widgetInner(const Color& base, bool hovered, bool held) {
    if (held) return shade(base, 0.07f);
    if (hovered) return shade(base, 0.04f);
    return base;
}

Rect widgetBox(Context& ui, const Rect& r, const Color& inner, uint8_t corners, bool emboss) {
    Rect b = r.inset(ui.dp(1));
    if (b.empty()) return b;
    float radius = widgetRadius(ui);
    if (emboss) ui.painter.roundFill({b.x, b.y + ui.dp(1), b.w, b.h}, radius, ui.col(Slot::Emboss), corners);
    ui.painter.box(b, {shade(inner, 0.02f), shade(inner, -0.015f), ui.col(Slot::Border), std::max(1.0f, ui.dp(1) * 0.5f),
                       radius, corners});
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
    float h = size * 0.5f;
    if (open) ui.painter.triangle({c.x - size, c.y - h}, {c.x + size, c.y - h}, {c.x, c.y + h}, col);
    else ui.painter.triangle({c.x - h, c.y - size}, {c.x - h, c.y + size}, {c.x + h, c.y}, col);
}

}  // namespace mf::ui
