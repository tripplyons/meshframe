#include "ui/widgets.hpp"

#include "ui/expr.hpp"
#include "ui/style.hpp"

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_stdinc.h>
#include <fmt/format.h>

#include <algorithm>
#include <cctype>
#include <cmath>

namespace mf::ui {

std::string_view displayLabel(std::string_view label) {
    size_t p = label.find("##");
    return p == std::string_view::npos ? label : label.substr(0, p);
}

std::string formatNumber(double v, int decimals) {
    if (!std::isfinite(v)) return v != v ? "nan" : (v > 0 ? "inf" : "-inf");
    std::string s = fmt::format("{:.{}f}", v, std::max(0, decimals));
    if (s.find('.') != std::string::npos) {
        while (s.back() == '0') s.pop_back();
        if (s.back() == '.') s.pop_back();
    }
    if (s == "-0") s = "0";
    return s;
}

bool button(Context& ui, const Rect& r, std::string_view label, bool selected, bool enabled, uint8_t corners) {
    WidgetId id = ui.id(label);
    Hit h;
    if (enabled) h = ui.interact(id, r);
    else ui.markItem(id, r);
    // Blender's regular button: gray, blue while pressed or selected.
    Color base = selected || h.held ? ui.col(Slot::Accent) : ui.col(Slot::Widget);
    if (!enabled) base = withAlpha(base, 0.5f);
    // Joined edges grow past widgetBox's side inset so that neighbors draw
    // their outlines on the same pixels: one thin divider, no gap.
    Rect box = r;
    float stroke = std::max(1.0f, ui.dp(1)), half = std::floor(stroke / 2);
    if (!(corners & CornersLeft)) {
        float grow = ui.dp(1) + stroke - half;
        box.x -= grow, box.w += grow;
    }
    if (!(corners & CornersRight)) box.w += ui.dp(1) + half;
    Rect b = widgetBox(ui, box, h.hovered && !h.held ? hoverColor(base) : base, corners);
    Color text = !enabled ? ui.col(Slot::TextFaint) : selected || h.held ? Color{1, 1, 1, 1} : ui.col(Slot::Text);
    ui.painter.textIn(b.inset(ui.dp(4), 0), displayLabel(label), text, Align::Center);
    return h.clicked;
}

uint8_t segmentCorners(int i, int n) {
    uint8_t c = 0;
    if (i == 0) c |= CornersLeft;
    if (i == n - 1) c |= CornersRight;
    return c;
}

namespace {
float segmentNeed(Context& ui, std::string_view option) { return ui.painter.measure(displayLabel(option)) + ui.dp(14); }
}  // namespace

float segmentedWidth(Context& ui, std::span<const std::string> options) {
    float total = 0;
    for (const auto& o : options) total += segmentNeed(ui, o);
    return total;
}

bool segmented(Context& ui, const Rect& r, std::string_view label, int& index, std::span<const std::string> options) {
    ui.pushId(label);
    int n = int(options.size());
    // Each segment gets its label's width, and the spare width is shared evenly.
    float spare = std::max(0.0f, r.w - segmentedWidth(ui, options)) / float(std::max(n, 1));
    float x = r.x, need = 0;
    bool changed = false;
    for (int i = 0; i < n; ++i) {
        need += segmentNeed(ui, options[i]) + spare;
        float x1 = i == n - 1 ? r.r() : std::round(r.x + need);
        Rect seg{x, r.y, x1 - x, r.h};
        x = x1;
        // The index goes in the label, not the id stack: one-letter labels
        // under pushed indexes can hash to the same id.
        if (button(ui, seg, fmt::format("{}##{}", displayLabel(options[i]), i), i == index, true, segmentCorners(i, n)) &&
            i != index) {
            index = i;
            changed = true;
        }
    }
    ui.popId();
    return changed;
}

bool toggle(Context& ui, const Rect& r, std::string_view label, bool& value) {
    WidgetId id = ui.id(label);
    Hit h = ui.interact(id, r);
    float box = std::min(ui.dp(15), r.h - ui.dp(4));
    Rect b{r.x + ui.dp(4), r.y + std::floor((r.h - box) / 2), box, box};
    Color inner = widgetInner(value ? ui.col(Slot::Accent) : ui.col(Slot::Widget), h.hovered, h.held);
    ui.painter.roundFill({b.x, b.y + ui.dp(1), b.w, b.h}, ui.dp(3), ui.col(Slot::Emboss));
    ui.painter.box(b, {inner, inner, ui.col(Slot::Border), std::max(1.0f, ui.dp(1)), ui.dp(3)});
    if (value) checkMark(ui, b.inset(ui.dp(1)), {1, 1, 1, 1});
    Rect t = r;
    cutLeft(t, box + ui.dp(10));
    ui.painter.textIn(t, displayLabel(label), h.hovered ? shade(ui.col(Slot::Text), 0.1f) : ui.col(Slot::Text));
    if (h.clicked) {
        value = !value;
        return true;
    }
    return false;
}

// ---- menus ------------------------------------------------------------------------

namespace {

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = char(std::tolower(uint8_t(c)));
    return out;
}

std::vector<std::string_view> words(std::string_view s) {
    std::vector<std::string_view> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && !std::isalnum(uint8_t(s[i])) && !(uint8_t(s[i]) & 0x80)) ++i;
        size_t start = i;
        while (i < s.size() && (std::isalnum(uint8_t(s[i])) || (uint8_t(s[i]) & 0x80))) ++i;
        if (i > start) out.push_back(s.substr(start, i - start));
    }
    return out;
}

