// Headless integration test for the Titanfall 2 preset: the real SandboxApp + Jolt world on the
// Pilot Course and Pilot Yard. A small scripted player runs the course at several frame rates.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>

namespace {

using namespace sb;

int g_pass = 0;
int g_fail = 0;

#define CHECK_F(cond, fmt, ...)                                                    \
    do {                                                                           \
        char _buf[512];                                                            \
        std::snprintf(_buf, sizeof(_buf), fmt, __VA_ARGS__);                       \
        if (cond) {                                                                \
            g_pass++;                                                              \
            std::printf("[PASS] %s\n", _buf);                                      \
        } else {                                                                   \
            g_fail++;                                                              \
            std::fprintf(stderr, "[FAIL] %s (%s:%d)\n", _buf, __FILE__, __LINE__); \
        }                                                                          \
    } while (0)
#define CHECK(cond, msg) CHECK_F(cond, "%s", msg)

float hspeed(const SandboxApp& a) { return qm_horiz_speed(a.qm_state.vel); }

void place(SandboxApp& a, Vec3 pos, float yaw, Vec3 vel = {}) {
    a.physics.teleport_player(pos);
    a.player_char = a.physics.query_character_state();
    qm_state_init(&a.qm_state, &a.qm_params);
    a.qm_state.pos[0] = pos.x; a.qm_state.pos[1] = pos.y; a.qm_state.pos[2] = pos.z;
    a.qm_state.vel[0] = vel.x; a.qm_state.vel[1] = vel.y; a.qm_state.vel[2] = vel.z;
    a.qm_state.air_sec = 0.5f;
    a.cam_yaw_rad = yaw;
    a.cam_pitch_rad = 0.0f;
    a.reset_apex_subsystems();
    a.sim_accumulator = 0.0;
}

InputFrame drive(float fwd, float right = 0.0f, bool jump = false, bool crouch = false) {
    InputFrame in{};
    in.move_forward = fwd;
    in.move_right = right;
    in.jump_pressed = jump;
    in.jump_held = jump;
    in.crouch_held = crouch;
    return in;
}

void run(SandboxApp& a, const InputFrame& in, float sec, float dt = 1.0f / 120.0f) {
    for (int i = 0; i < static_cast<int>(sec / dt + 0.5f); ++i) a.step_frame(in, dt);
}

void write_file(const std::string& path, const std::string& text) {
    std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
}

bool pilot_defaults_on(const SandboxApp& a) {
    qm_params_t want{};
    qm_preset_defaults(QM_PRESET_TITANFALL2, &want);
    want.slide_no_cooldown = a.qm_params.slide_no_cooldown; // the player's choice, not the preset's
    return a.pilot_preset_active() && std::memcmp(&a.qm_params, &want, sizeof(want)) == 0 && a.qm_params.wall_run_enabled &&
           a.show_apex_hud && a.active_traversal_cfg().enabled && a.active_traversal_cfg().airborne_only &&
           a.pilot_camera_tilt == 1.0f && a.input.bindings.auto_sprint_apex && a.grapple_active() &&
           a.active_gr_params().solver == GR_SOLVER_REEL && gr_charges(&a.active_gr_params(), &a.gr_state) == 2;
}

// The capsule really has this height: the lowest ceiling the standing player fits under
void test_player_height(SandboxApp& a) {
    const auto near = [](float x, float y) { return std::fabs(x - y) < 0.002f; };
    const PlayerBody def = a.physics.player_body();
    CHECK_F(near(def.height, 1.60f) && near(def.eye, 1.50f) && near(a.smoothed_eye_h, 1.50f) && def.crouch < 1.0f && def.crouch_eye < def.crouch,
            "default body %.2f m, eyes %.2f, crouched %.2f / %.2f", def.height, def.eye, def.crouch, def.crouch_eye);
    const PlayerBody low = PlayerBody::of_height(0.5f), high = PlayerBody::of_height(9.0f);
    CHECK(near(PlayerBody::of_height(-1.0f).height, 0.0f) && near(high.height, 4.0f) && near(PlayerBody::of_height(NAN).height, 1.6f), "height stays in range");
    CHECK(near(low.crouch / low.height, high.crouch / high.height) && near(low.eye / low.height, high.eye / high.height), "crouch and eyes keep their proportion");

    SandboxSettings s{};
    CHECK(deserialize_sandbox_settings_ini("gun_audio_volume=0.5\n", s) && near(s.player_height_m, 1.6f), "an old save gets 1.6 m");
    s.player_height_m = 1.85f;
    SandboxSettings back{};
    CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(s), back) && near(back.player_height_m, 1.85f), "a chosen height is saved");

    // Live changes on the floor: feet stay, eyes follow, nobody sinks or hops
    a.teleport(TeleportId::HubSpawn);
    run(a, drive(0.0f), 0.3f);
    const float floor_z = a.player_char.feet_pos.z;
    bool steady = true;
    for (const float h : {2.0f, 1.4f, 1.8f, 1.6f}) {
        a.player_height_m = h;
        for (int i = 0; i < 90; ++i) {
            a.step_frame(drive(0.0f), 1.0f / 120.0f);
            steady = steady && a.player_char.on_ground && std::fabs(a.player_char.feet_pos.z - floor_z) < 0.03f;
        }
        steady = steady && std::fabs(a.smoothed_eye_h - h * 0.9375f) < 0.01f;
    }
    CHECK(steady, "changing height live keeps the feet on the floor and moves the eyes");

    // The 1.35 m tunnel: every height slides through crouched, none stands up inside, growing waits outside
    for (const float h : {1.4f, 1.6f, 2.0f}) {
        a.player_height_m = h;
        place(a, {-41.0f, -22.0f, 0.05f}, 0.0f);
        run(a, drive(1.0f), 1.5f);
        const float standing_y = a.player_char.feet_pos.y;
        place(a, {-41.0f, -21.0f, 0.05f}, 0.0f);
        run(a, drive(1.0f, 0.0f, false, true), 1.2f);
        run(a, drive(0.0f), 0.3f);
        const bool inside = a.player_char.feet_pos.y > -19.0f && a.player_char.feet_pos.y < -9.0f && a.player_char.crouching;
        const Vec3 in = a.player_char.feet_pos;
        a.player_height_m = 2.0f;
        run(a, drive(0.0f), 0.3f);
        const bool held = length(a.player_char.feet_pos - in) < 0.1f && a.player_char.crouching;
        for (int i = 0; i < 900 && a.player_char.feet_pos.y < -7.0f; ++i) a.step_frame(drive(1.0f, 0.0f, false, true), 1.0f / 120.0f);
        run(a, drive(0.0f), 0.4f);
        CHECK_F(standing_y < -19.4f && inside && held && !a.player_char.crouching && near(a.physics.player_body().height, 2.0f),
                "%.1f m: tunnel only crouched, grows inside without harm, stands up outside (y %.1f, %.1f, %.1f)", h, standing_y, in.y, a.player_char.feet_pos.y);
    }
    // Standing under a ceiling too low for the new height: keeps the old body until there is room
    {
        PhysicsWorld w;
        MeshData room;
        room.add_box({0, 0, -0.5f}, {5, 5, 0.5f}, {1, 1, 1}, 1.0f);
        room.add_box({0, 0, 2.2f}, {2, 2, 0.5f}, {1, 1, 1}, 1.0f); // underside at 1.7 m
        w.set_player_body(PlayerBody::of_height(1.6f));
        w.init(room, {0, 0, 0.02f});
        const bool refused = !w.set_player_body(PlayerBody::of_height(2.0f)) && near(w.player_body().height, 1.6f);
        w.teleport_player({3.5f, 0, 0.02f});
        CHECK(refused && w.set_player_body(PlayerBody::of_height(2.0f)), "no headroom: waits, then grows");
    }

    a.player_height_m = PlayerBody::kDefaultHeight;
    a.teleport(TeleportId::HubSpawn);
    a.toggle_pogo_mode();
    const float pogo = a.physics.player_body().height;
    a.toggle_pogo_mode();
    const float back_fps = a.player_char.eye_height;
    a.toggle_rope_mode();
    const float rope = a.physics.player_body().height;
    a.toggle_rope_mode();
    CHECK(near(pogo, 1.8f) && near(rope, 1.8f) && near(back_fps, 1.5f) && near(a.player_char.eye_height, 1.5f), "Pogo and Rope Swing keep their own body");
    // The other modes too, whatever height the player chose, and it comes back afterwards
    for (const float h : {1.6f, 0.0f, 4.0f}) {
        a.teleport(TeleportId::HubSpawn);
        a.player_height_m = h;
        run(a, drive(0.0f), 0.2f);
        const auto body_in = [&](auto enter, auto leave) {
            enter();
            const float in = a.physics.player_body().height, eye = a.player_char.eye_height;
            leave();
            a.step_frame(drive(0.0f), 1.0f / 60.0f);
            return near(in, 1.8f) && near(eye, 1.62f) && a.physics.player_body().height == h;
        };
        const bool gear = body_in([&] { a.toggle_gear_mode(); }, [&] { a.toggle_gear_mode(); });
        const bool web  = body_in([&] { a.toggle_web_mode(); }, [&] { a.toggle_web_mode(); });
        const bool park = body_in([&] { a.enter_parkour(); }, [&] { a.leave_parkour(); a.ui_open = false; });
        CHECK_F(gear && web && park, "%.1f m: Maneuver Gear, Web Swing and Parkour play with the 1.80 m body (%d %d %d)", h, gear, web, park);
    }
    a.player_height_m = PlayerBody::kDefaultHeight;
    a.teleport(TeleportId::HubSpawn);
}

// Random play from every start point at the current height; counts what went wrong.
struct Romp { int bad = 0, falls = 0; float path = 0.0f, top = 0.0f; };
Romp romp(SandboxApp& a, float sec, bool change_height = false) {
    Romp r{};
    unsigned seed = 11;
    const auto pick = [&](unsigned n) { seed = seed * 1664525u + 1013904223u; return (seed >> 16) % n; };
    for (const TeleportId t : {TeleportId::HubSpawn, TeleportId::MovementWing, TeleportId::ApexPlayground, TeleportId::PilotCourse, TeleportId::PilotYard}) {
        a.teleport(t);
        InputFrame in{};
        for (int i = 0; i < static_cast<int>(sec * 60.0f); ++i) {
            if (i % 20 == 0) {
                if (change_height && pick(2)) a.player_height_m = std::array{0.0f, 4.0f, 0.02f, 1.6f}[pick(4)];
                in = drive(pick(4) ? 1.0f : -1.0f, static_cast<float>(pick(3)) - 1.0f, pick(3) == 0, pick(4) == 0);
                in.sprint_held = true;
                a.cam_yaw_rad += static_cast<float>(pick(100)) * 0.02f - 1.0f;
            } else {
                in.jump_pressed = false;
            }
            const Vec3 was = a.player_char.feet_pos;
            a.step_frame(in, 1.0f / 60.0f);
            const Vec3 p = a.player_char.feet_pos, v = a.player_char.velocity, e = a.eye_position();
            const bool finite = std::isfinite(p.x + p.y + p.z + v.x + v.y + v.z + e.z + a.qm_state.vel[0] + a.qm_state.vel[2]);
            const float moved = length(p - was);
            const bool reset = moved > 3.0f;
            r.falls += reset;
            if (!reset) r.path += moved;
            r.top = std::max(r.top, length(v));
            r.bad += !finite || length(v) > 80.0f || std::fabs(p.x) > 400.0f || std::fabs(p.y) > 600.0f || e.z < p.z;
            if (!finite) return r;
        }
    }
    return r;
}

void test_extreme_heights(SandboxApp& a) {
    const PlayerBody zero = PlayerBody::of_height(0.0f), normal = PlayerBody::of_height(1.4f), giant = PlayerBody::of_height(4.0f);
    CHECK_F(zero.height == 0.0f && zero.eye == PlayerBody::kMinEye && zero.crouch_eye == PlayerBody::kMinEye && zero.radius < 0.01f && zero.radius > 0.0f && normal.radius == 0.35f && giant.radius == 0.35f,
            "0 m is tiny in width too (radius %.4f m); from 1.4 m up the width is the usual one", zero.radius);

    int usual_falls = 0; // the random route runs off the map edge at any height
    for (const float h : {1.6f, 0.0f, 0.02f, 4.0f}) {
        a.teleport(TeleportId::HubSpawn);
        a.player_height_m = h;
        run(a, drive(0.0f), 1.0f);
        const bool applied = a.physics.player_body().height == h && a.player_char.on_ground && std::fabs(a.eye_position().z - a.player_char.feet_pos.z - std::max(0.02f, h * 0.9375f)) < 0.01f;
        const Vec3 at = a.eye_position();
        const float eye = a.physics.raycast_world(at, {0.0f, 0.0f, -1.0f}, 9.0f).distance;
        const Romp r = romp(a, 5.0f);
        if (h == 1.6f) usual_falls = r.falls;
        CHECK_F(applied && r.bad == 0 && r.falls <= usual_falls && r.path > 80.0f, "%.2f m: eyes %.2f m above the floor, random play stays sound (%.0f m travelled, %d bad, %d falls)",
                h, eye, r.path, r.bad, r.falls);
        SandboxSettings s{};
        CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), s) && s.player_height_m == h, "and is saved exactly");
        a.player_height_m = 1.6f;
        a.apply_settings(s);
        a.step_frame(drive(0.0f), 1.0f / 60.0f);
        CHECK(a.player_height_m == h, "and loads again");
    }
    const Romp mix = romp(a, 8.0f, true);
    CHECK_F(mix.bad == 0 && mix.falls == 0, "jumping between the extremes in play stays sound (%d bad, %d falls)", mix.bad, mix.falls);
    SandboxSettings broken{};
    CHECK(deserialize_sandbox_settings_ini("player_height_m=nan\n", broken) && broken.player_height_m == 1.6f &&
          deserialize_sandbox_settings_ini("player_height_m=1e9\n", broken) && broken.player_height_m == 4.0f, "a damaged save still gives a usable height");

    // Tiny in the corner of a room, then normal and giant again without walking away first; a low roof still waits
    PhysicsWorld w;
    MeshData room;
    room.add_box({0, 0, -0.5f}, {5, 5, 0.5f}, {1, 1, 1}, 1.0f);
    room.add_box({3, 0, 3}, {1, 5, 3}, {1, 1, 1}, 1.0f);
    room.add_box({0, 3, 3}, {5, 1, 3}, {1, 1, 1}, 1.0f);
    room.add_box({-3, -3, 2.5f}, {1, 1, 0.5f}, {1, 1, 1}, 1.0f); // underside at 2 m
    w.set_player_body(zero);
    w.init(room, {1.97f, 1.97f, 0.02f});
    const bool grew = w.set_player_body(PlayerBody::of_height(1.6f)) && w.set_player_body(giant);
    const Vec3 p = w.query_character_state().feet_pos;
    CHECK_F(grew && p.x < 1.7f && p.y < 1.7f && p.x > 0.5f && p.y > 0.5f, "growing in a corner steps aside (%.2f, %.2f)", p.x, p.y);
    w.set_player_body(zero);
    w.teleport_player({-3.0f, -3.0f, 0.02f});
    const bool waits = w.set_player_body(PlayerBody::of_height(1.6f)) && !w.set_player_body(giant) && w.player_body().height == 1.6f;
    w.teleport_player({0.0f, 0.0f, 0.02f});
    CHECK(waits && w.set_player_body(giant), "4 m waits under a low roof");

    // The camera stays clear of the floor and of a wall the tiny player leans on (the near plane is 8 mm there)
    a.player_height_m = 0.0f;
    a.enter_pilot_course(true);
    place(a, {a.gym.pilot_course.yard_x + 1.5f, 125.0f, 0.02f}, -kPi * 0.5f);
    run(a, drive(1.0f), 1.0f);
    const float wall = a.physics.raycast_world(a.eye_position(), {1.0f, 0.0f, 0.0f}, 5.0f).distance;
    const float ground = a.physics.raycast_world(a.eye_position(), {0.0f, 0.0f, -1.0f}, 5.0f).distance;
    CHECK_F(wall > 0.018f && wall < 0.05f && ground > 0.018f && ground < 0.05f, "0 m: the eye is %.3f m from a wall it leans on and %.3f m above the floor", wall, ground);

    // For the notes: what changes at the extremes
    for (const float h : {0.0f, 1.6f, 4.0f}) {
        a.player_height_m = h;
        a.teleport(TeleportId::PilotYard);
        int runs = 0, mantles = 0, spawns = 0;
        for (int t = 0; t < static_cast<int>(TeleportId::Count); ++t) {
            a.teleport(static_cast<TeleportId>(t));
            run(a, drive(0.0f), 0.3f);
            const Vec3 at = a.player_char.feet_pos;
            run(a, drive(1.0f), 0.5f);
            spawns += a.physics.player_body().height == h && length(a.player_char.feet_pos - at) > 0.5f;
        }
        unsigned seed = 3;
        for (const TeleportId t : {TeleportId::PilotCourse, TeleportId::PilotYard, TeleportId::ApexPlayground}) {
            a.teleport(t);
            bool was_run = false, was_mantle = false;
            for (int i = 0; i < 3600; ++i) {
                seed = seed * 1664525u + 1013904223u;
                if (i % 60 == 0) a.cam_yaw_rad += static_cast<float>(seed >> 16 & 255) / 255.0f - 0.5f;
                InputFrame in = drive(1.0f, 0.0f, i % 40 == 0);
                in.sprint_held = true;
                a.step_frame(in, 1.0f / 60.0f);
                const bool wr = a.qm_state.wall_running != 0, mt = a.apex_traversal.is_active();
                runs += wr && !was_run;
                mantles += mt && !was_mantle;
                was_run = wr;
                was_mantle = mt;
            }
        }
        std::printf("       %.1f m: %d of %d start points playable, %d wall runs, %d mantles in three minutes of blind running\n", h, spawns, static_cast<int>(TeleportId::Count), runs, mantles);
    }
    a.player_height_m = PlayerBody::kDefaultHeight;
    a.teleport(TeleportId::HubSpawn);
    run(a, drive(0.0f), 0.3f);
    CHECK(a.physics.player_body().height == 1.6f && a.player_char.on_ground && std::fabs(a.eye_position().z - 1.52f) < 0.03f, "back to 1.6 m");
}

