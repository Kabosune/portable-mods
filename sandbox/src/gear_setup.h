#pragma once
// What a player can set for the two-hook flight, next to its presets. Maneuver Gear and Double Grapple each have
// their own, so neither changes the other. The sound volume, times and records are not part of it.

#include "double_grapple.h"

namespace sb {

struct GearSetup {
    int         preset = 0; // mg_preset_id_t
    mg_params_t params = [] { mg_params_t p; mg_params_defaults(MG_PRESET_FLOW, &p); return p; }();
    bool  touch_easy = true, show_markers = true, first_person = false, auto_hooks = false, cables_pass = true, hooks_let_go = false;
    bool  release_cue = true, smoke = true, cable_marks = true;
    bool  course = false;
    float auto_look = MG_AUTO_LOOK, hook_steer = 0.0f, air_control = 1.0f, cable_control = 1.0f, fall_brake = 0.0f, cable_bounce = 0.0f;
    float camera_strength = 0.5f, wind_lines = 0.5f;
    int   style = 2; // ga_style_t
};

} // namespace sb