struct MenuState {
    WidgetId id = 0;
    Rect area;
    float y = 0;
    size_t mark = 0;
    int count = 0;     // items laid out
    int matches = 0;   // items that pass the filter
    int activate = -1; // match index Enter picked
};
MenuState g_menu;

// Typing and keyboard highlight of the open menu.
struct MenuSearch {
    WidgetId id = 0;
    std::string query;
    int highlight = -1;
    int lastMatches = 0;
};
MenuSearch g_search;

}  // namespace

bool menuMatches(std::string_view label, std::string_view query) {
    std::string l = lower(displayLabel(label)), q = lower(query);
    auto qw = words(q);
    if (qw.empty()) return true;
    auto lw = words(l);
    size_t k = 0;
    for (std::string_view w : lw)
        if (k < qw.size() && w.starts_with(qw[k])) ++k;
    if (k == qw.size()) return true;
    return l.find(q) != std::string::npos;
}

bool beginMenu(Context& ui, WidgetId id, float width) {
    if (!ui.popupOpen(id)) {
        if (g_search.id == id) g_search = {};
        return false;
    }
    if (g_search.id != id) g_search = {id, {}, -1, 0};
    // Keys the menu takes: typing filters, arrows move, Enter picks, Escape
    // clears the filter and then closes. Plain keys skip actions while a menu is open.
    ui.setTyping();
    int activate = -1;
    for (const KeyChord& k : ui.input().keys) {
        if (k.mods & (ModCtrl | ModGui | ModAlt)) continue;
        switch (k.key) {
        case SDL_SCANCODE_BACKSPACE:
            if (!g_search.query.empty()) {
                g_search.query.erase(prevBoundary(g_search.query, g_search.query.size()));
                g_search.highlight = 0;
            }
            break;
        case SDL_SCANCODE_ESCAPE:
            if (g_search.query.empty()) ui.closePopup();
            g_search.query.clear();
            g_search.highlight = -1;
            break;
        case SDL_SCANCODE_DOWN: g_search.highlight = std::min(g_search.highlight + 1, std::max(0, g_search.lastMatches - 1)); break;
        case SDL_SCANCODE_UP: g_search.highlight = std::max(0, g_search.highlight - 1); break;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER: activate = std::max(0, g_search.highlight); break;
        default: break;
        }
    }
    std::string typed = ui.input().text;
    std::erase_if(typed, [](char c) { return uint8_t(c) < 0x20; });
    if (!typed.empty()) {
        g_search.query += typed;
        g_search.highlight = 0;
    }
    for (SDL_Scancode sc : {SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_DOWN, SDL_SCANCODE_UP, SDL_SCANCODE_RETURN})
        ui.consumeKey(sc);
    if (!ui.popupOpen(id)) return false;

    Vec pos = ui.popupPos();
    if (width <= 0) width = ui.dp(200);
    float lastH = ui.popupHeight(id);
    Rect s = ui.screen();
    pos.x = std::clamp(pos.x, s.x, std::max(s.x, s.r() - width));
    if (lastH > 0 && pos.y + lastH > s.b()) pos.y = std::max(s.y, s.b() - lastH);
    g_menu = {id, {pos.x, pos.y, width, 0}, pos.y + ui.dp(4), ui.overlayMark(), 0, 0, activate};
    ui.setInOverlay(true);
    ui.pushId(id);
    if (!g_search.query.empty()) {
        Rect r{g_menu.area.x, g_menu.y, width, ui.rowHeight()};
        g_menu.y += r.h + ui.dp(4);
        std::string q = g_search.query;
        ui.overlay(r, [&ui, r, q] {
            Rect f = r.inset(ui.dp(4), ui.dp(1));
            ui.painter.box(f, {ui.col(Slot::Field), ui.col(Slot::Field), ui.col(Slot::Accent), std::max(1.0f, ui.dp(1)), widgetRadius(ui)});
            Rect t = f.inset(ui.dp(8), 0);
            float w = ui.painter.text(t.x, t.y + std::floor((t.h - ui.painter.lineHeight()) / 2), q, ui.col(Slot::Text));
            ui.painter.fill({t.x + w + ui.dp(1), t.y + ui.dp(4), std::max(1.0f, ui.dp(1)), t.h - ui.dp(8)}, ui.col(Slot::Caret));
        });
    }
    return true;
}

