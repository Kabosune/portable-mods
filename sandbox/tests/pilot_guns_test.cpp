// Headless integration test for mods/pilot-guns: the real SandboxApp + Jolt world, scripted input only.
// Every gun is picked, aimed, fired at the range dummies, reloaded, and compared across frame rates.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"

#include <cmath>
#include <cstdio>
#include <cstring>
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
            std::printf("[PASS] %s\n", _buf);                                      \
        } else {                                                                   \
            g_fail++;                                                              \
            std::fprintf(stderr, "[FAIL] %s (%s:%d)\n", _buf, __FILE__, __LINE__); \
        }                                                                          \
    } while (0)

struct Result {
    std::vector<float> t; // time of the frame each shot was fired in
    float peak_up = 0.0f, side = 0.0f;
};

// One run of frames with the trigger held, tapped every frame, or left alone
using RangeBot = SandboxApp::RangeBot;
enum class Trigger { None, Hold, Mash };
Result run(SandboxApp& a, float sec, float fps, Trigger trig, bool aim = false, InputFrame base = {}) {
    Result r;
    const float dt = 1.0f / fps, pitch0 = a.cam_pitch_rad, yaw0 = a.cam_yaw_rad;
    const int frames = static_cast<int>(sec * fps + 0.5f);
    for (int i = 0; i < frames; ++i) {
        InputFrame in = base;
        in.ads_held = aim;
        in.fire_held = trig != Trigger::None;
        in.fire_pressed = trig == Trigger::Mash || (trig == Trigger::Hold && i == 0);
        if (a.pilot_gun_out() && weapon_gun(a.weapon())->charge_sec > 0.0f) in.fire_held = trig != Trigger::None && a.pilot.out.charge_frac < 1.0f; // let go when it is charged
        a.step_frame(in, dt);
        for (int s = 0; s < a.pilot.out.shot_count; ++s) r.t.push_back(static_cast<float>(i) * dt + a.pilot.out.shots[s].time_sec);
        r.peak_up = std::max(r.peak_up, (a.cam_pitch_rad - pitch0) * kRadToDeg);
        r.side = std::max(r.side, std::fabs(a.cam_yaw_rad - yaw0) * kRadToDeg);
    }
    return r;
}

float hspeed(const SandboxApp& a) { return qm_horiz_speed(a.qm_state.vel); }

void draw(SandboxApp& a, int gun, uint32_t seed = 5) {
    pg_init(&a.pilot.st[gun], gun, seed);
    a.select_weapon(WeaponId::AutoRifle);
    a.select_weapon(pilot_weapon(gun));
    run(a, 1.4f, 120.0f, Trigger::None); // longest deploy is 1.13 s
}

