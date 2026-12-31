// Headless test of the movement lessons: every demo does what its title says, the judge gives the right reason for real
// key presses, and leaving a lesson puts everything back.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "lesson_ui.h"
#include "titanfall_ui.h"

#include "imgui.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

using namespace sb;

int g_pass = 0, g_fail = 0;
void check(bool ok, const char* what, const char* detail = "", int n = 0) {
    ok ? ++g_pass : ++g_fail;
    if (!ok) std::fprintf(stderr, "[FAIL] %s: %s (%d)\n", what, detail, n);
}

std::string saved(const SandboxApp& a) { return serialize_sandbox_settings_ini(a.capture_settings()); }

// ---- Demos

void test_demos(SandboxApp& a) {
    for (int i = 0; i < movement_lesson_count(); ++i) {
        const MovementLesson& l = movement_lesson(i);
        check(movement_lesson_index(l.key) == i, "found by its name", l.key);
        for (const int hz : {60, 120, 240}) {
            a.physics_tick_hz = hz;
            a.enter_lesson(i);
            for (int c = 0; c < l.clip_count; ++c) {
                const LessonVerdict& v = a.lesson.results[static_cast<size_t>(c)];
                const LessonRun& run = a.lesson.demos[static_cast<size_t>(c)];
                std::printf("  %-12s %3d Hz  %-30s %5.1f -> %5.1f m/s  %.1f s  %s\n", l.key, hz, l.clips[c].title, v.before, v.after, run.length_sec(), v.text.c_str());
                check(v.done && v.mistake == l.clips[c].expect, "the demo does what its title says", l.clips[c].title, hz);
                check(c == 0 || v.after < a.lesson.results[0].after - 0.3f, "the right way is faster", l.clips[c].title, hz);
                check(run.hz == hz && run.ticks.size() > 20, "recorded at the player's tick rate", l.clips[c].title, hz);
            }
            a.leave_lesson();
        }
    }
    a.physics_tick_hz = 120;
}

// LESSON_DUMP=<lesson> prints its runs and stops there, to plan a new one
int dump(SandboxApp& a, const char* key) {
    if (const char* hz = std::getenv("LESSON_HZ")) a.physics_tick_hz = std::atoi(hz);
    a.enter_lesson(movement_lesson_index(key));
    const char* every = std::getenv("LESSON_EVERY");
    for (size_t c = 0; c < a.lesson.demos.size(); ++c) {
        const LessonRun& r = a.lesson.demos[c];
        const LessonVerdict& v = a.lesson.results[c];
        std::printf("-- %s: %s %.1f -> %.1f, key tick %d\n", a.lesson.lesson().clips[c].title, v.text.c_str(), v.before, v.after, v.key_tick);
        for (int t = 0; t <= r.last(); ++t) {
            const LessonTick& k = r.ticks[static_cast<size_t>(t)];
            if (t % (every ? std::atoi(every) : r.hz / 10) != 0 && !k.events) continue;
            std::printf("%3d  %7.2f %7.2f %5.2f  v %6.2f %6.2f %6.2f = %5.2f  yaw %5.2f  %s%s%s ev %x\n", t, k.feet.x, k.feet.y, k.feet.z, k.vel.x, k.vel.y, k.vel.z,
                        k.speed(), k.yaw, k.on_ground ? "ground " : "", k.wall ? "wall " : "", k.low ? "low " : "", k.events);
        }
    }
    return 0;
}

// ---- Tries, with real key events

