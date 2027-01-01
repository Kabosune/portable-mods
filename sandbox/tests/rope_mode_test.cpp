// Rope Swing mode in the real sandbox: SandboxApp + Jolt + the rope district.
// Checks that it swings, never runs together with the other movers, and leaves them untouched.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>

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

// Jump off the line and off a real wall through the normal input path, on every preset and rate.
void test_jumps(SandboxApp& app) {
    app.toggle_rope_mode();
    for (int p = 0; p < RS_PRESET_CUSTOM; ++p) for (float fps : {30.0f, 60.0f, 120.0f}) {
        const float dt = 1.0f / fps;
        app.rope.set_preset(static_cast<rs_preset_id_t>(p));
        app.reset_player();
        app.rope.autopilot = true;
        const InputFrame none{};
        for (int i = 0; i < 12 * static_cast<int>(fps); ++i) {
            app.step_frame(none, dt);
            const rs_state_t& s = app.rope.state;
            if (i > fps * 2 && s.line.active && s.swing_time_sec > 0.4f && s.vel[2] > 1.0f) break;
        }
        app.rope.autopilot = false;
        const float before = app.rope.state.speed, rise = app.rope.state.vel[2];
        InputFrame in{};
        in.fire_held = true;
        in.jump_held = in.jump_pressed = true;
        app.step_frame(in, dt);
        const rs_state_t s = app.rope.state;
        CHECK(s.jump_kind == RS_JUMP_LINE && !s.line.active && s.vel[2] > rise + 0.3f * app.rope.params.line_jump && s.speed > before - 1.5f,
              "%s at %.0f fps: jumps off the line at once (%.1f to %.1f m/s, rising %.1f)", rs_preset_name(app.rope.preset), fps, before, s.speed, s.vel[2]);
        in.jump_held = in.jump_pressed = false;
        bool caught = false;
        for (int i = 0; i < static_cast<int>(0.35f * fps); ++i) { app.step_frame(in, dt); caught = caught || app.rope.state.line.active; }
        CHECK(!caught, "%s at %.0f fps: held button does not catch again at once", rs_preset_name(app.rope.preset), fps);

        // Fly into the first building on the right, keep pushing, then kick off
        app.reset_player();
        const Vec3 start{6.0f, -1262.0f, 24.0f};
        app.physics.teleport_player(start);
        app.rope.feet = start;
        app.rope.on_floor = false;
        app.rope.state.vel[0] = 12.0f;
        app.rope.state.vel[1] = 8.0f;
        app.rope.state.vel[2] = 4.0f;
        InputFrame push{};
        push.move_right = 0.6f; // Diagonally into the wall
        push.move_forward = 0.8f;
        int hits = 0;
        float x_far = 0.0f, x_limb = 0.0f;
        for (int i = 0; i < static_cast<int>(0.7f * fps); ++i) {
            app.step_frame(push, dt);
            hits += (app.rope.events & RS_EVENT_WALL_HIT) != 0;
            x_far = std::max(x_far, app.rope.feet.x);
            for (int j : {SP_HAND_L, SP_HAND_R, SP_FOOT_L, SP_FOOT_R, SP_SHIN_L, SP_SHIN_R, SP_HEAD}) x_limb = std::max(x_limb, app.rope.body.state().body.pos[j][0]);
        }
        CHECK(app.rope.motion.wall_touching && x_far < 11.0f && app.rope.state.vel[1] > 5.0f, "%s at %.0f fps: slides along the wall (x %.2f, %.1f m/s, %d hits seen)",
              rs_preset_name(app.rope.preset), fps, x_far, app.rope.state.vel[1], hits);
        CHECK(x_limb < 11.0f && x_limb > 10.7f, "%s at %.0f fps: the character reaches the wall and stays out of it (%.2f)", rs_preset_name(app.rope.preset), fps, x_limb);
        push.jump_held = push.jump_pressed = true;
        push.move_right = 0.0f;
        app.step_frame(push, dt);
        CHECK(app.rope.state.jump_kind == RS_JUMP_WALL && app.rope.state.vel[0] < -0.7f * app.rope.params.wall_kick, "%s at %.0f fps: jump kicks off the wall (%.1f)",
              rs_preset_name(app.rope.preset), fps, app.rope.state.vel[0]);
    }
    app.toggle_rope_mode();
}