void test_every_gun(SandboxApp& a) {
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun* g = pg_gun_get(i);
        a.range_bot = RangeBot::Off;
        a.teleport(TeleportId::AimingRange);
        draw(a, i);
        CHECK_F(a.weapon().gun == i && a.pilot_state().ammo == g->clip_size && a.pilot_gun_out(), "%s is out with %d rounds", g->name, a.pilot_state().ammo);

        // Aim: real zoom, and the aimed cone, which most guns do not have
        const float hip_fov = a.current_world_fovy;
        run(a, 0.5f, 120.0f, Trigger::None, true);
        const float zoom = std::tan(0.5f * hip_fov * kDegToRad) / std::tan(0.5f * a.current_world_fovy * kDegToRad);
        CHECK_F(std::fabs(zoom - pg_zoom_magnification(g)) < 0.01f && std::fabs(a.pilot.out.spread_deg - g->spread_ads_deg[0]) < 1e-3f, "%s aims at %.2fx", g->name, zoom);

        if (g->needs_lock) continue; // explosives_test fires it, at something it can lock on to
        const bool shells = g->gun_class == PG_CLASS_LAUNCHER; // slow or lobbed: explosives_test aims them

        // The scripted bot tracks a dummy and fires a string at it
        a.dummies.rebuild();
        a.range_bot = RangeBot::DummyBody;
        const uint32_t before = a.pilot_state().total_shots;
        run(a, std::max(1.2f, 3.5f / pg_sustained_rate(g)), 120.0f, Trigger::None, true);
        a.range_bot = RangeBot::Off;
        const DummyStats ds = a.dummies.aggregate_stats();
        const uint32_t fired = a.pilot_state().total_shots - before;
        CHECK_F(fired >= (shells ? 1u : 2u) && (shells || (ds.total_hits() > 0 && ds.damage > 0.0f)) && (a.pilot_state().ammo < g->clip_size || g->no_magazine),
                "%s fired %u, hit %d, %.0f damage", g->name, fired, ds.total_hits(), ds.damage);

        // R reloads and the magazine comes back on time
        const bool loads = !g->no_magazine && g->refill_per_sec <= 0.0f; // the Charge Rifle has no magazine, the L-STAR's fills up by itself
        run(a, 0.4f, 120.0f, Trigger::None);
        if (a.pilot.out.reload_frac < 0.0f && a.pilot_state().ammo < g->clip_size) a.pilot.reload_asked = true;
        run(a, 0.05f, 120.0f, Trigger::None);
        CHECK_F((a.pilot.out.reload_frac >= 0.0f) == loads, "%s is %s", g->name, loads ? "reloading" : "not reloading");
        run(a, g->reload_empty_sec + static_cast<float>(g->clip_size) * g->reload_round_sec + g->reload_end_sec + 0.1f, 120.0f, Trigger::None);
        CHECK_F(a.pilot.out.reload_frac < 0.0f && a.pilot_state().ammo == g->clip_size, "%s has %d rounds again", g->name, a.pilot_state().ammo);

        // Recoil goes away by itself; only the lasting part stays
        const float pitch = a.cam_pitch_rad;
        const Result kick = run(a, 0.5f + g->charge_sec, 120.0f, g->fire_mode == PG_FIRE_AUTO ? Trigger::Hold : Trigger::Mash, true);
        run(a, 2.0f, 120.0f, Trigger::None); // hip again: the slow drift of an aimed SMG ends too
        const float left = (a.cam_pitch_rad - pitch) * kRadToDeg;
        const bool lasting = g->perm_pitch_deg != 0.0f || g->perm_pitch_random_deg != 0.0f;
        CHECK_F(kick.peak_up + kick.side > 0.1f && (lasting || std::fabs(left) < 0.03f + 2.0f * g->drift_hip_pitch_deg[0]), "%s kicked %.2f up / %.2f side, %.2f left", g->name, kick.peak_up, kick.side, left);
    }
}

void test_cadence(SandboxApp& a) {
    a.teleport(TeleportId::AimingRange);
    for (const int gun : {PG_CAR, PG_R97, PG_RE45, PG_FLATLINE, PG_G2A5, PG_HEMLOK}) {
        const pg_gun* g = pg_gun_get(gun);
        std::vector<float> ref;
        for (const float fps : {240.0f, 144.0f, 60.0f, 30.0f}) {
            draw(a, gun);
            const Result r = run(a, 1.0f, fps, g->fire_mode == PG_FIRE_AUTO ? Trigger::Hold : Trigger::Mash);
            if (fps == 240.0f) ref = r.t;
            const float tol = g->fire_mode == PG_FIRE_AUTO ? 0.001f : 0.12f; // pulls land on frames, so semi-autos drift a little
            CHECK_F(!r.t.empty() && std::abs(static_cast<int>(r.t.size()) - static_cast<int>(ref.size())) <= (g->fire_mode == PG_FIRE_AUTO ? 0 : 1) &&
                    std::fabs(r.t.back() - ref[std::min(r.t.size(), ref.size()) - 1]) < tol + (r.t.size() > ref.size() ? 0.5f : 0.0f),
                    "%s: %zu shots in 1 s at %.0f fps (%zu at 240)", g->name, r.t.size(), fps, ref.size());
        }
    }
    draw(a, PG_HEMLOK);
    const Result held = run(a, 1.5f, 60.0f, Trigger::Hold);
    CHECK_F(held.t.size() == 3, "holding the Hemlok fires one burst (%zu)", held.t.size());
    draw(a, PG_G2A5);
    const Result one = run(a, 1.0f, 60.0f, Trigger::Hold);
    CHECK_F(one.t.size() == 1, "holding the G2A5 fires once (%zu)", one.t.size());
}

