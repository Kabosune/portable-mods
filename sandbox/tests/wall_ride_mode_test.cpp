// Wall Ride mode in the real sandbox: SandboxApp + Jolt + the practice walls.
// Checks attaching, both corner kinds, wall jumps, chains and drops at several frame rates, and that the mode
// leaves everything else alone.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <cmath>
#include <cstdio>
#include <cstring>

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

bool near(Vec3 a, Vec3 b, float d) { return length(a - b) < d; }

// A player at a fixed frame rate. `until` ends a wait early.
struct Player {
    SandboxApp& app;
    float       fps;
    InputFrame  in{};
    WallRideMode& ride = app.wallride;

    void frame() {
        app.step_frame(in, 1.0f / fps);
        in.jump_pressed = in.fire_pressed = false;
    }
    template <class F> bool until(float seconds, F done) {
        for (int i = 0; i < static_cast<int>(seconds * fps); ++i) {
            if (done()) return true;
            frame();
        }
        return done();
    }
    void wait(float seconds) { until(seconds, [] { return false; }); }
    void hold_jump() { in.jump_held = in.jump_pressed = true; }
    void let_go() { in.jump_held = false; frame(); }
    void look(float degrees_left) { app.cam_yaw_rad = degrees_left * kDegToRad; }
    // Run up beside the wall on the right and catch it
    bool catch_wall(int section, float right = 0.25f, float run_up = 0.9f) {
        in = {};
        app.wall_ride_go_to(section);
        in.move_forward = 1.0f;
        in.move_right   = right;
        wait(run_up);
        hold_jump();
        return until(1.0f, [&] { return ride.riding(); });
    }
};

void test_long_wall(SandboxApp& app, float fps) {
    Player p{app, fps};
    CHECK(p.catch_wall(0), "%.0f fps: holding Jump beside the wall attaches", fps);
    p.in.move_right = 0.0f;
    p.wait(0.3f);
    const Vec3 from = p.ride.feet;
    p.wait(2.0f);
    const float covered = p.ride.feet.y - from.y;
    CHECK(p.ride.riding() && std::fabs(covered - 14.3f) < 0.4f && std::fabs(p.ride.feet.z - from.z) < 0.1f,
          "%.0f fps: rides level at 7.15 m/s (%.2f m in 2 s, height %.2f to %.2f)", fps, covered, from.z, p.ride.feet.z);
    const float face_gap = wall_ride_station(0).spawn.x + 1.0f - p.ride.feet.x;
    CHECK(face_gap > 0.34f && face_gap < 0.42f, "%.0f fps: stays against the wall (%.3f m)", fps, face_gap);

    const float before = p.ride.speed();
    const int had = p.ride.jumps;
    p.let_go();
    CHECK(!p.ride.riding() && p.ride.jumps == had + 1 && p.ride.speed() > before + 2.0f && p.ride.vel.z > 5.5f && p.ride.vel.x < -2.5f,
          "%.0f fps: letting go jumps off with a boost (%.1f to %.1f m/s)", fps, before, p.ride.speed());

    CHECK(p.catch_wall(0), "%.0f fps: attaches again", fps);
    const int jumps = p.ride.jumps;
    p.in.crouch_held = true;
    p.frame();
    CHECK(!p.ride.riding() && p.ride.jumps == jumps && p.ride.vel.z < 3.1f, "%.0f fps: crouch drops without a jump", fps);

    CHECK(p.catch_wall(0), "%.0f fps: and again", fps);
    p.in.fire_held = true;
    p.frame();
    p.frame();
    CHECK(p.ride.jumps == jumps + 1 && !p.ride.riding(), "%.0f fps: LMB jumps off while Jump is held", fps);

    // Without the stick: to the end of the wall, round it and back along the other side
    CHECK(p.catch_wall(0), "%.0f fps: last time", fps);
    p.in.move_right = p.in.move_forward = 0.0f;
    const int turns = p.ride.turns;
    p.wait(12.0f);
    CHECK(p.ride.riding() && p.ride.turns == turns + 2 && p.ride.vel.y < -7.0f && p.ride.feet.x > wall_ride_station(0).spawn.x + 2.0f,
          "%.0f fps: no stick needed, rides round the end of the wall and back", fps);
}

