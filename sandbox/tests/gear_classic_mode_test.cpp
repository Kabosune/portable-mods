// Maneuver Gear Classic in the real sandbox: SandboxApp + Jolt + the practice town. It has to play as it always did.
// Checks that it flies, never runs together with the other movers, and leaves them untouched.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "practice_town.h"
#include "course_run.h"
#include "sandbox_app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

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

bool hooked(const SandboxApp& app, int side) { return app.gear.state.hook[side].phase == MG_HOOK_ATTACHED; }

struct Trip { float average = 0, peak = 0, slow = 0, low = 1e9f; int inside = 0, falls = 0; bool finite = true; };

Trip fly(SandboxApp& app, mg_preset_id_t preset, float seconds, float fps) {
    static pt_box_t box[PT_MAX_BOXES];
    static const int boxes = pt_build(box);
    Trip t;
    app.gear.set_preset(preset);
    app.reset_player();
    app.gear.autopilot = true;
    app.gear.caught = 0;
    const InputFrame none{};
    const int n = static_cast<int>(seconds * fps);
    for (int i = 0; i < n; ++i) {
        const float before = app.gear.feet.z;
        app.step_frame(none, 1.0f / fps);
        const mg_state_t& s = app.gear.state;
        t.finite = t.finite && std::isfinite(length(app.gear.feet)) && std::isfinite(s.speed);
        t.average += s.speed / static_cast<float>(n);
        t.peak = std::max(t.peak, s.speed);
        if (i > fps && s.speed < 12.0f) t.slow += 1.0f / static_cast<float>(n);
        t.low = std::min(t.low, app.gear.feet.z);
        if (before < -20.0f && app.gear.feet.z > 20.0f) ++t.falls;
        const Vec3 p = app.gear.feet + Vec3{0.0f, 0.0f, MG_BODY_HEIGHT} - kGearTown;
        for (int k = 0; k < boxes; ++k) {
            const pt_box_t& b = box[k];
            t.inside += std::fabs(p.x - b.center[0]) < b.half[0] - 0.05f && std::fabs(p.y - b.center[1]) < b.half[1] - 0.05f &&
                        std::fabs(p.z - b.center[2]) < b.half[2] - 0.05f;
        }
    }
    app.gear.autopilot = false;
    return t;
}

void test_flying(SandboxApp& app) {
    app.toggle_gear_mode(true);
    CHECK(app.gear.active && near(app.player_char.feet_pos, kGearSpawn, 1.0f), "mode starts on the roof");
    for (int p = 0; p < MG_PRESET_COUNT; ++p) {
        if (p == MG_PRESET_CUSTOM) continue;
        for (float fps : {30.0f, 60.0f, 144.0f}) {
            const auto id = static_cast<mg_preset_id_t>(p);
            const Trip t = fly(app, id, 25.0f, fps);
            // Nimble hooks only what is near and aimed at, and this pilot looks down the middle of the street: it runs
            const bool flies = id == MG_PRESET_NIMBLE || app.gear.caught > 10;
            CHECK(t.finite && t.inside == 0 && t.falls == 0 && t.low > -0.2f && flies &&
                      t.average > 0.55f * app.gear.params.top_speed && t.slow < (id == MG_PRESET_HEAVY ? 0.20f : 0.12f),
                  "%s at %.0f fps: average %.1f, peak %.1f m/s, slow %.0f%%, %d hooks, lowest %.1f m, %d frames inside walls",
                  mg_preset_name(id), fps, t.average, t.peak, 100.0f * t.slow, app.gear.caught, t.low, t.inside);
        }
    }
    app.toggle_gear_mode(true);
}

void test_controls(SandboxApp& app) {
    app.gear.set_preset(MG_PRESET_FLOW);
    app.toggle_gear_mode(true);
    InputFrame in{};
    in.move_forward = 1.0f;
    frames(app, in, 25);
    CHECK(app.gear.on_floor && app.gear.feet.y > kGearSpawn.y + 1.0f, "runs on the roof");
    CHECK(app.gear.state.hook[0].aim_valid && app.gear.state.hook[1].aim_valid, "both markers show from the start");
    in.jump_held = in.jump_pressed = true;
    frames(app, in, 1);
    in.jump_held = in.jump_pressed = false;
    frames(app, in, 6);
    CHECK(!app.gear.on_floor, "jumps");

    app.reset_player();
    InputFrame none{};
    in = none;
    in.fire_held = true;
    frames(app, in, 20);
    CHECK(hooked(app, 0) && !hooked(app, 1), "left mouse is the left hook");
    in.ads_held = true;
    frames(app, in, 20);
    CHECK(hooked(app, 0) && hooked(app, 1) && app.ads_amount == 0.0f, "right mouse adds the right hook and does not zoom");
    const float before = app.gear.state.speed;
    in.jump_held = in.jump_pressed = true;
    frames(app, in, 1);
    in.jump_pressed = false;
    frames(app, in, 50);
    CHECK(app.gear.state.speed > before + 20.0f, "holding jump reels both in (%.0f m/s)", app.gear.state.speed);
    in.fire_held = false;
    in.jump_held = false;
    frames(app, in, 1);
    CHECK(app.gear.state.hook[0].phase == MG_HOOK_READY && app.gear.state.hook[1].phase != MG_HOOK_READY, "one lets go alone");
    in.ads_held = false;
    frames(app, in, 2);
    CHECK(app.gear.state.hook[1].phase == MG_HOOK_READY && app.gear.state.speed > 15.0f, "letting go keeps the speed (%.0f m/s)", app.gear.state.speed);

    // Controller: triggers are the hooks on their own side, bumpers reel and gas
    app.reset_player();
    in = none;
    in.left_trigger = 1.0f;
    in.ads_held = true; // What the sandbox makes of LT
    frames(app, in, 20);
    CHECK(hooked(app, 0) && !hooked(app, 1), "LT is the left hook");
    in = none;
    in.right_trigger = 1.0f;
    in.fire_held = true;
    frames(app, in, 20);
    CHECK(!hooked(app, 0) && hooked(app, 1), "RT is the right hook");
    in.gp_rb = true;
    frames(app, in, 30);
    CHECK(app.gear.state.speed > 15.0f, "RB reels (%.0f m/s)", app.gear.state.speed);
    app.reset_player();
    in = none;
    in.gp_lb = true;
    frames(app, in, 45);
    CHECK(app.gear.state.gas < app.gear.params.gas_tank - 0.5f && app.gear.state.speed > 20.0f, "LB burns gas (%.0f m/s, %.1f s left)",
          app.gear.state.speed, app.gear.state.gas);
    // One button for both, mixed with a single hook
    app.reset_player();
    in = none;
    in.gp_north = true;
    frames(app, in, 20);
    CHECK(hooked(app, 0) && hooked(app, 1), "Y fires both hooks");
    in.left_trigger = 1.0f;
    in.ads_held = true;
    frames(app, in, 5);
    in.gp_north = false;
    frames(app, in, 2);
    CHECK(app.gear.state.hook[0].phase != MG_HOOK_READY && app.gear.state.hook[1].phase == MG_HOOK_READY, "letting go of Y keeps the hook LT holds");
    frames(app, none, 2);
    CHECK(app.gear.state.hook[0].phase == MG_HOOK_READY, "and nothing stays stuck");
    CHECK(app.aim_stats.shots_fired == 0, "no shots fired");

    app.ui_open = true;
    const Vec3 paused = app.gear.feet;
    frames(app, in, 20);
    CHECK(near(app.gear.feet, paused, 0.001f), "an open menu pauses the flight");
    app.ui_open = false;
    app.reset_player();
    CHECK(app.gear.active && near(app.gear.feet, kGearSpawn, 1.0f), "restart returns to the roof");

    // Little aim help: the hook lands under the crosshair
    app.gear.params.aim_assist = 0.0f;
    app.gear.preset = MG_PRESET_CUSTOM;
    app.cam_yaw_rad = 0.3f;
    app.cam_pitch_rad = 0.15f;
    frames(app, none, 12);
    {
        const mg_hook_t& h = app.gear.state.hook[0];
        const CameraBasis b = camera_basis_from_yaw_pitch(app.cam_yaw_rad, app.cam_pitch_rad);
        Vec3 eye{};
        float fovy = 0.0f;
        app.gear.camera(b.forward, 90.0f, eye, fovy);
        const float off = std::acos(std::clamp(dot(normalize(Vec3{h.solo_point[0], h.solo_point[1], h.solo_point[2]} - eye), b.forward), -1.0f, 1.0f)) * kRadToDeg;
        CHECK(h.solo_valid && off < 5.0f, "without aim help the hook lands where the crosshair points (%.1f deg off)", off);
    }
    app.gear.set_preset(MG_PRESET_FLOW);
    app.toggle_gear_mode(true);
}

// Automatic hooks: stick, jump and gas only
// One press is one cable: held until both cables have ended by themselves, on every kind of input.
void test_one_press(SandboxApp& app) {
    const InputFrame none{};
    app.touch_controls_enabled = false;
    if (!app.gear.active) app.toggle_gear_mode(true);
    app.gear.set_preset(MG_PRESET_FLOW);
    CHECK(!app.gear.params.rehook && app.gear.hook_steer == 0.0f, "re-hook while held and hook steering are off by default");
    app.gear.hooks_let_go = true;
    struct Input { const char* name; InputFrame in; };
    Input inputs[4] = {{"mouse", {}}, {"triggers", {}}, {"Y", {}}, {"mouse and Y", {}}};
    inputs[0].in.fire_held = inputs[0].in.ads_held = true;
    inputs[1].in.left_trigger = inputs[1].in.right_trigger = 1.0f;
    inputs[1].in.fire_held = inputs[1].in.ads_held = true;
    inputs[2].in.gp_north = true;
    inputs[3].in.gp_north = inputs[3].in.fire_held = true;
    int fired[2] = {}, ended[2] = {};
    auto fly_on = [&](const InputFrame& in, int n) {
        for (int i = 0; i < n; ++i) {
            frames(app, in, 1);
            for (int k = 0; k < 2; ++k) {
                fired[k] += (app.gear.hook_events[k] & MG_HOOK_FIRED) != 0;
                ended[k] += (app.gear.hook_events[k] & MG_HOOK_RELEASED) != 0;
            }
        }
    };
    for (Input& input : inputs) for (int rehook = 0; rehook < 2; ++rehook) {
        app.gear.params.rehook = rehook;
        app.cam_yaw_rad = app.cam_pitch_rad = 0.0f;
        frames(app, none, 2);
        app.reset_player();
        fired[0] = fired[1] = ended[0] = ended[1] = 0;
        InputFrame in = input.in;
        in.gp_rb = true;
        fly_on(in, 200);
        if (rehook) {
            CHECK(fired[0] + fired[1] > 4, "%s with the setting on: a held button hooks again (%d, %d)", input.name, fired[0], fired[1]);
            continue;
        }
        CHECK(fired[0] == 1 && fired[1] == 1 && ended[0] == 1 && ended[1] == 1, "%s: held on, both cables end and stay in (fired %d, %d, ended %d, %d)", input.name, fired[0], fired[1],
              ended[0], ended[1]);
        app.gear.respawn(app.physics); // As after falling out of town
        fly_on(in, 30);
        CHECK(fired[0] == 1 && fired[1] == 1, "%s: nor does a restart fire them", input.name);
        fly_on(none, 2);
        fly_on(in, 20);
        CHECK(fired[0] == 2 && fired[1] == 2, "%s: the next press does", input.name);
    }
    app.gear.set_preset(MG_PRESET_FLOW);
    frames(app, none, 2);
    app.reset_player();
    fired[0] = fired[1] = 0;
    for (int i = 0; i < 40; ++i) { // A finger resting where the trigger counts as pressed
        InputFrame in{};
        in.left_trigger = i & 1 ? 0.36f : 0.33f;
        in.ads_held = in.left_trigger > 0.35f;
        fly_on(in, 1);
    }
    CHECK(fired[0] == 1 && fired[1] == 0, "a trembling trigger is one press (%d, %d)", fired[0], fired[1]);
    app.gear.hooks_let_go = false;
    for (const Input& input : inputs) { // By default a cable is over when the button is up, and not before
        frames(app, none, 2);
        app.reset_player();
        fired[0] = fired[1] = ended[0] = ended[1] = 0;
        InputFrame in = input.in;
        in.gp_rb = true;
        app.cam_yaw_rad = app.cam_pitch_rad = 0.0f;
        fly_on(in, 300);
        CHECK(fired[0] == 1 && fired[1] == 1 && !ended[0] && !ended[1], "%s: held on, both cables hold (fired %d, %d, ended %d, %d)", input.name, fired[0], fired[1], ended[0], ended[1]);
        fly_on(none, 2);
        CHECK(ended[0] == 1 && ended[1] == 1, "%s: and end with the button", input.name);
    }
    // Automatic hooks switched off in flight, with everything held
    InputFrame in{};
    in.move_forward = 1.0f;
    in.fire_held = in.ads_held = in.gp_north = true;
    frames(app, none, 2);
    app.reset_player();
    app.gear.toggle_auto();
    frames(app, in, 20);
    in.jump_held = in.jump_pressed = true;
    frames(app, in, 1);
    in.jump_held = in.jump_pressed = false;
    frames(app, in, 90);
    const int before = app.gear.caught;
    app.gear.toggle_auto();
    fired[0] = fired[1] = 0;
    fly_on(in, 90);
    CHECK(before > 0 && !fired[0] && !fired[1], "automatic hooks switched off leave nothing that fires (%d, %d)", fired[0], fired[1]);
    app.toggle_gear_mode(true);
}

