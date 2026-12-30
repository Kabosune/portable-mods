// Headless integration test for mods/aim-assist and the Smart Pistol: the real SandboxApp + Jolt world, scripted
// controller, touch and mouse input. Prints the numbers of a pass across a dummy with the assist on and off, and of a lock and its burst.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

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

constexpr float kFpsList[] = {30.0f, 60.0f, 120.0f, 240.0f};

void run(SandboxApp& a, float sec, float fps, const InputFrame& in, const std::function<void()>& each = {}) {
    const int frames = static_cast<int>(sec * fps + 0.5f);
    for (int i = 0; i < frames; ++i) {
        a.step_frame(in, 1.0f / fps);
        if (each) each();
    }
}

InputFrame stick(float look_x, float look_y = 0.0f, float move_x = 0.0f) {
    InputFrame in;
    in.look_stick_x = look_x;
    in.look_stick_y = look_y;
    in.left_stick_x = in.move_right = move_x;
    in.analog_move_active = move_x != 0.0f;
    return in;
}

// Degrees from the crosshair to a point: + = the point is to the right / above
float off_x(const SandboxApp& a, Vec3 p) {
    const Vec3 d = p - a.eye_position(), f = a.current_shot_dir();
    float deg = (std::atan2(d.x, d.y) - std::atan2(f.x, f.y)) * kRadToDeg;
    return std::remainder(deg, 360.0f);
}

void aim_at(SandboxApp& a, Vec3 p, float right_deg = 0.0f) {
    const Vec3 d = p - a.eye_position();
    a.cam_yaw_rad = -std::atan2(d.x, d.y) - right_deg * kDegToRad;
    a.cam_pitch_rad = std::atan2(d.z, std::hypot(d.x, d.y));
    fa_reset_state(&a.fa_state);
    a.fa_out = {};
}

// One standing dummy in the 10 m row, gun up, stick in use, aim `right_deg` off its chest
void scene(SandboxApp& a, WeaponId gun, float right_deg, DummyPattern pattern = DummyPattern::Static, int rows = 1, int per_row = 1) {
    a.teleport(TeleportId::AimingRange);
    a.dummies.cfg.pattern = pattern;
    a.dummies.cfg.max_hp = 100.0f;
    a.dummies.row_mask = rows;
    a.dummies.per_row = per_row;
    a.dummies.rebuild();
    if (gun != a.current_weapon) a.select_weapon(gun);
    if (a.weapon().gun >= 0) a.pilot.st[a.weapon().gun].ammo = pg_gun_get(a.weapon().gun)->clip_size;
    a.cam_yaw_rad = kPi; // look away while the gun comes up
    run(a, 1.5f, 120.0f, stick(0.0f));
    run(a, 0.05f, 120.0f, stick(0.3f)); // the stick is the device in use
    aim_at(a, a.dummies.dummies[0].zone_aim_point(DummyZone::UpperBody), right_deg);
    a.assist.reset();
    a.assist.st.device = ASST_STICK;
}

struct Pass { float sec = 0.0f, on_sec = 0.0f, most_turn = 0.0f; };
// Steady stick from 8 degrees left of the dummy to 8 degrees right of it
Pass pass_across(SandboxApp& a, float strength, float fps) {
    a.assist.enabled = strength > 0.0f;
    a.assist.strength = strength;
    scene(a, WeaponId::AutoRifle, -8.0f);
    run(a, 0.5f, fps, stick(0.0f)); // everything settled
    Pass p;
    const Vec3 chest = a.dummies.dummies[0].zone_aim_point(DummyZone::UpperBody);
    while (off_x(a, chest) > -8.0f && p.sec < 10.0f) {
        const float before = a.cam_yaw_rad;
        a.step_frame(stick(0.3f), 1.0f / fps);
        p.sec += 1.0f / fps;
        if (std::fabs(off_x(a, chest)) < 1.3f) p.on_sec += 1.0f / fps; // chest box
        p.most_turn = std::max(p.most_turn, std::fabs(a.cam_yaw_rad - before) * kRadToDeg * fps);
    }
    return p;
}