struct Player {
    SandboxApp& a;
    float dt = 1.0f / 120.0f;
    bool  was[512] = {};
    void key(int sc, bool down) {
        const_cast<bool*>(SDL_GetKeyboardState(nullptr))[sc] = down; // no window here, so nothing else writes it
        if (down != was[sc]) {
            SDL_Event e{};
            e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            e.key.scancode = static_cast<SDL_Scancode>(sc);
            e.key.down = down;
            e.key.timestamp = ++stamp;
            a.input.process_event(e, true, false);
        }
        was[sc] = down;
    }
    uint64_t stamp = 1;
    bool     roll  = false; // jump goes down first when both do in one frame
    void frames(int n) { while (n-- > 0) a.step_frame(dt, true); }
    // Goes, waits for the wall, then presses each key this long after it (seconds of the game). < 0 = before the wall, as seen in the demo
    LessonMistake attempt(float jump_at, float crouch_at, bool toggle = false) {
        LessonMode& m = a.lesson;
        const int jump = a.input.bindings.jump, crouch = a.input.bindings.crouch;
        frames(4);
        const float wall = m.demos[0].since(LE_JUMP) >= 0.0f ? static_cast<float>(m.demos[0].find(LE_WALL)) / static_cast<float>(m.demos[0].hz) : 0.0f;
        key(jump, true);
        frames(2);
        check(m.running, "jump starts a try");
        const int before = m.tries;
        for (int i = 0; i < 20000 && m.tries == before; ++i) {
            const int   hit = m.attempt.find(LE_WALL);
            const float t   = hit >= 0 ? m.attempt.since(LE_WALL) - 1.0f / static_cast<float>(m.attempt.hz) : m.attempt.length_sec() - wall - 0.0001f;
            const bool  can = hit >= 0;
            const bool  j = m.attempt.length_sec() < 0.08f || (jump_at < 90.0f && t >= jump_at && (can || jump_at < 0.0f) && t < jump_at + 0.2f);
            const bool  c = crouch_at < 90.0f && t >= crouch_at && (can || crouch_at < 0.0f) && (t < crouch_at + (toggle ? 0.02f : 0.4f));
            key(crouch, c); // crouch first in the frame: together
            key(jump, j);
            frames(1);
        }
        return ended();
    }
    LessonMistake play(LessonScript script) {
        LessonMode& m = a.lesson;
        const ControlBindings& b = a.input.bindings;
        frames(4);
        const int before = m.tries;
        for (int i = 0; i < 20000 && m.tries == before; ++i) {
            LessonInput in;
            script(m.attempt, in);
            if (m.attempt.length_sec() < 0.08f) in.jump = true;
            a.cam_yaw_rad   = m.lesson().yaw + in.yaw;
            a.cam_pitch_rad = in.pitch;
            key(b.move_forward, in.forward > 0.5f);
            key(b.move_back, in.forward < -0.5f);
            key(b.move_right, in.right > 0.5f);
            key(b.move_left, in.right < -0.5f);
            if (roll) key(b.jump, in.jump);
            key(b.crouch, in.crouch);
            key(b.grapple, in.grapple);
            key(b.jump, in.jump);
            frames(1);
        }
        key(b.grapple, false);
        for (const int k : {b.move_forward, b.move_back, b.move_right, b.move_left}) key(k, false);
        return ended();
    }
    LessonMistake ended() {
        LessonMode& m = a.lesson;
        const LessonMistake got = m.result.mistake;
        check(m.result.done && !m.result.text.empty() && (m.result.good() || !m.result.tip.empty()), "says what happened", m.result.text.c_str());
        key(a.input.bindings.crouch, false);
        key(a.input.bindings.jump, false);
        for (int i = 0; i < 4000 && m.running; ++i) frames(1);
        frames(2);
        check(!m.running, "ready for the next try");
        return got;
    }
};

