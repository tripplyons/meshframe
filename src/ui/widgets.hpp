#pragma once

#include "core/timecode.hpp"
#include "ui/context.hpp"

#include <limits>
#include <span>
#include <string>
#include <string_view>

namespace mf::ui {

// The part of a label before "##", which only disambiguates ids.
std::string_view displayLabel(std::string_view label);

// `corners` picks the rounded corners, so buttons in a row can join.
bool button(Context& ui, const Rect& r, std::string_view label, bool selected = false, bool enabled = true,
            uint8_t corners = CornersAll);
// Segmented controls: buttons joined in a row with one outline and thin
// dividers. segmentCorners gives the rounded corners of button i of n, so only
// the outer ends round. Pass them to button() for a row of action buttons.
uint8_t segmentCorners(int i, int n);
// One choice of several as joined buttons, each as wide as its label plus an
// even share of the spare width. Returns true when the choice changed.
bool segmented(Context& ui, const Rect& r, std::string_view label, int& index, std::span<const std::string> options);
// The width segmented() needs to show every option in full.
float segmentedWidth(Context& ui, std::span<const std::string> options);
// A checkbox with a label. Returns true when toggled.
bool toggle(Context& ui, const Rect& r, std::string_view label, bool& value);
// Returns true when the choice changed.
bool dropdown(Context& ui, const Rect& r, std::string_view label, int& index, std::span<const std::string> options);

struct FieldResult {
    bool committed = false;  // Enter, Tab, or focus moved away with an edit
    bool canceled = false;   // Escape
    bool editing = false;    // has focus
};
FieldResult textField(Context& ui, const Rect& r, std::string_view label, std::string& value,
                      FontRole role = FontRole::Ui, std::string_view placeholder = {});

struct DragResult {
    bool began = false;      // first change of a drag
    bool changed = false;    // the value changed this frame
    bool ended = false;      // the drag that changed the value ended
    bool committed = false;  // a typed value was entered
    bool canceled = false;   // Escape restored the value from before the drag
};
struct NumberStyle {
    double step = 0.01;  // per pixel of drag
    double min = -std::numeric_limits<double>::infinity();
    double max = std::numeric_limits<double>::infinity();
    int decimals = 2;
    std::string_view unit;
    double snap = 0;  // Ctrl-drag increment; 0 picks ten drag steps
    bool bar = false;  // fills the field to show the value's place between min and max
};
// Blender's number field. Drag sideways to scrub: the pointer hides and never
// hits the screen edge, Shift moves a tenth as fast, Ctrl snaps, and Escape
// restores the value. Click to type a number or an expression such as 2*pi.
DragResult numberField(Context& ui, const Rect& r, std::string_view label, double& value, const NumberStyle& style = {});
DragResult slider(Context& ui, const Rect& r, std::string_view label, double& value, double min, double max, int decimals = 2);

// A list row. `hit` receives the full interaction for drags and double clicks.
bool selectable(Context& ui, const Rect& r, std::string_view label, bool selected, Hit* hit = nullptr,
                FontRole role = FontRole::Ui);

// Vertical scrolling: clips to view and returns the offset to subtract from content y.
float beginScroll(Context& ui, const Rect& view, std::string_view label, float contentHeight);
void endScroll(Context& ui);
// Scrolls so that [y, y + h) in content coordinates is visible.
void scrollTo(Context& ui, std::string_view label, float y, float h, float viewHeight);

// A collapsible panel, as in Blender's properties editor. beginPanel draws the
// header row in r; when the panel is open, draw the body below it, then call
// endPanel with the body's bottom edge so the body gets its background.
struct Panel {
    bool open = false;
    Rect header;
    size_t mark = 0;
};
Panel beginPanel(Context& ui, const Rect& r, std::string_view label, bool defaultOpen = true);
// The same, with the open state kept by the caller, so one state can serve
// panels under different ids.
Panel beginPanel(Context& ui, const Rect& r, std::string_view label, bool* open);
void endPanel(Context& ui, const Panel& p, float bottom);

// Popup menus. Open with ui.openPopup(id, position). Typing in an open menu
// filters its items by word starts, so "ad cl" finds "Add clip"; the arrow
// keys move the highlight and Enter picks it.
bool beginMenu(Context& ui, WidgetId id, float width = 0);
bool menuItem(Context& ui, std::string_view label, std::string_view shortcut = {}, bool enabled = true, bool checked = false);
void menuSeparator(Context& ui);
void endMenu(Context& ui);

// True when every word of query starts a word of label, in order, or when
// label contains query. Case-insensitive.
bool menuMatches(std::string_view label, std::string_view query);

// Formats a number with a fixed count of decimals, trimming trailing zeros.
std::string formatNumber(double v, int decimals);

}  // namespace mf::ui
