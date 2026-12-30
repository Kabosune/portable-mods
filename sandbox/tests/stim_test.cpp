// Headless integration test for Stim, the second skill of the Titanfall 2 pilot: the real SandboxApp on the Pilot Yard,
// switching skills in the middle of things, everything that ends or refills it, the duel, the Apex Course and saving.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

using namespace sb;

int g_pass = 0, g_fail = 0;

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

constexpr float kDt = 1.0f / 120.0f;
constexpr float kSprint = 260.0f * 0.0254f, kFactor = 1.8f;

float speed(const SandboxApp& a) { return qm_horiz_speed(a.qm_state.vel); }
bool  working(const SandboxApp& a) { return qm_stim_active(&a.stim) != 0; }
bool  fresh(const SandboxApp& a) { return !working(a) && a.stim.recharge_left == 0.0f; }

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

InputFrame drive(float fwd, bool skill = false) {
    InputFrame in{};
    in.move_forward = fwd;
    in.grapple_pressed = in.grapple_held = skill;
    return in;
}

void run(SandboxApp& a, const InputFrame& in, float sec, float dt = kDt) {
    for (int i = 0; i < static_cast<int>(sec / dt + 0.5f); ++i) a.step_frame(in, dt);
}

void press(SandboxApp& a, float fwd = 0.0f, float dt = kDt) {
    a.step_frame(drive(fwd, true), dt);
    a.step_frame(drive(fwd), dt);
}

Vec3 yard(const SandboxApp& a) { return a.gym.pilot_course.yard_spawn.position; }

// A rope to the first beam of the yard, pulling
bool hang(SandboxApp& a) {
    const Vec3 beam = a.gym.pilot_course.grapple_beams[0];
    place(a, {beam.x, beam.y - 16.0f, 0.05f}, 0.0f);
    run(a, drive(0.0f), 0.2f);
    const Vec3 d = beam - a.eye_position();
    a.cam_yaw_rad   = std::atan2(-d.x, d.y);
    a.cam_pitch_rad = std::atan2(d.z, std::hypot(d.x, d.y));
    a.step_frame(drive(0.0f, true), kDt);
    for (int i = 0; i < 120 && !gr_is_attached(&a.gr_state); ++i) a.step_frame(drive(0.0f), kDt);
    run(a, drive(0.0f), 0.25f);
    return gr_is_attached(&a.gr_state) != 0;
}

void test_choice(SandboxApp& a) {
    a.reset_all_defaults();
    a.enter_pilot_course(true);
    CHECK(a.pilot_skill == PilotSkill::Grapple && a.grapple_active() && !a.stim_chosen(), "a new player has the grapple");
    const auto rope_works = [&] { return hang(a); };
    CHECK(rope_works(), "and it works");

    // In the middle of a pull
    const Vec3 v{a.qm_state.vel[0], a.qm_state.vel[1], a.qm_state.vel[2]};
    a.set_pilot_skill(PilotSkill::Stim);
    CHECK(a.gr_state.phase == GR_IDLE && !a.grapple_active() && a.stim_chosen() && a.skill_button_active(), "Stim puts the rope away at once");
    a.step_frame(drive(0.0f), kDt);
    const Vec3 w{a.qm_state.vel[0], a.qm_state.vel[1], a.qm_state.vel[2]};
    CHECK_F(length(w - v) < 0.6f, "the player flies on without a jolt (%.2f m/s changed)", length(w - v));
    CHECK(a.movement.audio.loop_level(MoveLoop::Reel) == 0.0f || (a.step_frame(drive(0.0f), kDt), a.movement.audio.loop_level(MoveLoop::Reel) == 0.0f), "the winch is silent");
    press(a);
    CHECK(working(a) && a.gr_state.phase == GR_IDLE && !gr_is_attached(&a.gr_state), "the grapple button now uses Stim, in the air too");

    // Back while it works
    a.set_pilot_skill(PilotSkill::Grapple);
    a.step_frame(drive(0.0f), kDt);
    CHECK(fresh(a) && a.grapple_active() && qm_stim_speed(&a.stim_cfg, &a.stim) == 1.0f, "the grapple puts Stim away at once");
    CHECK(rope_works(), "and works again");

    // Movements without the skill: Apex keeps Pathfinder's grapple, others stay as they were
    a.set_pilot_skill(PilotSkill::Stim);
    for (int p = 0; p < QM_PRESET_COUNT; ++p) {
        const auto preset = static_cast<qm_preset_id_t>(p);
        a.set_qm_preset(preset);
        const bool pilot = a.pilot_preset_active(), apex = a.apex_preset_active();
        press(a);
        CHECK_F(a.stim_chosen() == pilot && working(a) == pilot && a.grapple_active() == apex, "%s with Stim chosen", qm_preset_name(preset));
        a.set_qm_preset(QM_PRESET_QUAKE_VQ3);
        run(a, drive(0.0f), 0.05f);
        CHECK(fresh(a), "leaving the movement ends it");
    }
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    a.set_pilot_skill(static_cast<PilotSkill>(77));
    CHECK(a.pilot_skill == PilotSkill::Stim, "an unknown skill is ignored");
}

