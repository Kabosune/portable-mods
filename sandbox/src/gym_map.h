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
    ApexPlayground,
    ApexCourseStart,
    PilotCourse,
    PilotYard,
    Count
};

struct TeleportPoint {
    const char* name;
    Vec3        position;   // Feet position in Z-up meters
    float       yaw_rad;    // qm_physics convention (0 = +Y, +CCW)
    float       pitch_rad;
};

constexpr float kRangeRightWallY = 30.4f; // the right side wall of the Aiming Range starts here, the left one at 12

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

struct ApexCourseCheckpoint {
    const char* name = "";
    Vec3        center{};             // Floor/deck center of checkpoint gate (feet Z)
    float       yaw_rad = 0.0f;       // Forward facing direction through gate (0 = +Y, +CCW)
    float       trigger_radius = 4.0f;// Horizontal trigger radius (m)
    float       trigger_half_z = 3.5f;// Vertical trigger half-height above center (m)
    float       gate_width = 6.0f;    // Visual arch inner width (m)
    float       gate_height = 4.2f;   // Visual arch inner height (m)
};

struct ApexClimbWallSpec {
    float height_m = 0.0f;            // Exact climb height above approach floor (m)
    Vec3  approach_pos{};             // Recommended approach feet position facing +X
    Vec3  lip_center{};               // Front-top lip center (climb target)
    Vec3  top_center{};               // Walkable flat top center
    bool  within_climb_limit = true;  // True if the original port values reach it (<= 3.0m)
};

struct ApexSuperglideLaneSpec {
    float climb_height_m = 0.0f;      // Ledge climb height above launch terrace (m)
    float gap_m          = 0.0f;      // Horizontal chasm distance (m)
    Vec3  approach_pos{};             // Approach feet position on terrace facing +X
    Vec3  lip_center{};               // Climb front-top lip center
    Vec3  launch_edge{};              // Far-top departure edge center
    Vec3  landing_front{};            // Front-top edge of landing deck
    Vec3  landing_center{};           // Center of landing deck surface
};

// Course authoring coordinates -> shared gym. Keep all relative distances and headings.
// Turn local +Y east. Anchor the old south opening (-48,100) to the hub path (40,-6).
inline constexpr float kApexYaw = -0.5f * kPi;
inline constexpr Vec3 apex_direction(Vec3 d) { return {d.y, -d.x, d.z}; }
inline constexpr Vec3 apex_world(Vec3 p) { return {40.0f + (p.y - 100.0f), -6.0f - (p.x + 48.0f), p.z}; }
inline constexpr Vec3 apex_local(Vec3 p) { return {-48.0f - (p.y + 6.0f), 100.0f + (p.x - 40.0f), p.z}; }

inline constexpr Vec3 kFpvOffset{-78.0f, 170.0f, 0.0f};
inline const Vec3 kFpvPad = Vec3{38.0f, -6.0f, 0.14f} + kFpvOffset;

struct ApexPlaygroundLayout {
    // Local coordinates until GymMap::build places the playground in the east wing
    float min_x = -130.0f;
    float max_x =  110.0f;
    float min_y =  100.0f;
    float max_y =  250.0f;

    // Primary & zone sub-station spawns (feet position in Z-up meters, yaw/pitch in radians)
    TeleportPoint main_spawn{"Apex Playground", {-48.0f, 110.0f, 0.05f}, 0.0f, -0.02f};
    TeleportPoint zone1_climb_spawn{"Zone 1: Wall Climb & Mantle", {-21.0f, 116.0f, 0.05f}, 0.0f, -0.02f};
    TeleportPoint zone2_superglide_spawn{"Zone 2: Superglide Terrace", {10.0f, 114.0f, 4.45f}, 0.0f, -0.02f};
    TeleportPoint zone2_mantle_jump_spawn{"Zone 2: Mantle Jump Shaft", {26.5f, 120.0f, 0.05f}, 0.0f, 0.05f};
    TeleportPoint zone3_slide_strafe_spawn{"Zone 3: Slide & Tap-Strafe", {4.0f, 156.5f, 5.70f}, 0.0f, -0.08f};
    TeleportPoint zone4a_grapple_jump_spawn{"Zone 4a: Grapple-Jump Strip", {-111.0f, 108.0f, 0.05f}, 0.0f, -0.02f};
    TeleportPoint zone4b_slingshot_spawn{"Zone 4b: Pillar Slingshot Alley", {-118.0f, 190.0f, 0.05f}, -kPi * 0.5f, -0.02f};
    TeleportPoint zone4c_pendulum_spawn{"Zone 4c: Spider-Man Beams", {-116.0f, 230.0f, 4.05f}, -kPi * 0.5f, 0.06f};
    TeleportPoint zone4d_tower_spawn{"Zone 4d: Ascent Tower & Range", {-80.0f, 117.5f, 0.05f}, 0.0f, 0.0f};
    TeleportPoint zone5_course_spawn{"Zone 5: Apex Course Start", {61.0f, 111.0f, 5.70f}, 0.0f, -0.06f};

    // Zone 1: 4 climbable walls (1.0, 1.6, 2.2, 2.8m) + 1 over-limit boundary wall (3.6m)
    std::vector<ApexClimbWallSpec> climb_walls;
    std::vector<ApexClimbWallSpec> tall_climb_walls; // 5.2m and 7.5m

    // Zone 2: 3 superglide/ledge-boost lanes (7.5m, 10.5m, 13.5m) + Mantle Jump Shaft
    std::vector<ApexSuperglideLaneSpec> superglide_lanes;
    Vec3 mantle_shaft_ledge_lip{26.5f, 124.0f, 2.2f};
    Vec3 mantle_shaft_overhang_bottom{26.5f, 124.0f, 5.2f};
    Vec3 mantle_shaft_high_landing{26.5f, 115.5f, 3.4f};