void test_pass(SandboxApp& a) {
    Pass ref{};
    for (const float fps : kFpsList) {
        const Pass off = pass_across(a, 0.0f, fps), on = pass_across(a, 1.0f, fps), half = pass_across(a, 0.5f, fps);
        std::printf("       pass at %.0f fps: off %.3f s (%.3f on the chest), half %.3f s, on %.3f s (%.3f on the chest)\n", fps, off.sec, off.on_sec, half.sec, on.sec, on.on_sec);
        CHECK_F(on.on_sec > 1.3f * off.on_sec && on.sec > half.sec && half.sec > off.sec, "the assist holds the aim on the dummy longer at %.0f fps (%.2fx)", fps, on.on_sec / off.on_sec);
        CHECK_F(on.most_turn < off.most_turn + 0.5f, "and never turns faster than the stick (%.1f, %.1f deg/s)", on.most_turn, off.most_turn);
        if (fps == 30.0f) ref = on;
        CHECK_F(std::fabs(on.sec - ref.sec) < 0.05f, "the same pass at %.0f fps (%.3f s, %.3f s)", fps, on.sec, ref.sec);
    }
}

// The dummy strafes; the player holds the move stick only
void test_follow(SandboxApp& a) {
    float left[2] = {};
    for (int on = 0; on < 2; ++on) {
        a.assist.enabled = on != 0;
        a.assist.strength = 1.0f;
        scene(a, WeaponId::AutoRifle, 0.0f, DummyPattern::StrafeADAD);
        const Vec3 start = a.dummies.dummies[0].feet_pos();
        float lag = 0.0f, moved = 0.0f;
        const float yaw0 = a.cam_yaw_rad;
        run(a, 0.25f, 120.0f, stick(0.0f, 0.0f, 0.2f), [&] {
            lag = std::max(lag, std::fabs(off_x(a, a.dummies.dummies[0].zone_aim_point(DummyZone::UpperBody))));
            moved = std::max(moved, std::fabs(a.dummies.dummies[0].feet_pos().x - start.x));
        });
        left[on] = lag;
        std::printf("       follow %s: the dummy moved %.2f m, the view turned %.2f deg, most error %.2f deg\n", on ? "on" : "off", moved, -(a.cam_yaw_rad - yaw0) * kRadToDeg, lag);
    }
    CHECK_F(left[1] < 0.75f * left[0], "the view follows part of the motion (%.2f deg behind, %.2f without)", left[1], left[0]);
}

void test_pull(SandboxApp& a) {
    for (const float fps : kFpsList) {
        for (const int gun : {PG_R201, PG_CAR}) {
            a.assist.enabled = true;
            a.assist.strength = 1.0f;
            scene(a, pilot_weapon(gun), 2.5f);
            const Vec3 chest = a.dummies.dummies[0].zone_aim_point(DummyZone::UpperBody);
            const float d = length(chest - a.eye_position()), start = std::fabs(off_x(a, chest));
            InputFrame in = stick(0.0f);
            in.ads_held = true;
            float pulled = 0.0f; // the drift of an aimed SMG is not part of it
            run(a, 0.6f, fps, in, [&] { pulled += a.assist.out.pull_deg[0]; });
            const float end = start - std::fabs(pulled), want = start * (gun == PG_CAR ? 0.5f : 1.0f / std::min(4.0f, d * std::tan(7.0f * kDegToRad) / (11.0f * kInch)));
            CHECK_F(std::fabs(end - want) < 0.1f, "%s: aiming closes %.2f deg to %.2f at %.0f fps (%.2f by the rules)", pg_gun_get(gun)->name, start, end, fps, want);
        }
    }
}

// Same mouse and gyro-like movement with the assist on and off: not a hair of difference
void test_other_devices(SandboxApp& a) {
    float yaw[2] = {}, pitch[2] = {};
    for (int on = 0; on < 2; ++on) {
        a.assist.enabled = on != 0;
        a.assist.strength = 1.0f;
        scene(a, WeaponId::AutoRifle, -6.0f, DummyPattern::StrafeADAD);
        InputFrame in = stick(0.0f, 0.0f, 0.5f);
        in.mouse_dx = 14.0f;
        in.mouse_dy = 1.0f;
        run(a, 0.05f, 60.0f, in);
        in.mouse_dx = 2.0f;
        run(a, 1.0f, 60.0f, in);
        yaw[on] = a.cam_yaw_rad;
        pitch[on] = a.cam_pitch_rad;
        CHECK_F(!on || !a.assist.out.active, "the assist is off for the mouse (%d)", a.assist.out.active);
    }
    CHECK_F(yaw[0] == yaw[1] && pitch[0] == pitch[1], "the mouse turns the view the same with assist on and off (%f %f)", yaw[0], yaw[1]);
}