// Must run first: it looks at the app exactly as a new player gets it.
void test_default_movement(SandboxApp& a) {
    const std::string saved_path = a.settings_path;
    const std::string ini = "pilot_default_test.ini";
    a.settings_path = ini;
    std::remove(ini.c_str());

    CHECK(pilot_defaults_on(a), "a fresh start is Titanfall 2 with wall run, mantle, camera tilt, HUD and auto-sprint");
    CHECK(!a.load_settings(false) && pilot_defaults_on(a), "no settings file keeps the fresh start");

    // The first quick choice (gyro, flick, fullscreen) writes a whole file; the next launch must match
    CHECK(a.persist_player_prefs(), "quick choice saved");
    a.set_qm_preset(QM_PRESET_QUAKE_VQ3);
    CHECK(a.load_settings(false) && pilot_defaults_on(a), "a file written by a quick choice still starts in Titanfall 2");

    // Every saved preset and HUD choice survives a restart
    for (int p = 0; p < QM_PRESET_COUNT; ++p) {
        for (int hud = 0; hud <= 1; ++hud) {
            a.set_qm_preset(static_cast<qm_preset_id_t>(p));
            a.show_apex_hud = hud != 0;
            const bool grapple = a.grapple_enabled, traversal = a.apex_traversal_cfg.enabled;
            const bool saved = a.save_settings();
            a.set_qm_preset(p == QM_PRESET_TITANFALL2 ? QM_PRESET_APEX_LEGENDS : QM_PRESET_TITANFALL2);
            const bool loaded = a.load_settings(false);
            CHECK_F(saved && loaded && a.qm_preset == p && a.show_apex_hud == (hud != 0) && a.grapple_enabled == grapple &&
                        a.apex_traversal_cfg.enabled == traversal,
                    "saved %s with HUD %s is kept", qm_preset_name(static_cast<qm_preset_id_t>(p)), hud ? "on" : "off");
        }
    }

    // Files from before the HUD existed, and files that never named a preset
    a.reset_all_defaults();
    write_file(ini, "settings_rev=13\nqm_preset=0\n");
    CHECK(a.load_settings(false) && a.qm_preset == QM_PRESET_QUAKE_VQ3 && !a.show_apex_hud,
          "an older file with Quake VQ3 stays on it, without the pilot HUD");
    a.reset_all_defaults();
    write_file(ini, "settings_rev=14\nfire_rpm=500\n");
    CHECK(a.load_settings(false) && pilot_defaults_on(a), "a file with no preset uses the default");

    a.set_qm_preset(QM_PRESET_APEX_LEGENDS);
    a.input.bindings.auto_sprint_apex = false;
    a.pilot_camera_tilt = 0.0f;
    a.reset_all_defaults();
    CHECK(pilot_defaults_on(a), "Reset All Defaults leads back to Titanfall 2");

    std::remove(ini.c_str());
    a.settings_path = saved_path;
}

void test_default_in_spawn_area_and_modes(SandboxApp& a) {
    a.reset_all_defaults();
    a.teleport(TeleportId::HubSpawn);
    run(a, drive(0.0f), 0.3f);
    CHECK(a.player_char.on_ground && hspeed(a) < 0.05f, "stands still at the spawn");
    for (int dir = 0; dir < 4; ++dir) {
        a.teleport(TeleportId::HubSpawn);
        const Vec3 from = a.player_char.feet_pos;
        run(a, drive(dir == 0 ? 1.0f : dir == 1 ? -1.0f : 0.0f, dir == 2 ? 1.0f : dir == 3 ? -1.0f : 0.0f), 0.6f);
        CHECK_F(length(a.player_char.feet_pos - from) > 1.5f && a.player_char.on_ground, "walks out of the spawn, direction %d: %.1f m",
                dir, length(a.player_char.feet_pos - from));
    }
    a.teleport(TeleportId::HubSpawn);
    a.step_frame(drive(0.0f, 0.0f, true), 1.0f / 120.0f);
    run(a, drive(0.0f), 0.3f);
    const bool rose = a.player_char.feet_pos.z > 0.5f;
    run(a, drive(0.0f), 2.0f);
    CHECK(rose && a.player_char.on_ground, "jumps and lands at the spawn");

    // Modes that do not choose a movement leave the player's preset alone
    a.start_drill();
    run(a, drive(0.0f), 0.5f);
    CHECK(a.drill.active() && a.pilot_preset_active(), "aim drill starts with the current movement");
    a.stop_drill();
    a.start_adv_trainer();
    run(a, drive(0.0f), 0.5f);
    CHECK(a.adv_trainer.active() && a.pilot_preset_active(), "aim trainer starts with the current movement");
    a.stop_adv_trainer();
    a.start_duel();
    run(a, drive(1.0f), 4.0f);
    CHECK(a.duel.active() && a.pilot_preset_active() && a.player_char.feet_pos.z > -0.1f, "duel runs with the current movement");
    a.stop_duel();
    a.toggle_pogo_mode();
    run(a, drive(1.0f), 0.5f);
    const bool pogo_on = a.pogo.active;
    a.toggle_pogo_mode();
    CHECK(pogo_on && !a.pogo.active && pilot_defaults_on(a), "Pogo hands back the same movement");

    a.enter_apex_playground(false);
    CHECK(a.qm_preset == QM_PRESET_APEX_LEGENDS && a.grapple_active() && a.apex_traversal_cfg.enabled,
          "Apex Playground still switches to Apex");
    a.reset_all_defaults();
    a.enter_apex_playground(true);
    CHECK(a.qm_preset == QM_PRESET_APEX_LEGENDS && a.grapple_active(), "Apex Course still switches to Apex");
    a.reset_all_defaults();
    a.teleport(TeleportId::HubSpawn);
}

void test_preset_and_settings(SandboxApp& a) {
    a.set_qm_preset(QM_PRESET_APEX_LEGENDS);
    const float apex_rise = a.apex_traversal_cfg.qt.max_rise;
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    CHECK(a.grapple_active() && a.active_gr_params().solver == GR_SOLVER_REEL && a.active_traversal_cfg().airborne_only,
          "preset uses its own mantle and grapple");
    a.pilot_camera_tilt = 0.4f;
    a.pilot_slide_tilt = 0.3f;
    SandboxSettings out{};
    CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), out) &&
              out.qm_preset == QM_PRESET_TITANFALL2 && std::fabs(out.pilot_camera_tilt - 0.4f) < 1e-4f &&
              std::fabs(out.pilot_slide_tilt - 0.3f) < 1e-4f,
          "preset, camera tilt and slide tilt survive a settings round trip");
    a.pilot_camera_tilt = 1.0f;
    a.pilot_slide_tilt = 1.0f;
    a.set_qm_preset(QM_PRESET_APEX_LEGENDS);
    CHECK(a.grapple_active() && a.active_gr_params().solver == GR_SOLVER_R5 && a.apex_traversal_cfg.enabled &&
              a.apex_traversal_cfg.qt.max_rise == apex_rise &&
              !a.active_traversal_cfg().airborne_only,
          "Apex preset comes back unchanged");
    CHECK(a.apex_traversal_cfg.game_climb && a.detailed_slide_active(), "Apex uses the game's climb and slide handling");
    a.set_qm_preset(QM_PRESET_APEX_CLASSIC);
    CHECK(a.grapple_active() && a.active_gr_params().solver == GR_SOLVER_ROPE &&
              a.apex_traversal_cfg.enabled && a.show_apex_hud && !a.apex_traversal_cfg.game_climb &&
              !a.detailed_slide_active() && a.apex_traversal_cfg.qt.max_rise == apex_rise,
          "the original port values keep grapple, HUD and their own climb");
    CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), out) &&
              out.qm_preset == 7 && out.apex_original_values, "the original port choice survives a settings round trip");
    a.enter_apex_playground(false);
    CHECK(a.qm_preset == QM_PRESET_APEX_CLASSIC, "the playground keeps the original port values when they are chosen");
    // The choice belongs to Apex, so it outlasts a visit to another preset and a restart there
    a.set_qm_preset(QM_PRESET_QUAKE_VQ3);
    const SandboxSettings other = a.capture_settings();
    a.apex_original_values = false;
    a.apply_settings(other);
    CHECK(a.qm_preset == QM_PRESET_QUAKE_VQ3 && a.apex_preset() == QM_PRESET_APEX_CLASSIC, "the choice is saved while another preset is on");
    a.enter_apex_playground(false);
    CHECK(a.qm_preset == QM_PRESET_APEX_CLASSIC, "and comes back with Apex");
    a.set_qm_preset(QM_PRESET_APEX_LEGENDS);
    a.set_qm_preset(QM_PRESET_QUAKE_VQ3);
    a.enter_apex_playground(false);
    CHECK(a.qm_preset == QM_PRESET_APEX_LEGENDS, "the playground uses game data otherwise");
    // Files from before the choice had its own setting
    SandboxSettings old{};
    CHECK(deserialize_sandbox_settings_ini("settings_rev=14\nqm_preset=7\n", old), "an older file with preset 7 loads");
    a.apply_settings(old);
    CHECK(a.qm_preset == QM_PRESET_APEX_CLASSIC && a.apex_original_values, "and opens Apex with the original port values");
    a.reset_all_defaults();
    CHECK(!a.apex_original_values && a.apex_preset() == QM_PRESET_APEX_LEGENDS, "defaults go back to game data");

    // Climbing a wall with no ledge in reach belongs to the game-data preset only
    for (qm_preset_id_t id : {QM_PRESET_APEX_LEGENDS, QM_PRESET_APEX_CLASSIC, QM_PRESET_TITANFALL2, QM_PRESET_QUAKE_CPMA}) {
        a.set_qm_preset(id);
        place(a, a.gym.apex_playground.tall_climb_walls[1].approach_pos + Vec3{1.0f, 0.0f, 0.0f}, kApexYaw, {4.0f, 0.0f, 0.0f});
        bool climbed = false;
        for (int i = 0; i < 240; ++i) {
            InputFrame in = drive(1.0f);
            in.jump_pressed = in.jump_held = (i == 10);
            a.step_frame(in, 1.0f / 120.0f);
            climbed |= a.apex_traversal.is_climbing();
        }
        CHECK_F(climbed == (id == QM_PRESET_APEX_LEGENDS), "%s: tall wall %s", qm_preset_name(id), climbed ? "is climbed" : "is not climbed");
    }
}

void test_kick_feedback(SandboxApp& a) {
    a.enter_pilot_course(true);
    a.movement_feedback = true;
    const float dt = 1.0f / 120.0f;
    for (bool jump_first : {false, true}) {
        place(a, {a.gym.pilot_course.yard_x + 1.65f, 120.0f, 2.0f}, 0.0f, {1.5f, 6.6f, 2.0f});
        for (int i = 0; i < 45 && !a.qm_state.wall_running; ++i) a.step_frame(drive(1.0f), dt);
        InputFrame in = drive(1.0f, 0.0f, true, true);
        in.crouch_pressed = true;
        in.jump_before_crouch_this_frame = jump_first;
        a.step_frame(in, dt);
        CHECK(a.qm_state.wall_jumped && a.qm_state.crouch_kicked == !jump_first, "jump-first edges stay separate");
        CHECK(a.move_result.remaining > 0 && std::strstr(a.move_result.text, jump_first ? "Wall kick" : "Crouch kick") &&
              std::strstr(a.move_result.text, "Tick 2"), "the HUD reports the actual second-tick jump");
    }
    a.reset_player();
    CHECK(a.move_result.remaining == 0, "respawn clears the result");
    a.movement_feedback = false;
}

