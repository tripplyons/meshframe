#pragma once

#include "ui/draw_list.hpp"

#include <memory>
#include <string>

struct SDL_Window;

namespace mf::ui {

// Draws a frame's draw list into a window and presents it.
class Presenter {
public:
    virtual ~Presenter() = default;
    virtual void present(const DrawList& list) = 0;
    virtual const char* name() const = 0;
};

// The SDL3 GPU API (Metal on macOS). Null when no device with a supported
// shader format is available.
std::unique_ptr<Presenter> createGpuPresenter(SDL_Window* window, std::string* err = nullptr);
// The CPU raster shown through an SDL renderer, for systems without a usable GPU device.
std::unique_ptr<Presenter> createCpuPresenter(SDL_Window* window, std::string* err = nullptr);

}  // namespace mf::ui