void test_auto(SandboxApp& app) {
    const InputFrame none{};
    if (!app.gear.active) app.toggle_gear_mode(true);
    CHECK(!app.gear.auto_hooks, "automatic hooks are off by default");
    app.gear.toggle_auto();
    for (int p = 0; p < MG_PRESET_COUNT; ++p) {
        if (p == MG_PRESET_CUSTOM) continue;
        app.gear.set_preset(static_cast<mg_preset_id_t>(p));
        app.reset_player();
        app.gear.caught = 0;
        InputFrame in{};
        in.fire_held = in.ads_held = in.gp_north = true; // The hook buttons do nothing now
        frames(app, in, 60);
        CHECK(app.gear.caught == 0 && app.gear.on_floor, "%s automatic: standing still stays still", mg_preset_name(app.gear.preset));
        in = none;
        in.move_forward = 1.0f;
        frames(app, in, 20);
        in.jump_held = in.jump_pressed = true;
        frames(app, in, 1);
        in.jump_held = in.jump_pressed = false;
        float sum = 0.0f;
        for (int i = 0; i < 480; ++i) {
            frames(app, in, 1);
            sum += app.gear.state.speed / 480.0f;
        }
        CHECK(app.gear.caught > 3 && sum > 0.5f * app.gear.params.top_speed, "%s automatic: a jump starts the flight (%.0f m/s, %d hooks)", mg_preset_name(app.gear.preset),
              sum, app.gear.caught);
        frames(app, none, 30);
        const int caught = app.gear.caught;
        frames(app, none, 60);
        CHECK(app.gear.caught == caught && !app.gear.state.hook[0].wants && !app.gear.state.hook[1].wants, "%s automatic: no direction, no hooks", mg_preset_name(app.gear.preset));
    }
    // The course again, flown by the test pilot with only stick, jump and gas
    for (float pitch : {-0.6f, 0.0f, 0.6f}) {
        static const float course[8][2] = {{0, 200}, {-90, 270}, {-196, 180}, {-196, -160}, {-90, -270}, {90, -270}, {190, -120}, {60, 0}};
        static float height[2];
        app.gear.set_preset(MG_PRESET_FLOW);
        app.reset_player();
        int goal = 0;
        float z = 0.0f, speed = 0.0f, slow = 0.0f;
        for (int i = 0; i < 2400; ++i) {
            const float dx = kGearTown.x + course[goal][0] - app.gear.feet.x, dy = kGearTown.y + course[goal][1] - app.gear.feet.y;
            if (std::hypot(dx, dy) < 45.0f) goal = (goal + 1) % 8;
            app.cam_yaw_rad += std::remainder(std::atan2(-dx, dy) - app.cam_yaw_rad, 2.0f * kPi) * 0.07f;
            app.cam_pitch_rad = pitch;
            InputFrame in{};
            in.move_forward = 1.0f;
            in.jump_held = in.jump_pressed = app.gear.on_floor && app.gear.state.phase == MG_GROUND;
            frames(app, in, 1);
            z += app.gear.feet.z / 2400.0f;
            speed += app.gear.state.speed / 2400.0f;
            slow += (i > 120 && app.gear.state.speed < 12.0f) / 2400.0f;
        }
        CHECK(speed > 35.0f && slow < 0.08f, "automatic course looking %+.0f degrees: %.0f m high, %.1f m/s, slow %.0f%%", pitch * kRadToDeg, z, speed, 100.0f * slow);
        if (pitch < 0.0f) height[0] = z;
        else if (pitch == 0.0f) height[1] = z;
        else CHECK(height[0] < height[1] - 5.0f && z > height[1] + 5.0f, "looking down, level and up fly at %.0f, %.0f and %.0f m", height[0], height[1], z);
    }
    app.cam_pitch_rad = 0.0f;
    app.gear.toggle_auto();
    app.toggle_gear_mode(true);
}

void test_isolation(SandboxApp& app) {
    app.teleport(TeleportId::HubSpawn);
    frames(app, InputFrame{}, 5);
    const Vec3 spot = app.player_char.feet_pos;
    app.toggle_gear_mode(true);
    const rs_state_t rope = app.rope.state;
    InputFrame in{};
    in.move_forward = 1.0f;
    in.fire_held = in.grapple_held = in.jump_held = true;
    frames(app, in, 60);
    CHECK(std::memcmp(&rope, &app.rope.state, sizeof(rope)) == 0 && !gr_is_attached(&app.gr_state), "Rope Swing and grapple stay idle");
    app.toggle_gear_mode(true);
    CHECK(!app.gear.active && near(app.player_char.feet_pos, spot, 0.2f), "leaving puts the player back");
    const mg_state_t before = app.gear.state;
    frames(app, in, 30);
    CHECK(std::memcmp(&before, &app.gear.state, sizeof(before)) == 0, "Maneuver Gear stays idle in the other modes");
    app.toggle_gear_mode(true);
    app.toggle_rope_mode();
    CHECK(app.rope.active && !app.gear.active && near(app.player_char.feet_pos, kRopeSpawn, 1.0f), "Rope Swing replaces it");
    app.toggle_gear_mode(true);
    CHECK(app.gear.active && !app.rope.active, "and the other way round");
    app.toggle_pogo_mode();
    CHECK(app.pogo.active && !app.gear.active, "Pogo replaces it");
    app.toggle_pogo_mode();
    app.toggle_gear_mode(true);
    app.teleport(TeleportId::HubSpawn);
    CHECK(!app.gear.active && near(app.player_char.feet_pos, {0.0f, -6.0f, 0.05f}, 0.3f), "a teleport leaves the mode");
}

// The body, the effects and the camera kicks only look at the flight.
void test_looks(SandboxApp& app) {
    Vec3 end[2];
    size_t most = 0, parts = 0;
    float off_hip = 0.0f, off_body = 0.0f;
    if (app.gear.active) app.toggle_gear_mode(true);
    app.gear.set_preset(MG_PRESET_FLOW);
    for (int with = 0; with < 2; ++with) {
        app.gear.style = with ? GA_STYLE_FULL : GA_STYLE_OFF;
        app.gear.fx.show_smoke = app.gear.fx.cable_marks = with != 0;
        app.gear.fx.camera_strength = app.gear.fx.wind_lines = static_cast<float>(with);
        app.toggle_gear_mode(true);
        app.gear.autopilot = true;
        for (int i = 0; i < 900; ++i) {
            frames(app, InputFrame{}, 1);
            if (!with) continue;
            std::vector<RenderBox> boxes;
            std::vector<OrientedBeam> beams;
            std::vector<RenderProp> props;
            MeshData mesh;
            app.gear.append_visuals(boxes, beams, props, mesh, app.cam_yaw_rad);
            most  = std::max(most, app.gear.fx.particle_count());
            parts = std::max(parts, boxes.size() + beams.size());
            const Vec3 body = app.gear.feet + Vec3{0.0f, 0.0f, 0.95f};
            for (int k = 0; k < 2; ++k) off_hip = std::max(off_hip, length(Vec3{app.gear.anim.hip[k][0], app.gear.anim.hip[k][1], app.gear.anim.hip[k][2]} - body));
            for (size_t v = 0; v < mesh.vertices.size(); v += 97) {
                const float* p = mesh.vertices[v].pos;
                off_body = std::max(off_body, length(Vec3{p[0], p[1], p[2]} - body));
            }
        }
        end[with] = app.gear.feet;
        app.gear.autopilot = false;
        app.toggle_gear_mode(true);
    }
    CHECK(length(end[0] - end[1]) == 0.0f, "animation and effects change nothing about the flight");
    CHECK(most > 5 && most <= 152 && parts < 300, "effects stay few (%d particles, %d shapes)", static_cast<int>(most), static_cast<int>(parts));
    CHECK(off_hip < 0.9f && off_body < 2.6f, "cables start at the hips and the body is where the player is (%.2f m, %.2f m)", off_hip, off_body);
    app.gear.fx.camera_strength = app.gear.fx.wind_lines = 0.5f;
}

// A cable: slack runs out over a moment, the load makes it hum, and both ends stay where they belong
void test_cable_strain() {
    struct Seen { float tight = 0, step = 0, quiver = 0, still = 0, ends = 0, mid = 0; int parts = 0; };
    const Vec3 hip[2] = {{0.0f, 0.0f, 1.0f}, {0.4f, 0.0f, 1.0f}};
    // `pull`: the tension while reeling; `spare`: how much longer the line is than the way
    auto play = [&](float fps, float spare, float pull, float life, auto&& reeling, float seconds) {
        Seen seen;
        GearFx fx;
        fx.cable_life  = life;
        fx.cable_marks = false;
        mg_state_t s;
        mg_state_init(&s);
        s.pos[2] = 0.05f;
        mg_hook_t& h = s.hook[0];
        h.phase = MG_HOOK_ATTACHED;
        h.anchor[1] = h.tip[1] = 24.0f;
        h.anchor[2] = h.tip[2] = 19.0f;
        const Vec3 tip{0.0f, 24.0f, 19.0f};
        h.length = length(tip - hip[0]) + spare;
        const float dt = 1.0f / fps;
        for (float t = 0; t < 1.5f; t += dt) fx.step(s, hip, hip[0], 50.0f, dt); // It hangs
        float was = fx.cable_sag(0), first = was;
        for (int i = 1; i <= static_cast<int>(seconds * fps + 0.5f); ++i) {
            const float t = static_cast<float>(i) * dt;
            h.reeling = reeling(t);
            h.tension = h.reeling ? pull : 0.0f;
            fx.step(s, hip, hip[0], 50.0f, dt);
            const float sag = fx.cable_sag(0);
            seen.step = std::max(seen.step, std::fabs(sag - was));
            if (seen.tight == 0.0f && sag < 0.05f * first) seen.tight = t;
            was = sag;
            seen.quiver = std::max(seen.quiver, fx.cable_quiver(0));
            seen.still  = fx.cable_quiver(0);
            std::vector<RenderBox> boxes;
            std::vector<OrientedBeam> beams;
            fx.draw(s, hip, boxes, beams);
            if (beams.empty()) { seen.ends = 9.0f; continue; }
            seen.ends  = std::max({seen.ends, length(beams.front().start - hip[0]), length(beams.back().end - tip)});
            seen.parts = std::max(seen.parts, static_cast<int>(beams.size()));
        }
        seen.mid = was;
        CHECK(fx.cable_sag(1) == 0.0f && fx.cable_strain(1) == 0.0f, "the other cable does nothing");
        return seen;
    };
    auto held = [](float) { return 1; };
    const Seen usual = play(240, 0.6f, 30, 1, held, 1), less = play(240, 0.05f, 30, 1, held, 1), hard = play(240, 0.6f, 90, 1, held, 1), light = play(240, 0.6f, 6, 1, held, 1), calm = play(240, 0.6f, 30, 0.4f, held, 1),
               off = play(240, 0.6f, 30, 0, held, 1);
    CHECK(usual.tight > 0.15f && usual.tight < 0.30f && less.tight > 0.08f && less.tight < usual.tight && hard.tight < usual.tight, "tight after %.2f s, with little slack %.2f s, pulled hard %.2f s", usual.tight, less.tight, hard.tight);
    CHECK(hard.quiver > usual.quiver && usual.quiver > light.quiver && hard.still > light.still && light.still > 0.0f && hard.quiver < 0.12f && hard.still < 0.02f, "the hum follows the load: %.3f, %.3f, %.3f m, then %.3f, %.3f, %.3f m",
          light.quiver, usual.quiver, hard.quiver, light.still, usual.still, hard.still);
    CHECK(calm.quiver < 0.5f * usual.quiver && off.quiver == 0.0f && off.parts == 1, "calmer in Calm, a plain line when off (%d part)", off.parts);
    for (const float fps : {20.0f, 30.0f, 60.0f, 144.0f}) {
        const Seen now = play(fps, 0.6f, 30, 1, held, 1);
        CHECK(std::fabs(now.tight - usual.tight) <= 1.0f / fps + 0.005f && std::fabs(now.still - usual.still) < 0.001f, "the same at %.0f fps: %.2f s, hum %.3f m", fps, now.tight, now.still);
        CHECK(now.ends < 0.001f && now.parts <= 12, "its ends stay at hip and hook (%.4f m off)", now.ends);
        if (fps >= 60.0f) CHECK(now.step < 0.35f * 60.0f / fps * 2.7f, "no jump between frames (%.2f m)", now.step);
    }
    // Six quick taps a second: once tight it stays so, and after the last one it comes back slowly
    float back = 0.0f;
    const Seen taps = play(60, 0.6f, 30, 1, [](float t) { return t < 0.3f || std::fmod(t, 0.16f) < 0.08f; }, 2);
    CHECK(taps.mid < 0.15f, "quick taps do not flicker (%.2f m of sag left)", taps.mid);
    const Seen loose = play(60, 0.6f, 30, 1, [](float t) { return t < 0.5f; }, 1.6f);
    back = loose.mid;
    CHECK(back > 1.5f, "without load it hangs again (%.2f m)", back);
}

