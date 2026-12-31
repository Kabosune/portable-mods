#pragma once

#include "sandbox_app.h"

namespace sb {

void draw_lesson_hud(const SandboxApp& app, int win_w, int win_h);  // while trying: prompts, timeline, what the last try was
inline constexpr int kLessonTab = 13;
void draw_lesson_list(SandboxApp& app);                             // the Lessons tab of the main menu
void draw_lesson_panel(SandboxApp& app, int win_w, int win_h);      // the demos with their buttons, and the pause while trying

// The player's own button for it, on the keyboard (0), a controller (1) or the touch screen (2)
std::string lesson_key_label(const SandboxApp& app, LessonKey key, int device);

} // namespace sb
