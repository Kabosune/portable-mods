#pragma once

// Holds the live state of the guns from mods/pilot-guns (one magazine and reload per gun) for the sandbox.
// SandboxApp::step_pilot_gun drives it; the module does all of the gun behaviour.

#include "pilot_guns.h"

#include <algorithm>
#include <cmath>

namespace sb {

struct PilotGunRig {
    pg_state  st[PG_GUN_COUNT]{};
    pg_output out{};
    pg_gun    data[PG_GUN_COUNT]{}; // the numbers in use: the module's with the player's changes (SandboxApp::apply_tuning)
    bool      aiming         = false; // aim button this frame (hold or toggle)
    bool      sprint_asked   = false; // the player would be sprinting if the gun allowed it
    bool      reload_asked   = false; // latched by the reload key until the next gun step
    bool      prev_pad_reload = false;
    bool      panel_open      = false; // at the last gun step

    PilotGunRig() {
        for (int i = 0; i < PG_GUN_COUNT; ++i) pg_init(&st[i], i, 0xC0FFEEu + static_cast<uint32_t>(i));
        for (int i = 0; i < PG_GUN_COUNT; ++i) data[i] = *pg_gun_get(i);
        out.reload_frac = -1.0f;
        out.move_scale = 1.0f;
    }

    // Spare rounds come back with a new start. Only a gun with limited ones has any
    void refill_spare() {
        for (int i = 0; i < PG_GUN_COUNT; ++i) st[i].spare = st[i].seen_spare = data[i].spare_ammo;
    }

    // The camera was placed somewhere new: drop recoil that is still springing back
    void still() {
        for (pg_state& s : st) pg_still(&s);
        out.cam_roll_deg = 0.0f;
        for (float& a : out.gun_deg) a = 0.0f;
        for (float& a : out.model_deg) a = 0.0f;
    }

    // How far the drawn gun is dropped out of view: swapping, sprinting or reloading (0 = up, 1 = down)
    float drop(int gun) const {
        const pg_state& s = st[gun];
        const float swap = std::clamp(s.swap_sec / std::max(0.05f, data[gun].deploy_sec), 0.0f, 1.0f);
        const float reload = out.reload_frac >= 0.0f ? 0.55f * std::sin(out.reload_frac * 3.14159265f) : 0.0f;
        return std::max({swap * swap, 0.35f * s.lowered, reload});
    }
};

} // namespace sb