// Wall Run While Crouching: off is the game's rule, on keeps the run with the low body and still kicks and lets go
void test_wall_crouch(SandboxApp& a) {
    a.enter_pilot_course(true);
    const TunePage page{TunePart::Movement, a.qm_preset};
    const float dt = 1.0f / 120.0f, face = a.gym.pilot_course.yard_x + 2.2f;
    const auto approach = [&](bool crouch, float gap = 0.70f) { // ticks to the contact
        place(a, {face - gap, 112.0f, 2.5f}, 0.0f, {1.5f, 6.6f, 2.0f});
        for (int i = 0; i < 60; ++i) {
            InputFrame in = drive(1.0f, 0.0f, false, crouch);
            in.crouch_pressed = crouch && i == 0;
            a.step_frame(in, dt);
            if (a.qm_state.wall_run_started) return i;
        }
        return -1;
    };
    CHECK(a.tuning.value(page, QMT_WALL_CROUCH) == 0.0f && !a.qm_params.wall_run_crouch_hold, "wall run while crouching starts off");
    float kick[2][6][3]{};
    for (int on = 0; on < 2; ++on) {
        a.set_tune(page, QMT_WALL_CROUCH, static_cast<float>(on));
        const char* name = on ? "on" : "off";
        const int touched = approach(true);
        run(a, drive(1.0f, 0.0f, false, true), 0.5f);
        CHECK_F(touched > 0 && (a.qm_state.wall_running != 0) == (on != 0), "%s: held crouch %s the wall", name, on ? "runs on" : "falls off");
        if (on) {
            const float eye = a.smoothed_eye_h, feet = a.player_char.feet_pos.z;
            CHECK_F(a.player_char.crouching && std::fabs(eye - a.physics.player_body().crouch_eye) < 0.02f && hspeed(a) > 8.5f,
                    "the body and the camera stay low on the wall (eyes %.2f m), %.1f m/s", eye, hspeed(a));
            a.step_frame(drive(1.0f), dt);
            CHECK_F(std::fabs(a.player_char.feet_pos.z - feet) < 0.1f, "standing up on the wall keeps the feet in place (%.3f m)", a.player_char.feet_pos.z - feet);
            run(a, drive(1.0f), 0.3f);
            CHECK(a.qm_state.wall_running && !a.player_char.crouching, "and the run goes on standing");
        } else {
            approach(false);
            run(a, drive(1.0f), 0.3f);
        }
        InputFrame press = drive(1.0f, 0.0f, false, true);
        press.crouch_pressed = true;
        const bool ran = a.qm_state.wall_running != 0;
        a.step_frame(press, dt);
        CHECK_F(ran && !a.qm_state.wall_running, "%s: a new crouch press lets go", name);
        bool slid = false;
        for (int i = 0; i < 400 && !slid; ++i) {
            a.step_frame(drive(1.0f, 0.0f, false, true), dt);
            slid = a.qm_state.sliding != 0;
        }
        CHECK_F(slid, "%s: and holding on lands in a slide (%.1f m/s)", name, hspeed(a));

        for (int late = 0; late < 6; ++late)
            for (int kind = 0; kind < 3; ++kind) { // jump, crouch and jump together, jump with crouch held before the wall
                approach(kind == 2);
                for (int i = 0; i < late; ++i) a.step_frame(drive(1.0f, 0.0f, false, kind == 2), dt);
                InputFrame in = drive(1.0f, 0.0f, true, kind != 0);
                in.crouch_pressed = kind == 1;
                a.step_frame(in, dt);
                kick[on][late][kind] = hspeed(a);
                if (kind < 2) CHECK_F(a.qm_state.wall_jumped && a.qm_state.crouch_kicked == (kind == 1 && late < 2),
                        "%s: %s on tick %d", name, kind ? "crouch and jump" : "jump", late + 2);
                else CHECK_F((a.qm_state.wall_jumped != 0) == (on != 0) && !a.qm_state.crouch_kicked, "%s: held crouch and jump on tick %d", name, late + 2);
            }
    }
    for (int late = 0; late < 6; ++late) {
        std::printf("  tick %d: wall kick %.2f off, %.2f on; crouch kick %.2f off, %.2f on; crouch held before %.2f off, %.2f on\n", late + 2,
                    kick[0][late][0], kick[1][late][0], kick[0][late][1], kick[1][late][1], kick[0][late][2], kick[1][late][2]);
        CHECK_F(kick[0][late][0] == kick[1][late][0] && kick[0][late][1] == kick[1][late][1], "tick %d: kicks are the same on and off", late + 2);
    }

    // Held all the way: the run times out and lands in a slide
    approach(true);
    bool slid = false;
    for (int i = 0; i < 600 && !slid; ++i) {
        a.step_frame(drive(1.0f, 0.0f, false, true), dt);
        slid = a.qm_state.sliding != 0;
    }
    CHECK_F(slid && a.player_char.crouching, "crouch held through a whole run lands in a slide (%.1f m/s)", hspeed(a));
    SandboxSettings back{};
    CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), back) && back.tuning.value(page, QMT_WALL_CROUCH) == 1.0f,
          "the choice is saved");
    a.reset_tune(page);
    CHECK(!a.qm_params.wall_run_crouch_hold, "reset turns it off");

    TouchInputAdapter t; // the tap that ends a toggled crouch is reported, the game ending it is not
    t.set_viewport(1280.0f, 720.0f);
    float x = 0.0f, y = 0.0f;
    const bool shown = t.slot_screen_center(TouchControlSlot::Crouch, x, y);
    const auto tap = [&] { t.on_finger_down(1, x, y); const TouchFrameOutput o = t.sample_and_consume(); t.on_finger_up(1); t.sample_and_consume(); return o; };
    const TouchFrameOutput first = tap(), second = tap();
    tap();
    t.clear_crouch_toggle();
    const TouchFrameOutput cleared = t.sample_and_consume();
    CHECK(shown && first.crouch_pressed && !first.crouch_tapped_off && second.crouch_tapped_off && !second.crouch_held && !cleared.crouch_tapped_off && !cleared.crouch_held,
          "touch reports the tap that ends a toggled crouch");
}

void test_wall_run_in_world(SandboxApp& a) {
    a.enter_pilot_course(true);
    const float face = a.gym.pilot_course.yard_x + 2.2f;
    for (int side = -1; side <= 1; side += 2) {
        const float wall_x = a.gym.pilot_course.yard_x + 2.2f * static_cast<float>(side);
        place(a, {wall_x - 0.55f * static_cast<float>(side), 120.0f, 2.0f}, 0.0f, {1.5f * static_cast<float>(side), 6.6f, 2.0f});
        run(a, drive(1.0f), 0.6f);
        CHECK_F(a.qm_state.wall_running && hspeed(a) > 8.5f && a.qm_state.view_roll_deg * static_cast<float>(side) < -8.0f,
                "%s wall run: %.1f m/s, camera %.0f deg", side < 0 ? "left" : "right", hspeed(a), a.qm_state.view_roll_deg);
        const Vec3 level = camera_basis_from_yaw_pitch(a.cam_yaw_rad, a.cam_pitch_rad).forward;
        CHECK(length(level - a.view_basis().forward) < 1e-6f && std::fabs(a.view_basis().right.z) > 0.1f,
              "camera leans without moving the aim");
    }
    a.step_frame(drive(1.0f, 0.0f, true), 1.0f / 120.0f);
    CHECK(a.qm_state.wall_jumped, "jump leaves the wall");
    run(a, drive(1.0f), 0.2f);
    CHECK_F(!a.qm_state.wall_running && face - a.player_char.feet_pos.x > 1.0f, "pushed %.1f m off the wall",
            face - a.player_char.feet_pos.x);

    // A jump just after steering off the wall is still a wall jump and keeps the double jump
    for (const float late : {0.05f, 0.15f, 0.30f}) {
        place(a, {face - 0.55f, 120.0f, 2.0f}, 0.0f, {1.5f, 6.6f, 2.0f});
        run(a, drive(1.0f), 0.4f);
        for (int i = 0; i < 60 && a.qm_state.wall_running; ++i) a.step_frame(drive(0.0f, -1.0f), 1.0f / 120.0f);
        const bool left = !a.qm_state.wall_running && !a.player_char.on_ground;
        run(a, drive(1.0f), late);
        const int sounds = a.movement.audio.play_count(MoveSound::WallJump);
        a.step_frame(drive(1.0f, 0.0f, true), 1.0f / 120.0f);
        const bool wall = a.qm_state.wall_jumped != 0, dbl = a.qm_state.air_jumped != 0;
        CHECK_F(left && wall == (late < 0.2f) && dbl != wall && a.qm_state.air_jumps_used == (dbl ? 1 : 0) &&
                    a.movement.audio.play_count(MoveSound::WallJump) == sounds + (wall ? 1 : 0),
                "jump %.2f s after leaving the wall: %s", late, wall ? "wall jump" : dbl ? "double jump" : "nothing");
    }

    // Holding on until the limit ends in a fall back to the floor
    place(a, {face - 0.55f, 115.0f, 2.0f}, 0.0f, {1.5f, 6.6f, 2.0f});
    run(a, drive(1.0f), 5.0f);
    CHECK(a.player_char.on_ground && !a.qm_state.wall_running && a.qm_state.air_jumps_used == 0, "timeout falls to the ground");

    // Round tower: the run follows a curved surface
    place(a, {a.gym.pilot_course.yard_x + 7.75f, 199.0f, 3.0f}, 0.0f, {-1.0f, 7.0f, 2.0f});
    float turned = 0.0f;
    for (int i = 0; i < 168; ++i) {
        a.step_frame(drive(1.0f), 1.0f / 120.0f);
        if (!a.qm_state.wall_running) continue;
        const float yaw = std::atan2(a.qm_state.wall_normal[1], a.qm_state.wall_normal[0]);
        turned = std::max(turned, yaw);
        a.cam_yaw_rad = yaw; // look along the wall
    }
    CHECK_F(turned > 0.9f, "runs %.0f degrees around the tower", turned * kRadToDeg);
}

// ---- Grapple --------------------------------------------------------------------------------

constexpr float kUnit = 0.0254f;

void look_at(SandboxApp& a, Vec3 target) {
    const Vec3 eye = a.eye_position();
    const Vec3 d = target - eye;
    a.cam_yaw_rad = std::atan2(-d.x, d.y);
    a.cam_pitch_rad = std::atan2(d.z, std::hypot(d.x, d.y));
}

InputFrame grapple_press(float fwd = 0.0f, float right = 0.0f) {
    InputFrame in = drive(fwd, right);
    in.grapple_pressed = in.grapple_held = true;
    return in;
}

bool reeling(const SandboxApp& a) { return gr_is_reeling(&a.active_gr_params(), &a.gr_state) != 0; }

// A grapple or a mode change ends the late wall jump
void test_wall_grace_cleared(SandboxApp& a) {
    a.enter_pilot_course(true);
    const Vec3 at = a.player_char.feet_pos;
    a.qm_state.wall_coyote_timer = 5.0f;
    look_at(a, at + Vec3{0.0f, 6.0f, 0.0f});
    a.step_frame(grapple_press(), 1.0f / 120.0f);
    bool open = true;
    for (int i = 0; i < 120 && !gr_is_attached(&a.gr_state); ++i) {
        a.qm_state.wall_coyote_timer = 5.0f;
        a.step_frame(drive(0.0f), 1.0f / 120.0f);
    }
    open = a.qm_state.wall_coyote_timer > 0.0f;
    CHECK(gr_is_attached(&a.gr_state) && !open, "a grapple ends the late wall jump");
    a.qm_state.wall_coyote_timer = 5.0f;
    a.reset_player();
    const bool after_reset = a.qm_state.wall_coyote_timer > 0.0f;
    a.qm_state.wall_coyote_timer = 5.0f;
    a.toggle_rope_mode();
    a.toggle_rope_mode();
    CHECK(!after_reset && a.qm_state.wall_coyote_timer == 0.0f, "so do a reset and a mode change");
}

// Fires at the target and waits for the pull, holding the given move input
bool fire_and_pull(SandboxApp& a, Vec3 target, const InputFrame& hold, float dt) {
    look_at(a, target);
    a.step_frame(grapple_press(hold.move_forward, hold.move_right), dt);
    for (int i = 0; i < static_cast<int>(1.0f / dt) && !reeling(a); ++i) a.step_frame(hold, dt);
    return reeling(a);
}