// The marks on the cables: fixed to them, so they move only with cable that really runs in or out
struct Hanging { // A player on one or two cables, moved by hand
    GearFx fx;
    mg_state_t s;
    Vec3 hip[2]{};
    explicit Hanging(float far, int hooks = 1) {
        mg_state_init(&s);
        for (int k = 0; k < hooks; ++k) {
            s.hook[k].phase = MG_HOOK_ATTACHED;
            s.hook[k].anchor[0] = s.hook[k].tip[0] = k ? 40.0f : 0.0f;
            s.hook[k].anchor[2] = s.hook[k].tip[2] = 50.0f;
        }
        place({0.0f, -far, 50.0f});
        for (int k = 0; k < hooks; ++k) s.hook[k].length = distance(k);
    }
    Vec3 tip(int k) const { return {s.hook[k].tip[0], s.hook[k].tip[1], s.hook[k].tip[2]}; }
    void place(Vec3 body) {
        s.pos[0] = body.x, s.pos[1] = body.y, s.pos[2] = body.z - MG_BODY_HEIGHT;
        hip[0] = hip[1] = body;
    }
    float distance(int k) const { return length(tip(k) - hip[k]); }
    void step(float dt) { fx.step(s, hip, hip[0], 50.0f, dt); }
    // Middle of every whole mark, as the distance from its hook
    std::vector<float> marks(int k) {
        std::vector<RenderBox> boxes;
        std::vector<OrientedBeam> with, without;
        const mg_hook_t other = s.hook[!k];
        s.hook[!k].phase = MG_HOOK_READY;
        fx.draw(s, hip, boxes, with);
        fx.cable_marks = false;
        fx.draw(s, hip, boxes, without);
        fx.cable_marks = true;
        s.hook[!k] = other;
        std::vector<float> found;
        for (size_t i = without.size(); i < with.size(); ++i)
            if (length(with[i].start - hip[k]) > 0.01f) found.push_back(length((with[i].start + with[i].end) * 0.5f - tip(k)));
        return found;
    }
};

void test_cable_marks() {
    const float gap = 0.75f;
    auto off_place = [&](const std::vector<float>& marks) { // How far the worst one is from its place on the cable
        float worst = 0.0f;
        for (float m : marks) worst = std::max(worst, std::fabs(m - gap * std::round(m / gap)));
        return worst;
    };
    for (const float fps : {30.0f, 60.0f, 144.0f}) {
        const float dt = 1.0f / fps;
        Hanging in(30.0f);
        in.step(dt);
        const size_t before = in.marks(0).size();
        float off = off_place(in.marks(0)), feed = 0.0f;
        in.s.hook[0].reeling = 1;
        for (int i = 0; i < static_cast<int>(fps); ++i) { // 10 m/s for 1 s
            in.place(in.hip[0] + Vec3{0.0f, 10.0f * dt, 0.0f});
            in.s.hook[0].length = in.distance(0);
            in.step(dt);
            off  = std::max(off, off_place(in.marks(0)));
            feed = in.fx.cable_feed(0);
        }
        CHECK(before > 15 && in.marks(0).size() < before && off < 0.01f && std::fabs(feed - 10.0f) < 0.2f && std::fabs(in.fx.cable_out(0) - 20.0f) < 0.05f,
              "reeling, %.0f fps: %d marks, then %d; they keep their places on the cable (%.3f m off) and run in at %.1f m/s", fps, static_cast<int>(before), static_cast<int>(in.marks(0).size()), off, feed);
        in.s.hook[0].reeling = 0;
        const size_t few = in.marks(0).size();
        off = 0.0f;
        for (int i = 0; i < static_cast<int>(fps); ++i) { // Out again
            in.place(in.hip[0] - Vec3{0.0f, 10.0f * dt, 0.0f});
            in.s.hook[0].length = in.distance(0);
            in.step(dt);
            off  = std::max(off, off_place(in.marks(0)));
            feed = in.fx.cable_feed(0);
        }
        CHECK(in.marks(0).size() > few && off < 0.01f && std::fabs(feed + 10.0f) < 0.2f, "letting out: %d marks, then %d, at %.1f m/s", static_cast<int>(few), static_cast<int>(in.marks(0).size()), feed);

        Hanging swing(25.0f);
        swing.step(dt);
        const std::vector<float> still = swing.marks(0);
        float moved = 0.0f, most = 0.0f;
        for (int i = 0; i < static_cast<int>(2.0f * fps); ++i) { // Through a whole arc at up to 30 m/s
            const float a = 1.2f * std::sin(static_cast<float>(i) * dt);
            swing.place(swing.tip(0) + Vec3{25.0f * std::sin(a), 0.0f, -25.0f * std::cos(a)});
            if (i == 0) swing.fx.reset(), swing.step(dt);
            swing.s.hook[0].taut = 1;
            swing.step(dt);
            const std::vector<float> now = swing.marks(0);
            most = std::max(most, std::fabs(swing.fx.cable_feed(0)));
            for (size_t k = 0; k < std::min(now.size(), still.size()); ++k) moved = std::max(moved, std::fabs(now[k] - still[k]));
            if (now.size() != still.size()) moved = 9.0f;
        }
        CHECK(moved < 0.01f && most < 0.05f, "swinging at the same length: they stay (%.3f m, feed %.2f m/s)", moved, most);
    }
    { // Flying closer without the reel makes slack and runs nothing in; a tap of the reel then takes it in without a jump
        Hanging p(30.0f);
        const float dt = 1.0f / 60.0f;
        p.step(dt);
        for (int i = 0; i < 30; ++i) {
            p.place(p.hip[0] + Vec3{0.0f, 10.0f * dt, 0.0f});
            p.step(dt);
        }
        CHECK(std::fabs(p.fx.cable_out(0) - 30.0f) < 0.001f && std::fabs(p.fx.cable_feed(0)) < 0.01f, "slack is not reeling (%.2f m out)", p.fx.cable_out(0));
        float was = p.fx.cable_out(0), most = 0.0f, back = 0.0f;
        for (int i = 0; i < 40; ++i) { // Two pictures on, four off
            p.s.hook[0].reeling = i % 6 < 2;
            if (p.s.hook[0].reeling) p.s.hook[0].length = std::min(p.s.hook[0].length, p.distance(0));
            p.step(dt);
            most = std::max(most, was - p.fx.cable_out(0));
            back = std::max(back, p.fx.cable_out(0) - was);
            was = p.fx.cable_out(0);
        }
        CHECK(most < 1.4f && back < 0.001f && std::fabs(was - 25.0f) < 0.05f, "quick taps: 5 m of slack run in by at most %.2f m a picture and never back (%.3f m), %.2f m left", most, back, was);
    }
    { // Each side by itself, in its own colour
        Hanging p(30.0f, 2);
        p.step(1.0f / 60.0f);
        const std::vector<float> right = p.marks(1);
        p.s.hook[0].reeling = 1;
        for (int i = 0; i < 40; ++i) {
            p.s.hook[0].length -= 0.2f;
            p.step(1.0f / 60.0f);
        }
        CHECK(p.marks(1) == right && !right.empty() && p.fx.cable_feed(1) == 0.0f && p.fx.cable_feed(0) > 5.0f, "one reels, the other rests (%.1f and %.1f m/s)", p.fx.cable_feed(0), p.fx.cable_feed(1));
        std::vector<RenderBox> boxes;
        std::vector<OrientedBeam> beams;
        p.fx.draw(p.s, p.hip, boxes, beams);
        int colour[2] = {};
        for (const OrientedBeam& b : beams) for (int k = 0; k < 2; ++k) colour[k] += length(b.color - kGearHookColor[k]) < 0.05f;
        CHECK(colour[0] > 0 && colour[1] > 0, "in blue and orange (%d, %d)", colour[0], colour[1]);
        CHECK(beams.size() <= 24 + 2 * 41, "and few shapes (%d)", static_cast<int>(beams.size()));
    }
    for (const float speed : {20.0f, 45.0f, 84.0f}) for (const float fps : {30.0f, 60.0f}) { // Too fast to follow one by one: only those far enough apart stay
        Hanging p(95.0f);
        p.step(1.0f / fps);
        p.s.hook[0].reeling = 1;
        for (float t = 0.0f; t < 0.5f; t += 1.0f / fps) {
            p.place(p.hip[0] + Vec3{0.0f, speed / fps, 0.0f});
            p.s.hook[0].length = p.distance(0);
            p.step(1.0f / fps);
        }
        const std::vector<float> marks = p.marks(0);
        float apart = 99.0f;
        for (size_t i = 1; i < marks.size(); ++i) apart = std::min(apart, std::fabs(marks[i] - marks[i - 1]));
        CHECK(marks.size() >= 3 && speed / fps < 0.4f * apart, "%.0f m/s at %.0f fps: %.2f m a picture, marks %.2f m apart, no running backwards", speed, fps, speed / fps, apart);
    }
}

// In a real flight the marks follow the cable of the core
void test_marks_in_flight(SandboxApp& app) {
    if (app.gear.active) app.toggle_gear_mode(true);
    app.gear.set_preset(MG_PRESET_FLOW);
    app.toggle_gear_mode(true);
    app.gear.autopilot = true;
    float worst = 0.0f, was[2] = {}, sum[2] = {}, before[2] = {};
    int out[2] = {}, reeled = 0, back = 0;
    for (int i = 0; i < 1800; ++i) {
        frames(app, InputFrame{}, 1);
        for (int k = 0; k < 2; ++k) {
            const mg_hook_t& h = app.gear.state.hook[k];
            const float now = app.gear.fx.cable_out(k);
            out[k] = h.phase == MG_HOOK_ATTACHED && h.time > 1.0f / 30.0f ? out[k] + 1 : 0;
            if (out[k] > 1) {
                worst = std::max(worst, std::fabs(now - was[k]) - app.gear.state.speed / 60.0f);
                if (h.reeling && h.length < before[k] - 0.1f) {
                    ++reeled;
                    back += now > was[k] + 0.001f;
                }
                sum[k] = std::max(sum[k], out[k] > 30 ? std::fabs(now - h.length) : 0.0f);
            }
            was[k] = now;
            before[k] = h.length;
        }
    }
    CHECK(reeled > 200 && back == 0, "reeling in flight never runs a mark backwards (%d of %d)", back, reeled);
    CHECK(worst < 1.0f && std::max(sum[0], sum[1]) < 1.0f, "nor makes it jump (%.2f m), and they stay with the cable (%.2f m)", worst, std::max(sum[0], sum[1]));
    app.gear.autopilot = false;
    app.toggle_gear_mode(true);
}

