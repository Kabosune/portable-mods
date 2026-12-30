#pragma once

// Explosions in the sandbox (mods/projectiles/core/blast): who is near, what they get, and what it looks like. Launchers and
// grenades share it. SandboxApp::blast and step_blasts drive it (sandbox_blasts.cpp).

#include "armour_target.h"
#include "blast.h"
#include "grenades.h"
#include "math_types.h"
#include "range_common.h"

#include <cstdint>
#include <vector>

namespace sb {

// Who or what an explosion can reach. index: of the dummy or disc
struct Victim {
    enum Kind : int { Dummy = 0, Bot, Armour, Player, Disc };
    Kind     kind  = Dummy;
    int      index = 0;
    prj_body body{};
};

// What a blast belongs to
struct BlastSource {
    int         weapon  = -1;     // sb::WeaponId, -1 = a grenade
    uint32_t    pull    = 0;      // BoltPull of that shot
    const char* name    = "";
    bool        quiet   = false;  // a tick of fire or smoke: no text and no marker for every one
    bool        push    = true;
    bool        spares_player = false;
};

// Something short to look at. Only for show
struct BlastFx {
    enum Kind : int { Explosion = 0, Shock, Zap, Trail, Spark, Implosion };
    Kind     kind = Explosion;
    Vec3     at{}, to{};          // to: end of a zap
    Vec3     color{1.0f, 0.6f, 0.2f};
    float    size = 1.0f;         // meters
    float    age = 0.0f, life = 0.5f;
    uint32_t seed = 0;
};

// Slowed and dazzled by an Arc Grenade
struct Shocked {
    gn_shock shock{};
    float    age = 1e9f;
    float    strength() const { return gn_shock_strength(&shock, age); }
};

struct BlastRig {
    static constexpr size_t kMaxFx    = 160;
    static constexpr size_t kMaxPuffs = 420;
    static constexpr float  kTopSpeed = 25.4f; // m/s a push can give at most: 1000 units per second
    static constexpr float  kTopPush  = 15.0f; // m/s one blast of your own can add

    ArmourTargets armour;

    // The player's choices
    float self_push   = 1.5f;     // times the push of your own blast on you. A guess: the game's value for a pilot is not known
    bool  self_damage = true;     // only where the player has health: the duel
    float effects     = 1.0f;     // flashes and screen shake, 0 = none

    // On their way to the player's body: used up by the next physics step
    Vec3  push{};
    float slide_sec = 0.0f;       // the ground holds the player less for a moment after a push
    struct Pull { prj_pull pull{}; Vec3 at{}; };
    std::vector<Pull> pulls;      // that act right now
    Shocked player_shock, bot_shock;
    std::array<Shocked, ArmourTargets::kCount> armour_shock;
    std::vector<Shocked> dummy_shock;

    std::vector<BlastFx> fx;
    float    shake = 0.0f;        // 0 .. 1
    float    flash = 0.0f;        // of a blast close by, 0 .. 1
    float    clock = 0.0f;
    uint32_t next_seed = 1;
    int      blasts_dealt = 0;    // since the start, for tests

    void add_fx(BlastFx f) {
        f.seed = next_seed++;
        if (fx.size() >= kMaxFx) fx.erase(fx.begin());
        fx.push_back(f);
    }
    void clear() {
        push = {};
        slide_sec = 0.0f;
        pulls.clear();
        player_shock = bot_shock = {};
        armour_shock = {};
        dummy_shock.clear();
        fx.clear();
        shake = flash = 0.0f;
    }
};

// Sticks to something that moves. kind: ShotTarget::Kind, 0 = nothing
struct Holding {
    int   kind = 0, index = -1;
    Vec3  offset{};
    float yaw = 0.0f;             // of the target when it stuck
};

} // namespace sb
