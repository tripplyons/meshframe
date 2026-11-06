#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace mf::ui {

// Evaluates a typed number such as "2*pi", "90/4", or "min(4, 3)" as a Lua
// expression. The math library's functions and constants are in scope
// without the "math." prefix. Runs in an empty sandbox with an instruction
// budget. Returns nothing and sets err when the text is not a finite number.
std::optional<double> evalNumber(std::string_view text, std::string* err = nullptr);

}  // namespace mf::ui
