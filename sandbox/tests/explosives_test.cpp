// Headless integration test for explosions, the launchers of mods/pilot-guns and the grenades of mods/grenades: the real
// SandboxApp + Jolt world, scripted input only.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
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

constexpr float M = PG_METERS_PER_UNIT;
constexpr float kFps[] = {30.0f, 60.0f, 120.0f, 240.0f};
constexpr int   kLaunchers[] = {PG_EPG, PG_SOFTBALL, PG_SIDEWINDER, PG_COLD_WAR, PG_MGL, PG_THUNDERBOLT, PG_ARCHER};
constexpr int   kArmourGuns[] = {PG_CHARGE_RIFLE, PG_MGL, PG_THUNDERBOLT, PG_ARCHER};

using Each = std::function<void()>;
void run(SandboxApp& a, float sec, float fps, InputFrame in = {}, const Each& each = {}) {
    const int frames = static_cast<int>(sec * fps + 0.5f);
    for (int i = 0; i < frames; ++i) {
        a.step_frame(in, 1.0f / fps);
        in.fire_pressed = in.nade_pressed = in.jump_pressed = false;
        if (each) each();
    }
}

InputFrame hold(bool fire, bool aim = false) {
    InputFrame in{};
    in.fire_held = in.fire_pressed = fire;
    in.ads_held = aim;
    return in;
}

InputFrame arm(bool down, bool pressed) {
    InputFrame in{};
    in.nade_held = down;
    in.nade_pressed = pressed;
    return in;
}

void aim_at(SandboxApp& a, Vec3 p) {
    const Vec3 d = p - a.eye_position();
    a.cam_yaw_rad = -std::atan2(d.x, d.y);
    a.cam_pitch_rad = std::atan2(d.z, std::hypot(d.x, d.y));
    fa_reset_state(&a.fa_state);
    a.fa_out = {};
}

// One dummy that stands still 10 m away and never dies
StrafeDummy& scene(SandboxApp& a, int gun = PG_EPG, float hp = 100000.0f) {
    a.teleport(TeleportId::AimingRange);
    a.discs.cfg.enabled = false;
    a.dummies.cfg.pattern = DummyPattern::Static;
    a.dummies.cfg.max_hp = hp;
    a.dummies.row_mask = 1;
    a.dummies.per_row = 1;
    a.dummies.rebuild();
    a.clear_blasts();
    a.bolts.clear();
    a.weapon_recoil_enabled = false;
    a.nades.on = true;
    a.set_unlimited_ammo(false);
    a.nades.refill();
    a.blasts.armour.on = false;
    a.blasts.armour.reset();
    pg_init(&a.pilot.st[gun], gun, 5);
    a.select_weapon(WeaponId::AutoRifle);
    a.select_weapon(pilot_weapon(gun));
    run(a, 1.8f, 120.0f);
    a.dummies.reset_stats();
    a.reset_aim_stats();
    return a.dummies.dummies[0];
}

void one_shot(SandboxApp& a, float fps, bool aim, const Each& each = {}) {
    const pg_gun* g = weapon_gun(a.weapon());
    const uint32_t before = a.pilot_state().total_shots;
    InputFrame in = hold(true, aim);
    for (int i = 0; i < static_cast<int>(4.0f * fps) && a.pilot_state().total_shots == before; ++i) {
        if (g->charge_sec > 0.0f) in.fire_held = a.pilot.out.charge_frac < 1.0f;
        a.step_frame(in, 1.0f / fps);
        if (each) each();
    }
}

float damage_dealt(const SandboxApp& a) { return a.dummies.aggregate_stats().damage; }

// ---- Every launcher on a dummy: direct hit and blast, the same at every frame rate
void test_launchers(SandboxApp& a) {
    for (const int gun : kLaunchers) {
        const pg_gun* g = pg_gun_get(gun);
        float dealt[4] = {};
        for (int f = 0; f < 4; ++f) {
            StrafeDummy& d = scene(a, gun);
            const Vec3 chest = d.zone_aim_point(DummyZone::UpperBody);
            const float dist = length(chest - a.eye_position()), t = dist / (g->bolt_speed_u * M);
            const Vec3 aim = chest + Vec3{0, 0, 0.5f * g->bolt_fall_u * M * t * t - dist * std::tan(g->lift_deg * kDegToRad)};
            run(a, 0.8f, 120.0f, hold(false, true), [&] { aim_at(a, aim); });
            const int blasts = a.blasts.blasts_dealt;
            one_shot(a, kFps[f], true);
            if (gun == PG_ARCHER) {
                CHECK_F(a.pilot_state().total_shots == 0 && a.bolts.flying.empty(), "%s", "the Archer does not fire without a lock");
                continue;
            }
            run(a, 3.5f, kFps[f], hold(false, true));
            dealt[f] = damage_dealt(a);
            const float least = pg_damage(g, dist, 0) + 0.6f * g->blast_damage;
            CHECK_F(dealt[f] >= least && a.blasts.blasts_dealt > blasts, "%s at %.0f fps: %.0f damage", g->name, kFps[f], dealt[f]);
            CHECK_F(a.bolts.flying.empty() && a.bolts.pulls.empty(), "%s leaves nothing behind (%zu)", g->name, a.bolts.flying.size());
            const int shells = std::max(1, g->burst_count);
            CHECK_F(a.aim_stats.shots_fired == shells && a.aim_stats.target_hits == shells, "%s: every shell counts once (%d fired, %d hit)", g->name, a.aim_stats.shots_fired, a.aim_stats.target_hits);
        }
        std::printf("       %-12s %.0f %.0f %.0f %.0f damage at 30/60/120/240 fps\n", g->name, dealt[0], dealt[1], dealt[2], dealt[3]);
        for (int f = 0; f < 4; ++f) CHECK_F(std::fabs(dealt[f] - dealt[3]) <= 0.02f * dealt[3] + 1.0f, "%s: %.0f at %.0f fps, %.0f at 240", g->name, dealt[f], kFps[f], dealt[3]);
    }
}