void test_damage(SandboxApp& a) {
    const WeaponStats car = weapon_defaults(pilot_weapon(PG_CAR));
    CHECK_F(std::fabs(weapon_damage_at_distance(car, 10.0f) - 25.0f) < 1e-3f && std::fabs(weapon_damage_at_distance(car, 38.1f) - 13.0f) < 0.01f,
            "CAR %.1f at 10 m, %.1f at 38.1 m", weapon_damage_at_distance(car, 10.0f), weapon_damage_at_distance(car, 38.1f));
    CHECK_F(std::fabs(weapon_zone_mult(car, true, 10.0f, 4.0f) - 1.5f) < 1e-4f && weapon_zone_mult(car, false, 10.0f, 0.75f) == 1.0f &&
            weapon_zone_mult(weapon_defaults(WeaponId::AutoRifle), true, 10.0f, 4.0f) == 4.0f, "%s", "own headshot rule, others unchanged");
    // A real hit on a dummy takes exactly the table's damage
    a.teleport(TeleportId::AimingRange);
    for (const RangeBot bot : {RangeBot::DummyBody, RangeBot::DummyHead}) {
        draw(a, PG_G2A5);
        run(a, 0.5f, 120.0f, Trigger::None, true); // sights up, so the shot goes where the bot aims
        const DummyZone want = bot == RangeBot::DummyHead ? DummyZone::Head : DummyZone::UpperBody;
        const float expect = bot == RangeBot::DummyHead ? 60.0f : 40.0f;
        a.range_bot = bot;
        DummyStats ds{};
        for (int i = 0; i < 600 && ds.zone_hits[static_cast<int>(want)] == 0; ++i) {
            a.dummies.rebuild(); // fresh health and counts: one shot at a time
            InputFrame in{};
            in.ads_held = true;
            a.step_frame(in, 1.0f / 120.0f);
            ds = a.dummies.aggregate_stats();
        }
        a.range_bot = RangeBot::Off;
        CHECK_F(ds.total_hits() == 1 && std::fabs(ds.damage - expect) < 0.01f, "G2A5 %s hit takes %.1f",
                bot == RangeBot::DummyHead ? "head" : "body", ds.damage);
    }
}

void test_movement(SandboxApp& a) {
    InputFrame fwd{};
    fwd.move_forward = 1.0f;
    a.teleport(TeleportId::HubSpawn);
    draw(a, PG_R201);
    run(a, 1.5f, 120.0f, Trigger::None, false, fwd);
    const float sprint = hspeed(a);
    CHECK_F(a.pilot_state().lowered > 0.99f && sprint > 5.0f, "gun lowered at a sprint, %.2f m/s", sprint);
    const Result r = run(a, 0.6f, 120.0f, Trigger::Hold, false, fwd);
    CHECK_F(!r.t.empty() && std::fabs(r.t[0] - pg_gun_get(PG_R201)->raise_sec) < 0.02f, "first shot %.3f s after the trigger", r.t.empty() ? -1.0f : r.t[0]);
    a.teleport(TeleportId::HubSpawn);
    run(a, 1.2f, 120.0f, Trigger::None, true, fwd);
    const float aimed = hspeed(a);
    CHECK_F(std::fabs(aimed - 0.5f * PG_RUN_SPEED_U * PG_METERS_PER_UNIT) < 0.25f && aimed < 0.5f * sprint, "aimed walk %.2f m/s", aimed);
    // The old weapons do not touch movement
    a.select_weapon(WeaponId::AutoRifle);
    a.teleport(TeleportId::HubSpawn);
    run(a, 1.5f, 120.0f, Trigger::None, true, fwd);
    CHECK_F(std::fabs(hspeed(a) - sprint) < 0.05f, "auto rifle still runs at %.2f m/s while aiming", hspeed(a));
}

