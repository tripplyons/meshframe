#pragma once

#include "ui/context.hpp"

#include <algorithm>
#include <cmath>

namespace mf::ui {

// Shared shapes of the Blender-style look. Widgets fill the rect they get
// minus a 1 dp gap on each side, so rows of widgets keep Blender's spacing.

// Corner radius of buttons and fields, and of popups.
inline float widgetRadius(const Context& ui) { return ui.dp(4); }
inline float popupRadius(const Context& ui) { return ui.dp(5); }
// Corner radius of the panes, and the gap between them where the background
// shows. The gap is wide enough that the rounded corners read as corners.
inline float areaRadius(const Context& ui) { return ui.dp(5); }
inline float areaGap(const Context& ui) { return std::max(2.0f, ui.dp(2)); }
// Blender's header and footer regions are 1.3 rows tall, with one row of
// widgets centered in them, clear of the pane's rounded corners.
inline float barHeight(const Context& ui) { return std::round(ui.rowHeight() * 1.3f); }
inline Rect barRow(const Context& ui, const Rect& bar) {
    float m = std::floor((bar.h - ui.rowHeight()) / 2);
    return {bar.x + ui.dp(4), bar.y + m, std::max(0.0f, bar.w - ui.dp(8)), std::min(bar.h, ui.rowHeight())};
}

// Adds v to each channel, clamped; a negative v darkens.
Color shade(const Color& c, float v);
Color withAlpha(const Color& c, float a);

// The box of a widget: the flat inner color, an outline, and Blender's faint
// emboss line under it. Returns the drawn rect.
Rect widgetBox(Context& ui, const Rect& r, const Color& inner, uint8_t corners = CornersAll, bool emboss = true);
// Blender's hover highlight of a color: HSL saturation x1.15, lightness x1.2.
Color hoverColor(const Color& c);
// The inner color of a widget in a state.
Color widgetInner(const Color& base, bool hovered, bool held);

// A popup's background: shadow, rounded fill, and outline.
void popupBox(Context& ui, const Rect& r);
// A rounded color swatch with an outline.
void colorSwatch(Context& ui, const Rect& r, const Color& c);
// A check mark centered in r.
void checkMark(Context& ui, const Rect& r, const Color& c);
// A right-pointing chevron, or a down-pointing one when open.
void disclosure(Context& ui, Vec center, float size, bool open, const Color& c);

}  // namespace mf::ui