void test_effects(SandboxApp& app) {
    // Effects may never change the flight.
    app.toggle_rope_mode();
    Vec3 end[2];
    size_t most = 0;
    for (int on = 0; on < 2; ++on) {
        app.rope.fx.camera_strength = app.rope.fx.wind_lines = on ? 1.0f : 0.0f;
        fly(app, RS_PRESET_SWIFT, 6.0f, 60.0f);
        end[on] = app.rope.feet;
        most = std::max(most, app.rope.fx.particle_count());
        CHECK(length(app.rope.fx.camera_offset()) <= 0.51f * static_cast<float>(on), "camera nudge stays small");
    }
    CHECK(near(end[0], end[1], 1e-6f) && most < 140, "effects do not touch the movement (%zu particles)", most);
    app.toggle_rope_mode();

    RopeSound snd;
    std::vector<float> pcm(48000 * 2, 0.0f);
    auto loud = [&](size_t from) { float m = 0; for (size_t i = from; i < pcm.size(); ++i) m = std::isfinite(pcm[i]) ? std::max(m, std::fabs(pcm[i])) : 99.0f; return m; };
    snd.mix(pcm.data(), 48000, 48000);
    CHECK(loud(0) == 0.0f, "silent when nothing happens");
    for (int k = 0; k < 7; ++k) snd.play(static_cast<RopeSound::Kind>(k), 1.0f);
    snd.set_air(1.0f, 1.0f);
    snd.mix(pcm.data(), 48000, 48000);
    CHECK(loud(0) > 0.02f && loud(0) <= 1.0f, "sounds stay in range (%.2f)", loud(0));
    std::fill(pcm.begin(), pcm.end(), 0.0f);
    snd.mix(pcm.data(), 48000, 48000);
    CHECK(loud(48000) < 0.01f, "wind fades out when the mode stops (%.4f)", loud(48000));
    snd.set_volume(0.0f);
    std::fill(pcm.begin(), pcm.end(), 0.0f);
    snd.play(RopeSound::Kind::Land, 1.0f);
    snd.mix(pcm.data(), 48000, 48000);
    CHECK(loud(0) == 0.0f, "volume 0 is silent");
}

