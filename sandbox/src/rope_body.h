#pragma once

// The character in Rope Swing: mods/rope-swing/anim on the courier of mods/swing-poses, and its shape
// as one mesh. Only reads the movement.

#include "gym_map.h"
#include "rope_anim.h"

namespace sb {

class PhysicsWorld;

void add_courier_part(MeshData& out, const courier_part_t& part); // One rounded cone; Maneuver Gear uses it too

class RopeBody {
public:
    ra_style_t style = RA_STYLE_FULL;

    RopeBody() { ra_init(&state_, 0x5EEDu); }
    void cut() { ra_cut(&state_); }
    // Once per rendered frame, after the movement
    void step(PhysicsWorld& phys, const rs_params_t& p, const rs_state_t& s, const rs_motion_t& m, float dt);

    bool visible() const { return style != RA_STYLE_OFF && state_.ready; }
    Vec3 hand() const { return {state_.grip[0], state_.grip[1], state_.grip[2]}; } // Where the line starts
    const ra_state_t& state() const { return state_; }
    void build_mesh(MeshData& out) const; // Replaces what is in it, keeps its memory

private:
    ra_state_t state_{};
};

} // namespace sb
