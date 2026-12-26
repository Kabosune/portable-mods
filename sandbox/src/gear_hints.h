#pragma once
// Which keys Maneuver Gear uses in each keyboard layout, and text that fits the window.
// Free of SDL and ImGui, so the tests can use it.

#include "control_helpers.h"

#include <string>
#include <string_view>
#include <vector>

namespace sb {

// SDL scancodes. ESDF moves every key that clashes with walking one to the right, as it does for the other
// modes (Q->W, E->R, F->G, G->B). Restart, crouch and movement come from ControlBindings; V and X stay.
struct GearKeys {
    int left, right, both, auto_hooks, slash, view;
};

inline GearKeys gear_keys(KeyboardLayout layout) {
    return layout == KeyboardLayout::Esdf ? GearKeys{26, 21, 10, 5, 27, 25}  // W, R, G, B, X, V
                                          : GearKeys{20, 8, 9, 10, 27, 25};  // Q, E, F, G, X, V
}

// Splits text into lines no wider than `width`: between the hints of a list ("a  |  b"), or between words
// where a single piece is still too wide. `measure` gives the width of a std::string_view.
template <class Measure>
std::vector<std::string> wrap_hints(std::string_view text, float width, Measure measure, std::string_view gap = "  |  ") {
    std::vector<std::string> lines;
    std::string line;
    while (!text.empty()) {
        const size_t cut = text.find(gap);
        const std::string_view piece = text.substr(0, cut);
        text = cut == std::string_view::npos ? std::string_view{} : text.substr(cut + gap.size());
        const std::string longer = line.empty() ? std::string(piece) : line + std::string(gap) + std::string(piece);
        if (measure(std::string_view(longer)) <= width) {
            line = longer;
            continue;
        }
        if (!line.empty()) lines.push_back(line);
        line = std::string(piece);
        if (gap != " " && measure(piece) > width) { // Too wide by itself
            std::vector<std::string> words = wrap_hints(piece, width, measure, " ");
            line = words.back();
            words.pop_back();
            lines.insert(lines.end(), words.begin(), words.end());
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

} // namespace sb