// Turns by a real finger on the touch screen, by mouse counts or by trackpad-like input: `deg_s` before any assist
struct Pointer {
    SandboxApp& a;
    int   dev;
    float x = 0.0f;
    Pointer(SandboxApp& app, int device) : a(app), dev(device) {
        a.touch_controls_enabled = dev == ASST_TOUCH;
        a.touch.set_viewport(844, 390);
        a.touch.clear_all();
        put(0.75f);
    }
    ~Pointer() { lift(); a.touch_controls_enabled = false; }
    void put(float at) { x = at; if (dev == ASST_TOUCH) a.touch.on_finger_down(1, x, 0.35f); }
    void lift() { if (dev == ASST_TOUCH) a.touch.on_finger_up(1); }
    void step(float deg_s, float dt, InputFrame in = {}) {
        if (dev == ASST_TOUCH) {
            const float dx = deg_s * dt / a.touch.look_sensitivity() * 390.0f / 844.0f;
            if (dx != 0.0f) a.touch.on_finger_motion(1, x += dx, 0.35f);
        } else {
            in.mouse_dx = deg_s * dt / a.mouse_sens_deg_per_px;
        }
        a.step_frame(in, dt);
    }
};

struct Swipe { float on_sec = 0.0f, sec = 0.0f, end = 0.0f; };
// From `from` degrees beside the dummy at a steady speed for `sec` seconds, or until 8 degrees behind it when sec is 0
Swipe swipe(SandboxApp& a, int dev, bool assist, float fps, float from, float deg_s, float sec) {
    a.assist.enabled = true;
    a.assist.strength = 1.0f;
    a.assist.devices.on[dev] = assist;
    scene(a, WeaponId::AutoRifle, -from);
    a.assist.reset();
    Pointer finger(a, dev);
    const Vec3 chest = a.dummies.dummies[0].zone_aim_point(DummyZone::UpperBody);
    Swipe s;
    while (sec > 0.0f ? s.sec < sec - 1e-4f : off_x(a, chest) > -8.0f && s.sec < 5.0f) {
        finger.step(deg_s, 1.0f / fps);
        s.sec += 1.0f / fps;
        if (std::fabs(off_x(a, chest)) < 1.3f) s.on_sec += 1.0f / fps;
    }
    finger.step(0.0f, 1.0f / fps); // the touch controls smooth a little
    s.end = off_x(a, chest);
    return s;
}