void test_speed(SandboxApp& a) {
    a.reset_all_defaults();
    a.enter_pilot_course(true);
    a.set_pilot_skill(PilotSkill::Stim);
    a.step_frame(drive(0.0f), kDt); // the app writes the player's own options into the values
    const qm_params_t before = a.qm_params;
    for (const float fps : {30.0f, 60.0f, 120.0f, 240.0f}) {
        const float dt = 1.0f / fps;
        a.physics_tick_hz = std::max(60, static_cast<int>(fps));
        place(a, yard(a), 0.0f);
        run(a, drive(1.0f), 0.6f, dt);
        const float usual = speed(a);
        press(a, 1.0f, dt);
        run(a, drive(1.0f), 1.0f, dt);
        const float fast = speed(a);
        CHECK_F(std::fabs(usual - kSprint) < 0.05f && std::fabs(fast - kFactor * kSprint) < 0.1f, "%3.0f fps: sprint %.2f m/s, with Stim %.2f", fps, usual, fast);
        place(a, yard(a), 0.0f);
        press(a, 0.0f, dt);
        float t = 2.0f * dt;
        while (working(a) && t < 10.0f) a.step_frame(drive(0.0f), dt), t += dt;
        const float end = t;
        while (a.stim.recharge_left > 0.0f && t < 60.0f) a.step_frame(drive(0.0f), dt), t += dt;
        CHECK_F(std::fabs(end - 3.5f) < 0.05f + 2.0f * dt && std::fabs(t - 28.0f) < 0.1f + 2.0f * dt, "%3.0f fps: over after %.2f s, ready after %.2f s", fps, end, t);
    }
    a.physics_tick_hz = 120;
    float along[2] = {};
    for (int on = 0; on < 2; ++on) {
        const float face = a.gym.pilot_course.yard_x + a.gym.pilot_course.chain_half_gap;
        place(a, {face - 0.5f, 118.0f, 1.5f}, 0.0f, {2.0f, 8.0f, 2.0f});
        a.step_frame(drive(1.0f, on == 1), kDt);
        run(a, drive(1.0f), 1.0f);
        along[on] = a.qm_state.wall_running ? speed(a) : 0.0f;
    }
    CHECK_F(along[0] > 8.0f && along[1] > 1.6f * along[0] && along[1] < 756.0f * 0.0254f, "wall run: %.1f m/s, with Stim %.1f", along[0], along[1]);
    CHECK(std::memcmp(&before, &a.qm_params, sizeof(before)) == 0, "the movement's own values are never changed");
}

