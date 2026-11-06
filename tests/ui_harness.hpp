#pragma once

#include "render/font.hpp"
#include "ui/context.hpp"
#include "ui/painter.hpp"
#include "ui/theme.hpp"

#include <SDL3/SDL.h>

#include <memory>
#include <optional>

// Drives the immediate-mode UI with synthetic input; pixels come from the CPU raster.
struct UiHarness {
    std::unique_ptr<mf::ui::Painter> painter;
    mf::ui::Theme theme;
    std::unique_ptr<mf::ui::Context> ui;
    mf::ui::Input in;
    double now = 0;
    mutable std::optional<mf::Image> rendered;
    int w, h;

    UiHarness(int width = 400, int height = 300) : w(width), h(height) {
        painter = std::make_unique<mf::ui::Painter>();
        painter->setFont(mf::ui::FontRole::Ui, mf::Font::sans(), 13);
        painter->setFont(mf::ui::FontRole::Mono, mf::Font::mono(), 13);
        ui = std::make_unique<mf::ui::Context>(*painter, theme);
    }
    ~UiHarness() {
        ui.reset();
        painter.reset();
    }

    // Runs one frame with the current input, then clears per-frame input.
    template <class F>
    void frame(F&& draw) {
        painter->begin(w, h);
        ui->beginFrame(in, {0, 0, float(w), float(h)}, 1, now);
        draw(*ui);
        ui->endFrame();
        rendered.reset();
        for (int i = 0; i < 3; ++i) in.pressed[i] = in.released[i] = false;
        in.keys.clear();
        in.text.clear();
        in.wheelX = in.wheelY = 0;
        in.clicks = 0;
        now += 1.0 / 60;
    }
    void move(float x, float y) { in.mouse = {x, y}; }
    void press(int b = 0) {
        in.down[b] = in.pressed[b] = true;
        if (b == 0) in.clicks = 1;
    }
    void release(int b = 0) {
        in.down[b] = false;
        in.released[b] = true;
    }
    void key(SDL_Scancode sc, uint8_t mods = 0) { in.keys.push_back({sc, mods}); }

    // Rasterizes the last frame on first use.
    SDL_Color pixel(int x, int y) const {
        if (!rendered) rendered = painter->rasterize();
        const uint8_t* p = &rendered->px[(size_t(y) * rendered->w + x) * 4];
        return {p[0], p[1], p[2], p[3]};
    }
};