void test_corners(SandboxApp& app, float fps) {
    Player p{app, fps};
    // Round the block: four outside corners bring the player back
    CHECK(p.catch_wall(1), "%.0f fps: attaches to the block", fps);
    p.in.move_forward = p.in.move_right = 0.0f; // Momentum alone goes round
    const int turns = p.ride.turns;
    float slowest = 99.0f;
    const bool round = p.until(12.0f, [&] {
        slowest = std::min(slowest, p.ride.speed());
        return !p.ride.riding() || p.ride.turns - turns >= 5;
    });
    CHECK(round && p.ride.riding() && slowest > 6.9f, "%.0f fps: %d outside corners in one ride, never below %.1f m/s", fps, p.ride.turns - turns, slowest);

    // Into the court: two inside corners
    CHECK(p.catch_wall(2), "%.0f fps: attaches in the court", fps);
    p.in.move_forward = p.in.move_right = 0.0f;
    const int inside = p.ride.turns;
    slowest = 99.0f;
    p.until(6.0f, [&] {
        slowest = std::min(slowest, p.ride.speed());
        return !p.ride.riding() || (p.ride.turns - inside >= 2 && p.ride.feet.y < 20.0f);
    });
    CHECK(p.ride.riding() && p.ride.turns - inside == 2 && p.ride.vel.y < -6.9f && slowest > 6.9f,
          "%.0f fps: two inside corners and back out (%d turns, %.1f m/s at the slowest)", fps, p.ride.turns - inside, slowest);

    // Round the 24-sided tower
    CHECK(p.catch_wall(3, 0.0f, 1.9f), "%.0f fps: attaches to the tower", fps);
    p.in.move_forward = p.in.move_right = 0.0f;
    const int sides = p.ride.turns;
    p.until(12.0f, [&] { return !p.ride.riding() || p.ride.turns - sides >= 26; });
    CHECK(p.ride.riding() && p.ride.turns - sides >= 26, "%.0f fps: once round the tower (%d sides)", fps, p.ride.turns - sides);
}

void test_chain(SandboxApp& app, float fps) {
    Player p{app, fps};
    CHECK(p.catch_wall(4), "%.0f fps: attaches to the first of the facing walls", fps);
    bool floor = false;
    for (int wall = 1; wall < 4; ++wall) {
        p.in.move_right = 0.0f;
        const float end = 3.0f + 14.0f * static_cast<float>(wall) - 1.0f; // Shortly before the next wall starts
        p.until(3.0f, [&] { return p.ride.feet.y > end || !p.ride.riding(); });
        const int caught = p.ride.attaches;
        p.let_go();
        p.in.move_right = wall % 2 ? -1.0f : 1.0f;
        p.hold_jump();
        p.until(2.0f, [&] { floor = floor || p.ride.on_floor; return p.ride.attaches > caught || floor; });
    }
    CHECK(p.ride.riding() && !floor && p.ride.chain == 3, "%.0f fps: four walls in a row without the floor (chain %d, y %.1f, %.1f m/s)",
          fps, p.ride.chain, p.ride.feet.y, p.ride.speed());
    CHECK(p.ride.top_speed > 9.0f && p.ride.top_speed < app.wallride.config.boost_limit + 0.1f,
          "%.0f fps: chaining builds speed up to the limit and no further (%.1f m/s)", fps, p.ride.top_speed);

    // Off the wall and onto the ledge
    CHECK(p.catch_wall(5), "%.0f fps: attaches opposite the ledge", fps);
    p.in.move_right = 0.0f;
    p.until(3.0f, [&] { return p.ride.feet.y > 10.0f; });
    p.let_go();
    p.in.move_right = -1.0f;
    p.until(2.0f, [&] { return p.ride.on_floor; });
    CHECK(p.ride.on_floor && std::fabs(p.ride.feet.z - 2.0f) < 0.1f, "%.0f fps: lands on the ledge (height %.2f)", fps, p.ride.feet.z);

    // Climb between the two close walls
    CHECK(p.catch_wall(6), "%.0f fps: attaches in the narrow gap", fps);
    float top = 0.0f;
    for (int i = 0; i < 4 && p.ride.riding(); ++i) {
        const int caught = p.ride.attaches;
        p.let_go();
        p.in.move_forward = 0.0f;
        p.in.move_right   = i % 2 ? 1.0f : -1.0f;
        p.hold_jump();
        p.until(1.5f, [&] { return p.ride.attaches > caught || p.ride.on_floor; });
        top = std::max(top, p.ride.feet.z);
    }
    CHECK(p.ride.riding() && top > 5.0f, "%.0f fps: climbs the gap (%.1f m)", fps, top);
}