void test_touch_and_mouse(SandboxApp& a) {
    for (const int dev : {ASST_TOUCH, ASST_MOUSE}) {
        const char* name = asst_device_name(dev);
        float ref = 0.0f;
        for (const float fps : kFpsList) {
            const Swipe off = swipe(a, dev, false, fps, 8.0f, 24.0f, 0.0f), on = swipe(a, dev, true, fps, 8.0f, 24.0f, 0.0f);
            std::printf("       %s, slow pass at %.0f fps: off %.3f s (%.3f on the chest), on %.3f s (%.3f on the chest)\n", name, fps, off.sec, off.on_sec, on.sec, on.on_sec);
            CHECK_F(on.sec > off.sec + (dev == ASST_TOUCH ? 0.08f : 0.04f), "%s: the pass takes longer at %.0f fps (%.3f, %.3f s)", name, fps, on.sec, off.sec);
            if (fps == 30.0f) ref = on.sec;
            CHECK_F(std::fabs(on.sec - ref) < 0.05f, "%s: the same pass at %.0f fps (%.3f, %.3f s)", name, fps, on.sec, ref);
            const Swipe foff = swipe(a, dev, false, fps, 15.0f, 300.0f, 0.1f), fon = swipe(a, dev, true, fps, 15.0f, 300.0f, 0.1f);
            CHECK_F(foff.end == fon.end && foff.end < -10.0f, "%s: a flick across ends at the same place at %.0f fps (%.3f, %.3f deg)", name, fps, fon.end, foff.end);

            // Strafing dummy: walking beside it, then hands off; how far behind is the aim?
            float lag[2] = {}, let_go = 0.0f;
            for (int k = 0; k < 2; ++k) {
                a.assist.devices.on[dev] = k != 0;
                scene(a, WeaponId::AutoRifle, 0.0f, DummyPattern::StrafeADAD);
                Pointer finger(a, dev);
                for (int i = 0; i < static_cast<int>(0.25f * fps); ++i) {
                    finger.step(i % 2 ? 3.0f : -3.0f, 1.0f / fps);
                    lag[k] = std::max(lag[k], std::fabs(off_x(a, a.dummies.dummies[0].zone_aim_point(DummyZone::UpperBody))));
                }
                finger.lift();
                for (int i = 0; i < static_cast<int>(0.2f * fps); ++i) finger.step(0.0f, 1.0f / fps);
                const float yaw = a.cam_yaw_rad;
                for (int i = 0; i < static_cast<int>(0.3f * fps); ++i) finger.step(0.0f, 1.0f / fps);
                let_go = std::max(let_go, std::fabs(a.cam_yaw_rad - yaw));
            }
            std::printf("       %s, strafing dummy at %.0f fps: off %.2f deg behind, on %.2f\n", name, fps, lag[0], lag[1]);
            CHECK_F(lag[1] < (dev == ASST_TOUCH ? 0.75f : 0.9f) * lag[0] && let_go == 0.0f, "%s: follows a strafe at %.0f fps, and nothing moves after letting go (%f)", name, fps, let_go);

            // Aiming down sights, 2.5 degrees beside the chest
            a.assist.devices.on[dev] = true;
            scene(a, pilot_weapon(PG_R201), 2.5f);
            {
                Pointer finger(a, dev);
                InputFrame in;
                in.ads_held = true;
                const Vec3 chest = a.dummies.dummies[0].zone_aim_point(DummyZone::UpperBody);
                finger.step(3.0f, 1.0f / fps);
                for (int i = 0; i < static_cast<int>(0.6f * fps); ++i) finger.step(0.0f, 1.0f / fps, in);
                CHECK_F(std::fabs(off_x(a, chest)) < (dev == ASST_TOUCH ? 1.1f : 1.6f) && std::fabs(off_x(a, chest)) > 0.4f, "%s: aiming leaves %.2f of 2.5 deg at %.0f fps", name, std::fabs(off_x(a, chest)), fps);
            }
        }
        // free-aim's loose reticle and heavy camera
        a.fa_force_original_aim = false;
        fa_profile_apply_preset(&a.fa_bank, FA_PRESET_WEIGHTY);
        const Swipe off = swipe(a, dev, false, 120.0f, 8.0f, 24.0f, 0.0f), on = swipe(a, dev, true, 120.0f, 8.0f, 24.0f, 0.0f);
        CHECK_F(on.sec > off.sec + 0.03f, "%s with free-aim: %.3f s, %.3f without assist", name, on.sec, off.sec);
        a.fa_force_original_aim = true;
        a.assist.devices = AssistDevices{};
    }
    // Stick, touch, stick again on one target: always assisted, no jump. A mouse without assist pauses the stick, with it not
    for (int mouse = 0; mouse < 2; ++mouse) {
        a.assist.devices.on[ASST_MOUSE] = mouse != 0;
        scene(a, WeaponId::AutoRifle, 0.0f);
        run(a, 0.1f, 60.0f, stick(0.05f));
        float most = 0.0f, yaw = a.cam_yaw_rad;
        {
            Pointer finger(a, ASST_TOUCH);
            for (int i = 0; i < 6; ++i) { finger.step(5.0f, 1.0f / 60.0f); most = std::max(most, std::fabs(a.cam_yaw_rad - yaw) * kRadToDeg); yaw = a.cam_yaw_rad; }
            CHECK_F(a.assist.out.device == ASST_TOUCH && a.assist.out.active && a.assist.last_used == ASST_TOUCH, "touch takes over (%d)", a.assist.out.device);
        }
        a.step_frame(stick(0.3f), 1.0f / 60.0f);
        CHECK_F(a.assist.out.device == ASST_STICK && a.assist.out.active && most < 0.2f, "and the stick takes it back at once, largest step %.3f deg", most);
        { Pointer hand(a, ASST_MOUSE); for (int i = 0; i < 6; ++i) hand.step(i % 2 ? 60.0f : -60.0f, 1.0f / 60.0f); }
        run(a, 0.1f, 60.0f, stick(0.3f));
        CHECK_F(a.assist.out.active == mouse, "after the mouse the stick's assist is %s", mouse ? "still there" : "paused");
    }
    a.assist.devices = AssistDevices{};
}

