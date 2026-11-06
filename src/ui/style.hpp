#pragma once

#include "ui/context.hpp"

namespace mf::ui {

// Shared shapes of the Blender-style look. Widgets fill the rect they get
// minus a 1 dp gap on each side, so rows of widgets keep Blender's spacing.

// Corner radius of buttons and fields, and of popups.
inline float widgetRadius(const Context& ui) { return ui.dp(4); }
inline float popupRadius(const Context& ui) { return ui.dp(5); }
// Corner radius of the panes between the workspace gaps.
inline float areaRadius(const Context& ui) { return ui.dp(5); }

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