// The same flight with the character in full, calm and off
void test_character(SandboxApp& app) {
    app.toggle_rope_mode();
    const InputFrame none{};
    for (int p = 0; p < RS_PRESET_CUSTOM; ++p) {
        rs_state_t end[3]{};
        Vec3 feet[3]{};
        bool sound = true, held = true;
        size_t most = 0;
        for (int style = 0; style < 3; ++style) {
            app.rope.body.style = static_cast<ra_style_t>(style);
            app.rope.set_preset(static_cast<rs_preset_id_t>(p));
            app.reset_player();
            app.cam_yaw_rad = app.cam_pitch_rad = 0.0f;
            app.rope.autopilot = true;
            std::vector<RenderBox> boxes;
            std::vector<OrientedBeam> beams;
            MeshData mesh;
            for (int i = 0; i < 600; ++i) {
                app.step_frame(none, 1.0f / 60.0f);
                boxes.clear();
                beams.clear();
                app.rope.append_visuals(boxes, beams, mesh, app.cam_yaw_rad);
                most = std::max(most, mesh.vertices.size());
                sound = sound && mesh.indices.empty() == (style == 0);
                for (const GymVertex& v : mesh.vertices) sound = sound && near({v.pos[0], v.pos[1], v.pos[2]}, app.rope.feet, 4.0f);
                if (style && app.rope.state.line.active && app.rope.motion.since_catch > 0.05f) {
                    bool starts = false;
                    for (const OrientedBeam& b : beams) starts = starts || near(b.start, app.rope.body.hand(), 1e-3f);
                    held = held && starts;
                }
            }
            end[style] = app.rope.state;
            feet[style] = app.rope.feet;
        }
        CHECK(std::memcmp(&end[0], &end[1], sizeof(rs_state_t)) == 0 && std::memcmp(&end[0], &end[2], sizeof(rs_state_t)) == 0 && near(feet[0], feet[2], 0.0f + 1e-9f),
              "%s: 10 s of swinging end in the same state with animation full, calm and off", rs_preset_name(static_cast<rs_preset_id_t>(p)));
        CHECK(sound && held, "%s: the character stays with the player and the line starts in its hand (%zu vertices)", rs_preset_name(static_cast<rs_preset_id_t>(p)), most);
    }
    app.rope.body.style = RA_STYLE_FULL;
    app.rope.autopilot = false;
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
    app.rope.fx.camera_strength = 0.2f;
    app.rope.fx.wind_lines = 0.3f;
    app.rope.body.style = RA_STYLE_CALM;
    app.rope.fx.show_line = app.rope.fx.show_dust = app.rope.show_marker = false;
    app.rope.fx.sound.set_volume(0.7f);
    app.settings_path = "rope_mode_test_settings.ini";
    CHECK(app.save_settings(), "settings save");
    app.rope.set_preset(RS_PRESET_ROCKET);
    app.rope.fx.camera_strength = app.rope.fx.wind_lines = 1.0f;
    app.rope.fx.sound.set_volume(1.0f);
    app.rope.body.style = RA_STYLE_FULL;
    app.rope.fx.show_line = app.rope.fx.show_dust = app.rope.show_marker = true;
    CHECK(app.load_settings(false), "settings load");
    bool same = app.rope.preset == RS_PRESET_CUSTOM;
    for (int i = 0; i < n; ++i) same = same && std::fabs(rs_setting_get(&want, &all[i]) - rs_setting_get(&app.rope.params, &all[i])) < 0.01f;
    same = same && app.rope.fx.camera_strength == 0.2f && app.rope.fx.wind_lines == 0.3f && app.rope.fx.sound.volume() == 0.7f;
    same = same && app.rope.body.style == RA_STYLE_CALM && !app.rope.fx.show_line && !app.rope.fx.show_dust && !app.rope.show_marker;
    CHECK(same, "every custom value survives a restart");
    std::remove("rope_mode_test_settings.ini");
}

// Every pair of rope buttons, and the resting stick, must stay apart and on screen.
void test_touch_layout() {
    const float screens[][2] = {{844, 390}, {390, 844}, {667, 375}, {375, 667}, {915, 412}, {412, 915}, {1024, 768}, {768, 1024}};
    int bad = 0, layouts = 0;
    float smallest = 1e9f;
    for (const auto& wh : screens) for (float scale : {0.7f, 1.0f, 1.25f, 1.5f}) for (int left = 0; left < 2; ++left) for (int notch = 0; notch < 2; ++notch) {
        TouchInputAdapter t;
        const bool wide = wh[0] > wh[1];
        t.set_viewport(wh[0], wh[1]);
        t.set_controls_scale(scale);
        t.set_left_handed(left != 0);
        if (notch) wide ? t.set_safe_area(47.0f / wh[0], 47.0f / wh[0], 0, 21.0f / wh[1]) : t.set_safe_area(0, 0, 47.0f / wh[1], 34.0f / wh[1]);
        t.set_rope_mode(true);
        tc_draw_list_t list{};
        t.build_draw_list(&list);
        ++layouts;
        for (int i = 0; i < list.count; ++i) {
            const tc_draw_item_t& a = list.items[i];
            if (a.kind != TC_DRAW_BUTTON && a.kind != TC_DRAW_STICK_BASE) continue;
            if (a.kind == TC_DRAW_BUTTON) smallest = std::min(smallest, 2.0f * std::min(a.prx, a.pry));
            bool ok = a.px - a.prx > -0.5f && a.px + a.prx < wh[0] + 0.5f && a.py - a.pry > -0.5f && a.py + a.pry < wh[1] + 0.5f;
            for (int j = 0; j < i; ++j) {
                const tc_draw_item_t& b = list.items[j];
                if (b.kind != TC_DRAW_BUTTON && b.kind != TC_DRAW_STICK_BASE) continue;
                const float dx = std::fabs(a.px - b.px), dy = std::fabs(a.py - b.py);
                const bool round = a.shape == TC_SHAPE_CIRCLE && b.shape == TC_SHAPE_CIRCLE;
                ok = ok && (round ? std::hypot(dx, dy) > a.prx + b.prx : (dx > a.prx + b.prx - 0.5f || dy > a.pry + b.pry - 0.5f));
            }
            if (!ok) {
                ++bad;
                std::printf("  %.0fx%.0f size %.2f left %d notch %d: %s at %.0f,%.0f\n", wh[0], wh[1], scale, left, notch, a.label, a.px, a.py);
            }
        }
    }
    CHECK(bad == 0, "%d touch layouts: nothing overlaps or leaves the screen", layouts);
    CHECK(smallest >= 47.9f, "smallest button is %.0f dp", smallest);
}

