// Toggle or Hold for every crouch button, through the real input path: keyboard state and events, an SDL controller and a
// WebHID one. Slides, slide hops, backward slides, wall runs, and everything that has to end a toggled crouch.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>

namespace {

using namespace sb;

int g_pass = 0, g_fail = 0;
#define CHECK_F(cond, fmt, ...)                                                    \
    do {                                                                           \
        char _buf[512];                                                            \
        std::snprintf(_buf, sizeof(_buf), fmt, __VA_ARGS__);                       \
        if (cond) ++g_pass;                                                        \
        else {                                                                     \
            ++g_fail;                                                              \
            std::fprintf(stderr, "[FAIL] %s (%s:%d)\n", _buf, __FILE__, __LINE__); \
        }                                                                          \
    } while (0)
#define CHECK(cond, msg) CHECK_F(cond, "%s", msg)

constexpr float kUnit = 0.0254f;

enum class Dev { Keys, Sdl, WebHid };

struct Player {
    SandboxApp&   a;
    Dev           dev  = Dev::Keys;
    bool          alt  = false;
    float         dt   = 1.0f / 240.0f;
    float         fwd  = 0.0f, side = 0.0f;
    bool          crouch = false, other = false, jump = false; // other: the second button of the same device
    SDL_Joystick* pad  = nullptr;
    bool          was[512] = {};

    void key(int sc, bool down) {
        const_cast<bool*>(SDL_GetKeyboardState(nullptr))[sc] = down; // no window here, so nothing else writes it
        if (down != was[sc]) {
            SDL_Event e{};
            e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            e.key.scancode = static_cast<SDL_Scancode>(sc);
            e.key.down = down;
            a.input.process_event(e, true, false);
        }
        was[sc] = down;
    }
    void send() {
        const ControlBindings& b = a.input.bindings;
        const bool main_btn = alt ? other : crouch, alt_btn = alt ? crouch : other;
        if (dev == Dev::Keys) {
            key(b.move_forward, fwd > 0.5f);
            key(b.move_back, fwd < -0.5f);
            key(b.move_right, side > 0.5f);
            key(b.jump, jump);
            key(b.crouch, main_btn);
            key(b.crouch_alt, alt_btn);
        } else if (dev == Dev::Sdl) {
            SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTY, static_cast<Sint16>(-32767.0f * fwd));
            SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, static_cast<Sint16>(32767.0f * side));
            SDL_SetJoystickVirtualButton(pad, b.pad_jump, jump);
            SDL_SetJoystickVirtualButton(pad, b.pad_crouch, main_btn);
            SDL_SetJoystickVirtualButton(pad, b.pad_crouch_alt, alt_btn);
            SDL_UpdateGamepads();
        } else {
            a.input.push_webhid_gamepad(side, fwd, 0, 0, 0, 0, (jump ? 1u << b.pad_jump : 0u) | (main_btn ? 1u << b.pad_crouch : 0u) | (alt_btn ? 1u << b.pad_crouch_alt : 0u));
        }
    }
    void frame(bool focused = true) {
        send();
        a.step_frame(dt, focused);
    }
    void run(float sec) {
        const int n = std::max(1, static_cast<int>(sec / dt + 0.5f));
        for (int i = 0; i < n; ++i) frame();
    }
    // One press: a short tap for a toggle, down and staying down for a hold
    void crouch_on(bool toggle) {
        crouch = true;
        frame();
        if (toggle) crouch = false;
        run(0.02f); // a frame can be shorter than a physics tick
    }
    void crouch_off(bool toggle) {
        crouch = toggle;
        frame();
        crouch = false;
        run(0.02f);
    }
    void let_go() {
        fwd = side = 0.0f;
        crouch = other = jump = false;
        frame();
        frame();
    }
    void place(Vec3 at, float yaw, Vec3 vel = {}) {
        a.place_player(at, yaw, 0.0f);
        a.qm_state.vel[0] = vel.x; a.qm_state.vel[1] = vel.y; a.qm_state.vel[2] = vel.z;
        a.qm_state.air_sec = 0.5f;
    }
    bool& choice() {
        ControlBindings& b = a.input.bindings;
        return dev == Dev::Keys ? (alt ? b.crouch_alt_toggle : b.crouch_toggle) : (alt ? b.pad_crouch_alt_toggle : b.pad_crouch_toggle);
    }
    bool& other_choice() {
        alt = !alt;
        bool& c = choice();
        alt = !alt;
        return c;
    }
};

