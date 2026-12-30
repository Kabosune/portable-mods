#pragma once

#include "gym_map.h"
#include "math_types.h"
#include "qm_physics.h"

#include <memory>
#include <vector>

namespace sb {

struct RaycastHit {
    bool  hit = false;
    float distance = 0.0f;
    Vec3  point{};
    Vec3  normal{0.0f, 0.0f, 1.0f};
    int   target_id = -1; // >= 0 if an Aiming Range target was hit, -1 for static world
};

struct CharacterMoveResult {
    Vec3  feet_pos{};
    Vec3  velocity{};
    bool  on_ground = false;
    Vec3  slope_normal{0.0f, 0.0f, 1.0f};
    bool  crouching = false;
    float eye_height = 1.62f;
};

struct LedgeProbeResult {
    bool  hit = false;
    Vec3  start{};
    Vec3  lip{};
    Vec3  top{};
    Vec3  wall_normal{};
    float rise_m = 0.0f;
    float gap_m  = 0.0f; // from the player's side straight to the wall
};

// Player proportions, feet to top of head. The defaults are the sandbox's original body, still used by
// the modes that have their own character.
struct PlayerBody {
    float height     = 1.80f;
    float crouch     = 1.10f;
    float eye        = 1.62f;
    float crouch_eye = 0.94f;
    float radius     = 0.35f; // Narrower only below 1.4 m tall

    static constexpr float kMinHeight     = 0.00f;
    static constexpr float kMaxHeight     = 4.00f;
    static constexpr float kMinEye        = 0.02f; // Just above the floor, so the floor can still be seen
    static constexpr float kMinSolid      = 0.01f; // The physics body never gets shorter than this
    static constexpr float kDefaultHeight = 1.60f;
    static PlayerBody of_height(float meters); // Clamped; everything in proportion
};

class PhysicsWorld {
public:
    static constexpr float kPlayerRadius       = 0.35f;
    static constexpr float kStandEyeHeight     = PlayerBody{}.eye;

    PhysicsWorld();
    ~PhysicsWorld();

    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    // Triangles from second_body_index on become a second static body, those from third_body_index on a third
    bool init(const MeshData& gym_mesh, Vec3 spawn_feet_pos, size_t second_body_index = SIZE_MAX, size_t third_body_index = SIZE_MAX);
    void shutdown();

    // Live change, feet stay put. Returns false and keeps the old body while the new one has no headroom.
    bool set_player_body(const PlayerBody& body);
    const PlayerBody& player_body() const { return body_; }

    void teleport_player(Vec3 feet_pos);
    CharacterMoveResult query_character_state() const;

    // Step Jolt CharacterVirtual with velocity computed by qm_step.
    // `jumping_up` or `disable_stick_to_floor` disables stick-to-floor so bunnyhops,
    // high-speed edge-slides, and grapple liftoffs launch cleanly airborne.
    CharacterMoveResult step_character(
        Vec3 desired_vel_zup,
        float dt_sec,
        bool want_crouch,
        bool jumping_up,
        bool disable_stick_to_floor = false);

    // Probe for a climbable/mantleable ledge ahead of `feet_pos` along `wish_dir_xy` (Z-up meters).
    // Populates `out` with `lip.z == top.z` and `|top - lip| > 0.1m` per qm_traversal.h contract.
    bool probe_ledge(Vec3 feet_pos, Vec3 wish_dir_xy, float max_rise_m, LedgeProbeResult& out) const;

    // Sweep/move Jolt CharacterVirtual toward `target_feet_pos` during active climb/mantle traversal.
    // Returns false if obstructed by overhead ceiling or obstacle (`out_actual_feet_pos` holds last safe pose).
    bool step_traversal_move(Vec3 target_feet_pos, bool want_crouch, Vec3& out_actual_feet_pos);

    // Static boxes streamed in and out by a mode (parkour course). Ids are never 0. Call commit_boxes() after a batch.
    uint32_t add_box(Vec3 center, Vec3 half, Vec3 right, Vec3 forward, Vec3 up);
    void     remove_box(uint32_t id);
    void     commit_boxes();
    void     set_gym_solid(bool solid);          // take the gym out of the world while a mode has its own
    void     shift_player(Vec3 delta);           // move without touching stance

    // Static world raycast (Z-up meters)
    RaycastHit raycast_world(Vec3 origin, Vec3 dir_unit, float max_dist) const;

    // A ball moving along a line: the first surface it moves towards. point = where it touches, distance = how far its middle gets
    RaycastHit sweep_ball(Vec3 origin, Vec3 dir_unit, float max_dist, float radius) const;

    // Combined hitscan raycast against static gym + dynamic aiming targets
    RaycastHit raycast_hitscan(Vec3 origin, Vec3 dir_unit, float max_dist, const std::vector<RangeTarget>& targets) const;

    // Wall-bounce probe matching qm_wall_probe_fn_t signature
    // max_lean: largest upward tilt (normal z) that still counts as a wall
    bool probe_wall(Vec3 player_feet_pos, Vec3 probe_dir, float max_dist, qm_wall_probe_result_t* out_hit, float max_lean = 0.35f) const;
    static int qm_wall_probe_callback(
        const float pos[3],
        const float probe_dir[3],
        float max_dist_m,
        qm_wall_probe_result_t* out_hit,
        void* user_ctx);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    PlayerBody            body_{};
};

} // namespace sb