// Every clip again as a player would do it, on the try page, with real key events: the same reasons come out. Plus the
// reasons no clip shows
void test_by_hand(SandboxApp& a) {
    const struct { const char* key; LessonScript play; LessonMistake want; const char* name; } kMore[] = {
        {"wall-chain", [](const LessonRun& run, LessonInput& in) { if (run.since(LE_WALL) > 0.1f) in.right = -1.0f, in.forward = 0.0f; }, LessonMistake::NoJump, "steering off the wall"},
        {"slide-hop", [](const LessonRun& run, LessonInput& in) { const float t = run.length_sec(); in.jump = t > 0.6f && t < 0.7f; }, LessonMistake::TooEarly, "jump in the air"},
        {"slide-hop", [](const LessonRun& run, LessonInput& in) { in.crouch = run.length_sec() > 0.5f; }, LessonMistake::NoJump, "no jump"},
        {"edge-boost", [](const LessonRun& run, LessonInput& in) { const float s = run.since(LE_WALL_LOST); in.jump = s > 0.1f && s < 0.2f; }, LessonMistake::None, "jump alone does it"},
        {"edge-boost", [](const LessonRun&, LessonInput&) {}, LessonMistake::NoJump, "no jump at all"},
        {"edge-boost", [](const LessonRun& run, LessonInput& in) { in.crouch = run.since(LE_WALL) > 0.2f; }, LessonMistake::CrouchFirst, "crouch far too early"},
        {"slingshot", [](const LessonRun&, LessonInput&) {}, LessonMistake::NoHook, "no hook"},
        {"superglide", [](const LessonRun&, LessonInput&) {}, LessonMistake::NoJump, "no jump on the ledge"},
        {"superglide", [](const LessonRun& run, LessonInput& in) { const float s = run.since(LE_MANTLE); in.jump = s > 0.05f && s < 0.2f; }, LessonMistake::JumpOnly, "jump only"},
        {"superglide", [](const LessonRun&, LessonInput& in) { in.forward = -1.0f; }, LessonMistake::NoMantle, "away from the ledge"},
        {"slingshot", [](const LessonRun& run, LessonInput& in) { const float t = run.length_sec(); in.grapple = t > 0.3f && t < 0.4f; in.pitch = -0.3f; }, LessonMistake::NoHook, "a hook in the floor"},
        {"tap-strafe", [](const LessonRun& run, LessonInput& in) { const float t = run.length_sec(); in.yaw = -0.5f * kPi; in.forward = t < 0.05f || t > 0.3f ? 1.0f : 0.0f; }, LessonMistake::FewTaps, "one tap"},
        {"tap-strafe", [](const LessonRun& run, LessonInput& in) { const float t = run.length_sec(); in.forward = t < 0.05f || (t > 0.1f && t < 0.15f) || t > 0.2f ? 1.0f : 0.0f; }, LessonMistake::FewTaps, "taps without looking"},
        {"tap-strafe", [](const LessonRun& run, LessonInput& in) { movement_lesson(movement_lesson_index("tap-strafe")).clips[0].play(run, in); in.yaw = -in.yaw; }, LessonMistake::None, "a corner to the left"},
        {"wall-bounce", [](const LessonRun&, LessonInput&) {}, LessonMistake::NoJump, "climbs and drops"},
        {"wall-bounce", [](const LessonRun&, LessonInput& in) { in.forward = -1.0f; in.yaw = -1.0f; }, LessonMistake::NoWall, "looks away"},
        {"wall-bounce", [](const LessonRun& run, LessonInput& in) { const float s = run.since(LE_WALL); in.jump = s > 0.35f && s < 0.45f; if (s > 0.3f) in.forward = 0.0f; }, LessonMistake::None, "a later jump"},
        {"wall-bounce", [](const LessonRun& run, LessonInput& in) { const float t = run.length_sec(), s = run.since(LE_WALL); in.jump = (t > 0.14f && t < 0.17f) || (s > 0.1f && s < 0.2f); if (s > 0.05f) in.forward = 0.0f; }, LessonMistake::None, "an early press first, then right"},
        {"slingshot", [](const LessonRun& run, LessonInput& in) { movement_lesson(movement_lesson_index("slingshot")).clips[0].play(run, in); const float s = run.since(LE_HOOK); in.crouch = s > 0.8f; }, LessonMistake::TooEarly, "crouch lets go early"},
    };
    a.input.bindings.crouch_toggle = false;
    for (int i = 0; i < movement_lesson_count(); ++i) {
        const MovementLesson& l = movement_lesson(i);
        for (const float fps : {60.0f, 120.0f, 240.0f}) {
            a.enter_lesson(i);
            a.lesson.practice_speed = fps == 120.0f || (l.window_ms[1] <= 0.0f && fps < 120.0f) ? 0.25f : 1.0f; // one step apart needs a frame per step
            a.lesson_go_to(a.lesson.pages() - 1);
            Player p{a};
            p.dt = 1.0f / fps;
            int good = 1;
            for (const auto& m : kMore) good += std::strcmp(m.key, l.key) == 0 && m.want == LessonMistake::None;
            for (int c = 0; c < l.clip_count; ++c) {
                const LessonMistake got = p.play(l.clips[c].play);
                check(got == l.clips[c].expect, l.clips[c].title, a.lesson.result.text.c_str(), static_cast<int>(fps));
            }
            for (const auto& m : kMore)
                if (std::strcmp(m.key, l.key) == 0) {
                    const LessonMistake got = p.play(m.play);
                    check(got == m.want, m.name, a.lesson.result.text.c_str(), static_cast<int>(fps));
                }
            if (l.window_ms[1] <= 0.0f) { // or two presses in one frame, jump first
                a.lesson.practice_speed = 1.0f;
                p.roll = true;
                const LessonMistake got = p.play([](const LessonRun& run, LessonInput& in) { in.jump = in.crouch = run.since(LE_MANTLE) > 0.05f; });
                check(got == LessonMistake::None, "rolled in one frame", a.lesson.result.text.c_str(), static_cast<int>(fps));
                ++good;
            }
            check(a.lesson.good_tries == good, "counted", l.key, a.lesson.good_tries);
            a.leave_lesson();
        }
    }
}

