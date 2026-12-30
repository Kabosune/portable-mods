// Headless integration test for the later guns of mods/pilot-guns, those with bolts that fly, a cone blast, a charge, a shell by
// shell reload or a magazine that refills itself: the real SandboxApp + Jolt world, scripted input only.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <set>
#include <string>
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

constexpr float kFps[] = {30.0f, 60.0f, 144.0f, 240.0f};
constexpr int   kNew[] = {PG_R101, PG_SPITFIRE, PG_LONGBOW, PG_DEVOTION, PG_CHARGE_RIFLE, PG_EVA8, PG_WINGMAN_ELITE, PG_KRABER, PG_MOZAMBIQUE, PG_MASTIFF, PG_DOUBLE_TAKE, PG_LSTAR};
constexpr int   kBolts[] = {PG_WINGMAN_ELITE, PG_KRABER, PG_MOZAMBIQUE, PG_MASTIFF, PG_DOUBLE_TAKE, PG_LSTAR};

using Each = std::function<void()>;
void run(SandboxApp& a, float sec, float fps, InputFrame in = {}, const Each& each = {}) {
    const int frames = static_cast<int>(sec * fps + 0.5f);
    for (int i = 0; i < frames; ++i) {
        a.step_frame(in, 1.0f / fps);
        in.fire_pressed = false;
        if (each) each();
    }
}

InputFrame hold(bool fire, bool aim = false) {
    InputFrame in{};
    in.fire_held = in.fire_pressed = fire;
    in.ads_held = aim;
    return in;
}

void aim_at(SandboxApp& a, Vec3 p) {
    const Vec3 d = p - a.eye_position();
    a.cam_yaw_rad = -std::atan2(d.x, d.y);
    a.cam_pitch_rad = std::atan2(d.z, std::hypot(d.x, d.y));
    fa_reset_state(&a.fa_state);
    a.fa_out = {};
}

// Dummies that stand still, with so much health that every hit counts, and the gun ready without its recoil
void scene(SandboxApp& a, int gun, int rows = 1, float hp = 100000.0f) {
    a.teleport(TeleportId::AimingRange);
    a.discs.cfg.enabled = false;
    a.dummies.cfg.pattern = DummyPattern::Static;
    a.dummies.cfg.max_hp = hp;
    a.dummies.row_mask = rows;
    a.dummies.per_row = 1;
    a.dummies.rebuild();
    a.bolts.clear();
    a.weapon_recoil_enabled = false;
    pg_init(&a.pilot.st[gun], gun, 5);
    a.select_weapon(WeaponId::AutoRifle);
    a.select_weapon(pilot_weapon(gun));
    a.cam_yaw_rad = kPi;
    run(a, 1.6f, 120.0f);
    a.dummies.reset_stats();
    a.reset_aim_stats();
}

// One pull of the trigger with the sights up; the Charge Rifle charges first
void pull(SandboxApp& a, float fps, const Each& each = {}) {
    const pg_gun* g = weapon_gun(a.weapon());
    const uint32_t before = a.pilot_state().total_shots;
    InputFrame in = hold(true, true);
    for (int i = 0; i < static_cast<int>(3.0f * fps) && a.pilot_state().total_shots == before; ++i) {
        if (g->charge_sec > 0.0f) in.fire_held = a.pilot.out.charge_frac < 1.0f;
        a.step_frame(in, 1.0f / fps); // pressed again every frame, so a slow gun gets it when it is ready
        if (each) each();
    }
}

