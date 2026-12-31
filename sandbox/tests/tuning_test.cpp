// Headless integration test for the player's own numbers (sandbox/src/tuning): saving, old and broken files, both ends of every
// setting in the real SandboxApp at 30 and 240 fps, and changes in the middle of firing, reloading, locking and wall running.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <sstream>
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
        } else {                                                                   \
            g_fail++;                                                              \
            std::fprintf(stderr, "[FAIL] %s (%s:%d)\n", _buf, __FILE__, __LINE__); \
        }                                                                          \
    } while (0)

constexpr TunePage kMove{TunePart::Movement, QM_PRESET_TITANFALL2}, kLock{TunePart::SmartPistol, 0}, kAssist{TunePart::AimAssist, 0};
constexpr TunePage gun_page(int g) { return {TunePart::Gun, g}; }

std::vector<TunePage> all_pages() {
    std::vector<TunePage> p;
    for (int g = 0; g < PG_GUN_COUNT; ++g) p.push_back(gun_page(g));
    p.push_back({TunePart::AllGuns, 0});
    p.push_back(kLock);
    p.push_back(kAssist);
    for (int m = 0; m < QM_PRESET_COUNT; ++m) p.push_back({TunePart::Movement, m});
    p.push_back({TunePart::Grapple, 0});
    p.push_back({TunePart::Mantle, 0});
    p.push_back({TunePart::Mantle, 1});
    p.push_back({TunePart::Stim, 0});
    return p;
}

std::string lines(const Tuning& t) {
    std::ostringstream o;
    t.write(o);
    return o.str();
}

bool sane(const SandboxApp& a) {
    const float v[] = {a.cam_yaw_rad, a.cam_pitch_rad, a.player_char.feet_pos.x, a.player_char.feet_pos.y, a.player_char.feet_pos.z,
                       a.qm_state.vel[0], a.qm_state.vel[1], a.qm_state.vel[2], a.current_world_fovy, a.ads_amount, a.pilot.out.spread_deg};
    for (float f : v) if (!std::isfinite(f)) return false;
    return a.current_world_fovy > 1.0f && a.current_world_fovy < 175.0f;
}

// Shoots, aims, looks around, runs, jumps and slides, all at once
bool workout(SandboxApp& a, float sec, float fps, const std::function<void(int)>& each = {}) {
    for (int i = 0; i < static_cast<int>(sec * fps); ++i) {
        const float t = static_cast<float>(i) / fps;
        InputFrame in;
        in.look_stick_x = 0.8f * std::sin(2.0f * t);
        in.left_stick_y = in.move_forward = 1.0f;
        in.left_stick_x = in.move_right = std::sin(1.3f * t);
        in.analog_move_active = true;
        in.sprint_held = std::fmod(t, 2.0f) > 1.2f;
        in.fire_held = std::fmod(t, 0.6f) < 0.4f;
        in.fire_pressed = in.fire_held && i % 3 == 0;
        in.ads_held = std::fmod(t, 0.9f) > 0.45f;
        in.jump_held = std::fmod(t, 0.8f) > 0.6f;
        in.jump_pressed = in.jump_held && std::fmod(t, 0.8f) < 0.6f + 1.01f / fps;
        in.crouch_held = std::fmod(t, 1.7f) > 1.3f;
        a.step_frame(in, 1.0f / fps);
        if (each) each(i);
        if (!sane(a)) return false;
    }
    return true;
}

void to_range(SandboxApp& a, int gun) {
    a.teleport(TeleportId::AimingRange);
    a.dummies.cfg.pattern = DummyPattern::StrafeADAD;
    a.dummies.rebuild();
    if (a.current_weapon != pilot_weapon(gun)) a.select_weapon(pilot_weapon(gun));
}