void test_isolation(SandboxApp& app) {
    if (app.wallride.active) app.toggle_wall_ride_mode();
    app.teleport(TeleportId::ApexPlayground);
    const Vec3 home = app.player_char.feet_pos;
    const WRState idle = app.wallride.state;
    const Vec3 feet = app.wallride.feet;
    InputFrame in{};
    in.jump_held = true;
    in.move_forward = 1.0f;
    for (int i = 0; i < 60; ++i) app.step_frame(in, 1.0f / 60.0f);
    CHECK(std::memcmp(&idle, &app.wallride.state, sizeof idle) == 0 && near(feet, app.wallride.feet, 1e-6f), "does nothing outside its mode");

    app.teleport(TeleportId::ApexPlayground);
    const int shots = app.aim_stats.shots_fired;
    const auto preset = app.qm_preset;
    app.toggle_wall_ride_mode();
    CHECK(app.wallride.active && near(app.player_char.feet_pos, wall_ride_station(app.wallride.station).spawn, 0.2f), "starts at the section");
    in.fire_held = true;
    for (int i = 0; i < 60; ++i) app.step_frame(in, 1.0f / 60.0f);
    app.ui_open = true;
    app.step_frame(in, 1.0f / 60.0f);
    const Vec3 paused = app.wallride.feet;
    for (int i = 0; i < 20; ++i) app.step_frame(in, 1.0f / 60.0f);
    CHECK(near(paused, app.wallride.feet, 0.001f), "an open menu pauses the ride");
    app.ui_open = false;
    app.reset_player();
    CHECK(near(app.wallride.feet, wall_ride_station(app.wallride.station).spawn, 0.2f), "restart returns to the section");
    app.toggle_wall_ride_mode();
    CHECK(!app.wallride.active && near(app.player_char.feet_pos, home, 0.3f) && app.aim_stats.shots_fired == shots && app.qm_preset == preset,
          "leaving puts the player back, with no shot fired and the movement preset untouched");

    app.toggle_wall_ride_mode();
    app.toggle_rope_mode();
    CHECK(app.rope.active && !app.wallride.active, "Rope Swing replaces Wall Ride");
    app.toggle_wall_ride_mode();
    CHECK(app.wallride.active && !app.rope.active, "Wall Ride replaces Rope Swing");
    app.toggle_gear_mode();
    CHECK(app.gear.active && !app.wallride.active, "Maneuver Gear replaces Wall Ride");
    app.toggle_wall_ride_mode();
    CHECK(app.wallride.active && !app.gear.active, "Wall Ride replaces Maneuver Gear");
    app.toggle_pogo_mode();
    CHECK(app.pogo.active && !app.wallride.active, "Pogo replaces Wall Ride");
    app.toggle_wall_ride_mode();
    CHECK(app.wallride.active && !app.pogo.active, "Wall Ride replaces Pogo");
    app.toggle_web_mode();
    CHECK(app.web.active && !app.wallride.active, "Web Swing replaces Wall Ride");
    app.toggle_wall_ride_mode();
    CHECK(app.wallride.active && !app.web.active, "Wall Ride replaces Web Swing");
    app.enter_parkour();
    CHECK(app.parkour.active && !app.wallride.active, "Parkour replaces Wall Ride");
    app.toggle_wall_ride_mode();
    CHECK(app.wallride.active && !app.parkour.active, "Wall Ride replaces Parkour");
    app.teleport(TeleportId::HubSpawn);
    CHECK(!app.wallride.active, "a teleport leaves the mode");
}