// The two sliders reach the flight, by hand and with automatic hooks, each in its own case only
void test_air_control(SandboxApp& app) {
    GearMode& gear = app.gear;
    if (gear.active) app.toggle_gear_mode(true);
    gear.set_preset(MG_PRESET_FLOW);
    app.toggle_gear_mode(true);
    auto turned = [&](bool automatic, float air, float cable, int& hooked) { // Degrees while holding right for a moment: after a jump off the roof, or on a cable in full flight
        const InputFrame none{};
        frames(app, none, 2);
        gear.auto_hooks = automatic;
        app.reset_player();
        app.cam_yaw_rad = 0.0f;
        app.cam_pitch_rad = 0.2f;
        InputFrame in{};
        in.move_forward = 1.0f;
        in.jump_held = in.jump_pressed = true;
        frames(app, in, 1);
        in.jump_held = in.jump_pressed = false;
        const bool wants = hooked != 0;
        in.fire_held = in.ads_held = wants && !automatic;
        for (int i = 0; i < 60; ++i) {
            frames(app, in, 1);
            const bool on = gear.state.hook[0].phase == MG_HOOK_ATTACHED || gear.state.hook[1].phase == MG_HOOK_ATTACHED;
            in.gp_rb = on && !automatic;
            if (wants && on && gear.state.speed > (automatic ? 0.0f : 25.0f)) break;
            if (!wants && i > 10) break;
        }
        gear.air_control = air;
        gear.cable_control = cable;
        const float was = std::atan2(gear.state.vel[0], gear.state.vel[1]);
        in.move_right = 1.0f;
        hooked = 0;
        const int held = wants ? 12 : 4;
        for (int i = 0; i < held; ++i) {
            frames(app, in, 1);
            hooked += gear.state.hook[0].phase == MG_HOOK_ATTACHED || gear.state.hook[1].phase == MG_HOOK_ATTACHED;
        }
        gear.air_control = gear.cable_control = 1.0f;
        const float now = std::atan2(gear.state.vel[0], gear.state.vel[1]);
        gear.auto_hooks = false;
        return std::remainder(now - was, 2.0f * kPi) * kRadToDeg;
    };
    int h[4] = {0, 0, 0, 0};
    const float a = turned(false, 0, 1, h[0]), b = turned(false, 1, 1, h[1]), c = turned(false, 3, 1, h[2]), d = turned(false, 1, 3, h[3]);
    CHECK(h[0] + h[1] + h[2] + h[3] == 0 && std::fabs(a) < 0.5f && b > 4.0f && c > 1.4f * b && b == d, "free: %.1f, %.1f and %.1f degrees; the other slider changes nothing (%.1f)", a, b, c, d);
    for (const bool automatic : {false, true}) {
        int g[4] = {1, 1, 1, 1};
        const float e = turned(automatic, 1, 0, g[0]), f = turned(automatic, 1, 1, g[1]), m = turned(automatic, 1, 3, g[2]), o = turned(automatic, 3, 1, g[3]);
        CHECK(g[0] == 12 && g[1] == 12 && g[2] == 12 && std::fabs(e) < f && f > e + 1.0f && m > 1.3f * f && f == o, "hooked, %s: %.1f, %.1f and %.1f degrees; the other slider changes nothing (%.1f)", automatic ? "automatic" : "by hand", e, f, m, o);
    }
    app.toggle_gear_mode(true);
}

// The markers: two places, the left one on the left, sliding instead of jumping
// Cable bounce in the real flight: the drawn cable reaches from hip to hook, and its length and marks stay calm
void test_bounce(SandboxApp& app) {
    GearMode& gear = app.gear;
    if (gear.active) app.toggle_gear_mode(true);
    gear.set_preset(MG_PRESET_FLOW);
    app.toggle_gear_mode(true);
    float most[3] = {}, jump = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const InputFrame none{};
        gear.cable_bounce = 0.5f * static_cast<float>(k);
        frames(app, none, 2);
        app.reset_player();
        app.cam_yaw_rad = 0.0f;
        app.cam_pitch_rad = 0.2f;
        InputFrame in{};
        in.move_forward = 1.0f;
        in.jump_held = in.jump_pressed = true;
        frames(app, in, 1);
        in.jump_held = in.jump_pressed = false;
        frames(app, in, 60); // Falls first, so that the cable has something to catch
        in.fire_held = true;
        float was = 0.0f;
        for (int i = 0; i < 240; ++i) {
            frames(app, in, 1);
            if (!hooked(app, 0)) { was = 0.0f; continue; }
            const Vec3 hook{gear.state.hook[0].anchor[0], gear.state.hook[0].anchor[1], gear.state.hook[0].anchor[2]};
            most[k] = std::max(most[k], length(hook - gear.feet - Vec3{0.0f, 0.0f, MG_BODY_HEIGHT}) - gear.state.hook[0].length);
            const float now = gear.fx.cable_out(0);
            if (was > 0.0f) jump = std::max(jump, std::fabs(now - was));
            was = now;
        }
    }
    gear.cable_bounce = 0.0f;
    CHECK(most[0] < 0.6f && most[1] > most[0] + 0.5f && most[2] > 1.7f * most[1], "the slider stretches the cable (%.2f, %.2f, %.2f m)", most[0], most[1], most[2]);
    CHECK(jump < 1.0f, "and its drawn length never jumps (%.2f m)", jump);
    app.toggle_gear_mode(true);
    for (const mg_preset_id_t id : {MG_PRESET_FLOW, MG_PRESET_STORM, MG_PRESET_NIMBLE}) {
        app.toggle_gear_mode(true);
        gear.cable_bounce = 1.0f;
        const Trip t = fly(app, id, 10.0f, 30.0f);
        gear.cable_bounce = 0.0f;
        gear.autopilot = false;
        CHECK(t.finite && t.inside == 0 && t.falls == 0, "%s with full bounce stays outside the walls (%.0f m/s)", mg_preset_name(id), t.average);
        app.toggle_gear_mode(true);
    }
    gear.set_preset(MG_PRESET_FLOW);
}

// Gas in single bursts: the display fills up and lights, and the preset survives a restart
void test_pulse(SandboxApp& app) {
    GearMode& gear = app.gear;
    if (gear.active) app.toggle_gear_mode(true);
    gear.set_preset(MG_PRESET_PULSE);
    app.toggle_gear_mode(true);
    InputFrame in{};
    in.move_forward = 1.0f;
    frames(app, in, 5);
    CHECK(mg_burst_ready(&gear.params, &gear.state) == 1.0f, "a burst is ready at the start");
    int bursts = 0;
    float least = 1.0f, was = 1.0f;
    for (int i = 0; i < 480; ++i) { // Tapped as fast as it goes, 8 s
        in.gp_lb = i % 6 < 3;
        frames(app, in, 1);
        const float ready = mg_burst_ready(&gear.params, &gear.state);
        bursts += ready < was - 0.5f;
        was = ready;
        least = std::min(least, ready);
    }
    CHECK(bursts == 3 && least < 0.05f, "tapping for 8 s gives %d bursts (%.2f)", bursts, least);
    in.gp_lb = false;
    frames(app, in, 200);
    CHECK(mg_burst_ready(&gear.params, &gear.state) == 1.0f, "and the next one comes back");
    app.settings_path = "gear_mode_test_settings.ini";
    CHECK(app.save_settings(), "settings save");
    gear.set_preset(MG_PRESET_FLOW);
    CHECK(app.load_settings(false) && gear.preset == MG_PRESET_PULSE && gear.params.burst_wait == 3.0f, "Pulse survives a restart");
    app.toggle_gear_mode(true);
    gear.set_preset(MG_PRESET_FLOW);
}

// Pendulum with the capsule and the real walls: hooks, stick and sliders, but no gas or reel, never find energy in the air
void test_earned(SandboxApp& app) {
    GearMode& gear = app.gear;
    if (gear.active) app.toggle_gear_mode(true);
    for (const mg_preset_id_t id : {MG_PRESET_PENDULUM, MG_PRESET_FLOW}) for (int sliders = 0; sliders < 2; ++sliders) for (const float fps : {30.0f, 60.0f, 144.0f}) {
        if (id == MG_PRESET_FLOW && (sliders || fps != 60.0f)) continue; // Only to see that the test can fail
        gear.set_preset(id);
        app.toggle_gear_mode(true);
        gear.air_control = gear.cable_control = sliders ? MG_CONTROL_MAX : 1.0f;
        gear.hook_steer = gear.cable_bounce = static_cast<float>(sliders);
        InputFrame in{};
        unsigned seed = 5u;
        const auto dice = [&seed] { seed = seed * 1664525u + 1013904223u; return static_cast<float>((seed >> 8) & 0xFFFF) / 65535.0f; };
        float top = 0.0f, before = 0.0f, worst = 0.0f, next = 0.0f;
        int   flown = 0, given = 0;
        bool  flew = false;
        for (int i = 0; i < static_cast<int>(40.0f * fps); ++i) {
            if (static_cast<float>(i) / fps >= next) {
                next += 0.3f + 1.2f * dice();
                in.move_forward = 1.4f * dice() - 0.4f;
                in.move_right   = 2.0f * dice() - 1.0f;
                in.fire_held    = dice() < 0.6f;
                in.ads_held     = dice() < 0.4f;
                if (dice() < 0.1f) app.reset_player(); // Back up on the roof
            }
            app.step_frame(in, 1.0f / fps);
            const mg_state_t& s = gear.state;
            const float now = 0.5f * dot(Vec3{s.vel[0], s.vel[1], s.vel[2]}, Vec3{s.vel[0], s.vel[1], s.vel[2]}) + gear.params.gravity * gear.feet.z;
            bool slack = true; // What a stretched cable gives back it has taken before
            for (const mg_hook_t& h : s.hook) slack = slack && (h.phase != MG_HOOK_ATTACHED || length(Vec3{h.anchor[0], h.anchor[1], h.anchor[2]} - gear.feet - Vec3{0.0f, 0.0f, MG_BODY_HEIGHT}) < h.length + 0.001f);
            const bool fell_back = near(gear.feet, kGearSpawn, 1.0f);
            if (gear.on_floor || s.on_ground || !flew || fell_back || (gear.events & (MG_EVENT_JUMPED | MG_EVENT_WALL_KICK))) {
                top = before = now;
                flew = !gear.on_floor && !s.on_ground;
                continue;
            }
            ++flown;
            // A wall takes speed at the end of one frame and the next one turns it along the wall: then the frame before the hit counts
            const float had = s.wall_near > 0.0f ? std::max(top, before) : top;
            given += now > had + 0.1f;
            worst = std::max(worst, now - had);
            before = top;
            if (slack || !sliders) top = now > top && now <= had + 0.1f ? now : std::min(top, now);
        }
        CHECK(flown > static_cast<int>(5.0f * fps) && (id == MG_PRESET_FLOW ? given > 20 : given == 0), "%s, sliders %s, %.0f fps: at most %.2f more than there was, in %d of %d frames",
              mg_preset_name(id), sliders ? "up" : "as they are", fps, worst, given, flown);
        app.toggle_gear_mode(true);
    }
    gear.air_control = gear.cable_control = 1.0f;
    gear.hook_steer = gear.cable_bounce = 0.0f;
    app.settings_path = "gear_mode_test_settings.ini";
    gear.set_preset(MG_PRESET_PENDULUM);
    CHECK(app.save_settings(), "settings save");
    gear.set_preset(MG_PRESET_FLOW);
    CHECK(app.load_settings(false) && gear.preset == MG_PRESET_PENDULUM && gear.params.earned_speed == 1, "Pendulum survives a restart");
    gear.set_preset(MG_PRESET_FLOW);
}

// Every key of the gear in both layouts: none has two jobs, and WASD is as it always was
void test_keys() {
    const GearKeys wasd = gear_keys(KeyboardLayout::Wasd);
    CHECK(wasd.left == SDL_SCANCODE_Q && wasd.right == SDL_SCANCODE_E && wasd.both == SDL_SCANCODE_F && wasd.auto_hooks == SDL_SCANCODE_G && wasd.slash == SDL_SCANCODE_X && wasd.view == SDL_SCANCODE_V,
          "WASD: Q, E, F, G, X, V");
    const GearKeys esdf = gear_keys(KeyboardLayout::Esdf);
    CHECK(esdf.left == SDL_SCANCODE_W && esdf.right == SDL_SCANCODE_R && esdf.both == SDL_SCANCODE_G && esdf.auto_hooks == SDL_SCANCODE_B && esdf.slash == SDL_SCANCODE_X && esdf.view == SDL_SCANCODE_V,
          "ESDF: W, R, G, B, X, V");
    for (const KeyboardLayout layout : {KeyboardLayout::Wasd, KeyboardLayout::Esdf}) {
        const GearKeys g = gear_keys(layout);
        const ControlBindings b = ControlBindings::for_layout(layout);
        std::vector<int> keys = {g.left, g.right, g.both, g.auto_hooks, g.slash, g.view, b.move_forward, b.move_back, b.move_left, b.move_right, b.jump, b.crouch, b.crouch_alt, b.sprint, b.quick_reset,
                                 // Keys main.cpp answers in every mode
                                 SDL_SCANCODE_M, SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_H, SDL_SCANCODE_F1};
        if (layout == KeyboardLayout::Esdf) keys.push_back(SDL_SCANCODE_U); // FPV
        std::sort(keys.begin(), keys.end());
        CHECK(std::adjacent_find(keys.begin(), keys.end()) == keys.end(), "%s: no key does two things", keyboard_layout_name(layout));
    }
}