bool menuItem(Context& ui, std::string_view label, std::string_view shortcut, bool enabled, bool checked) {
    if (!g_search.query.empty() && !menuMatches(label, g_search.query)) return false;
    int index = g_menu.matches++;
    Rect r{g_menu.area.x, g_menu.y, g_menu.area.w, ui.rowHeight()};
    g_menu.y += r.h;
    ++g_menu.count;
    WidgetId id = ui.id(label);
    Hit h = enabled ? ui.interact(id, r) : Hit{};
    if (h.hovered && ui.motion().x * ui.motion().x + ui.motion().y * ui.motion().y > 0) g_search.highlight = index;
    std::string text(displayLabel(label)), keys(shortcut);
    bool lit = enabled && (h.hovered || index == g_search.highlight);
    ui.overlay(r, [&ui, r, text, keys, lit, enabled, checked] {
        if (lit) ui.painter.roundFill(r.inset(ui.dp(4), ui.dp(1)), widgetRadius(ui), ui.col(Slot::MenuHover));
        Rect t = r.inset(ui.dp(12), 0);
        Rect mark = cutLeft(t, ui.dp(16));
        if (checked) checkMark(ui, {mark.x - ui.dp(2), mark.y + std::floor(mark.h / 2) - ui.dp(6), ui.dp(12), ui.dp(12)}, ui.col(Slot::Text));
        Color c = !enabled ? ui.col(Slot::TextFaint) : lit ? Color{1, 1, 1, 1} : ui.col(Slot::Text);
        if (!keys.empty()) {
            float kw = ui.painter.measure(keys);
            ui.painter.textIn(cutRight(t, kw), keys, lit ? c : ui.col(Slot::TextFaint), Align::Right);
        }
        ui.painter.textIn(t, text, c);
    });
    if (h.clicked || (enabled && g_menu.activate == index)) {
        ui.closePopup();
        g_search = {};
        return true;
    }
    return false;
}

void menuSeparator(Context& ui) {
    if (!g_search.query.empty()) return;
    Rect r{g_menu.area.x, g_menu.y, g_menu.area.w, ui.dp(9)};
    g_menu.y += r.h;
    ui.overlay(r, [&ui, r] {
        ui.painter.hline(r.x + ui.dp(8), r.r() - ui.dp(8), r.y + std::floor(r.h / 2), withAlpha(ui.col(Slot::Text), 0.1f));
    });
}

void endMenu(Context& ui) {
    ui.popId();
    ui.setInOverlay(false);
    if (g_menu.matches == 0 && !g_search.query.empty()) {
        Rect r{g_menu.area.x, g_menu.y, g_menu.area.w, ui.rowHeight()};
        g_menu.y += r.h;
        ui.overlay(r, [&ui, r] { ui.painter.textIn(r.inset(ui.dp(28), 0), "No matches", ui.col(Slot::TextFaint)); });
    }
    g_search.lastMatches = g_menu.matches;
    if (g_search.highlight >= g_menu.matches) g_search.highlight = g_menu.matches - 1;
    Rect area = g_menu.area;
    area.h = g_menu.y + ui.dp(4) - area.y;
    ui.popupHeight(g_menu.id) = area.h;
    ui.overlayAt(g_menu.mark, area, [&ui, area] { popupBox(ui, area); });
}