void test_walls_and_modes(SandboxApp& a) {
    a.assist.enabled = true;
    scene(a, WeaponId::AutoRifle, 0.0f);
    run(a, 0.05f, 120.0f, stick(0.2f));
    CHECK_F(a.assist.out.target == 0, "in the open the dummy is a target (%d)", a.assist.out.target);
    // The same dummy under the floor: the ground is in the way
    const Vec3 feet = a.dummies.dummies[0].feet_pos();
    a.dummies.dummies[0].debug_set_state(feet - Vec3{0.0f, 0.0f, 4.0f}, 0.0f);
    a.dummies.dummies[0].cfg.enabled = true;
    aim_at(a, a.dummies.dummies[0].zone_aim_point(DummyZone::UpperBody));
    const std::vector<AimTarget> hidden = a.aim_targets();
    CHECK_F(hidden.size() == 1 && !hidden[0].center_clear && !hidden[0].chest_clear, "behind solid ground it is not clear (%zu)", hidden.size());
}

// free-aim's loose reticle and weighty-aim's boost with the assist: it still reaches the target and nothing jumps
void test_with_free_aim(SandboxApp& a) {
    a.fa_force_original_aim = false;
    for (int preset = 0; preset < 2; ++preset) {
        fa_profile_apply_preset(&a.fa_bank, preset ? FA_PRESET_WEIGHTY : FA_PRESET_CLASSIC);
        const Pass off = pass_across(a, 0.0f, 120.0f), on = pass_across(a, 1.0f, 120.0f);
        CHECK_F(on.on_sec > 1.25f * off.on_sec && on.most_turn < off.most_turn + 0.5f, "%s: %.3f s on the chest, %.3f without", preset ? "free-aim" : "fixed reticle", on.on_sec, off.on_sec);
    }
    // The follow turns the camera, not the reticle inside free-aim's zone
    a.assist.strength = 1.0f;
    scene(a, WeaponId::AutoRifle, 0.0f, DummyPattern::StrafeADAD);
    float reticle = 0.0f, turned = 0.0f;
    run(a, 0.25f, 120.0f, stick(0.0f, 0.0f, 0.2f), [&] { reticle = std::max(reticle, std::fabs(a.fa_out.reticle_deg[0])); turned += std::fabs(a.assist.out.turn_deg[0]); });
    CHECK_F(turned > 0.5f && reticle < 0.2f, "following turned %.2f deg and left the reticle at %.2f", turned, reticle);
    a.fa_force_original_aim = true;
}