void test_hint_wrapping() {
    const auto measure = [](std::string_view t) { return static_cast<float>(t.size()); };
    const std::string text = "LMB / Q left hook  |  RMB / E right hook  |  Ctrl / C let cable out, dive, slide  |  M exit";
    CHECK(wrap_hints(text, 200.0f, measure).size() == 1, "one line where it fits");
    for (int width = 12; width < 100; ++width) {
        std::string all;
        size_t widest = 0;
        for (const std::string& line : wrap_hints(text, static_cast<float>(width), measure)) {
            widest = std::max(widest, line.size());
            all += line;
        }
        const auto letters = [](std::string t) { t.erase(std::remove_if(t.begin(), t.end(), [](char c) { return c == ' ' || c == '|'; }), t.end()); return t; };
        if (widest > static_cast<size_t>(width) || letters(all) != letters(text)) CHECK(false, "width %d: widest line %d", width, static_cast<int>(widest));
    }
    CHECK(wrap_hints(text, 45.0f, measure)[0] == "LMB / Q left hook  |  RMB / E right hook", "breaks between hints");
    CHECK(wrap_hints("", 10.0f, measure).empty() && wrap_hints("Enormous", 3.0f, measure).size() == 1, "nothing, and a word too long to split");
}

void test_marks(SandboxApp& app) {
    const mg_preset_id_t presets[] = {MG_PRESET_FLOW, MG_PRESET_NIMBLE};
    for (mg_preset_id_t id : presets) {
        app.gear.set_preset(id);
        app.toggle_gear_mode(true);
        const bool nimble = id == MG_PRESET_NIMBLE;
        if (nimble) app.gear.course = true, app.gear.respawn(app.physics);
        int pairs = 0, swapped = 0, jumps = 0, whites = 0;
        const float yaw = app.cam_yaw_rad;
        Vec3 was[2];
        bool had[2] = {};
        for (int i = 0; i < 240; ++i) {
            app.cam_yaw_rad = yaw + 0.3f * std::sin(static_cast<float>(i) / 40.0f);
            app.cam_pitch_rad = 0.1f;
            frames(app, InputFrame{}, 1);
            const auto& m = app.gear.marks;
            const Vec3 body = app.gear.feet + Vec3{0.0f, 0.0f, MG_BODY_HEIGHT}, a = m[0].at - body, b = m[1].at - body;
            if (m[0].on && m[1].on) ++pairs, swapped += b.x * a.y - b.y * a.x <= 0.0f;
            whites += m[2].on;
            for (int k = 0; k < 2; ++k) {
                jumps += had[k] && m[k].on && length(m[k].at - was[k]) > 1.0f + 0.35f * length(Vec3{app.gear.state.hook[k].aim_point[0], app.gear.state.hook[k].aim_point[1], app.gear.state.hook[k].aim_point[2]} - was[k]);
                was[k] = m[k].at;
                had[k] = m[k].on;
            }
        }
        CHECK(pairs > 120 && swapped == 0 && jumps == 0, "%s: two markers in %d of 240 frames, %d swapped, %d jumps", mg_preset_name(id), pairs, swapped, jumps);
        if (nimble) CHECK(whites > 120, "Nimble also marks where one hook goes alone (%d)", whites);
        app.gear.course = false;
        app.toggle_gear_mode(true);
    }
    app.gear.set_preset(MG_PRESET_FLOW);
}

void test_settings(SandboxApp& app) {
    int n = 0;
    const mg_setting_t* all = mg_settings(&n);
    app.gear.set_preset(MG_PRESET_CUSTOM);
    for (int i = 0; i < n; ++i) mg_setting_set(&app.gear.params, &all[i], all[i].min_value + 0.5f * (all[i].max_value - all[i].min_value));
    const mg_params_t want = app.gear.params;
    app.gear.show_markers = false;
    app.gear.touch_easy = false;
    app.gear.auto_hooks = true;
    app.gear.auto_look = 0.35f;
    app.gear.hook_steer = 0.65f;
    CHECK(app.gear.fall_brake == 0.0f, "hooks break no fall by default");
    app.gear.fall_brake = 0.35f;
    CHECK(app.gear.cable_bounce == 0.0f, "cables do not stretch by default");
    app.gear.cable_bounce = 0.45f;
    CHECK(app.gear.air_control == 1.0f && app.gear.cable_control == 1.0f, "the presets steer as they are by default");
    app.gear.air_control = 1.7f;
    app.gear.cable_control = 2.4f;
    CHECK(app.gear.cables_pass, "cables pass through buildings by default");
    app.gear.cables_pass = false;
    CHECK(!app.gear.hooks_let_go, "cables wait for the player by default");
    app.gear.hooks_let_go = true;
    app.gear.style = GA_STYLE_CALM;
    app.gear.fx.show_smoke = false;
    app.gear.fx.wind_lines = 0.25f;
    CHECK(app.gear.fx.cable_marks, "cables have their marks by default");
    app.gear.fx.cable_marks = false;
    app.gear.fx.sound.set_volume(0.75f);
    app.settings_path = "gear_mode_test_settings.ini";
    CHECK(app.save_settings(), "settings save");
    app.gear.set_preset(MG_PRESET_STORM);
    app.gear.show_markers = app.gear.touch_easy = true;
    CHECK(app.gear.auto_hooks && app.gear.hook_steer == 0.65f && app.gear.fall_brake == 0.35f && app.gear.air_control == 1.7f && app.gear.cable_control == 2.4f, "a preset leaves automatic hooks, hook steering, air control and the fall alone");
    app.gear.air_control = app.gear.cable_control = 1.0f;
    CHECK(!app.gear.cables_pass, "and the choice about buildings");
    app.gear.cables_pass = true;
    CHECK(app.gear.hooks_let_go && app.gear.preset == MG_PRESET_STORM, "and who lets go");
    app.gear.hooks_let_go = false;
    CHECK(app.gear.cable_bounce == 0.45f, "and the bounce");
    app.gear.cable_bounce = 0.0f;
    app.gear.hook_steer = app.gear.fall_brake = 0.0f;
    app.gear.auto_hooks = false;
    app.gear.auto_look = 1.0f;
    app.gear.style = GA_STYLE_FULL;
    app.gear.fx.show_smoke = true;
    app.gear.fx.wind_lines = 0.5f;
    app.gear.fx.sound.set_volume(0.5f);
    app.gear.fx.cable_marks = true;
    CHECK(app.load_settings(false), "settings load");
    CHECK(!app.gear.fx.cable_marks, "no marks stay off after a restart");
    app.gear.fx.cable_marks = true;
    CHECK(app.gear.auto_hooks && std::fabs(app.gear.auto_look - 0.35f) < 0.001f, "automatic hooks and the camera strength survive a restart");
    app.gear.auto_hooks = false;
    app.gear.auto_look = MG_AUTO_LOOK;
    CHECK(std::fabs(app.gear.hook_steer - 0.65f) < 0.001f, "so does hook steering");
    CHECK(std::fabs(app.gear.fall_brake - 0.35f) < 0.001f, "and how much of a fall a hook breaks");
    CHECK(std::fabs(app.gear.cable_bounce - 0.45f) < 0.001f, "and the bounce of the cables");
    app.gear.cable_bounce = 0.0f;
    CHECK(std::fabs(app.gear.air_control - 1.7f) < 0.001f && std::fabs(app.gear.cable_control - 2.4f) < 0.001f, "and both air controls");
    app.gear.air_control = app.gear.cable_control = 1.0f;
    app.gear.fall_brake = 0.0f;
    CHECK(!app.gear.cables_pass, "so does the choice about buildings");
    CHECK(app.gear.hooks_let_go, "and the one about letting go");
    app.gear.hooks_let_go = false;
    app.gear.hook_steer = 0.0f;
    CHECK(app.gear.style == GA_STYLE_CALM && !app.gear.fx.show_smoke && near({app.gear.fx.wind_lines, app.gear.fx.sound.volume(), 0.0f}, {0.25f, 0.75f, 0.0f}, 0.01f), "so do the looks");
    app.gear.style = GA_STYLE_FULL;
    app.gear.fx.show_smoke = true;
    app.gear.fx.wind_lines = 0.5f;
    app.gear.fx.sound.set_volume(0.5f);
    bool same = app.gear.preset == MG_PRESET_CUSTOM && !app.gear.show_markers && !app.gear.touch_easy;
    for (int i = 0; i < n; ++i) same = same && std::fabs(mg_setting_get(&want, &all[i]) - mg_setting_get(&app.gear.params, &all[i])) < 0.01f;
    CHECK(same, "every custom value survives a restart");
    { // A file from before the pull settings: they stay out of it, and the rest is kept
        std::stringstream old;
        {
            std::ifstream file(app.settings_path);
            for (std::string line; std::getline(file, line);)
                if (line.rfind("gear_reel_bite", 0) && line.rfind("gear_reel_grip", 0) && line.rfind("gear_cable_steering", 0) && line.rfind("gear_long_pulls", 0) && line.rfind("gear_cables_pass", 0) && line.rfind("gear_hook_spread", 0) && line.rfind("gear_burst_wait", 0) && line.rfind("gear_hooks_let_go", 0)) old << line << "\n";
            old << "gear_auto_release=1\n"; // How it was called while it was part of a preset
        }
        std::ofstream(app.settings_path) << old.str();
        app.gear.set_preset(MG_PRESET_FLOW);
        app.gear.cables_pass = true;
        CHECK(app.load_settings(false), "older settings load");
        CHECK(!app.gear.hooks_let_go, "cables wait for people with older settings too, whatever their Custom said");
        CHECK(app.gear.cables_pass, "cables pass through buildings for people with older settings too");
        const mg_params_t& p = app.gear.params;
        CHECK(app.gear.preset == MG_PRESET_CUSTOM && p.reel_bite == 0.0f && p.reel_grip == 0.0f && p.cable_steering == 1.0f && p.long_pulls == 0.0f && std::fabs(p.reel_power - want.reel_power) < 0.01f,
              "an older Custom flies as it did");
        CHECK(std::fabs(p.burst_wait - 0.3f) < 0.001f, "its gas comes as often as it did (%.2f s)", p.burst_wait);
        CHECK(p.hook_spread > 20.0f, "but its two hooks look for two places (%.0f degrees)", p.hook_spread);
    }
    for (const bool custom : {false, true}) { // Saved with the small tank of before: a Custom keeps it, a built-in preset has the new one
        mg_params_t now;
        mg_params_defaults(MG_PRESET_FLOW, &now);
        app.gear.set_preset(custom ? MG_PRESET_CUSTOM : MG_PRESET_FLOW);
        app.gear.params.gas_tank = 5.0f;
        app.gear.params.gas_refill = 0.9f;
        CHECK(app.save_settings(), "settings save");
        app.gear.set_preset(MG_PRESET_HEAVY);
        CHECK(app.load_settings(false), "settings load");
        const mg_params_t& p = app.gear.params;
        CHECK(std::fabs(p.gas_tank - (custom ? 5.0f : now.gas_tank)) < 0.01f && std::fabs(p.gas_refill - (custom ? 0.9f : now.gas_refill)) < 0.01f, "%s starts with %.1f s of gas, refill %.2f",
              custom ? "a saved Custom" : "Flow", p.gas_tank, p.gas_refill);
    }
    std::remove(app.settings_path.c_str());
    app.gear.set_preset(MG_PRESET_FLOW);
    app.gear.air_control = app.gear.cable_control = 1.0f; // The file still had them; the course is for the presets as they are
    app.gear.hook_steer = app.gear.fall_brake = app.gear.cable_bounce = 0.0f;
    app.gear.auto_hooks = false;
    app.gear.auto_look = MG_AUTO_LOOK;
    app.gear.show_markers = app.gear.touch_easy = true;
}