// ---- The armoured target: only there when switched on, takes Titan damage, and no statistic sees it
void test_armour(SandboxApp& a) {
    CHECK_F(!SandboxSettings{}.armoured_target && !a.blasts.armour.active(), "%s", "off by default");
    for (const int gun : kArmourGuns) {
        const pg_gun* g = pg_gun_get(gun);
        for (const float fps : {30.0f, 120.0f}) {
            scene(a, gun);
            a.dummies.cfg.enabled = false; // nobody stands in the way
            a.dummies.rebuild();
            a.blasts.armour.on = true;
            a.blasts.armour.reset();
            const auto track = [&] {
                const Vec3 mid = a.blasts.armour.middle();
                const float t = g->bolt_speed_u > 0.0f ? length(mid - a.eye_position()) / (g->bolt_speed_u * M) : 0.0f;
                const float dist = length(mid - a.eye_position());
                aim_at(a, mid + a.blasts.armour.velocity() * (gun == PG_ARCHER ? 0.0f : t) + Vec3{0, 0, 0.5f * g->bolt_fall_u * M * t * t - dist * std::tan(g->lift_deg * kDegToRad)});
            };
            run(a, gun == PG_ARCHER ? 2.6f : 0.8f, fps, hold(false, true), track);
            if (gun == PG_ARCHER) CHECK_F(a.archer.st.count > 0 && a.archer.st.lock[0].progress >= static_cast<float>(a.archer.st.lock[0].need), "the Archer locks on (%d, %.2f, sight %d, aiming %d, swap %.2f, ammo %d)", a.archer.st.count, a.archer.st.lock[0].progress, !a.physics.raycast_world(a.eye_position(), normalize(a.blasts.armour.middle() - a.eye_position()), length(a.blasts.armour.middle() - a.eye_position())).hit, a.pilot.aiming, a.pilot_state().swap_sec, a.pilot_state().ammo);
            one_shot(a, fps, true, track);
            if (gun == PG_ARCHER) a.cam_yaw_rad += 0.5f; // it follows by itself
            run(a, 4.0f, fps, hold(false, gun != PG_ARCHER));
            const float lost = ArmourTarget::kMaxHp - a.blasts.armour.hp();
            std::printf("       %-12s %.0f on armour at %.0f fps\n", g->name, lost, fps);
            CHECK_F(lost > 0.4f * (pg_armour_damage(g, 40.0f) + g->blast_damage_armour), "%s on armour at %.0f fps: %.0f", g->name, fps, lost);
            a.dummies.cfg.enabled = true;
            CHECK_F(a.aim_stats.shots_fired == 0 && a.aim_stats.target_hits == 0 && a.dummies.aggregate_stats().total_hits() == 0, "%s: no statistic changes (%d)", g->name, a.aim_stats.shots_fired);
        }
    }
    // Drills and the duel never have it
    a.start_duel();
    run(a, 0.3f, 60.0f);
    bool there = false;
    for (const Victim& v : a.victims()) there = there || v.kind == Victim::Armour;
    CHECK_F(!there, "%s", "not in the duel");
    a.stop_duel();
    a.blasts.armour.on = false;
}

// Throws the chosen grenade as the player would. cook: seconds the button stays down
void throw_one(SandboxApp& a, float fps, float cook = 0.0f) {
    const int before = a.nades.thrown;
    run(a, std::max(cook, 1.0f / fps), fps, arm(true, true));
    for (int i = 0; i < static_cast<int>(2.0f * fps) && a.nades.thrown == before; ++i) run(a, 1.0f / fps, fps, arm(false, false));
}