// ---- Saving ----
void test_defaults_and_files(SandboxApp& a) {
    const SandboxSettings def{};
    CHECK_F(lines(def.tuning).empty() && lines(a.tuning).empty() && a.titanfall_changes() == 0, "nothing is changed at the start (%d)", a.titanfall_changes());
    for (int g = 0; g < PG_GUN_COUNT; ++g) CHECK_F(std::memcmp(&a.pilot.data[g], pg_gun_get(g), sizeof(pg_gun)) == 0, "%s has the module's numbers", pg_gun_get(g)->name);
    qm_params_t p{}, tuned{};
    for (int m = 0; m < QM_PRESET_COUNT; ++m) {
        qm_preset_defaults(static_cast<qm_preset_id_t>(m), &p);
        a.tuning.apply_movement(static_cast<qm_preset_id_t>(m), tuned);
        CHECK_F(std::memcmp(&p, &tuned, sizeof(p)) == 0, "preset %d is unchanged", m);
    }

    // Every value of every page to another value, through a file and back
    Tuning t;
    int count = 0;
    for (const TunePage& page : all_pages())
        for (int i = 0; i < Tuning::count(page.part); ++i) {
            const TuneInfo in = Tuning::info(page.part, i);
            if (!Tuning::has(page, i)) {
                CHECK_F(!t.set(page, i, in.hi), "%s is not for this page", in.key);
                continue;
            }
            const float was = t.standard(page, i);
            CHECK_F(was >= in.lo - 1e-4f && was <= in.hi + 1e-4f, "%s: default %f in %f..%f", in.key, was, in.lo, in.hi);
            const float to = in.kind == TuneInfo::Switch ? 1.0f - was : (in.hi - was > was - in.lo ? was + 0.37f * (in.hi - was) : was - 0.37f * (was - in.lo));
            t.set(page, i, to);
            count += t.changed(page, i);
        }
    CHECK_F(count > 700, "%d values", count);
    SandboxSettings s{};
    s.tuning = t;
    s.game_stick_speeds = true;
    s.game_stick_level  = 4;
    s.qm_speed_scale    = 1.25f;
    s.apex_game_climb   = false;
    s.grapple_pull_delay = 0.33f;
    SandboxSettings back{};
    CHECK_F(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(s), back), "%s", "the file loads");
    CHECK_F(lines(back.tuning) == lines(t), "%zu characters of changed values come back", lines(t).size());
    CHECK_F(back.game_stick_speeds && back.game_stick_level == 4 && back.qm_speed_scale == 1.25f && !back.apex_game_climb && std::fabs(back.grapple_pull_delay - 0.33f) < 1e-6f, "the switches come back (%d)", back.game_stick_level);
    int same = 0, total = 0;
    for (const TunePage& page : all_pages())
        for (int i = 0; i < Tuning::count(page.part); ++i) if (Tuning::has(page, i)) { total++; same += back.tuning.value(page, i) == t.value(page, i); }
    CHECK_F(same == total, "bit for bit: %d of %d", same, total);

    // Through the app as well, and all the way back
    a.apply_settings(back, false);
    CHECK_F(lines(a.capture_settings().tuning) == lines(t) && a.titanfall_changes() > 300, "the app keeps them (%d changed)", a.titanfall_changes());
    CHECK_F(a.gr_params.pull_delay_sec == back.grapple_pull_delay && a.qm_speed_scale == 1.25f, "grapple delay %f", a.gr_params.pull_delay_sec);
    a.apply_settings(def, false);
    CHECK_F(serialize_sandbox_settings_ini(a.capture_settings()).find("tune_") == std::string::npos && a.titanfall_changes() == 0, "and forgets them (%d)", a.titanfall_changes());
}

