#pragma once

#include "sandbox_app.h"

namespace sb {

// Draws the Advanced Aim Trainer configuration & launch tab inside the Tuning Panel.
void draw_trainer_tab(SandboxApp& app);

// Draws optional live overlays (crosshair trail + minimal live metric strip) during runs,
// as well as the Post-Run Report and Trends & Settings A/B Compare windows when open.
void draw_trainer_overlays_and_windows(SandboxApp& app, int win_w, int win_h);

} // namespace sb
