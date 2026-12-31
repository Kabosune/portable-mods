#pragma once

#include "sandbox_app.h"

namespace sb {

// Distance, speed, time and grapple charges while running; the result after a run.
void draw_parkour_hud(const SandboxApp& app, int win_w, int win_h);

// Start and pause menu. Shown instead of the Tuning Panel while parkour is on.
// One row of a menu: a label and buttons, one of them chosen. True when that changed
bool choice_row(const char* label, float label_w, const char* const* names, int count, int& value, float keep_free = 0.0f);
void draw_parkour_menu(SandboxApp& app, int win_w, int win_h);

} // namespace sb