// ---- One shot of every new gun takes what its numbers say, at every frame rate, in every row
void test_hits(SandboxApp& a) {
    for (const int gun : kNew) {
        const pg_gun* g = pg_gun_get(gun);
        for (int row = 0; row < 3; ++row) {
            float damage[4] = {}, shots_hit[4] = {}, dist = 0.0f;
            for (int f = 0; f < 4; ++f) {
                scene(a, gun, 1 << row);
                StrafeDummy& d = a.dummies.dummies[0];
                run(a, 0.6f, 120.0f, hold(false, true), [&] { aim_at(a, d.zone_aim_point(DummyZone::UpperBody)); });
                dist = length(d.zone_aim_point(DummyZone::UpperBody) - a.eye_position());
                // The aimed drift and the drop of the bolt are the player's to correct
                const float t = g->bolt_speed_u > 0.0f ? dist / (g->bolt_speed_u * PG_METERS_PER_UNIT) : 0.0f;
                aim_at(a, d.zone_aim_point(DummyZone::UpperBody) + Vec3{0, 0, 0.5f * g->bolt_fall_u * PG_METERS_PER_UNIT * t * t});
                pull(a, kFps[f]);
                run(a, t + 1.4f, kFps[f], hold(false, true)); // pellets that miss live a second
                const DummyStats ds = a.dummies.aggregate_stats();
                damage[f] = ds.damage;
                shots_hit[f] = static_cast<float>(ds.total_hits());
                CHECK_F(a.bolts.flying.empty() && a.bolts.pulls.empty(), "%s: %zu bolts left over", g->name, a.bolts.flying.size());
                CHECK_F(a.aim_stats.shots_fired == 1 && a.aim_stats.target_hits == (ds.total_hits() > 0), "%s: one pull counts once (%d fired, %d hit)", g->name,
                        a.aim_stats.shots_fired, a.aim_stats.target_hits);
            }
            const float one = g->cone_scale > 0.0f ? pg_cone_damage(g, dist, 1, 0) : pg_damage(g, dist, 0);
            const bool reach = !(g->cone_scale > 0.0f && dist > pg_cone_range_m(g)) &&
                               !(g->bolt_life_sec[0] > 0.0f && dist > g->bolt_life_sec[0] * g->bolt_speed_u * PG_METERS_PER_UNIT);
            std::printf("       %-14s %4.1f m: %.0f bolts, %.0f damage\n", g->name, dist, shots_hit[0], damage[0]);
            for (int f = 0; f < 4; ++f) {
                if (reach) CHECK_F(shots_hit[f] >= 1.0f && std::fabs(damage[f] - shots_hit[f] * one) <= 1.01f * shots_hit[f], "%s at %.1f m, %.0f fps: %.0f hits, %.1f damage (one is %.1f)",
                                   g->name, dist, kFps[f], shots_hit[f], damage[f], one);
                else if (g->cone_scale > 0.0f) CHECK_F(shots_hit[f] == 0.0f, "%s does not reach %.1f m", g->name, dist);
                CHECK_F(shots_hit[f] == shots_hit[0], "%s at %.1f m: %.0f hits at %.0f fps, %.0f at 30", g->name, dist, shots_hit[f], kFps[f], shots_hit[0]);
            }
        }
    }
}

// ---- The Double Take looks like two bolts, and its faint middle one hits like the others
void test_faint_bolt(SandboxApp& a) {
    for (const int gun : {PG_DOUBLE_TAKE, PG_MASTIFF, PG_MOZAMBIQUE}) for (const float fps : kFps) {
        scene(a, gun, 4);
        a.tracers.clear();
        pull(a, fps);
        const int all = pg_gun_get(gun)->bolts, faint = gun == PG_DOUBLE_TAKE ? 1 : 0;
        std::vector<OrientedBeam> beams;
        a.add_bolt_beams(beams);
        const auto thin = std::count_if(beams.begin(), beams.end(), [](const OrientedBeam& b) { return b.radius < 0.01f; });
        const auto dim = std::count_if(a.bolts.flying.begin(), a.bolts.flying.end(), [](const FlyingBolt& b) { return b.faint; });
        CHECK_F(static_cast<int>(a.bolts.flying.size()) == all && dim == faint && thin == faint, "%s at %.0f fps: %zu bolts, %d faint, %d thin",
                pg_gun_get(gun)->name, fps, a.bolts.flying.size(), static_cast<int>(dim), static_cast<int>(thin));
        CHECK_F(static_cast<int>(a.tracers.size()) == all - faint, "%s at %.0f fps: %zu trails", pg_gun_get(gun)->name, fps, a.tracers.size());
    }
}