// Every pair of buttons, and the resting stick, must stay apart and on screen.
void test_touch_layout() {
    const float screens[][2] = {{844, 390}, {390, 844}, {667, 375}, {375, 667}, {915, 412}, {412, 915}, {1024, 768}, {768, 1024}};
    int bad = 0, layouts = 0, wrong_side = 0, wrong_set = 0;
    float smallest = 1e9f;
    for (const auto& wh : screens) for (float scale : {0.7f, 1.0f, 1.25f, 1.5f}) for (int left = 0; left < 2; ++left) for (int notch = 0; notch < 2; ++notch) for (int automatic = 0; automatic < 2; ++automatic) for (int training = 0; training < 2; ++training) {
        TouchInputAdapter t;
        const bool wide = wh[0] > wh[1];
        t.set_viewport(wh[0], wh[1]);
        t.set_controls_scale(scale);
        t.set_left_handed(left != 0);
        if (notch) wide ? t.set_safe_area(47.0f / wh[0], 47.0f / wh[0], 0, 21.0f / wh[1]) : t.set_safe_area(0, 0, 47.0f / wh[1], 34.0f / wh[1]);
        t.set_gear_mode(true, false, false, automatic != 0, training != 0);
        tc_draw_list_t list{};
        t.build_draw_list(&list);
        ++layouts;
        float lx = 0, rx = 0, y = 0;
        const bool l = t.slot_screen_center(TouchControlSlot::HookLeft, lx, y), rr = t.slot_screen_center(TouchControlSlot::HookRight, rx, y);
        const bool b = t.slot_screen_center(TouchControlSlot::HookBoth, y, y);
        const bool rest = t.slot_screen_center(TouchControlSlot::GearJump, y, y) && t.slot_screen_center(TouchControlSlot::Gas, y, y) &&
                          t.slot_screen_center(TouchControlSlot::GearAuto, y, y) && t.slot_screen_center(TouchControlSlot::MoveStick, y, y);
        wrong_set += !rest || l != !automatic || rr != !automatic || b != !automatic || t.slot_screen_center(TouchControlSlot::GearSlash, y, y) != (training != 0);
        wrong_side += l && lx >= rx;
        for (int i = 0; i < list.count; ++i) {
            const tc_draw_item_t& a = list.items[i];
            if (a.kind != TC_DRAW_BUTTON && a.kind != TC_DRAW_STICK_BASE) continue;
            if (a.kind == TC_DRAW_BUTTON) smallest = std::min(smallest, 2.0f * std::min(a.prx, a.pry));
            const char* other = "the edge";
            bool ok = a.px - a.prx > -0.5f && a.px + a.prx < wh[0] + 0.5f && a.py - a.pry > -0.5f && a.py + a.pry < wh[1] + 0.5f;
            for (int j = 0; ok && j < i; ++j) {
                const tc_draw_item_t& b = list.items[j];
                if (b.kind != TC_DRAW_BUTTON && b.kind != TC_DRAW_STICK_BASE) continue;
                const float dx = std::fabs(a.px - b.px), dy = std::fabs(a.py - b.py);
                const bool round = a.shape == TC_SHAPE_CIRCLE && b.shape == TC_SHAPE_CIRCLE;
                ok = ok && (round ? std::hypot(dx, dy) > a.prx + b.prx : (dx > a.prx + b.prx - 0.5f || dy > a.pry + b.pry - 0.5f));
                if (!ok) other = b.label[0] ? b.label : "stick";
            }
            if (!ok) {
                ++bad;
                std::printf("  %.0fx%.0f size %.2f left %d notch %d: auto %d, training %d, %s at %.0f,%.0f on %s\n", wh[0], wh[1], scale, left, notch, automatic, training, a.label, a.px, a.py, other);
            }
        }
    }
    CHECK(bad == 0, "%d touch layouts: nothing overlaps or leaves the screen", layouts);
    CHECK(wrong_side == 0, "the left hook is always on the left");
    CHECK(wrong_set == 0, "automatic hooks take the three hook buttons away and leave the rest");
    CHECK(smallest >= 47.9f, "smallest button is %.0f dp", smallest);
}

void test_touch(SandboxApp& app) {
    const InputFrame none{};
    if (app.gear.active) app.toggle_gear_mode(true);
    app.gear.autopilot = false;
    app.touch_controls_enabled = true;
    app.ui_open = false;
    app.touch.set_viewport(844, 390);
    app.select_weapon(WeaponId::Sniper); // Fires on release in the normal layout; hooks must not
    frames(app, none, 2);
    const int shots = app.aim_stats.shots_fired;
    float x = 0, y = 0;
    auto put = [&](TouchControlSlot s, int64_t id) { const bool ok = app.touch.slot_screen_center(s, x, y); return ok && app.touch.on_finger_down(id, x, y); };
    auto lift = [&](int64_t id) { app.touch.on_finger_up(id); };
    auto tap = [&](TouchControlSlot s, int64_t id) { const bool ok = put(s, id); frames(app, none, 4); lift(id); frames(app, none, 1); return ok; };

    app.toggle_gear_mode(true);
    frames(app, none, 12);
    CHECK(tap(TouchControlSlot::HookLeft, 1) && tap(TouchControlSlot::HookRight, 2), "both hook buttons are there");
    frames(app, none, 25);
    CHECK(app.gear.state.hook[0].wants && app.gear.state.hook[1].wants && app.gear.state.speed > 8.0f && app.touch.active_finger_count() == 0,
          "two taps: hooked and reeling with free thumbs (%.0f m/s)", app.gear.state.speed);
    app.touch.on_finger_down(3, 0.15f, 0.75f); // Left thumb steers, right thumb looks from the gas button
    app.touch.on_finger_motion(3, 0.15f, 0.45f);
    put(TouchControlSlot::Gas, 4);
    const float yaw = app.cam_yaw_rad;
    frames(app, none, 20);
    app.touch.on_finger_motion(4, x - 0.10f, y);
    frames(app, none, 2);
    CHECK(app.gear.state.gas < app.gear.params.gas_tank - 0.3f, "gas by touch");
    CHECK(app.cam_yaw_rad - yaw > 0.15f, "dragging from Gas looks around");
    float sum = 0.0f;
    lift(4);
    for (int i = 0; i < 180; ++i) { // Longer flies out of town, as nobody turns
        frames(app, none, 1);
        sum += app.gear.state.speed / 180.0f;
    }
    CHECK(sum > 12.0f && app.gear.caught == 2 && hooked(app, 0) && hooked(app, 1), "one tap, one cable: past them they still hold (%.0f m/s, %d hooks)", sum, app.gear.caught);
    tap(TouchControlSlot::HookLeft, 5);
    tap(TouchControlSlot::HookRight, 5);
    CHECK(!app.gear.state.hook[0].wants && !app.gear.state.hook[1].wants, "and a tap on each takes them in");
    app.gear.hooks_let_go = true;
    app.reset_player();
    frames(app, none, 8);
    tap(TouchControlSlot::HookLeft, 5);
    frames(app, none, 16);
    CHECK(hooked(app, 0) && app.gear.caught == 3, "the next tap hooks again");
    tap(TouchControlSlot::HookLeft, 5);
    CHECK(!app.gear.state.hook[0].wants, "tapping again lets go");
    for (int hold = 0; hold < 2; ++hold) for (int rehook = 0; rehook < 2; ++rehook) { // The button for both, tapped or held on
        app.gear.params.rehook = rehook;
        app.reset_player();
        frames(app, none, 8);
        const int was = app.gear.caught;
        put(TouchControlSlot::HookBoth, 5);
        frames(app, none, 4);
        if (!hold) lift(5);
        frames(app, none, 180);
        const int got = app.gear.caught - was;
        CHECK(rehook ? got > 2 : got == 2 && !app.gear.state.hook[0].wants && !app.gear.state.hook[1].wants, "Both %s, re-hook %s: %d cables", hold ? "held" : "tapped",
              rehook ? "on" : "off", got);
        if (hold) lift(5);
        frames(app, none, 2);
    }
    app.gear.params.rehook = 0;
    app.gear.hooks_let_go = false;
    put(TouchControlSlot::HookLeft, 6);
    frames(app, none, 40);
    const bool held = app.gear.state.hook[0].wants != 0;
    lift(6);
    frames(app, none, 2);
    CHECK(held && !app.gear.state.hook[0].wants, "a long press lets go with the thumb");
    app.reset_player();
    frames(app, none, 8);
    CHECK(tap(TouchControlSlot::HookBoth, 8), "there is a button for both");
    frames(app, none, 15);
    CHECK(app.gear.state.hook[0].wants && app.gear.state.hook[1].wants, "one tap sends both out");
    tap(TouchControlSlot::HookBoth, 8);
    CHECK(!app.gear.state.hook[0].wants && !app.gear.state.hook[1].wants, "the next takes both in");
    put(TouchControlSlot::HookBoth, 8);
    frames(app, none, 40);
    const bool two = app.gear.state.hook[0].wants && app.gear.state.hook[1].wants;
    lift(8);
    frames(app, none, 2);
    CHECK(two && !app.gear.state.hook[0].wants && !app.gear.state.hook[1].wants, "a long press on it lets both go with the thumb");
    app.reset_player();
    app.touch.on_finger_down(9, 0.15f, 0.75f); // Steering goes on through the switch
    app.touch.on_finger_motion(9, 0.15f, 0.45f);
    tap(TouchControlSlot::GearAuto, 8);
    CHECK(app.gear.auto_hooks && !app.touch.slot_screen_center(TouchControlSlot::HookRight, x, y), "Auto switches automatic hooks on and the hook buttons go");
    tap(TouchControlSlot::GearJump, 8);
    app.gear.caught = 0;
    frames(app, none, 180);
    CHECK(app.gear.caught > 1 && app.gear.state.speed > 20.0f, "stick and one tap on Jump fly (%.0f m/s, %d hooks)", app.gear.state.speed, app.gear.caught);
    lift(9);
    tap(TouchControlSlot::GearAuto, 8);
    CHECK(!app.gear.auto_hooks && app.touch.slot_screen_center(TouchControlSlot::HookRight, x, y), "and back");
    const bool first = app.gear.first_person;
    tap(TouchControlSlot::View, 7);
    CHECK(app.gear.first_person != first, "View switches the camera");
    app.gear.first_person = first;
    tap(TouchControlSlot::Reset, 7);
    CHECK(near(app.gear.feet, kGearSpawn, 2.0f), "Restart goes back to the roof");
    app.touch.clear_all();
    put(TouchControlSlot::Mode, 7);
    frames(app, none, 3);
    CHECK(!app.gear.active && !app.pogo.active && app.aim_stats.shots_fired == shots, "Exit leaves the mode without a shot");
    app.touch.clear_all();
    app.select_weapon(WeaponId::AutoRifle);
    app.touch_controls_enabled = false;
}

void test_far_from_everything(const SandboxApp& app) {
    // Beyond 340 m the scene is fully fogged
    float nearest = 1e9f;
    for (const GymVertex& v : app.gym.static_mesh.vertices) {
        const float dx = std::max(0.0f, std::fabs(v.pos[0] - kGearTown.x) - PT_HALF_X), dy = std::max(0.0f, std::fabs(v.pos[1] - kGearTown.y) - PT_HALF_Y);
        const float d = std::hypot(dx, dy);
        if (d > 1.0f) nearest = std::min(nearest, d);
    }
    CHECK(nearest > 400.0f, "the town is %.0f m from everything else", nearest);
}

// The scripted player of the module's own tests, here with the real character shape and the way the app feeds the core
struct Course { bool done = false; int falls = 0, inside = 0; float time = 0, corner = 0; };

Course play_course(SandboxApp& app, mg_preset_id_t preset, bool automatic, int line, float fps, unsigned seed) {
    static fl_world_t box;
    cr_world(&box);
    Course c;
    GearMode& gear = app.gear;
    gear.set_preset(preset);
    gear.auto_hooks = automatic;
    app.open_gear(true, true);
    cr_player_t player;
    cr_begin(&player, line, seed);
    mg_input_t in{};
    in.raycast = fl_ray;
    in.raycast_ctx = &box;
    in.auto_hooks = automatic;
    in.auto_release = gear.hooks_let_go;
    float yaw = 0.0f;
    const float dt = 1.0f / fps;
    for (float t = 0.0f; t < 60.0f && gear.run.at < PC_SPOTS - 1; t += dt) {
        mg_state_t seen = gear.state; // In the frame of the course
        const Vec3 local = gear.feet - kGearCourse;
        seen.pos[0] = local.x, seen.pos[1] = local.y, seen.pos[2] = local.z;
        seen.on_ground = gear.on_floor;
        in.cam_yaw_rad = yaw;
        cr_steer(&player, &gear.params, &seen, dt, &in);
        yaw = in.cam_yaw_rad;
        GearFrameInput use;
        use.move_x = in.wish_right;
        use.move_y = in.wish_forward;
        use.hook[0] = in.hook_held[0] != 0;
        use.hook[1] = in.hook_held[1] != 0;
        use.reel_held = in.reel_held != 0;
        use.gas_held = in.gas_pressed != 0;
        use.jump_pressed = in.jump_pressed != 0;
        const int falls = gear.run.falls;
        gear.step(app.physics, use, dt, yaw, in.cam_pitch_rad);
        if (gear.run.falls != falls) {
            in.cam_pitch_rad = 0.0f;
            cr_back_to(&player, gear.run.at);
        }
        const float body[3] = {gear.feet.x - kGearCourse.x, gear.feet.y - kGearCourse.y, gear.feet.z - kGearCourse.z + MG_BODY_HEIGHT};
        c.inside += fl_inside(&box, body);
        if (gear.run.at == 1) c.corner = std::max(c.corner, body[1] - 51.6f);
    }
    c.done = gear.run.at == PC_SPOTS - 1;
    c.falls = gear.run.falls;
    c.time = gear.run.time;
    gear.auto_hooks = false;
    return c;
}

