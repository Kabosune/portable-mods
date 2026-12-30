#pragma once

#include "qm_physics.h"

#include <algorithm>
#include <cstdio>

namespace sb {

// One result at a time. Sample the movement step before external pushes and world collision.
struct MovementFeedback {
    char text[96]{};
    float remaining = 0.0f;
    bool first = false;

    void advance(float dt) { remaining = std::max(0.0f, remaining - dt); }

    bool record(const qm_state_t& q, bool crouched_on_ground, float before, float scale, float hop_window) {
        const char* move = nullptr;
        int tick = 0;
        if (q.wall_jumped) {
            if (q.wall_boost == QM_WALL_BOOST_EDGE) move = q.crouch_kicked ? "Crouched edge boost" : "Edge boost";
            else if (q.wall_boost == QM_WALL_BOOST_END) move = "End boost";
            else if (q.wall_run_ended) {
                tick = q.wall_contact_tick;
                // Five ticks at the default rate is our reporting window for an early kick.
                move = q.crouch_kicked ? "Crouch kick" : q.wall_run_sec < 5.0f / 120.0f ? "Wall kick" : "Wall jump";
            } else move = "Late wall jump";
        } else if (q.jumped && crouched_on_ground && q.has_landed && q.since_land_sec < hop_window) {
            move = "Slidehop";
        }
        if (!move) return false;
        first = tick == 1;
        char timing[28]{};
        if (tick > 0) std::snprintf(timing, sizeof(timing), "  /  Tick %d", tick);
        std::snprintf(text, sizeof(text), "%s%s  %+.2f m/s", move, timing, (q.horiz_speed - before) * scale);
        remaining = 1.15f;
        return true;
    }
};

} // namespace sb