const char* dev_name(const Player& p) {
    static const char* const names[3][2] = {{"Ctrl", "C"}, {"SDL B", "SDL R3"}, {"WebHID B", "WebHID R3"}};
    return names[static_cast<int>(p.dev)][p.alt];
}

void test_moves(Player& p, bool toggle) {
    SandboxApp& a = p.a;
    char who[96];
    std::snprintf(who, sizeof(who), "%s, %s, %.0f fps", dev_name(p), toggle ? "toggle" : "hold", 1.0f / p.dt);
    p.choice() = toggle;
    const Vec3 lane{a.gym.pilot_course.yard_x, 116.0f, 0.02f};
    for (const qm_preset_id_t preset : {QM_PRESET_TITANFALL2, QM_PRESET_APEX_LEGENDS}) {
        a.set_qm_preset(preset);
        const char* game = qm_preset_name(preset);
        // Sprint slide with the boost, hop out of it, and slide on landing
        p.let_go();
        p.place(lane, 0.0f);
        p.fwd = 1.0f;
        p.run(0.8f);
        const float sprint = a.qm_state.horiz_speed;
        p.crouch_on(toggle);
        const float slide = a.qm_state.horiz_speed;
        CHECK_F(a.qm_state.sliding && slide > sprint + 120.0f * kUnit, "%s, %s: slides with the boost (%.0f to %.0f u/s)", who, game, sprint / kUnit, slide / kUnit);
        p.run(0.45f); // jumping sooner gives the boost back
        CHECK_F(a.qm_state.sliding && a.player_char.crouching, "%s, %s: and goes on", who, game);
        const float before = a.qm_state.horiz_speed;
        p.jump = true;
        p.run(0.02f);
        p.jump = false;
        const bool hop = !a.qm_state.sliding && a.qm_state.vel[2] > 4.0f && a.qm_state.horiz_speed > before - 8.0f * kUnit;
        CHECK_F(hop && !a.input.crouch_latched(), "%s, %s: slide hop (%.0f u/s), a toggled crouch ends with it", who, game, a.qm_state.horiz_speed / kUnit);
        p.run(0.2f);
        if (toggle) p.crouch_on(true);
        bool landed = false;
        for (float t = 0.0f; t < 1.5f && !landed; t += p.dt) {
            p.frame();
            landed = a.qm_state.sliding != 0;
        }
        CHECK_F(landed && a.qm_state.horiz_speed > before - 20.0f * kUnit, "%s, %s: crouched in the air it lands in a slide (%.0f u/s)", who, game, a.qm_state.horiz_speed / kUnit);
        p.crouch_off(toggle);
        p.run(0.4f);
        CHECK_F(!a.qm_state.sliding && !a.player_char.crouching, "%s, %s: and stands up again", who, game);

        // A second slide gets the boost again, as a fresh press
        p.place(lane, 0.0f);
        p.run(0.8f);
        p.crouch_on(toggle);
        p.run(0.2f);
        p.crouch_off(toggle);
        p.run(0.5f);
        const float ran = a.qm_state.horiz_speed;
        p.crouch_on(toggle);
        CHECK_F(a.qm_state.sliding && a.qm_state.horiz_speed > ran + 90.0f * kUnit, "%s, %s: the next press boosts again (%.0f to %.0f u/s)", who, game, ran / kUnit, a.qm_state.horiz_speed / kUnit);

        // The slide runs out: still crouched until the button says otherwise
        p.run(3.0f);
        CHECK_F(!a.qm_state.sliding && a.player_char.crouching && std::fabs(a.qm_state.horiz_speed - 80.0f * kUnit) < 3.0f * kUnit, "%s, %s: a slide that ran out leaves a crouch walk", who, game);
        p.crouch_off(toggle);
        p.run(0.3f);
        CHECK_F(!a.player_char.crouching && !a.input.crouch_latched(), "%s, %s: and the button stands up", who, game);

        // Backwards
        a.slide_any_direction = true;
        p.let_go();
        p.place(lane + Vec3{0.0f, 12.0f, 0.0f}, 0.0f);
        p.fwd = -1.0f;
        p.run(0.6f);
        p.crouch_on(toggle);
        const float back = -a.qm_state.vel[1];
        p.run(0.3f);
        CHECK_F(a.qm_state.sliding && back > 300.0f * kUnit, "%s, %s: slides backwards (%.0f u/s)", who, game, back / kUnit);
        a.slide_any_direction = false;
        p.let_go();
        a.input.release_crouch();
    }
    // On a wall every press lets go, and nobody is left crouched
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    p.place({a.gym.pilot_course.yard_x + 1.65f, 112.0f, 3.0f}, 0.0f, {1.5f, 9.0f, 2.0f});
    p.fwd = 1.0f;
    p.run(0.3f);
    const bool ran = a.qm_state.wall_running != 0;
    p.crouch_on(toggle);
    p.run(0.05f);
    CHECK_F(ran && !a.qm_state.wall_running && !a.input.crouch_latched(), "%s: crouch lets go of a wall", who);
    p.let_go();
    // Wall Run While Crouching: crouched before the wall it runs on, the next press on the wall lets go
    a.set_tune({TunePart::Movement, QM_PRESET_TITANFALL2}, QMT_WALL_CROUCH, 1.0f);
    p.place({a.gym.pilot_course.yard_x + 1.40f, 112.0f, 3.0f}, 0.0f, {1.5f, 9.0f, 2.0f});
    p.fwd = 1.0f;
    p.crouch_on(toggle);
    const bool before = !a.qm_state.wall_running;
    p.run(0.5f);
    CHECK_F(before && a.qm_state.wall_running && a.player_char.crouching, "%s: crouched before the wall it runs on", who);
    if (!toggle) {
        p.crouch_off(false);
        CHECK_F(a.qm_state.wall_running, "%s: letting go of crouch keeps the run", who);
    }
    p.crouch_on(toggle);
    p.run(0.05f);
    CHECK_F(!a.qm_state.wall_running && !a.input.crouch_latched(), "%s: the next press lets go of the wall", who);
    p.let_go();
    a.reset_tune({TunePart::Movement, QM_PRESET_TITANFALL2});
}