void test_course(SandboxApp& app) {
    GearMode& gear = app.gear;
    if (gear.active) app.toggle_gear_mode(true);
    app.open_gear(true, true);
    const Vec3 start = kGearCourse;
    frames(app, InputFrame{}, 10);
    CHECK(gear.active && near(gear.feet, start, 0.5f) && gear.on_floor && gear.run.time == 0.0f, "the course opens at its start, and the clock waits");
    gear.course_best[0] = gear.course_best[1] = 0.0f;
    for (const int way : {0, 1, 2}) { // By hand, by hand with hooks that let go by themselves, automatic
        const bool automatic = way == 2;
        gear.hooks_let_go = way == 1;
        int done = 0, falls = 0, inside = 0, runs = 0;
        float time = 0.0f;
        for (int line = 0; line < (automatic ? 1 : 2); ++line) {
            for (const float fps : {30.0f, 60.0f, 144.0f}) {
                for (unsigned seed = 0; seed < 3; ++seed) {
                    const Course c = play_course(app, MG_PRESET_NIMBLE, automatic, line, fps, seed);
                    ++runs;
                    done += c.done;
                    falls += c.falls;
                    inside += c.inside;
                    time += c.time;
                }
            }
        }
        CHECK(done == runs && falls <= runs && inside == 0, "Nimble %s: %d of %d runs done, %d falls, %.1f s on average, %d frames inside walls",
              automatic ? "automatic" : way ? "by hand, hooks let go" : "by hand", done, runs, falls, time / static_cast<float>(runs), inside);
        CHECK(gear.course_best[automatic] > 10.0f && (automatic || gear.course_best[1] == 0.0f), "and its best time is kept apart (%.1f s)", gear.course_best[automatic]);
        std::printf("  Course, way %d: %d of %d, %d falls, %.1f s\n", way, done, runs, falls, time / static_cast<float>(runs));
    }
    gear.hooks_let_go = false;
    // A fall goes back to the last platform, a restart to the first
    app.open_gear(true, true);
    gear.run.at = 3;
    gear.run.running = 1;
    auto drop = [&](float x, float y, float z, float speed) {
        gear.feet = kGearCourse + Vec3{x, y, z};
        app.physics.teleport_player(gear.feet);
        gear.state.vel[0] = gear.state.vel[1] = 0.0f;
        gear.state.vel[2] = -speed;
    };
    drop(-30.0f, 20.0f, PC_LAVA + 5.0f, 0.0f);
    frames(app, InputFrame{}, 30);
    CHECK(gear.run.falls == 0, "low above the lava is still a flight");
    frames(app, InputFrame{}, 60);
    CHECK(gear.run.at == 3 && gear.run.falls == 1 && near(gear.feet, kGearCourse + Vec3{45.0f, 53.0f, 2.0f}, 0.5f) && std::fabs(app.cam_yaw_rad - pc_spots[3].yaw) < 0.01f, "a fall goes back to the last platform, facing on");
    { // What is drawn, what the body touches and what counts as a fall: the same height everywhere, slow or fast
        float drawn_low = 1e9f, drawn_high = -1e9f, touch_low = 1e9f, touch_high = -1e9f;
        int early = 0, late = 0;
        const Vec3 lava = kGearCourse + Vec3{0.0f, 0.0f, PC_LAVA};
        for (const GymVertex& v : app.gym.static_mesh.vertices)
            if (v.normal[2] > 0.5f && std::fabs(v.pos[2] - lava.z) < 3.0f && std::hypot(v.pos[0] - lava.x, v.pos[1] - lava.y) > 200.0f && std::hypot(v.pos[0] - lava.x, v.pos[1] - lava.y) < 900.0f) {
                drawn_low  = std::min(drawn_low, v.pos[2]);
                drawn_high = std::max(drawn_high, v.pos[2]);
            }
        const float spots[][2] = {{-30, 20}, {30, 20}, {-100, 50}, {-40, 90}, {60, 80}, {-120, -40}};
        for (const auto& at : spots) {
            const RaycastHit hit = app.physics.raycast_world(kGearCourse + Vec3{at[0], at[1], 0.0f}, {0.0f, 0.0f, -1.0f}, 60.0f);
            touch_low  = std::min(touch_low, hit.hit ? hit.point.z : -1e9f);
            touch_high = std::max(touch_high, hit.hit ? hit.point.z : 1e9f);
            for (const float fps : {20.0f, 60.0f, 144.0f}) for (const float speed : {0.0f, 80.0f}) {
                drop(at[0], at[1], PC_LAVA + 6.0f, speed);
                const int falls = gear.run.falls;
                float low = 99.0f;
                for (int i = 0; i < static_cast<int>(2.0f * fps) && gear.run.falls == falls; ++i) {
                    low = gear.feet.z - lava.z; // The last one before the fall
                    float yaw = 0.0f;
                    gear.step(app.physics, GearFrameInput{}, 1.0f / fps, yaw, 0.0f);
                }
                early += low > 0.5f + (80.0f + 5.0f) / fps; // More than one frame of falling above it
                late  += gear.run.falls != falls + 1 || low < -0.05f;
            }
        }
        CHECK(drawn_low == lava.z && drawn_high == lava.z && std::fabs(touch_low - lava.z) < 0.01f && std::fabs(touch_high - lava.z) < 0.01f, "lava drawn at %.2f to %.2f, felt at %.2f to %.2f, a fall ends at %.2f",
              drawn_low, drawn_high, touch_low, touch_high, lava.z);
        CHECK(!early && !late, "a fall ends on it: %d early, %d late", early, late);
    }
    app.reset_player();
    CHECK(near(gear.feet, start, 0.5f) && gear.run.at == 0 && gear.run.time == 0.0f && gear.course_best[0] > 0.0f, "restart begins a new run and keeps the best time");
    app.open_gear(false, true);
    CHECK(near(gear.feet, kGearSpawn, 1.0f), "and the town is one button away");
    app.toggle_gear_mode(true);
    gear.set_preset(MG_PRESET_FLOW);
}

// ---- Training dummies ----

// Behind dummy i, a little beside its plate, flying past it. side: 1 = the plate's side, -1 = the front
void fly_past(SandboxApp& app, int i, float speed, float side = 1.0f, float before = 22.0f) {
    const pd_spot_t& d = pd_spots[i];
    const Vec3 out = Vec3{std::sin(d.yaw), -std::cos(d.yaw), 0.0f} * side, along{out.y, -out.x, 0.0f};
    app.gear.feet = kGearTown + Vec3{d.foot[0], d.foot[1], d.foot[2] + d.height - MG_BODY_HEIGHT + 0.4f} + out * (d.size + 2.2f) - along * before;
    app.physics.teleport_player(app.gear.feet);
    for (int k = 0; k < 3; ++k) app.gear.state.vel[k] = (&along.x)[k] * speed;
    app.gear.on_floor = false;
}

