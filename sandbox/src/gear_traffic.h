#pragma once

// Traffic in the practice town for Maneuver Gear: where the vehicles of mods/maneuver-gear/core/practice_traffic.h are, or those
// of training/practice_chase.h, how they look, and what happens when the player runs into one. Hooking them and the tow are in gear_moves.c.

#include "gear_moves.h"
#include "math_types.h"

#include <vector>

namespace sb {

struct RenderBox;

class GearTraffic {
public:
    bool on = false;
    bool chase = false; // The two loops of the chase
    Vec3 origin{}; // Of the town
    std::vector<gm_vehicle_t> list; // In the world, as of now

    void place();        // Fills the list for the clock, or empties it when off
    void drive(float dt) { clock_ += dt; }
    void restart() { clock_ = 0.0f; }
    gm_traffic_t view() const { return {list.data(), static_cast<int>(list.size())}; }
    // Vehicles are solid but no part of the static world. Changes the speed, and returns what to add to it for this step to get out of one
    Vec3 shove(Vec3 feet, float vel[3], float dt) const;
    void draw(Vec3 eye, int marked, std::vector<RenderBox>& boxes) const; // marked: the id a hook would catch

private:
    float clock_ = 0.0f;
};

} // namespace sb
