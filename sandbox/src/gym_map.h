#pragma once

#include "math_types.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sb {

struct GymVertex {
    float pos[3];
    float normal[3];
    float color[3];
    float grid_scale; // > 0 enables world-space meter checkerboard/grid shading
};

struct MeshData {
    std::vector<GymVertex> vertices;
    std::vector<uint32_t>  indices;

    void add_tri(Vec3 a, Vec3 b, Vec3 c, Vec3 color, float grid_scale = 0.0f);
    void add_quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 color, float grid_scale = 0.0f);
    void add_box(Vec3 center, Vec3 half_extents, Vec3 color, float grid_scale = 0.0f, float yaw_rad = 0.0f);
    // Axis-aligned ramp rising along +Y (or rotated by yaw_rad) from z0 to z0+height over run length.
    void add_ramp(Vec3 base_center, float width, float run_y, float height_z, Vec3 color, float grid_scale = 1.0f);
    // Oriented ramp starting at base_center (z0) rising along local +Y rotated by yaw_rad around +Z.
    void add_ramp_oriented(Vec3 base_center, float width, float run_len, float height_z, float yaw_rad, Vec3 color, float grid_scale = 1.0f);
};

enum class TeleportId {
    HubSpawn = 0,
    MovementWing,
    AimingRange,
    FpvYard,
    AdvancedTrainer,
    DuelArena,
    Count
};

struct TeleportPoint {
    const char* name;
    Vec3        position;   // Feet position in Z-up meters
    float       yaw_rad;    // qm_physics convention (0 = +Y, +CCW)
    float       pitch_rad;
};

struct RangeTarget {
    int         id = 0;
    std::string label;
    Vec3        base_pos;
    Vec3        current_pos;
    Vec3        half_extents;
    Vec3        color;
    bool        moving = false;
    Vec3        move_axis{1.0f, 0.0f, 0.0f};
    float       move_amplitude = 0.0f;
    float       move_speed = 0.0f;
    float       move_phase = 0.0f;
    float       hit_flash_timer = 0.0f;
    int         hit_count = 0;
    bool        hidden = false; // Temporarily cleared from the lane (strafe dummy / drill mode); skipped by render & hitscan
};

struct DuelArenaLayout {
    Vec3  center{0.0f, -82.0f, 0.0f};
    float min_x = -21.2f;
    float max_x =  21.2f;
    float min_y = -103.2f;
    float max_y =  -60.8f;
    Vec3  player_spawn{0.0f, -64.5f, 0.05f}; // North side facing South (-Y, yaw = kPi)
    float player_spawn_yaw = kPi;
    Vec3  bot_spawn{0.0f, -99.5f, 0.05f};    // South side facing North (+Y, yaw = 0)
    float bot_spawn_yaw = 0.0f;

    bool contains(Vec3 pos) const {
        return pos.x >= min_x - 1.0f && pos.x <= max_x + 1.0f &&
               pos.y >= min_y - 1.0f && pos.y <= max_y + 1.0f;
    }
};

struct GymMap {
    MeshData                   static_mesh;
    std::vector<RangeTarget>   targets;
    Vec3                       drone_spawn{38.0f, -6.0f, 0.15f};
    Vec3                       ramp30_sample_xy{-24.0f, 14.0f, 0.0f}; // Known 30-deg surf ramp test point
    Vec3                       wall_lane_center{-50.0f, 8.0f, 1.5f};  // Known wall-bounce corridor test point
    DuelArenaLayout            duel_arena{};

    static GymMap build();

    void update_targets(float sim_time_sec, float dt_sec);
    static TeleportPoint get_teleport(TeleportId id);
};

} // namespace sb