void test_pilot_grapple(SandboxApp& a) {
    a.reset_all_defaults();
    a.pilot_gr_params.cooldown_scale = 1.0f; // the game's two uses and recharge
    a.enter_pilot_course(true);
    const PilotCourseLayout& pc = a.gym.pilot_course;
    const Vec3 beam = pc.grapple_beams[0];
    float ref_top = 0.0f, ref_y = 0.0f, ref_lip = 0.0f;
    for (float fps : {240.0f, 120.0f, 60.0f, 30.0f}) {
        const float dt = 1.0f / fps;
        a.physics_tick_hz = std::max(60, static_cast<int>(fps)); // the app's own tick rates; 30 FPS runs on 60
        // From a stand to a beam 12 m up: lifts off, passes the hook, speed kept
        place(a, {beam.x, beam.y - 16.0f, 0.05f}, 0.0f);
        run(a, drive(0.0f), 0.3f, dt);
        const bool aimed = (look_at(a, beam), run(a, drive(0.0f), 0.05f, dt), a.gr_state.preview_in_range != 0);
        CHECK(fire_and_pull(a, beam, drive(1.0f), dt) && aimed, "beam shows in range and the pull starts");
        float top = 0.0f, t = 0.0f;
        while (gr_is_attached(&a.gr_state) && t < 4.0f) {
            a.step_frame(drive(1.0f), dt);
            top = std::max(top, length(Vec3{a.qm_state.vel[0], a.qm_state.vel[1], a.qm_state.vel[2]}));
            t += dt;
        }
        const Vec3 at = a.player_char.feet_pos;
        CHECK_F(t < 2.5f && at.z > 7.0f && top > 9.0f && top < 25.0f && gr_charges(&a.active_gr_params(), &a.gr_state) == 1,
                "%.0f FPS: reached the beam in %.2f s (%s), %.1f m up, top %.1f m/s, one use left", fps, t,
                gr_detach_reason_name(a.gr_state.last_detach_reason), at.z, top);

        // Up the tall block: the pull ends on top through a mantle
        const Vec3 lip{pc.grapple_deck.x, pc.grapple_deck.y - 4.0f, pc.grapple_deck.z - 0.5f};
        place(a, {lip.x, lip.y - 12.0f, 0.05f}, 0.0f);
        run(a, drive(0.0f), 0.2f, dt);
        CHECK(fire_and_pull(a, lip, drive(1.0f), dt), "pull to the tall block starts");
        t = 0.0f;
        while (!(a.player_char.on_ground && a.player_char.feet_pos.z > pc.grapple_deck.z - 0.2f) && t < 5.0f) {
            a.step_frame(drive(1.0f), dt);
            t += dt;
        }
        CHECK_F(t < 4.0f && !gr_is_attached(&a.gr_state), "%.0f FPS: grapple up and onto a 14 m block in %.2f s", fps, t);
        if (ref_top == 0.0f) { ref_top = top; ref_y = at.y; ref_lip = t; }
        CHECK_F(std::fabs(top - ref_top) < 1.0f && std::fabs(at.y - ref_y) < 1.0f && std::fabs(t - ref_lip) < 0.5f, // the mantle's length comes in steps
                "%.0f FPS matches 240 (top %.1f / %.1f, y %.1f / %.1f, block %.2f / %.2f s)", fps, top, ref_top, at.y, ref_y, t, ref_lip);

        // Swing: looking to the side while attached carries the player that way
        float end_x[2];
        for (int look = 0; look < 2; ++look) {
            place(a, {beam.x, beam.y - 20.0f, 4.0f}, 0.0f, {0.0f, 8.0f, 0.0f});
            CHECK(fire_and_pull(a, beam, drive(1.0f), dt), "swing pull starts");
            for (int i = 0; i < static_cast<int>(0.7f * fps) && gr_is_attached(&a.gr_state); ++i) {
                if (look) a.cam_yaw_rad = -1.0f;
                else look_at(a, beam);
                a.step_frame(drive(1.0f), dt);
            }
            end_x[look] = a.player_char.feet_pos.x - beam.x;
        }
        CHECK_F(std::fabs(end_x[0]) < 0.3f && end_x[1] > 0.8f, "%.0f FPS: looking right swings right (%.2f m, straight %.2f m)", fps,
                end_x[1], end_x[0]);
    }

    a.physics_tick_hz = 120;
    const float dt = 1.0f / 120.0f;
    const gr_params_t& gp = a.active_gr_params();

    // Leaving a wall run: a hook across the lane pulls the player off the wall
    const float face = pc.yard_x + 2.2f;
    place(a, {face - 0.55f, 118.0f, 2.0f}, 0.0f, {1.5f, 6.6f, 2.0f});
    run(a, drive(1.0f), 0.4f);
    const bool on_wall = a.qm_state.wall_running != 0;
    const bool off = fire_and_pull(a, {pc.yard_x - 2.2f, 134.0f, 6.0f}, drive(1.0f), dt);
    run(a, drive(1.0f), 0.6f);
    CHECK_F(on_wall && off && face - a.player_char.feet_pos.x > 0.8f, "grapple pulls off a wall run (%.1f m from the wall)",
            face - a.player_char.feet_pos.x);
    // A hook further along the same wall speeds the run up instead
    place(a, {face - 0.55f, 118.0f, 2.0f}, 0.0f, {1.5f, 6.6f, 2.0f});
    run(a, drive(1.0f), 0.4f);
    const bool pulled = fire_and_pull(a, {face, 143.0f, 5.0f}, drive(1.0f), dt);
    a.cam_yaw_rad = a.cam_pitch_rad = 0.0f;
    run(a, drive(1.0f), 0.5f);
    CHECK_F(pulled && a.qm_state.wall_running && gr_is_attached(&a.gr_state) && hspeed(a) > 8.0f,
            "grapple along the wall keeps the wall run (%.1f m/s)", hspeed(a));

    // Double jump works on the rope and does not let go
    place(a, {beam.x, beam.y - 22.0f, 3.0f}, 0.0f, {0.0f, 4.0f, 0.0f});
    CHECK(fire_and_pull(a, beam, drive(1.0f), dt), "pull before the double jump starts");
    const float vz = a.qm_state.vel[2];
    a.step_frame(drive(1.0f, 0.0f, true), dt);
    CHECK_F(a.qm_state.air_jumped && gr_is_attached(&a.gr_state) && a.qm_state.vel[2] > vz + 1.0f,
            "double jump on the rope: rise %.1f to %.1f m/s, still attached", vz, a.qm_state.vel[2]);

    // Crouch lets go in the air and the landing slides
    InputFrame crouch = drive(1.0f, 0.0f, false, true);
    crouch.crouch_pressed = true;
    run(a, drive(1.0f), 0.3f);
    a.step_frame(crouch, dt);
    const bool released = !gr_is_attached(&a.gr_state) && a.gr_state.last_detach_reason == GR_DETACH_CROUCH;
    crouch.crouch_pressed = false;
    a.cam_pitch_rad = 0.0f;
    bool slid = false;
    for (int i = 0; i < 360 && !slid; ++i) {
        a.step_frame(crouch, dt);
        slid = a.qm_state.sliding != 0;
    }
    CHECK(released && slid, "crouch lets go, then slides on landing");

    // Misses are free, both uses spend, and an empty grapple does nothing until a reset
    place(a, {beam.x, beam.y - 16.0f, 0.05f}, 0.0f);
    a.cam_pitch_rad = 1.5f;
    a.step_frame(grapple_press(), dt);
    const bool flew = a.gr_state.phase == GR_SHOOTING;
    run(a, drive(0.0f), 1.0f);
    CHECK(flew && gr_charges(&gp, &a.gr_state) == 2, "a miss costs nothing");
    for (int i = 0; i < 2; ++i) {
        CHECK(fire_and_pull(a, beam, drive(0.0f), dt), "grapple use");
        a.step_frame(grapple_press(), dt);
        run(a, drive(0.0f), 0.3f);
    }
    look_at(a, beam);
    a.step_frame(grapple_press(), dt);
    CHECK(gr_charges(&gp, &a.gr_state) == 0 && a.gr_state.phase != GR_SHOOTING, "third use has to wait");
    a.reset_player();
    CHECK(gr_charges(&gp, &a.gr_state) == 2, "reset refills the grapple");
}

// No cooldown unless the player asks for one, and saves with the old default are moved exactly once
void test_no_grapple_cooldown(SandboxApp& a) {
    const auto none = [&a]() { return a.pilot_gr_params.cooldown_scale == 0.0f && a.gr_params.cooldown_scale == 0.0f; };
    a.reset_all_defaults();
    CHECK(none(), "Reset All Defaults: no cooldown");
    a.enter_pilot_course(true);
    const Vec3 beam = a.gym.pilot_course.grapple_beams[0];
    place(a, {beam.x, beam.y - 16.0f, 0.05f}, 0.0f);
    int uses = 0;
    for (int i = 0; i < 5; ++i) {
        uses += fire_and_pull(a, beam, drive(0.0f), 1.0f / 120.0f) ? 1 : 0;
        a.step_frame(grapple_press(), 1.0f / 120.0f);
        run(a, drive(0.0f), 0.3f);
    }
    CHECK_F(uses == 5, "Titanfall 2: %d of 5 grapples in a row", uses);

    for (int g = 0; g < GR_PRESET_CUSTOM; ++g) {
        if (g == GR_PRESET_TITANFALL2) continue;
        a.set_gr_preset(static_cast<gr_preset_id_t>(g));
        for (int p = 0; p < QM_PRESET_COUNT; ++p) a.set_qm_preset(static_cast<qm_preset_id_t>(p));
        a.enter_apex_playground(true);
        CHECK_F(none(), "%s: none after every movement preset and the course", gr_preset_name(static_cast<gr_preset_id_t>(g)));
    }
    a.pilot_gr_params.cooldown_scale = a.gr_params.cooldown_scale = 1.0f;
    for (int p = 0; p < QM_PRESET_COUNT; ++p) a.set_qm_preset(static_cast<qm_preset_id_t>(p));
    a.teleport(TeleportId::PilotYard);
    CHECK(a.pilot_gr_params.cooldown_scale == 1.0f && a.gr_params.cooldown_scale == 1.0f, "a chosen cooldown survives presets and teleports");

    const std::string saved_path = a.settings_path, saved_dir = a.data_dir;
    const std::string ini = "pilot_cooldown_test.ini";
    a.settings_path = ini;
    a.data_dir = "pilot_cooldown_test_"; // a prefix for the marker files
    const std::string cooldown_marker = a.data_dir + "default_grapple_cooldown.txt", movement_marker = a.data_dir + "default_movement.txt";
    const auto migrate = [&](float pilot, float apex, bool fresh) {
        if (fresh) std::remove(cooldown_marker.c_str());
        SandboxSettings s{};
        s.qm_preset = QM_PRESET_QUAKE_VQ3;
        s.grapple_preset = GR_PRESET_APEX_AUTHENTIC;
        s.pilot_grapple_recharge = pilot;
        s.grapple_cooldown_scale = apex;
        s.fire_rpm = 432.0f;
        save_sandbox_settings_file(ini, s);
        a.migrate_grapple_cooldown();
        a.load_settings(false);
    };
    std::remove(movement_marker.c_str());
    migrate(1.0f, 1.0f, true);
    CHECK(none() && a.qm_preset == QM_PRESET_QUAKE_VQ3 && a.gr_preset == GR_PRESET_APEX_AUTHENTIC && a.capture_settings().fire_rpm == 432.0f,
          "a save with the old default has no cooldown, and nothing else changes");
    migrate(1.0f, 1.0f, false);
    CHECK(a.pilot_gr_params.cooldown_scale == 1.0f && a.gr_params.cooldown_scale == 1.0f, "picking 1 later is kept");
    a.migrate_default_movement();
    a.load_settings(false);
    CHECK(a.pilot_preset_active() && a.pilot_gr_params.cooldown_scale == 1.0f, "the Titanfall 2 switch still runs by itself");
    migrate(0.5f, 0.25f, true);
    CHECK(a.pilot_gr_params.cooldown_scale == 0.5f && a.gr_params.cooldown_scale == 0.25f && a.qm_preset == QM_PRESET_QUAKE_VQ3,
          "other values are left alone, and so is the movement");
    std::remove(cooldown_marker.c_str());
    std::remove(movement_marker.c_str());
    std::remove(ini.c_str());
    a.settings_path = saved_path;
    a.data_dir = saved_dir;
    a.reset_all_defaults();
}

void test_grapple_switch(SandboxApp& a) {
    const std::string saved_path = a.settings_path;
    const std::string ini = "pilot_grapple_test.ini";
    a.settings_path = ini;
    a.reset_all_defaults();
    auto dead = [&](const char* where) {
        a.step_frame(grapple_press(), 1.0f / 120.0f);
        run(a, drive(0.0f), 0.1f);
        CHECK_F(!a.grapple_enabled && !a.grapple_active() && a.gr_state.phase == GR_IDLE && !a.gr_state.preview_in_range,
                "grapple stays off: %s", where);
    };
    // Switching off while attached lets go at once
    a.enter_pilot_course(true);
    const Vec3 beam = a.gym.pilot_course.grapple_beams[0];
    place(a, {beam.x, beam.y - 16.0f, 0.05f}, 0.0f);
    CHECK(fire_and_pull(a, beam, drive(0.0f), 1.0f / 120.0f), "attached before switching off");
    a.grapple_enabled = false;
    dead("switched off on the rope");
    a.reset_player();
    dead("run reset");
    a.enter_pilot_course(false);
    dead("teleport to the Pilot Course");
    for (qm_preset_id_t p : {QM_PRESET_APEX_LEGENDS, QM_PRESET_APEX_CLASSIC, QM_PRESET_QUAKE_VQ3, QM_PRESET_TITANFALL2}) {
        a.set_qm_preset(p);
        dead(qm_preset_name(p));
    }
    a.enter_apex_playground(false);
    dead("Apex Playground");
    a.enter_apex_playground(true);
    dead("Apex Course");
    a.perform_apex_quick_reset();
    dead("Apex quick reset");
    a.toggle_pogo_mode();
    a.toggle_pogo_mode();
    dead("back from Pogo");
    CHECK(a.save_settings(), "saved with the grapple off");
    a.reset_all_defaults();
    CHECK(a.grapple_active() && a.load_settings(false), "defaults are on, then the file loads");
    dead("restart");
    a.grapple_enabled = true;
    CHECK(a.grapple_active(), "switching on works right away");

    // Neither preset touches the other's grapple settings
    a.set_qm_preset(QM_PRESET_APEX_LEGENDS);
    a.set_gr_preset(GR_PRESET_APEX_AUTHENTIC);
    const gr_params_t apex = a.gr_params;
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    a.pilot_gr_params.cooldown_scale = 0.5f;
    a.pilot_gr_params.hold_to_grapple = 1;
    CHECK(a.save_settings(), "saved");
    a.reset_all_defaults();
    CHECK(a.load_settings(false) && a.pilot_gr_params.cooldown_scale == 0.5f && a.pilot_gr_params.hold_to_grapple == 1 &&
              a.gr_preset == GR_PRESET_APEX_AUTHENTIC && std::fabs(a.gr_params.pull_accel - apex.pull_accel) < 1e-3f &&
              a.gr_params.solver == GR_SOLVER_ROPE,
          "both grapples keep their own settings");

    // Files from before the switch: off meant something only in Apex
    struct { int preset, old_value; bool on, extra; } old_files[] = {
        {QM_PRESET_TITANFALL2, 0, true, false},   {QM_PRESET_QUAKE_VQ3, 0, true, false}, {QM_PRESET_QUAKE_VQ3, 1, true, true},
        {QM_PRESET_APEX_LEGENDS, 0, false, false}, {QM_PRESET_APEX_LEGENDS, 1, true, false}, {QM_PRESET_APEX_CLASSIC, 0, false, false}};
    for (const auto& f : old_files) {
        a.reset_all_defaults();
        write_file(ini, "settings_rev=14\nqm_preset=" + std::to_string(f.preset) + "\ngrapple_enabled=" + std::to_string(f.old_value) + "\n");
        CHECK_F(a.load_settings(false) && a.grapple_enabled == f.on && a.grapple_extra == f.extra, "older file, %s with grapple %d: %s",
                qm_preset_name(static_cast<qm_preset_id_t>(f.preset)), f.old_value, a.grapple_active() ? "on" : "off");
    }
    std::remove(ini.c_str());
    a.settings_path = saved_path;
    a.reset_all_defaults();
}

// Touch: the Grapple button is there only while the grapple can be used
void test_grapple_touch_button(SandboxApp& a) {
    TouchInputAdapter t;
    t.set_viewport(1280.0f, 720.0f);
    for (TouchFpsPreset p : {TouchFpsPreset::TwoThumb, TouchFpsPreset::Claw}) {
        t.set_fps_preset(p);
        float x = 0.0f, y = 0.0f;
        t.set_grapple_available(false);
        const bool hidden = !t.slot_screen_center(TouchControlSlot::Grapple, x, y);
        t.set_grapple_available(true);
        const bool shown = t.slot_screen_center(TouchControlSlot::Grapple, x, y);
        t.on_finger_down(1, x, y);
        const TouchFrameOutput down = t.sample_and_consume();
        const TouchFrameOutput held = t.sample_and_consume();
        t.on_finger_up(1);
        const TouchFrameOutput up = t.sample_and_consume();
        CHECK_F(hidden && shown && down.grapple_pressed && !held.grapple_pressed && held.grapple_held && !up.grapple_held,
                "%s Grapple button", touch_fps_preset_name(p));
    }
    (void)a;
}