void test_old_and_bad_files(SandboxApp& a) {
    // A file from before any of this: no tune_ line, no new switch
    std::istringstream all(serialize_sandbox_settings_ini(SandboxSettings{}));
    std::string line, old;
    while (std::getline(all, line)) {
        bool fresh = line.find("tune") != std::string::npos;
        for (const char* k : {"game_stick", "apex_game_climb", "qm_speed_scale", "grapple_pull_delay", "grapple_swing_pull"}) fresh |= line.compare(0, std::strlen(k), k) == 0;
        if (!fresh) old += line + "\n";
    }
    old += "pilot_gun_roll=0.8\naim_assist_strength=0.6\nweapon=pilot\n";
    a.set_tune(gun_page(PG_R201), PGT_CLIP, 50.0f);
    SandboxSettings s = a.capture_settings(); // as load_settings does: what the file lacks keeps the current value
    CHECK_F(deserialize_sandbox_settings_ini(old, s), "%s", "an old file loads");
    a.apply_settings(s, false);
    CHECK_F(a.pilot_gun_roll == 0.8f && a.assist.strength == 0.6f && lines(a.tuning).empty() && !a.assist.game_stick && a.pilot.data[PG_R201].clip_size == 24, "its values count, the new ones are at their defaults (%d rounds)", a.pilot.data[PG_R201].clip_size);

    const char* bad = "settings_rev=14\n"
                      "tune_gun_r201_clip=nan\ntune_gun_r201_reload=abc\ntune_gun_r201_zoom=\ntune_gun_r201_fire_rate=1e30\ntune_gun_r201_headshot=-5\n"
                      "tune_gun_r201_burst_count=5\ntune_gun_nogun_clip=5\ntune_gun_r201_nothing=5\ntune_=1\ntune_gun_=1\ntune_guns_damage=inf\ntune_guns_recoil=99\n"
                      "tune_lock_targets=1000\ntune_lock_locks=2.6\ntune_move_titanfall2_gravity=-10\ntune_move_titanfall2_classic_gravity=30\ntune_move_999_gravity=3\n"
                      "tune_assist_area=0\ngame_stick_level=77\ngame_stick_speeds=maybe\nqm_speed_scale=nan\ngrapple_pull_delay=oops\n";
    SandboxSettings b{};
    CHECK_F(deserialize_sandbox_settings_ini(bad, b), "%s", "a broken file does not stop the rest");
    const Tuning& t = b.tuning;
    CHECK_F(!t.changed(gun_page(PG_R201), PGT_CLIP) && !t.changed(gun_page(PG_R201), PGT_RELOAD) && !t.changed(gun_page(PG_R201), PGT_ZOOM), "not a number: the default (%f)", t.value(gun_page(PG_R201), PGT_CLIP));
    CHECK_F(t.value(gun_page(PG_R201), PGT_FIRE_RATE) == 1800.0f && t.value(gun_page(PG_R201), PGT_HEADSHOT) == 1.0f && t.value({TunePart::AllGuns, 0}, 1) == 3.0f, "out of range: the nearest allowed (%f)", t.value(gun_page(PG_R201), PGT_FIRE_RATE));
    CHECK_F(t.value(kLock, SLS_TARGETS) == 8.0f && t.value(kLock, SLS_LOCKS) == 3.0f && t.value(kMove, QMT_GRAVITY) == 2.0f && t.value({TunePart::Movement, QM_PRESET_TITANFALL2_CLASSIC}, QMT_GRAVITY) == 30.0f, "and the presets are kept apart (%f)", t.value(kMove, QMT_GRAVITY));
    CHECK_F(b.game_stick_level == LS_LEVELS - 1 && !b.game_stick_speeds && b.qm_speed_scale == 1.0f && b.grapple_pull_delay < 0.0f, "switches fall back (%d)", b.game_stick_level);
    a.apply_settings(b, false);
    to_range(a, PG_R201);
    CHECK_F(workout(a, 3.0f, 60.0f), "%s", "and the app runs with what is left of it");
    a.apply_settings(SandboxSettings{}, false);
}