// The camera rolls by exactly the gun's recoil roll, nothing on top; the setting takes it away
void test_roll(SandboxApp& a) {
    a.teleport(TeleportId::AimingRange);
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        const pg_gun* g = pg_gun_get(i);
        if (g->needs_lock) continue;
        const float one = g->kick_roll_hard * (g->kick_roll_deg + g->kick_roll_max_deg);
        float most[3] = {0.0f, 0.0f, 0.0f}, extra = 0.0f, tilt = 0.0f;
        for (const int shown : {0, 1, 2}) { // level, the default half, the game's full strength
            a.pilot_gun_roll = 0.5f * static_cast<float>(shown);
            for (const float fps : {30.0f, 60.0f, 144.0f}) {
                for (const bool aim : {false, true}) {
                    draw(a, i);
                    for (int k = 0; k < static_cast<int>(1.5f * fps); ++k) {
                        run(a, 1.0f / fps, fps, g->fire_mode == PG_FIRE_AUTO ? Trigger::Hold : Trigger::Mash, aim);
                        const CameraBasis b = a.view_basis();
                        const float roll = std::atan2(-b.right.z, b.up.z) * kRadToDeg;
                        most[shown] = std::max(most[shown], std::fabs(roll));
                        extra = std::max(extra, std::fabs(roll - a.pilot.out.cam_roll_deg));
                        tilt = std::max(tilt, std::fabs(a.pilot.out.model_deg[2] + roll));
                    }
                }
            }
        }
        CHECK_F(most[0] < 1e-3f && extra < 1e-3f && tilt < 1e-3f && most[2] >= 0.5f * one && most[2] < 2.6f * one + 0.4f &&
                std::fabs(most[1] - 0.5f * most[2]) < 1e-3f,
                "%s rolls the view by %.2f deg at most, %.2f at half, %.3f when off, gun level within %.3f", g->name, most[2], most[1], most[0], tilt);
    }
    a.pilot_gun_roll = 0.4f;
    SandboxSettings back{};
    CHECK_F(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), back) && std::fabs(back.pilot_gun_roll - 0.4f) < 1e-4f &&
            SandboxSettings{}.pilot_gun_roll == 0.5f && SandboxApp{}.pilot_gun_roll == 0.5f, "roll setting is saved (%.2f)", back.pilot_gun_roll);
    a.pilot_gun_roll = 0.5f;
}

// A save from the build whose default was 1 moves to 0.5 once; every other saved value and later choices stay
void test_roll_default() {
    const std::string dir = "pilot_guns_test_", ini = dir + "settings.ini", marker = dir + "default_pilot_gun_roll.txt";
    const auto start = [&](float saved, bool fresh) { // the file as it is after the next start
        if (fresh) std::remove(marker.c_str());
        SandboxSettings s{};
        s.pilot_gun_roll = saved;
        s.weapon_selected = 5;
        s.mouse_sens_deg_per_px = 0.031f;
        save_sandbox_settings_file(ini, s);
        SandboxApp a;
        a.settings_autosave = false;
        a.data_dir = dir;
        a.settings_path = ini;
        a.migrate_pilot_gun_roll();
        SandboxSettings got{};
        load_sandbox_settings_file(ini, got);
        s.pilot_gun_roll = got.pilot_gun_roll;
        CHECK_F(serialize_sandbox_settings_ini(got) == serialize_sandbox_settings_ini(s), "saved %.2f: every other setting is kept", saved);
        return got.pilot_gun_roll;
    };
    const float moved = start(1.0f, true), later = start(1.0f, false), own = start(0.3f, true), level = start(0.0f, true);
    CHECK_F(moved == 0.5f && later == 1.0f && std::fabs(own - 0.3f) < 1e-4f && level == 0.0f,
            "old default 1 -> %.2f, 1 picked later stays %.2f, own 0.3 stays %.2f, own 0 stays %.2f", moved, later, own, level);
    // No save yet: nothing is written, and a first save with 1 is kept
    std::remove(marker.c_str());
    std::remove(ini.c_str());
    SandboxApp a;
    a.settings_autosave = false;
    a.data_dir = dir;
    a.settings_path = ini;
    a.migrate_pilot_gun_roll();
    SandboxSettings none{};
    CHECK_F(!load_sandbox_settings_file(ini, none) && start(1.0f, false) == 1.0f, "%s", "a new player's own 1 is kept");
    std::remove(marker.c_str());
    std::remove(ini.c_str());
}

// Modes without weapons keep their own keys and speed: no gun is out there, and it is back afterwards
void test_modes(SandboxApp& a) {
    a.teleport(TeleportId::HubSpawn);
    draw(a, PG_R201);
    a.toggle_wall_ride_mode();
    CHECK_F(a.wallride.active && !a.pilot_gun_out(), "%s", "no gun in Wall Ride");
    a.toggle_wall_ride_mode();
    a.toggle_web_mode();
    CHECK_F(a.web.active && !a.pilot_gun_out(), "%s", "no gun in Web Swing");
    a.toggle_web_mode();
    a.toggle_rope_mode();
    CHECK_F(a.rope.active && !a.pilot_gun_out(), "%s", "no gun in Rope Swing");
    a.toggle_rope_mode();
    a.parkour.active = true;
    CHECK_F(!a.pilot_gun_out(), "%s", "no gun in Parkour");
    a.parkour.active = false;
    const uint32_t before = a.pilot_state().total_shots;
    run(a, 0.5f, 120.0f, Trigger::Hold);
    CHECK_F(a.pilot_gun_out() && a.pilot_state().total_shots > before, "%s", "the R-201 fires again afterwards");
}