// Tap Strafe without a keyboard: a controller stick only with Controller Lurch, a touch stick by pushing it again, and the wheel
void test_taps(SandboxApp& a) {
    enum { Stick, StickLurch, Touch, Wheel };
    for (const int how : {Stick, StickLurch, Touch, Wheel}) {
        a.controller_lurch = how == StickLurch;
        a.enter_lesson(movement_lesson_index("tap-strafe"));
        a.lesson.practice_speed = 1.0f;
        a.lesson_go_to(a.lesson.pages() - 1);
        const LessonScript play = a.lesson.lesson().clips[0].play;
        bool was = true;
        for (int i = 0; i < 400 && a.lesson.tries == 0; ++i) {
            LessonInput want;
            play(a.lesson.attempt, want);
            a.cam_yaw_rad = a.lesson.lesson().yaw + want.yaw;
            InputFrame in{};
            in.jump_pressed = i == 3;
            in.jump_held    = i >= 3 && i < 12;
            const bool push = want.forward > 0.5f;
            if (how == Wheel) {
                in.tap_strafe_w_pulses = in.digital_move_press_count = push && !was;
            } else {
                in.move_forward = push ? 1.0f : 0.0f;
                in.left_stick_y = how != Touch ? in.move_forward : 0.0f;
                in.analog_move_active = how != Touch && push;
            }
            was = push;
            a.step_frame(in, 1.0f / 120.0f);
        }
        const LessonMistake want = how == Stick ? LessonMistake::NoTap : LessonMistake::None;
        check(a.lesson.tries == 1 && a.lesson.result.mistake == want, "taps by stick, flicked stick, touch and wheel", a.lesson.result.text.c_str(), how);
        a.leave_lesson();
    }
    a.controller_lurch = false;
}

// The easy wall bounce of the settings would forgive the mistakes the lesson shows
void test_easy_bounce(SandboxApp& a) {
    a.apex_easy_bounce = true;
    a.enter_lesson(movement_lesson_index("wall-bounce"));
    check(a.lesson.results[1].mistake == LessonMistake::PushedIn && a.lesson.results[2].mistake == LessonMistake::TooEarly, "Easy is off in the lesson");
    a.leave_lesson();
    check(a.apex_easy_bounce, "and on again after it");
    a.apex_easy_bounce = false;
}