bool dropdown(Context& ui, const Rect& r, std::string_view label, int& index, std::span<const std::string> options) {
    WidgetId id = ui.id(label);
    Hit h = ui.interact(id, r);
    bool open = ui.popupOpen(id);
    Rect b = widgetBox(ui, r, widgetInner(ui.col(Slot::Dropdown), h.hovered || open, h.held));
    Rect t = b.inset(ui.dp(7), 0);
    Rect arrow = cutRight(t, ui.dp(10));
    disclosure(ui, {arrow.x + arrow.w / 2, arrow.y + arrow.h / 2}, ui.dp(3.5f), true, ui.col(Slot::Text));
    std::string_view current = index >= 0 && size_t(index) < options.size() ? std::string_view(options[index]) : std::string_view();
    ui.painter.textIn(t, current, ui.col(Slot::Text));
    if (h.clicked) {
        if (open) ui.closePopup();
        else ui.openPopup(id, {b.x, b.b() + ui.dp(1)});
    }
    bool changed = false;
    float width = b.w;
    for (const auto& o : options) width = std::max(width, ui.painter.measure(o) + ui.dp(52));
    if (beginMenu(ui, id, width)) {
        for (size_t i = 0; i < options.size(); ++i) {
            ui.pushId(uint64_t(i));
            if (menuItem(ui, options[i], {}, true, int(i) == index) && int(i) != index) {
                index = int(i);
                changed = true;
            }
            ui.popId();
        }
        endMenu(ui);
        ui.markItem(id, {});  // no tooltip for the dropdown while its menu is open
    }
    return changed;
}

// ---- panels -----------------------------------------------------------------------

namespace {

void panelBox(Context& ui, const Rect& r) {
    Color c = ui.col(Slot::PanelBody);
    ui.painter.box(r, {c, c, ui.col(Slot::PanelOutline), std::max(1.0f, ui.dp(1)), popupRadius(ui) - ui.dp(1)});
}

}  // namespace

Panel beginPanel(Context& ui, const Rect& r, std::string_view label, bool* open) {
    WidgetId id = ui.id(label);
    Hit h = ui.interact(id, r);
    if (h.clicked) *open = !*open;
    Panel p;
    p.open = *open;
    p.header = r.inset(ui.dp(4), ui.dp(1));
    // Blender's panels: header and body share one color inside one outline.
    // An open panel's box goes in at the mark when endPanel knows its height.
    p.mark = ui.painter.mark();
    if (!p.open) panelBox(ui, p.header);
    Rect t = p.header.inset(ui.dp(6), 0);
    Rect icon = cutLeft(t, ui.dp(16));
    disclosure(ui, {icon.x + icon.w / 2, icon.y + icon.h / 2}, ui.dp(3.5f), p.open, ui.col(Slot::Text));
    ui.painter.textIn(t, displayLabel(label), ui.col(Slot::Text));
    return p;
}

Panel beginPanel(Context& ui, const Rect& r, std::string_view label, bool defaultOpen) {
    double& state = ui.number(ui.id(label) ^ 0x2545f491);
    if (state == 0) state = defaultOpen ? 1 : -1;
    bool open = state > 0;
    Panel p = beginPanel(ui, r, label, &open);
    state = open ? 1 : -1;
    return p;
}

void endPanel(Context& ui, const Panel& p, float bottom) {
    if (!p.open) return;
    Rect box = p.header;
    box.h = std::max(box.h, bottom + ui.dp(4) - box.y);
    Color c = ui.col(Slot::PanelBody);
    ui.painter.boxAt(p.mark, box, {c, c, ui.col(Slot::PanelOutline), std::max(1.0f, ui.dp(1)), popupRadius(ui) - ui.dp(1)});
}

// ---- text editing ---------------------------------------------------------------