// ---- Every grenade on a dummy
void test_grenades(SandboxApp& a) {
    for (int kind = 0; kind < GN_COUNT; ++kind) {
        const gn_type& g = *gn_get(kind);
        float dealt[4] = {};
        for (int f = 0; f < 4; ++f) {
            StrafeDummy& d = scene(a);
            const Vec3 start = d.feet_pos();
            a.select_nade(kind);
            aim_at(a, start + Vec3{kind == GN_GRAVITY_STAR ? 4.0f : 0.0f, 0.0f, 0.15f});
            throw_one(a, kFps[f], kind == GN_FRAG ? 2.6f : 0.0f);
            CHECK_F(a.nades.thrown > 0 && a.nades.live.size() == 1, "%s flies (%zu)", g.name, a.nades.live.size());
            float slowest = 0.0f, nearest = 100.0f, moved = 0.0f;
            bool hidden = false;
            run(a, 1.5f, kFps[f], {}, [&] {
                if (!a.blasts.dummy_shock.empty()) slowest = std::max(slowest, a.blasts.dummy_shock[0].strength());
                if (!a.nades.live.empty() && a.nades.live[0].now.pulling) nearest = std::min(nearest, length(a.nades.live[0].drawn - d.feet_pos()));
                moved = std::max(moved, length(d.feet_pos() - start));
                hidden = hidden || !a.aim_targets()[0].chest_clear;
            });
            if (kind == GN_SATCHEL) {
                CHECK_F(damage_dealt(a) == 0.0f && a.nades.satchels() == 1, "%s", "a Satchel waits");
                CHECK_F(a.set_off_satchels() == 1, "%s", "and goes off");
            }
            run(a, 11.0f, kFps[f]);
            dealt[f] = damage_dealt(a);
            CHECK_F(dealt[f] > 20.0f, "%s at %.0f fps: %.0f damage", g.name, kFps[f], dealt[f]);
            CHECK_F(a.nades.live.empty() && a.blasts.pulls.empty() && a.duel.smoke.empty(), "%s is over (%zu)", g.name, a.nades.live.size());
            if (kind == GN_ARC) CHECK_F(slowest > 0.5f, "Arc Grenade slows (%.2f)", slowest);
            if (kind == GN_SMOKE) CHECK_F(hidden, "%s", "Electric Smoke blocks sight");
            if (kind == GN_GRAVITY_STAR) CHECK_F(moved > 0.3f, "Gravity Star moved the dummy %.2f m, %.2f m from it", moved, nearest);
            CHECK_F(a.aim_stats.shots_fired == 0, "%s", "a grenade is no shot in the statistics");
        }
        std::printf("       %-14s %.0f %.0f %.0f %.0f damage at 30/60/120/240 fps\n", g.name, dealt[0], dealt[1], dealt[2], dealt[3]);
        if (kind != GN_GRAVITY_STAR && kind != GN_FRAG)
            for (int f = 0; f < 4; ++f) CHECK_F(std::fabs(dealt[f] - dealt[3]) <= 0.12f * dealt[3] + 1.0f, "%s: %.0f at %.0f fps, %.0f at 240", g.name, dealt[f], kFps[f], dealt[3]);
    }
}

// ---- The hand: how many, recharge, cooking, satchels by one button
void test_hand(SandboxApp& a) {
    scene(a);
    a.select_nade(GN_FRAG);
    a.cam_pitch_rad = 0.9f;
    throw_one(a, 60.0f);
    throw_one(a, 60.0f);
    CHECK_F(gn_hand_count(&a.nades.hand, GN_FRAG) == 0, "%s", "two frags are gone");
    const int thrown = a.nades.thrown;
    run(a, 0.5f, 60.0f, arm(true, true));
    CHECK_F(a.nades.thrown == thrown && a.nades.empty_note > 0.0f, "%s", "the third is refused, and says so");
    run(a, 15.0f, 60.0f);
    CHECK_F(gn_hand_count(&a.nades.hand, GN_FRAG) == 1, "one is back after 15 s (%.2f)", a.nades.hand.have[GN_FRAG]);
    a.set_unlimited_ammo(true);
    for (int i = 0; i < 4; ++i) throw_one(a, 60.0f);
    CHECK_F(a.nades.thrown == thrown + 4, "endless: %d more", a.nades.thrown - thrown);
    a.set_unlimited_ammo(false);

    // Cooked and dropped at the feet, it throws the player up
    scene(a);
    a.select_nade(GN_FRAG);
    a.cam_pitch_rad = -1.5f;
    const int blasts = a.blasts.blasts_dealt;
    float up = 0.0f, cook = 0.0f;
    InputFrame in = arm(true, true);
    run(a, 2.75f, 60.0f, in, [&] { cook = std::max(cook, a.nades.cook); });
    run(a, 1.5f, 60.0f, {}, [&] { up = std::max(up, a.qm_state.vel[2]); cook = std::max(cook, a.nades.cook); });
    CHECK_F(a.blasts.blasts_dealt > blasts && cook > 0.7f, "cooked to %.2f and gone off", cook);
    CHECK_F(up > 1.0f, "your own blast throws you up at %.1f m/s", up);

    // The gun waits while a grenade is in the hand
    scene(a, PG_SIDEWINDER);
    a.select_nade(GN_FRAG);
    in = arm(true, true);
    in.fire_held = in.fire_pressed = true;
    run(a, 1.0f, 60.0f, in);
    CHECK_F(a.pilot_state().total_shots == 0, "%s", "no shots while the grenade is in the hand");

    // Satchels: tap for one more, hold for all of them
    scene(a);
    a.set_unlimited_ammo(true);
    a.select_nade(GN_SATCHEL);
    a.cam_pitch_rad = 0.1f;
    for (int i = 0; i < 3; ++i) throw_one(a, 60.0f, 0.05f);
    run(a, 1.5f, 60.0f);
    CHECK_F(a.nades.satchels() == 3, "three satchels lie there (%d)", a.nades.satchels());
    run(a, 0.5f, 60.0f, arm(true, true));
    run(a, 2.0f, 60.0f);
    CHECK_F(a.nades.satchels() == 0 && a.nades.live.empty(), "holding sets them off (%d left)", a.nades.satchels());
    // and by the button of the touch screen
    throw_one(a, 60.0f, 0.05f);
    run(a, 1.5f, 60.0f);
    in = {};
    in.nade_set_off = true;
    run(a, 1.0f / 60.0f, 60.0f, in);
    run(a, 1.0f, 60.0f);
    CHECK_F(a.nades.satchels() == 0, "%s", "Set off does, too");
    a.set_unlimited_ammo(false);

    // Changing puts a pulled one back
    a.select_nade(GN_FRAG);
    a.nades.refill();
    run(a, 0.6f, 60.0f, arm(true, true));
    CHECK_F(a.nades.busy(), "%s", "in the hand");
    in = arm(true, false);
    in.nade_step = 1;
    run(a, 1.0f / 60.0f, 60.0f, in);
    CHECK_F(a.nades.kind == GN_ARC && gn_hand_count(&a.nades.hand, GN_FRAG) == 2, "%s", "the next grenade; the frag is kept");
}