// ---- How long a bolt takes, and how far it falls
void test_flight(SandboxApp& a) {
    for (const int gun : kBolts) {
        const pg_gun* g = pg_gun_get(gun);
        for (const float fps : kFps) {
            const int row = g->bolt_life_sec[0] > 0.0f ? 2 : 4; // short-lived ones to 25 m
            scene(a, gun, row);
            StrafeDummy& d = a.dummies.dummies[0];
            const Vec3 chest = d.zone_aim_point(DummyZone::UpperBody);
            run(a, 0.6f, 120.0f, hold(false, true), [&] { aim_at(a, chest); });
            const float dist = length(chest - a.eye_position()), v = g->bolt_speed_u * PG_METERS_PER_UNIT, drop = 0.5f * g->bolt_fall_u * PG_METERS_PER_UNIT * (dist / v) * (dist / v);
            aim_at(a, chest + Vec3{0, 0, drop});
            pull(a, fps);
            const float left = 1.0f / fps - a.pilot.out.shots[0].time_sec; // of the frame of the shot
            const float eye_z = a.eye_position().z;
            float sec = left, fall = 0.0f;
            Vec3 dir{};
            if (!a.bolts.pulls.empty()) dir = a.bolts.pulls[0].aim;
            for (int i = 0; i < static_cast<int>(2.0f * fps) && a.dummies.aggregate_stats().total_hits() == 0; ++i) {
                for (const FlyingBolt& b : a.bolts.flying) {
                    const float t = b.st.age_sec;
                    fall = eye_z + dir.z * v * t - b.st.pos[2];
                    if (g->bolts <= 1) CHECK_F(std::fabs(fall - 0.5f * g->bolt_fall_u * PG_METERS_PER_UNIT * t * t) < 0.01f, "%s fell %.3f m after %.3f s", g->name, fall, t);
                }
                run(a, 1.0f / fps, fps, hold(false, true));
                sec += 1.0f / fps;
            }
            CHECK_F(a.dummies.aggregate_stats().total_hits() > 0 && sec > (dist - 0.5f) / v - 1e-3f && sec < dist / v + 1.0f / fps + 5e-3f,
                    "%s arrives at %.1f m after %.3f s (%.3f) at %.0f fps", g->name, dist, sec, dist / v, fps);
        }
    }
}

// The player across from the range's side wall, 0.7 m thick, the dummy in front of it or right behind it
void beside_wall(SandboxApp& a, bool behind) {
    StrafeDummy& d = a.dummies.dummies[0];
    d.cfg.lane_x = behind ? -14.8f : -12.9f;
    d.cfg.lane_half_width = 0.3f;
    d.reset();
    a.physics.teleport_player({-8.0f, d.lane_center().y, 0.05f});
    run(a, 0.2f, 120.0f);
}

// ---- Nothing gets through a wall, and nothing skips a dummy, at any speed and frame rate
void test_no_tunnelling(SandboxApp& a) {
    const float fast[] = {1.0f, 4.0f};
    for (const int gun : kBolts) {
        for (const float times : fast) {
            if (times > 1.0f) a.set_tune({TunePart::Gun, gun}, PGT_BOLT_SPEED, pgt_default(gun, PGT_BOLT_SPEED) * times);
            for (const float fps : kFps) {
                for (const bool behind : {false, true}) {
                    scene(a, gun);
                    const StrafeDummy& d = a.dummies.dummies[0];
                    beside_wall(a, behind);
                    run(a, 0.8f, 120.0f, hold(false, true), [&] { aim_at(a, d.zone_aim_point(DummyZone::UpperBody)); });
                    a.dummies.reset_stats();
                    for (int k = 0; k < 3; ++k) {
                        aim_at(a, d.zone_aim_point(DummyZone::UpperBody));
                        pull(a, fps);
                        run(a, 0.3f, fps, hold(false, true));
                    }
                    const int hits = a.dummies.aggregate_stats().total_hits();
                    CHECK_F(behind ? hits == 0 : hits >= 3, "%s x%.0f at %.0f fps, dummy %s the wall: %d hits", pg_gun_get(gun)->name, times, fps, behind ? "behind" : "in front of", hits);
                }
            }
            a.reset_tune({TunePart::Gun, gun});
        }
    }
}