// ---- Movement values belong to their preset ----
void test_presets(SandboxApp& a) {
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    CHECK_F(a.qm_params.crouch_kick && a.movement_feedback, "%s", "crouch kicks and movement feedback start on");
    a.set_tune(kMove, QMT_CROUCH_KICK, 0.0f);
    a.movement_feedback = false;
    SandboxSettings saved{};
    CHECK_F(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), saved) &&
            !saved.movement_feedback && saved.tuning.value(kMove, QMT_CROUCH_KICK) == 0.0f,
            "%s", "feedback and crouch kick choices survive a settings round trip");
    a.reset_titanfall();
    CHECK_F(a.qm_params.crouch_kick && a.movement_feedback, "%s", "both switches reset to on");
    a.movement_feedback = false;
    a.apply_settings(SandboxSettings{}, false);
    CHECK_F(a.movement_feedback, "%s", "Reset Everything turns movement feedback on");
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    // It used to start off: an "off" saved back then is switched on once, one saved since is kept
    SandboxSettings older{}, newer{};
    deserialize_sandbox_settings_ini("settings_rev=14\nmovement_feedback=0\n", older);
    deserialize_sandbox_settings_ini("settings_rev=15\nmovement_feedback=0\n", newer);
    CHECK_F(older.movement_feedback && !newer.movement_feedback, "%s", "an old off is switched on once, a new off is kept");

    // The look of the grapple's aim ring: half as wide and twice as thick, saved, loaded, reset with the tab and with everything
    const SandboxSettings def{};
    const float reach = a.active_gr_params().max_length_m;
    for (const bool everything : {false, true}) {
        a.grapple_ring_thickness = 2.0f;
        a.grapple_ring_size      = 0.5f;
        CHECK_F(a.titanfall_changes() == 2, "both ring sliders count as changed (%d)", a.titanfall_changes());
        SandboxSettings ring{};
        CHECK_F(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), ring) &&
                ring.grapple_ring_thickness == 2.0f && ring.grapple_ring_size == 0.5f, "%s", "ring thickness and size are saved");
        a.grapple_ring_thickness = a.grapple_ring_size = 1.0f;
        a.apply_settings(ring, false);
        CHECK_F(a.grapple_ring_thickness == 2.0f && a.grapple_ring_size == 0.5f && a.active_gr_params().max_length_m == reach, "%s",
                "and loaded, and the hook reaches as far as before");
        everything ? a.reset_all_defaults() : a.reset_titanfall();
        CHECK_F(a.grapple_ring_thickness == def.grapple_ring_thickness && a.grapple_ring_size == def.grapple_ring_size, "%s", "and reset");
    }
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    a.set_tune(kMove, QMT_GRAVITY, 9.0f);
    a.set_tune({TunePart::Movement, QM_PRESET_QUAKE_VQ3}, QMT_GRAVITY, 30.0f);
    CHECK_F(a.qm_params.gravity == 9.0f, "at once in the preset in use (%f)", a.qm_params.gravity);
    a.set_qm_preset(QM_PRESET_QUAKE_CPMA);
    CHECK_F(a.qm_params.gravity == 20.0f, "not in another one (%f)", a.qm_params.gravity);
    a.set_qm_preset(QM_PRESET_QUAKE_VQ3);
    CHECK_F(a.qm_params.gravity == 30.0f, "its own (%f)", a.qm_params.gravity);
    a.set_tune({TunePart::Movement, QM_PRESET_QUAKE_VQ3}, QMT_WALL, 1.0f);
    CHECK_F(a.qm_params.wall_run_enabled == 1 && std::fabs(a.qm_params.wall_run_time_limit - 1.75f) < 1e-4f, "a wall run in Quake gets the pilot's wall values (%f)", a.qm_params.wall_run_time_limit);
    a.reset_tune({TunePart::Movement, QM_PRESET_QUAKE_VQ3});
    CHECK_F(a.qm_params.gravity == 20.0f && a.qm_params.wall_run_enabled == 0, "reset (%f)", a.qm_params.gravity);
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    CHECK_F(a.qm_params.gravity == 9.0f, "the other preset kept its own (%f)", a.qm_params.gravity);
    a.set_qm_preset(QM_PRESET_APEX_LEGENDS);
    a.reset_titanfall();
    CHECK_F(a.qm_preset == QM_PRESET_APEX_LEGENDS && a.titanfall_changes() == 0, "resetting the tab leaves the movement in use alone (%d)", a.qm_preset);
    a.set_pilot_original_values(true);
    CHECK_F(a.qm_preset == QM_PRESET_APEX_LEGENDS && a.pilot_preset() == QM_PRESET_TITANFALL2_CLASSIC, "so does the Movement Values choice (%d)", a.qm_preset);
    a.set_pilot_original_values(false);
    a.set_qm_preset(QM_PRESET_TITANFALL2);
}

// ---- Both ends of every setting ----
void test_ends(SandboxApp& a) {
    const auto pages = {gun_page(PG_R201), gun_page(PG_HEMLOK), gun_page(PG_SMART_PISTOL), TunePage{TunePart::AllGuns, 0}, kLock, kAssist, kMove,
                        TunePage{TunePart::Grapple, 0}, TunePage{TunePart::Mantle, 0}, TunePage{TunePart::Stim, 0}};
    for (const TunePage& page : pages)
        for (int i = 0; i < Tuning::count(page.part); ++i) {
            if (!Tuning::has(page, i)) continue;
            const TuneInfo in = Tuning::info(page.part, i);
            for (const float fps : {30.0f, 240.0f})
                for (const float v : {in.lo, in.hi}) {
                    const bool move = page.part == TunePart::Movement || page.part == TunePart::Mantle;
                    to_range(a, page.part == TunePart::Gun ? page.index : PG_SMART_PISTOL);
                    if (move) a.teleport(TeleportId::PilotCourse);
                    a.set_tune(page, i, v);
                    CHECK_F(workout(a, move ? 2.5f : 1.2f, fps), "%s at %g, %.0f fps", in.key, v, fps);
                    a.reset_tune(page, i);
                }
        }
    CHECK_F(a.titanfall_changes() == 0 && lines(a.tuning).empty(), "everything is back (%d)", a.titanfall_changes());
}