void test_tries(SandboxApp& a) {
    const int crouch_kick = movement_lesson_index("crouch-kick");
    constexpr float kNever = 99.0f;
    const struct { float jump, crouch; LessonMistake want; const char* name; } kTries[] = {
        {0.0f, 0.0f, LessonMistake::None, "together"},
        {0.0f, 0.06f, LessonMistake::JumpFirst, "jump first"},
        {0.0f, kNever, LessonMistake::JumpOnly, "jump only"},
        {0.05f, 0.0f, LessonMistake::CrouchFirst, "crouch first"},
        {0.09f, 0.09f, LessonMistake::TooLate, "too late"},
        {0.0f, -0.2f, LessonMistake::CrouchHeld, "crouch held"},
        {-0.12f, kNever, LessonMistake::TooEarly, "jump too early"},
        {kNever, kNever, LessonMistake::NoJump, "no jump"},
    };
    for (const float fps : {60.0f, 120.0f, 240.0f}) {
        for (const float speed : kLessonSpeeds) {
            if (speed == 0.5f && fps != 120.0f) continue;
            a.enter_lesson(crouch_kick);
            a.lesson.practice_speed = speed;
            a.lesson_go_to(a.lesson.pages() - 1);
            check(a.lesson.trying() && !a.ui_open, "the last page is the try");
            Player p{a};
            p.dt = 1.0f / fps;
            for (const auto& t : kTries) check(p.attempt(t.jump, t.crouch) == t.want, t.name, a.lesson.result.text.c_str(), static_cast<int>(fps * 10.0f + speed * 4.0f));
            check(a.lesson.tries == 8 && a.lesson.good_tries == 1, "counted", "", a.lesson.good_tries);
            a.leave_lesson();
        }
    }
    // A toggled crouch: one press is enough, and the next try starts standing
    a.input.bindings.crouch_toggle = true;
    a.lesson.practice_speed = 1.0f;
    a.lesson.done_bits = 0;
    a.enter_lesson(crouch_kick);
    a.lesson_go_to(a.lesson.pages() - 1);
    Player p{a};
    for (int i = 0; i < kLessonGoodTries; ++i) {
        check(!a.lesson.finished, "not finished yet", "", i);
        check(p.attempt(0.0f, 0.0f, true) == LessonMistake::None, "toggled crouch kicks", a.lesson.result.text.c_str(), i);
        check(!a.player_char.crouching, "stands again", "", i);
    }
    check(a.lesson.finished && a.ui_open && a.lesson.done_bits == 1 << crouch_kick, "finished after a few good ones");
    // Quick reset in the middle of a run, and the menu key pauses
    a.ui_open = false;
    p.frames(4);
    p.key(a.input.bindings.jump, true);
    p.frames(20);
    check(a.lesson.running, "running again");
    a.reset_player();
    check(!a.lesson.running && a.lesson.active, "quick reset retries");
    p.key(a.input.bindings.jump, false);
    p.frames(4);
    p.key(a.input.bindings.jump, true);
    p.frames(20);
    const Vec3 at = a.player_char.feet_pos;
    a.ui_open = true;
    p.frames(60);
    check(length(a.player_char.feet_pos - at) < 1e-4f && a.lesson.running, "the menu stands still");
    p.key(a.input.bindings.jump, false);
    a.leave_lesson();
    a.input.bindings.crouch_toggle = false;
    a.lesson.done_bits = 0;
}

// ---- Leaving