// ---- Cone blast: everyone inside it once, by distance, nobody outside or behind a wall
void test_blast(SandboxApp& a) {
    const pg_gun* g = pg_gun_get(PG_EVA8);
    for (const float fps : kFps) {
        scene(a, PG_EVA8);
        a.dummies.per_row = 3;
        a.dummies.rebuild();
        // Two side by side 7 m away, both in the ring, the third far outside it
        const float lanes[3] = {-0.35f, 0.40f, 3.0f};
        for (int i = 0; i < 3; ++i) {
            StrafeDummy& d = a.dummies.dummies[static_cast<size_t>(i)];
            d.cfg.lane_x = lanes[i];
            d.reset();
        }
        const float y = a.dummies.dummies[0].lane_center().y;
        a.physics.teleport_player({0.0f, y - 7.0f, 0.05f});
        run(a, 0.5f, 120.0f, hold(false, true), [&] { aim_at(a, {0.0f, y, 1.25f}); });
        a.dummies.reset_stats();
        pull(a, fps);
        const DummyStats &s0 = a.dummies.dummies[0].stats, &s1 = a.dummies.dummies[1].stats, &s2 = a.dummies.dummies[2].stats;
        CHECK_F(s0.total_hits() == 1 && s1.total_hits() == 1 && s2.total_hits() == 0, "one hit each inside the ring at %.0f fps: %d %d %d", fps, s0.total_hits(), s1.total_hits(), s2.total_hits());
        CHECK_F(s0.damage >= pg_cone_damage(g, 7.6f, 0, 0) - 1.0f && s0.damage <= pg_cone_damage(g, 6.6f, 1, 0) + 1.0f, "%.1f damage at 7 m", s0.damage);
        CHECK_F(a.aim_stats.shots_fired == 1 && a.aim_stats.target_hits == 1, "counted once: %d, %d", a.aim_stats.shots_fired, a.aim_stats.target_hits);
        // Right in front, one shot kills
        scene(a, PG_EVA8, 1, 100.0f);
        a.physics.teleport_player({0.0f, y - 4.0f, 0.05f});
        run(a, 0.5f, 120.0f, hold(false, true), [&] { aim_at(a, a.dummies.dummies[0].zone_aim_point(DummyZone::UpperBody)); });
        a.dummies.reset_stats();
        pull(a, fps);
        CHECK_F(a.dummies.aggregate_stats().kills == 1, "a kill at 4 m (%.0f damage)", a.dummies.aggregate_stats().damage);
        // Behind the wall
        scene(a, PG_EVA8);
        beside_wall(a, true);
        run(a, 0.5f, 120.0f, hold(false, true), [&] { aim_at(a, a.dummies.dummies[0].zone_aim_point(DummyZone::UpperBody)); });
        a.dummies.reset_stats();
        pull(a, fps);
        CHECK_F(a.dummies.aggregate_stats().total_hits() == 0, "%d hits through a wall", a.dummies.aggregate_stats().total_hits());
    }
}