// ---- Rocket jumps: the same height at every frame rate, on the ground, from a jump, in the air and off a wall
void test_jumps(SandboxApp& a) {
    float plain = 0.0f;
    for (const int gun : {PG_EPG, PG_SOFTBALL}) {
        float top[4] = {}, top_jump[4] = {};
        for (int f = 0; f < 4; ++f) {
            const float fps = kFps[f];
            scene(a, gun);
            a.cam_pitch_rad = -1.5f;
            const float floor = a.player_char.feet_pos.z;
            one_shot(a, fps, false);
            run(a, 2.0f, fps, {}, [&] { top[f] = std::max(top[f], a.player_char.feet_pos.z - floor); });
            CHECK_F(a.player_char.on_ground, "%s", "back on the ground");
            scene(a, gun);
            a.cam_pitch_rad = -1.5f;
            InputFrame in{};
            in.jump_pressed = in.jump_held = true;
            run(a, 1.0f / 30.0f, fps, in);
            in.jump_pressed = false;
            run(a, 0.1f, fps, in, [&] { top_jump[f] = std::max(top_jump[f], a.player_char.feet_pos.z - floor); });
            one_shot(a, fps, false);
            run(a, 3.0f, fps, {}, [&] { top_jump[f] = std::max(top_jump[f], a.player_char.feet_pos.z - floor); });
        }
        std::printf("       %-12s jump %.2f %.2f %.2f %.2f m, with a jump first %.2f %.2f %.2f %.2f m\n", pg_gun_get(gun)->name, top[0], top[1], top[2], top[3], top_jump[0], top_jump[1], top_jump[2], top_jump[3]);
        for (int f = 0; f < 4; ++f) {
            CHECK_F(top[f] > 0.2f && std::fabs(top[f] - top[3]) < 0.06f * top[3] + 0.03f, "%s jump at %.0f fps: %.2f m, %.2f at 240", pg_gun_get(gun)->name, kFps[f], top[f], top[3]);
            CHECK_F(top_jump[f] > top[3] && std::fabs(top_jump[f] - top_jump[3]) < 0.06f * top_jump[3], "with a jump first it goes higher: %.2f m at %.0f fps", top_jump[f], kFps[f]);
        }
        if (gun == PG_EPG) plain = top[3];
    }
    // The slider
    a.blasts.self_push = 0.0f;
    scene(a, PG_EPG);
    a.cam_pitch_rad = -1.5f;
    const float floor = a.player_char.feet_pos.z;
    float top = 0.0f;
    one_shot(a, 120.0f, false);
    run(a, 1.0f, 120.0f, {}, [&] { top = std::max(top, a.player_char.feet_pos.z - floor); });
    CHECK_F(top < 0.05f && plain > 1.0f, "Push on Yourself 0 = no rocket jump (%.2f m, else %.2f)", top, plain);
    a.blasts.self_push = SandboxSettings{}.blast_self_push;

    // A push along the ground carries on for a moment, and stays under the limit
    scene(a);
    a.blasts.push = {8.0f, 0.0f, 0.0f};
    a.blasts.slide_sec = 0.6f;
    const Vec3 from = a.player_char.feet_pos;
    run(a, 1.0f, 120.0f);
    const float slid = length(a.player_char.feet_pos - from);
    CHECK_F(slid > 1.0f && slid < 8.0f, "pushed along the ground for %.1f m", slid);
    a.blasts.push = {500.0f, 0.0f, 500.0f};
    run(a, 1.0f / 120.0f, 120.0f);
    CHECK_F(length({a.qm_state.vel[0], a.qm_state.vel[1], a.qm_state.vel[2]}) <= BlastRig::kTopSpeed + 0.1f, "at most %.1f m/s", length({a.qm_state.vel[0], a.qm_state.vel[1], a.qm_state.vel[2]}));

    // Off a wall run: the blast on the wall pushes away from it and up, and the run is over
    for (const float fps : kFps) {
        a.enter_pilot_course(true);
        a.select_weapon(pilot_weapon(PG_EPG));
        pg_init(&a.pilot.st[PG_EPG], PG_EPG, 5);
        run(a, 1.5f, 120.0f);
        const float wall_x = a.gym.pilot_course.yard_x + 2.2f;
        const Vec3 pos{wall_x - 0.55f, 120.0f, 2.0f};
        a.physics.teleport_player(pos);
        a.player_char = a.physics.query_character_state();
        qm_state_init(&a.qm_state, &a.qm_params);
        a.qm_state.vel[0] = 1.5f, a.qm_state.vel[1] = 6.6f, a.qm_state.vel[2] = 2.0f;
        a.cam_yaw_rad = 0.0f;
        a.cam_pitch_rad = 0.0f;
        InputFrame in{};
        in.move_forward = 1.0f;
        run(a, 0.4f, fps, in);
        CHECK_F(a.qm_state.wall_running, "on the wall at %.0f fps", fps);
        a.cam_yaw_rad = -0.5f * kPi; // straight at it, and a little down
        a.cam_pitch_rad = -0.7f;
        const float z = a.player_char.feet_pos.z;
        float top = 0.0f, away = 0.0f;
        const int blasts = a.blasts.blasts_dealt;
        InputFrame shot = in;
        shot.fire_held = shot.fire_pressed = true;
        run(a, 0.05f, fps, shot);
        run(a, 0.7f, fps, {}, [&] { top = std::max(top, a.player_char.feet_pos.z - z); away = std::max(away, wall_x - a.player_char.feet_pos.x); });
        std::printf("       off the wall at %.0f fps: %.2f m up, %.2f m away\n", fps, top, away);
        CHECK_F(a.blasts.blasts_dealt > blasts && away > 1.2f, "a blast on the wall throws off a wall run at %.0f fps: %.1f m away, %.1f m up", fps, away, top);
    }
}