void test_dummies(SandboxApp& app) {
    GearMode& gear = app.gear;
    GearDummies& dum = gear.dummies;
    const InputFrame none{};
    if (gear.active) app.toggle_gear_mode(true);
    app.touch_controls_enabled = false;
    app.open_gear(false, true);
    CHECK(gear.active && !dum.on, "the town begins as free flight");
    std::vector<RenderBox> boxes;
    std::vector<OrientedBeam> beams;
    std::vector<RenderProp> props;
    MeshData mesh;
    gear.append_visuals(boxes, beams, props, mesh, app.cam_yaw_rad);
    CHECK(props.empty(), "with no dummies in it");
    app.train_gear(true, true);
    frames(app, none, 30);
    CHECK(dum.on && dum.run.left == PD_COUNT && dum.run.time == 0.0f && near(gear.feet, kGearSpawn, 1.0f), "started: %d stand, and the clock waits on the roof", dum.run.left);
    gear.append_visuals(boxes, beams, props, mesh, app.cam_yaw_rad);
    CHECK(props.size() == 5 * PD_COUNT, "each is drawn with 5 parts");
    for (int i = 0; i < kDummyMeshes; ++i) {
        MeshData part;
        build_dummy_mesh(i, part);
        bool good = !part.indices.empty();
        for (const GymVertex& v : part.vertices) good = good && std::isfinite(v.pos[0] + v.pos[1] + v.pos[2] + v.normal[0]) && std::fabs(v.pos[0]) < 2.0f && std::fabs(v.pos[1]) < 2.0f && std::fabs(v.pos[2]) < 2.2f;
        CHECK(good, "part %d is whole (%d triangles)", i, static_cast<int>(part.indices.size() / 3));
    }

    // Every input slashes; none fires or drops a hook, or a shot
    bool* keys = const_cast<bool*>(SDL_GetKeyboardState(nullptr));
    float x = 0, y = 0;
    const int shots = app.aim_stats.shots_fired;
    for (int way = 0; way < 5; ++way) for (int with_hook = 0; with_hook < 2; ++with_hook) {
        const bool touch = way == 3 || way == 4;
        app.touch_controls_enabled = touch;
        app.ui_open = false;
        app.touch.set_viewport(844, 390);
        gear.auto_hooks = way == 4;
        app.train_gear(true, true);
        InputFrame in{};
        frames(app, in, 12);
        if (with_hook && way != 4) {
            if (touch) {
                app.touch.slot_screen_center(TouchControlSlot::HookLeft, x, y);
                app.touch.on_finger_down(1, x, y);
            } else {
                in.fire_held = true;
            }
        }
        frames(app, in, 20);
        const mg_hook_phase_t was[2] = {gear.state.hook[0].phase, gear.state.hook[1].phase};
        const int slashes = dum.run.slashes, caught = gear.caught;
        auto hold = [&](bool on) {
            if (way == 0) keys[SDL_SCANCODE_X] = on;
            if (way == 1 || way == 2) {
                app.input.set_webhid_connected(on, 0);
                app.input.push_webhid_gamepad(0, 0, 0, 0, 0, 0, on ? (way == 1 ? kWebHidBtnLeftStick : kWebHidBtnDpadLeft) : 0);
            }
            if (touch && on) {
                app.touch.slot_screen_center(TouchControlSlot::GearSlash, x, y);
                app.touch.on_finger_down(7, x, y);
            }
            if (touch && !on) app.touch.on_finger_up(7);
        };
        hold(true);
        frames(app, in, 1);
        const bool shown = gear.style == GA_STYLE_OFF || gear.anim.slash > 0.0f;
        frames(app, in, 4);
        const int one = dum.run.slashes - slashes;
        frames(app, in, 60);
        const int still = dum.run.slashes - slashes; // Held on: once
        hold(false);
        frames(app, in, 3);
        static const char* names[5] = {"X", "L3", "D-pad Left", "the touch button", "the touch button, automatic hooks,"};
        const bool same = way == 4 || (gear.state.hook[0].phase == was[0] && gear.state.hook[1].phase == was[1] && gear.caught == caught);
        CHECK(one == 1 && still == 1 && same && shown, "%s slashes once a press%s", names[way], with_hook ? " and leaves the hooks as they are" : "");
        if (touch) app.touch.on_finger_up(1);
        frames(app, none, 2);
    }
    gear.auto_hooks = false;
    app.touch_controls_enabled = false;
    CHECK(app.aim_stats.shots_fired == shots, "no shots fired");

    // Hits: fast on the plate takes it down, slow takes a part, the front bounces off; at any frame rate
    gear.style = GA_STYLE_FULL;
    for (const float fps : {30.0f, 60.0f, 144.0f}) {
        auto pass = [&](int i, float speed, float side) {
            const float before = std::min(22.0f, speed * 0.6f);
            fly_past(app, i, speed, side, before);
            const int hits = dum.hits + dum.bounces;
            GearFrameInput in{};
            float yaw = 0.0f, slowest = 1e9f;
            for (int f = 0; f < static_cast<int>(1.3f * fps); ++f) {
                in.slash = std::fabs(static_cast<float>(f) / fps - (before - 3.0f) / speed) < 0.06f;
                gear.step(app.physics, in, 1.0f / fps, yaw, 0.0f);
                if (dum.slash.active > 0.0f) slowest = std::min(slowest, gear.state.speed);
            }
            CHECK(dum.hits + dum.bounces == hits + 1, "%.0f fps: one slash at %.0f m/s, one hit (%.0f m/s after it)", fps, speed, slowest);
        };
        app.train_gear(true, true);
        pass(3, 45.0f, 1.0f);
        CHECK(dum.last.kind == GS_WEAK && dum.last.down && dum.run.left == PD_COUNT - 1, "fast: down at once");
        pass(0, 14.0f, 1.0f);
        const float slow = dum.last.damage;
        CHECK(dum.last.kind == GS_WEAK && !dum.last.down && slow > 0.02f && slow < 0.6f, "slow: %.0f%%", 100.0f * slow);
        pass(1, 45.0f, -1.0f);
        CHECK(dum.last.kind == GS_BOUNCE && dum.run.target[1].health == 1.0f, "the front: nothing");
    }

    // The hit pause only holds time for a blink, and can be turned off
    float flown[2];
    for (int with = 0; with < 2; ++with) {
        dum.hit_pause = with != 0;
        app.train_gear(true, true);
        fly_past(app, 3, 40.0f);
        GearFrameInput in{};
        float yaw = 0.0f;
        const float from = gear.feet.y + gear.feet.x;
        for (int f = 0; f < 45; ++f) {
            in.slash = f > 26;
            gear.step(app.physics, in, 1.0f / 60.0f, yaw, 0.0f);
        }
        flown[with] = std::fabs(gear.feet.y + gear.feet.x - from);
        CHECK(dum.hits == 1, "hit with the pause %s", with ? "on" : "off");
    }
    CHECK(flown[0] - flown[1] > 1.0f && flown[0] - flown[1] < 3.0f, "the pause costs %.1f m of way", flown[0] - flown[1]);

    // Straight at one at full speed: round it, on and fast
    for (int i = 0; i < PD_COUNT; ++i) {
        app.train_gear(true, true);
        fly_past(app, i, 50.0f, 1.0f, 25.0f);
        const pd_spot_t& d = pd_spots[i];
        const Vec3 at = kGearTown + Vec3{d.foot[0], d.foot[1], d.foot[2] + d.height};
        const Vec3 way = normalize(at - gear.feet - Vec3{0, 0, MG_BODY_HEIGHT});
        for (int k = 0; k < 3; ++k) gear.state.vel[k] = (&way.x)[k] * 50.0f;
        float yaw = 0.0f, inside = 1e9f, speed = 1e9f;
        for (int f = 0; f < 45; ++f) {
            gear.step(app.physics, GearFrameInput{}, 1.0f / 60.0f, yaw, 0.0f);
            const float body[3] = {gear.feet.x - kGearTown.x, gear.feet.y - kGearTown.y, gear.feet.z + MG_BODY_HEIGHT};
            float dir[3];
            inside = std::min(inside, -pd_overlap(&d, body, dir));
            speed  = std::min(speed, gear.state.speed);
        }
        CHECK(inside > -0.45f && speed > 30.0f, "straight at dummy %d: at most %.2f m deep, never slower than %.0f m/s", i + 1, -inside, speed);
    }

    // Hooks hold on a standing dummy, and pass over one that is down
    app.train_gear(true, true);
    {
        const pd_spot_t& d = pd_spots[3];
        const Vec3 at = kGearTown + Vec3{d.foot[0], d.foot[1], d.foot[2] + d.height}, from = at + Vec3{0.0f, -20.0f, 0.0f};
        float dist = 0.0f;
        Vec3 n{};
        CHECK(dum.raycast(from, {0, 1, 0}, 60.0f, dist, n) && std::fabs(dist - (20.0f - d.size)) < 0.05f && n.y < -0.99f, "a hook bites the drum at %.1f m", dist);
        dum.run.target[3].health = 0.0f;
        CHECK(!dum.raycast(from, {0, 1, 0}, 60.0f, dist, n), "and not one that is down");
    }

    // A whole round: all down, the time saved for this preset and these hooks, and a restart that puts them up again
    const float zero[2][MG_PRESET_COUNT] = {};
    std::copy(&zero[0][0], &zero[0][0] + 2 * MG_PRESET_COUNT, &dum.best[0][0]);
    auto round = [&](int switch_at) {
        for (int i = 0; i < PD_COUNT; ++i) {
            if (i == switch_at) gear.set_preset(MG_PRESET_STORM);
            fly_past(app, i, 45.0f);
            GearFrameInput in{};
            float yaw = 0.0f;
            for (int f = 0; f < 50; ++f) {
                in.slash = f > 24 && f < 30;
                gear.step(app.physics, in, 1.0f / 60.0f, yaw, 0.0f);
            }
        }
    };
    gear.set_preset(MG_PRESET_GLIDE);
    app.train_gear(true, true);
    round(-1);
    const float time = dum.run.time;
    CHECK(dum.run.done && dum.run.left == 0 && time > 2.0f && dum.best[0][MG_PRESET_GLIDE] == time && dum.best_time() == time, "a round of %.1f s is the best with Glide", time);
    frames(app, none, 30);
    CHECK(dum.run.time == time, "the clock has stopped");
    app.reset_player();
    CHECK(dum.on && dum.run.left == PD_COUNT && dum.run.time == 0.0f && !dum.run.done && near(gear.feet, kGearSpawn, 1.0f), "restart: all stand again");
    gear.auto_hooks = true;
    round(-1);
    CHECK(dum.best[1][MG_PRESET_GLIDE] > 0.0f && dum.best[0][MG_PRESET_GLIDE] == time, "automatic hooks have their own best");
    gear.auto_hooks = false;
    app.reset_player();
    round(4);
    float others = 0.0f;
    for (int i = 0; i < MG_PRESET_COUNT; ++i) others += i == MG_PRESET_GLIDE ? 0.0f : dum.best[0][i] + dum.best[1][i];
    CHECK(dum.run.done && others == 0.0f && dum.best[0][MG_PRESET_GLIDE] == time, "changing the preset on the way: no best time");
    gear.set_preset(MG_PRESET_FLOW);
    app.reset_player();
    round(-1);
    CHECK(dum.best[0][MG_PRESET_FLOW] > 0.0f, "each preset has its own");

    // Saved and loaded again
    app.settings_path = "gear_dummies_test.ini";
    dum.hit_pause = gear.release_cue = false;
    float kept[2][MG_PRESET_COUNT];
    std::copy(&dum.best[0][0], &dum.best[0][0] + 2 * MG_PRESET_COUNT, &kept[0][0]);
    app.save_settings();
    std::copy(&zero[0][0], &zero[0][0] + 2 * MG_PRESET_COUNT, &dum.best[0][0]);
    dum.hit_pause = gear.release_cue = true;
    app.load_settings();
    float off = 0.0f;
    for (int i = 0; i < 2 * MG_PRESET_COUNT; ++i) off = std::max(off, std::fabs((&dum.best[0][0])[i] - (&kept[0][0])[i]));
    CHECK(off < 0.01f && !dum.hit_pause && !gear.release_cue, "best times, the hit pause and the release cue survive a restart of the game");
    std::remove(app.settings_path.c_str());
    dum.hit_pause = gear.release_cue = true;

    // Falling out of the town keeps the round
    app.train_gear(true, true);
    fly_past(app, 0, 45.0f);
    GearFrameInput in{};
    float yaw = 0.0f;
    for (int f = 0; f < 50; ++f) {
        in.slash = f > 24;
        gear.step(app.physics, in, 1.0f / 60.0f, yaw, 0.0f);
    }
    const float clock = dum.run.time;
    gear.feet = kGearTown + Vec3{0.0f, 600.0f, -10.0f};
    app.physics.teleport_player(gear.feet);
    gear.state.vel[2] = -40.0f;
    frames(app, none, 40);
    CHECK(near(gear.feet, kGearSpawn, 2.0f) && dum.run.left == PD_COUNT - 1 && dum.run.time > clock, "after a fall the round goes on");
    app.train_gear(false, true);
    CHECK(!dum.on && gear.active, "stopped: free flight again");
    app.open_gear(true, true);
    CHECK(!dum.on && gear.course, "the course has none");
    app.train_gear(true, true);
    CHECK(dum.on && !gear.course && near(gear.feet, kGearSpawn, 1.0f), "started from the course: back in the town");
    app.toggle_gear_mode(true);
    app.toggle_gear_mode(true);
    CHECK(!dum.on, "entering the mode again is free flight");
    app.toggle_gear_mode(true);
}

// The cue comes with a release at the best moment only, never in automatic mode, and changes nothing about the flight
void test_release_cue(SandboxApp& app) {
    GearMode& gear = app.gear;
    if (gear.active) app.toggle_gear_mode(true);
    app.touch_controls_enabled = false;
    gear.set_preset(MG_PRESET_FLOW);
    gear.auto_hooks = false;
    CHECK(gear.release_cue, "the release cue is on by default");
    app.open_gear(false, true);
    struct End { Vec3 feet; float best; bool cue; };
    auto swing = [&](float hold, bool cue, bool automatic, float fps) { // One hook from the start; hold: s until it lets go
        gear.release_cue = cue;
        gear.auto_hooks  = automatic;
        app.reset_player();
        app.cam_yaw_rad = app.cam_pitch_rad = 0.0f;
        gear.timed = 0;
        gear.state.vel[1] = 30.0f;
        gear.state.vel[2] = 8.0f;
        gear.on_floor = false;
        End e{{}, -1.0f, false};
        float yaw = 0.0f;
        for (int f = 0; f < static_cast<int>(4.2f * fps); ++f) {
            const float t = static_cast<float>(f) / fps;
            GearFrameInput in{};
            in.move_y    = 1.0f;
            in.hook[0]   = t > 0.1f && t < hold;

            gear.step(app.physics, in, 1.0f / fps, yaw, 0.1f);
            if (e.best < 0.0f && gear.release.on_cable && gear.release.since >= 0.0f) e.best = t - gear.release.since;
        }
        e.feet = gear.feet;
        e.cue  = gear.timed == 1;
        return e;
    };
    const float best = swing(9.0f, true, false, 60.0f).best;
    CHECK(best > 0.5f, "a pull has a best moment (%.2f s)", best);
    for (const float fps : {30.0f, 60.0f, 144.0f}) {
        int right = 0, wrong = 0;
        for (const float off : {-0.05f, 0.0f, 0.05f}) right += swing(best + off, true, false, fps).cue;
        for (const float off : {-0.30f, -0.20f, 0.20f, 0.30f}) wrong += swing(best + off, true, false, fps).cue;
        CHECK(right == 3 && wrong == 0, "%.0f fps: cues on time %d of 3, off time %d of 4", fps, right, wrong);
    }
    const End with = swing(best, true, false, 60.0f), without = swing(best, false, false, 60.0f), automatic = swing(best, true, true, 60.0f);
    CHECK(with.cue && !without.cue && !automatic.cue && length(with.feet - without.feet) == 0.0f, "off or automatic: none, and the flight is the same to the last bit");
    gear.release_cue = true;
    gear.auto_hooks = false;
    std::vector<float> sound(2 * 4800, 0.0f);
    float loud = 0.0f;
    gear.fx.sound.mix(sound.data(), 4800, 48000);
    std::fill(sound.begin(), sound.end(), 0.0f);
    RopeSound alone;
    alone.play(RopeSound::Kind::Timed, 0.0f);
    alone.play(RopeSound::Kind::Timed, 1.0f);
    alone.mix(sound.data(), 4800, 48000);
    for (const float v : sound) loud = std::max(loud, std::fabs(v));
    CHECK(loud > 0.03f && loud < 0.35f, "its sound is soft (%.2f)", loud);
    app.toggle_gear_mode(true);
}

} // namespace

int main(int argc, char**) { // With any argument: only the dummies, the release cue, earned speed and the touch layout
    SandboxApp app;
    if (!app.init_headless()) {
        std::fprintf(stderr, "headless init failed\n");
        return 1;
    }
    app.gear.set_classic(true);
    if (argc > 1) {
        test_touch_layout();
        test_dummies(app);
        test_release_cue(app);
        test_earned(app);
        std::printf("Gear Classic mode, dummies: %d passed, %d failed\n", g_pass, g_fail);
        return g_fail ? 1 : 0;
    }
    test_far_from_everything(app);
    test_keys();
    test_hint_wrapping();
    test_touch_layout();
    test_flying(app);
    test_controls(app);
    test_one_press(app);
    test_auto(app);
    test_touch(app);
    test_isolation(app);
    test_looks(app);
    test_air_control(app);
    test_bounce(app);
    test_cable_strain();
    test_cable_marks();
    test_marks_in_flight(app);
    test_pulse(app);
    test_earned(app);
    test_marks(app);
    test_settings(app);
    test_course(app);
    test_dummies(app);
    test_release_cue(app);
    std::printf("Gear Classic mode: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