void test_ends(SandboxApp& a) {
    a.reset_all_defaults();
    a.set_pilot_skill(PilotSkill::Stim);
    a.enter_pilot_course(true);
    const auto use = [&] {
        press(a);
        const bool ok = working(a) && a.stim.recharge_left > 0.0f;
        CHECK(ok, "in use");
    };
    use();
    press(a);
    CHECK(a.stim.speed_left < 3.5f, "a second press while it works does nothing");
    a.reset_player();
    CHECK(fresh(a), "reset: gone and ready");
    use();
    a.teleport(TeleportId::PilotYard);
    CHECK(fresh(a), "teleport");
    use();
    a.enter_pilot_course(false);
    CHECK(fresh(a), "Pilot Course");
    struct Mode { const char* name; void (*toggle)(SandboxApp&); };
    for (const Mode& m : {Mode{"Pogo", [](SandboxApp& x) { x.toggle_pogo_mode(); }}, Mode{"Rope Swing", [](SandboxApp& x) { x.toggle_rope_mode(); }},
                          Mode{"Wall Ride", [](SandboxApp& x) { x.toggle_wall_ride_mode(); }}, Mode{"Maneuver Gear", [](SandboxApp& x) { x.toggle_gear_mode(); }}}) {
        use();
        m.toggle(a);
        const bool gone = fresh(a);
        run(a, drive(0.0f, true), 0.1f);
        m.toggle(a);
        CHECK_F(gone && fresh(a) && a.stim_chosen(), "%s: ends it, and the choice is kept", m.name);
    }
    // Parkour has grapple rules of its own
    use();
    a.enter_parkour();
    CHECK(a.parkour.active && fresh(a) && !a.stim_chosen() && a.grapple_active(), "parkour: the grapple, whatever is chosen");
    a.leave_parkour();
    CHECK(a.stim_chosen() && !a.grapple_active() && fresh(a), "and Stim again after it");
}

void test_duel(SandboxApp& a) {
    a.reset_all_defaults();
    a.set_pilot_skill(PilotSkill::Stim);
    a.set_tune({TunePart::Stim, 0}, 2, 0.0f); // endless
    CHECK(a.stim_cfg.recharge_sec == 0.0f, "recharge 0");
    float healed[2] = {0.0f, 0.0f}, most = 0.0f;
    int rounds = 0;
    bool stopped = true;
    for (int on = 0; on < 2; ++on) {
        for (int i = 0; i < kStimTunes; ++i) // no wait after a hit, or the bot's fire leaves no time
            if (!std::strcmp(Tuning::info(TunePart::Stim, i).key, "heal_delay")) a.set_tune({TunePart::Stim, 0}, i, 0.0f);
        a.start_duel();
        CHECK(fresh(a), "a duel starts without it");
        float hp = a.duel.player_hp();
        for (int i = 0; i < 60 * 60 && healed[on] < 30.0f && rounds < 3 + on * 3; ++i) {
            const bool was = a.duel.fighting() && hp > 0.0f;
            a.step_frame(drive(0.0f, on == 1 && !working(a) && hp < 90.0f), 1.0f / 60.0f);
            const float now = a.duel.player_hp();
            if (was && a.duel.fighting() && now > hp) healed[on] += now - hp;
            if (hp > 0.0f && now <= 0.0f) {
                ++rounds;
                stopped = stopped && !working(a);
            }
            most = std::max(most, now);
            hp = now;
            if (!a.duel.active()) a.start_duel();
        }
        a.stop_duel();
    }
    CHECK_F(healed[0] == 0.0f && healed[1] >= 30.0f, "the duel heals only with Stim (%.0f and %.0f)", healed[0], healed[1]);
    CHECK_F(most <= a.duel.config().player_max_hp && rounds > 0 && stopped, "never above full, and death ends it (%d deaths)", rounds);
}