void test_settings(SandboxApp& app) {
    int n = 0;
    const WRSetting* all = wr_settings(&n);
    app.wallride.reset_settings();
    WRConfig& c = app.wallride.config;
    WallRideHost& host = app.wallride.host;
    for (int i = 0; i < n; ++i) wr_setting_set(&c, &all[i], all[i].toggle ? 0.0f : all[i].min_value + 0.25f * (all[i].max_value - all[i].min_value));
    for (const auto& row : wall_ride_host_settings()) host.*row.value = 0.5f * (row.min_value + row.max_value);
    const WRConfig want = c;
    const WallRideHost want_host = host;
    app.settings_path = "wall_ride_mode_test_settings.ini";
    CHECK(app.save_settings(), "settings save");
    app.wallride.reset_settings();
    CHECK(app.load_settings(false), "settings load");
    bool same = true;
    for (int i = 0; i < n; ++i) same = same && std::fabs(wr_setting_get(&want, &all[i]) - wr_setting_get(&c, &all[i])) < 0.01f;
    for (const auto& row : wall_ride_host_settings()) same = same && std::fabs(want_host.*row.value - host.*row.value) < 0.01f;
    CHECK(same, "all %d settings survive a restart", n + static_cast<int>(wall_ride_host_settings().size()));
    std::remove("wall_ride_mode_test_settings.ini");
}

void test_touch(SandboxApp& app) {
    int bad = 0;
    float smallest = 1e9f;
    const float screens[][2] = {{844, 390}, {390, 844}, {667, 375}, {1024, 768}};
    for (const auto& wh : screens) for (int left = 0; left < 2; ++left) {
        TouchInputAdapter t;
        t.set_viewport(wh[0], wh[1]);
        t.set_left_handed(left != 0);
        t.set_wall_ride_mode(true);
        tc_draw_list_t list{};
        t.build_draw_list(&list);
        for (int i = 0; i < list.count; ++i) {
            const tc_draw_item_t& a = list.items[i];
            if (a.kind != TC_DRAW_BUTTON) continue;
            smallest = std::min(smallest, 2.0f * std::min(a.prx, a.pry));
            if (a.px - a.prx < -0.5f || a.px + a.prx > wh[0] + 0.5f || a.py - a.pry < -0.5f || a.py + a.pry > wh[1] + 0.5f) ++bad;
        }
        float x = 0, y = 0;
        for (TouchControlSlot s : {TouchControlSlot::WallJump, TouchControlSlot::WallDrop, TouchControlSlot::WallHop}) if (!t.slot_screen_center(s, x, y)) ++bad;
    }
    CHECK(bad == 0 && smallest >= 47.9f, "touch: Jump, Drop and Hop fit every screen (smallest %.0f dp)", smallest);

    const bool was = app.touch_controls_enabled;
    app.touch_controls_enabled = true;
    app.touch.set_viewport(844, 390);
    app.wall_ride_go_to(0);
    app.ui_open = false;
    app.touch.set_safe_area(0, 0, 0, 0);
    const InputFrame none{};
    const auto run = [&](int n) { for (int i = 0; i < n; ++i) app.step_frame(none, 1.0f / 60.0f); };
    run(2);
    float x = 0, y = 0;
    app.touch.on_finger_down(1, 0.15f, 0.7f);
    app.touch.on_finger_motion(1, 0.19f, 0.4f);
    run(55);
    CHECK(app.touch.slot_screen_center(TouchControlSlot::WallJump, x, y) && app.touch.on_finger_down(2, x, y), "touch: Jump takes the finger");
    for (int i = 0; i < 60 && !app.wallride.riding(); ++i) run(1);
    CHECK(app.wallride.riding(), "touch: stick and a held Jump ride the wall");
    const int jumps = app.wallride.jumps;
    app.touch.on_finger_up(2);
    run(2);
    CHECK(!app.wallride.riding() && app.wallride.jumps == jumps + 1, "touch: lifting Jump jumps off");
    app.touch.clear_all();
    app.touch_controls_enabled = was;
}

} // namespace

int main() {
    std::printf("=== Wall Ride mode ===\n");
    SandboxApp app;
    if (!app.init_headless()) {
        std::fprintf(stderr, "headless init failed\n");
        return 1;
    }
    for (float fps : {30.0f, 60.0f, 144.0f}) {
        test_long_wall(app, fps);
        test_corners(app, fps);
        test_chain(app, fps);
    }
    test_touch(app);
    test_isolation(app);
    test_settings(app);
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