namespace {

std::string clipboard() {
    char* t = SDL_GetClipboardText();
    std::string s = t ? t : "";
    SDL_free(t);
    return s;
}

// Edits ui.text() for a focused single-line field and draws it.
FieldResult editLine(Context& ui, WidgetId id, const Rect& r, const Hit& h, FontRole role) {
    FieldResult res;
    TextState& ts = ui.text();
    std::string& b = ts.buf;
    auto selMin = [&] { return std::min(ts.caret, ts.anchor); };
    auto selMax = [&] { return std::max(ts.caret, ts.anchor); };
    auto eraseSel = [&] {
        if (ts.caret == ts.anchor) return false;
        b.erase(selMin(), selMax() - selMin());
        ts.caret = ts.anchor = selMin();
        return true;
    };
    auto insert = [&](std::string_view s) {
        eraseSel();
        b.insert(ts.caret, s);
        ts.caret += s.size();
        ts.anchor = ts.caret;
    };
    Rect box = r.inset(ui.dp(1));
    Rect inner = box.inset(ui.dp(7), 0);
    auto caretAt = [&](float mx) {
        auto stops = ui.painter.caretStops(b, role);
        float x = mx - inner.x + ts.scroll;
        size_t best = 0;
        for (size_t i = 0; i < stops.size(); ++i) {
            if (i > 0 && (uint8_t(b[i - 1]) & 0xC0) == 0x80 && i < b.size() && (uint8_t(b[i]) & 0xC0) == 0x80) continue;
            if (std::abs(stops[i] - x) < std::abs(stops[best] - x)) best = i;
        }
        return best;
    };

    if (h.pressed) ui.focus(id);
    if (h.pressed && !h.doubleClicked) ts.caret = ts.anchor = caretAt(ui.mouse().x);
    if (h.doubleClicked) {
        ts.anchor = 0;
        ts.caret = b.size();
    }
    if (h.held && !h.pressed) ts.caret = caretAt(ui.mouse().x);

    for (const KeyChord& k : ui.input().keys) {
        bool shift = k.mods & ModShift;
        bool word = k.mods & ModAlt;
        bool line = k.mods & (ModGui | ModCtrl);
        uint8_t base = k.mods & ~ModShift;
        auto move = [&](size_t to) {
            ts.caret = to;
            if (!shift) ts.anchor = to;
        };
        switch (k.key) {
            case SDL_SCANCODE_LEFT:
                if (!shift && ts.caret != ts.anchor && !word && !line) move(selMin());
                else move(line ? 0 : word ? prevWord(b, ts.caret) : prevBoundary(b, ts.caret));
                break;
            case SDL_SCANCODE_RIGHT:
                if (!shift && ts.caret != ts.anchor && !word && !line) move(selMax());
                else move(line ? b.size() : word ? nextWord(b, ts.caret) : nextBoundary(b, ts.caret));
                break;
            case SDL_SCANCODE_HOME:
            case SDL_SCANCODE_UP: move(0); break;
            case SDL_SCANCODE_END:
            case SDL_SCANCODE_DOWN: move(b.size()); break;
            case SDL_SCANCODE_BACKSPACE:
                if (!eraseSel()) {
                    size_t from = line ? 0 : word ? prevWord(b, ts.caret) : prevBoundary(b, ts.caret);
                    b.erase(from, ts.caret - from);
                    ts.caret = ts.anchor = from;
                }
                break;
            case SDL_SCANCODE_DELETE:
                if (!eraseSel()) {
                    size_t to = word ? nextWord(b, ts.caret) : nextBoundary(b, ts.caret);
                    b.erase(ts.caret, to - ts.caret);
                }
                break;
            case SDL_SCANCODE_A:
                if (base == ModGui || base == ModCtrl) {
                    ts.anchor = 0;
                    ts.caret = b.size();
                }
                break;
            case SDL_SCANCODE_C:
            case SDL_SCANCODE_X:
                if ((base == ModGui || base == ModCtrl) && ts.caret != ts.anchor) {
                    SDL_SetClipboardText(b.substr(selMin(), selMax() - selMin()).c_str());
                    if (k.key == SDL_SCANCODE_X) eraseSel();
                }
                break;
            case SDL_SCANCODE_V:
                if (base == ModGui || base == ModCtrl) {
                    std::string s = clipboard();
                    std::erase_if(s, [](char c) { return c == '\n' || c == '\r'; });
                    insert(s);
                }
                break;
            case SDL_SCANCODE_Z:
                if (base == ModGui || base == ModCtrl) {
                    b = ts.original;
                    ts.caret = ts.anchor = b.size();
                }
                break;
            case SDL_SCANCODE_RETURN:
            case SDL_SCANCODE_KP_ENTER:
            case SDL_SCANCODE_TAB: res.committed = true; break;
            case SDL_SCANCODE_ESCAPE: res.canceled = true; break;
            default: break;
        }
    }
    if (!ui.input().text.empty()) {
        std::string t = ui.input().text;
        std::erase_if(t, [](char c) { return uint8_t(c) < 0x20; });
        insert(t);
    }

    // Keep the caret in view.
    auto stops = ui.painter.caretStops(b, role);
    float cx = stops[std::min(ts.caret, b.size())];
    if (cx - ts.scroll > inner.w - ui.dp(2)) ts.scroll = cx - inner.w + ui.dp(2);
    if (cx - ts.scroll < 0) ts.scroll = cx;
    if (stops.back() - ts.scroll < inner.w) ts.scroll = std::max(0.0f, stops.back() - inner.w + ui.dp(2));

    // An editing field takes Blender's active field color.
    Color field = ui.col(Slot::FieldActive);
    ui.painter.box(box, {field, field, ui.col(Slot::Border), std::max(1.0f, ui.dp(1)), widgetRadius(ui)});
    ui.painter.pushClip(inner);
    float lh = ui.painter.lineHeight(role);
    float ty = r.y + std::floor((r.h - lh) / 2);
    if (ts.caret != ts.anchor) {
        float x0 = stops[selMin()] - ts.scroll, x1 = stops[selMax()] - ts.scroll;
        ui.painter.roundFill({inner.x + x0, ty, x1 - x0, lh}, ui.dp(2), ui.col(Slot::TextSelection));
    }
    ui.painter.text(inner.x - ts.scroll, ty, b, ui.col(Slot::Text), role);
    ui.painter.fill({inner.x + cx - ts.scroll, ty, std::max(1.0f, ui.dp(1.5f)), lh}, ui.col(Slot::Caret));
    ui.painter.popClip();
    res.editing = true;
    return res;
}

void startEditing(Context& ui, WidgetId id, std::string value, bool selectAll) {
    ui.focus(id);
    TextState& ts = ui.text();
    ts.id = id;
    ts.original = value;
    ts.buf = std::move(value);
    ts.caret = ts.buf.size();
    ts.anchor = selectAll ? 0 : ts.caret;
    ts.scroll = 0;
}

void stopEditing(Context& ui) {
    ui.text().id = 0;
    ui.blur();
}

}  // namespace