void test_endings(Player& p) {
    SandboxApp& a = p.a;
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    p.choice() = true;
    const Vec3 lane{a.gym.pilot_course.yard_x, 116.0f, 0.02f};
    char who[96];
    std::snprintf(who, sizeof(who), "%s, %.0f fps", dev_name(p), 1.0f / p.dt);
    const auto latch = [&] {
        a.ui_open = false;
        p.let_go();
        a.input.release_crouch();
        p.place(lane, 0.0f);
        p.run(0.1f);
        p.crouch_on(true);
        p.run(0.1f);
        return a.input.crouch_latched() && a.player_char.crouching;
    };
    const auto standing = [&] {
        p.run(0.4f);
        return !a.input.crouch_latched() && !a.player_char.crouching;
    };
    struct End { const char* name; void (*act)(Player&); };
    static const End ends[] = {
        {"a second press", [](Player& q) { q.crouch_on(true); }},
        {"a jump", [](Player& q) { q.jump = true; q.frame(); q.jump = false; q.run(1.2f); }},
        {"a teleport", [](Player& q) { q.a.teleport(TeleportId::HubSpawn); }},
        {"a reset", [](Player& q) { q.a.reset_player(); }},
        {"the quick reset", [](Player& q) { q.a.perform_apex_quick_reset(); }},
        {"falling off the map", [](Player& q) { q.place({q.a.gym.pilot_course.yard_x, 116.0f, -60.0f}, 0.0f); q.run(0.1f); }},
        {"another movement mode and back", [](Player& q) { q.a.toggle_pogo_mode(); q.run(0.1f); q.a.toggle_pogo_mode(); }},
        {"the menu", [](Player& q) { q.a.ui_open = true; q.a.controller_ui_focus = true; q.run(0.05f); q.a.ui_open = false; q.a.controller_ui_focus = false; }},
        {"losing the window's focus", [](Player& q) { q.a.input.clear_transient_state(); for (int i = 0; i < 5; ++i) q.frame(false); }},
        {"changing the button to Hold", [](Player& q) { q.choice() = false; q.frame(); q.choice() = true; }},
        {"Reset All Defaults", [](Player& q) { q.a.reset_all_defaults(); q.frame(); q.choice() = true; }},
        {"a parkour run", [](Player& q) { q.a.enter_parkour(); q.frame(); q.a.leave_parkour(); q.a.ui_open = false; }},
    };
    for (const End& e : ends) {
        const bool was = latch();
        e.act(p);
        a.ui_open = false;
        CHECK_F(was && standing(), "%s: %s ends a toggled crouch (was on %d, latched %d, crouching %d)", who, e.name, was, a.input.crouch_latched(), a.player_char.crouching);
    }
    // The button is down while the window comes back: nothing until it is pressed anew
    latch();
    p.crouch = true;
    a.input.clear_transient_state();
    p.run(0.1f);
    const bool quiet = !a.input.crouch_latched();
    p.crouch = false;
    p.frame();
    p.crouch_on(true);
    CHECK_F(quiet && a.input.crouch_latched(), "%s: a button held through a focus change waits for a new press", who);

    // Two buttons at once
    p.other_choice() = false;
    CHECK_F(latch(), "%s: toggled", who);
    p.other = true;
    p.run(0.1f);
    const bool both = a.player_char.crouching;
    p.other = false;
    CHECK_F(both && standing(), "%s: a held button takes over, and letting it go stands up", who);
    p.other = true;
    p.run(0.1f);
    p.crouch_on(true);
    p.other = false;
    p.run(0.1f);
    CHECK_F(a.input.crouch_latched() && a.player_char.crouching, "%s: toggled while another is held, it stays crouched", who);
    p.crouch_on(true);
    CHECK_F(standing(), "%s: until the next press", who);
    p.other_choice() = true;
    CHECK_F(latch(), "%s: toggled", who);
    p.other = true;
    p.frame();
    p.other = false;
    CHECK_F(standing(), "%s: with two toggles either stands up", who);
    p.other_choice() = false;

    // The other modes read their buttons as before: down is down, up is up
    static const struct { const char* name; void (*toggle)(SandboxApp&); } modes[] = {
        {"Pogo", [](SandboxApp& s) { s.toggle_pogo_mode(); }}, {"Rope Swing", [](SandboxApp& s) { s.toggle_rope_mode(); }},
        {"Web Swing", [](SandboxApp& s) { s.toggle_web_mode(); }}, {"Maneuver Gear", [](SandboxApp& s) { s.toggle_gear_mode(); }},
        {"Wall Ride", [](SandboxApp& s) { s.toggle_wall_ride_mode(); }},
    };
    for (const auto& m : modes) {
        latch();
        m.toggle(a);
        p.run(0.1f);
        const bool fresh = !a.input.crouch_latched();
        p.crouch = true;
        p.frame();
        p.crouch = false;
        p.frame();
        CHECK_F(fresh && !a.input.crouch_latched(), "%s: %s has no toggled crouch", who, m.name);
        m.toggle(a);
        CHECK_F(standing(), "%s: standing after %s", who, m.name);
    }
    p.let_go();
}