// Slide camera: leans with the view across the slide, eases in and out, and has its own strength.
void test_slide_camera(SandboxApp& a) {
    a.enter_pilot_course(true);
    const int normal_hz = a.physics_tick_hz;
    for (int hz : {30, 60, 120, 240}) {
        a.physics_tick_hz = hz;
        const float dt = 1.0f / 240.0f;
        a.teleport(TeleportId::HubSpawn);
        const Vec3 at = a.player_char.feet_pos;
        place(a, at, 0.0f, {0.0f, 10.5f, 0.0f});
        float worst_step = 0.0f, last = 0.0f, straight = 0.0f, left = 0.0f, right = 0.0f;
        const auto slide = [&](float yaw, float sec) {
            const float from = a.cam_yaw_rad;
            const int n = static_cast<int>(sec / dt);
            for (int i = 0; i < n; ++i) {
                a.cam_yaw_rad = from + (yaw - from) * std::min(1.0f, static_cast<float>(i + 1) / (0.3f / dt));
                a.step_frame(drive(0.0f, 0.0f, false, true), dt);
                worst_step = std::max(worst_step, std::fabs(a.slide_roll_deg() - last));
                last = a.slide_roll_deg();
            }
        };
        slide(0.0f, 0.3f);
        const bool sliding = a.qm_state.sliding != 0;
        straight = a.slide_roll_deg();
        slide(0.8f, 0.35f);
        left = a.slide_roll_deg();
        slide(-0.8f, 0.4f);
        right = a.slide_roll_deg();
        const bool still = a.qm_state.sliding != 0;
        const float end = a.slide_roll_deg();
        a.pilot_slide_tilt = 0.0f;
        const float off = a.slide_roll_deg();
        a.pilot_slide_tilt = 1.0f;
        a.pilot_camera_tilt = 0.0f;
        const float all_off = a.slide_roll_deg();
        a.pilot_camera_tilt = 1.0f;
        for (int i = 0; i < 180; ++i) { // stand up: ease back to level
            a.step_frame(drive(0.0f), dt);
            worst_step = std::max(worst_step, std::fabs(a.slide_roll_deg() - last));
            last = a.slide_roll_deg();
        }
        CHECK_F(sliding && still && std::fabs(straight) < 0.2f && left < -4.0f && right > 4.0f, "%d Hz: slide camera %.1f looking ahead, %.1f left, %.1f right",
                hz, straight, left, right);
        CHECK_F(worst_step < 1.0f && std::fabs(last) < 0.1f, "%d Hz: no jump in the slide camera (largest step %.2f) and it ends level", hz, worst_step);
        CHECK_F(std::fabs(end) > 1.0f && off == 0.0f && all_off == 0.0f, "%d Hz: slide camera and camera tilt settings both turn it off", hz);
    }
    a.physics_tick_hz = normal_hz;
}

void test_slides_in_world(SandboxApp& a) {
    a.enter_pilot_course(true);
    place(a, {165.0f, 110.0f, 0.05f}, 0.0f);
    run(a, drive(1.0f), 1.2f);
    const float sprint = hspeed(a);
    a.step_frame(drive(1.0f, 0.0f, false, true), 1.0f / 120.0f);
    CHECK_F(a.qm_state.sliding && hspeed(a) > sprint + 3.0f, "sprint slide boost %.1f -> %.1f m/s", sprint, hspeed(a));
    run(a, drive(1.0f, 0.0f, false, true), 0.45f);
    const float before = hspeed(a);
    a.step_frame(drive(1.0f, 0.0f, true, true), 1.0f / 120.0f);
    CHECK_F(a.qm_state.slide_jumped && hspeed(a) > before - 0.2f, "slide hop keeps %.1f m/s", hspeed(a));
    run(a, drive(0.0f, 0.0f, false, true), 1.2f);
    CHECK(a.player_char.on_ground && a.qm_state.sliding, "holding crouch lands in a slide");

    // Release stands the player up again
    place(a, {165.0f, 110.0f, 0.05f}, 0.0f);
    run(a, drive(1.0f), 1.2f);
    run(a, drive(1.0f, 0.0f, false, true), 0.3f);
    run(a, drive(1.0f), 0.5f);
    CHECK(!a.qm_state.sliding && !a.player_char.crouching, "letting go of crouch ends the slide");

    // Down the hill (towards -Y)
    const Vec3 top = a.gym.pilot_course.slide_hill_top;
    place(a, {top.x, 246.0f, top.z + 0.05f}, kPi);
    run(a, drive(1.0f), 0.6f);
    float peak = 0.0f;
    for (int i = 0; i < 150; ++i) {
        a.step_frame(drive(1.0f, 0.0f, false, true), 1.0f / 120.0f);
        peak = std::max(peak, hspeed(a));
    }
    CHECK_F(peak > (a.pilot_original_values ? 10.8f : 10.3f), "slide hill peaks at %.1f m/s, above the flat boost", peak);
}

void test_mantle(SandboxApp& a) {
    a.enter_pilot_course(true);
    // Recovery side of the runway deck (top at 2.0 m): walking into it does nothing, jumping mantles it
    const Vec3 start{145.0f, 129.0f, 0.05f};
    place(a, start, -kPi * 0.5f);
    run(a, drive(1.0f), 0.8f);
    CHECK(a.player_char.feet_pos.z < 0.2f, "no mantle from the ground");
    a.step_frame(drive(1.0f, 0.0f, true), 1.0f / 120.0f);
    run(a, drive(1.0f), 1.4f);
    CHECK_F(std::fabs(a.player_char.feet_pos.z - 2.0f) < 0.1f, "jump and mantle onto the 2 m deck (z %.2f)", a.player_char.feet_pos.z);
}

// ---- Wall run or mantle? --------------------------------------------------------------------

struct WallTry {
    bool  mantled = false;   // a mantle started
    bool  ran = false;       // a wall run started
    int   switches = 0;      // times a wall run began: more than one means flicker
    bool  on_top = false;
    float along = 0.0f;      // speed along the wall at the end
};

// Fly at a wall that rises to lip_z. angle_deg is the view direction: 0 = along the wall, 90 = straight at it.
// side: +1 wall on +X, -1 on -X. strafe adds sideways stick toward the wall.
WallTry try_wall(SandboxApp& a, float face_x, float y, float lip_z, int side, float angle_deg, float rise, float speed,
                 float strafe = 0.0f, float sec = 0.5f, float gap = 0.25f) {
    const float s = static_cast<float>(side);
    const float ang = angle_deg * kDegToRad;
    float dx = std::sin(ang), dy = std::cos(ang);
    if (strafe > 0.0f) { // stick at 45 degrees while looking along the wall
        dx = dy = std::sqrt(0.5f);
    }
    place(a, {face_x - s * (0.35f + gap), y, lip_z - rise}, -s * ang, {s * dx * speed, dy * speed, 0.5f});
    WallTry r{};
    const float dt = 1.0f / 240.0f;
    for (int i = 0; i < static_cast<int>(sec / dt); ++i) {
        a.step_frame(drive(1.0f, strafe * s), dt);
        const bool m = a.apex_traversal.is_active();
        r.mantled = r.mantled || m;
        r.ran = r.ran || a.qm_state.wall_running;
        r.switches = std::max(r.switches, a.qm_state.wall_run_count);
    }
    r.on_top = a.player_char.on_ground && std::fabs(a.player_char.feet_pos.z - lip_z) < 0.15f;
    r.along = std::fabs(a.qm_state.vel[1]);
    return r;
}

// The player looks off_deg away from straight at a wall and pushes forward while still carrying side_speed
// along it. running: they are already in a wall run when they turn to face it.
struct SquareTry {
    float mantle_sec = -1.0f; // time from facing the wall to the mantle, -1 = never
    bool  was_running = false;
};

SquareTry try_square(SandboxApp& a, float face_x, float y, float lip_z, int side, float off_deg, float side_speed,
                     float rise, bool running, float strafe = 0.0f) {
    const float s = static_cast<float>(side);
    const float dt = 1.0f / 240.0f;
    const float square_yaw = -s * kPi * 0.5f;
    SquareTry r{};
    if (running) {
        place(a, {face_x - s * 0.45f, y - 1.5f, lip_z - rise - 0.4f}, -s * 0.35f, {s * 1.0f, 7.0f, 1.0f});
        for (int i = 0; i < 40; ++i) a.step_frame(drive(1.0f), dt);
        r.was_running = a.qm_state.wall_running != 0;
        a.qm_state.vel[1] = side_speed;
        a.cam_yaw_rad = square_yaw + s * off_deg * kDegToRad;
    } else {
        place(a, {face_x - s * 0.6f, y, lip_z - rise}, square_yaw + s * off_deg * kDegToRad, {s * 2.0f, side_speed, 0.5f});
    }
    for (int i = 0; i < 120; ++i) {
        a.step_frame(drive(1.0f, strafe), dt);
        if (a.apex_traversal.is_active()) {
            r.mantle_sec = static_cast<float>(i + 1) * dt;
            break;
        }
    }
    return r;
}

void test_wall_run_beats_mantle(SandboxApp& a, bool verbose) {
    a.enter_pilot_course(true);
    const float yard = a.gym.pilot_course.yard_x;
    const float lane = a.gym.pilot_course.lane_x;
    const int normal_hz = a.physics_tick_hz;
    for (int hz : {30, 60, 120, 240}) {
        a.physics_tick_hz = hz;
        int stolen = 0, no_run = 0, flicker = 0, missed = 0, cases = 0, square = 0;
        for (int side : {-1, 1}) {
            const float face = yard + 2.2f * static_cast<float>(side); // tall wall, lip at 12 m
            for (float rise : {0.6f, 1.0f, 1.5f, 1.8f, 2.0f}) {
                for (float speed : {3.0f, 6.6f, 11.0f}) {
                    for (float angle : {5.0f, 15.0f, 30.0f, 45.0f}) {
                        const WallTry t = try_wall(a, face, 125.0f, 12.0f, side, angle, rise, speed);
                        ++cases;
                        stolen += t.mantled;
                        no_run += rise > 1.45f && !t.ran && speed * std::sin(angle * kDegToRad) > 0.8f;
                        flicker += t.switches > 1;
                        if (verbose && t.mantled) std::printf("    %d Hz side %d rise %.1f speed %.1f angle %.0f: mantle\n", hz, side, rise, speed, angle);
                    }
                    const WallTry t = try_wall(a, face, 125.0f, 12.0f, side, 0.0f, rise, speed, 1.0f);
                    ++cases;
                    stolen += t.mantled;
                    if (verbose && t.mantled) std::printf("    %d Hz side %d rise %.1f speed %.1f looking along, strafing in: mantle\n", hz, side, rise, speed);
                    for (float angle : {75.0f, 90.0f}) {
                        const WallTry q = try_wall(a, face, 125.0f, 12.0f, side, angle, rise, speed, 0.0f, 1.0f);
                        ++square;
                        missed += !q.mantled;
                        if (verbose && !q.mantled) std::printf("    %d Hz side %d rise %.1f speed %.1f angle %.0f: no mantle\n", hz, side, rise, speed, angle);
                    }
                }
            }
        }
        CHECK_F(stolen == 0, "%d Hz: %d of %d approaches along a wall were taken by a mantle", hz, stolen, cases);
        CHECK_F(no_run == 0, "%d Hz: %d approaches with room to wall run did not start one", hz, no_run);
        CHECK_F(flicker == 0, "%d Hz: %d approaches restarted the wall run", hz, flicker);
        CHECK_F(missed == 0, "%d Hz: %d of %d square approaches failed to mantle", hz, missed, square);

        // Looking at the wall and pushing forward mantles at once, whatever speed is left along it
        int slow = 0, not_running = 0, grid = 0;
        float worst = 0.0f;
        for (int side : {-1, 1}) {
            const float face = yard + 2.2f * static_cast<float>(side);
            for (bool running : {false, true}) {
                for (float off : {-15.0f, -5.0f, 0.0f, 5.0f, 15.0f}) {
                    for (float along : {0.0f, 2.0f, 4.0f, 6.0f, 9.0f, 11.0f}) {
                        for (float rise : {0.8f, 1.2f, 1.6f, 1.9f}) {
                            for (float strafe : {0.0f, 1.0f, -1.0f}) {
                                // A diagonal key on top of a turned view: the game wants the input within 50 degrees too
                                if (!a.pilot_original_values && std::fabs(off - 45.0f * strafe * static_cast<float>(side)) > 49.0f) continue;
                                const SquareTry q = try_square(a, face, 125.0f, 12.0f, side, off, along, rise, running, strafe);
                                ++grid;
                                not_running += running && !q.was_running && rise > 1.0f; // head over the lip: no run there
                                const bool late = q.mantle_sec < 0.0f || q.mantle_sec > (a.pilot_original_values ? 0.1f : 0.2f);
                                slow += late;
                                worst = std::max(worst, q.mantle_sec);
                                if (verbose && late) std::printf("    %d Hz side %d running %d off %.0f along %.0f rise %.1f strafe %.0f: %.2f s\n",
                                                                 hz, side, running, off, along, rise, strafe, q.mantle_sec);
                            }
                        }
                    }
                }
            }
        }
        CHECK_F(slow == 0 && not_running == 0, "%d Hz: %d of %d square views did not mantle at once (slowest %.2f s)", hz, slow, grid, worst);

        // In between, slower sideways speed mantles and running speed keeps running
        const SquareTry drift = try_square(a, yard + 2.2f, 125.0f, 12.0f, 1, 25.0f, 5.0f, 1.8f, true);
        const SquareTry fast = try_square(a, yard + 2.2f, 125.0f, 12.0f, 1, 32.0f, 9.0f, 1.8f, true);
        CHECK_F(drift.mantle_sec > 0.0f && fast.mantle_sec < 0.0f, "%d Hz: 25 degrees off mantles while drifting, 32 degrees off keeps running", hz);

        // A view wobbling around the limit must not switch back and forth
        try_wall(a, yard + 2.2f, 118.0f, 12.0f, 1, 40.0f, 1.9f, 8.0f, 0.0f, 0.2f);
        int changes = 0;
        bool was = a.apex_traversal.is_active();
        for (int i = 0; i < 240; ++i) {
            a.cam_yaw_rad = -(58.0f + 3.0f * std::sin(static_cast<float>(i) * 0.4f)) * kDegToRad;
            a.step_frame(drive(1.0f), 1.0f / 240.0f);
            const bool now = a.apex_traversal.is_active();
            changes += now != was;
            was = now;
        }
        CHECK_F(changes <= 2, "%d Hz: a wobbling view at the limit changes state %d times", hz, changes);

        // Running just under the top, both sides: forward held must not end the run
        for (int side : {-1, 1}) {
            const float face = yard + 2.2f * static_cast<float>(side);
            const WallTry t = try_wall(a, face, 118.0f, 12.0f, side, 20.0f, 1.9f, 8.0f, 0.0f, 1.2f);
            CHECK_F(t.ran && !t.mantled && t.along > 8.0f, "%d Hz: %s run under the lip continues at %.1f m/s", hz,
                    side < 0 ? "left" : "right", t.along);
        }

        // Low deck (lip at 2 m), both faces
        for (int side : {-1, 1}) {
            const float face = side > 0 ? lane - 6.0f : lane + 6.0f;
            const WallTry glance = try_wall(a, face, 197.0f, 2.0f, side, 25.0f, 1.2f, 6.6f);
            const WallTry square_on = try_wall(a, face, 204.0f, 2.0f, side, 85.0f, 1.2f, 6.6f, 0.0f, 0.8f);
            CHECK_F(!glance.mantled && square_on.on_top, "%d Hz: low deck, glancing past stays off, facing it mantles", hz);
        }

        // A lip above the 80 unit reach is not grabbed from below; the player climbs the wall first
        const WallTry high = try_wall(a, yard + 2.2f, 125.0f, 12.0f, 1, 90.0f, 2.6f, 5.0f, 0.0f, 0.03f);
        CHECK_F(!high.mantled, "%d Hz: no grab at a lip 2.6 m up", hz);
        const WallTry over = try_wall(a, yard + 2.2f, 125.0f, 12.0f, 1, 90.0f, 2.6f, 5.0f, 0.0f, 1.2f);
        CHECK_F(over.ran && over.mantled, "%d Hz: climbing squarely goes from wall run to mantle", hz);

        // Turning into the wall during a run asks for the mantle
        try_wall(a, yard + 2.2f, 125.0f, 12.0f, 1, 15.0f, 1.9f, 6.6f);
        const bool running = a.qm_state.wall_running != 0;
        a.cam_yaw_rad = -kPi * 0.5f;
        bool grabbed = false;
        for (int i = 0; i < 192; ++i) {
            a.step_frame(drive(1.0f), 1.0f / 240.0f);
            grabbed = grabbed || a.apex_traversal.is_active();
        }
        CHECK_F(running && grabbed, "%d Hz: turning to face the wall mid-run mantles", hz);
    }
    a.physics_tick_hz = normal_hz;
}