FieldResult textField(Context& ui, const Rect& r, std::string_view label, std::string& value, FontRole role,
                      std::string_view placeholder) {
    WidgetId id = ui.id(label);
    Hit h = ui.interact(id, r);
    if (h.hovered) ui.setCursor(Cursor::Text);
    FieldResult res;
    if (auto committed = ui.takeCommit(id)) {
        value = *committed;
        res.committed = true;
    }
    TextState& ts = ui.text();
    // A press, or focus given with ui.focus(id), starts editing.
    if ((h.pressed || ui.hasFocus(id)) && ts.id != id) startEditing(ui, id, value, false);
    if (ui.hasFocus(id) && ts.id == id) {
        ui.setTyping();
        FieldResult e = editLine(ui, id, r, h, role);
        if (e.committed) {
            bool edited = ts.buf != value;
            value = ts.buf;
            stopEditing(ui);
            res.committed = edited || res.committed;
        } else if (e.canceled) {
            stopEditing(ui);
            res.canceled = true;
        } else {
            res.editing = true;
        }
        return res;
    }
    Rect b = widgetBox(ui, r, widgetInner(ui.col(Slot::Field), h.hovered, false));
    Rect inner = b.inset(ui.dp(7), 0);
    if (value.empty() && !placeholder.empty()) ui.painter.textIn(inner, placeholder, ui.col(Slot::TextFaint), Align::Left, role);
    else ui.painter.textIn(inner, value, ui.col(Slot::Text), Align::Left, role);
    return res;
}