void test_settings(SandboxApp& a) {
    const ControlBindings def{};
    CHECK(def.pad_crouch_alt_toggle && !def.pad_crouch_toggle && !def.crouch_toggle && !def.crouch_alt_toggle, "R3 toggles, the others are held");
    SandboxSettings old{}, back{};
    CHECK(deserialize_sandbox_settings_ini("bind_pad_crouch_alt=7\nbind_crouch=29\n", old) && old.bindings.pad_crouch_alt == 7 && old.bindings.pad_crouch_alt_toggle && !old.bindings.crouch_toggle,
          "an old file loads, and the choice goes with the second button, whichever that is");
    a.input.bindings.crouch_toggle = a.input.bindings.pad_crouch_toggle = a.input.bindings.crouch_alt_toggle = true;
    a.input.bindings.pad_crouch_alt_toggle = false;
    CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), back) && back.bindings.crouch_toggle && back.bindings.crouch_alt_toggle &&
              back.bindings.pad_crouch_toggle && !back.bindings.pad_crouch_alt_toggle, "all four are saved");
    a.set_keyboard_layout(KeyboardLayout::Esdf, false);
    CHECK(a.input.bindings.crouch_toggle, "changing the keyboard layout keeps them");
    a.input.reset_bindings();
    CHECK(a.input.bindings.pad_crouch_alt_toggle && !a.input.bindings.pad_crouch_toggle && !a.input.bindings.crouch_toggle && !a.input.bindings.crouch_alt_toggle, "Reset Bindings resets them");
    // A press shorter than a frame
    CrouchButtons c;
    CrouchButtons::In in;
    in.toggle[CrouchButtons::PadAlt] = in.allowed[CrouchButtons::PadAlt] = in.tapped[CrouchButtons::PadAlt] = true;
    const CrouchButtons::Out on = c.step(in);
    in.tapped[CrouchButtons::PadAlt] = false;
    const CrouchButtons::Out stays = c.step(in);
    CHECK(on.held && on.pressed && on.toggled_on && stays.held && !stays.pressed, "a very short press counts once");
}

} // namespace