// ---- Scripted course run -------------------------------------------------------------------

struct CourseResult {
    float time = 0.0f;
    float top_speed = 0.0f;
    int   best_chain = 0;
    int   stage = 0; // furthest deck reached
};

// look_back: the view turns right round on every wall and comes back in the air, while forward stays held
CourseResult run_course(SandboxApp& a, float fps, bool verbose, bool look_back = false) {
    a.enter_pilot_course(false);
    run(a, drive(0.0f), 0.3f);
    const PilotCourseLayout& pc = a.gym.pilot_course;
    const float dt = 1.0f / fps;
    CourseResult r{};
    float since_jump = 10.0f;
    int climb_side = 1;
    for (; r.time < 40.0f; r.time += dt) {
        const Vec3 p = a.player_char.feet_pos;
        const bool ground = a.player_char.on_ground;
        const qm_state_t& q = a.qm_state;
        float target_x = pc.lane_x;
        bool jump = false, crouch = false;
        float yaw = 0.0f;
        since_jump += dt;
        const bool can_double = !ground && !q.wall_running && q.air_jumps_used == 0 && q.vel[2] < 0.0f && since_jump > 0.15f;

        if (p.y < 134.0f) {                       // slide down the first ramp, jump off the runway
            crouch = p.y > 109.0f && p.y < 126.0f;
            target_x = p.y > 126.0f ? pc.lane_x + 1.4f : pc.lane_x;
            jump = ground && p.y > 132.5f;
        } else if (p.y < 154.0f) {                // one wall on the right
            target_x = pc.single_wall_x;
            jump = q.wall_running && p.y > 147.0f;
            if (!q.wall_running && p.y > 147.0f) target_x = pc.lane_x;
            jump = jump || (can_double && p.z < 3.0f);
        } else if (p.y < 162.0f) {
            target_x = pc.lane_x - 1.4f;
            jump = ground && p.y > 160.8f;
        } else if (p.y < 194.0f) {                // left, right, left
            const float off = a.pilot_original_values ? 2.2f : 3.0f; // the game's rules need contact, so aim past the wall face
            target_x = p.y < 171.0f ? pc.lane_x - off : (p.y < 181.0f ? pc.lane_x + off : pc.lane_x - off);
            jump = q.wall_running && ((p.y > 171.0f && p.y < 175.0f) || (p.y > 181.0f && p.y < 185.0f) || p.y > 190.0f);
            jump = jump || (can_double && p.z < 3.0f);
        } else if (p.y < 216.0f && p.z < 7.4f) {  // bounce up between the two walls
            if (p.y < 208.0f && ground) {
                target_x = pc.lane_x;
            } else {
                if (ground) jump = since_jump > 0.3f;
                if (q.wall_running) {
                    climb_side = q.wall_normal[0] > 0.0f ? 1 : -1;
                    jump = q.wall_run_sec > 0.25f;
                }
                if (can_double && !q.wall_running) jump = true;
                target_x = pc.lane_x + 1.8f * static_cast<float>(climb_side);
                if (p.z > 5.9f || p.y < 211.0f) yaw = 0.0f;
            }
        } else if (p.y < 236.0f) {                // run off the tower, double jump the gap
            jump = (ground && p.y > 224.5f) || (can_double && p.y > 226.0f);
        } else if (ground && p.y > 237.0f) {
            r.stage = 5;
            break;
        }

        const bool climbing = p.y >= 208.0f && p.y < 216.0f && p.z < 7.4f && !ground;
        const float look = climbing ? 1.0f : 5.0f;
        yaw = std::clamp(-std::atan2(target_x - p.x, look), -1.1f, 1.1f);
        if (q.wall_running) yaw *= 0.3f;
        a.cam_yaw_rad = look_back && q.wall_running && q.wall_run_sec > 0.05f && p.y < 194.0f ? yaw + kPi : yaw;
        if (jump) since_jump = 0.0f;
        const float steer = q.wall_running ? 0.0f : std::clamp((target_x - p.x) * 0.6f - q.vel[0] * 0.25f, -1.0f, 1.0f);
        a.step_frame(drive(1.0f, steer, jump, crouch), dt);

        if (a.player_char.on_ground) {
            const float y = a.player_char.feet_pos.y, z = a.player_char.feet_pos.z;
            if (z > 1.8f) r.stage = std::max(r.stage, y > 216.0f ? 4 : y > 194.0f ? 3 : y > 154.0f ? 2 : y > 124.0f ? 1 : 0);
            if (z < 0.3f) break; // fell to the floor
        }
        r.top_speed = std::max(r.top_speed, hspeed(a));
        r.best_chain = std::max(r.best_chain, a.qm_state.wall_run_count);
        if (verbose && (q.wall_run_started || q.wall_run_ended || q.wall_jumped || q.air_jumped || q.jumped)) {
            std::printf("    t %.2f pos %.1f %.1f %.1f v %.1f %s\n", r.time, a.player_char.feet_pos.x,
                        a.player_char.feet_pos.y, a.player_char.feet_pos.z, hspeed(a),
                        q.wall_run_started ? "wall" : q.wall_run_ended && !q.wall_jumped ? "wall end" : q.wall_jumped ? "wall jump" : q.air_jumped ? "double" : "jump");
        }
    }
    if (verbose) std::printf("    end %.1f %.1f %.1f\n", a.player_char.feet_pos.x, a.player_char.feet_pos.y, a.player_char.feet_pos.z);
    return r;
}

// Full turns of the view during a run along the yard walls, and a look at what the course does with it
void test_look_around(SandboxApp& a) {
    const auto ini = serialize_sandbox_settings_ini(a.capture_settings());
    SandboxSettings s{};
    CHECK(!a.wall_run_free_look && !a.pilot_mantle_exact && deserialize_sandbox_settings_ini(ini, s) && !s.wall_run_free_look, "looking around is off by default, like the game");
    a.wall_run_free_look = a.pilot_mantle_exact = true;
    CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), s) && s.wall_run_free_look && s.pilot_mantle_exact, "both choices are saved");
    a.wall_run_free_look = a.pilot_mantle_exact = false;
    a.apply_settings(s);
    CHECK(a.wall_run_free_look && a.pilot_mantle_exact, "and loaded");
    a.pilot_mantle_exact = false;

    a.enter_pilot_course(true);
    const int normal_hz = a.physics_tick_hz;
    for (const qm_preset_id_t preset : {QM_PRESET_TITANFALL2, QM_PRESET_TITANFALL2_CLASSIC}) {
        a.set_qm_preset(preset);
        for (int hz : {30, 60, 120, 240}) {
            a.physics_tick_hz = hz;
            for (int look = 0; look < 2; ++look) {
                a.wall_run_free_look = look != 0;
                float low = 100.0f, off_low = 100.0f;
                int kept = 0, runs = 0;
                for (int side = -1; side <= 1; side += 2) {
                    for (int spin = -1; spin <= 1; spin += 2) {
                        const float sd = static_cast<float>(side);
                        place(a, {a.gym.pilot_course.yard_x + 1.65f * sd, 112.0f, 3.0f}, 0.0f, {1.5f * sd, 9.0f, 2.0f});
                        run(a, drive(1.0f), 0.3f, 1.0f / 240.0f);
                        float slowest = 100.0f;
                        for (int i = 0; i < 288; ++i) { // one turn in 1.2 s
                            a.cam_yaw_rad = static_cast<float>(spin * (i + 1)) * 2.0f * kPi / 288.0f;
                            a.step_frame(drive(1.0f), 1.0f / 240.0f);
                            slowest = std::min(slowest, a.qm_state.wall_running ? a.qm_state.vel[1] : -1.0f);
                        }
                        ++runs;
                        kept += slowest > 8.3f;
                        low = std::min(low, slowest);
                        off_low = std::min(off_low, -slowest);
                    }
                }
                if (look) CHECK_F(kept == runs, "%s, %d Hz: a full turn of the view keeps the run, both walls, both ways (slowest %.1f m/s)", qm_preset_name(preset), hz, low);
                else CHECK_F(kept == 0, "%s, %d Hz: without the option every full turn brakes or ends the run (%d of %d kept)", qm_preset_name(preset), hz, kept, runs);
            }
        }
        // Near the wall top, turning past the wall is not a mantle; pressing forward again while facing it is
        a.physics_tick_hz = normal_hz;
        a.wall_run_free_look = true;
        const float face = a.gym.pilot_course.yard_x + 2.2f;
        place(a, {face - 0.45f, 112.0f, 10.0f}, 0.0f, {1.0f, 9.0f, 1.0f});
        run(a, drive(1.0f), 0.2f);
        const bool ran = a.qm_state.wall_running != 0;
        bool grabbed = false;
        for (int i = 0; i < 60; ++i) {
            a.cam_yaw_rad = -kPi * static_cast<float>(i + 1) / 60.0f;
            a.step_frame(drive(1.0f), 1.0f / 120.0f);
            grabbed = grabbed || a.apex_traversal.is_active();
        }
        const bool still = a.qm_state.wall_running != 0;
        a.cam_yaw_rad = -kPi * 0.5f;
        a.step_frame(drive(0.0f), 1.0f / 120.0f);
        bool mantled = false;
        for (int i = 0; i < 36; ++i) {
            a.step_frame(drive(1.0f), 1.0f / 120.0f);
            mantled = mantled || a.apex_traversal.is_active();
        }
        CHECK_F(ran && still && !grabbed && mantled, "%s: turning past the wall keeps running, pressing forward at it mantles", qm_preset_name(preset));
    }
    // Speed While Looking Back, on the real walls: 0.2 s ahead, 1.2 s looking straight back
    // Heights differ by a few cm here: 1% more entry speed does the same. In the core they are equal (test_qm_pilot_game)
    a.wall_run_free_look = true;
    for (const qm_preset_id_t preset : {QM_PRESET_TITANFALL2, QM_PRESET_TITANFALL2_CLASSIC}) {
        a.set_qm_preset(preset);
        for (int hz : {30, 60, 120, 240}) {
            a.physics_tick_hz = hz;
            for (int side = -1; side <= 1; side += 2) {
                float speed[3] = {}, height[3] = {}, after[3] = {};
                bool  on = true;
                int   n = 0;
                for (const float share : {1.0f, 0.65f, 0.1f}) {
                    a.wall_run_look_back_speed = share;
                    const float sd = static_cast<float>(side);
                    place(a, {a.gym.pilot_course.yard_x + 1.65f * sd, 112.0f, 3.0f}, 0.0f, {1.5f * sd, 9.0f, 2.0f});
                    run(a, drive(1.0f), 0.2f, 1.0f / 240.0f);
                    a.cam_yaw_rad = kPi;
                    run(a, drive(1.0f), 1.2f, 1.0f / 240.0f);
                    on = on && a.qm_state.wall_running;
                    speed[n]  = a.qm_state.vel[1];
                    height[n] = a.player_char.feet_pos.z;
                    InputFrame jump = drive(1.0f);
                    jump.jump_held = jump.jump_pressed = true;
                    a.step_frame(jump, 1.0f / 240.0f);
                    run(a, drive(1.0f), 0.15f, 1.0f / 240.0f);
                    after[n++] = a.qm_state.vel[1];
                }
                if (hz == 120 && side == 1) std::printf("       %s: %.2f m/s at 100%%, %.2f at 65%%, %.2f at 10%%; after a wall jump %.2f, %.2f, %.2f\n", qm_preset_name(preset), speed[0], speed[1], speed[2], after[0], after[1], after[2]);
                CHECK_F(on && std::fabs(speed[1] / speed[0] - 0.65f) < 0.02f && std::fabs(speed[2] / speed[0] - 0.1f) < 0.02f, "%s, %d Hz, side %d: looking back runs at 65%% and 10%% (%.2f, %.2f, %.2f m/s)",
                        qm_preset_name(preset), hz, side, speed[0], speed[1], speed[2]);
                CHECK_F(std::fabs(height[1] - height[0]) < 0.1f && std::fabs(height[2] - height[0]) < 0.1f && after[1] > speed[1] && after[2] > speed[2], "at the same height (%.2f, %.2f, %.2f m), and a jump off keeps the speed there is", height[0], height[1], height[2]);
            }
        }
    }
    a.physics_tick_hz = normal_hz;
    a.wall_run_look_back_speed = 0.4f;
    {
        SandboxSettings s{};
        const int n = a.titanfall_changes();
        CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), s) && s.wall_run_look_back_speed == 0.4f, "the speed while looking back is saved");
        a.wall_run_look_back_speed = 1.0f;
        CHECK(a.titanfall_changes() == n - 1, "and counted as a change");
        a.wall_run_look_back_speed = 0.4f;
        a.reset_titanfall();
        CHECK(a.wall_run_look_back_speed == 1.0f && !a.wall_run_free_look, "and reset");
        SandboxSettings bad{};
        deserialize_sandbox_settings_ini("wall_run_look_back_speed=nan\n", bad);
        CHECK(bad.wall_run_look_back_speed == 1.0f, "a bad value falls back");
    }
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    a.wall_run_free_look = false;
}