// ---- Special ways to fire and load
void test_special(SandboxApp& a) {
    for (const float fps : kFps) {
        scene(a, PG_CHARGE_RIFLE);
        const uint32_t n = a.pilot_state().total_shots;
        run(a, 1.0f, fps, hold(true));
        const float part = a.pilot.out.charge_frac;
        run(a, 1.3f, fps);
        CHECK_F(part > 0.7f && part < 0.8f && a.pilot_state().total_shots == n && a.pilot.out.charge_frac == 0.0f, "let go at %.2f: no shot (%u), charge gone", part, a.pilot_state().total_shots - n);
        run(a, 2.5f, fps, hold(true));
        CHECK_F(a.pilot_state().total_shots == n && a.pilot.out.charge_frac == 1.0f, "%s", "a full charge is kept while the trigger is held");
        a.ui_open = true; // a menu lets go of the trigger, but fires nothing
        run(a, 0.3f, fps);
        a.ui_open = false;
        run(a, 0.5f, fps);
        CHECK_F(a.pilot_state().total_shots == n, "%u shots out of a menu", a.pilot_state().total_shots - n);
        run(a, 1.4f, fps, hold(true));
        run(a, 0.1f, fps);
        CHECK_F(a.pilot_state().total_shots == n + 1 && a.pilot_state().reload_left_sec <= 0.0f, "charged and let go: %u shot, no reload", a.pilot_state().total_shots - n);

        // Devotion: faster and faster
        scene(a, PG_DEVOTION);
        const uint32_t d0 = a.pilot_state().total_shots;
        run(a, 1.0f, fps, hold(true));
        const uint32_t d1 = a.pilot_state().total_shots;
        InputFrame still_held = hold(true);
        still_held.fire_pressed = false;
        run(a, 1.0f, fps, still_held);
        const uint32_t d2 = a.pilot_state().total_shots;
        CHECK_F(d2 - d1 > d1 - d0 + 2 && a.pilot.out.speedup_frac > 0.9f, "Devotion: %u shots, then %u", d1 - d0, d2 - d1);

        // Mastiff: one shell after the other, and a shot breaks it off
        scene(a, PG_MASTIFF);
        a.pilot.st[PG_MASTIFF].ammo = 1;
        a.pilot.reload_asked = true;
        run(a, 1.2f, fps);
        const int some = a.pilot_state().ammo;
        const uint32_t m = a.pilot_state().total_shots;
        run(a, 0.1f, fps, hold(true));
        CHECK_F(some == 2 && a.pilot_state().total_shots == m + 1, "Mastiff fires out of a reload with %d in (%u shots)", some, a.pilot_state().total_shots - m);

        // L-STAR: runs hot, vents, and is full again
        scene(a, PG_LSTAR);
        bool hot = false;
        for (int i = 0; i < static_cast<int>(8.0f * fps) && !hot; ++i) {
            still_held.fire_pressed = i == 0;
            a.step_frame(still_held, 1.0f / fps);
            hot = (a.pilot.out.events & PG_EV_OVERHEAT) != 0;
        }
        CHECK_F(hot && a.pilot_state().ammo == 0 && a.pilot.out.heat_frac == 1.0f, "L-STAR overheats with %d left", a.pilot_state().ammo);
        run(a, pg_gun_get(PG_LSTAR)->reload_empty_sec + 0.2f, fps);
        CHECK_F(a.pilot_state().ammo == pg_gun_get(PG_LSTAR)->clip_size && a.pilot.out.heat_frac == 0.0f, "vented: %d rounds", a.pilot_state().ammo);

        // Kraber: the bolt is worked before the next shot, and shows it
        scene(a, PG_KRABER);
        pull(a, fps);
        bool moved = false;
        run(a, 0.8f, fps, {}, [&] { moved = moved || (a.bolt.cycling && a.bolt.progress > 0.2f && a.bolt.progress < 0.8f); });
        CHECK_F(moved && a.pilot.out.bolt_frac > 0.0f, "Kraber's bolt moves (%.2f)", a.pilot.out.bolt_frac);
    }
}

// ---- Drill, trainer and duel count a pull once and end with their rules
void test_exercises(SandboxApp& a) {
    for (const int gun : {PG_KRABER, PG_MASTIFF, PG_LSTAR, PG_EVA8, PG_CHARGE_RIFLE}) {
        const char* name = pg_gun_get(gun)->name;
        scene(a, gun);
        a.start_drill();
        a.range_bot = SandboxApp::RangeBot::Drill;
        run(a, 3.2f, 60.0f);
        const uint32_t n = a.pilot_state().total_shots;
        const int s0 = a.drill.metrics().shots;
        InputFrame aim;
        aim.ads_held = true; // the snipers' cone from the hip is wide
        run(a, 8.0f, 60.0f, aim);
        const DrillMetrics& m = a.drill.metrics();
        CHECK_F(std::abs(m.shots - s0 - static_cast<int>(a.pilot_state().total_shots - n)) <= 1 && m.shots > 2 && m.hits <= m.shots && m.pellets_hit <= m.pellets_fired && (m.hits > 0 || gun == PG_EVA8),
                "drill with the %s: %d shots, %d hits, %d of %d bolts", name, m.shots, m.hits, m.pellets_hit, m.pellets_fired);
        a.range_bot = SandboxApp::RangeBot::Off;
        a.drill.stop();
    }
    a.weapon_recoil_enabled = true;
}

