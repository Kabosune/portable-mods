#pragma once
// What a player can set for the two-hook flight, next to its presets. Maneuver Gear and Maneuver Gear Classic
// each have their own, records included, so neither changes the other. Only the sound volume is shared.

#include "gear_moves.h"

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
    bool  hit_pause = true;
    float course_best[2] = {};                  // s, by hand and with automatic hooks; 0 = none yet
    float dummies_best[2][MG_PRESET_COUNT] = {}; // s, the same for each preset
    float carts_best[2][MG_PRESET_COUNT] = {};   // and for the moving carts
    float aimed_best[2][2][MG_PRESET_COUNT] = {}; // Both once more, with machine aim
    float walkers_best[2][2][MG_PRESET_COUNT] = {}; // The tall walkers', without and with machine aim
    float chase_best[2][2][MG_PRESET_COUNT] = {};   // The same for the chase by car
    bool  flow = true;                            // The flow score. Classic has none
    int   flow_best[3][2][MG_PRESET_COUNT] = {};  // Free flight, the rounds with training machines, and the chase by car, by hand and with automatic hooks
};

} // namespace sb
