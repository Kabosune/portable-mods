// Maneuver Gear in the real sandbox: SandboxApp + Jolt + the practice town. Its movement on its own is tested in
// mods/maneuver-gear/core and the flight it shares with Classic in gear_classic_mode_test; this is about what it adds.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#define FL_PILOT_ONLY
#include "chase_pilot.h"
#include "practice_town.h"
#include "sandbox_app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

namespace {

using namespace sb;

int g_pass = 0;
int g_fail = 0;

#define CHECK(cond, ...)                                          \
    do {                                                          \
        const bool ok_ = (cond);                                  \
        ok_ ? ++g_pass : ++g_fail;                                \
        std::printf(ok_ ? "[PASS] " : "[FAIL] ");                 \
        std::printf(__VA_ARGS__);                                 \
        std::printf("\n");                                        \
    } while (0)

struct Seen { int boosts = 0, jumps = 0, skids = 0, hook_outs = 0, edges = 0, tows = 0, tow_outs = 0; float up = -99.0f; };

void frames(SandboxApp& app, const InputFrame& in, int n, Seen* seen = nullptr, float dt = 1.0f / 60.0f) {
    for (int i = 0; i < n; ++i) {
        app.step_frame(in, dt);
        if (!seen) continue;
        const uint32_t e = app.gear.rush_events;
        seen->boosts += (e & GM_EVENT_TAP_BOOST) != 0;
        seen->jumps += (e & GM_EVENT_RUSH_JUMP) != 0;
        seen->skids += (e & GM_EVENT_SKID) != 0;
        seen->hook_outs += (e & GM_EVENT_HOOK_OUT) != 0;
        seen->edges += (e & GM_EVENT_EDGE) != 0;
        seen->tows += (e & GM_EVENT_TOW) != 0;
        seen->tow_outs += (e & GM_EVENT_TOW_OUT) != 0;
        seen->up = std::max(seen->up, app.gear.state.vel[2]);
    }
}

float flat(const SandboxApp& app) { return std::hypot(app.gear.state.vel[0], app.gear.state.vel[1]); }

// Somewhere in the town, already moving north
void place(SandboxApp& app, Vec3 where, float ahead, float up) {
    app.reset_player();
    app.physics.teleport_player(where);
    app.gear.feet = where;
    app.gear.on_floor = false;
    app.gear.state.vel[0] = 0.0f;
    app.gear.state.vel[1] = ahead;
    app.gear.state.vel[2] = up;
    app.cam_yaw_rad = app.cam_pitch_rad = 0.0f;
}

const Vec3 kAvenue = kGearTown + Vec3{0.0f, -230.0f, 3.0f}; // Above the street, with all of it ahead

void test_enter(SandboxApp& app) {
    frames(app, {}, 5);
    const Vec3 spot = app.player_char.feet_pos;
    app.toggle_gear_mode();
    CHECK(app.gear.active && !app.gear.classic && length(app.gear.feet - kGearSpawn) < 1.0f, "Maneuver Gear starts on the roof");
    app.toggle_gear_mode();
    CHECK(!app.gear.active && length(app.player_char.feet_pos - spot) < 0.2f, "and leaves, back to where the player was");
    app.toggle_gear_mode(true);
    CHECK(app.gear.active && app.gear.classic, "Classic still starts");
    app.toggle_gear_mode();
    app.toggle_gear_mode();
    CHECK(app.gear.active && !app.gear.classic, "and the next start is Maneuver Gear again");
    app.toggle_rope_mode();
    CHECK(app.rope.active && !app.gear.active, "Rope Swing replaces it");
    app.toggle_rope_mode();
    app.toggle_gear_mode();
    app.teleport(TeleportId::HubSpawn);
    CHECK(!app.gear.active, "so does a teleport");
}

void test_places(SandboxApp& app) {
    app.train_gear(true);
    CHECK(app.gear.active && !app.gear.classic && app.gear.dummies.on, "the training dummies start");
    app.open_gear(true);
    CHECK(app.gear.active && !app.gear.classic && app.gear.course, "so does the obstacle course");
    app.gear.course_best[0] = 50.0f;
    app.gear.dummies.best[0][MG_PRESET_FLOW] = 40.0f;
    app.open_gear(false, true);
    CHECK(app.gear.classic && !app.gear.course && app.gear.course_best[0] == 0.0f && app.gear.dummies.best[0][MG_PRESET_FLOW] == 0.0f, "Classic has records of its own");
    app.open_gear(false);
    CHECK(!app.gear.classic && app.gear.course_best[0] == 50.0f && app.gear.dummies.best[0][MG_PRESET_FLOW] == 40.0f, "and leaves these alone");
    app.gear.course_best[0] = app.gear.dummies.best[0][MG_PRESET_FLOW] = 0.0f;
    app.toggle_gear_mode();
}

void test_tap(SandboxApp& app) {
    app.touch_controls_enabled = false;
    app.toggle_gear_mode();
    struct Input { const char* name; InputFrame in; };
    Input inputs[4] = {{"left mouse", {}}, {"right mouse", {}}, {"LT", {}}, {"Y, both hooks", {}}};
    inputs[0].in.fire_held = true;
    inputs[1].in.ads_held = true;
    inputs[2].in.left_trigger = 1.0f;
    inputs[2].in.ads_held = true;
    inputs[3].in.gp_north = true;
    for (const Input& input : inputs) for (const bool tap : {true, false}) {
        place(app, kGearSpawn + Vec3{0.0f, 40.0f, 5.0f}, 20.0f, -5.0f);
        frames(app, {}, 8);
        app.gear.caught = 0;
        Seen seen;
        frames(app, input.in, tap ? 5 : 40, &seen);
        frames(app, {}, 20, &seen);
        if (tap) CHECK(app.gear.caught >= 1 && seen.boosts == 1 && seen.up > 12.0f && seen.up < 13.5f, "%s: a tap boosts once (%.1f m/s up)", input.name, seen.up);
        else CHECK(app.gear.caught >= 1 && seen.boosts == 0, "%s: a hold does not", input.name);
    }
    const float push = app.gear.moves.tap_push;
    for (const Input& input : inputs) for (const bool back : {false, true}) { // The push ahead, against the same tap without it
        float speed[2];
        for (const int on : {0, 1}) {
            app.gear.moves.tap_push = on ? push : 0.0f;
            place(app, kGearSpawn + Vec3{0.0f, 40.0f, 5.0f}, back ? -20.0f : 20.0f, -5.0f);
            frames(app, {}, 8);
            Seen seen;
            frames(app, input.in, 5);
            for (int i = 0; i < 20 && !seen.boosts; ++i) frames(app, {}, 1, &seen);
            speed[on] = seen.boosts ? flat(app) : -1.0f;
        }
        CHECK(speed[0] > 0.0f && std::fabs(speed[1] - speed[0] - (back ? 0.0f : push)) < 0.5f, "%s, %s: %.1f m/s, %.1f without the push", input.name, back ? "looking back" : "ahead", speed[1], speed[0]);
    }
    app.toggle_gear_mode();

    app.toggle_gear_mode(true);
    place(app, kGearSpawn + Vec3{0.0f, 40.0f, 5.0f}, 20.0f, -5.0f);
    frames(app, {}, 8);
    Seen seen;
    frames(app, inputs[0].in, 5, &seen);
    frames(app, {}, 20, &seen);
    CHECK(seen.boosts == 0 && seen.up < 3.0f, "Classic has no tap boost");
    app.toggle_gear_mode();
}

// A real controller, so that the way from its buttons is tested as well
void pad(SandboxApp& app, uint32_t buttons, int n = 1) {
    app.input.push_webhid_gamepad(0, 0, 0, 0, 0, 0, buttons);
    for (int i = 0; i < n; ++i) app.step_frame(1.0f / 60.0f, true);
}

void test_pad(SandboxApp& app) {
    app.touch_controls_enabled = false;
    app.ui_open = false;
    app.input.set_webhid_connected(true, 0);
    GearMode& gear = app.gear;
    const auto up = [&] { pad(app, 0, 3); place(app, kGearSpawn + Vec3{0.0f, 40.0f, 60.0f}, 10.0f, 0.0f); pad(app, 0, 3); };

    // In with L3 + D-pad Down, with all the others down as well
    pad(app, 0, 3);
    const uint32_t held = kWebHidBtnLeftStick | kWebHidBtnEast | kWebHidBtnWest;
    pad(app, held, 2);
    pad(app, held | kWebHidBtnDpadDown, 1);
    CHECK(gear.active && !gear.classic, "L3 + D-pad Down starts it");
    const float tank = gear.state.gas;
    pad(app, held, 30);
    CHECK(gear.state.gas >= tank && !gear.state.gas_on, "B held since before is no gas");
    app.train_gear(true);
    pad(app, held, 10);
    CHECK(gear.dummies.run.slashes == 0, "and X no slash");

    // Slash
    const struct { const char* name; uint32_t button; int slashes; } slash[] = {{"X", kWebHidBtnWest, 1}, {"L3", kWebHidBtnLeftStick, 0}, {"D-pad Left", kWebHidBtnDpadLeft, 0}, {"B", kWebHidBtnEast, 0}};
    for (const auto& b : slash) {
        up();
        const int before = gear.dummies.run.slashes;
        const float gas = gear.state.gas;
        pad(app, b.button, 40);
        CHECK(gear.dummies.run.slashes - before == b.slashes, "%s: %d slashes", b.name, gear.dummies.run.slashes - before);
        if (b.slashes) CHECK(gear.state.gas >= gas, "and burns no gas");
    }
    app.open_gear(false);
    up();
    pad(app, kWebHidBtnWest, 20);
    CHECK(gear.state.gas == gear.params.gas_tank && gear.anim.slash <= 0.0f, "without targets X does nothing");

    // Gas, and letting cable out
    for (const uint32_t b : {kWebHidBtnEast, kWebHidBtnLeftShoulder}) {
        up();
        pad(app, b, 30);
        CHECK(gear.state.gas < gear.params.gas_tank - 0.3f, "%s is gas", b == kWebHidBtnEast ? "B" : "LB");
    }
    float fall[3];
    for (int i = 0; i < 3; ++i) { // Diving falls faster
        up();
        pad(app, i == 0 ? 0u : i == 1 ? kWebHidBtnRightStick : kWebHidBtnLeftStick, 40);
        fall[i] = gear.state.vel[2];
    }
    CHECK(fall[1] < fall[0] - 3.0f && fall[2] == fall[0], "R3 dives, L3 does not (%.1f, %.1f, %.1f m/s)", fall[0], fall[1], fall[2]);

    // Behind a menu that has the controller B means back. It is no gas afterwards either, until it is pressed again
    up();
    app.ui_open = app.controller_ui_focus = true;
    pad(app, 0, 2);
    pad(app, kWebHidBtnEast, 5);
    app.ui_open = app.controller_ui_focus = false;
    pad(app, kWebHidBtnEast, 20);
    CHECK(gear.state.gas == gear.params.gas_tank, "B in a menu is no gas after it");
    pad(app, 0, 2);
    pad(app, kWebHidBtnEast, 20);
    CHECK(gear.state.gas < gear.params.gas_tank - 0.2f, "pressed again it is");

    // Out with B down: no crouch on the other side
    pad(app, kWebHidBtnEast | kWebHidBtnDpadUp, 1);
    pad(app, kWebHidBtnEast, 20);
    CHECK(!gear.active && !app.player_char.crouching, "left with B down: standing");
    pad(app, 0, 5);
    pad(app, kWebHidBtnEast, 20);
    CHECK(app.player_char.crouching, "pressed again B crouches there");
    pad(app, 0, 20);

    // Classic keeps its own
    app.toggle_gear_mode(true);
    up();
    pad(app, kWebHidBtnWest, 30);
    CHECK(gear.classic && gear.state.gas < gear.params.gas_tank - 0.3f, "Classic: X is gas");
    up();
    pad(app, kWebHidBtnEast, 40);
    CHECK(gear.state.gas == gear.params.gas_tank && gear.state.vel[2] < fall[0] - 3.0f, "Classic: B dives");
    app.toggle_gear_mode();
    pad(app, 0, 5);
    app.input.set_webhid_connected(false, 0);
}

void test_touch(SandboxApp& app) {
    app.touch_controls_enabled = true;
    app.touch.set_viewport(844, 390);
    app.toggle_gear_mode();
    frames(app, {}, 12);
    place(app, kGearSpawn + Vec3{0.0f, 40.0f, 5.0f}, 20.0f, 0.0f);
    frames(app, {}, 4);
    float x = 0, y = 0;
    Seen seen;
    for (int i = 0; i < 2; ++i) {
        CHECK(app.touch.slot_screen_center(TouchControlSlot::HookLeft, x, y) && app.touch.on_finger_down(1, x, y), "Hook L is there");
        frames(app, {}, 5, &seen);
        app.touch.on_finger_up(1);
        frames(app, {}, 5, &seen);
    }
    CHECK(seen.boosts == 1 && !app.gear.state.hook[0].wants, "a double tap on the screen boosts (%.1f m/s up)", seen.up);

    place(app, kAvenue, 30.0f, -5.0f); // Tap Jump at every landing
    seen = {};
    float slowest = 99.0f;
    for (int i = 0; i < 300; ++i) {
        const bool near_floor = app.gear.state.vel[2] < 0.0f && app.gear.feet.z < 0.8f;
        if (near_floor && app.touch.active_finger_count() == 0) {
            app.touch.slot_screen_center(TouchControlSlot::GearJump, x, y);
            app.touch.on_finger_down(2, x, y);
        } else if (!near_floor) {
            app.touch.on_finger_up(2);
        }
        frames(app, {}, 1, &seen);
        slowest = std::min(slowest, flat(app));
    }
    app.touch.on_finger_up(2);
    CHECK(seen.jumps >= 6 && slowest > 28.5f, "tapping Jump at each landing keeps the speed (%d jumps, never below %.1f)", seen.jumps, slowest);
    app.toggle_gear_mode();
    app.touch_controls_enabled = false;
}

void test_rush(SandboxApp& app) {
    app.toggle_gear_mode();
    app.gear.moves.tow_on = 0; // An empty street: running into a vehicle costs speed
    for (const float fps : {30.0f, 60.0f, 144.0f}) for (const bool hold : {false, true}) {
        place(app, kAvenue, 30.0f, -5.0f);
        Seen seen;
        float slowest = 99.0f;
        bool was_low = false;
        for (int i = 0; i < static_cast<int>(6.0f * fps); ++i) {
            InputFrame in{};
            in.move_forward = 1.0f;
            const bool low = app.gear.state.vel[2] < 0.0f && app.gear.feet.z < 0.6f; // A little before touchdown, and up again at once
            in.jump_pressed = hold ? i == 0 : low && !was_low;
            in.jump_held = hold || in.jump_pressed;
            was_low = low;
            frames(app, in, 1, &seen, 1.0f / fps);
            slowest = std::min(slowest, flat(app));
        }
        CHECK(seen.jumps >= 7 && app.gear.rush.chain == seen.jumps && slowest > 28.5f, "%.0f fps, %s: %d jumps along the street, 30 m/s never falls below %.1f", fps, hold ? "held" : "tapped early", seen.jumps, slowest);
    }
    for (const float fps : {30.0f, 60.0f, 144.0f}) {
        place(app, kAvenue, 30.0f, -5.0f);
        InputFrame in{};
        in.move_forward = 1.0f;
        Seen seen;
        for (int i = 0; i < 200 && !seen.skids; ++i) frames(app, in, 1, &seen, 1.0f / fps);
        const float landed = flat(app);
        frames(app, in, static_cast<int>(0.5f * fps), &seen, 1.0f / fps);
        const float half = flat(app);
        frames(app, in, static_cast<int>(1.0f * fps), &seen, 1.0f / fps);
        CHECK(landed > 28.5f && half < 0.6f * landed && half > 0.4f * landed && std::fabs(flat(app) - app.gear.params.run_speed) < 0.3f && seen.jumps == 0,
              "%.0f fps: without a jump it skids down to a run (%.1f, %.1f, %.1f)", fps, landed, half, flat(app));
    }
    { // Out of the skid with a hook
        place(app, kAvenue, 30.0f, -5.0f);
        InputFrame in{};
        in.move_forward = 1.0f;
        Seen seen;
        for (int i = 0; i < 200 && !seen.skids; ++i) frames(app, in, 1, &seen);
        const float landed = flat(app);
        in.fire_held = true;
        for (int i = 0; i < 40 && !seen.hook_outs; ++i) frames(app, in, 1, &seen);
        CHECK(seen.hook_outs == 1 && flat(app) > 0.95f * landed, "a hook takes the speed along (%.1f -> %.1f)", landed, flat(app));
        frames(app, in, 15, &seen);
        CHECK(app.gear.state.phase == MG_CABLE && app.gear.feet.z > 0.2f, "and lifts off");
    }
    app.gear.moves.tow_on = 1;
    app.toggle_gear_mode();
}

// Hook the wall of a tower, let go in front of it, and end up on its roof: with every kind of button
void test_edge(SandboxApp& app) {
    static pt_box_t box[PT_MAX_BOXES];
    const int boxes = pt_build(box);
    int tower = -1;
    for (int i = 0; i + 1 < boxes && tower < 0; ++i) // One with a flat roof
        if (box[i].kind == PT_TOWER && box[i].half[0] > 9.0f && box[i + 1].kind == PT_TRIM && (i + 2 == boxes || box[i + 2].center[0] != box[i].center[0] || box[i + 2].center[1] != box[i].center[1])) tower = i;
    CHECK(tower >= 0, "a tower with a flat roof");
    if (tower < 0) return;
    const pt_box_t& t = box[tower];
    const float top = 2.0f * t.half[2] + 0.7f, face = kGearTown.y + t.center[1] - t.half[1];
    const Vec3 start{kGearTown.x + t.center[0], face - 14.0f, top - 6.0f};

    enum Way { Mouse, Pad, Touch, Off, OldGear };
    const char* names[] = {"left mouse", "RT", "touch", "turned off", "Classic"};
    for (const Way way : {Mouse, Pad, Touch, Off, OldGear}) for (const float fps : {30.0f, 60.0f, 144.0f}) {
        app.touch_controls_enabled = way == Touch;
        if (way == Touch) app.touch.set_viewport(844, 390);
        app.toggle_gear_mode(way == OldGear);
        app.gear.moves.edge_on = way != Off;
        frames(app, {}, 12);
        place(app, start - Vec3{0.0f, way == Touch ? 10.0f : 0.0f, 0.0f}, 16.0f, 6.0f); // Its cables reel by themselves: faster there
        InputFrame none{}, in{};
        none.move_forward = in.move_forward = 1.0f;
        if (way == Pad) in.right_trigger = 1.0f;
        if (way != Pad && way != Touch) in.fire_held = true;
        const int hold = static_cast<int>(0.55f * fps), tap = std::max(2, static_cast<int>(0.06f * fps));
        Seen seen;
        float x = 0, y = 0;
        app.gear.caught = 0;
        if (way == Touch) { // One tap hooks, a later one lets go
            app.touch.slot_screen_center(TouchControlSlot::HookRight, x, y);
            app.touch.on_finger_down(1, x, y);
            frames(app, none, tap, &seen, 1.0f / fps);
            app.touch.on_finger_up(1);
            frames(app, none, hold, &seen, 1.0f / fps);
            app.touch.on_finger_down(1, x, y);
            frames(app, none, tap, &seen, 1.0f / fps);
            app.touch.on_finger_up(1);
        } else {
            frames(app, in, hold, &seen, 1.0f / fps);
        }
        float over = 0.0f; // Speed above the roof
        for (int i = 0; i < static_cast<int>(1.6f * fps); ++i) {
            frames(app, none, 1, &seen, 1.0f / fps);
            if (over == 0.0f && app.gear.feet.z > top - 0.1f && app.gear.feet.y > face + 2.0f) over = flat(app);
        }
        if (way < Off) CHECK(app.gear.caught >= 1 && seen.edges == 1 && (way == Touch || app.gear.feet.z > top - 0.3f) && over > 17.0f, "%s, %.0f fps: over the edge and across the roof (%.1f m/s)", names[way], fps, over);
        else CHECK(app.gear.caught >= 1 && seen.edges == 0 && app.gear.feet.z < top - 0.5f, "%s, %.0f fps: no launch", names[way], fps);
        app.gear.moves.edge_on = 1;
        app.toggle_gear_mode();
    }
    app.touch_controls_enabled = false;
}

// The same flight with and without tricks: to the bit
void test_tricks(SandboxApp& app) {
    app.toggle_gear_mode();
    Vec3 end[2]{};
    int  flips[2]{};
    for (const int on : {0, 1}) {
        app.gear.moves.trick_on = on;
        frames(app, {}, 5); // No button is down from before
        place(app, kGearSpawn + Vec3{0.0f, 40.0f, 25.0f}, 25.0f, 5.0f);
        bool was = false;
        for (int i = 0; i < 1200; ++i) {
            InputFrame in{};
            in.move_forward = 1.0f;
            in.fire_held = i % 120 < 45;
            in.ads_held = i % 120 >= 60 && i % 120 < 105;
            in.gp_rb = true;
            frames(app, in, 1);
            const bool flip = app.gear.anim.mode == GA_FLIP;
            flips[on] += flip && !was;
            was = flip;
        }
        end[on] = app.gear.feet;
    }
    CHECK(length(end[1] - end[0]) == 0.0f, "tricks never change the flight (%.3f m apart)", length(end[1] - end[0]));
    CHECK(flips[1] >= 4 && flips[1] > flips[0], "letting go shows them (%d, %d with them off)", flips[1], flips[0]);
    app.gear.moves.trick_on = 1;
    app.toggle_gear_mode();
    app.toggle_gear_mode(true);
    frames(app, {}, 2);
    CHECK(!app.gear.anim.tricks, "Classic keeps its flips");
    app.toggle_gear_mode();
}

// Behind a vehicle on the avenue, for every kind of button: hook it, be towed, and jump off
void test_tow(SandboxApp& app) {
    enum Way { Mouse, Pad, Both, Touch };
    const char* names[] = {"right mouse", "RT", "Y, both hooks", "touch"};
    const auto behind = [&](float back) { // The player on the street, `back` m behind one that drives north in the south of the avenue
        frames(app, {}, 2);
        int best = -1;
        for (size_t i = 0; i < app.gear.traffic.list.size(); ++i) {
            const gm_vehicle_t& v = app.gear.traffic.list[i];
            if (std::fabs(v.pos[0] - 4.0f) < 0.1f && v.yaw == 0.0f && (best < 0 || v.pos[1] < app.gear.traffic.list[static_cast<size_t>(best)].pos[1])) best = static_cast<int>(i);
        }
        if (best < 0) return 0;
        const gm_vehicle_t v = app.gear.traffic.list[static_cast<size_t>(best)];
        place(app, Vec3{v.pos[0], v.pos[1] - back, 0.05f}, 0.0f, 0.0f);
        return v.id;
    };
    for (const Way way : {Mouse, Pad, Both, Touch}) for (const float fps : {30.0f, 60.0f, 144.0f}) {
        app.touch_controls_enabled = way == Touch;
        if (way == Touch) app.touch.set_viewport(844, 390);
        app.toggle_gear_mode();
        frames(app, {}, 12);
        const int id = behind(18.0f);
        InputFrame none{}, in{};
        if (way == Mouse) in.ads_held = true;
        if (way == Pad) in.right_trigger = 1.0f;
        if (way == Both) in.gp_north = true;
        Seen seen;
        float x = 0, y = 0;
        const int tap = std::max(2, static_cast<int>(0.06f * fps));
        frames(app, none, 2, &seen, 1.0f / fps);
        CHECK(id && app.gear.traffic.list.size() == 40 && app.gear.rush.aim_vehicle == id, "%s, %.0f fps: vehicle %d is in the crosshair", names[way], fps, id);
        if (way == Touch) {
            app.touch.slot_screen_center(TouchControlSlot::HookRight, x, y);
            app.touch.on_finger_down(1, x, y);
            frames(app, in, tap, &seen, 1.0f / fps);
            app.touch.on_finger_up(1);
        }
        frames(app, in, static_cast<int>(3.0f * fps), &seen, 1.0f / fps);
        const float towed = flat(app);
        CHECK(seen.tows == 1 && app.gear.rush.towed_by == id && std::fabs(towed - 20.0f) < 1.0f && app.gear.on_floor && app.gear.anim.mode == GA_SLIDE, "it tows the player in a skid (%.1f m/s)", towed);
        if (way == Touch) {
            app.touch.slot_screen_center(TouchControlSlot::GearJump, x, y);
            app.touch.on_finger_down(2, x, y);
        } else {
            in.jump_pressed = in.jump_held = true;
        }
        frames(app, in, 1, &seen, 1.0f / fps);
        in.jump_pressed = in.jump_held = false;
        frames(app, in, tap, &seen, 1.0f / fps);
        app.touch.on_finger_up(2);
        CHECK(seen.tow_outs == 1 && seen.jumps == 1 && !app.gear.rush.towed_by && app.gear.state.vel[2] > 2.0f && flat(app) > 19.0f, "and a jump leaves with the speed (%.1f m/s, up %.1f)", flat(app), app.gear.state.vel[2]);
        app.toggle_gear_mode();
    }
    app.touch_controls_enabled = false;

    // A tap on it, twice where a tap holds on: up and forward off it, and no tow
    const int mode = app.gear.params.hook_mode;
    for (const int hooks : {static_cast<int>(MG_HOOKS_HOLD), static_cast<int>(MG_HOOKS_TOGGLE), static_cast<int>(MG_HOOKS_EITHER)}) for (const Way way : {Mouse, Pad, Both, Touch}) for (const float fps : {30.0f, 60.0f, 144.0f}) {
        app.touch_controls_enabled = way == Touch;
        if (way == Touch) app.touch.set_viewport(844, 390);
        app.toggle_gear_mode();
        app.gear.params.hook_mode = hooks;
        frames(app, {}, 12);
        const int id = behind(18.0f);
        InputFrame none{}, in{};
        if (way == Mouse) in.ads_held = true;
        if (way == Pad) in.right_trigger = 1.0f;
        if (way == Both) in.gp_north = true;
        Seen seen;
        float x = 0, y = 0;
        const int tap = std::max(2, static_cast<int>(0.06f * fps));
        frames(app, none, 2, &seen, 1.0f / fps);
        const bool aimed = app.gear.rush.aim_vehicle == id;
        for (int n = 0; n < (way == Touch || hooks != MG_HOOKS_HOLD ? 2 : 1) && !seen.boosts; ++n) {
            app.touch.slot_screen_center(TouchControlSlot::HookRight, x, y);
            if (way == Touch) app.touch.on_finger_down(1, x, y);
            frames(app, in, tap, &seen, 1.0f / fps);
            if (way == Touch) app.touch.on_finger_up(1);
            frames(app, none, tap, &seen, 1.0f / fps);
        }
        frames(app, none, static_cast<int>(0.5f * fps), &seen, 1.0f / fps);
        CHECK(id && aimed && seen.boosts == 1 && seen.up > 12.0f && seen.up < 13.5f && !app.gear.rush.towed_by && seen.tow_outs + seen.jumps + seen.edges == 0 && app.gear.feet.z > 3.0f,
              "%s, hook buttons %d, %.0f fps: a tap boosts off the vehicle (%d, %.1f m/s up, %d other launches)", names[way], hooks, fps, seen.boosts, seen.up, seen.tow_outs + seen.jumps + seen.edges);
        app.gear.params.hook_mode = mode;
        app.toggle_gear_mode();
    }
    app.touch_controls_enabled = false;

    app.toggle_gear_mode();
    behind(18.0f);
    InputFrame in{};
    in.fire_held = true;
    frames(app, in, 150);
    CHECK(app.gear.rush.towed_by != 0, "towed again");
    { // Out of it with the other hook: aim at a tower beside the avenue
        Seen seen;
        in.ads_held = true;
        app.cam_yaw_rad = -0.5f;
        app.cam_pitch_rad = 0.35f;
        frames(app, in, 30, &seen);
        CHECK(seen.tow_outs == 1 && !app.gear.rush.towed_by && app.gear.state.hook[1].phase == MG_HOOK_ATTACHED && app.gear.state.speed > 17.0f, "the other hook takes the speed up and away (%.1f m/s)", app.gear.state.speed);
    }
    behind(18.0f);
    frames(app, {}, 3);
    in = {};
    in.fire_held = true;
    frames(app, in, 150);
    CHECK(app.gear.rush.towed_by != 0, "towed once more");
    const float before = flat(app);
    app.gear.moves.tow_on = 0; // All vehicles are gone at once
    frames(app, in, 2);
    CHECK(!app.gear.rush.towed_by && app.gear.traffic.list.empty() && app.gear.state.hook[0].phase == MG_HOOK_READY && std::fabs(flat(app) - before) < 1.0f, "when the vehicle is gone the hook lets go and the speed stays (%.1f -> %.1f)", before, flat(app));
    app.gear.moves.tow_on = 1;

    // Stood in the way of the traffic for a while: shoved aside, never through a wall, the floor or out of the world
    place(app, kGearTown + Vec3{4.0f, 0.0f, 0.05f}, 0.0f, 0.0f);
    bool fine = true;
    float shoved = 0.0f;
    for (int i = 0; i < 900; ++i) {
        frames(app, {}, 1);
        shoved = std::max(shoved, flat(app));
        fine = fine && std::isfinite(app.gear.feet.x) && app.gear.feet.z > -0.2f && std::fabs(app.gear.feet.x) < 16.5f;
    }
    CHECK(fine && shoved > 5.0f, "a vehicle shoves the player aside (%.1f m/s)", shoved);
    { // From above, onto a roof
        frames(app, {}, 1);
        const gm_vehicle_t v = app.gear.traffic.list[0];
        place(app, Vec3{v.pos[0] + v.vel[0] * 0.3f, v.pos[1] + v.vel[1] * 0.3f, 2.0f * v.half[2] + 1.0f}, 0.0f, 0.0f);
        float up = 0.0f;
        for (int i = 0; i < 40; ++i) {
            frames(app, {}, 1);
            up = std::max(up, app.gear.state.vel[2]);
        }
        CHECK(up > 3.0f && app.gear.feet.z > -0.1f, "landing on one is a hop (%.1f m/s up)", up);
    }
    app.toggle_gear_mode();
    app.train_gear(true);
    frames(app, {}, 2);
    CHECK(app.gear.traffic.list.empty(), "no traffic with the training dummies");
    app.open_gear(true);
    frames(app, {}, 2);
    CHECK(app.gear.traffic.list.empty(), "nor on the course");
    app.open_gear(false, true);
    if (!app.gear.active) app.toggle_gear_mode(true);
    frames(app, {}, 2);
    CHECK(app.gear.classic && !app.gear.traffic.on, "nor in Classic");
    app.toggle_gear_mode();
    app.open_gear(false);
    if (app.gear.active) app.toggle_gear_mode();
}

// Flown at a tower beside the avenue, with every kind of button, slowly and fast: jump kicks off it without a touch
void test_kick(SandboxApp& app) {
    enum Way { Keys, Pad, Touch };
    const char* names[] = {"Space", "A", "touch"};
    app.toggle_gear_mode();
    app.gear.moves.tow_on = 0;
    app.toggle_gear_mode();
    // The nearest face east of the middle of the avenue
    const auto wall = app.physics.raycast_world(kGearTown + Vec3{0.0f, 20.0f, 30.0f}, Vec3{1.0f, 0.0f, 0.0f}, 80.0f);
    CHECK(wall.hit, "a wall beside the avenue, %.1f m away", wall.distance);
    for (const Way way : {Keys, Pad, Touch}) for (const float fps : {30.0f, 60.0f, 144.0f}) for (const float speed : {4.0f, 25.0f}) for (const bool hooked : {false, true}) {
        app.touch_controls_enabled = way == Touch;
        if (way == Touch) app.touch.set_viewport(844, 390);
        app.toggle_gear_mode();
        const float gap = speed > 10.0f ? 5.0f : 2.5f;
        place(app, kGearTown + Vec3{wall.distance - gap, 20.0f, 30.0f}, 0.0f, 0.0f);
        app.cam_yaw_rad = -0.5f * kPi; // Looks at it
        InputFrame none{}, in{};
        Seen seen;
        int kicks = 0;
        const auto go = [&](const InputFrame& f, int n) {
            for (int i = 0; i < n; ++i) {
                frames(app, f, 1, &seen, 1.0f / fps);
                kicks += (app.gear.events & MG_EVENT_WALL_KICK) != 0;
            }
        };
        if (hooked) { // Hooked to it first, then the same flight
            none.ads_held = in.ads_held = way != Touch;
            place(app, kGearTown + Vec3{wall.distance - 12.0f, 10.0f, 30.0f}, 0.0f, 0.0f);
            app.cam_yaw_rad = -0.8f;
            go({}, 2);
            float x = 0, y = 0;
            if (way == Touch) {
                app.touch.slot_screen_center(TouchControlSlot::HookRight, x, y);
                app.touch.on_finger_down(1, x, y);
                go(none, 2);
                app.touch.on_finger_up(1);
            }
            go(none, static_cast<int>(0.35f * fps));
            CHECK(app.gear.state.hook[1].phase == MG_HOOK_ATTACHED, "hooked to it");
            app.gear.feet = kGearTown + Vec3{wall.distance - gap, 20.0f, 30.0f}; // Back again, with the hook still in the wall
            app.physics.teleport_player(app.gear.feet);
            app.cam_yaw_rad = -0.5f * kPi;
            kicks = 0;
        }
        app.gear.state.vel[0] = speed;
        app.gear.state.vel[1] = 12.0f;
        app.gear.state.vel[2] = 0.0f;
        for (int i = 0; i < static_cast<int>(1.5f * fps) && !app.gear.kick_ready(); ++i) go(none, 1);
        const bool ready = app.gear.kick_ready();
        const float along = app.gear.state.vel[1], off = wall.distance + kGearTown.x - app.gear.feet.x;
        bool lit = true;
        if (way == Touch) {
            go(none, 1);
            lit = false;
            tc_draw_list_t list{};
            app.touch.build_draw_list(&list);
            for (int i = 0; i < list.count; ++i) lit = lit || (list.items[i].action == TC_ACTION_JUMP && !std::strcmp(list.items[i].label, "Kick"));
            float x = 0, y = 0;
            app.touch.slot_screen_center(TouchControlSlot::GearJump, x, y);
            app.touch.on_finger_down(2, x, y);
            go(in, std::max(1, static_cast<int>(0.08f * fps)));
            app.touch.on_finger_up(2);
        } else {
            in.jump_pressed = in.jump_held = true;
            if (way == Pad) in.gp_south = true;
            go(in, 1);
            in.jump_pressed = false;
            go(in, static_cast<int>(0.06f * fps));
            in.jump_held = in.gp_south = false;
        }
        go(in, 2);
        CHECK(ready && lit && kicks == 1 && app.gear.state.vel[0] < -7.0f && app.gear.state.vel[1] > along - 2.0f && app.gear.state.hook[1].phase != MG_HOOK_ATTACHED,
              "%s, %.0f fps, %.0f m/s%s: kicks off from %.1f m (ready %d, lit %d, %d kicks, %.1f m/s away, along %.1f -> %.1f)", names[way], fps, speed, hooked ? ", hooked" : "", off, ready, lit, kicks,
              -app.gear.state.vel[0], along, app.gear.state.vel[1]);
        app.toggle_gear_mode();
        app.touch.on_finger_up(1);
        app.touch.on_finger_up(2);
    }
    app.touch_controls_enabled = false;
    app.toggle_gear_mode();
    app.gear.moves.tow_on = 1;
    app.toggle_gear_mode();
}

void test_camera(SandboxApp& app) {
    app.toggle_gear_mode();
    frames(app, {}, 60);
    const auto look = [&](float& fovy) {
        Vec3 eye{};
        app.gear.camera(camera_basis_from_yaw_pitch(app.cam_yaw_rad, app.cam_pitch_rad).forward, 60.0f, eye, fovy);
        return eye - app.gear.feet;
    };
    float fovy = 0.0f, other = 0.0f;
    const Vec3 on_foot = look(fovy);
    app.gear.moves.camera_on = 0;
    CHECK(length(on_foot - look(other)) < 0.05f && std::fabs(fovy - other) < 0.5f, "on foot both cameras are the same");
    app.gear.moves.camera_on = 1;

    // Hooks in and out as fast as a player can, alternating and together: no jumps from frame to frame
    place(app, kGearSpawn + Vec3{0.0f, 40.0f, 30.0f}, 30.0f, 5.0f);
    app.gear.fx.camera_strength = 0.0f; // Landing and wall nudges are the gear's
    frames(app, {}, 30);
    Vec3 was{};
    float quickest = 0.0f, widest = 0.0f, furthest = 0.0f;
    for (int i = 0; i < 400; ++i) {
        InputFrame in{};
        in.move_forward = 1.0f;
        in.fire_held = i % 17 < 9;
        in.ads_held = i % 23 < 12;
        in.gp_rb = true;
        frames(app, in, 1);
        const Vec3 now{app.gear.cine.back, app.gear.cine.side, app.gear.cine.up};
        if (i > 0) quickest = std::max(quickest, length(now - was) * 60.0f);
        was = now;
        look(fovy);
        widest = std::max(widest, fovy);
        furthest = std::max(furthest, length(now));
    }
    CHECK(app.gear.caught > 10 && quickest < 16.0f && furthest < 6.5f, "a storm of %d hooks: the camera moves at most %.1f m/s and %.1f m", app.gear.caught, quickest, furthest);
    CHECK(widest > 70.0f && widest < 90.0f, "and the view widens (60 to %.0f degrees)", widest);
    app.gear.fx.camera_strength = 0.5f;
    app.toggle_gear_mode();
}

void test_settings(SandboxApp& app) {
    app.toggle_gear_mode(true); // Classic
    app.gear.set_preset(MG_PRESET_HEAVY);
    app.gear.hook_steer = 0.4f;
    app.toggle_gear_mode();
    app.toggle_gear_mode();
    CHECK(app.gear.preset == MG_PRESET_FLOW && app.gear.hook_steer == 0.0f, "its settings are its own");
    app.gear.set_preset(MG_PRESET_CUSTOM);
    app.gear.params.top_speed = 60.0f;
    app.gear.air_control = 1.5f;
    app.gear.show_markers = false;
    app.gear.moves.tap_lift = 17.0f;
    app.gear.moves.rush_hold = 0;
    app.gear.moves.camera_kick = 0.25f;
    app.gear.course_best[1] = 61.0f;
    app.gear.dummies.best[0][MG_PRESET_FLOW] = 41.0f;
    app.gear.dummies.best[1][MG_PRESET_STORM] = 42.0f;
    app.gear.dummies.best_carts[0][MG_PRESET_FLOW] = 43.0f;
    app.gear.dummies.best_carts[1][MG_PRESET_HEAVY] = 44.0f;
    app.gear.dummies.best_aimed[0][0][MG_PRESET_FLOW] = 45.0f;
    app.gear.dummies.best_aimed[1][0][MG_PRESET_NIMBLE] = 46.0f;
    app.gear.dummies.best_aimed[1][1][MG_PRESET_GLIDE] = 47.0f;
    app.gear.dummies.best_walkers[0][0][MG_PRESET_FLOW] = 48.0f;
    app.gear.dummies.best_walkers[0][1][MG_PRESET_STORM] = 49.0f;
    app.gear.dummies.best_walkers[1][0][MG_PRESET_NIMBLE] = 50.0f;
    app.gear.dummies.best_chase[0][0][MG_PRESET_FLOW] = 51.0f;
    app.gear.dummies.best_chase[0][1][MG_PRESET_STORM] = 52.0f;
    app.gear.dummies.best_chase[1][0][MG_PRESET_NIMBLE] = 53.0f;
    app.gear.moves.seek_on = 0;
    app.settings_path = "gear_moves_test_settings.ini";
    CHECK(app.save_settings(), "settings save while it is active");
    app.toggle_gear_mode();
    const auto forget = [&] {
        app.gear.use_setup(false, GearSetup{});
        app.gear.use_setup(true, GearSetup{});
        gm_params_defaults(&app.gear.moves);
    };
    forget();
    CHECK(app.load_settings(false), "settings load");
    CHECK(app.gear.setup(true).preset == MG_PRESET_HEAVY && std::fabs(app.gear.setup(true).hook_steer - 0.4f) < 0.001f && app.gear.setup(true).show_markers, "Classic's survive a restart");
    CHECK(app.gear.preset == MG_PRESET_CUSTOM && app.gear.params.top_speed == 60.0f && std::fabs(app.gear.air_control - 1.5f) < 0.001f && !app.gear.show_markers &&
              app.gear.moves.tap_lift == 17.0f && !app.gear.moves.rush_hold && app.gear.moves.camera_kick == 0.25f, "and so do Maneuver Gear's");
    CHECK(app.gear.course_best[1] == 61.0f && app.gear.dummies.best[0][MG_PRESET_FLOW] == 41.0f && app.gear.dummies.best[1][MG_PRESET_STORM] == 42.0f &&
              app.gear.dummies.best_carts[0][MG_PRESET_FLOW] == 43.0f && app.gear.dummies.best_carts[1][MG_PRESET_HEAVY] == 44.0f && app.gear.setup(true).carts_best[0][MG_PRESET_FLOW] == 0.0f &&
              app.gear.dummies.best_aimed[0][0][MG_PRESET_FLOW] == 45.0f && app.gear.dummies.best_aimed[1][0][MG_PRESET_NIMBLE] == 46.0f && app.gear.dummies.best_aimed[1][1][MG_PRESET_GLIDE] == 47.0f && !app.gear.moves.seek_on &&
              app.gear.dummies.best_walkers[0][0][MG_PRESET_FLOW] == 48.0f && app.gear.dummies.best_walkers[0][1][MG_PRESET_STORM] == 49.0f && app.gear.dummies.best_walkers[1][0][MG_PRESET_NIMBLE] == 50.0f &&
              app.gear.dummies.best_chase[0][0][MG_PRESET_FLOW] == 51.0f && app.gear.dummies.best_chase[0][1][MG_PRESET_STORM] == 52.0f && app.gear.dummies.best_chase[1][0][MG_PRESET_NIMBLE] == 53.0f &&
              app.gear.setup(true).chase_best[0][0][MG_PRESET_FLOW] == 0.0f && app.gear.setup(true).walkers_best[0][0][MG_PRESET_FLOW] == 0.0f && app.gear.setup(true).course_best[1] == 0.0f, "with its records");
    { // A file from when Classic was Maneuver Gear
        std::ostringstream old;
        {
            std::ifstream file(app.settings_path);
            for (std::string line; std::getline(file, line);) if (line.rfind("maneuver_", 0) != 0) old << line << "\n";
        }
        std::ofstream file(app.settings_path); file << old.str(); file.close();
        forget();
        CHECK(app.load_settings(false) && app.gear.setup(true).preset == MG_PRESET_HEAVY && app.gear.preset == MG_PRESET_FLOW && app.gear.moves.tap_lift == 13.0f, "an older file goes to Classic, and Maneuver Gear starts fresh");
        app.gear.course_best[0] = 33.0f;
        app.gear.copy_from_classic();
        CHECK(app.gear.preset == MG_PRESET_HEAVY && std::fabs(app.gear.hook_steer - 0.4f) < 0.001f && app.gear.course_best[0] == 33.0f, "until the player copies them over");
    }
    std::remove(app.settings_path.c_str());
    forget();
}

// ---- Flow score ----

void start_clock(SandboxApp& app);
int  slash_cart(SandboxApp& app, int i, float speed, float side, float fps);

void test_flow(SandboxApp& app) {
    app.touch_controls_enabled = false;
    app.toggle_gear_mode();
    CHECK(app.gear.flow_on && app.gear.flow_shown(), "the flow score is on in free flight");
    frames(app, {}, 120);
    CHECK(app.gear.flow.score == 0, "standing on the roof brings nothing");
    InputFrame hook;
    hook.fire_held = true;
    int points[3] = {}, i = 0;
    for (const float fps : {30.0f, 60.0f, 144.0f}) { // A hook, let go, and a tap boost
        const float dt = 1.0f / fps;
        const auto wait = [&](const InputFrame& in, float seconds) { frames(app, in, static_cast<int>(seconds * fps + 0.5f), nullptr, dt); };
        place(app, kGearSpawn + Vec3{0.0f, 40.0f, 5.0f}, 20.0f, -5.0f);
        wait({}, 0.2f);
        wait(hook, 1.0f);
        CHECK(app.gear.flow.move == GF_HOOK && app.gear.flow.score > 0 && gf_combo(&app.gear.flow) == 1, "%.0f fps: a hook begins a run", fps);
        wait({}, 0.2f);
        CHECK(app.gear.flow.move == GF_RELEASE || app.gear.flow.move == GF_EDGE, "%.0f fps: letting go counts (%s)", fps, gf_move_name(app.gear.flow.move));
        wait(hook, 0.1f);
        wait({}, 0.6f);
        CHECK(app.gear.flow.move == GF_TAP, "%.0f fps: then a tap boost", fps);
        points[i++] = app.gear.flow.score;
    }
    CHECK(std::abs(points[0] - points[1]) < points[1] / 12 && std::abs(points[2] - points[1]) < points[1] / 12, "about the same points at 30, 60 and 144 fps (%d, %d, %d)", points[0], points[1], points[2]);
    CHECK(app.gear.flow_best[0][0][MG_PRESET_FLOW] == std::max({points[0], points[1], points[2]}) && app.gear.flow_best[0][1][MG_PRESET_FLOW] == 0, "the best is kept, by hand");

    app.gear.flow_save = false;
    const int was = app.gear.flow.score;
    app.gear.feet = kGearTown + Vec3{0.0f, 0.0f, -30.0f}; // Off the edge of the town
    app.physics.teleport_player(app.gear.feet);
    frames(app, {}, 2);
    CHECK(app.gear.flow.score == was && length(app.gear.feet - kGearSpawn) < 1.0f, "a fall out of the town does not end the run");
    frames(app, {}, 60 * 12);
    CHECK(app.gear.flow.score == 0 && app.gear.flow.last_score == was, "standing there does");

    app.gear.auto_hooks = true; // Automatic hooks have a best of their own
    const int by_hand = app.gear.flow_best[0][0][MG_PRESET_FLOW];
    place(app, kGearSpawn + Vec3{0.0f, 40.0f, 5.0f}, 20.0f, 0.0f);
    InputFrame ahead;
    ahead.move_forward = 1.0f;
    frames(app, ahead, 60 * 8);
    CHECK(app.gear.flow_best[0][1][MG_PRESET_FLOW] > 0 && app.gear.flow_best[0][0][MG_PRESET_FLOW] == by_hand, "automatic hooks fill their own best (%d)", app.gear.flow_best[0][1][MG_PRESET_FLOW]);
    app.gear.auto_hooks = false;

    Vec3 end[2]; // On and off, the same flight
    for (const bool on : {true, false}) {
        app.gear.flow_on = on;
        place(app, kGearSpawn + Vec3{0.0f, 40.0f, 5.0f}, 20.0f, -5.0f);
        frames(app, {}, 10);
        frames(app, hook, 60);
        frames(app, {}, 30);
        end[on] = app.gear.feet;
        CHECK((app.gear.flow.score > 0) == on, on ? "it counts when it is on" : "and not when it is off");
    }
    CHECK(length(end[0] - end[1]) == 0.0f, "and never changes the flight");
    app.gear.flow_on = true;

    app.open_gear(true);
    CHECK(!app.gear.flow_shown(), "no flow score on the course");
    app.open_gear(false, true);
    CHECK(!app.gear.flow_shown(), "nor in Classic");
    app.train_gear(true, false, true);
    CHECK(app.gear.flow_shown(), "but with the carts");
    start_clock(app);
    slash_cart(app, 0, 40.0f, 1.0f, 60.0f);
    CHECK(app.gear.flow.move == GF_SLASH && app.gear.flow.score > 0 && app.gear.flow_best[1][0][MG_PRESET_FLOW] == app.gear.flow.score, "where a hit on a plate counts, for a best of its own");
    app.open_gear(false);

    app.gear.flow_best[0][0][MG_PRESET_FLOW] = 12345678; // Saved exactly
    app.gear.flow_best[0][1][MG_PRESET_STORM] = 222;
    app.gear.flow_best[1][0][MG_PRESET_NIMBLE] = 333;
    app.gear.flow_best[1][1][MG_PRESET_PENDULUM] = 444;
    app.gear.flow_best[2][0][MG_PRESET_GLIDE] = 555;
    app.gear.flow_best[2][1][MG_PRESET_HEAVY] = 666;
    app.gear.flow_on = false;
    app.settings_path = "gear_flow_test_settings.ini";
    CHECK(app.save_settings(), "it saves");
    app.gear.use_setup(false, GearSetup{});
    CHECK(app.gear.flow_on && app.gear.flow_best[0][0][MG_PRESET_FLOW] == 0, "a fresh start has it on and no best");
    CHECK(app.load_settings(false) && !app.gear.flow_on && app.gear.flow_best[0][0][MG_PRESET_FLOW] == 12345678 && app.gear.flow_best[0][1][MG_PRESET_STORM] == 222 &&
              app.gear.flow_best[1][0][MG_PRESET_NIMBLE] == 333 && app.gear.flow_best[1][1][MG_PRESET_PENDULUM] == 444 &&
              app.gear.flow_best[2][0][MG_PRESET_GLIDE] == 555 && app.gear.flow_best[2][1][MG_PRESET_HEAVY] == 666, "the bests and the switch come back");
    app.gear.copy_from_classic();
    CHECK(!app.gear.flow_on && app.gear.flow_best[0][0][MG_PRESET_FLOW] == 12345678, "and copying Classic's settings leaves them alone");
    std::remove(app.settings_path.c_str());
    app.gear.use_setup(false, GearSetup{});
    app.toggle_gear_mode();
}

// It must find room on every screen, clear of the crosshair, the notes and the touch buttons
void test_flow_place(SandboxApp& app) {
    struct Screen { int w, h; bool touch; };
    for (const Screen sc : {Screen{844, 390, true}, Screen{640, 360, true}, Screen{568, 320, true}, Screen{390, 844, true}, Screen{360, 640, true}, Screen{1180, 820, true}, Screen{2400, 1080, true}, Screen{1920, 1080, false}, Screen{1280, 720, false}, Screen{800, 450, false}}) {
        for (const bool training : {false, true}) for (const bool automatic : {false, true}) for (const float line : {13.0f, sc.w > 1000 ? 22.0f : 15.0f}) {
            app.touch_controls_enabled = sc.touch;
            app.touch.set_viewport(sc.w, sc.h);
            app.touch.set_gear_mode(true, false, false, automatic, training);
            const float w = static_cast<float>(sc.w), h = static_cast<float>(sc.h), s = line / 13.0f, em = 0.54f * line, cx = 0.5f * w;
            const float top = sc.touch ? app.touch.top_pills_bottom_y() + 6.0f : 14.0f, half = 0.5f * em * (training ? 60.0f : 42.0f);
            const HudBox lines{cx - half, top, cx + half, top + (training ? 2.0f * line + 4.0f : line)};
            const HudBox narrow = training ? HudBox{cx - 11.0f * em, lines.y1, cx + 11.0f * em, top + 3.0f * line + 16.0f + 10.0f * s} : HudBox{};
            HudBox b;
            for (int i = 0; i < (sc.w * sc.h < 250000 ? 3 : 1) && b.x1 <= b.x0; ++i) b = flow_spot(w, h, 18.0f * em + 14.0f, i ? line + 9.0f : 2.0f * line + 14.0f, s, line, lines, narrow, h - 44.0f - 2.0f * line, 8.0f, sc.touch ? app.touch.control_boxes() : std::vector<HudBox>{}, nullptr, i == 2);
            CHECK(b.x1 > b.x0, "%dx%d%s%s, text %.0f: the flow score fits at %.0f, %.0f, %.0f high", sc.w, sc.h, training ? ", training" : "", automatic ? ", automatic" : "", line, b.x0, b.y0, b.y1 - b.y0);
        }
    }
    app.touch.set_gear_mode(false, false, false);
    app.touch_controls_enabled = false;
}

// ---- Moving carts ----

// The player beside cart i, `before` m short of passing its plate (side 1) or its shield (-1), with `speed` across it
void pass_cart(SandboxApp& app, int i, float speed, float side, float before) {
    GearMode& gear = app.gear;
    const gc_cart_t& c = gear.dummies.cart[i];
    const Vec3 out = Vec3{std::sin(c.yaw), -std::cos(c.yaw), 0.0f} * side, along{out.y, -out.x, 0.0f}, vel{c.vel[0], c.vel[1], 0.0f};
    gear.feet = kGearTown + Vec3{c.pos[0], c.pos[1], gear.dummies.cart_spec(i).height - MG_BODY_HEIGHT} + out * (gear.dummies.cart_spec(i).size + 2.0f) - along * before;
    app.physics.teleport_player(gear.feet);
    const Vec3 v = vel + along * speed;
    for (int k = 0; k < 3; ++k) gear.state.vel[k] = (&v.x)[k];
    gear.on_floor = false;
}

// Slashes as it passes. Returns the number of hits
int slash_cart(SandboxApp& app, int i, float speed, float side, float fps) {
    GearDummies& dum = app.gear.dummies;
    const float before = std::min(dum.chase ? 4.0f : 9.0f, speed * 0.4f); // In the chase the house is close on one side
    pass_cart(app, i, speed, side, before);
    const int hits = dum.hits + dum.bounces;
    float yaw = 0.0f;
    for (int f = 0; f < static_cast<int>(0.8f * fps); ++f) {
        GearFrameInput in{};
        in.slash = std::fabs(static_cast<float>(f) / fps - (before - 2.0f) / speed) < 0.06f;
        app.gear.step(app.physics, in, 1.0f / fps, yaw, 0.0f);
    }
    return dum.hits + dum.bounces - hits;
}

void start_clock(SandboxApp& app) { // Off the roof
    app.gear.feet = kGearTown + Vec3{0.0f, -290.0f, 60.0f};
    app.physics.teleport_player(app.gear.feet);
    app.gear.on_floor = false;
    frames(app, {}, 2);
}

void test_carts(SandboxApp& app) {
    GearMode& gear = app.gear;
    GearDummies& dum = gear.dummies;
    app.touch_controls_enabled = false;
    gear.set_classic(false);
    gear.set_preset(MG_PRESET_FLOW);
    app.train_gear(true, false, true);
    const float at = dum.cart[0].along;
    frames(app, {}, 60);
    CHECK(gear.active && !gear.classic && dum.on && dum.carts && dum.run.left == TC_COUNT && dum.run.time == 0.0f && dum.cart[0].along == at && length(gear.feet - kGearSpawn) < 1.0f && !gear.traffic.on,
          "the cart round starts on the roof, and waits for the player");
    std::vector<RenderBox> boxes;
    std::vector<OrientedBeam> beams;
    std::vector<RenderProp> props;
    MeshData mesh;
    gear.append_visuals(boxes, beams, props, mesh, 0.0f);
    CHECK(props.size() == 9 * TC_COUNT, "each cart is drawn with 9 parts");
    start_clock(app);
    frames(app, {}, 60);
    CHECK(dum.run.started && dum.cart[0].along > at + 1.0f, "they set off with the clock");

    // Hits: strong topples, weak wobbles, the shield rattles
    for (const float fps : {30.0f, 60.0f, 144.0f}) {
        app.train_gear(true, false, true);
        start_clock(app);
        int one = slash_cart(app, 0, 40.0f, 1.0f, fps);
        CHECK(one == 1 && dum.last.kind == GS_WEAK && dum.last.down && dum.cart[0].mood == GC_DOWN && dum.run.left == TC_COUNT - 1, "%.0f fps: a fast hit topples a cart", fps);
        for (int f = 0; f < static_cast<int>(4.0f * fps); ++f) frames(app, {}, 1, nullptr, 1.0f / fps);
        CHECK(dum.cart[0].fall > 1.1f && dum.cart[0].fall_speed == 0.0f, "and it lies on the street (%.2f rad)", dum.cart[0].fall);
        one = slash_cart(app, 5, 13.0f, 1.0f, fps);
        CHECK(one == 1 && dum.last.kind == GS_WEAK && !dum.last.down && dum.cart[5].mood == GC_DAZED && dum.health(5) < 1.0f && dum.health(5) > 0.3f, "a slow one dazes it (%.0f%% left)", 100.0f * dum.health(5));
        one = slash_cart(app, 2, 40.0f, -1.0f, fps);
        CHECK(one == 1 && dum.last.kind == GS_BOUNCE && dum.health(2) == 1.0f && dum.cart[2].mood == GC_DAZED, "the shield takes no harm, but rattles");
    }

    // Straight at each, from ahead, from behind and from the side: round it, never a crash, never faster
    for (const float fps : {30.0f, 60.0f, 144.0f}) for (int i = 0; i < TC_COUNT; ++i) for (int way = 0; way < 4; ++way) {
        app.train_gear(true, false, true);
        start_clock(app);
        const float turn = dum.cart[i].heading + 0.5f * kPi * static_cast<float>(way), v = 45.0f, before = way & 1 ? 8.0f : 24.0f;
        const Vec3 along{-std::sin(turn), std::cos(turn), 0.0f}, vel{dum.cart[i].vel[0], dum.cart[i].vel[1], 0.0f};
        gear.feet = kGearTown + Vec3{dum.cart[i].pos[0], dum.cart[i].pos[1], tc_specs[i].height - MG_BODY_HEIGHT} + vel * (before / v) - along * before;
        app.physics.teleport_player(gear.feet);
        for (int k = 0; k < 3; ++k) gear.state.vel[k] = (&along.x)[k] * v;
        gear.on_floor = false;
        float yaw = 0.0f, deep = 0.0f, slow = 1e9f, fast = 0.0f;
        for (int f = 0; f < static_cast<int>((way & 1 ? 0.3f : 0.8f) * fps); ++f) {
            gear.step(app.physics, GearFrameInput{}, 1.0f / fps, yaw, 0.0f);
            const float body[3] = {gear.feet.x - kGearTown.x, gear.feet.y - kGearTown.y, gear.feet.z + MG_BODY_HEIGHT};
            const pd_spot_t spot = dum.spot(i);
            float dir[3];
            deep = std::max(deep, pd_overlap(&spot, body, dir));
            slow = std::min(slow, std::hypot(gear.state.vel[0], gear.state.vel[1], gear.state.vel[2]));
            fast = std::max(fast, gear.state.speed);
        }
        CHECK(deep < 0.8f && slow > 0.7f * v - tc_specs[i].speed && fast < v + 3.0f, "%.0f fps, into cart %d, way %d: %.2f m deep, between %.0f and %.0f m/s", fps, i + 1, way, deep, slow, fast);
    }

    // Hooks hold on a cart and go along with it, however they are fired and whatever the vehicle setting says
    bool* keys = const_cast<bool*>(SDL_GetKeyboardState(nullptr));
    static const char* names[] = {"left mouse", "LT", "Q", "W with ESDF", "touch"};
    const KeyboardLayout layout = app.input.bindings.keyboard_layout;
    for (int way = 0; way < 5; ++way) for (const float fps : {30.0f, 60.0f, 144.0f}) {
        app.touch_controls_enabled = way == 4;
        if (way == 4) app.touch.set_viewport(844, 390);
        if (way == 3) app.input.bindings.apply_keyboard_layout(KeyboardLayout::Esdf);
        gear.moves.tow_on = way != 1;
        app.train_gear(true, false, true);
        frames(app, {}, 12);
        start_clock(app);
        const gc_cart_t& c = dum.cart[0];
        gear.feet = kGearTown + Vec3{c.pos[0], c.pos[1] - 20.0f, tc_specs[0].height - 4.0f};
        app.physics.teleport_player(gear.feet);
        gear.on_floor = false;
        for (float& v : gear.state.vel) v = 0.0f;
        app.cam_yaw_rad = 0.0f;
        app.cam_pitch_rad = 0.15f;
        InputFrame in{};
        Seen seen;
        float x = 0, y = 0;
        if (way == 0) in.fire_held = true;
        if (way == 1) { in.left_trigger = 1.0f; in.ads_held = true; }
        if (way == 2) keys[SDL_SCANCODE_Q] = true;
        if (way == 3) keys[SDL_SCANCODE_W] = true;
        if (way == 4) {
            app.touch.slot_screen_center(TouchControlSlot::HookLeft, x, y);
            app.touch.on_finger_down(1, x, y);
            frames(app, in, 3, &seen, 1.0f / fps);
            app.touch.on_finger_up(1);
        }
        frames(app, in, static_cast<int>(1.0f * fps), &seen, 1.0f / fps);
        const Vec3 hook{gear.state.hook[0].anchor[0], gear.state.hook[0].anchor[1], gear.state.hook[0].anchor[2]};
        const float from = c.pos[1];
        const bool held = gear.rush.vehicle[0] == 1 && gear.state.hook[0].phase == MG_HOOK_ATTACHED;
        frames(app, in, static_cast<int>(1.5f * fps), &seen, 1.0f / fps);
        const float went = c.pos[1] - from, along = gear.state.hook[0].anchor[1] - hook.y;
        CHECK(held && gear.rush.vehicle[0] == 1 && gear.state.hook[0].phase == MG_HOOK_ATTACHED && went > 2.0f && std::fabs(along - went) < 1.0f && !gear.rush.towed_by && seen.tows == 0,
              "%s, %.0f fps: the hook goes along with the cart (%.1f of %.1f m), and does not tow", names[way], fps, along, went);
        keys[SDL_SCANCODE_Q] = keys[SDL_SCANCODE_W] = false;
        app.input.bindings.apply_keyboard_layout(layout);
        app.touch_controls_enabled = false;
        frames(app, {}, 2);
    }
    gear.moves.tow_on = 1;

    // A whole round. Its best time is its own
    const float zero[2][MG_PRESET_COUNT] = {};
    std::copy(&zero[0][0], &zero[0][0] + 2 * MG_PRESET_COUNT, &dum.best[0][0]);
    std::copy(&zero[0][0], &zero[0][0] + 2 * MG_PRESET_COUNT, &dum.best_carts[0][0]);
    dum.best_aimed[1][0][MG_PRESET_FLOW] = 0.0f;
    gear.moves.seek_on = 0;
    app.train_gear(true, false, true);
    start_clock(app);
    for (int i = TC_COUNT - 1; i >= 0; --i) slash_cart(app, i, 40.0f, 1.0f, 60.0f); // The quick ones first, before they reach a corner
    const float time = dum.run.time;
    CHECK(dum.run.done && time > 2.0f && dum.best_carts[0][MG_PRESET_FLOW] == time && dum.best_time() == time && dum.best[0][MG_PRESET_FLOW] == 0.0f, "all down in %.1f s, a best time of its own", time);
    CHECK(!dum.aimed() && dum.best_aimed[1][0][MG_PRESET_FLOW] == 0.0f, "and not one with machine aim");
    gear.moves.seek_on = 1;
    app.train_gear(true, false, true);
    start_clock(app);
    gear.moves.seek_on = 0; // Off again on the way: the round still counts as one with it
    for (int i = TC_COUNT - 1; i >= 0; --i) slash_cart(app, i, 40.0f, 1.0f, 60.0f);
    CHECK(dum.run.done && dum.aimed() && dum.best_aimed[1][0][MG_PRESET_FLOW] == dum.run.time && dum.best_time() == dum.run.time && dum.best_carts[0][MG_PRESET_FLOW] == time, "with machine aim the best time is kept apart (%.1f s)", dum.run.time);
    dum.best_aimed[1][0][MG_PRESET_FLOW] = 0.0f;
    gear.moves.seek_on = 1;
    app.reset_player();
    CHECK(dum.carts && dum.run.left == TC_COUNT && dum.run.time == 0.0f && dum.cart[0].mood == GC_ROLL && dum.cart[0].fall == 0.0f, "restart: all roll again");
    app.train_gear(true);
    CHECK(dum.on && !dum.carts && dum.run.left == PD_COUNT, "the standing dummies are still there");
    app.train_gear(true, true, true);
    CHECK(gear.classic && dum.on && !dum.carts, "Classic has no carts");
    app.train_gear(true, false, true);
    app.open_gear(false);
    frames(app, {}, 2);
    CHECK(!dum.on && !dum.carts && gear.traffic.on, "free flight again, with its traffic");
    dum.best_carts[0][MG_PRESET_FLOW] = 0.0f;
    app.toggle_gear_mode();
}

// Machine aim: the marks and the hooks go to a cart or a standing machine beside the crosshair, with every way to press
void test_machine_aim(SandboxApp& app) {
    GearMode& gear = app.gear;
    GearDummies& dum = gear.dummies;
    bool* keys = const_cast<bool*>(SDL_GetKeyboardState(nullptr));
    static const char* names[] = {"left mouse", "both mouse buttons", "LT", "Q", "W with ESDF", "touch"};
    const KeyboardLayout layout = app.input.bindings.keyboard_layout;
    gear.set_classic(false);
    gear.set_preset(MG_PRESET_FLOW);
    const auto look_at = [&](int i, float out, float beside) { // From behind machine i, the crosshair a little beside it
        const gs_target_t& t = dum.run.target[i];
        const pd_spot_t spot = dum.spot(i);
        const Vec3 mid = kGearTown + Vec3{spot.foot[0], spot.foot[1], spot.foot[2] + spot.height};
        gear.feet = kGearTown + Vec3{t.weak[0], t.weak[1], t.weak[2] - 1.0f} + Vec3{t.out[0], t.out[1], 0.0f} * out;
        app.physics.teleport_player(gear.feet);
        gear.on_floor = false;
        for (float& v : gear.state.vel) v = 0.0f;
        const Vec3 to = mid - gear.feet;
        app.cam_yaw_rad = std::atan2(-to.x, to.y) + beside;
        app.cam_pitch_rad = 0.0f;
    };
    for (const bool carts : {false, true}) for (int way = 0; way < 6; ++way) for (const float fps : {30.0f, 60.0f, 144.0f}) {
        app.touch_controls_enabled = way == 5;
        if (way == 5) app.touch.set_viewport(844, 390);
        if (way == 4) app.input.bindings.apply_keyboard_layout(KeyboardLayout::Esdf);
        app.train_gear(true, false, carts);
        frames(app, {}, 12);
        start_clock(app);
        look_at(0, 20.0f, 0.11f);
        InputFrame in{};
        frames(app, in, 1, nullptr, 1.0f / fps);
        const bool aimed = gear.rush.aim_vehicle == 1;
        std::vector<RenderBox> boxes;
        std::vector<OrientedBeam> with, without;
        std::vector<RenderProp> props;
        MeshData mesh;
        gear.append_visuals(boxes, with, props, mesh, 0.0f);
        gear.show_markers = false;
        gear.append_visuals(boxes, without, props, mesh, 0.0f);
        gear.show_markers = true;
        float x = 0, y = 0;
        if (way == 0) in.fire_held = true;
        if (way == 1) in.fire_held = in.ads_held = true;
        if (way == 2) { in.left_trigger = 1.0f; in.ads_held = true; }
        if (way == 3) keys[SDL_SCANCODE_Q] = true;
        if (way == 4) keys[SDL_SCANCODE_W] = true;
        if (way == 5) {
            app.touch.slot_screen_center(TouchControlSlot::HookLeft, x, y);
            app.touch.on_finger_down(1, x, y);
            frames(app, in, 3, nullptr, 1.0f / fps);
            app.touch.on_finger_up(1);
        }
        frames(app, in, static_cast<int>(0.7f * fps), nullptr, 1.0f / fps);
        CHECK(aimed && with.size() >= without.size() + 8 && gear.rush.vehicle[0] == 1 && gear.state.hook[0].phase == MG_HOOK_ATTACHED && gear.rush.vehicle[1] == (way == 1 ? 1 : 0) && !gear.rush.towed_by,
              "%s, %s, %.0f fps: marked, and hooked", carts ? "cart" : "standing machine", names[way], fps);
        keys[SDL_SCANCODE_Q] = keys[SDL_SCANCODE_W] = false;
        app.input.bindings.apply_keyboard_layout(layout);
        app.touch_controls_enabled = false;
        frames(app, {}, 2);
    }
    for (const bool classic : {false, true}) { // Off, or in Classic: no such help
        gear.set_classic(classic);
        gear.moves.seek_on = classic;
        app.train_gear(true, classic, false);
        start_clock(app);
        look_at(0, 20.0f, 0.11f);
        InputFrame in{};
        in.fire_held = true;
        frames(app, in, 40);
        CHECK(!gear.rush.vehicle[0] && !gear.rush.aim_vehicle && !dum.aimed(), "%s: a standing machine draws no hooks", classic ? "Classic" : "off");
    }
    gear.set_classic(false);
    gear.moves.seek_on = 1;
    // Hook, reel, slash: down
    for (const bool carts : {false, true}) for (const float fps : {30.0f, 60.0f, 144.0f}) {
        app.train_gear(true, false, carts);
        start_clock(app);
        look_at(0, 30.0f, 0.0f);
        float low = 1.0f, before = 0.0f, bump = 0.0f;
        for (int f = 0; f < static_cast<int>(3.0f * fps) && dum.health(0) > 0.0f; ++f) {
            const pd_spot_t spot = dum.spot(0);
            const gs_target_t& t = dum.run.target[0];
            const Vec3 mid = kGearTown + Vec3{spot.foot[0], spot.foot[1], spot.foot[2] + spot.height}, to = mid - gear.feet;
            GearFrameInput in{};
            in.hook[0] = in.reel_held = true;
            in.move_y = 1.0f;
            in.slash = length(kGearTown + Vec3{t.weak[0], t.weak[1], t.weak[2] - 1.0f} - gear.feet) < 5.0f + 0.12f * gear.state.speed && f % std::max(1, static_cast<int>(0.4f * fps)) == 0;
            float yaw = std::atan2(-to.x, to.y);
            gear.step(app.physics, in, 1.0f / fps, yaw, 0.0f);
            low = std::min(low, dum.health(0));
            bump = std::max(bump, before - gear.state.speed);
            before = gear.state.speed;
        }
        CHECK(low < 1.0f, "%s, %.0f fps: hook, reel and slash from behind: %.0f%% left, at most %.1f m/s lost at once", carts ? "cart" : "standing machine", fps, 100.0f * low, bump);
    }
    app.toggle_gear_mode();
}

// The scripted player of mods/maneuver-gear/training, in the whole sandbox: a round it can finish with time to spare
void test_pilot(SandboxApp& app, bool walkers) {
    static const struct { mg_preset_id_t preset; float fps; } kRounds[] = {{MG_PRESET_FLOW, 30.0f}, {MG_PRESET_FLOW, 60.0f}, {MG_PRESET_FLOW, 144.0f}, {MG_PRESET_HEAVY, 60.0f}};
    GearMode& gear = app.gear;
    for (const auto& r : kRounds) {
        app.train_gear(true, false, !walkers, walkers);
        gear.set_preset(r.preset);
        gear.auto_hooks = true;
        dp_pilot_t pilot{};
        pilot.target = -1;
        pilot.fly.style = FL_AUTO_GAS;
        mg_input_t in{};
        in.on_ground = -1;
        in.dt_sec = 1.0f / r.fps;
        float before = 0.0f, bump = 0.0f;
        for (int f = 0; f < static_cast<int>((walkers ? 360.0f : 180.0f) * r.fps) && !gear.dummies.run.done; ++f) {
            mg_state_t s = gear.state;
            s.pos[0] = gear.feet.x - kGearTown.x;
            s.pos[1] = gear.feet.y - kGearTown.y;
            s.pos[2] = gear.feet.z;
            GearFrameInput use{};
            use.slash = dp_steer(&pilot, &gear.params, &s, &gear.dummies.run, in.dt_sec, &in, nullptr, nullptr) != 0;
            use.move_y = in.wish_forward;
            use.gas_held = in.gas_held != 0;
            use.jump_pressed = use.jump_held = in.jump_pressed != 0;
            gear.auto_hooks = in.auto_hooks != 0; // Off for the last stretch
            float yaw = in.cam_yaw_rad;
            gear.step(app.physics, use, in.dt_sec, yaw, in.cam_pitch_rad);
            for (int i = 0; i < gear.dummies.count(); ++i) { // Speed lost while touching one
                const pd_spot_t spot = gear.dummies.spot(i);
                const float body[3] = {gear.feet.x - kGearTown.x, gear.feet.y - kGearTown.y, gear.feet.z + MG_BODY_HEIGHT};
                float dir[3];
                if (gear.dummies.health(i) > 0.0f && (walkers ? gw_overlap(&tw_specs[i], &gear.dummies.walker[i], body, dir) : pd_overlap(&spot, body, dir)) > 0.0f) bump = std::max(bump, before - gear.state.speed);
            }
            before = gear.state.speed;
        }
        const pd_run_t& run = gear.dummies.run;
        CHECK(run.done && run.time < (walkers ? 300.0f : 150.0f) && bump < 20.0f, "%s at %.0f fps: the scripted player has %d of %d down in %.0f s, %d slashes, at most %.1f m/s lost at a machine", mg_preset_name(r.preset), r.fps, gear.dummies.count() - run.left, gear.dummies.count(), run.time, run.slashes, bump);
    }
    gear.auto_hooks = false;
    gear.set_preset(MG_PRESET_FLOW);
    app.toggle_gear_mode();
}

// ---- The chase by car ----

bool sees_in_town(const float from[3], const float to[3], const SandboxApp& app) {
    const Vec3  a = kGearTown + Vec3{from[0], from[1], from[2]}, way = kGearTown + Vec3{to[0], to[1], to[2]} - a;
    const float far = length(way);
    return far < 0.1f || !app.physics.raycast_world(a, way / far, far).hit;
}
int pilot_sees(const float from[3], const float to[3], void* ctx) { return sees_in_town(from, to, *static_cast<SandboxApp*>(ctx)) ? 1 : 0; }

void test_chase(SandboxApp& app) {
    GearMode& gear = app.gear;
    GearDummies& dum = gear.dummies;
    app.touch_controls_enabled = false;
    gear.set_classic(false);
    gear.set_preset(MG_PRESET_FLOW);
    const auto begin = [&] {
        app.train_gear(true, false, false, false, true);
        frames(app, {}, 12);
        start_clock(app);
    };
    const auto put = [&](Vec3 where) { // Without a new round
        gear.feet = where;
        app.physics.teleport_player(where);
        gear.on_floor = false;
        for (float& v : gear.state.vel) v = 0.0f;
        app.cam_yaw_rad = app.cam_pitch_rad = 0.0f;
    };
    const auto look = [&](Vec3 at) {
        const Vec3 to = at - gear.feet - Vec3{0.0f, 0.0f, MG_BODY_HEIGHT};
        app.cam_yaw_rad = std::atan2(-to.x, to.y);
        app.cam_pitch_rad = std::atan2(to.z, std::hypot(to.x, to.y));
    };
    gear.moves.tow_on = 0; // The setting is for the town: here there are always cars
    app.train_gear(true, false, false, false, true);
    const float at = dum.cart[0].along;
    frames(app, {}, 1);
    const Vec3 car{gear.traffic.list.at(0).pos[0], gear.traffic.list.at(0).pos[1], 0.0f};
    frames(app, {}, 60);
    const Vec3 later{gear.traffic.list.at(0).pos[0], gear.traffic.list.at(0).pos[1], 0.0f};
    CHECK(gear.active && dum.on && dum.chase && dum.carts && !dum.walkers && dum.run.left == CH_COUNT && dum.run.time == 0.0f && dum.cart[0].along == at && length(gear.feet - kGearSpawn) < 1.0f,
          "the chase starts on the roof, and the carts wait for the player");
    CHECK(gear.traffic.on && gear.traffic.list.size() == CH_CARS && length(later - car) > 15.0f, "the cars drive already (%.1f m in a second)", length(later - car));
    std::vector<RenderBox> boxes;
    std::vector<OrientedBeam> beams;
    std::vector<RenderProp> props;
    MeshData mesh;
    gear.append_visuals(boxes, beams, props, mesh, 0.0f);
    CHECK(props.size() == 9 * CH_COUNT, "each cart is drawn with 9 parts");
    start_clock(app);
    frames(app, {}, 60);
    CHECK(dum.run.started && dum.cart[0].along > at + 1.0f, "they set off with the clock");

    // Hooks on a car tow, from the street, however they are fired
    bool* keys = const_cast<bool*>(SDL_GetKeyboardState(nullptr));
    static const char* names[] = {"left mouse", "LT", "Q", "W with ESDF", "touch"};
    const KeyboardLayout layout = app.input.bindings.keyboard_layout;
    for (int way = 0; way < 5; ++way) for (const bool cart : {false, true}) for (const float fps : {30.0f, 60.0f, 144.0f}) {
        app.touch_controls_enabled = way == 4;
        if (way == 4) app.touch.set_viewport(844, 390);
        if (way == 3) app.input.bindings.apply_keyboard_layout(KeyboardLayout::Esdf);
        begin();
        int id = 1;
        if (cart) {
            const Vec3 plate = dum.weak_spot(0);
            put(plate + Vec3{0.0f, -14.0f, -1.5f});
            look(plate);
        } else {
            for (const gm_vehicle_t& v : gear.traffic.list) if (std::fabs(v.pos[0] - kGearTown.x - 4.0f) < 0.1f && std::fabs(v.pos[1] - kGearTown.y + 120.0f) < 15.0f) id = v.id;
            const gm_vehicle_t v = gear.traffic.list.at(static_cast<size_t>(std::max(0, id - CH_CAR_ID)));
            put(Vec3{v.pos[0], v.pos[1] - 16.0f, 0.05f});
            look(Vec3{v.pos[0], v.pos[1], v.half[2]});
        }
        InputFrame in{};
        Seen seen;
        float x = 0, y = 0;
        frames(app, in, 1, &seen, 1.0f / fps);
        const int aimed = gear.rush.aim_vehicle;
        if (way == 0) in.fire_held = true;
        if (way == 1) { in.left_trigger = 1.0f; in.ads_held = true; }
        if (way == 2) keys[SDL_SCANCODE_Q] = true;
        if (way == 3) keys[SDL_SCANCODE_W] = true;
        if (way == 4) {
            app.touch.slot_screen_center(TouchControlSlot::HookLeft, x, y);
            app.touch.on_finger_down(1, x, y);
            frames(app, in, 3, &seen, 1.0f / fps);
            app.touch.on_finger_up(1);
        }
        frames(app, in, static_cast<int>(1.0f * fps), &seen, 1.0f / fps);
        if (cart) {
            CHECK(aimed == 1 && gear.rush.vehicle[0] == 1 && gear.state.hook[0].phase == MG_HOOK_ATTACHED && !gear.rush.towed_by && !seen.tows, "%s, %.0f fps: the hook holds on the cart and does not tow", names[way], fps);
        } else {
            frames(app, in, static_cast<int>(1.5f * fps), &seen, 1.0f / fps);
            CHECK(id >= CH_CAR_ID && aimed == id && gear.rush.towed_by == id && seen.tows == 1 && std::fabs(flat(app) - CH_SPEED) < 1.5f && dum.cover == CH_COVER, "%s, %.0f fps: the car tows (%.1f m/s), and no cart notices", names[way], fps, flat(app));
            keys[SDL_SCANCODE_Q] = keys[SDL_SCANCODE_W] = false;
            in = {};
            in.jump_pressed = in.jump_held = true;
            frames(app, in, 1, &seen, 1.0f / fps);
            frames(app, {}, static_cast<int>(0.2f * fps), &seen, 1.0f / fps);
            CHECK(!gear.rush.towed_by && seen.tow_outs == 1 && flat(app) > 17.0f && dum.cover > 1.5f && dum.cover < CH_COVER, "a jump leaves with the speed (%.1f m/s), still unnoticed for %.1f s", flat(app), dum.cover);
        }
        keys[SDL_SCANCODE_Q] = keys[SDL_SCANCODE_W] = false;
        app.input.bindings.apply_keyboard_layout(layout);
        app.touch_controls_enabled = false;
        frames(app, {}, 2);
    }

    // A car beside a cart: the one under the crosshair is marked, and only that one, with and without machine aim
    for (const bool seek : {true, false}) {
        gear.moves.seek_on = seek;
        int tried = 0, right = 0;
        begin();
        for (int f = 0; f < 60 * 40 && tried < 24; ++f) {
            frames(app, {}, 1);
            const gc_cart_t& c = dum.cart[0];
            const gm_vehicle_t* beside = nullptr;
            for (const gm_vehicle_t& v : gear.traffic.list) if (std::hypot(v.pos[0] - kGearTown.x - c.pos[0], v.pos[1] - kGearTown.y - c.pos[1]) < 5.5f) beside = &v;
            if (!beside || std::fabs(std::sin(c.heading)) > 0.05f || dum.cart[0].mood != GC_ROLL) continue;
            const float north = std::cos(c.heading);
            const Vec3 plate = dum.weak_spot(0), middle{beside->pos[0], beside->pos[1], beside->pos[2] + beside->half[2]};
            const int id = beside->id;
            for (const bool cart : {true, false}) {
                put(kGearTown + Vec3{0.5f * (c.pos[0] + beside->pos[0] - kGearTown.x), c.pos[1] - 16.0f * north, 1.5f});
                look(cart ? plate + Vec3{0.0f, 20.0f / 60.0f * north, 0.0f} : middle + Vec3{0.0f, 20.0f / 60.0f * north, 0.0f});
                frames(app, {}, 1);
                boxes.clear(); beams.clear(); props.clear();
                gear.append_visuals(boxes, beams, props, mesh, 0.0f);
                const size_t corners = beams.size();
                gear.show_markers = false;
                std::vector<OrientedBeam> bare;
                gear.append_visuals(boxes, bare, props, mesh, 0.0f);
                gear.show_markers = true;
                ++tried;
                right += gear.rush.aim_vehicle == (cart ? 1 : id) && (corners >= bare.size() + 8) == cart;
            }
        }
        CHECK(tried >= 6 && right == tried, "%s machine aim: with a car beside a cart, the one under the crosshair is marked (%d of %d)", seek ? "with" : "without", right, tried);
    }
    gear.moves.seek_on = 1;

    // One clean hit is enough. One that is down is cleared away
    for (const float fps : {30.0f, 60.0f, 144.0f}) for (int i = 0; i < CH_COUNT; ++i) {
        begin();
        const int one = slash_cart(app, i, 20.0f, 1.0f, fps);
        CHECK(one == 1 && dum.last.kind == GS_WEAK && dum.last.down && dum.cart[i].mood == GC_DOWN && dum.run.left == CH_COUNT - 1, "%.0f fps: a hit at 20 m/s topples cart %d (%d hits, %.0f%% left, at %.0f, %.0f, heading %.2f)", fps, i + 1, one, 100.0f * dum.health(i), dum.cart[i].pos[0], dum.cart[i].pos[1], dum.cart[i].heading);
        if (i) continue;
        frames(app, {}, static_cast<int>(6.0f * fps), nullptr, 1.0f / fps);
        boxes.clear(); beams.clear(); props.clear();
        gear.append_visuals(boxes, beams, props, mesh, 0.0f);
        CHECK(ch_gone(&dum.cart[i]) && props.size() == 9 * (CH_COUNT - 1), "and it is cleared away");
    }

    // A whole round, with best times of its own
    const float zero[2][2][MG_PRESET_COUNT] = {};
    std::copy(&zero[0][0][0], &zero[0][0][0] + 4 * MG_PRESET_COUNT, &dum.best_chase[0][0][0]);
    std::copy(&zero[0][0][0], &zero[0][0][0] + 4 * MG_PRESET_COUNT, &dum.best_aimed[0][0][0]);
    for (const bool seek : {false, true}) {
        gear.moves.seek_on = seek;
        begin();
        for (int i = CH_COUNT - 1; i >= 0; --i) for (int again = 0; again < 4 && dum.health(i) > 0.0f; ++again) slash_cart(app, i, 30.0f, 1.0f, 60.0f);
        CHECK(dum.run.done && dum.best_chase[seek][0][MG_PRESET_FLOW] == dum.run.time && dum.best_time() == dum.run.time && dum.best_aimed[1][0][MG_PRESET_FLOW] == 0.0f && dum.best_carts[0][MG_PRESET_FLOW] == 0.0f,
              "all down in %.1f s, a best time of its own, %s machine aim", dum.run.time, seek ? "with" : "without");
    }
    CHECK(dum.best_chase[0][0][MG_PRESET_FLOW] > 0.0f, "and the other one stays");
    app.reset_player();
    CHECK(dum.chase && dum.run.left == CH_COUNT && dum.run.time == 0.0f && dum.cart[0].mood == GC_ROLL && dum.cart[0].fall == 0.0f && dum.cover == 0.0f, "restart: all roll again");
    std::copy(&zero[0][0][0], &zero[0][0][0] + 4 * MG_PRESET_COUNT, &dum.best_chase[0][0][0]);

    // The scripted player that rides, in the whole sandbox. The flow score counts its tows and slashes, for a best of its own
    gear.flow_on = true;
    for (auto& place : gear.flow_best) place[0][MG_PRESET_FLOW] = 0;
    for (const float fps : {30.0f, 60.0f, 144.0f}) {
        app.train_gear(true, false, false, false, true);
        cp_pilot_t pilot{};
        pilot.target = -1;
        pilot.fly.style = FL_GOOD;
        mg_input_t in{};
        in.on_ground = -1;
        in.dt_sec = 1.0f / fps;
        int tows = 0, flow_tows = 0, flow_slashes = 0;
        float low = 0.0f, stuck = 0.0f, longest = 0.0f;
        for (int f = 0; f < static_cast<int>(180.0f * fps) && !dum.run.done; ++f) {
            mg_state_t s = gear.state;
            s.pos[0] = gear.feet.x - kGearTown.x;
            s.pos[1] = gear.feet.y - kGearTown.y;
            s.pos[2] = gear.feet.z;
            std::vector<gm_vehicle_t> all = gear.traffic.list;
            for (gm_vehicle_t& v : all) { v.pos[0] -= kGearTown.x; v.pos[1] -= kGearTown.y; }
            const gm_traffic_t list{all.data(), static_cast<int>(all.size())};
            GearFrameInput use{};
            use.slash = cp_steer(&pilot, &gear.params, &s, &gear.rush, &dum.run, &dum, &list, in.dt_sec, &in, pilot_sees, &app) != 0;
            use.move_x = in.wish_right;
            use.move_y = in.wish_forward;
            use.hook[0] = in.hook_held[0] != 0;
            use.hook[1] = in.hook_held[1] != 0;
            use.reel_held = in.reel_held != 0;
            use.gas_held = in.gas_held != 0;
            use.jump_pressed = in.jump_pressed != 0;
            float yaw = in.cam_yaw_rad;
            gear.step(app.physics, use, in.dt_sec, yaw, in.cam_pitch_rad);
            tows += (gear.rush_events & GM_EVENT_TOW) != 0;
            if (gear.flow_events & GF_EVENT_MOVE) { flow_tows += gear.flow.move == GF_TOW; flow_slashes += gear.flow.move == GF_SLASH; }
            low = std::min(low, gear.feet.z);
            stuck = dum.run.started && gear.state.speed < 1.0f ? stuck + in.dt_sec : 0.0f;
            longest = std::max(longest, stuck);
        }
        const int down = CH_COUNT - dum.run.left;
        CHECK(down >= 4 && tows > 0 && flow_tows > 0 && flow_slashes > 0 && low > -0.3f && longest < 3.0f, "at %.0f fps the scripted rider has %d of %d down in %.0f s: %d tows (%d scored), %d slashes scored, never still for more than %.1f s", fps, down, CH_COUNT, dum.run.time, tows, flow_tows, flow_slashes, longest);
    }
    CHECK(gear.flow_best[2][0][MG_PRESET_FLOW] > 0 && gear.flow_best[1][0][MG_PRESET_FLOW] == 0 && gear.flow_best[0][0][MG_PRESET_FLOW] == 0, "the best flow score of the chase is its own (%d)", gear.flow_best[2][0][MG_PRESET_FLOW]);
    gear.flow_best[2][0][MG_PRESET_FLOW] = 0;

    // The others are as they were
    gear.moves.tow_on = 1;
    app.train_gear(true, false, true);
    frames(app, {}, 2);
    CHECK(dum.carts && !dum.chase && !gear.traffic.on && gear.traffic.list.empty() && gear.rush.under == 0, "the moving carts have no cars");
    app.train_gear(true, false, false, true);
    CHECK(dum.walkers && !dum.chase && !dum.carts, "the tall walkers are still there");
    app.train_gear(true, true, false, false, true);
    CHECK(gear.classic && dum.on && !dum.chase && !dum.carts, "Classic has no chase");
    app.train_gear(true, false, false, false, true);
    app.open_gear(false);
    frames(app, {}, 2);
    CHECK(!dum.on && !dum.chase && gear.traffic.on && gear.traffic.list.size() == 40, "free flight again, with its own traffic");
    app.toggle_gear_mode();
    std::copy(&zero[0][0][0], &zero[0][0][0] + 4 * MG_PRESET_COUNT, &dum.best_chase[0][0][0]);
}

// ---- Tall walkers ----

// Flies past a place on walker i that looks along `out`, and slashes there. leg -1: the plate. Returns the number of hits
int slash_walker(SandboxApp& app, int i, int leg, float speed, float fps) {
    GearMode& gear = app.gear;
    const gw_walker_t& w = gear.dummies.walker[i];
    float at[3], out[3];
    gw_plate(&tw_specs[i], &w, at, out);
    if (leg >= 0) {
        for (int k = 0; k < 3; ++k) at[k] = w.knee[leg][k];
        const float x = at[0] - w.body[0], y = at[1] - w.body[1], len = std::hypot(x, y);
        out[0] = x / len;
        out[1] = y / len;
        out[2] = 0.0f;
    }
    const Vec3 way = normalize(Vec3{-out[1], out[0], 0.0f}), vel{w.vel[0], w.vel[1], 0.0f};
    const float before = std::min(8.0f, 0.3f * speed);
    gear.feet = kGearTown + Vec3{at[0], at[1], at[2] - MG_BODY_HEIGHT} + Vec3{out[0], out[1], out[2]} * 2.4f - way * before;
    app.physics.teleport_player(gear.feet);
    for (int k = 0; k < 3; ++k) gear.state.vel[k] = (&vel.x)[k] + (&way.x)[k] * speed;
    gear.on_floor = false;
    const int hits = gear.dummies.hits + gear.dummies.bounces;
    float yaw = 0.0f;
    for (int f = 0; f < static_cast<int>(0.6f * fps); ++f) {
        GearFrameInput in{};
        in.slash = std::fabs(static_cast<float>(f) / fps - (before - 2.0f) / speed) < 0.06f;
        gear.step(app.physics, in, 1.0f / fps, yaw, 0.0f);
    }
    return gear.dummies.hits + gear.dummies.bounces - hits;
}

void test_walkers(SandboxApp& app) {
    GearMode& gear = app.gear;
    GearDummies& dum = gear.dummies;
    app.touch_controls_enabled = false;
    gear.set_classic(false);
    gear.set_preset(MG_PRESET_FLOW);
    app.train_gear(true, false, false, true);
    const float at = dum.walker[0].along;
    frames(app, {}, 60);
    CHECK(gear.active && !gear.classic && dum.on && dum.walkers && !dum.carts && dum.run.left == TW_COUNT && dum.run.time == 0.0f && dum.walker[0].along == at && length(gear.feet - kGearSpawn) < 1.0f && !gear.traffic.on,
          "the walker round starts on the roof, and waits for the player");
    std::vector<RenderBox> boxes;
    std::vector<OrientedBeam> beams;
    std::vector<RenderProp> props;
    MeshData mesh;
    gear.append_visuals(boxes, beams, props, mesh, 0.0f);
    CHECK(props.size() == 20 * TW_COUNT, "each walker is drawn with 20 parts");
    start_clock(app);
    frames(app, {}, 60);
    CHECK(dum.run.started && dum.walker[0].along > at + 0.5f, "they set off with the clock");

    // A knee, then the plate: down. The first hit on a plate alone never is enough. A blow on the shield is none. The flow score counts them
    for (const float fps : {30.0f, 60.0f, 144.0f}) {
        const auto wait = [&](float s) { for (int f = 0; f < static_cast<int>(s * fps); ++f) frames(app, {}, 1, nullptr, 1.0f / fps); };
        app.train_gear(true, false, false, true);
        start_clock(app);
        int one = slash_walker(app, 0, 1, 30.0f, fps);
        CHECK(one >= 1 && dum.hits >= 1 && dum.health(0) == 1.0f && dum.walker[0].mood == GW_KNEEL && gear.flow.combo > 0.0f, "%.0f fps: a slash at a knee brings it to its knees, and counts for the flow", fps);
        wait(2.5f);
        CHECK(dum.walker[0].low > 0.5f * tw_specs[0].height, "it kneels, %.1f m lower", dum.walker[0].low);
        one = slash_walker(app, 0, -1, 30.0f, fps);
        CHECK(one == 1 && dum.last.kind == GS_WEAK && dum.last.down && dum.walker[0].mood == GW_DOWN && dum.run.left == TW_COUNT - 1, "then the plate, and it is down");
        wait(4.0f);
        CHECK(std::fabs(dum.walker[0].body[2] - GW_HALF * tw_specs[0].size) < 0.5f, "it lies on the street");
        one = slash_walker(app, 2, -1, 45.0f, fps);
        CHECK(one == 1 && dum.last.kind == GS_WEAK && !dum.last.down && dum.walker[2].mood == GW_KNEEL && dum.health(2) < 1.0f && dum.health(2) > 0.2f, "the plate of one that stands cracks (%.0f%% left), and it kneels", 100.0f * dum.health(2));
        wait(2.5f);
        slash_walker(app, 2, -1, 25.0f, fps);
        CHECK(dum.walker[2].mood == GW_DOWN, "the second hit fells it");
    }

    // Straight at body and legs, and standing where a foot comes down: round it, never a crash, never faster, never stuck
    for (const float fps : {30.0f, 60.0f, 144.0f}) for (int i = 0; i < TW_COUNT; ++i) for (int part = 0; part < 4; ++part) for (int way = 0; way < 4; ++way) {
        app.train_gear(true, false, false, true);
        start_clock(app);
        const gw_walker_t& w = dum.walker[i];
        const float turn = w.yaw + 0.5f * kPi * static_cast<float>(way) + 0.2f, v = 45.0f, before = way & 1 ? 8.0f : 22.0f;
        const Vec3 along{-std::sin(turn), std::cos(turn), 0.0f};
        const float* to = part == 0 ? w.body : part == 1 ? w.knee[way % 3] : w.foot[way % 3];
        const Vec3 goal = kGearTown + Vec3{to[0], to[1], std::max(to[2] - MG_BODY_HEIGHT, part == 2 ? 3.0f : 0.05f)};
        gear.feet = part == 3 ? goal + along * 2.5f : goal - along * before;
        app.physics.teleport_player(gear.feet);
        for (int k = 0; k < 3; ++k) gear.state.vel[k] = part == 3 ? 0.0f : (&along.x)[k] * v;
        gear.on_floor = part == 3;
        float yaw = 0.0f, deep = 0.0f, slow = 1e9f, fast = 0.0f, inside = 0.0f, longest = 0.0f;
        for (int f = 0; f < static_cast<int>((part == 3 ? 4.0f : way & 1 ? 0.3f : 0.7f) * fps); ++f) {
            gear.step(app.physics, GearFrameInput{}, 1.0f / fps, yaw, 0.0f);
            const float body[3] = {gear.feet.x - kGearTown.x, gear.feet.y - kGearTown.y, gear.feet.z + MG_BODY_HEIGHT};
            float dir[3];
            const float over = gw_overlap(&tw_specs[i], &w, body, dir);
            deep = std::max(deep, over);
            inside = over > 0.5f ? inside + 1.0f / fps : 0.0f;
            longest = std::max(longest, inside);
            slow = std::min(slow, gear.state.speed);
            fast = std::max(fast, gear.state.speed);
        }
        if (part == 3) CHECK(longest < 0.35f && gear.feet.z > -0.2f && gear.feet.z < 3.0f && fast < 14.0f, "%.0f fps, standing at a foot of walker %d, way %d: pushed aside, %.2f m deep, %.1f m/s", fps, i + 1, way, deep, fast);
        else CHECK(deep < 1.2f && slow > 0.6f * v && fast < v + 8.0f, "%.0f fps, into part %d of walker %d, way %d: %.2f m deep, between %.0f and %.0f m/s", fps, part, i + 1, way, deep, slow, fast);
    }

    // Hooks hold on body and legs and go along, with every way to press
    bool* keys = const_cast<bool*>(SDL_GetKeyboardState(nullptr));
    static const char* names[] = {"left mouse", "LT", "Q", "W with ESDF", "touch"};
    const KeyboardLayout layout = app.input.bindings.keyboard_layout;
    for (int way = 0; way < 5; ++way) for (const bool leg : {false, true}) for (const float fps : {30.0f, 60.0f, 144.0f}) {
        app.touch_controls_enabled = way == 4;
        if (way == 4) app.touch.set_viewport(844, 390);
        if (way == 3) app.input.bindings.apply_keyboard_layout(KeyboardLayout::Esdf);
        gear.moves.seek_on = way != 1;
        app.train_gear(true, false, false, true);
        frames(app, {}, 12);
        start_clock(app);
        const gw_walker_t& w = dum.walker[0];
        const float* to = leg ? w.knee[1] : w.body;
        const Vec3 goal = kGearTown + Vec3{to[0], to[1], to[2]};
        gear.feet = goal + (leg ? Vec3{-8.0f, -16.0f, -3.0f} : Vec3{0.0f, -26.0f, -3.0f});
        app.physics.teleport_player(gear.feet);
        gear.on_floor = false;
        for (float& v : gear.state.vel) v = 0.0f;
        const Vec3 look = goal - gear.feet - Vec3{0.0f, 0.0f, MG_BODY_HEIGHT};
        app.cam_yaw_rad = std::atan2(-look.x, look.y);
        app.cam_pitch_rad = std::atan2(look.z, std::hypot(look.x, look.y));
        InputFrame in{};
        Seen seen;
        float x = 0, y = 0;
        if (way == 0) in.fire_held = true;
        if (way == 1) { in.left_trigger = 1.0f; in.ads_held = true; }
        if (way == 2) keys[SDL_SCANCODE_Q] = true;
        if (way == 3) keys[SDL_SCANCODE_W] = true;
        if (way == 4) {
            app.touch.slot_screen_center(TouchControlSlot::HookLeft, x, y);
            app.touch.on_finger_down(1, x, y);
            frames(app, in, 3, &seen, 1.0f / fps);
            app.touch.on_finger_up(1);
        }
        frames(app, in, static_cast<int>(0.8f * fps), &seen, 1.0f / fps);
        const int   id = gear.rush.vehicle[0];
        const float from = gear.state.hook[0].anchor[1], stood = w.body[1];
        const bool  held = gear.state.hook[0].phase == MG_HOOK_ATTACHED && (leg ? id >= 100 && tw_of(id) == 0 : id == 1);
        dum.walker[0].mood = GW_WALK; // Walks on, whatever it has seen
        for (int f = 0; f < static_cast<int>(3.6f * fps); ++f) { if (dum.walker[0].mood == GW_SIGN) dum.walker[0].time = 0.0f, dum.walker[0].mood = GW_REST; frames(app, in, 1, &seen, 1.0f / fps); }
        const float went = w.body[1] - stood, hook = gear.state.hook[0].anchor[1] - from;
        CHECK(held && gear.rush.vehicle[0] == id && gear.state.hook[0].phase == MG_HOOK_ATTACHED && std::fabs(hook - went) < 5.5f && std::fabs(hook) > 0.5f && !gear.rush.towed_by && seen.tows == 0,
              "%s, %.0f fps: the hook in its %s goes along (%.1f m, the body %.1f m), and does not tow", names[way], fps, leg ? "leg" : "body", hook, went);
        keys[SDL_SCANCODE_Q] = keys[SDL_SCANCODE_W] = false;
        app.input.bindings.apply_keyboard_layout(layout);
        app.touch_controls_enabled = false;
        frames(app, {}, 2);
    }
    gear.moves.seek_on = 1;

    // A tap on one boosts as on a building, with and without machine aim
    for (const int hooks : {static_cast<int>(MG_HOOKS_HOLD), static_cast<int>(MG_HOOKS_TOGGLE), static_cast<int>(MG_HOOKS_EITHER)}) for (const int aim : {0, 1}) for (const bool leg : {false, true}) {
        const int mode = gear.params.hook_mode;
        gear.moves.seek_on = aim;
        app.train_gear(true, false, false, true);
        gear.params.hook_mode = hooks;
        frames(app, {}, 12);
        start_clock(app);
        const float* to = leg ? dum.walker[0].knee[1] : dum.walker[0].body;
        const Vec3 goal = kGearTown + Vec3{to[0], to[1], to[2]};
        gear.feet = goal + (leg ? Vec3{-8.0f, -16.0f, -3.0f} : Vec3{0.0f, -26.0f, -3.0f});
        app.physics.teleport_player(gear.feet);
        gear.on_floor = false;
        for (float& v : gear.state.vel) v = 0.0f;
        const Vec3 look = goal - gear.feet - Vec3{0.0f, 0.0f, MG_BODY_HEIGHT};
        app.cam_yaw_rad = std::atan2(-look.x, look.y);
        app.cam_pitch_rad = std::atan2(look.z, std::hypot(look.x, look.y));
        InputFrame in{};
        in.fire_held = true;
        Seen seen;
        int id = 0;
        for (int n = 0; n < (hooks == MG_HOOKS_HOLD ? 1 : 2) && !seen.boosts; ++n) {
            frames(app, in, 4, &seen);
            id = std::max(id, gear.rush.vehicle[0]);
            frames(app, {}, 4, &seen);
        }
        frames(app, {}, 20, &seen);
        CHECK(id && seen.boosts == 1 && seen.up > 12.0f && seen.up < 13.5f && seen.tows + seen.edges + seen.jumps == 0, "hook buttons %d, machine aim %d: a tap on its %s boosts (%d, %.1f m/s up)", hooks, aim, leg ? "leg" : "body", seen.boosts, seen.up);
        gear.params.hook_mode = mode;
    }
    gear.moves.seek_on = 1;

    // The camera stays out of the body
    app.train_gear(true, false, false, true);
    start_clock(app);
    {
        const gw_walker_t& w = dum.walker[1];
        const float r = tw_specs[1].size;
        const Vec3 mid = kGearTown + Vec3{w.body[0], w.body[1], w.body[2]};
        CHECK(std::fabs(dum.open_view(mid + Vec3{0.0f, r + 3.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 8.0f) - (3.0f - 0.05f * r)) < 0.1f && dum.open_view(mid + Vec3{0.0f, r + 3.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 8.0f) == 8.0f, "the camera arm ends before a body");
    }

    // A whole round, without and with machine aim. Its best times are its own
    const auto all_down = [&] {
        app.train_gear(true, false, false, true);
        start_clock(app);
        for (int i = 0; i < TW_COUNT; ++i) {
            slash_walker(app, i, 2, 30.0f, 60.0f);
            for (int n = 0; n < 9 && dum.run.target[i].health > 0.0f; ++n) slash_walker(app, i, -1, 40.0f, 60.0f);
        }
        return dum.run.time;
    };
    const float carts = dum.best_carts[0][MG_PRESET_FLOW], standing = dum.best[0][MG_PRESET_FLOW];
    dum.best_walkers[0][0][MG_PRESET_FLOW] = dum.best_walkers[1][0][MG_PRESET_FLOW] = 0.0f;
    gear.moves.seek_on = 0;
    const float time = all_down();
    CHECK(dum.run.done && dum.best_walkers[0][0][MG_PRESET_FLOW] == time && dum.best_time() == time && dum.best_walkers[1][0][MG_PRESET_FLOW] == 0.0f, "all down in %.1f s, a best time of its own", time);
    gear.moves.seek_on = 1;
    const float aimed = all_down();
    CHECK(dum.run.done && dum.aimed() && dum.best_walkers[1][0][MG_PRESET_FLOW] == aimed && dum.best_time() == aimed && dum.best_walkers[0][0][MG_PRESET_FLOW] == time, "with machine aim the best time is kept apart (%.1f s)", aimed);
    CHECK(dum.best_carts[0][MG_PRESET_FLOW] == carts && dum.best[0][MG_PRESET_FLOW] == standing, "those of the carts and dummies stay");
    { // They survive a restart. Times against the four walkers of older versions are not mistaken for one
        const std::string was = app.settings_path;
        app.settings_path = "gear_walkers_test_settings.ini";
        CHECK(app.save_settings(), "settings save");
        std::ofstream(app.settings_path, std::ios::app) << "\nmaneuver_walkers_plain_hand_flow=61\nmaneuver_walkers_plain_hand_Flow=61\nmaneuver_walkers_aimed_hand_flow=62\nmaneuver_walkers_aimed_hand_Flow=62\n";
        dum.best_walkers[0][0][MG_PRESET_FLOW] = dum.best_walkers[1][0][MG_PRESET_FLOW] = 0.0f;
        CHECK(app.load_settings(false) && std::fabs(dum.best_walkers[0][0][MG_PRESET_FLOW] - time) < 0.01f && std::fabs(dum.best_walkers[1][0][MG_PRESET_FLOW] - aimed) < 0.01f, "best times are kept, and older ones against four walkers left out (%.1f, %.1f s)", dum.best_walkers[0][0][MG_PRESET_FLOW], dum.best_walkers[1][0][MG_PRESET_FLOW]);
        std::remove(app.settings_path.c_str());
        app.settings_path = was;
        gear.set_classic(false);
        app.train_gear(true, false, false, true);
    }
    app.reset_player();
    CHECK(dum.walkers && dum.run.left == TW_COUNT && dum.run.time == 0.0f && dum.walker[0].mood == GW_WALK && dum.walker[0].low == 0.0f, "restart: all stand again");
    app.train_gear(true, false, true);
    CHECK(dum.on && dum.carts && !dum.walkers && dum.run.left == TC_COUNT, "the carts are still there");
    app.train_gear(true);
    CHECK(dum.on && !dum.carts && !dum.walkers && dum.run.left == PD_COUNT, "and the standing dummies");
    app.train_gear(true, true, false, true);
    CHECK(gear.classic && dum.on && !dum.walkers && !dum.carts, "Classic has no walkers");
    app.train_gear(true, false, false, true);
    app.open_gear(false);
    frames(app, {}, 2);
    CHECK(!dum.on && !dum.walkers && gear.traffic.on, "free flight again, with its traffic");
    dum.best_walkers[0][0][MG_PRESET_FLOW] = dum.best_walkers[1][0][MG_PRESET_FLOW] = 0.0f;
    app.toggle_gear_mode();
}

// The scripted player of the gear, round the town: nothing about the extra layer gets it stuck or into a wall
void test_flying(SandboxApp& app) {
    static pt_box_t box[PT_MAX_BOXES];
    static const int boxes = pt_build(box);
    app.toggle_gear_mode();
    for (const float fps : {30.0f, 60.0f, 144.0f}) {
        app.reset_player();
        app.gear.autopilot = true;
        app.gear.caught = 0;
        float average = 0.0f, low = 1e9f;
        int inside = 0;
        const int n = static_cast<int>(20.0f * fps);
        for (int i = 0; i < n; ++i) {
            app.step_frame(InputFrame{}, 1.0f / fps);
            average += app.gear.state.speed / static_cast<float>(n);
            low = std::min(low, app.gear.feet.z);
            const Vec3 p = app.gear.feet + Vec3{0.0f, 0.0f, MG_BODY_HEIGHT} - kGearTown;
            for (int k = 0; k < boxes; ++k)
                inside += std::fabs(p.x - box[k].center[0]) < box[k].half[0] - 0.05f && std::fabs(p.y - box[k].center[1]) < box[k].half[1] - 0.05f && std::fabs(p.z - box[k].center[2]) < box[k].half[2] - 0.05f;
        }
        app.gear.autopilot = false;
        CHECK(std::isfinite(average) && inside == 0 && low > -0.2f && app.gear.caught > 10 && average > 0.55f * app.gear.params.top_speed,
              "round the town at %.0f fps: %.1f m/s, %d hooks, lowest %.1f m, %d frames inside walls", fps, average, app.gear.caught, low, inside);
    }
    app.toggle_gear_mode();
}

} // namespace

int main(int argc, char** argv) { // One part of it: carts, chase, walkers or moves. Without: all
    const std::string part = argc > 1 ? argv[1] : "";
    SandboxApp app;
    if (!app.init_headless()) {
        std::fprintf(stderr, "headless init failed\n");
        return 1;
    }
    test_enter(app);
    test_places(app);
    if (part.empty() || part == "carts") {
        test_carts(app);
        test_machine_aim(app);
        test_pilot(app, false);
    }
    if (part.empty() || part == "chase") test_chase(app);
    if (part.empty() || part == "walkers") {
        test_walkers(app);
        test_pilot(app, true);
    }
    if (!part.empty() && part != "moves") {
        std::printf("Gear mode, %s: %d passed, %d failed\n", part.c_str(), g_pass, g_fail);
        return g_fail ? 1 : 0;
    }
    test_tap(app);
    test_pad(app);
    test_touch(app);
    test_rush(app);
    test_edge(app);
    test_tricks(app);
    test_tow(app);
    test_kick(app);
    test_camera(app);
    test_settings(app);
    test_flow(app);
    test_flow_place(app);
    test_flying(app);
    std::printf("Gear mode: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