// ---- Walls stop grenades, shells and blasts
void test_walls(SandboxApp& a) {
    for (const float fps : kFps) {
        for (int k = 0; k < GN_COUNT + 6; ++k) {
            const int gun = k < GN_COUNT ? PG_EPG : kLaunchers[k - GN_COUNT];
            StrafeDummy& d = scene(a, gun);
            // The player across from the range's side wall, 0.7 m thick, the dummy right behind it
            d.cfg.lane_x = -14.8f;
            d.cfg.lane_half_width = 0.3f;
            d.reset();
            a.physics.teleport_player({-8.0f, d.lane_center().y, 0.05f});
            run(a, 0.2f, 120.0f);
            const int before = a.blasts.blasts_dealt;
            aim_at(a, d.zone_aim_point(DummyZone::UpperBody));
            if (k < GN_COUNT) {
                a.set_unlimited_ammo(true);
                a.select_nade(k);
                throw_one(a, fps);
                run(a, 1.2f, fps);
                a.set_off_satchels();
                run(a, 3.0f, fps);
                a.set_unlimited_ammo(false);
            } else {
                one_shot(a, fps, true);
                run(a, 2.0f, fps);
            }
            CHECK_F(a.blasts.blasts_dealt > before && damage_dealt(a) == 0.0f, "%s at %.0f fps: %.0f damage behind the wall", k < GN_COUNT ? gn_get(k)->name : pg_gun_get(gun)->name, fps, damage_dealt(a));
        }
    }
}

// ---- Teleport, reset, another mode and death leave nothing behind
void fill(SandboxApp& a) {
    scene(a, PG_SOFTBALL);
    a.set_unlimited_ammo(true);
    aim_at(a, a.dummies.dummies[0].feet_pos());
    for (const int kind : {GN_FIRESTAR, GN_SMOKE, GN_SATCHEL}) {
        a.select_nade(kind);
        throw_one(a, 60.0f);
    }
    one_shot(a, 60.0f, false);
    a.set_unlimited_ammo(false);
    CHECK_F(a.nades.live.size() == 3 && a.bolts.flying.size() == 1, "%zu grenades and %zu shells out", a.nades.live.size(), a.bolts.flying.size());
}
bool empty(const SandboxApp& a) {
    return a.nades.live.empty() && a.bolts.flying.empty() && a.bolts.pulls.empty() && a.blasts.pulls.empty() && a.duel.smoke.empty() && length(a.blasts.push) == 0.0f && !a.nades.busy();
}
void test_cleanup(SandboxApp& a) {
    struct { const char* name; std::function<void()> go, back; } const ways[] = {
        {"teleport", [&] { a.teleport(TeleportId::HubSpawn); }, [] {}},
        {"reset", [&] { a.reset_player(); }, [] {}},
        {"drill", [&] { a.start_drill(); }, [&] { a.drill.stop(); }},
        {"duel", [&] { a.start_duel(); }, [&] { a.stop_duel(); }},
        {"rope swing", [&] { a.toggle_rope_mode(); }, [&] { a.toggle_rope_mode(); }},
        {"maneuver gear", [&] { a.toggle_gear_mode(); }, [&] { a.toggle_gear_mode(); }},
    };
    for (const auto& w : ways) {
        fill(a);
        w.go();
        run(a, 2.0f / 60.0f, 60.0f);
        CHECK_F(empty(a), "%s: %zu grenades and %zu shells stay", w.name, a.nades.live.size(), a.bolts.flying.size());
        CHECK_F(!a.nades_usable() || std::string(w.name) == "teleport" || std::string(w.name) == "reset", "no grenades in %s", w.name);
        w.back();
        run(a, 0.2f, 60.0f);
    }
}