void test_touch(SandboxApp& app) {
    const InputFrame none{};
    if (app.rope.active) app.toggle_rope_mode();
    app.rope.autopilot = false;
    app.rope.set_preset(RS_PRESET_RELAXED);
    app.touch_controls_enabled = true;
    app.ui_open = false;
    app.touch.set_viewport(844, 390);
    app.touch.set_safe_area(0, 0, 0, 0);
    app.select_weapon(WeaponId::Sniper); // Fires on release in the normal layout; Swing must not
    frames(app, none, 2);
    tc_draw_list_t before{};
    app.touch.build_draw_list(&before);
    const Vec3 home = app.player_char.feet_pos;

    float x = 0, y = 0;
    auto put = [&](TouchControlSlot s, int64_t id) { const bool ok = app.touch.slot_screen_center(s, x, y); return ok && app.touch.on_finger_down(id, x, y); };
    auto lift = [&](int64_t id) { app.touch.on_finger_up(id); };
    auto start = [&] {
        if (!app.rope.active) app.toggle_rope_mode();
        app.reset_player();
        app.ui_open = false;
        frames(app, none, 2);
        app.touch.on_finger_down(1, 0.15f, 0.7f);
        app.touch.on_finger_motion(1, 0.15f, 0.4f);
        frames(app, none, 6);
        put(TouchControlSlot::SwingJumpLeft, 5);
        frames(app, none, 10);
        lift(5);
        frames(app, none, 40);
        put(TouchControlSlot::Swing, 2);
        for (int i = 0; i < 120 && app.rope.state.phase != RS_SWING; ++i) frames(app, none, 1);
        return app.rope.state.phase == RS_SWING;
    };
    CHECK(start(), "stick, Jump and Swing by touch: hanging on the line");
    bool gone = true;
    for (TouchControlSlot s : {TouchControlSlot::Fire, TouchControlSlot::Ads, TouchControlSlot::Crouch, TouchControlSlot::Dash, TouchControlSlot::Weapon,
                               TouchControlSlot::Grapple, TouchControlSlot::Hud, TouchControlSlot::Reload}) gone = gone && !app.touch.slot_screen_center(s, x, y);
    CHECK(gone, "no weapon, aim, crouch, dash, grapple or reload button");

    app.touch.slot_screen_center(TouchControlSlot::Swing, x, y);
    float yaw = app.cam_yaw_rad;
    app.touch.on_finger_motion(2, x - 0.10f, y);
    frames(app, none, 1);
    CHECK(app.cam_yaw_rad - yaw > 0.2f && app.rope.state.phase == RS_SWING, "dragging from Swing looks around and keeps the line");
    yaw = app.cam_yaw_rad;
    app.touch.on_finger_down(3, 0.6f, 0.4f);
    app.touch.on_finger_motion(3, 0.7f, 0.4f);
    frames(app, none, 1);
    CHECK(yaw - app.cam_yaw_rad > 0.2f && app.rope.state.phase == RS_SWING && app.touch.active_finger_count() == 3, "a third finger looks around too");
    lift(3);
    lift(2);
    frames(app, none, 1);
    CHECK(app.rope.state.phase != RS_SWING, "lifting Swing lets go");

    for (TouchControlSlot j : {TouchControlSlot::SwingJump, TouchControlSlot::SwingJumpLeft}) {
        app.touch.clear_all();
        bool ok = start();
        frames(app, none, 12);
        uint32_t ev = 0;
        put(j, 6);
        for (int i = 0; i < 6; ++i) { frames(app, none, 1); ev |= app.rope.events; }
        ok = ok && (ev & RS_EVENT_JUMPED) && app.rope.state.jump_kind == RS_JUMP_LINE;
        CHECK(ok, "%s jumps off the line", touch_control_slot_name(j));
    }

    // Everything that takes the screen away must drop the line
    const struct { const char* name; std::function<void()> act, undo; } cuts[] = {
        {"touch cancel", [&] { app.touch.on_finger_cancel(2); }, [] {}},
        {"rotation", [&] { app.touch.set_viewport(390, 844); }, [&] { app.touch.set_viewport(844, 390); }},
        {"tab switch", [&] { app.on_enter_background(); }, [&] { app.on_enter_foreground(); }},
        {"menu", [&] { app.ui_open = true; frames(app, none, 3); app.ui_open = false; }, [] {}},
    };
    for (const auto& c : cuts) {
        app.touch.clear_all();
        const bool on = start();
        c.act();
        frames(app, none, 2);
        CHECK(on && app.rope.state.phase != RS_SWING, "%s lets go of the line", c.name);
        c.undo();
        frames(app, none, 1);
    }

    app.touch.clear_all();
    const bool first = app.rope.first_person;
    put(TouchControlSlot::View, 7);
    frames(app, none, 2);
    lift(7);
    CHECK(app.rope.first_person != first, "View switches the camera once");
    app.rope.first_person = first;
    put(TouchControlSlot::Reset, 7);
    frames(app, none, 2);
    lift(7);
    CHECK(app.rope.active && near(app.rope.feet, kRopeSpawn, 1.0f), "Restart goes back to the terrace");

    start();
    put(TouchControlSlot::Mode, 7);
    const int shots = app.aim_stats.shots_fired;
    frames(app, none, 3);
    tc_draw_list_t after{};
    app.touch.build_draw_list(&after);
    bool same = after.count == before.count;
    for (int i = 0; same && i < after.count; ++i)
        same = after.items[i].px == before.items[i].px && after.items[i].py == before.items[i].py && after.items[i].active == before.items[i].active &&
               std::strcmp(after.items[i].label, before.items[i].label) == 0;
    CHECK(!app.rope.active && !app.pogo.active && app.touch.active_finger_count() == 0 && same, "Exit brings the normal layout back with nothing held");
    CHECK(near(app.player_char.feet_pos, home, 0.3f) && app.aim_stats.shots_fired == shots, "and the player stands where they left, without a shot");
    app.select_weapon(WeaponId::AutoRifle);
    app.touch_controls_enabled = false;
}

