#pragma once

// Grenades in the sandbox (mods/grenades): the hand, what lies and burns in the world, and the player's choices.
// SandboxApp::step_nades drives it (sandbox_nades.cpp).

#include "blast_rig.h"
#include "gn_tune.h"
#include "grenades.h"

#include <cstdint>
#include <vector>

namespace sb {

struct LiveNade {
    gn_live   live{};
    gn_report now{};              // of the last step
    Holding   on{};
    Vec3      side{};             // from the eye, where it starts, to the drawn hand
    Vec3      drawn{};
    bool      hit_someone = false; // the direct hit counts once
    float     sound_sec = 0.0f, trail_m = 0.0f;
    uint32_t  seed = 0;
    int       hurt = 0;           // health points taken so far by fire or smoke
};

struct NadeRig {
    static constexpr size_t kMaxLive     = 40;
    static constexpr int    kMaxSatchels = 3, kMaxSatchelsUnlimited = 10;
    static constexpr float  kSetOffHold  = 0.35f; // hold the throw button this long to set the satchels off

    gn_hand hand{};
    gn_type data[GN_COUNT]{};     // the numbers in use (SandboxApp::apply_tuning)
    std::vector<LiveNade> live;
    int   kind    = GN_FRAG;
    bool  on      = true;

    bool  waiting = false;        // satchels: the button is down, a tap or a hold?
    float held_sec = 0.0f;
    float cook = 0.0f;            // 0 .. 1 of the fuse gone
    float empty_note = 0.0f;      // seconds the "none left" mark stays
    float changed_note = 0.0f;    // the type was just changed: its name stays on screen this long
    int   thrown = 0;             // since the start, for tests and the browser check

    NadeRig() {
        for (int i = 0; i < GN_COUNT; ++i) data[i] = *gn_get(i);
        gn_hand_init(&hand, data);
    }
    int  satchels() const {
        int n = 0;
        for (const LiveNade& l : live) n += l.live.kind == GN_SATCHEL && l.live.t.mode != PRJ_GONE;
        return n;
    }
    bool  busy() const { return hand.phase != GN_READY; }
    float drop() const { return hand.phase == GN_PIN ? 0.6f : busy() ? 0.85f : 0.0f; } // the gun makes way for the arm
    void  refill() { for (int i = 0; i < GN_COUNT; ++i) hand.have[i] = static_cast<float>(data[i].carried); }
    void  put_away() {
        hand.phase = GN_READY;
        hand.clock_sec = hand.pin_sec = 0.0f;
        waiting = false;
        held_sec = cook = 0.0f;
    }
    void  clear() { put_away(); live.clear(); }
};

} // namespace sb