// ---- In the middle of something ----
void test_live(SandboxApp& a) {
    for (const float fps : {30.0f, 240.0f}) {
        unsigned r = 31u;
        const auto shake = [&](TunePage page) {
            r = r * 1664525u + 1013904223u;
            const int id = static_cast<int>((r >> 8) % static_cast<unsigned>(Tuning::count(page.part)));
            const TuneInfo in = Tuning::info(page.part, id);
            a.set_tune(page, id, in.lo + (in.hi - in.lo) * static_cast<float>(r >> 24) / 255.0f);
        };
        to_range(a, PG_SMART_PISTOL);
        CHECK_F(workout(a, 12.0f, fps, [&](int i) { if (i % 5 == 0) { shake(gun_page(PG_SMART_PISTOL)); shake(kLock); shake(kAssist); } }), "Smart Pistol at %.0f fps", fps);
        a.reset_titanfall();
        to_range(a, PG_HEMLOK);
        CHECK_F(workout(a, 12.0f, fps, [&](int i) { if (i % 5 == 0) { shake(gun_page(PG_HEMLOK)); shake({TunePart::AllGuns, 0}); } }), "Hemlok at %.0f fps", fps);
        a.reset_titanfall();
        int walls = 0;
        a.teleport(TeleportId::PilotCourse);
        CHECK_F(workout(a, 15.0f, fps, [&](int i) {
            walls += a.qm_state.wall_running;
            if (i % 7 == 0) shake(kMove);
            if (i % static_cast<int>(3.0f * fps) == 0) a.teleport(TeleportId::PilotCourse);
        }), "movement at %.0f fps", fps);
        // Nothing stuck: with the normal numbers the gun fires and the player runs
        a.reset_titanfall();
        to_range(a, PG_R201);
        InputFrame idle;
        for (int i = 0; i < static_cast<int>(6.0f * fps); ++i) a.step_frame(idle, 1.0f / fps); // swap and a full reload
        const uint32_t shots = a.pilot_state().total_shots;
        InputFrame go;
        go.fire_held = true;
        go.move_forward = -1.0f; // the firing line is in front
        for (int i = 0; i < static_cast<int>(1.0f * fps); ++i) a.step_frame(go, 1.0f / fps);
        CHECK_F(a.pilot_state().total_shots > shots + 8 && a.qm_state.horiz_speed > 3.0f && std::fabs(a.qm_state.view_roll_deg) < 1.0f, "fires (%u) and runs (%.1f m/s)", a.pilot_state().total_shots - shots, a.qm_state.horiz_speed);
    }
    // A wall run that loses its wall run switch, and a magazine that shrinks during a reload
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    a.qm_state.wall_running = 1;
    a.set_tune(kMove, QMT_WALL, 0.0f);
    InputFrame idle;
    for (int i = 0; i < 180; ++i) a.step_frame(idle, 1.0f / 60.0f);
    CHECK_F(!a.qm_state.wall_running && a.player_char.on_ground, "the player comes down (%d)", a.qm_state.wall_running);
    a.reset_tune(kMove);
    to_range(a, PG_R201);
    for (int i = 0; i < 60; ++i) a.step_frame(idle, 1.0f / 60.0f);
    a.pilot.st[PG_R201].ammo = 3;
    a.pilot.reload_asked = true;
    for (int i = 0; i < 30; ++i) a.step_frame(idle, 1.0f / 60.0f);
    a.set_tune(gun_page(PG_R201), PGT_CLIP, 10.0f);
    a.set_tune(gun_page(PG_R201), PGT_RELOAD, 0.5f);
    for (int i = 0; i < 60; ++i) a.step_frame(idle, 1.0f / 60.0f);
    CHECK_F(a.pilot_state().ammo == 10 && a.pilot.out.reload_frac < 0.0f, "%d rounds after a reload that got shorter", a.pilot_state().ammo);
    a.reset_titanfall();
}