// ---- The duel: the bot takes blasts, your own hurt you by the switch, and a round's end clears the arena
void test_duel(SandboxApp& a) {
    for (const bool own : {true, false}) {
        scene(a, PG_EPG);
        a.blasts.self_damage = own;
        a.start_duel();
        for (int i = 0; i < 600 && !a.duel.fighting(); ++i) run(a, 1.0f / 60.0f, 60.0f);
        CHECK_F(a.nades_usable(), "%s", "grenades in the duel");
        const float hp = a.duel.player_hp();
        a.stim.since_damage = 60.0f;
        a.set_unlimited_ammo(true);
        a.select_nade(GN_FRAG);
        a.cam_pitch_rad = -1.5f;
        prj_blast b{40.0f, 0.0f, 3.0f, 3.0f, 5.0f};
        a.explode(a.player_char.feet_pos + Vec3{0.3f, 0.0f, 0.1f}, b, BlastSource{-1, 0, "Test"}, {1, 1, 1});
        CHECK_F(own ? a.duel.player_hp() < hp - 20.0f : a.duel.player_hp() == hp, "own blast: %.0f to %.0f health", hp, a.duel.player_hp());
        CHECK_F((a.stim.since_damage == 0.0f) == own, "own blast stops the healing of Stim: %.1f s", a.stim.since_damage);
        a.blasts.push = {};
        const float bot = a.duel.bot_hp();
        a.explode(a.duel.bot_feet_pos() + Vec3{0.4f, 0.0f, 0.3f}, b, BlastSource{-1, 0, "Test"}, {1, 1, 1});
        CHECK_F(a.duel.bot_hp() < bot, "the bot: %.0f to %.0f health", bot, a.duel.bot_hp());
        // A kill by blast ends the round with a clean floor
        a.select_nade(GN_FIRESTAR);
        throw_one(a, 60.0f);
        b.damage = 500.0f;
        const int rounds = a.duel.player_rounds();
        a.explode(a.duel.bot_feet_pos() + Vec3{0.4f, 0.0f, 0.3f}, b, BlastSource{-1, 0, "Test"}, {1, 1, 1});
        run(a, 0.3f, 60.0f);
        CHECK_F((a.duel.player_rounds() == rounds + 1 || !a.duel.fighting()) && a.nades.live.empty(), "round won, %zu grenades left", a.nades.live.size());
        a.stop_duel();
        a.set_unlimited_ammo(false);
    }
    a.blasts.self_damage = SandboxSettings{}.blast_self_damage;
}

// ---- Many at once: bounded, and fast enough
void test_many(SandboxApp& a) {
    scene(a, PG_SIDEWINDER);
    a.dummies.row_mask = 7;
    a.dummies.per_row = kDummyMaxPerRow;
    a.dummies.rebuild();
    a.set_unlimited_ammo(true);
    for (int i = 0; i < 60; ++i) {
        a.select_nade(i % GN_COUNT);
        a.cam_yaw_rad = 0.02f * static_cast<float>(i % 20) - 0.2f;
        a.cam_pitch_rad = 0.05f;
        a.throw_nade(3.0f, 0.0f);
    }
    CHECK_F(a.nades.live.size() <= NadeRig::kMaxLive && a.nades.live.size() > 30, "%zu grenades at once", a.nades.live.size());
    const auto t0 = std::chrono::steady_clock::now();
    double worst = 0.0;
    std::vector<RenderBox> boxes;
    std::vector<OrientedBeam> beams;
    std::vector<RenderPuff> puffs;
    size_t most = 0;
    run(a, 3.0f, 60.0f, hold(true), [&] {
        const auto t = std::chrono::steady_clock::now();
        boxes.clear(), beams.clear(), puffs.clear();
        a.add_blast_visuals(a.eye_position(), boxes, beams, puffs);
        most = std::max(most, puffs.size());
        worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
    });
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 180.0;
    std::printf("       many at once: %.2f ms a frame, picture %.2f ms at worst, %zu puffs, %zu effects\n", ms, worst, most, a.blasts.fx.size());
    CHECK_F(ms < 12.0 && most <= BlastRig::kMaxPuffs && a.blasts.fx.size() <= BlastRig::kMaxFx, "%.2f ms a frame", ms);
    a.set_unlimited_ammo(false);
    run(a, 12.0f, 60.0f);
    CHECK_F(a.nades.live.size() <= 10, "%zu left, only satchels", a.nades.live.size());
    a.clear_blasts();
}

