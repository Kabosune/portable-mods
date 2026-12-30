#pragma once

// Live state of mods/aim-assist (stick, touch, mouse, trackpad, gyro) and of the Smart Pistol's lock-on (mods/pilot-guns/core/smart_lock)
// for the sandbox. SandboxApp::step_aim_assist and step_pilot_gun drive them; the modules do the rest.

#include "aim_assist.h"
#include "look_stick.h"
#include "math_types.h"
#include "range_dummy.h"
#include "smart_lock.h"
#include "weapons.h"

#include <array>
#include <cmath>
#include <vector>

namespace sb {

constexpr float kInch = PG_METERS_PER_UNIT;

// Something to aim at: a range dummy (id = its index), the duel bot or an armoured target
constexpr int   kDuelBotTargetId = 1000;
constexpr int   kArmourTargetId  = 2000; // and its number
constexpr float kTargetHalfWidth = 16.0f * kInch; // of the game's collision box; the height is the target's own
struct AimTarget {
    int   id = -1;
    Vec3  feet{}, velocity{}, chest{}, head{};
    float height = kDummyStandHeight, max_hp = 100.0f;
    bool  center_clear = false, chest_clear = false; // no wall between the eye and that point
    float half_width = kTargetHalfWidth, chest_radius = 11.0f * kInch, head_radius = 13.0f * kInch;
    float radius() const { return std::sqrt(2.0f * half_width * half_width + 0.25f * height * height); } // half the diagonal of its box
    Vec3  center() const { return feet + Vec3{0.0f, 0.0f, 0.5f * height}; }
};

// One switch and one strength per look device, by asst_device
struct AssistDevices {
    std::array<bool, ASST_DEVICE_COUNT>  on{true, true, false, false, true};
    std::array<float, ASST_DEVICE_COUNT> strength{};
    AssistDevices() { for (int d = 0; d < ASST_DEVICE_COUNT; ++d) strength[d] = asst_device_usual(d); }
    int changes(const AssistDevices& def) const {
        int n = 0;
        for (int d = 0; d < ASST_DEVICE_COUNT; ++d) n += (on[d] != def.on[d]) + (strength[d] != def.strength[d]);
        return n;
    }
};
inline const char* assist_device_key(int d) { // in the settings file: aim_assist_<key> and aim_assist_<key>_strength
    static constexpr const char* keys[ASST_DEVICE_COUNT] = {"stick", "touch", "mouse", "trackpad", "gyro"};
    return keys[d];
}

struct AimAssistRig {
    bool  enabled  = true; // every device
    float strength = 1.0f; // 0 .. ASST_MAX_STRENGTH, 1 = normal, every device
    AssistDevices devices;
    bool  override_on = false;        // one strength instead of the shared one times the device's; switches no device on
    float override_strength = 1.0f;  // 0 .. ASST_MAX_STRENGTH
    int   last_used = -1;  // asst_device the player looked around with last, with or without assist
    bool  touch_held = false, touch_edge = false; // this frame: a finger looks around or moves the player; edge turning
    bool  overlay  = false;
    asst_cfg cfg{};                // the game's values with the player's changes; strength is set every step
    bool  game_stick = false;      // look stick turns at Titanfall 2's speeds instead of weighty-aim's (look_stick.h)
    ls_cfg   stick{};
    ls_state stick_st{};
    asst_state  st{};
    asst_output out{};
    std::vector<AimTarget> targets; // as of the last aim step

    AimAssistRig() {
        asst_defaults(&cfg, kInch);
        ls_defaults(&stick);
        reset();
    }
    void reset() {
        asst_reset(&st);
        out = {};
        out.target = -1;
        out.slow = 1.0f;
    }
};

struct SmartLockRig {
    sl_cfg   cfg{};
    sl_state st{};
    std::vector<AimTarget> targets; // as of the last gun step
    SmartLockRig() { sl_cfg_smart_pistol(&cfg, kInch); }
};

// How the aim-down-sights pull works with a weapon. mods/pilot-guns: from the game's files, where the Longbow, the Kraber
// and the Charge Rifle name no class and so get the usual one. The sandbox's own: our choice.
inline asst_pull_class weapon_pull_class(const WeaponStats& w) {
    if (w.gun < 0) return w.is_shotgun ? ASST_PULL_BROAD : ASST_PULL_PRECISE;
    const pg_class c = pg_gun_get(w.gun)->gun_class;
    if (w.gun == PG_EPG) return ASST_PULL_NONE;
    if (w.gun == PG_SIDEWINDER || w.gun == PG_MGL) return ASST_PULL_BROAD;
    return c == PG_CLASS_SMG || c == PG_CLASS_SHOTGUN || w.gun == PG_SMART_PISTOL || w.gun == PG_MOZAMBIQUE ? ASST_PULL_BROAD : ASST_PULL_PRECISE;
}
// Weapons whose files switch the stick's aim assist off: the three sniper rifles, and the Charge Rifle, MGL, Thunderbolt and
// Archer against people. The other launchers have it
inline bool weapon_no_stick_assist(const WeaponStats& w) {
    switch (w.gun) {
    case PG_LONGBOW: case PG_KRABER: case PG_DOUBLE_TAKE: case PG_CHARGE_RIFLE: case PG_MGL: case PG_THUNDERBOLT: case PG_ARCHER: return true;
    default: return false;
    }
}
inline float weapon_pull_from(const WeaponStats& w) { // share of the zoom at which the pull starts
    return w.gun >= 0 && pg_gun_get(w.gun)->gun_class == PG_CLASS_SMG ? 0.05f : w.gun == PG_COLD_WAR ? 0.05f : 0.2f;
}
inline float weapon_pull_to(const WeaponStats& w) { // and at which it is over
    return w.gun == PG_SPITFIRE ? 0.6f : (w.gun == PG_DEVOTION ? 0.7f : 1.0f);
}

} // namespace sb