void test_smart_pistol(SandboxApp& a) {
    const WeaponId id = pilot_weapon(PG_SMART_PISTOL);
    a.assist.enabled = false;
    for (const float fps : kFpsList) {
        scene(a, id, 6.0f);
        const float need = static_cast<float>(sl_locks_needed(&a.smart.cfg, 100.0f, 0));
        sl_clear(&a.smart.st);
        float t = 0.0f, full = -1.0f;
        while (t < 6.0f && full < 0.0f) {
            a.step_frame(stick(0.0f), 1.0f / fps);
            t += 1.0f / fps;
            if (a.smart.st.count > 0 && a.smart.st.lock[0].progress >= need - 1e-3f) full = t;
        }
        const float dist = a.smart.st.count ? a.smart.st.lock[0].distance : 0.0f, want = need * sl_lock_sec(&a.smart.cfg, dist, 0);
        CHECK_F(full > 0.0f && std::fabs(full - want) < 1.0f / fps + 0.02f, "%.0f locks at %.1f m after %.2f s at %.0f fps (%.2f by the rules)", need, dist, full, fps, want);

        // One pull: every lock is a shot, 0.125 s apart, and all of them hit although the crosshair is 6 degrees off
        InputFrame in = stick(0.0f);
        in.fire_held = in.fire_pressed = true;
        std::vector<float> at;
        for (int i = 0; i < static_cast<int>(1.0f * fps); ++i) {
            a.step_frame(in, 1.0f / fps);
            for (int s = 0; s < a.pilot.out.shot_count; ++s) at.push_back(static_cast<float>(i) / fps + a.pilot.out.shots[s].time_sec);
            in.fire_held = in.fire_pressed = false;
        }
        const DummyStats ds = a.dummies.aggregate_stats();
        const float gap = at.size() > 1 ? (at.back() - at.front()) / static_cast<float>(at.size() - 1) : 0.0f;
        CHECK_F(at.size() == static_cast<size_t>(need) && std::fabs(gap - 0.125f) < 0.002f, "the burst is %zu shots, %.3f s apart at %.0f fps", at.size(), gap, fps);
        CHECK_F(ds.total_hits() == static_cast<int>(need) && ds.kills == 1, "%d hits, %d kill, %.0f damage", ds.total_hits(), ds.kills, ds.damage);
        CHECK_F(a.pilot_state().ammo == 12 - static_cast<int>(need) && a.smart.st.count == 0, "%d rounds left, the locks are gone (%d)", a.pilot_state().ammo, a.smart.st.count);
    }

    // No lock: one normal shot
    scene(a, id, 90.0f);
    InputFrame in = stick(0.0f);
    in.fire_held = in.fire_pressed = true;
    a.step_frame(in, 1.0f / 60.0f);
    run(a, 0.5f, 60.0f, stick(0.0f));
    CHECK_F(a.pilot_state().ammo == 11, "without a lock one pull is one shot (%d left)", a.pilot_state().ammo);

    // Two dummies, one burst: the first gets all of its shots, then the other
    scene(a, id, 0.0f, DummyPattern::Static, 2, 3); // 25 m row, three lanes
    a.dummies.dummies[1].cfg.lane_x = a.dummies.dummies[0].cfg.lane_x + 2.0f;
    a.dummies.dummies[1].reset();
    aim_at(a, a.dummies.dummies[0].zone_aim_point(DummyZone::UpperBody));
    float most = 0.0f;
    run(a, 8.0f, 60.0f, stick(0.0f), [&] { most = std::max(most, static_cast<float>(sl_shots(&a.smart.cfg, &a.smart.st))); });
    CHECK_F(a.smart.st.count >= 2 && most >= 6.0f, "%d targets, %.0f shots ready", a.smart.st.count, most);
    a.step_frame(in, 1.0f / 60.0f);
    run(a, 1.5f, 60.0f, stick(0.0f));
    CHECK_F(a.dummies.aggregate_stats().kills == 2, "one burst brings down both (%d)", a.dummies.aggregate_stats().kills);

    // Looking away, reloading and swapping drop the locks
    scene(a, id, 0.0f);
    run(a, 1.0f, 60.0f, stick(0.0f));
    CHECK_F(a.smart.st.count == 1 && a.smart.st.lock[0].progress > 0.5f, "locking (%d)", a.smart.st.count);
    a.pilot.st[PG_SMART_PISTOL].ammo = 5;
    a.pilot.reload_asked = true;
    run(a, 0.05f, 60.0f, stick(0.0f));
    CHECK_F(a.smart.st.count == 0, "a reload clears them (%d)", a.smart.st.count);
    a.select_weapon(WeaponId::AutoRifle);
}

// The duel bot is a target like the dummies, for the assist and for the Smart Pistol
void test_duel_bot(SandboxApp& a) {
    a.assist.enabled = true;
    a.assist.strength = 1.0f;
    a.select_weapon(pilot_weapon(PG_SMART_PISTOL));
    a.start_duel();
    int assisted = 0, locked = 0, clear = 0;
    for (int i = 0; i < 60 * 15 && (assisted == 0 || locked == 0); ++i) {
        const std::vector<AimTarget> t = a.aim_targets();
        if (t.size() == 1 && t[0].chest_clear) {
            clear++;
            a.cam_yaw_rad = -std::atan2(t[0].chest.x - a.eye_position().x, t[0].chest.y - a.eye_position().y);
            a.cam_pitch_rad = 0.0f;
        }
        a.step_frame(stick(0.2f), 1.0f / 60.0f);
        assisted += a.assist.out.target == kDuelBotTargetId;
        locked += a.smart.st.count > 0 && a.smart.st.lock[0].id == kDuelBotTargetId;
    }
    CHECK_F(clear > 0 && assisted > 0 && locked > 0, "the duel bot is assisted (%d) and locked (%d)", assisted, locked);
    a.stop_duel();
    a.select_weapon(WeaponId::AutoRifle);
}