    // Zone 3: Slide-jump ramps (22 & 28 deg), bhop pads, tap-strafe corners & wall-bounce panel
    Vec3 ramp22_sample_xy{4.0f, 167.0f, 0.0f};
    Vec3 ramp28_sample_xy{12.0f, 167.0f, 0.0f};
    std::vector<Vec3> bhop_pad_centers;
    Vec3 tap_strafe_90_pillar{15.0f, 198.0f, 3.0f};
    Vec3 tap_strafe_180_divider{26.0f, 201.0f, 2.75f};
    Vec3 wall_bounce_panel_center{33.2f, 184.0f, 3.0f};

    // Zone 4: Grapple Jump Strip, Pillar Alley, Pendulum Beams, Ascent Tower & Range Wall
    Vec3 grapple_strip_curb_16m{-111.0f, 124.0f, 0.45f};
    Vec3 grapple_strip_curb_20m{-111.0f, 128.0f, 0.80f};
    Vec3 grapple_strip_hurdle_top{-111.0f, 132.0f, 4.0f};
    std::vector<Vec3> slingshot_pillars;     // 3 freestanding 1.2x1.2x12m pillar centers
    Vec3 corner_slingshot_anchor{-34.0f, 188.0f, 7.0f};
    Vec3 corner_slingshot_gate{-26.0f, 174.0f, 0.0f};
    std::vector<Vec3> pendulum_beams;        // 4 overhead crossbeam centers (Z=11,12,13,12)
    std::vector<Vec3> ascent_tower_decks;    // 4 stepped overhang deck centers (Z=5,11,17,23)
    Vec3 range_wall_face{-80.0f, 138.0f, 1.62f};
    Vec3 range_wall_max_line{-80.0f, 116.4f, 0.0f}; // 21.6 m from range_wall_face

    // Highlighted grapple anchor points (rendered as bright cyan accent markers by ApexCourse)
    std::vector<Vec3> grapple_anchor_markers;

    // Zone 5: Continuous 7-stage obstacle course (index 0 = Start Gate .. index 7 = Finish Gate)
    std::vector<ApexCourseCheckpoint> course_checkpoints;
    Vec3 course_stage3_ledge_lip{88.5f, 148.0f, 4.2f};
    Vec3 course_stage3_landing{88.5f, 165.0f, 0.2f};
    Vec3 course_grapple_curb{88.5f, 178.0f, 0.6f};
    Vec3 course_grapple_pillar{83.0f, 181.0f, 6.0f};
    Vec3 course_wall_bounce_panel{91.0f, 212.0f, 4.2f};
    Vec3 course_chasm_beam{62.0f, 215.0f, 10.5f};
    Vec3 course_stage7_ledge_lip{48.5f, 220.5f, 3.4f};

    bool contains(Vec3 pos) const {
        return pos.x >= min_x && pos.x <= max_x &&
               pos.y >= min_y && pos.y <= max_y;
    }
};

// Titanfall 2 wall-run course and practice yard, on its own floor east of the FPV Yard.
struct PilotCourseLayout {
    float min_x = 111.0f;
    float max_x = 173.0f;
    float min_y = 101.0f;
    float max_y = 251.0f;
    float lane_x = 150.0f;              // Course centre line; the course runs along +Y
    float yard_x = 124.0f;              // Practice yard centre line
    TeleportPoint course_spawn{"Pilot Course", {150.0f, 105.5f, 6.55f}, 0.0f, -0.05f};
    TeleportPoint yard_spawn{"Pilot Yard", {124.0f, 106.0f, 0.05f}, 0.0f, 0.0f};
    float single_wall_x = 152.2f;       // Stage 2: running face of the wall on the right
    float chain_half_gap = 2.2f;        // Stage 3: running faces at lane_x -/+ this
    Vec3  stage2_deck{150.0f, 158.0f, 2.0f};
    Vec3  stage3_deck{150.0f, 199.0f, 2.0f};
    Vec3  tower_deck{150.0f, 221.0f, 7.5f};
    Vec3  finish_deck{150.0f, 241.0f, 5.0f};
    Vec3  slide_hill_top{124.0f, 246.0f, 5.0f};
    Vec3  grapple_beams[3]{{134.0f, 128.0f, 12.0f}, {134.0f, 148.0f, 13.0f}, {134.0f, 168.0f, 14.0f}}; // Yard swing line
    Vec3  grapple_deck{137.0f, 191.0f, 14.0f};  // Tall block to grapple and mantle

    bool contains(Vec3 p) const {
        return p.x >= min_x && p.x <= max_x && p.y >= min_y && p.y <= max_y;
    }
};

struct GymMap {
    MeshData                   static_mesh;
    size_t                     gear_town_index = SIZE_MAX; // First index of the gear town, which is a physics body of its own
    size_t                     gear_course_index = SIZE_MAX; // And of its obstacle course, another one
    std::vector<RangeTarget>   targets;
    Vec3                       drone_spawn = kFpvPad;
    Vec3                       ramp30_sample_xy{-24.0f, 14.0f, 0.0f}; // Known 30-deg surf ramp test point
    Vec3                       wall_lane_center{-50.0f, 8.0f, 1.5f};  // Known wall-bounce corridor test point
    DuelArenaLayout            duel_arena{};
    ApexPlaygroundLayout       apex_playground{};
    PilotCourseLayout          pilot_course{};

    static GymMap build();

    void update_targets(float sim_time_sec, float dt_sec);
    static TeleportPoint get_teleport(TeleportId id);
};

} // namespace sb