DragResult numberField(Context& ui, const Rect& r, std::string_view label, double& value, const NumberStyle& st) {
    WidgetId id = ui.id(label);
    Hit h = ui.interact(id, r);
    DragResult res;
    auto clamp = [&](double v) { return std::clamp(v, st.min, st.max); };
    auto apply = [&](std::string text) {
        // A unit typed after the number, such as "1920 px", is the field's own.
        if (!st.unit.empty() && text.size() > st.unit.size() && text.ends_with(st.unit)) text.resize(text.size() - st.unit.size());
        if (auto d = evalNumber(text); d && clamp(*d) != value) {
            value = clamp(*d);
            res.committed = res.changed = true;
        }
    };
    if (auto committed = ui.takeCommit(id)) apply(*committed);
    TextState& ts = ui.text();
    if (ui.hasFocus(id) && ts.id == id) {
        ui.setTyping();
        FieldResult e = editLine(ui, id, r, h, FontRole::Ui);
        if (e.committed) {
            std::string text = ts.buf;
            stopEditing(ui);
            apply(text);
        } else if (e.canceled) {
            stopEditing(ui);
        }
        return res;
    }

    // Drag state: 0 idle, 1 pressed, 2 scrubbing, 3 canceled until release.
    double& start = ui.number(id);
    double& raw = ui.number(id ^ 0x27d4eb2f);
    double& moved = ui.number(id ^ 0x165667b1);
    double& state = ui.number(id ^ 0x5bd1e995);
    if (h.hovered && state == 0) ui.setCursor(Cursor::ResizeH);
    if (h.pressed) {
        start = raw = value;
        moved = 0;
        state = 1;
    }
    if (h.held && state != 3) {
        float dx = ui.motion().x;
        moved += std::abs(dx);
        if (state == 1 && moved > ui.dp(3)) {
            state = 2;
            res.began = true;
        }
        if (state == 2) {
            ui.requestRelativeMouse();
            ui.setTyping();  // Escape cancels the drag instead of running an action
            uint8_t mods = ui.input().mods;
            double fine = (mods & ModShift) ? 0.1 : 1.0;
            raw += double(dx / ui.dp(1)) * st.step * fine;
            double v = raw;
            if (mods & ModCtrl) {
                double snap = st.snap > 0 ? st.snap : st.step * 10;
                if (mods & ModShift) snap /= 10;
                v = std::round(v / snap) * snap;
            }
            if (st.decimals >= 0) v = std::round(v * std::pow(10.0, st.decimals)) / std::pow(10.0, st.decimals);
            v = clamp(v);
            if (v != value) {
                value = v;
                res.changed = true;
            }
            if (ui.key(SDL_SCANCODE_ESCAPE)) {
                ui.consumeKey(SDL_SCANCODE_ESCAPE);
                if (value != start) res.changed = true;
                value = start;
                res.canceled = res.ended = true;
                state = 3;
            }
        }
    }
    if (h.released) {
        // A click on a step arrow steps the value, as in Blender. A click elsewhere types one.
        float edge = ui.dp(15);
        int dir = r.w - 2 * ui.dp(1) <= ui.dp(60) ? 0 : ui.mouse().x < r.x + edge ? -1 : ui.mouse().x > r.r() - edge ? 1 : 0;
        if (state == 1 && h.clicked && dir != 0) {
            double v = value + dir * (st.snap > 0 ? st.snap : st.step * 10);
            if (st.decimals >= 0) v = std::round(v * std::pow(10.0, st.decimals)) / std::pow(10.0, st.decimals);
            if (clamp(v) != value) {
                value = clamp(v);
                res.committed = res.changed = true;
            }
        } else if (state == 1 && h.clicked) startEditing(ui, id, formatNumber(value, std::max(st.decimals, 0)), true);
        else if (state == 2) res.ended = true;
        state = 0;
    }
    ui.tooltip("Drag to change: Shift for fine steps, Ctrl to snap, Esc to cancel. Click the arrows to step. Click elsewhere to type a value or an expression such as 2*pi.");

    bool active = state == 2;
    // While scrubbing, the field takes Blender's dark active color.
    Rect b = widgetBox(ui, r, active ? ui.col(Slot::FieldActive) : widgetInner(ui.col(Slot::Widget), h.hovered, false));
    // A factor field, as Blender's number slider: the filled part is the value's place in its range.
    if (st.bar && std::isfinite(st.min) && std::isfinite(st.max) && st.max > st.min) {
        float fw = std::round(b.w * float(std::clamp((value - st.min) / (st.max - st.min), 0.0, 1.0)));
        if (fw > 0) {
            Color a = widgetInner(ui.col(Slot::Accent), h.hovered, false);
            if (active) a = withAlpha(a, 0.6f);
            ui.painter.pushClip({b.x, b.y, fw, b.h});
            ui.painter.box(b, {a, a, ui.col(Slot::Border), std::max(1.0f, ui.dp(1)), widgetRadius(ui)});
            ui.painter.popClip();
        }
    }
    // Blender's step arrows show on hover, in fields wide enough for them.
    bool arrows = b.w > ui.dp(60);
    if ((h.hovered || active) && arrows) {
        Color a = ui.col(Slot::TextDim);
        float s = ui.dp(3.5f), cy = b.y + b.h / 2;
        float lx = b.x + ui.dp(8), rx = b.r() - ui.dp(8);
        ui.painter.triangle({lx + s * 0.5f, cy - s}, {lx + s * 0.5f, cy + s}, {lx - s * 0.5f, cy}, a);
        ui.painter.triangle({rx - s * 0.5f, cy - s}, {rx - s * 0.5f, cy + s}, {rx + s * 0.5f, cy}, a);
    }
    std::string text = formatNumber(value, st.decimals);
    if (!st.unit.empty()) text += fmt::format(" {}", st.unit);
    ui.painter.textIn(b.inset(arrows ? ui.dp(14) : ui.dp(3), 0), text, ui.col(Slot::Text), Align::Center);
    return res;
}

