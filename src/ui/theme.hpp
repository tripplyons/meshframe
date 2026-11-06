#pragma once

#include "core/value.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <optional>
#include <string_view>

namespace mf::ui {

// Every color the UI draws comes from one of these slots. Defaults follow
// Blender's default dark theme; settings may set any color.
#define MF_THEME_SLOTS(X)                                       \
    X(Background, "background", "#161616")                      \
    X(Panel, "panel", "#303030")                                \
    X(Editor, "editor", "#1d1d1d")                              \
    X(Border, "border", "#3d3d3d")                              \
    X(Text, "text", "#e6e6e6")                                  \
    X(TextDim, "text-dim", "#a6a6a6")                           \
    X(TextFaint, "text-faint", "#737373")                       \
    X(Widget, "widget", "#545454")                              \
    X(Field, "field", "#1d1d1d")                                \
    X(FieldActive, "field-active", "#222222")                   \
    X(Dropdown, "dropdown", "#282828")                          \
    X(Selection, "selection", "#334d80")                        \
    X(Accent, "accent", "#4772b3")                              \
    X(Caret, "caret", "#71a8ff")                                \
    X(TextSelection, "text-selection", "#3d5b8f")               \
    X(PanelHeader, "panel-header", "#3d3d3d")                   \
    X(PanelBody, "panel-body", "#3d3d3d")                       \
    X(PanelOutline, "panel-outline", "#494949")                 \
    X(Menu, "menu", "#181818")                                  \
    X(MenuHover, "menu-hover", "#4772b3b3")                     \
    X(Shadow, "shadow", "#00000080")                            \
    X(Emboss, "emboss", "#ffffff05")                            \
    X(Ruler, "ruler", "#2b2b2b")                                \
    X(Grid, "grid", "#2a2a2a")                                  \
    X(Playhead, "playhead", "#4772b3")                          \
    X(Marker, "marker", "#d0d0d0")                              \
    X(ClipMedia, "clip-media", "#4f6d96")                       \
    X(ClipAudio, "clip-audio", "#2e8f8f")                       \
    X(ClipText, "clip-text", "#8a7f5a")                         \
    X(ClipSolid, "clip-solid", "#7f6a52")                       \
    X(ClipGenerator, "clip-generator", "#6d5881")               \
    X(ClipScript, "clip-script", "#6b7a45")                     \
    X(ClipLabel, "clip-label", "#f2f2f2")                       \
    X(ClipSelected, "clip-selected", "#ff8c00")                 \
    X(Waveform, "waveform", "#9fd9d9")                          \
    X(Transition, "transition", "#6a5fae")                      \
    X(Keyframe, "keyframe", "#e6e6e6")                          \
    X(KeyframeSelected, "keyframe-selected", "#ffbe32")         \
    X(Curve, "curve", "#cccccc")                                \
    X(Meter, "meter", "#4fb04f")                                \
    X(MeterPeak, "meter-peak", "#e65050")                       \
    X(Error, "error", "#ff5a5a")                                \
    X(ErrorBackground, "error-background", "#4a2323")           \
    X(Warning, "warning", "#f0b44a")                            \
    X(CodeKeyword, "code-keyword", "#f58b4c")                   \
    X(CodeString, "code-string", "#f2d077")                     \
    X(CodeNumber, "code-number", "#5fb7f0")                     \
    X(CodeComment, "code-comment", "#8a8a8a")                   \
    X(LineNumber, "line-number", "#6e6e6e")                     \
    X(PreviewBackground, "preview-background", "#141414")       \
    X(GraphNode, "graph-node", "#3a3a3a")                       \
    X(GraphEdge, "graph-edge", "#a0a0a0")                       \
    X(GraphActive, "graph-active", "#ffffff")

enum class Slot : int {
#define MF_SLOT_ENUM(id, name, hex) id,
    MF_THEME_SLOTS(MF_SLOT_ENUM)
#undef MF_SLOT_ENUM
    Count
};

constexpr int kSlotCount = int(Slot::Count);

const char* slotName(Slot s);
std::optional<Slot> parseSlot(std::string_view name);
Color defaultColor(Slot s);

struct Theme {
    std::array<Color, kSlotCount> colors;

    Theme();
    const Color& operator[](Slot s) const { return colors[size_t(s)]; }
    Color& operator[](Slot s) { return colors[size_t(s)]; }
    bool operator==(const Theme&) const = default;

    // Only colors that differ from the defaults are written.
    nlohmann::json toJson() const;
    // Unknown names and bad colors are ignored.
    static Theme fromJson(const nlohmann::json& j);
};

}  // namespace mf::ui