// ---- Unlimited Ammo in the sandbox: every weapon at 30 and 240 fps, switched while firing, reloading, charging and cooking
void test_unlimited(SandboxApp& a) {
    for (int gun = 0; gun < PG_GUN_COUNT; ++gun) {
        const pg_gun& g = a.pilot.data[gun];
        for (const float fps : {30.0f, 240.0f}) {
            scene(a, gun);
            if (g.needs_lock) a.blasts.armour.on = true;
            pg_state& st = a.pilot.st[gun];
            const int full = g.no_magazine ? 1 : g.clip_size;
            const auto pull_on = [&](float sec, const Each& each) {
                for (int i = 0; i < static_cast<int>(sec * fps); ++i) {
                    if (g.needs_lock) aim_at(a, a.blasts.armour.middle());
                    InputFrame in = hold(true, true);
                    if (g.fire_mode == PG_FIRE_AUTO && i > 0) in.fire_pressed = false;
                    if (g.charge_sec > 0.0f && !g.charge_fires_itself) in.fire_held = a.pilot.out.charge_frac < 1.0f;
                    a.step_frame(in, 1.0f / fps);
                    if (each) each();
                }
            };
            // On while it fires or charges
            pull_on(0.4f, {});
            a.set_unlimited_ammo(true);
            const uint32_t before = st.total_shots;
            int bad = 0;
            const float enough = std::min(9.0f, 1.0f + 1.6f * static_cast<float>(full) / pg_sustained_rate(&g));
            pull_on(enough, [&] { bad += st.ammo != full || a.pilot.out.reload_frac >= 0.0f || a.pilot.out.heat_frac > 0.0f; });
            const int shots = static_cast<int>(st.total_shots - before);
            CHECK_F(bad == 0 && shots > (g.needs_lock ? 1 : enough >= 9.0f ? 3 : full), "%s at %.0f fps: %d shots, %d bad frames", g.name, fps, shots, bad);
            // Off while it fires: from full, and it reloads again
            a.set_unlimited_ammo(false);
            CHECK_F(st.ammo == full && st.reload_left_sec <= 0.0f, "%s is full when it ends (%d)", g.name, st.ammo);
            if (g.no_magazine) continue;
            st.ammo = g.refill_per_sec > 0.0f ? 0 : g.clip_size / 2;
            InputFrame none{};
            run(a, 1.2f, fps, none);
            a.pilot.reload_asked = true;
            run(a, 0.2f, fps, none);
            CHECK_F(a.pilot.out.reload_frac >= 0.0f, "%s reloads", g.name);
            a.set_unlimited_ammo(true);
            run(a, 1.0f / fps, fps, none);
            CHECK_F(a.pilot.out.reload_frac < 0.0f && st.ammo == full, "%s: the switch ends the reload", g.name);
            const uint32_t then = st.total_shots;
            pull_on(3.0f, {});
            CHECK_F(st.total_shots > then, "%s fires on", g.name);
            a.set_unlimited_ammo(false);
        }
    }
    a.blasts.armour.on = false;
    // The sandbox's own four have no magazine: they never run out either way
    for (int i = 0; i < 4; ++i) {
        for (const bool on : {false, true}) {
            scene(a);
            a.set_unlimited_ammo(on);
            a.select_weapon(static_cast<WeaponId>(i));
            for (int k = 0; k < 60; ++k) run(a, 0.2f, 60.0f, hold(k % 2 == 0));
            CHECK_F(a.aim_stats.shots_fired >= 5, "%s, switch %d: %d shots", weapon_name(a.current_weapon), on, a.aim_stats.shots_fired);
        }
    }
    // Grenades: on and off while one is cooked
    for (const float fps : {30.0f, 240.0f}) {
        scene(a);
        a.set_unlimited_ammo(false);
        a.cam_pitch_rad = 0.9f;
        for (int kind = 0; kind < GN_COUNT; ++kind) {
            a.select_nade(kind);
            const int thrown = a.nades.thrown;
            run(a, 0.6f, fps, arm(true, true));
            a.set_unlimited_ammo(true);
            for (int i = 0; i < static_cast<int>(2.0f * fps) && a.nades.thrown == thrown; ++i) run(a, 1.0f / fps, fps);
            for (int k = 0; k < 4; ++k) throw_one(a, fps, 0.05f);
            CHECK_F(a.nades.thrown == thrown + 5 && !a.nades.busy(), "%s at %.0f fps: %d of 5 thrown", gn_get(kind)->name, fps, a.nades.thrown - thrown);
            a.clear_blasts(); // with satchels out the button would wait for a hold
            run(a, 0.6f, fps, arm(true, true));
            a.set_unlimited_ammo(false);
            CHECK_F(gn_hand_count(&a.nades.hand, kind) == gn_get(kind)->carried, "%s: all there when it ends", gn_get(kind)->name);
            for (int i = 0; i < static_cast<int>(2.0f * fps) && a.nades.busy(); ++i) run(a, 1.0f / fps, fps);
            CHECK_F(!a.nades.busy() && gn_hand_count(&a.nades.hand, kind) == gn_get(kind)->carried - 1, "%s: the next throw counts again", gn_get(kind)->name);
            a.clear_blasts();
        }
    }
    // Drills and the duel keep the limits, so their scores stay fair
    a.set_unlimited_ammo(true);
    CHECK_F(a.ammo_unlimited(), "%s", "in the range");
    a.start_drill();
    CHECK_F(!a.ammo_unlimited(), "%s", "not in a drill");
    a.drill.stop();
    a.start_duel();
    CHECK_F(!a.ammo_unlimited(), "%s", "not in the duel");
    a.stop_duel();
    // It wins over limited spare rounds
    scene(a, PG_ARCHER);
    a.set_tune({TunePart::Gun, PG_R201}, PGT_LIMITED_SPARE, 1.0f);
    a.select_weapon(pilot_weapon(PG_R201));
    run(a, 2.0f, 60.0f);
    a.pilot.st[PG_R201].spare = 1;
    a.set_unlimited_ammo(false);
    a.set_unlimited_ammo(true);
    const uint32_t shot = a.pilot.st[PG_R201].total_shots;
    run(a, 40.0f, 60.0f, hold(true));
    CHECK_F(a.pilot.st[PG_R201].total_shots - shot > 400, "it wins over limited spare rounds (%u shots)", a.pilot.st[PG_R201].total_shots - shot);
    a.set_unlimited_ammo(false);
    a.reset_titanfall();
}