int main() {
    // Only the test's own controller: leave the ones plugged into this PC alone
    for (const char* driver : {"SDL_JOYSTICK_HIDAPI", "SDL_XINPUT_ENABLED", "SDL_JOYSTICK_RAWINPUT", "SDL_JOYSTICK_DIRECTINPUT", "SDL_JOYSTICK_WGI", "SDL_JOYSTICK_GAMEINPUT"})
        SDL_SetHint(driver, "0");
    SandboxApp app{};
    if (!app.init_headless()) return 1;
    app.adv_persist_to_disk = false;
    app.settings_autosave = false;
    app.fa_force_original_aim = true;
    app.touch_controls_enabled = false;
    app.ui_open = false;
    test_settings(app);
    app.enter_pilot_course(true);

    SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    for (const Dev dev : {Dev::Keys, Dev::Sdl, Dev::WebHid}) {
        Player p{app, dev};
        SDL_JoystickID id = 0;
        if (dev == Dev::Sdl) {
            SDL_VirtualJoystickDesc desc;
            SDL_INIT_INTERFACE(&desc);
            desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
            desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            desc.name = "Crouch test pad";
            id = SDL_AttachVirtualJoystick(&desc);
            app.input.gamepads_disabled = false;
            SDL_Event added{};
            added.type = SDL_EVENT_GAMEPAD_ADDED;
            added.gdevice.which = id;
            app.input.process_event(added, false, false);
            p.pad = SDL_OpenJoystick(id);
            CHECK(p.pad && app.input.has_gamepad(), "a virtual controller connects");
            if (!p.pad) continue;
        }
        if (dev == Dev::WebHid) app.input.set_webhid_connected(true, 0);
        for (const float fps : {30.0f, 240.0f}) {
            p.dt = 1.0f / fps;
            for (const bool alt : {false, true}) {
                p.alt = alt;
                for (const bool toggle : {false, true}) {
                    app.input.reset_bindings();
                    test_moves(p, toggle);
                }
                app.input.reset_bindings();
                test_endings(p);
            }
        }
        if (dev == Dev::Keys) continue;
        // The controller goes away while its crouch is on
        p.alt = true;
        p.let_go();
        p.place({app.gym.pilot_course.yard_x, 116.0f, 0.02f}, 0.0f);
        p.crouch_on(true);
        p.run(0.1f);
        const bool was = app.input.crouch_latched() && app.player_char.crouching;
        if (dev == Dev::Sdl) {
            SDL_Event gone{};
            gone.type = SDL_EVENT_GAMEPAD_REMOVED;
            gone.gdevice.which = id;
            SDL_CloseJoystick(p.pad);
            p.pad = nullptr;
            SDL_DetachVirtualJoystick(id); // or the scan for others finds it again
            app.input.process_event(gone, false, false);
        } else {
            app.input.set_webhid_connected(false, 0);
        }
        for (int i = 0; i < 100; ++i) app.step_frame(1.0f / 240.0f, true);
        CHECK_F(was && !app.input.has_gamepad() && !app.input.crouch_latched() && !app.player_char.crouching, "%s: losing the controller stands up (was on %d, controller %d, latched %d, crouching %d)", dev_name(p), was, app.input.has_gamepad(), app.input.crouch_latched(), app.player_char.crouching);
    }
    app.shutdown();
    std::printf("crouch_toggle_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