void test_leaving(SandboxApp& a) {
    for (int round = 0; round < 4; ++round) {
        a.set_qm_preset(round == 0 ? QM_PRESET_APEX_LEGENDS : round == 1 ? QM_PRESET_QUAKE_VQ3 : QM_PRESET_TITANFALL2);
        a.set_pilot_skill(round == 2 ? PilotSkill::Stim : PilotSkill::Grapple);
        a.set_tune({TunePart::Movement, QM_PRESET_TITANFALL2}, QMT_CROUCH_KICK, 0.0f);
        a.qm_speed_scale = 1.3f;
        a.slowmo_active  = round == 3;
        a.wall_run_free_look = a.slide_any_direction = true;
        a.grapple_enabled = round != 1;
        a.pilot_gr_params.cooldown_scale = 0.7f;
        a.teleport(round == 0 ? TeleportId::ApexPlayground : TeleportId::AimingRange);
        a.pick_weapon(static_cast<WeaponId>(round));
        for (int i = 0; i < 30; ++i) a.step_frame(InputFrame{}, 1.0f / 60.0f);
        a.cam_yaw_rad = 0.7f, a.cam_pitch_rad = -0.3f;
        const std::string before = saved(a);
        const qm_params_t params = a.qm_params;
        const Vec3 feet = a.player_char.feet_pos;
        const WeaponId gun = a.current_weapon;
        const float sens = a.mouse_sens_deg_per_px;
        a.enter_lesson(0);
        check(a.lesson.active && a.qm_params.crouch_kick == 1 && a.qm_speed_scale == 1.0f && !a.pilot_gun_out() && !a.stim_chosen(), "the lesson has its own movement");
        check(a.movement_feedback && !a.movement_feedback_active(), "Movement Feedback is hidden during the lesson, but stays switched on");
        check(saved(a) == before, "a save during the lesson keeps the player's settings", "", round);
        InputFrame look{};
        look.mouse_dx = 300.0f;
        for (int page = 0; page < a.lesson.pages() - 1; ++page) {
            a.lesson_go_to(page);
            const float yaw = a.cam_yaw_rad;
            for (int i = 0; i < 40; ++i) a.step_frame(look, 1.0f / 60.0f);
            check(a.cam_yaw_rad == yaw && a.lesson.clip_sec > 0.1f, "the mouse does not turn a demo", "", page);
        }
        a.set_qm_preset(QM_PRESET_QUAKE_VQ3);
        check(a.qm_preset == QM_PRESET_TITANFALL2, "no other movement during a lesson");
        if (round == 0) {
            a.ui_open = false; // the menu key on a demo
            a.step_frame(InputFrame{}, 1.0f / 60.0f);
        } else if (round == 1) {
            a.lesson_go_to(a.lesson.pages() - 1);
            Player p{a};
            p.frames(5);
            p.key(a.input.bindings.jump, true);
            p.frames(40); // midway
            p.key(a.input.bindings.jump, false);
            a.leave_lesson();
        } else {
            a.leave_lesson();
        }
        check(!a.lesson.active && !a.ui_open, "left", "", round);
        check(saved(a) == before && std::memcmp(&params, &a.qm_params, sizeof(params)) == 0, "settings and movement are back", "", round);
        check(length(a.player_char.feet_pos - feet) < 0.02f && a.cam_yaw_rad == 0.7f && a.cam_pitch_rad == -0.3f, "place and look are back", "", round);
        check(a.current_weapon == gun && a.mouse_sens_deg_per_px == sens && a.slowmo_active == (round == 3), "weapon, sensitivity and time are back", "", round);
        check(a.stim_chosen() == (round == 2) && a.grapple_active() == (round == 0 || round == 3), "grapple or Stim is back", "", round);
    }
    // Any other mode or place ends it
    a.enter_lesson(0);
    a.enter_parkour();
    check(!a.lesson.active && a.parkour.active, "Parkour ends a lesson");
    a.enter_lesson(0);
    check(a.lesson.active && !a.parkour.active, "a lesson ends Parkour");
    a.toggle_rope_mode();
    check(!a.lesson.active && a.rope.active, "Rope Swing ends a lesson");
    a.enter_lesson(0);
    a.teleport(TeleportId::HubSpawn);
    check(!a.lesson.active, "a teleport ends a lesson");
    // Settings read late, as the browser does
    SandboxSettings s = a.capture_settings();
    s.mouse_sens_deg_per_px = s.mouse_sens_deg_per_px * 2.0f;
    a.enter_lesson(0);
    a.apply_settings(s, false);
    check(a.lesson.active && a.lesson.kept.mouse_sens_deg_per_px == s.mouse_sens_deg_per_px, "loading during a lesson");
    a.reset_all_defaults();
    check(!a.lesson.active && a.qm_preset == QM_PRESET_TITANFALL2 && a.qm_params.crouch_kick == 1, "Reset Everything ends a lesson");
}

void test_settings(SandboxApp& a) {
    a.lesson.clip_speed = 0.5f;
    a.lesson.practice_speed = 1.0f;
    a.lesson.ghost = 2;
    a.lesson.done_bits = 5;
    SandboxSettings back{};
    check(deserialize_sandbox_settings_ini(saved(a), back), "saved");
    a.reset_all_defaults();
    check(a.lesson.clip_speed == 1.0f && a.lesson.practice_speed == 0.25f && a.lesson.ghost == 0 && a.lesson.done_bits == 0, "Reset Everything");
    a.apply_settings(back, false);
    check(a.lesson.clip_speed == 0.5f && a.lesson.practice_speed == 1.0f && a.lesson.ghost == 2 && a.lesson.done_bits == 5, "loaded");
    a.enter_lesson(0);
    a.lesson.practice_speed = 0.5f;
    check(a.capture_settings().lesson_practice_speed == 0.5f, "a change in the panel is saved during the lesson");
    a.leave_lesson();
    a.reset_all_defaults();
}

