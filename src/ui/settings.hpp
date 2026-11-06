#pragma once

#include "ui/theme.hpp"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace mf::ui {

// User settings, saved as JSON in the SDL pref path. Unknown or invalid
// entries fall back to defaults so an old or hand-edited file still loads.
struct Settings {
    Theme theme;
    nlohmann::json bindings = nlohmann::json::object();  // Actions::overridesJson
    std::string uiFont;    // empty: the bundled Inter
    std::string monoFont;  // empty: the bundled JetBrains Mono
    float uiSize = 11;  // Blender's UI text size
    float monoSize = 12;
    float uiScale = 1;     // multiplies the display scale
    nlohmann::json workspace;  // spaces, layouts, and pane views
    std::vector<std::string> recent;  // project files, most recent first

    static constexpr size_t kMaxRecent = 10;
    // Moves a project file to the front of the recent list.
    void addRecent(const std::string& path);

    nlohmann::json toJson() const;
    static Settings fromJson(const nlohmann::json& j);

    // MESHFRAME_SETTINGS overrides the default path.
    static std::string defaultPath();
    static Settings load(const std::string& path, std::string* err = nullptr);
    bool save(const std::string& path, std::string* err = nullptr) const;
};

}  // namespace mf::ui
