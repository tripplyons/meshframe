#pragma once

#include "fixtures.hpp"
#include "session/commands.hpp"
#include "ui/shell.hpp"

#include <SDL3/SDL.h>

#include <memory>
#include <optional>

// A shell drawn with the CPU raster, with synthetic input.
struct ShellHarness {
    int w, h;
    std::unique_ptr<mf::ui::Painter> painter;
    mf::Session session;
    std::unique_ptr<mf::ui::Shell> shell;
    mf::Commands commands{session};
    mf::ui::Input in;
    double now = 0;
    mutable std::optional<mf::Image> rendered;

    explicit ShellHarness(mf::ui::Settings settings = {}, std::string path = {}, int width = 900, int height = 600) : w(width), h(height) {
        painter = std::make_unique<mf::ui::Painter>();
        shell = std::make_unique<mf::ui::Shell>(session, *painter, std::move(settings), std::move(path));
        shell->registerCommands(commands);
    }
    ~ShellHarness() {
        shell.reset();
        painter.reset();
    }
    void frame() {
        shell->frame(in, {0, 0, float(w), float(h)}, 1, now);
        shell->afterDraw();
        rendered.reset();
        for (int i = 0; i < 3; ++i) in.pressed[i] = in.released[i] = false;
        in.keys.clear();
        in.text.clear();
        in.wheelX = in.wheelY = 0;
        in.clicks = 0;
        now += 1.0 / 60;
    }
    void click(float x, float y) {
        in.mouse = {x, y};
        frame();
        in.down[0] = in.pressed[0] = true;
        in.clicks = 1;
        frame();
        in.down[0] = false;
        in.released[0] = true;
        frame();
    }
    nlohmann::json run(std::vector<std::string> words) { return commands.runSync(mf::Commands::requestFromWords(words, fixtures::dir().string())); }
    mf::ui::Rect paneArea() const {
        float row = shell->ui().rowHeight();
        return {0, 0, float(w), float(h) - row - 1};
    }
    // Rasterizes the last frame on first use.
    SDL_Color pixel(int x, int y) const {
        if (!rendered) rendered = painter->rasterize();
        const uint8_t* p = &rendered->px[(size_t(y) * rendered->w + x) * 4];
        return {p[0], p[1], p[2], p[3]};
    }
};