// ---- On screen

void frame(SandboxApp& a, float w, float h, ImVec2 mouse, bool down) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(w, h);
    io.DeltaTime = 1.0f / 60.0f;
    io.AddMousePosEvent(mouse.x, mouse.y);
    io.AddMouseButtonEvent(0, down);
    ImGui::NewFrame();
    if (a.lesson.active) draw_lesson_hud(a, static_cast<int>(w), static_cast<int>(h));
    if (a.lesson.active && a.ui_open) draw_lesson_panel(a, static_cast<int>(w), static_cast<int>(h));
    ImGui::Render();
}

void test_screen(SandboxApp& a) {
    ControlBindings& b = a.input.bindings;
    b.jump = SDL_SCANCODE_J;
    b.crouch = SDL_SCANCODE_LCTRL;
    b.pad_jump = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
    check(lesson_key_label(a, LessonKey::Jump, 0) == "J" && lesson_key_label(a, LessonKey::Crouch, 0) == "Ctrl", "keys follow the bindings");
    check(lesson_key_label(a, LessonKey::Jump, 1) == "LB / L1" && lesson_key_label(a, LessonKey::Crouch, 1) == "B / Circle", "controller buttons too");
    check(lesson_key_label(a, LessonKey::Jump, 2) == "Jump", "touch");
    a.input.reset_bindings();
    const ImVec2 away(-100.0f, -100.0f);
    for (int n = 0; n < 4 * movement_lesson_count(); ++n) {
        const ImVec2 size = std::initializer_list<ImVec2>{ImVec2(640, 360), ImVec2(360, 640), ImVec2(1280, 720), ImVec2(1920, 1080)}.begin()[n % 4];
        a.enter_lesson(n / 4);
        for (int page = 0; page < a.lesson.pages(); ++page) {
            a.lesson_go_to(page);
            a.ui_open = true;
            for (int i = 0; i < 4; ++i) frame(a, size.x, size.y, away, false);
            const ImVec2 at = ImGui::GetMainViewport()->Size;
            check(at.x == size.x, "drawn");
            for (ImDrawList* dl : ImGui::GetDrawData()->CmdLists) {
                if (std::strstr(dl->_OwnerName, "Lesson") == nullptr) continue;
                for (const ImDrawVert& v : dl->VtxBuffer)
                    if (v.pos.x < -1.0f || v.pos.x > size.x + 1.0f) { check(false, "inside the window", dl->_OwnerName, page); break; }
            }
        }
        a.leave_lesson();
    }
    // The panel's own buttons walk through the whole lesson: click everywhere until something moves on
    a.enter_lesson(0);
    for (int page = 0; page < a.lesson.pages() - 1; ++page) {
        check(a.lesson.page == page, "one page after the other", "", a.lesson.page);
        for (int i = 0; i < 3; ++i) frame(a, 1280, 720, away, false);
        bool moved = false;
        for (float y = 712.0f; y > 640.0f && !moved; y -= 8.0f) {
            const ImVec2 next(1280.0f * 0.5f - 60.0f, y); // Next is the third button from the left
            const int before = a.lesson.page;
            frame(a, 1280, 720, next, false);
            frame(a, 1280, 720, next, true);
            frame(a, 1280, 720, next, false);
            moved = a.lesson.page != before;
        }
        check(moved, "Next goes on", "", page);
        if (!moved) a.lesson_go_to(page + 1);
    }
    check(a.lesson.trying() && !a.ui_open, "and ends at the try");
    for (int i = 0; i < 3; ++i) frame(a, 1280, 720, away, false);
    a.leave_lesson();
}