void test_duel(SandboxApp& a) {
    for (const int gun : {PG_KRABER, PG_MASTIFF, PG_LSTAR, PG_EVA8}) {
        scene(a, gun);
        a.start_duel();
        a.duel_player_bot = true;
        float least = 1e9f;
        int wins = 0;
        for (int i = 0; i < 40 * 60 && wins == 0 && a.duel.active(); ++i) {
            a.step_frame(InputFrame{}, 1.0f / 60.0f);
            least = std::min(least, a.duel.bot_hp());
            wins = a.duel.player_rounds();
            CHECK_F(a.duel.bot_hp() > 0.0f || !a.duel.fighting(), "%s: the bot is at %.0f and the round goes on", pg_gun_get(gun)->name, a.duel.bot_hp());
        }
        CHECK_F(least < a.duel.config().bot_max_hp && a.aim_stats.shots_fired > 0, "duel with the %s: bot down to %.0f, %d rounds won, %d shots", pg_gun_get(gun)->name, least, wins, a.aim_stats.shots_fired);
        a.duel_player_bot = false;
        a.stop_duel();
    }
}

// ---- Picking: every weapon is a few presses away, in the order of the list
void test_picking(SandboxApp& a) {
    std::set<int> seen;
    WeaponId id = WeaponId::AutoRifle;
    int last_group = 0, changes = 0;
    for (int i = 0; i < kWeaponCount; ++i) {
        seen.insert(static_cast<int>(id));
        const WeaponId next = step_weapon(id, 1);
        CHECK_F(step_weapon(next, -1) == id, "back from %s", weapon_name(next));
        id = next;
        changes += weapon_group(id) != last_group;
        last_group = weapon_group(id);
    }
    CHECK_F(id == WeaponId::AutoRifle && static_cast<int>(seen.size()) == kWeaponCount && changes == kWeaponGroups, "%zu weapons in %d groups", seen.size(), changes);
    WeaponId g = WeaponId::Sniper;
    for (int i = 0; i < kWeaponGroups; ++i) {
        const WeaponId n = step_weapon_group(g, 1);
        CHECK_F(weapon_group(n) == (weapon_group(g) + 1) % kWeaponGroups, "from %s to %s", weapon_name(g), weapon_name(n));
        g = n;
    }
    for (const int gun : kNew) {
        a.pick_weapon(pilot_weapon(gun));
        SandboxSettings back{};
        CHECK_F(a.weapon().gun == gun && a.weapon_strip_timer > 0.0f && deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), back) &&
                back.weapon_selected == static_cast<int>(pilot_weapon(gun)), "%s is picked and saved", pg_gun_get(gun)->name);
    }
    // The old saved numbers still mean the old weapons
    CHECK_F(static_cast<int>(pilot_weapon(PG_CAR)) == 4 && static_cast<int>(pilot_weapon(PG_SMART_PISTOL)) == 15 && static_cast<int>(pilot_weapon(PG_R101)) == 16, "%s", "saved weapon numbers");

    // Touch: a reload button while the gun has a magazine, and the weapon button opens the list
    TouchInputAdapter t;
    for (const TouchFpsPreset preset : {TouchFpsPreset::TwoThumb, TouchFpsPreset::Claw}) {
        t.set_fps_preset(preset);
        t.set_viewport(1280.0f, 720.0f);
        t.set_reload_available(false);
        float x = 0.0f, y = 0.0f;
        CHECK_F(t.slot_is_auto_hidden(TouchControlSlot::Reload), "%s", "no reload button without a magazine");
        t.set_reload_available(true);
        CHECK_F(!t.slot_is_auto_hidden(TouchControlSlot::Reload) && t.slot_screen_center(TouchControlSlot::Reload, x, y), "%s", "a reload button");
        t.on_finger_down(7, x, y);
        CHECK_F(t.sample_and_consume(1.0f / 60.0f).reload_pressed, "tap at %.2f %.2f reloads", x, y);
        t.on_finger_up(7, x, y);
        t.sample_and_consume(1.0f / 60.0f);
        t.slot_screen_center(TouchControlSlot::Weapon, x, y);
        t.on_finger_down(8, x, y);
        CHECK_F(t.sample_and_consume(1.0f / 60.0f).weapon_next_pressed, "%s", "weapon button");
        t.on_finger_up(8, x, y);
        t.sample_and_consume(1.0f / 60.0f);
    }
}

