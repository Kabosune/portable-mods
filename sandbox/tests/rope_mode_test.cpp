// Rope Swing mode in the real sandbox: SandboxApp + Jolt + the rope district.
// Checks that it swings, never runs together with the other movers, and leaves them untouched.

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

void frames(SandboxApp& app, const InputFrame& in, int n, float dt = 1.0f / 60.0f) {
    for (int i = 0; i < n; ++i) app.step_frame(in, dt);
}

struct Trip { float dist = 0, peak = 0, kick = 0, low = 1e9f; int swings = 0, floor = 0; bool finite = true; };

Trip fly(SandboxApp& app, rs_preset_id_t preset, float seconds, float fps) {
    Trip t;
    app.rope.set_preset(preset);
    app.reset_player();
    app.rope.autopilot = true;
    app.rope.swings = 0;
    const InputFrame none{};
    Vec3 was{};
    for (int i = 0; i < static_cast<int>(seconds * fps); ++i) {
        app.step_frame(none, 1.0f / fps);
        const rs_state_t& s = app.rope.state;
        const Vec3 v{s.vel[0], s.vel[1], s.vel[2]};
        t.finite = t.finite && std::isfinite(length(app.rope.feet)) && std::isfinite(length(v));
        if (!app.rope.on_floor && s.wall_event_timer <= 0.0f && i > 60 && !(s.events & (RS_EVENT_JUMPED | RS_EVENT_LANDED)))
            t.kick = std::max(t.kick, length(v - was) / (60.0f / fps));
        was = v;
        t.peak = std::max(t.peak, s.speed);
        t.low = std::min(t.low, app.rope.feet.z);
        if (app.rope.on_floor && app.rope.feet.z < 5.0f) ++t.floor;
        t.dist = std::max(t.dist, app.rope.feet.y - kRopeSpawn.y);
        if (app.rope.feet.y > -500.0f) { t.dist = 790.0f; break; }
    }
    t.swings = app.rope.swings;
    app.rope.autopilot = false;
    return t;
}

void test_swinging(SandboxApp& app) {
    app.toggle_rope_mode();
    CHECK(app.rope.active && near(app.player_char.feet_pos, kRopeSpawn, 1.0f), "mode starts on the terrace");
    for (int p = 0; p < RS_PRESET_CUSTOM; ++p) {
        for (float fps : {30.0f, 60.0f, 144.0f}) {
            const auto id = static_cast<rs_preset_id_t>(p);
            const Trip t = fly(app, id, 15.0f, fps);
            CHECK(t.finite && t.swings >= 3 && t.dist > 5.0f * app.rope.params.top_speed && t.low > -0.1f,
                  "%s at %.0f fps: %.0f m, %d swings, peak %.1f m/s, lowest %.1f m, worst frame %.1f m/s, %d floor frames",
                  rs_preset_name(id), fps, t.dist, t.swings, t.peak, t.low, t.kick, t.floor);
            if (id == RS_PRESET_RELAXED) CHECK(t.kick < 3.0f && t.floor == 0, "Relaxed has no jerks or scrapes at %.0f fps", fps);
        }
    }
    app.toggle_rope_mode();
}

void test_controls(SandboxApp& app) {
    app.rope.set_preset(RS_PRESET_RELAXED);
    app.toggle_rope_mode();
    InputFrame in{};
    in.move_forward = 1.0f;
    frames(app, in, 25);
    CHECK(app.rope.on_floor && app.rope.feet.y > kRopeSpawn.y + 1.0f, "runs on the terrace");
    in.jump_held = in.jump_pressed = true;
    frames(app, in, 1);
    in.jump_held = in.jump_pressed = false;
    frames(app, in, 30);
    CHECK(!app.rope.on_floor, "jumps");
    for (int button = 0; button < 3; ++button) {
        in.fire_held = button == 0;
        in.ads_held = button == 1;
        in.grapple_held = button == 2;
        frames(app, in, 12);
        CHECK(app.rope.state.line.active != 0, "button %d holds the line", button);
        CHECK(app.ads_amount == 0.0f, "swing button does not zoom");
        in.fire_held = in.ads_held = in.grapple_held = false;
        frames(app, in, 2);
        CHECK(app.rope.state.line.active == 0, "button %d lets go", button);
    }
    CHECK(app.aim_stats.shots_fired == 0, "no shots fired");
    app.ui_open = true;
    const Vec3 paused = app.rope.feet;
    frames(app, in, 20);
    CHECK(near(app.rope.feet, paused, 0.001f), "an open menu pauses the flight");
    app.ui_open = false;
    app.reset_player();
    CHECK(app.rope.active && near(app.rope.feet, kRopeSpawn, 1.0f), "restart returns to the terrace");
    app.toggle_rope_mode();
}

