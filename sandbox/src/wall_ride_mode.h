#pragma once

// Wall Ride mode: host adapter for mods/wall-ride. Both sides use Z-up meters, so nothing is
// converted. While active it is the only thing moving the player: quake-movement, grapple and
// traversal are not stepped, and wall riding does nothing in any other mode.

#include "gym_map.h"
#include "wall_ride.h"

#include <string>
#include <vector>

namespace sb {

class PhysicsWorld;
class MovementAudio;

void add_wall_ride_area(MeshData& mesh); // Far west of the gym, beyond full fog

struct WallRideStation {
    const char* name;
    const char* hint;
    Vec3        spawn;
    float       yaw_rad;
    Vec3        sign; // Where the HUD writes the name
};
inline constexpr int kWallRideStations = 7;
const WallRideStation& wall_ride_station(int i);

// Walking and flying around the walls. The module leaves these to its host.
struct WallRideHost {
    float move_speed   = 5.5f;  // m/s
    float jump_height  = 0.98f; // m
    float gravity      = 9.8f;  // m/s^2
    float ground_accel = 60.0f; // m/s^2
    float air_accel    = 14.0f; // m/s^2
    float air_drag     = 4.0f;  // m/s^2 lost above twice the move speed
    float attach_delay = 0.10f; // s in the air before a wall is caught
    float lean_deg     = 5.0f;  // camera roll away from the wall
};
struct WallRideHostSetting {
    const char *key, *label, *unit, *help;
    float WallRideHost::*value;
    float min_value, max_value;
};
const std::vector<WallRideHostSetting>& wall_ride_host_settings();

struct WallRideFrameInput {
    float move_x       = 0.0f; // right +
    float move_y       = 0.0f; // forward +
    bool  jump_held    = false;
    bool  jump_pressed = false;
    bool  hop_pressed  = false; // Wall jump without letting go
    bool  drop_held    = false;
};

class WallRideMode {
public:
    bool         active = false;
    WRConfig     config = wr_defaults();
    WallRideHost host;
    WRState      state{};

    Vec3 feet{}, vel{};
    bool on_floor = false;
    int  station  = 0;

    // Where to put the player back when the mode ends
    Vec3  return_feet{};
    float return_yaw   = 0.0f;
    float return_pitch = 0.0f;

    // Telemetry
    int   attaches = 0, turns = 0, jumps = 0, drops = 0;
    int   chain = 0;            // Wall jumps since the floor
    float top_speed = 0.0f;
    float lean = 0.0f;          // rad, smoothed

    void reset_settings() { config = wr_defaults(); host = {}; }
    void enter(PhysicsWorld& phys);
    void respawn(PhysicsWorld& phys);            // Start of the current section
    void go_to(PhysicsWorld& phys, int section); // Wraps around
    void step(PhysicsWorld& phys, const WallRideFrameInput& in, float dt, float cam_yaw_rad, MovementAudio& audio);

    float       speed() const;
    bool        riding() const { return state.wall != 0; }
    const char* state_name() const;
    float       same_wall_left() const; // m still to go before the last wall works again

private:
    struct Face { unsigned id = 0; Vec3 normal{}, point{}; };
    Face     faces_[4]{}; // The last few flat surfaces, so that one keeps its number
    unsigned next_face_ = 1;
    int      next_slot_ = 0;
    float    air_time_  = 0.0f;
    float    step_sound_ = 0.0f;

    unsigned face_id(Vec3 normal, Vec3 point);
    bool     find_wall(const PhysicsWorld& phys, float h, Vec3& normal, Vec3& point) const;
    const Face* face(unsigned id) const;
    void     walk_or_fly(Vec3 wish, bool jump, float h);
};

} // namespace sb
