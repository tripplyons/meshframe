#pragma once

#include "render/font.hpp"

#include <memory>

namespace mf::ui {

// The UI's bundled fonts, compiled into the binary: Inter and JetBrains Mono,
// both under the SIL Open Font License (assets/fonts).
std::shared_ptr<Font> bundledSans();
std::shared_ptr<Font> bundledMono();

}  // namespace mf::ui