DragResult slider(Context& ui, const Rect& r, std::string_view label, double& value, double min, double max, int decimals) {
    WidgetId id = ui.id(label);
    Hit h = ui.interact(id, r);
    DragResult res;
    if (h.pressed) res.began = true;
    if (h.held && r.w > 0) {
        double f = std::clamp(double(ui.mouse().x - r.x) / r.w, 0.0, 1.0);
        double v = min + f * (max - min);
        if (decimals >= 0) v = std::round(v * std::pow(10.0, decimals)) / std::pow(10.0, decimals);
        if (v != value) {
            value = v;
            res.changed = true;
        }
    }
    if (h.released) res.ended = true;
    Rect b = widgetBox(ui, r, widgetInner(ui.col(Slot::Widget), h.hovered, h.held));
    double f = max > min ? std::clamp((value - min) / (max - min), 0.0, 1.0) : 0;
    float fw = std::round(b.w * float(f));
    if (fw > 0) {
        ui.painter.pushClip({b.x, b.y, fw, b.h});
        Color a = widgetInner(ui.col(Slot::Accent), h.hovered, h.held);
        ui.painter.box(b, {a, a, ui.col(Slot::Border), std::max(1.0f, ui.dp(1)), widgetRadius(ui)});
        ui.painter.popClip();
    }
    ui.painter.textIn(b.inset(ui.dp(7), 0), formatNumber(value, decimals), ui.col(Slot::Text), Align::Center);
    return res;
}

bool selectable(Context& ui, const Rect& r, std::string_view label, bool selected, Hit* hit, FontRole role) {
    WidgetId id = ui.id(label);
    Hit h = ui.interact(id, r, true);
    if (hit) *hit = h;
    Rect b = r.inset(ui.dp(2), 0);
    if (selected) ui.painter.roundFill(b, ui.dp(3), ui.col(Slot::Selection));
    else if (h.hovered) ui.painter.roundFill(b, ui.dp(3), withAlpha(ui.col(Slot::Text), 0.06f));
    ui.painter.textIn(r.inset(ui.dp(8), 0), displayLabel(label), ui.col(Slot::Text), Align::Left, role);
    return h.pressed;
}

// ---- scrolling --------------------------------------------------------------------

namespace {

struct ScrollFrame {
    WidgetId id;
    Rect view;
    float content;
    bool active;
};
std::vector<ScrollFrame> g_scroll;

}  // namespace

float beginScroll(Context& ui, const Rect& view, std::string_view label, float contentHeight) {
    WidgetId id = ui.id(label);
    float& off = ui.scroll(id);
    float maxOff = std::max(0.0f, contentHeight - view.h);
    Vec w = ui.takeWheel(view);
    if (w.y != 0) off -= w.y * ui.dp(48);
    // The scrollbar track takes drags on the right edge.
    bool active = false;
    if (maxOff > 0) {
        Rect track{view.r() - ui.dp(10), view.y, ui.dp(10), view.h};
        Hit h = ui.interact(id ^ 0x7f4a7c15, track);
        active = h.hovered || h.held;
        if (h.held) {
            float thumbH = std::max(ui.dp(20), view.h * view.h / contentHeight);
            float f = (ui.mouse().y - view.y - thumbH / 2) / std::max(1.0f, view.h - thumbH);
            off = f * maxOff;
        }
    }
    off = std::clamp(off, 0.0f, maxOff);
    off = std::round(off);
    g_scroll.push_back({id, view, contentHeight, active});
    ui.painter.pushClip(view);
    return off;
}

void endScroll(Context& ui) {
    ScrollFrame f = g_scroll.back();
    g_scroll.pop_back();
    ui.painter.popClip();
    float maxOff = std::max(0.0f, f.content - f.view.h);
    if (maxOff <= 0) return;
    float off = ui.scroll(f.id);
    float thumbH = std::max(ui.dp(20), f.view.h * f.view.h / f.content);
    float y = f.view.y + (f.view.h - thumbH) * (off / maxOff);
    // Blender's scrollbar: a round-ended bar in the widget color, lighter under the pointer.
    float w = ui.dp(6);
    Rect bar{f.view.r() - w - ui.dp(2), y + ui.dp(2), w, thumbH - ui.dp(4)};
    Color c = ui.col(Slot::Widget);
    ui.painter.roundFill(bar, w / 2, f.active ? hoverColor(c) : c);
}

void scrollTo(Context& ui, std::string_view label, float y, float h, float viewHeight) {
    float& off = ui.scroll(ui.id(label));
    if (y < off) off = y;
    else if (y + h > off + viewHeight) off = y + h - viewHeight;
}

}  // namespace mf::ui