// ---- Settings: saved, marked, reset; old files and unknown grenades load
void test_settings(SandboxApp& a) {
    a.reset_titanfall();
    CHECK_F(a.titanfall_changes() == 0, "%d changes", a.titanfall_changes());
    a.set_tune({TunePart::Grenade, GN_FRAG}, GNT_FUSE, 1.5f);
    a.set_tune({TunePart::Gun, PG_EPG}, PGT_BLAST_RADIUS, pgt_default(PG_EPG, PGT_BLAST_RADIUS) * 2.0f);
    a.blasts.self_push = 2.5f;
    a.blasts.self_damage = false;
    a.blasts.effects = 0.3f;
    a.blasts.armour.on = true;
    a.set_unlimited_ammo(true);
    a.nades.on = false;
    a.sniper_assist = true;
    a.select_nade(GN_SMOKE);
    CHECK_F(a.titanfall_changes() == 9, "%d changes marked", a.titanfall_changes());
    const std::string ini = serialize_sandbox_settings_ini(a.capture_settings());
    a.reset_titanfall();
    a.select_nade(GN_FRAG);
    CHECK_F(a.titanfall_changes() == 0 && a.nades.data[GN_FRAG].fuse_sec == gn_get(GN_FRAG)->fuse_sec && a.nades.on, "%d after the reset", a.titanfall_changes());
    SandboxSettings back{};
    CHECK_F(deserialize_sandbox_settings_ini(ini, back), "%s", "read back");
    a.apply_settings(back, false);
    CHECK_F(a.titanfall_changes() == 9 && a.nades.data[GN_FRAG].fuse_sec == 1.5f && a.blasts.self_push == 2.5f && !a.blasts.self_damage && a.blasts.armour.on && a.unlimited_ammo && !a.nades.on && a.sniper_assist && a.nades.kind == GN_SMOKE,
            "%d changes loaded", a.titanfall_changes());
    SandboxSettings old{};
    CHECK_F(deserialize_sandbox_settings_ini("gun_audio_volume=0.5\nweapon_selected=16\ngrenade_selected=nonsense\n", old) && old.grenades && old.grenade_selected == 0 && old.blast_self_push == 1.5f && old.weapon_selected == 16,
            "%s", "an old file loads with the new things at their defaults");
    a.apply_settings(SandboxSettings{}, false);
    a.reset_titanfall();
    CHECK_F(static_cast<int>(pilot_weapon(PG_EPG)) == static_cast<int>(pilot_weapon(PG_LSTAR)) + 1 || PG_EPG > PG_LSTAR, "%s", "new guns come last");
}

// ---- Stick assist: off with the snipers unless switched on, the other devices keep theirs
void test_assist(SandboxApp& a) {
    for (const int gun : {PG_LONGBOW, PG_KRABER, PG_DOUBLE_TAKE, PG_CHARGE_RIFLE, PG_R201, PG_EPG, PG_SOFTBALL, PG_ARCHER}) {
        for (const bool on : {false, true}) {
            StrafeDummy& d = scene(a, gun);
            a.sniper_assist = on;
            a.assist.enabled = true;
            const Vec3 chest = d.zone_aim_point(DummyZone::UpperBody);
            aim_at(a, chest + Vec3{0.3f, 0.0f, 0.0f});
            InputFrame in = hold(false, true);
            in.look_stick_x = 0.25f;
            in.left_stick_x = in.move_right = 0.3f;
            float slow = 1.0f;
            run(a, 0.5f, 60.0f, in, [&] { slow = std::min(slow, a.assist.out.slow); });
            const bool none = gun == PG_LONGBOW || gun == PG_KRABER || gun == PG_DOUBLE_TAKE || gun == PG_CHARGE_RIFLE || gun == PG_ARCHER;
            CHECK_F((slow < 0.99f) == (on || !none), "%s, switch %s: slowed to %.2f", pg_gun_get(gun)->name, on ? "on" : "off", slow);
        }
    }
    a.sniper_assist = false;
}

// ---- Touch: a throw button that covers nothing, held to cook, and Set off while satchels are out
void test_touch() {
    for (const TouchFpsPreset preset : {TouchFpsPreset::TwoThumb, TouchFpsPreset::Claw}) {
        for (const float w : {1280.0f, 1560.0f, 1024.0f}) {
            TouchInputAdapter t;
            t.set_fps_preset(preset);
            t.set_viewport(w, 720.0f);
            t.set_reload_available(true);
            t.set_grenades(false, "Frag 2", false);
            CHECK_F(t.slot_is_auto_hidden(TouchControlSlot::Throw) && t.slot_is_auto_hidden(TouchControlSlot::SetOff), "%s", "no buttons without grenades");
            t.set_grenades(true, "Frag 2", true);
            for (const TouchControlSlot slot : {TouchControlSlot::Throw, TouchControlSlot::SetOff}) {
                float x = 0.0f, y = 0.0f;
                CHECK_F(!t.slot_is_auto_hidden(slot) && t.slot_screen_center(slot, x, y), "%s is there", touch_control_slot_name(slot));
                t.on_finger_down(3, x, y);
                const TouchFrameOutput o = t.sample_and_consume(1.0f / 60.0f);
                CHECK_F(slot == TouchControlSlot::Throw ? o.throw_pressed && o.throw_held && !o.set_off_pressed : o.set_off_pressed && !o.throw_pressed, "tap at %.0f %.0f", x, y);
                CHECK_F(!o.fire_pressed && !o.reload_pressed && !o.weapon_next_pressed, "%s", "and nothing else");
                const TouchFrameOutput held = t.sample_and_consume(1.0f / 60.0f);
                CHECK_F(held.throw_held == (slot == TouchControlSlot::Throw) && !held.throw_pressed, "%s", "held");
                t.on_finger_up(3, x, y);
                CHECK_F(!t.sample_and_consume(1.0f / 60.0f).throw_held, "%s", "let go");
            }
        }
    }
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
    if (want("launchers")) { test_launchers(app); test_armour(app); test_jumps(app); }
    if (want("grenades")) { test_grenades(app); test_hand(app); test_many(app); }
    if (want("unlimited")) test_unlimited(app);
    if (want("walls")) test_walls(app);
    if (want("rest")) { test_cleanup(app); test_duel(app); test_assist(app); test_touch(); test_settings(app); }
    std::printf("\nexplosives_test %s: %d passed, %d failed\n", part.c_str(), g_pass, g_fail);
    return g_fail || g_pass == 0 ? 1 : 0;
}