// The game's own mantle: length by height, and the speed it hands back
void test_game_mantle(SandboxApp& a) {
    a.enter_pilot_course(true);
    const float face = a.gym.pilot_course.yard_x + 2.2f; // lip at 12 m
    const int normal_hz = a.physics_tick_hz;
    // Length by ledge height as read from the game: 80 units 1.11 s, 70 1.0, 60 0.90, 40 0.44, 20 0.29
    const auto length_of = [](float rise) {
        const int band = rise > 70.0f ? 0 : rise > 50.0f ? 1 : rise > 30.0f ? 2 : 3;
        static constexpr float sec[4] = {1.11f, 1.0f, 0.5f, 0.35f}, from[4] = {0.0f, 0.125f, 0.375f, 0.625f};
        const float up = 80.0f / 110.0f;
        return (1.0f - up * (80.0f - rise) / 80.0f) * sec[band] / (1.0f - up * from[band]);
    };
    CHECK(std::fabs(length_of(80.0f) - 1.11f) < 0.01f && std::fabs(length_of(60.0f) - 0.90f) < 0.01f && std::fabs(length_of(40.0f) - 0.44f) < 0.01f, "mantle lengths follow the game's table");
    for (int hz : {30, 60, 120, 240}) {
        a.physics_tick_hz = hz;
        for (const float from_rise : {79.0f, 60.0f, 40.0f, 25.0f}) {
            for (int hold = 0; hold < 2; ++hold) {
                place(a, {face - 0.40f, 125.0f, 12.0f - from_rise * kUnit}, -kPi * 0.5f, {1.0f, 6.0f, 0.0f});
                float started = -1.0f, t = 0.0f, rise = 0.0f, left = 0.0f;
                bool active = false;
                for (; t < 2.0f; t += 1.0f / 240.0f) {
                    const float z = a.player_char.feet_pos.z;
                    InputFrame in = drive(!hold && active && qt_progress(&a.apex_traversal.qt_state()) > 0.9f ? 0.0f : 1.0f);
                    in.sprint_held = true;
                    a.step_frame(in, 1.0f / 240.0f);
                    if (!active && a.apex_traversal.is_active()) { started = t; rise = (12.0f - z) / kUnit; active = true; }
                    if (active && !a.apex_traversal.is_active()) { left = hspeed(a); break; }
                }
                const float sec = t - started;
                const float speed = hold ? 260.0f * kUnit : 0.0f;
                CHECK_F(started >= 0.0f && std::fabs(sec - length_of(rise)) < 0.06f && std::fabs(left - speed) < 0.7f && std::fabs(a.qm_state.vel[1]) < 0.7f,
                        "%d Hz: %.0f unit ledge takes %.2f s and hands back %.1f m/s", hz, rise, sec, left);
            }
        }
    }
    a.physics_tick_hz = normal_hz;
    // Letting go early drops back, jump without pushing at the wall kicks off
    for (int jump = 0; jump < 2; ++jump) {
        place(a, {face - 0.40f, 125.0f, 12.0f - 78.0f * kUnit}, -kPi * 0.5f, {1.0f, 0.0f, 0.0f});
        for (int i = 0; i < 60 && !a.apex_traversal.is_active(); ++i) a.step_frame(drive(1.0f), 1.0f / 120.0f);
        run(a, drive(1.0f), jump ? 0.5f : 0.15f);
        const bool on = a.apex_traversal.is_active();
        a.step_frame(drive(0.0f, 0.0f, jump != 0), 1.0f / 120.0f);
        run(a, drive(0.0f), 0.05f);
        CHECK_F(on && !a.apex_traversal.is_active() && (jump ? a.qm_state.vel[0] < -4.5f && a.qm_state.vel[2] > 3.0f : a.qm_state.vel[2] < 0.0f),
                "%s during a mantle", jump ? "jump kicks off the wall" : "letting go early drops");
    }
    // The exact rule takes 45 degree approaches near the top, the default runs
    for (int exact = 0; exact < 2; ++exact) {
        a.pilot_mantle_exact = exact != 0;
        const WallTry t = try_wall(a, face, 125.0f, 12.0f, 1, 45.0f, 1.2f, 6.6f);
        CHECK_F(t.mantled == (exact != 0) && (exact || t.ran), "45 degrees near the top: %s", exact ? "the game's rule mantles" : "wall run first");
    }
    a.pilot_mantle_exact = false;
    // Half a stick walks at three quarters of the speed
    a.teleport(TeleportId::HubSpawn);
    InputFrame half = drive(0.5f);
    a.input.bindings.auto_sprint_apex = false;
    run(a, half, 0.4f);
    CHECK_F(std::fabs(hspeed(a) - 173.5f * 0.75f * kUnit) < 0.05f, "half stick walks at %.2f m/s", hspeed(a));
    a.input.bindings.auto_sprint_apex = true;
}

void test_course_look_back(SandboxApp& a, bool verbose) {
    a.wall_run_free_look = true;
    const CourseResult ahead = run_course(a, 120.0f, verbose);
    const CourseResult back = run_course(a, 120.0f, verbose, true);
    a.wall_run_free_look = false;
    const CourseResult off = run_course(a, 120.0f, verbose, true);
    CHECK_F(ahead.stage == 5 && back.stage == 5 && back.best_chain >= 3 && std::fabs(back.time - ahead.time) < 1.5f,
            "course looking back on every wall: stage %d in %.1f s, chain %d (%.1f s looking ahead)", back.stage, back.time, back.best_chain, ahead.time);
    CHECK_F(off.stage < 5 || off.time > ahead.time + 1.0f, "the same without the option: stage %d, chain %d", off.stage, off.best_chain);
}

void test_course(SandboxApp& a, bool verbose) {
    float ref = 0.0f;
    for (float fps : {30.0f, 60.0f, 120.0f, 240.0f}) {
        const CourseResult r = run_course(a, fps, verbose);
        CHECK_F(r.stage == 5, "course at %.0f FPS: stage %d, %.1f s, top %.1f m/s, chain %d", fps, r.stage, r.time, r.top_speed, r.best_chain);
        CHECK_F(r.best_chain >= 3, "chained %d walls without landing", r.best_chain);
        CHECK_F(r.top_speed > 10.8f, "chain speed %.1f m/s beats the single-wall cap", r.top_speed);
        if (ref > 0.0f) CHECK_F(std::fabs(r.time - ref) < 1.5f, "course time %.1f s close to %.1f s", r.time, ref);
        else ref = r.time;
    }
}

// Anyone who gets over a border lands back in the same part of the map
void test_map_edges(SandboxApp& a) {
    struct Edge { const char* name; Vec3 top; float yaw; TeleportId from, back; };
    const float east = -1.5707963f, west = 1.5707963f, south = 3.1415927f;
    const Edge edges[] = {
        {"pilot east",      {173.0f, 176.0f, 8.1f},  east,  TeleportId::PilotYard,      TeleportId::PilotYard},
        {"pilot north",     {142.0f, 251.0f, 8.1f},  0.0f,  TeleportId::PilotCourse,    TeleportId::PilotCourse},
        {"pilot south",     {150.0f, 101.0f, 8.1f},  south, TeleportId::PilotYard,      TeleportId::PilotYard},
        {"playground north",{150.0f, 76.0f, 8.1f},  0.0f,  TeleportId::ApexPlayground, TeleportId::ApexPlayground},
        {"playground east", {190.0f, 25.0f, 8.1f},  east,  TeleportId::PilotYard,      TeleportId::ApexPlayground},
        {"playground south",{100.0f, -164.0f, 8.1f}, south, TeleportId::AimingRange,  TeleportId::ApexPlayground},
        {"FPV west",        {-130.0f, 175.0f, 8.1f}, west,  TeleportId::ApexPlayground, TeleportId::FpvYard},
        {"range east",      {40.0f, 85.0f, 8.1f},    east,  TeleportId::AimingRange,    TeleportId::AimingRange},
        {"arena south",     {30.0f, -110.0f, 8.1f},  south, TeleportId::ApexPlayground, TeleportId::HubSpawn},
    };
    a.reset_all_defaults();
    for (int p = 0; p < QM_PRESET_COUNT; ++p) {
        a.set_qm_preset(static_cast<qm_preset_id_t>(p));
        for (const Edge& e : edges) {
            a.teleport(e.from);
            place(a, e.top, e.yaw);
            float lowest = 0.0f;
            bool left = false, back = false;
            for (int i = 0; i < 120 * 6 && !back; ++i) {
                a.step_frame(drive(1.0f), 1.0f / 120.0f);
                lowest = std::min(lowest, a.player_char.feet_pos.z);
                left = left || a.player_char.feet_pos.z < -1.0f;
                back = left && a.player_char.feet_pos.z > -0.5f;
            }
            const Vec3 want = GymMap::get_teleport(e.back).position;
            const float off = length(a.player_char.feet_pos - want);
            const float speed = hspeed(a);
            run(a, drive(0.0f), 0.5f);
            CHECK_F(left && back && off < 1.0f && lowest > -10.0f && speed < 1.0f && a.player_char.on_ground && a.qm_preset == p,
                    "%s, over the %s border: back %.1f m from the start, lowest %.1f", qm_preset_name(static_cast<qm_preset_id_t>(p)),
                    e.name, off, lowest);
        }
    }

    // Random grappling, jumping and turning: always inside the map or on the way back to it
    unsigned seed = 7;
    auto rnd = [&seed]() { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 16) / 65535.0f; };
    for (qm_preset_id_t p : {QM_PRESET_TITANFALL2, QM_PRESET_APEX_LEGENDS, QM_PRESET_APEX_CLASSIC}) {
        a.set_qm_preset(p);
        a.pilot_gr_params.cooldown_scale = 0.0f;
        a.gr_params.cooldown_scale = 0.0f;
        for (TeleportId id : {TeleportId::PilotYard, TeleportId::ApexPlayground}) {
            a.teleport(id);
            int resets = 0;
            float low = 0.0f, high = 0.0f, stray = 0.0f, prev_z = 0.0f;
            InputFrame in{};
            for (int i = 0; i < 60 * 120; ++i) {
                if (i % 30 == 0) {
                    in = drive(1.0f, rnd() * 2.0f - 1.0f, rnd() < 0.4f, rnd() < 0.15f);
                    in.grapple_held = in.grapple_pressed = rnd() < 0.5f;
                    a.cam_yaw_rad += (rnd() - 0.5f) * 1.6f;
                    a.cam_pitch_rad = rnd() * 0.9f;
                }
                a.step_frame(in, 1.0f / 60.0f);
                in.jump_pressed = in.grapple_pressed = false;
                const Vec3 f = a.player_char.feet_pos;
                if (prev_z < -4.0f && f.z > -0.5f) ++resets;
                prev_z = f.z;
                low = std::min(low, f.z);
                high = std::max(high, f.z);
                stray = std::max({stray, -131.0f - f.x, f.x - 191.0f, -165.0f - f.y, f.y - 252.0f});
            }
            CHECK_F(low > -10.0f && high > 3.0f && stray < 60.0f, "%s from %s, 2 min of random grappling: %d falls recovered, z %.1f..%.1f, %.0f m out",
                    qm_preset_name(p), GymMap::get_teleport(id).name, resets, low, high, stray);
        }
    }
    a.reset_all_defaults();
    a.teleport(TeleportId::HubSpawn);
}

// Slide, stand up and slide again right away. Returns the boosts and the slide sounds.
struct SlideTwice { int boosts = 0, sounds = 0; };
SlideTwice slide_twice(SandboxApp& a) {
    a.reset_player();
    place(a, {a.gym.pilot_course.yard_x, 116.0f, 0.02f}, 0.0f);
    InputFrame sprint = drive(1.0f);
    sprint.sprint_held = true;
    run(a, sprint, 0.8f);
    SlideTwice r{};
    const int before = a.movement.audio.play_count(MoveSound::SlideStart);
    for (int n = 0; n < 2; ++n) {
        for (int i = 0; i < 24; ++i) {
            a.step_frame(drive(1.0f, 0.0f, false, true), 1.0f / 120.0f);
            r.boosts += a.qm_state.slide_started && a.qm_state.slide_boost_given > 0.2f;
        }
        for (int i = 0; i < 120 && a.qm_state.sliding; ++i) a.step_frame(sprint, 1.0f / 120.0f);
        run(a, sprint, 0.1f);
    }
    r.sounds = a.movement.audio.play_count(MoveSound::SlideStart) - before;
    return r;
}

enum class Lurch { Keys, Pad, PadUnread, Touch };
struct LurchHop { Vec3 vel{}; int lurches = 0; };

// Sprint, jump, and 0.1 s later go right. PadUnread moves the same way without reporting the pad's stick.
LurchHop lurch_hop(SandboxApp& a, Lurch by) {
    a.reset_player();
    place(a, {a.gym.pilot_course.yard_x, 116.0f, 0.02f}, 0.0f);
    auto input = [&](float fwd, float right, bool jump, bool press) {
        InputFrame in = drive(fwd, right, jump);
        in.sprint_held = true;
        if (by == Lurch::Keys) in.digital_move_press_count = press ? 1 : 0;
        if (by == Lurch::Pad || by == Lurch::PadUnread) in.analog_move_active = std::hypot(fwd, right) > 0.12f;
        if (by == Lurch::Pad) { in.left_stick_x = right; in.left_stick_y = fwd; }
        return in;
    };
    run(a, input(1.0f, 0.0f, false, false), 0.8f);
    a.step_frame(input(1.0f, 0.0f, true, false), 1.0f / 120.0f);
    run(a, input(1.0f, 0.0f, false, false), 0.1f);
    a.step_frame(input(0.0f, 0.0f, false, false), 1.0f / 120.0f);
    LurchHop r{};
    for (int i = 0; i < 24; ++i) {
        a.step_frame(input(0.0f, 1.0f, false, i == 0), 1.0f / 120.0f);
        r.lurches += a.qm_state.tap_strafed;
    }
    r.vel = {a.qm_state.vel[0], a.qm_state.vel[1], a.qm_state.vel[2]};
    return r;
}

void test_controller_lurch(SandboxApp& a) {
    auto same = [](const LurchHop& p, const LurchHop& q) { return length(p.vel - q.vel) < 1e-4f && p.lurches == q.lurches; };
    CHECK(!a.controller_lurch, "Controller Lurch is off by default");
    for (const qm_preset_id_t p : {QM_PRESET_TITANFALL2, QM_PRESET_APEX_LEGENDS, QM_PRESET_QUAKE_VQ3}) {
        a.set_qm_preset(p);
        const int one = p == QM_PRESET_QUAKE_VQ3 ? 0 : 1;
        a.controller_lurch = false;
        const LurchHop keys = lurch_hop(a, Lurch::Keys), touch = lurch_hop(a, Lurch::Touch);
        const LurchHop off = lurch_hop(a, Lurch::Pad), unread = lurch_hop(a, Lurch::PadUnread);
        a.controller_lurch = true;
        const LurchHop on = lurch_hop(a, Lurch::Pad);
        CHECK_F(off.lurches == 0 && same(off, unread), "%s: off leaves the controller as it was", qm_preset_name(p));
        CHECK_F(on.lurches == one && same(on, keys), "%s: a stick flick is the keyboard lurch (%d, %.2f %.2f m/s)", qm_preset_name(p), on.lurches, on.vel.x, on.vel.y);
        CHECK_F(same(keys, lurch_hop(a, Lurch::Keys)) && same(touch, lurch_hop(a, Lurch::Touch)), "%s: keyboard and touch stick are the same on and off (touch lurches: %d)",
                qm_preset_name(p), touch.lurches);
    }
    SandboxSettings s{}, old{};
    CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), s) && s.controller_lurch, "Controller Lurch is saved");
    CHECK(deserialize_sandbox_settings_ini("gun_audio_volume=0.5\n", old) && !old.controller_lurch, "an old save keeps it off");
    a.reset_all_defaults();
    CHECK(!a.controller_lurch, "Reset All Defaults turns it off");
    a.teleport(TeleportId::HubSpawn);
}