void test_selection(SandboxApp& a) {
    WeaponId id = WeaponId::AutoRifle;
    std::string order;
    for (int c = 0; c < PG_CLASS_COUNT; ++c) {
        int in_class = 0;
        for (int i = 0; i < PG_GUN_COUNT; ++i) in_class += pg_gun_get(i)->gun_class == c;
        for (int k = 0; k < in_class; ++k) { id = next_pilot_weapon(id, c); order += std::string(weapon_key(id)) + " "; }
    }
    CHECK_F(order == "car alternator r97 volt re45 p2016 wingman smartpistol wingmanelite mozambique r201 flatline hemlok g2a5 r101 "
                     "spitfire devotion lstar eva8 mastiff longbow chargerifle kraber doubletake epg softball sidewinder coldwar mgl thunderbolt archer ", "class keys: %s", order.c_str());
    bool keys_ok = true;
    for (int i = 0; i < kWeaponCount; ++i) {
        WeaponId back{};
        keys_ok = keys_ok && weapon_from_key(weapon_key(static_cast<WeaponId>(i)), back) && static_cast<int>(back) == i;
    }
    CHECK_F(keys_ok, "%d weapon keys are unique", kWeaponCount);
    // Swapping mid-recoil gives the camera back
    a.teleport(TeleportId::AimingRange);
    draw(a, PG_R201);
    const float pitch = a.cam_pitch_rad, yaw = a.cam_yaw_rad;
    run(a, 0.5f, 120.0f, Trigger::Hold);
    a.select_weapon(WeaponId::Sniper);
    CHECK_F(std::fabs(a.cam_pitch_rad - pitch) < 1e-4f && std::fabs(a.cam_yaw_rad - yaw) < 1e-4f, "camera is %.4f rad off after a swap", a.cam_pitch_rad - pitch);
    // A reset in the middle of a string starts with a level view and keeps it
    draw(a, PG_R201);
    run(a, 0.5f, 120.0f, Trigger::Hold);
    a.reset_player();
    const float fresh = a.cam_pitch_rad;
    run(a, 1.0f, 120.0f, Trigger::None);
    CHECK_F(std::fabs(a.cam_pitch_rad - fresh) < 1e-4f, "view moved %.4f rad after a reset", a.cam_pitch_rad - fresh);
    // Saved choice survives; recoil can be switched off
    a.select_weapon(pilot_weapon(PG_VOLT));
    SandboxSettings back{};
    CHECK_F(deserialize_sandbox_settings_ini(serialize_sandbox_settings_ini(a.capture_settings()), back) &&
            back.weapon_selected == static_cast<int>(pilot_weapon(PG_VOLT)), "saved weapon %d", back.weapon_selected);
    a.weapon_recoil_enabled = false;
    draw(a, PG_WINGMAN);
    const Result still = run(a, 1.0f, 120.0f, Trigger::Mash);
    CHECK_F(still.t.size() >= 2 && still.peak_up == 0.0f && still.side == 0.0f, "recoil off: %.3f deg", still.peak_up);
    a.weapon_recoil_enabled = true;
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
    CHECK_F(app.weapon().gun == PG_CAR && SandboxSettings{}.weapon_selected == static_cast<int>(app.current_weapon),
            "CAR selected on startup and reset (%d)", app.weapon().gun);
    SandboxSettings saved{}, unsaved{};
    deserialize_sandbox_settings_ini("weapon_selected=0\n", saved);
    deserialize_sandbox_settings_ini("aim_assist=1\n", unsaved);
    CHECK_F(saved.weapon_selected == 0 && unsaved.weapon_selected == static_cast<int>(pilot_weapon(PG_CAR)),
            "a saved Auto Rifle stays, a file without a weapon gets the CAR (%d, %d)", saved.weapon_selected, unsaved.weapon_selected);
    test_selection(app);
    test_every_gun(app);
    test_roll(app);
    test_roll_default();
    test_cadence(app);
    test_damage(app);
    test_movement(app);
    test_modes(app);
    std::printf("\npilot_guns_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
