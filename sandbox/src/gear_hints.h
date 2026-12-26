#pragma once
// Which keys Maneuver Gear uses in each keyboard layout, and text that fits the window.
// Free of SDL and ImGui, so the tests can use it.

#include "control_helpers.h"

#include <algorithm>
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

// Where the flow score goes: under the title, or beside the lines there, or at an edge or in the middle, wherever it covers neither
// the crosshair with its arrows, nor the notes, nor a touch button. Depends on the layout only, so it stays in its place.
struct HudBox {
    float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
    bool  meets(const HudBox& o) const { return x0 < o.x1 && x1 > o.x0 && y0 < o.y1 && y1 > o.y0; }
};

// lines: the texts at the top in the middle, and narrow: what is under them, or empty. foot: the top of the lines at the bottom.
// line: the height of one. on_notes: the place of the short notes will do. edge: pixels kept free at the sides, on a phone with a notch more.
inline HudBox flow_spot(float w, float h, float wide, float tall, float s, float line, const HudBox& lines, const HudBox& narrow, float foot, float edge, const std::vector<HudBox>& buttons, bool* below = nullptr, bool on_notes = false) {
    const float cx = 0.5f * w, cy = 0.5f * h, gap = 6.0f;
    const HudBox aim{cx - 58.0f * s, cy - 58.0f * s, cx + 58.0f * s, cy + 58.0f * s + line}, note{cx - 0.25f * w, 0.30f * h - 2.0f, cx + 0.25f * w, 0.30f * h + line + 2.0f};
    const float y = lines.y0, under = std::max(lines.y1, narrow.y1) + gap, beside = lines.y1 + gap, last = note.y1 + gap;
    const HudBox spots[] = {
        {cx - 0.5f * wide, under, cx + 0.5f * wide, under + tall},
        {lines.x0 - 2.0f * gap - wide, y, lines.x0 - 2.0f * gap, y + tall},
        {lines.x1 + 2.0f * gap, y, lines.x1 + 2.0f * gap + wide, y + tall},
        {edge, beside, edge + wide, beside + tall},
        {w - edge - wide, beside, w - edge, beside + tall},
        {cx - 0.5f * wide, last, cx + 0.5f * wide, last + tall},
        {cx - 0.5f * wide, foot - gap - tall, cx + 0.5f * wide, foot - gap},
    };
    for (const HudBox& b : spots) {
        bool clear = b.x0 >= edge && b.x1 <= w - edge && b.y0 >= 0.0f && b.y1 <= h && !b.meets(aim) && (on_notes || !b.meets(note)) && !b.meets(lines) && !b.meets(narrow);
        for (const HudBox& o : buttons) clear = clear && !b.meets(o);
        if (below) *below = &b == spots;
        if (clear) return b;
    }
    if (below) *below = false;
    return {}; // No room: it is not drawn
}

} // namespace sb