// The Lessons tab: a button for every lesson, and the mark on the finished ones
void test_list(SandboxApp& a) {
    const auto draw = [&](float w, ImVec2 mouse, bool down) {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(w, 1400.0f);
        io.DeltaTime = 1.0f / 60.0f;
        io.AddMousePosEvent(mouse.x, mouse.y);
        io.AddMouseButtonEvent(0, down);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(w, 1400.0f));
        ImGui::Begin("list", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
        if (!a.lesson.active) draw_lesson_list(a);
        const int vertices = ImGui::GetWindowDrawList()->VtxBuffer.Size;
        ImGui::End();
        ImGui::Render();
        return vertices;
    };
    for (const float w : {300.0f, 492.0f}) {
        int opened = 0;
        for (int i = 0; i < 3; ++i) draw(w, ImVec2(-9.0f, -9.0f), false);
        for (float y = 4.0f; y < 1390.0f; y += 6.0f) {
            const ImVec2 at(60.0f, y);
            draw(w, at, false);
            draw(w, at, true);
            draw(w, at, false);
            if (!a.lesson.active) continue;
            opened |= 1 << a.lesson.index;
            a.leave_lesson();
        }
        check(opened == (1 << movement_lesson_count()) - 1, "every lesson is in the list", "", opened);
    }
    for (int i = 0; i < 3; ++i) draw(492.0f, ImVec2(-9.0f, -9.0f), false);
    const int plain = draw(492.0f, ImVec2(-9.0f, -9.0f), false);
    a.lesson.done_bits = 1;
    check(draw(492.0f, ImVec2(-9.0f, -9.0f), false) > plain + 30, "a finished lesson has its mark");
    a.reset_all_defaults();
    check(a.lesson.done_bits == 0, "Reset Everything clears it");
}

// The buttons next to the settings: Titanfall 2 > Movement
void test_button(SandboxApp& a) {
    constexpr float kTall = 7000.0f;
    const auto draw = [&](ImVec2 mouse, bool down) {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(492.0f, kTall);
        io.DeltaTime = 1.0f / 60.0f;
        io.AddMousePosEvent(mouse.x, mouse.y);
        io.AddMouseButtonEvent(0, down);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(492.0f, kTall));
        ImGui::Begin("tab", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
        a.titanfall_page = static_cast<int>(TitanfallPage::Movement); // the clicks hit everything else too
        ImGui::GetStateStorage()->SetAllInt(1);                       // every group open
        if (!a.lesson.active) draw_titanfall_tab(a);
        ImGui::End();
        ImGui::Render();
    };
    a.ui_open = true;
    a.titanfall_page = static_cast<int>(TitanfallPage::Movement);
    for (int i = 0; i < 3; ++i) draw(ImVec2(-9.0f, -9.0f), false);
    // From the bottom up, so nothing above it has been clicked yet
    std::string opened;
    for (float down = 10.0f; down < 2.0f * kTall; down += 8.0f) { // twice: a group counts as known after its first click
        const float y = kTall - std::fmod(down, kTall);
        const ImVec2 at(80.0f, y);
        draw(at, false);
        draw(at, true);
        draw(at, false);
        if (!a.lesson.active) continue;
        opened += std::string(" ") + a.lesson.lesson().key;
        a.leave_lesson();
        a.ui_open = true;
    }
    for (const char* key : {"crouch-kick", "wall-chain", "slide-hop", "edge-boost", "slingshot"}) check(opened.find(key) != std::string::npos, "a button opens the lesson", key);
    a.reset_all_defaults();
}

} // namespace

int main() {
    SandboxApp app;
    app.settings_autosave   = false;
    app.adv_persist_to_disk = false;
    if (!app.init_headless()) return 1;
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    unsigned char* pixels = nullptr;
    int w = 0, h = 0;
    ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    app.set_qm_preset(QM_PRESET_TITANFALL2);
    if (const char* key = std::getenv("LESSON_DUMP")) return dump(app, key);
    test_demos(app);
    test_by_hand(app);
    test_taps(app);
    test_easy_bounce(app);
    test_tries(app);
    test_leaving(app);
    test_settings(app);
    test_screen(app);
    test_list(app);
    test_button(app);
    app.shutdown();
    std::printf("movement_lesson_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