void test_far_from_gym(const SandboxApp& app) {
    // The gap from the southernmost gym or playground geometry to the district's north edge. Full fog starts at 340 m, so
    // the district may be faintly visible from the playground's south edge. That is accepted; much closer is not.
    MeshData district;
    add_rope_district(district);
    const auto& all = app.gym.static_mesh.vertices;
    const auto same = [](const GymVertex& a, const GymVertex& b) { return std::equal(a.pos, a.pos + 3, b.pos); };
    const auto start = std::search(all.begin(), all.end(), district.vertices.begin(), district.vertices.end(), same);
    CHECK(start != all.begin() && start != all.end(), "the district comes after the gym and the playground in the mesh");
    float south = 1e9f, north = -1e9f;
    for (auto v = all.begin(); v != start; ++v) south = std::min(south, v->pos[1]);
    for (const GymVertex& v : district.vertices) north = std::max(north, v.pos[1]);
    CHECK(south - north > 250.0f, "district is %.1f m from the gym and the playground (y %.1f to %.1f)", south - north, south, north);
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
    test_touch_layout();
    test_swinging(app);
    test_controls(app);
    test_jumps(app);
    test_effects(app);
    test_character(app);
    test_touch(app);
    test_isolation(app);
    test_settings(app);
    std::printf("Rope mode: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