void test_settings(SandboxApp& a) {
    a.assist.enabled = false;
    a.assist.strength = 0.4f;
    a.assist.overlay = true;
    SandboxSettings back{};
    const bool ok = deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), back);
    CHECK_F(ok && !back.aim_assist && std::fabs(back.aim_assist_strength - 0.4f) < 1e-4f && back.aim_assist_overlay, "settings are saved (%.2f)", back.aim_assist_strength);
    for (float strength : {0.99f, 1.01f, 6.25f, 10.0f}) {
        a.assist.strength = strength;
        SandboxSettings loaded{};
        const bool parsed = deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), loaded);
        a.apply_settings(loaded, false);
        CHECK_F(parsed && !a.assist.enabled && a.assist.strength == strength, "disabled assist retains %.2fx", strength);
    }
    CHECK_F(deserialize_sandbox_settings_ini("[weapon]\naim_assist_strength=20\n", back) && back.aim_assist_strength == 10.0f,
            "strength capped at %.2fx", back.aim_assist_strength);
    const SandboxSettings def{};
    CHECK_F(def.aim_assist && def.aim_assist_strength == 1.0f && !def.aim_assist_overlay, "on at normal strength by default, overlay off (%d)", def.aim_assist_overlay);
    a.apply_settings(def, false);

    // The devices: stick, touch and gyro on, the rest off. An old file that had the assist off turns every device off
    CHECK_F(a.titanfall_changes() == 0 && def.aim_assist_devices.on[ASST_STICK] && def.aim_assist_devices.on[ASST_TOUCH] && !def.aim_assist_devices.on[ASST_MOUSE] &&
            !def.aim_assist_devices.on[ASST_TRACKPAD] && def.aim_assist_devices.on[ASST_GYRO], "devices by default, %d changes", a.titanfall_changes());
    a.assist.devices.on[ASST_MOUSE] = true;
    a.assist.devices.on[ASST_TOUCH] = false;
    a.assist.devices.on[ASST_GYRO] = false;
    a.assist.devices.strength[ASST_GYRO] = 0.3f;
    SandboxSettings kept{};
    const bool read = deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), kept);
    CHECK_F(read && a.titanfall_changes() == 4 && kept.aim_assist_devices.changes(a.assist.devices) == 0, "device switches are counted (%d) and saved", a.titanfall_changes());
    a.reset_titanfall();
    CHECK_F(a.titanfall_changes() == 0 && a.assist.devices.changes(AssistDevices{}) == 0, "and reset (%d)", a.titanfall_changes());
    SandboxSettings old{};
    CHECK_F(deserialize_sandbox_settings_ini("[weapon]\naim_assist=0\naim_assist_strength=0.7\n", old) && !old.aim_assist && old.aim_assist_devices.changes(AssistDevices{}) == 0, "an old file loads (%.1f)", old.aim_assist_strength);
    a.apply_settings(old, false);
    scene(a, WeaponId::AutoRifle, 0.0f);
    { Pointer finger(a, ASST_TOUCH); for (int i = 0; i < 10; ++i) finger.step(5.0f, 1.0f / 60.0f); }
    CHECK_F(!a.assist.out.active && a.assist.out.target == -1 && a.assist.out.slow == 1.0f, "off in the old file is off for touch (%d)", a.assist.out.target);
    SandboxSettings bad{};
    deserialize_sandbox_settings_ini("aim_assist_touch=maybe\naim_assist_touch_strength=nan\naim_assist_mouse_strength=9\naim_assist_gyro=\n", bad);
    CHECK_F(bad.aim_assist_devices.on[ASST_TOUCH] && bad.aim_assist_devices.strength[ASST_TOUCH] == asst_device_usual(ASST_TOUCH) && bad.aim_assist_devices.strength[ASST_MOUSE] <= 1.0f && bad.aim_assist_devices.on[ASST_GYRO],
            "bad values fall back (%.2f)", bad.aim_assist_devices.strength[ASST_MOUSE]);
    a.apply_settings(def, false);
}

} // namespace

int main() {
    SandboxApp app;
    app.settings_autosave = false;
    app.adv_persist_to_disk = false;
    if (!app.init_headless()) {
        std::fprintf(stderr, "init_headless failed\n");
        return 1;
    }
    app.discs.cfg.enabled = false;
    test_pass(app);
    test_follow(app);
    test_pull(app);
    test_other_devices(app);
    test_touch_and_mouse(app);
    test_walls_and_modes(app);
    test_with_free_aim(app);
    test_smart_pistol(app);
    test_duel_bot(app);
    test_settings(app);
    std::printf("\naim_assist_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