void test_slide_boost_setting(SandboxApp& a) {
    CHECK(!a.slide_boost_classic, "slide boosts have no cooldown by default");
    for (const qm_preset_id_t p : {QM_PRESET_TITANFALL2, QM_PRESET_APEX_LEGENDS}) {
        a.set_qm_preset(p);
        a.slide_boost_classic = false;
        const SlideTwice free = slide_twice(a);
        a.slide_boost_classic = true;
        const SlideTwice classic = slide_twice(a);
        CHECK_F(free.boosts == 2 && free.sounds == 2 && classic.boosts == 1, "%s: %d boosts and %d sounds without cooldown, %d in Classic",
                qm_preset_name(p), free.boosts, free.sounds, classic.boosts);
    }
    SandboxSettings s{}, old{};
    CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), s) && s.slide_boost_classic, "Classic is saved");
    CHECK(deserialize_sandbox_settings_ini("gun_audio_volume=0.5\n", old) && !old.slide_boost_classic, "an old save gets no cooldown");
    a.reset_all_defaults();
    a.teleport(TeleportId::HubSpawn);
}

// Slide In Any Direction, in the real world with the real controls: keyboard and stick, running, landing, downhill, turning, jumping
void test_slide_any_direction(SandboxApp& a) {
    SandboxSettings s{}, old{};
    CHECK(!a.slide_any_direction && deserialize_sandbox_settings_ini("gun_audio_volume=0.5\n", old) && !old.slide_any_direction, "slides in any direction are off by default and in an old save");
    a.slide_any_direction = true;
    CHECK(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), s) && s.slide_any_direction, "the choice is saved");
    CHECK(a.titanfall_changes() == 1, "and counted as a change");
    a.reset_titanfall();
    CHECK(!a.slide_any_direction && a.titanfall_changes() == 0, "and reset with the tab");
    a.apply_settings(s);
    CHECK(a.slide_any_direction, "and loaded");
    a.reset_all_defaults();
    CHECK(!a.slide_any_direction, "and off after Reset All Defaults");

    const int normal_hz = a.physics_tick_hz;
    const float u = kUnit;
    struct Way { const char* name; float f, r; bool stick; };
    static constexpr Way ways[] = {{"keys back", -1, 0, false}, {"keys left", 0, -1, false}, {"keys back right", -1, 1, false},
                                   {"stick back", -0.99f, 0.05f, true}, {"stick right", 0.04f, 0.99f, true}, {"stick back left", -0.7f, -0.7f, true}};
    for (const qm_preset_id_t preset : {QM_PRESET_TITANFALL2, QM_PRESET_APEX_LEGENDS}) {
        a.enter_pilot_course(true);
        a.set_qm_preset(preset);
        const char* name = qm_preset_name(preset);
        for (const int fps : {30, 60, 120, 240}) {
            a.physics_tick_hz = fps == 30 ? 60 : fps; // the ticks a player can choose; 30 fps draws every second one
            const float dt = 1.0f / static_cast<float>(fps);
            for (const Way& w : ways) {
                const auto in = [&](bool crouch, bool jump = false) {
                    InputFrame i = drive(w.f, w.r, jump, crouch);
                    i.analog_move_active = w.stick;
                    i.crouch_pressed = crouch && !a.player_char.crouching && !a.qm_state.sliding;
                    return i;
                };
                const float len = std::hypot(w.f, w.r);
                const auto start = [&](bool on) {
                    a.slide_any_direction = on;
                    a.slide_boost_classic = false;
                    a.teleport(TeleportId::HubSpawn); // room on every side
                    place(a, a.player_char.feet_pos, 0.0f);
                    run(a, in(false), 0.6f, dt);
                };
                const auto along = [&] { return (a.qm_state.vel[0] * w.r + a.qm_state.vel[1] * w.f) / len; };
                start(false);
                run(a, in(true), 0.1f, dt);
                const bool off = a.qm_state.sliding != 0;
                start(true);
                const float ran = hspeed(a);
                float top = 0.0f;
                for (int i = 0; i < std::max(1, fps / 30); ++i) { a.step_frame(in(true), dt); top = std::max(top, hspeed(a)); }
                const bool slid = a.qm_state.sliding != 0;
                float ended[2];
                bool kept = true;
                for (int turn = 0; turn < 2; ++turn) {
                    start(true);
                    const int n = static_cast<int>(0.5f / dt + 0.5f);
                    for (int i = 0; i < n; ++i) {
                        if (turn) a.cam_yaw_rad = kPi * static_cast<float>(i) / static_cast<float>(n);
                        a.step_frame(in(true), dt);
                    }
                    ended[turn] = along();
                    kept = kept && a.qm_state.sliding && along() > 0.995f * hspeed(a);
                }
                const float before = hspeed(a);
                a.step_frame(in(true, true), dt);
                const float jumped = along();
                const bool hop = a.qm_state.vel[2] > 4.0f;
                CHECK_F(!off && slid && std::fabs(ran - 173.5f * u) < 5.0f * u && top > ran + 135.0f * u, "%s, %s, %d fps: runs %.0f u/s, slides at %.0f; without the option no slide", name, w.name, fps, ran / u, top / u);
                CHECK_F(kept && std::fabs(ended[1] - ended[0]) < 4.0f * u && hop && jumped > before - 6.0f * u, "after 0.5 s %.0f u/s, %.0f with the view turned round, slide jump %.0f", ended[0] / u, ended[1] / u, jumped / u);
            }
            // Backwards: landing, downhill, a second slide with either cooldown, a wall run out of a slide jump
            a.slide_any_direction = true;
            place(a, {a.gym.pilot_course.yard_x, 128.0f, 2.0f}, 0.0f, {0.0f, -6.0f, 0.0f});
            bool landed = false;
            float land = 0.0f;
            for (int i = 0; i < fps && !landed; ++i) {
                a.step_frame(drive(-1.0f, 0.0f, false, true), dt);
                landed = a.qm_state.sliding != 0;
                land = -a.qm_state.vel[1];
            }
            CHECK_F(landed && land > 6.0f, "%s, %d fps: lands backwards in a slide at %.0f u/s", name, fps, land / u);
            float peak[2] = {};
            for (int back = 0; back < 2; ++back) {
                const Vec3 top = a.gym.pilot_course.slide_hill_top;
                place(a, {top.x, 246.0f, top.z + 0.05f}, back ? 0.0f : kPi);
                run(a, drive(0.0f), 0.1f, dt);
                a.qm_state.vel[1] = -200.0f * u;
                for (int i = 0; i < 5 * fps / 4; ++i) {
                    a.step_frame(drive(back ? -1.0f : 1.0f, 0.0f, false, true), dt);
                    peak[back] = std::max(peak[back], -a.qm_state.vel[1]);
                }
            }
            CHECK_F(peak[1] > 330.0f * u && std::fabs(peak[1] - peak[0]) < 15.0f * u, "%s, %d fps: downhill %.0f u/s backwards, %.0f forwards", name, fps, peak[1] / u, peak[0] / u);
            for (const bool classic : {false, true}) {
                a.slide_boost_classic = classic;
                place(a, {a.gym.pilot_course.yard_x, 128.0f, 0.02f}, 0.0f);
                int boosts = 0, starts = 0;
                for (int n = 0; n < 2; ++n) {
                    run(a, drive(-1.0f), 0.5f, dt);
                    a.step_frame(drive(-1.0f, 0.0f, false, true), dt);
                    starts += a.qm_state.sliding;
                    boosts += a.qm_state.sliding && a.qm_state.slide_boost_given > 100.0f * u;
                    run(a, drive(-1.0f, 0.0f, false, true), 0.2f, dt);
                }
                CHECK_F(starts == 2 && boosts == (classic ? 1 : 2), "%s, %d fps: %s cooldown, %d backward slides with %d boosts", name, fps, classic ? "the game's" : "no", starts, boosts);
            }
            a.slide_boost_classic = false;
            if (preset != QM_PRESET_TITANFALL2) continue;
            place(a, {a.gym.pilot_course.yard_x + 0.6f, 128.0f, 0.02f}, 0.0f);
            run(a, drive(-1.0f), 0.5f, dt);
            run(a, drive(-1.0f, 0.0f, false, true), 0.25f, dt);
            a.step_frame(drive(-1.0f, 0.0f, true, true), dt);
            bool ran_wall = false;
            for (int i = 0; i < fps && !ran_wall; ++i) {
                a.step_frame(drive(-0.7f, 0.7f), dt);
                ran_wall = a.qm_state.wall_running != 0;
            }
            CHECK_F(ran_wall && a.qm_state.vel[1] < 0.0f, "%d fps: a backward slide jump goes on into a wall run (%.0f u/s)", fps, -a.qm_state.vel[1] / u);
        }
        // Standing and creeping just crouch
        a.physics_tick_hz = normal_hz;
        place(a, {a.gym.pilot_course.yard_x, 128.0f, 0.02f}, 0.0f);
        run(a, drive(0.0f), 0.2f);
        run(a, drive(0.0f, 0.0f, false, true), 0.2f);
        const bool still = !a.qm_state.sliding && a.player_char.crouching;
        place(a, {a.gym.pilot_course.yard_x, 128.0f, 0.02f}, 0.0f);
        InputFrame slow = drive(-0.5f);
        slow.analog_move_active = true;
        run(a, slow, 0.5f);
        slow.crouch_held = true;
        run(a, slow, 0.2f);
        CHECK_F(still && !a.qm_state.sliding && a.player_char.crouching, "%s: standing or creeping back just crouches", name);
    }
    a.physics_tick_hz = normal_hz;
    a.reset_all_defaults();
    a.teleport(TeleportId::HubSpawn);
}

// Runs last: the tests above made every move for real, so each one must have asked for its sound.
void test_movement_sounds(SandboxApp& a) {
    const MovementAudio& s = a.movement.audio;
    const struct { MoveSound id; const char* name; } moves[] = {
        {MoveSound::Jump, "jump"}, {MoveSound::DoubleJump, "double jump"}, {MoveSound::WallRunStart, "wall run"},
        {MoveSound::WallStep, "wall steps"}, {MoveSound::WallJump, "wall jump"}, {MoveSound::SlideStart, "slide"},
        {MoveSound::Land, "landing"}, {MoveSound::GrappleFire, "grapple fire"}, {MoveSound::GrappleAttach, "grapple attach"},
        {MoveSound::GrappleRelease, "grapple release"}, {MoveSound::Mantle, "mantle"}};
    for (const auto& m : moves) CHECK_F(s.play_count(m.id) > 0, "sound for %s: %d", m.name, s.play_count(m.id));

    const auto slide = [&a] {
        a.enter_pilot_course(true);
        run(a, drive(1.0f), 1.0f);
        run(a, drive(1.0f, 0.0f, false, true), 0.2f);
        return a.qm_state.sliding && a.movement.audio.loop_level(MoveLoop::Slide) > 0.3f;
    };
    CHECK(slide(), "the slide loop plays while sliding");
    a.step_frame(drive(0.0f), 1.0f / 120.0f, false);
    CHECK(s.loop_level(MoveLoop::Slide) == 0.0f, "losing focus stops it");
    const bool again = slide();
    a.reset_player();
    CHECK(again && s.loop_level(MoveLoop::Slide) == 0.0f, "a reset stops it");
    const bool third = slide();
    a.toggle_pogo_mode();
    CHECK(third && s.loop_level(MoveLoop::Slide) == 0.0f, "changing mode stops it");
    run(a, drive(0.0f, 0.0f, true), 0.5f);
    a.toggle_pogo_mode();

    a.movement.audio.set_volume(0.35f);
    a.set_movement_muted(true);
    const std::string text = serialize_sandbox_settings_ini(a.capture_settings());
    a.reset_all_defaults();
    CHECK(!s.muted() && s.volume() == MovementAudio::kDefaultVolume, "movement sounds are on by default");
    SandboxSettings saved{};
    CHECK(deserialize_sandbox_settings_ini(text, saved) && saved.movement_muted && std::fabs(saved.movement_volume - 0.35f) < 1e-4f,
          "movement volume and mute are saved");
}

} // namespace

int main(int argc, char** argv) {
    const std::string arg = argc > 1 ? argv[1] : "";
    const bool verbose = arg == "-v";
    // The suite in parts that can run side by side; everything without one of these.
    // Only --moves touches the settings file and counts sounds.
    auto part = [&](const char* name) { return arg.rfind("--", 0) != 0 || arg == name; };
    SandboxApp app{};
    if (!app.init_headless()) {
        std::fprintf(stderr, "init_headless failed\n");
        return 1;
    }
    app.adv_persist_to_disk = false;
    if (part("--moves")) {
    test_default_movement(app);
    test_default_in_spawn_area_and_modes(app);
    test_player_height(app);
    }
    app.fa_force_original_aim = true;
    if (part("--moves")) {
    test_preset_and_settings(app);
    test_kick_feedback(app);
    test_wall_crouch(app);
    test_wall_run_in_world(app);
    test_wall_grace_cleared(app);
    test_slides_in_world(app);
    test_slide_camera(app);
    test_pilot_grapple(app);
    test_no_grapple_cooldown(app);
    test_grapple_switch(app);
    test_grapple_touch_button(app);
    test_mantle(app);
    test_wall_run_beats_mantle(app, verbose);
    test_game_mantle(app);
    test_look_around(app);
    }
    app.set_qm_preset(QM_PRESET_TITANFALL2_CLASSIC); // our first port stays playable to compare
    if (part("--classic")) {
    test_wall_run_in_world(app);
    test_slides_in_world(app);
    test_mantle(app);
    test_wall_run_beats_mantle(app, verbose);
    test_course(app, verbose);
    }
    app.set_qm_preset(QM_PRESET_TITANFALL2);
    if (part("--course")) {
    test_course_look_back(app, verbose);
    for (const float h : {1.4f, 2.0f, 1.6f}) { // The courses stay passable at every height
        app.player_height_m = h;
        test_course(app, verbose);
    }
    }
    app.player_height_m = 1.6f;
    if (part("--edges")) {
    test_map_edges(app);
    test_extreme_heights(app);
    test_controller_lurch(app);
    test_slide_boost_setting(app);
    }
    if (part("--slides")) {
    test_slide_any_direction(app);
    }
    if (part("--moves")) test_movement_sounds(app);
    app.shutdown();
    std::printf("\n=== Pilot Movement: %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