// ---- What the values do in the sandbox ----
void test_effects(SandboxApp& a) {
    a.set_tune(gun_page(PG_R201), PGT_ZOOM, 4.0f);
    a.set_tune(gun_page(PG_R201), PGT_DAMAGE_NEAR, 77.0f);
    a.set_tune({TunePart::AllGuns, 0}, 0, 2.0f);
    const WeaponStats& w = a.weapons[static_cast<int>(pilot_weapon(PG_R201))];
    CHECK_F(std::fabs(w.ads_zoom - 4.0f) < 1e-3f && weapon_damage_at_distance(w, 5.0f) == 154.0f, "zoom %.2f, damage %.0f", w.ads_zoom, weapon_damage_at_distance(w, 5.0f));
    a.set_tune({TunePart::AllGuns, 0}, 0, 0.0f);
    CHECK_F(weapon_damage_at_distance(w, 5.0f) == 0.0f && weapon_zone_mult(w, true, 5.0f, 2.0f) == 1.0f, "no damage at all is not a division by zero (%f)", weapon_zone_mult(w, true, 5.0f, 2.0f));
    a.reset_titanfall();

    // Limited spare ammo: 24, used up by reloads, back after a teleport
    a.set_tune(gun_page(PG_SMART_PISTOL), PGT_LIMITED_SPARE, 1.0f);
    to_range(a, PG_SMART_PISTOL);
    InputFrame in;
    for (int i = 0; i < 60; ++i) a.step_frame(in, 1.0f / 60.0f);
    a.pilot.st[PG_SMART_PISTOL].ammo = 2;
    a.pilot.reload_asked = true;
    for (int i = 0; i < 150; ++i) a.step_frame(in, 1.0f / 60.0f);
    CHECK_F(a.pilot_state().ammo == 12 && a.pilot_state().spare == 14, "%d in the gun, %d spare", a.pilot_state().ammo, a.pilot_state().spare);
    a.teleport(TeleportId::AimingRange);
    CHECK_F(a.pilot_state().spare == 24, "%d after a teleport", a.pilot_state().spare);
    a.reset_titanfall();

    // Titanfall 2's stick speeds: 160 deg/s and up to 220 more, 110 when aimed; off, nothing changes. Nobody to assist with
    a.dummies.cfg.enabled = false;
    a.blasts.armour.on = false;
    a.dummies.rebuild();
    a.select_weapon(WeaponId::AutoRifle);
    const auto turn = [&](float x, bool aim) {
        a.teleport(TeleportId::HubSpawn);
        InputFrame s;
        s.ads_held = aim;
        for (int i = 0; i < 60; ++i) a.step_frame(s, 1.0f / 120.0f);
        s.look_stick_x = x;
        const float yaw = a.cam_yaw_rad;
        for (int i = 0; i < 60; ++i) a.step_frame(s, 1.0f / 120.0f);
        return (yaw - a.cam_yaw_rad) * kRadToDeg;
    };
    const bool original = a.fa_force_original_aim;
    a.fa_force_original_aim = true; // the camera takes the whole turn
    const float before = turn(1.0f, false);
    a.assist.game_stick = true;
    const float want = 0.5f * 160.0f + 220.0f * (0.5f - 0.33f + 0.33f * 0.385f), hip = turn(1.0f, false), half = turn(0.5f, false), aimed = turn(0.97f, true);
    CHECK_F(std::fabs(hip - want) < 1.5f && std::fabs(half - 80.0f * 0.2111f) < 0.5f, "half a second: %.1f deg (%.1f), %.1f with half a push", hip, want, half);
    CHECK_F(aimed > 20.0f && aimed < 56.0f, "aimed %.1f deg", aimed);
    a.assist.game_stick = false;
    CHECK_F(turn(1.0f, false) == before, "off is as before (%.3f)", before);
    a.fa_force_original_aim = original;
    a.blasts.armour.on = true;
    a.dummies.cfg.enabled = true;
    a.dummies.rebuild();
}

} // namespace

int main(int argc, char** argv) {
    const bool ends = argc < 2 || !std::strcmp(argv[1], "ends"), rest = argc < 2 || !ends; // two halves that can run side by side
    SandboxApp app;
    app.settings_autosave = false;
    app.adv_persist_to_disk = false;
    if (!app.init_headless()) {
        std::fprintf(stderr, "init_headless failed\n");
        return 1;
    }
    app.discs.cfg.enabled = false;
    app.fa_force_original_aim = SandboxSettings{}.fa_force_original_aim;
    if (rest) {
        test_defaults_and_files(app);
        test_old_and_bad_files(app);
        test_presets(app);
        test_live(app);
        test_effects(app);
    }
    if (ends) test_ends(app);
    std::printf("tuning_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