void test_course(SandboxApp& a) {
    a.reset_all_defaults();
    a.set_pilot_skill(PilotSkill::Stim);
    const auto course = [&](bool stim, bool late) {
        a.teleport(TeleportId::ApexCourseStart);
        a.set_qm_preset(QM_PRESET_TITANFALL2);
        a.apex_course.reset_run();
        const auto& cps = a.apex_course.checkpoints();
        for (size_t i = 0; i < cps.size(); ++i) {
            a.physics.teleport_player(cps[i].center + Vec3{0, 0, 0.05f});
            a.player_char = a.physics.query_character_state();
            if (stim && i == (late ? 3u : 0u)) press(a);
            run(a, drive(0.0f), 0.1f);
        }
        return a.apex_course.finished;
    };
    a.apex_course.best_time_sec = a.apex_course.best_stim_sec = 0.0f;
    CHECK(course(false, false) && a.apex_course.best_time_sec > 0.0f && a.apex_course.best_stim_sec == 0.0f, "a run without Stim counts as usual");
    const float plain = a.apex_course.best_time_sec;
    a.apex_course.best_time_sec = 99.0f;
    CHECK(course(true, false) && a.apex_course.best_time_sec == 99.0f && a.apex_course.best_stim_sec > 0.0f, "a run with it has its own best time");
    a.apex_course.best_stim_sec = 0.0f;
    CHECK(course(true, true) && a.apex_course.best_time_sec == 99.0f && a.apex_course.best_stim_sec > 0.0f, "also when it was used halfway");
    a.apex_course.best_time_sec = plain;
}

void test_settings(SandboxApp& a) {
    const std::string path = a.settings_path;
    a.settings_path = "stim_test.ini";
    a.reset_all_defaults();
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    CHECK(a.titanfall_changes() == 0, "no changes");
    qm_stim_params_t game;
    qm_stim_defaults(&game);
    CHECK(std::memcmp(static_cast<qm_stim_params_t*>(&a.stim_cfg), &game, sizeof(game)) == 0 && a.stim_cfg.view_strength == 1.0f, "the game's values by default");
    a.set_pilot_skill(PilotSkill::Stim);
    for (int i = 0; i < kStimTunes; ++i) a.set_tune({TunePart::Stim, 0}, i, Tuning::info(TunePart::Stim, i).lo);
    a.apex_course.best_stim_sec = 41.5f;
    CHECK_F(a.titanfall_changes() == 1 + kStimTunes, "each change is counted (%d)", a.titanfall_changes());
    const StimSettings mine = a.stim_cfg;
    CHECK(a.save_settings(), "saved");
    a.reset_all_defaults();
    CHECK(a.pilot_skill == PilotSkill::Grapple && a.titanfall_changes() == 0, "Reset All brings the grapple back");
    CHECK(a.load_settings(false) && a.pilot_skill == PilotSkill::Stim && std::memcmp(&mine, &a.stim_cfg, sizeof(mine)) == 0 && a.apex_course.best_stim_sec == 41.5f,
          "all of it is there after a restart");
    a.reset_titanfall();
    CHECK(a.pilot_skill == PilotSkill::Grapple && a.titanfall_changes() == 0 && a.stim_cfg.speed_factor == 1.8f, "so does the tab's reset");
    std::remove("stim_test.ini");
    a.settings_path = path;

    SandboxSettings old{};
    old.pilot_grapple_recharge = 0.5f;
    std::string text = serialize_sandbox_settings_ini(old);
    for (const char* key : {"pilot_skill=", "apex_course_best_stim_sec="}) {
        const size_t at = text.find(key);
        if (at != std::string::npos) text.erase(at, text.find('\n', at) + 1 - at);
    }
    SandboxSettings back{};
    CHECK(deserialize_sandbox_settings_ini(text, back) && back.pilot_skill == 0 && back.pilot_grapple_recharge == 0.5f, "a file from before Stim loads with the grapple");
    CHECK(deserialize_sandbox_settings_ini("settings_rev=14\npilot_skill=cloak\n", back) && back.pilot_skill == 0, "a skill from a later version falls back to the grapple");
}

} // namespace

int main() {
    SandboxApp app;
    app.settings_autosave   = false;
    app.adv_persist_to_disk = false;
    if (!app.init_headless()) return 1;
    test_choice(app);
    test_speed(app);
    test_ends(app);
    test_duel(app);
    test_course(app);
    test_settings(app);
    std::printf("stim_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