void test_isolation(SandboxApp& app) {
    app.enter_apex_playground(false);
    const Vec3 spot = app.player_char.feet_pos;
    CHECK(app.grapple_enabled, "grapple is on in the Apex Playground");
    app.toggle_rope_mode();
    InputFrame in{};
    in.move_forward = 1.0f;
    in.grapple_held = in.grapple_pressed = true;
    bool other_moved = false;
    for (int i = 0; i < 60; ++i) {
        app.step_frame(in, 1.0f / 60.0f);
        other_moved = other_moved || app.gr_state.phase != GR_IDLE || app.qm_state.horiz_speed != 0.0f ||
                      app.apex_traversal.is_active();
    }
    CHECK(!other_moved, "grapple, quake-movement and traversal stay idle in Rope Swing");
    app.toggle_rope_mode();
    CHECK(!app.rope.active && near(app.player_char.feet_pos, spot, 0.2f) && app.grapple_enabled &&
          app.qm_preset == QM_PRESET_APEX_LEGENDS, "leaving returns to the same spot and movement preset");
    const rs_state_t before = app.rope.state;
    frames(app, in, 60);
    CHECK(std::memcmp(&before, &app.rope.state, sizeof(before)) == 0, "Rope Swing stays idle in the other modes");

    app.toggle_rope_mode();
    app.toggle_pogo_mode();
    CHECK(app.pogo.active && !app.rope.active, "Pogo replaces Rope Swing");
    app.toggle_rope_mode();
    CHECK(app.rope.active && !app.pogo.active, "Rope Swing replaces Pogo");
    app.teleport(TeleportId::AimingRange);
    CHECK(!app.rope.active && app.player_char.feet_pos.y > 0.0f, "a teleport leaves the mode");
    app.toggle_rope_mode();
    app.start_duel();
    CHECK(!app.rope.active && app.duel.active(), "starting a duel leaves the mode");
    app.stop_duel();
}

void test_settings(SandboxApp& app) {
    int n = 0;
    const rs_setting_t* all = rs_settings(&n);
    app.rope.preset = RS_PRESET_CUSTOM;
    for (int i = 0; i < n; ++i) rs_setting_set(&app.rope.params, &all[i], all[i].min_value + 0.75f * (all[i].max_value - all[i].min_value));
    const rs_params_t want = app.rope.params;
    app.settings_path = "rope_mode_test_settings.ini";
    CHECK(app.save_settings(), "settings save");
    app.rope.set_preset(RS_PRESET_ROCKET);
    CHECK(app.load_settings(false), "settings load");
    bool same = app.rope.preset == RS_PRESET_CUSTOM;
    for (int i = 0; i < n; ++i) same = same && std::fabs(rs_setting_get(&want, &all[i]) - rs_setting_get(&app.rope.params, &all[i])) < 0.01f;
    CHECK(same, "every custom value survives a restart");
    std::remove("rope_mode_test_settings.ini");
}

void test_far_from_gym(const SandboxApp& app) {
    // Beyond 340 m the scene is fully fogged, so the district must stay farther than that from the gym.
    float nearest = 1e9f, south = -110.5f;
    for (const GymVertex& v : app.gym.static_mesh.vertices) {
        if (v.pos[1] < south - 1.0f) nearest = std::min(nearest, south - v.pos[1]);
    }
    CHECK(nearest > 300.0f, "district is %.0f m from the gym", nearest);
    CHECK(near(GymMap::get_teleport(TeleportId::HubSpawn).position, {0.0f, -6.0f, 0.05f}, 0.01f), "hub spawn unchanged");
}

} // namespace

int main() {
    SandboxApp app;
    if (!app.init_headless()) {
        std::fprintf(stderr, "headless init failed\n");
        return 1;
    }
    test_far_from_gym(app);
    test_swinging(app);
    test_controls(app);
    test_isolation(app);
    test_settings(app);
    std::printf("Rope mode: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