// ---- The special settings are saved, change the gun, and go back
void test_settings(SandboxApp& a) {
    struct { int gun, id; float v; } const list[] = {
        {PG_R101, PGT_DAMAGE_NEAR, 41.0f}, {PG_SPITFIRE, PGT_CLIP, 77.0f}, {PG_LONGBOW, PGT_FIRE_RATE, 3.0f}, {PG_DEVOTION, PGT_SPEEDUP, 0.6f}, {PG_CHARGE_RIFLE, PGT_CHARGE, 0.5f},
        {PG_EVA8, PGT_BLAST_WIDTH, 1.6f}, {PG_WINGMAN_ELITE, PGT_BOLT_DROP, 2.0f}, {PG_KRABER, PGT_BOLT_WAIT, 0.2f}, {PG_MOZAMBIQUE, PGT_PATTERN, 0.5f},
        {PG_MASTIFF, PGT_RELOAD_ROUND, 0.2f}, {PG_DOUBLE_TAKE, PGT_BOLT_SPEED, 300.0f}, {PG_LSTAR, PGT_REFILL_RATE, 20.0f}};
    a.reset_titanfall();
    for (const auto& s : list) {
        CHECK_F(pgt_has(s.gun, s.id) != 0, "%s has %s", pg_gun_get(s.gun)->name, pgt_info(s.id)->key);
        a.set_tune({TunePart::Gun, s.gun}, s.id, s.v);
    }
    CHECK_F(a.titanfall_changes() == 12, "%d changes marked", a.titanfall_changes());
    SandboxSettings saved{};
    const std::string ini = serialize_sandbox_settings_ini(a.capture_settings());
    a.reset_titanfall();
    CHECK_F(a.titanfall_changes() == 0 && a.pilot.data[PG_CHARGE_RIFLE].charge_sec == pg_gun_get(PG_CHARGE_RIFLE)->charge_sec, "%d changes after the reset", a.titanfall_changes());
    CHECK_F(deserialize_sandbox_settings_ini(ini, saved), "%s", "read back");
    a.apply_settings(saved, false);
    CHECK_F(a.titanfall_changes() == 12 && a.pilot.data[PG_CHARGE_RIFLE].charge_sec == 0.5f && a.pilot.data[PG_SPITFIRE].clip_size == 77, "%d changes loaded", a.titanfall_changes());
    // One that you feel: the shorter charge fires
    scene(a, PG_CHARGE_RIFLE);
    const uint32_t n = a.pilot_state().total_shots;
    run(a, 0.6f, 60.0f, hold(true));
    run(a, 0.1f, 60.0f);
    CHECK_F(a.pilot_state().total_shots == n + 1, "%s", "charged in half a second");
    a.reset_titanfall();
}

} // namespace

int main(int argc, char** argv) {
    const std::string part = argc > 1 ? argv[1] : "all";
    SandboxApp app;
    app.settings_autosave = false;
    app.adv_persist_to_disk = false;
    if (!app.init_headless()) {
        std::fprintf(stderr, "init_headless failed\n");
        return 1;
    }
    const auto want = [&](const char* name) { return part == "all" || part == name; };
    if (want("flight")) { test_hits(app); test_faint_bolt(app); test_flight(app); }
    if (want("walls")) { test_no_tunnelling(app); test_blast(app); }
    if (want("rest")) { test_picking(app); test_settings(app); test_special(app); test_exercises(app); test_duel(app); }
    std::printf("\nheavy_guns_test %s: %d passed, %d failed\n", part.c_str(), g_pass, g_fail);
    return g_fail || g_pass == 0 ? 1 : 0;
}
