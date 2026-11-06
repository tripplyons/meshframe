#include "ui/fonts.hpp"

namespace mf::ui {

namespace {

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
constexpr unsigned char kInter[] = {
#embed "../../assets/fonts/Inter-Regular.ttf"
};
constexpr unsigned char kMono[] = {
#embed "../../assets/fonts/JetBrainsMonoNL-Regular.ttf"
};
#pragma clang diagnostic pop

}  // namespace

std::shared_ptr<Font> bundledSans() {
    static std::shared_ptr<Font> f = [] {
        auto font = Font::fromMemory("Inter", kInter, sizeof(kInter));
        return font ? font : Font::sans();
    }();
    return f;
}

std::shared_ptr<Font> bundledMono() {
    static std::shared_ptr<Font> f = [] {
        auto font = Font::fromMemory("JetBrains Mono", kMono, sizeof(kMono));
        return font ? font : Font::mono();
    }();
    return f;
}

}  // namespace mf::ui
