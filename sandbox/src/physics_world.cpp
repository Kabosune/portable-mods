#include "physics_world.h"

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#if defined(__EMSCRIPTEN__)
#  include <Jolt/Core/JobSystemSingleThreaded.h>
#else
#  include <Jolt/Core/JobSystemThreadPool.h>
#endif
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace sb {

namespace Layers {
static constexpr JPH::ObjectLayer NON_MOVING = 0;
static constexpr JPH::ObjectLayer MOVING     = 1;
static constexpr JPH::ObjectLayer NUM_LAYERS = 2;
} // namespace Layers

namespace BroadPhaseLayers {
static constexpr JPH::BroadPhaseLayer NON_MOVING(0);
static constexpr JPH::BroadPhaseLayer MOVING(1);
static constexpr JPH::uint            NUM_LAYERS = 2;
} // namespace BroadPhaseLayers

class BPLayerInterfaceImpl final : public JPH::BroadPhaseLayerInterface {
public:
    BPLayerInterfaceImpl() {
        map_[Layers::NON_MOVING] = BroadPhaseLayers::NON_MOVING;
        map_[Layers::MOVING]     = BroadPhaseLayers::MOVING;
    }
    JPH::uint GetNumBroadPhaseLayers() const override { return BroadPhaseLayers::NUM_LAYERS; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override { return map_[layer]; }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer == BroadPhaseLayers::NON_MOVING ? "NON_MOVING" : "MOVING";
    }
#endif
private:
    JPH::BroadPhaseLayer map_[Layers::NUM_LAYERS];
};

class ObjectVsBroadPhaseLayerFilterImpl final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer layer1, JPH::BroadPhaseLayer layer2) const override {
        if (layer1 == Layers::NON_MOVING) return layer2 == BroadPhaseLayers::MOVING;
        return true;
    }
};

class ObjectLayerPairFilterImpl final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer l1, JPH::ObjectLayer l2) const override {
        if (l1 == Layers::NON_MOVING) return l2 == Layers::MOVING;
        return true;
    }
};

static std::once_flag g_jolt_once;
static void ensure_jolt_initialized() {
    std::call_once(g_jolt_once, []() {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    });
}

static inline JPH::Vec3 to_jph(Vec3 w) {
    const Vec3 j = world_to_jolt(w);
    return JPH::Vec3(j.x, j.y, j.z);
}

static inline JPH::RVec3 to_jph_r(Vec3 w) {
    const Vec3 j = world_to_jolt(w);
    return JPH::RVec3(j.x, j.y, j.z);
}

static inline Vec3 from_jph(JPH::Vec3Arg v) {
    return jolt_to_world({v.GetX(), v.GetY(), v.GetZ()});
}

static inline Vec3 from_jph_r(JPH::RVec3Arg v) {
    return jolt_to_world({static_cast<float>(v.GetX()), static_cast<float>(v.GetY()), static_cast<float>(v.GetZ())});
}

struct PhysicsWorld::Impl {
    BPLayerInterfaceImpl              bp_interface;
    ObjectVsBroadPhaseLayerFilterImpl obj_vs_bp_filter;
    ObjectLayerPairFilterImpl         obj_pair_filter;

    std::unique_ptr<JPH::TempAllocatorImpl>     temp_alloc;
    std::unique_ptr<JPH::JobSystem>             job_system;
    std::unique_ptr<JPH::PhysicsSystem>         physics_system;
    JPH::BodyID                                 gym_body_id;
    JPH::BodyID                                 second_body_id, third_body_id;

    JPH::RefConst<JPH::Shape>                   stand_shape;
    JPH::RefConst<JPH::Shape>                   crouch_shape;
    JPH::Ref<JPH::CharacterVirtual>             character;
    bool                                        is_crouching = false;
    bool                                        initialized  = false;
};

PhysicsWorld::PhysicsWorld() : impl_(std::make_unique<Impl>()) {}
PhysicsWorld::~PhysicsWorld() { shutdown(); }

PlayerBody PlayerBody::of_height(float meters) {
    const PlayerBody base{};
    PlayerBody b{};
    b.height     = std::isfinite(meters) ? std::clamp(meters, kMinHeight, kMaxHeight) : kDefaultHeight;
    b.crouch     = b.height * base.crouch / base.height;
    b.eye        = b.height * 0.9375f; // 1.50 m at 1.60 m
    b.crouch_eye = std::max(kMinEye, b.crouch - (b.height - b.eye));
    b.eye        = std::max(kMinEye, b.eye);
    b.radius     = std::min(base.radius, std::max(b.height, kMinSolid) * 0.25f);
    return b;
}

// Upright capsule whose local origin is at the player's feet (y = 0)
static JPH::RefConst<JPH::Shape> make_capsule(float height, float r) {
    height = std::max(height, 2.2f * r);
    return JPH::RotatedTranslatedShapeSettings(
        JPH::Vec3(0.0f, height * 0.5f, 0.0f), JPH::Quat::sIdentity(),
        new JPH::CapsuleShape((height - 2.0f * r) * 0.5f, r)).Create().Get();
}

bool PhysicsWorld::init(const MeshData& gym_mesh, Vec3 spawn_feet_pos, size_t second_body_index, size_t third_body_index) {
    shutdown();
    ensure_jolt_initialized();

#if defined(__EMSCRIPTEN__)
    impl_->temp_alloc = std::make_unique<JPH::TempAllocatorImpl>(8 * 1024 * 1024);
    impl_->job_system = std::make_unique<JPH::JobSystemSingleThreaded>(JPH::cMaxPhysicsJobs);
#else
    impl_->temp_alloc = std::make_unique<JPH::TempAllocatorImpl>(16 * 1024 * 1024);
    impl_->job_system = std::make_unique<JPH::JobSystemThreadPool>(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, 2);
#endif
    impl_->physics_system = std::make_unique<JPH::PhysicsSystem>();
    impl_->physics_system->Init(
        1024, 0, 1024, 1024,
        impl_->bp_interface,
        impl_->obj_vs_bp_filter,
        impl_->obj_pair_filter);
    impl_->physics_system->SetGravity(JPH::Vec3(0.0f, -20.0f, 0.0f));

    // Build Jolt static MeshShape from exact Testing Gym triangles (Z-up -> Jolt Y-up, det = +1)
    // Everything from second_body_index on is a body of its own: a mesh rounds its vertices to its own bounds, so a far
    // map added to the first one would shift every ray and contact in it.
    const size_t split = std::min(second_body_index, gym_mesh.indices.size()), split2 = std::min(third_body_index, gym_mesh.indices.size());
    auto add_static_mesh = [&](size_t first, size_t last, JPH::BodyID& out_id) {
        uint32_t lo = UINT32_MAX, hi = 0;
        for (size_t i = first; i < last; ++i) {
            lo = std::min<uint32_t>(lo, gym_mesh.indices[i]);
            hi = std::max<uint32_t>(hi, gym_mesh.indices[i]);
        }
        JPH::VertexList jolt_verts;
        jolt_verts.reserve(hi - lo + 1);
        for (uint32_t i = lo; i <= hi; ++i) {
            const auto& v = gym_mesh.vertices[i];
            const Vec3 j = world_to_jolt({v.pos[0], v.pos[1], v.pos[2]});
            jolt_verts.emplace_back(j.x, j.y, j.z);
        }

        JPH::IndexedTriangleList jolt_tris;
        jolt_tris.reserve((last - first) / 3);
        for (size_t i = first; i + 2 < last; i += 3) {
            jolt_tris.emplace_back(gym_mesh.indices[i] - lo, gym_mesh.indices[i + 1] - lo, gym_mesh.indices[i + 2] - lo);
        }

        JPH::MeshShapeSettings mesh_settings(jolt_verts, jolt_tris);
        JPH::ShapeSettings::ShapeResult mesh_result = mesh_settings.Create();
        if (mesh_result.HasError()) {
            std::fprintf(stderr, "[physics] MeshShape creation failed: %s\n", mesh_result.GetError().c_str());
            return false;
        }

        JPH::BodyInterface& body_if = impl_->physics_system->GetBodyInterface();
        JPH::BodyCreationSettings body_settings(
            mesh_result.Get(),
            JPH::RVec3::sZero(),
            JPH::Quat::sIdentity(),
            JPH::EMotionType::Static,
            Layers::NON_MOVING);
        out_id = body_if.CreateAndAddBody(body_settings, JPH::EActivation::DontActivate);
        return true;
    };
    if (!add_static_mesh(0, split, impl_->gym_body_id)) return false;
    if (split < split2 && !add_static_mesh(split, split2, impl_->second_body_id)) return false;
    if (split2 < gym_mesh.indices.size() && !add_static_mesh(split2, gym_mesh.indices.size(), impl_->third_body_id)) return false;
    impl_->physics_system->OptimizeBroadPhase();

    impl_->stand_shape  = make_capsule(body_.height, body_.radius);
    impl_->crouch_shape = make_capsule(body_.crouch, body_.radius);

    JPH::CharacterVirtualSettings char_settings{};
    char_settings.mMaxSlopeAngle     = 48.0f * kDegToRad; // Supports 20/25/30/35 deg surf ramps cleanly
    char_settings.mMaxStrength       = 100.0f;
    char_settings.mShape             = impl_->stand_shape;
    char_settings.mBackFaceMode      = JPH::EBackFaceMode::CollideWithBackFaces;
    char_settings.mCharacterPadding  = 0.02f;
    char_settings.mPenetrationRecoverySpeed = 1.0f;
    char_settings.mPredictiveContactDistance = 0.1f;
    char_settings.mSupportingVolume  = JPH::Plane(JPH::Vec3::sAxisY(), -kPlayerRadius);

    impl_->character = new JPH::CharacterVirtual(
        &char_settings,
        to_jph_r(spawn_feet_pos),
        JPH::Quat::sIdentity(),
        0,
        impl_->physics_system.get());
    impl_->is_crouching = false;
    impl_->initialized  = true;

    // Initial ground query so spawn state is immediately valid
    JPH::DefaultBroadPhaseLayerFilter bp_filter(impl_->obj_vs_bp_filter, Layers::MOVING);
    JPH::DefaultObjectLayerFilter     obj_filter(impl_->obj_pair_filter, Layers::MOVING);
    JPH::BodyFilter                   body_filter;
    JPH::ShapeFilter                  shape_filter;
    impl_->character->UpdateGroundVelocity();
    impl_->character->RefreshContacts(bp_filter, obj_filter, body_filter, shape_filter, *impl_->temp_alloc);
    return true;
}

void PhysicsWorld::shutdown() {
    if (!impl_) return;
    if (impl_->initialized) {
        impl_->character = nullptr;
        impl_->stand_shape = nullptr;
        impl_->crouch_shape = nullptr;
        for (JPH::BodyID* id : {&impl_->gym_body_id, &impl_->second_body_id, &impl_->third_body_id}) {
            if (!impl_->physics_system || id->IsInvalid()) continue;
            JPH::BodyInterface& body_if = impl_->physics_system->GetBodyInterface();
            if (body_if.IsAdded(*id)) body_if.RemoveBody(*id);
            body_if.DestroyBody(*id);
            *id = JPH::BodyID();
        }
        impl_->physics_system.reset();
        impl_->job_system.reset();
        impl_->temp_alloc.reset();
        impl_->initialized = false;
    }
}

bool PhysicsWorld::set_player_body(const PlayerBody& body) {
    if (body.height == body_.height && body.crouch == body_.crouch && body.eye == body_.eye && body.crouch_eye == body_.crouch_eye) {
        return true;
    }
    if (impl_->initialized) {
        const JPH::RefConst<JPH::Shape> stand  = make_capsule(body.height, body.radius);
        const JPH::RefConst<JPH::Shape> crouch = make_capsule(body.crouch, body.radius);
        JPH::DefaultBroadPhaseLayerFilter bp_filter(impl_->obj_vs_bp_filter, Layers::MOVING);
        JPH::DefaultObjectLayerFilter     obj_filter(impl_->obj_pair_filter, Layers::MOVING);
        JPH::BodyFilter                   body_filter;
        JPH::ShapeFilter                  shape_filter;
        const auto fits = [&] {
            return impl_->character->SetShape(impl_->is_crouching ? crouch : stand, 0.05f, bp_filter, obj_filter, body_filter,
                                              shape_filter, *impl_->temp_alloc);
        };
        bool ok = fits();
        if (!ok && body.radius > body_.radius) {
            // Growing wider beside a wall: step aside to where there is room, if nothing is in the way
            const JPH::RVec3 at = impl_->character->GetPosition();
            const Vec3 from = from_jph_r(at) + Vec3{0.0f, 0.0f, 0.5f * std::max(body_.height, PlayerBody::kMinSolid)};
            const float aside = 1.5f * (body.radius - body_.radius);
            for (int i = 0; i < 8 && !ok; ++i) {
                const float a = static_cast<float>(i) * 0.785398f;
                const Vec3 dir{std::cos(a), std::sin(a), 0.0f};
                if (raycast_world(from, dir, aside).hit) continue;
                impl_->character->SetPosition(at + to_jph(dir * aside));
                ok = fits();
            }
            if (!ok) impl_->character->SetPosition(at);
        }
        if (!ok) return false;
        impl_->stand_shape  = stand;
        impl_->crouch_shape = crouch;
    }
    body_ = body;
    return true;
}

void PhysicsWorld::teleport_player(Vec3 feet_pos) {
    if (!impl_->initialized) return;
    impl_->character->SetPosition(to_jph_r(feet_pos));
    impl_->character->SetLinearVelocity(JPH::Vec3::sZero());

    JPH::DefaultBroadPhaseLayerFilter bp_filter(impl_->obj_vs_bp_filter, Layers::MOVING);
    JPH::DefaultObjectLayerFilter     obj_filter(impl_->obj_pair_filter, Layers::MOVING);
    JPH::BodyFilter                   body_filter;
    JPH::ShapeFilter                  shape_filter;
    if (impl_->is_crouching) {
        if (impl_->character->SetShape(impl_->stand_shape, 0.05f, bp_filter, obj_filter, body_filter, shape_filter, *impl_->temp_alloc)) {
            impl_->is_crouching = false;
        }
    }
    impl_->character->RefreshContacts(bp_filter, obj_filter, body_filter, shape_filter, *impl_->temp_alloc);
}

CharacterMoveResult PhysicsWorld::query_character_state() const {
    CharacterMoveResult r{};
    if (!impl_->initialized) return r;

    r.feet_pos   = from_jph_r(impl_->character->GetPosition());
    r.velocity   = from_jph(impl_->character->GetLinearVelocity());
    const auto gs = impl_->character->GetGroundState();
    r.on_ground  = (gs == JPH::CharacterVirtual::EGroundState::OnGround);
    if (gs == JPH::CharacterVirtual::EGroundState::OnGround || gs == JPH::CharacterVirtual::EGroundState::OnSteepGround) {
        const Vec3 n = from_jph(impl_->character->GetGroundNormal());
        r.slope_normal = (length_sq(n) > 1e-6f) ? normalize(n) : Vec3{0.0f, 0.0f, 1.0f};
    } else {
        r.slope_normal = {0.0f, 0.0f, 1.0f};
    }
    r.crouching  = impl_->is_crouching;
    r.eye_height = impl_->is_crouching ? body_.crouch_eye : body_.eye;
    return r;
}

CharacterMoveResult PhysicsWorld::step_character(
    Vec3 desired_vel_zup, float dt_sec, bool want_crouch, bool jumping_up, bool disable_stick_to_floor) {
    if (!impl_->initialized || dt_sec <= 0.0f) {
        return query_character_state();
    }

    JPH::DefaultBroadPhaseLayerFilter bp_filter(impl_->obj_vs_bp_filter, Layers::MOVING);
    JPH::DefaultObjectLayerFilter     obj_filter(impl_->obj_pair_filter, Layers::MOVING);
    JPH::BodyFilter                   body_filter;
    JPH::ShapeFilter                  shape_filter;

    // Crouch / uncrouch transition with overhead clearance verification
    if (want_crouch && !impl_->is_crouching) {
        if (impl_->character->SetShape(impl_->crouch_shape, 0.05f, bp_filter, obj_filter, body_filter, shape_filter, *impl_->temp_alloc)) {
            impl_->is_crouching = true;
        }
    } else if (!want_crouch && impl_->is_crouching) {
        if (impl_->character->SetShape(impl_->stand_shape, 0.05f, bp_filter, obj_filter, body_filter, shape_filter, *impl_->temp_alloc)) {
            impl_->is_crouching = false;
        }
    }

    impl_->character->SetLinearVelocity(to_jph(desired_vel_zup));

    JPH::CharacterVirtual::ExtendedUpdateSettings upd{};
    upd.mWalkStairsStepUp          = JPH::Vec3(0.0f, 0.35f, 0.0f);
    upd.mWalkStairsMinStepForward  = 0.02f;
    upd.mWalkStairsStepForwardTest = 0.15f;
    upd.mStickToFloorStepDown      = (jumping_up || disable_stick_to_floor || desired_vel_zup.z > 0.25f)
        ? JPH::Vec3::sZero()
        : JPH::Vec3(0.0f, -0.35f, 0.0f);

    // Gravity is already integrated by qm_step; pass zero gravity here to avoid double-gravity.
    impl_->character->ExtendedUpdate(
        dt_sec,
        JPH::Vec3::sZero(),
        upd,
        bp_filter,
        obj_filter,
        body_filter,
        shape_filter,
        *impl_->temp_alloc);

    // Jolt CharacterVirtual::MoveShape does not mutate mLinearVelocity on wall/ceiling contacts.
    // Explicitly clip velocity against collided walls and ceilings (2 passes for corners) so
    // running into walls kills phantom speedometer speed and jumping into low ceilings never glues.
    Vec3 clipped_vel = desired_vel_zup;
    const auto& contacts = impl_->character->GetActiveContacts();
    for (int pass = 0; pass < 2; ++pass) {
        for (const auto& c : contacts) {
            if (!c.mHadCollision) continue;
            const Vec3 n = normalize(from_jph(c.mContactNormal));
            const bool is_wall    = std::fabs(n.z) < 0.65f;
            const bool is_ceiling = n.z < -0.5f;
            if (is_wall || is_ceiling) {
                const float vn = dot(clipped_vel, n);
                if (vn < 0.0f) {
                    clipped_vel = clipped_vel - n * vn;
                }
            }
        }
    }

    const auto gs = impl_->character->GetGroundState();
    if (gs == JPH::CharacterVirtual::EGroundState::OnGround && !jumping_up && clipped_vel.z < 0.0f) {
        clipped_vel.z = 0.0f;
    }
    impl_->character->SetLinearVelocity(to_jph(clipped_vel));

    return query_character_state();
}

bool PhysicsWorld::probe_ledge(Vec3 feet_pos, Vec3 wish_dir_xy, float max_rise_m, LedgeProbeResult& out) const {
    out = LedgeProbeResult{};
    if (!impl_->initialized || !(max_rise_m > 0.35f)) return false;
    if (!std::isfinite(feet_pos.x) || !std::isfinite(feet_pos.y) || !std::isfinite(feet_pos.z)) return false;

    Vec3 dir{wish_dir_xy.x, wish_dir_xy.y, 0.0f};
    const float dir_len = length(dir);
    if (dir_len < 1e-5f) return false;
    dir = dir / dir_len;

    // 1. Forward wall checks at waist (+0.55m) and chest (+1.15m) heights
    const float max_wall_dist = kPlayerRadius + 0.50f;
    const float probe_heights[2] = {0.55f, 1.15f};
    RaycastHit wall_hit{};
    Vec3 wall_n{};
    for (float hz : probe_heights) {
        const Vec3 orig{feet_pos.x, feet_pos.y, feet_pos.z + hz};
        const RaycastHit rh = raycast_world(orig, dir, max_wall_dist);
        if (!rh.hit) continue;
        if (std::fabs(rh.normal.z) >= 0.35f) continue;

        Vec3 horiz_n{rh.normal.x, rh.normal.y, 0.0f};
        const float nlen = length(horiz_n);
        if (nlen < 1e-5f) continue;
        horiz_n = horiz_n / nlen;
        if (dot(horiz_n, dir) > -0.25f) continue;

        if (!wall_hit.hit || rh.distance < wall_hit.distance) {
            wall_hit = rh;
            wall_n   = horiz_n;
        }
    }
    if (!wall_hit.hit) return false;

    // Project player XY onto the vertical wall plane along -wall_n
    const Vec3 to_player_xy{feet_pos.x - wall_hit.point.x, feet_pos.y - wall_hit.point.y, 0.0f};
    const float dist_from_wall = dot(to_player_xy, wall_n);
    if (dist_from_wall < 0.05f || dist_from_wall > kPlayerRadius + 0.55f) return false;

    const Vec3 wall_plane_xy{
        feet_pos.x - wall_n.x * dist_from_wall,
        feet_pos.y - wall_n.y * dist_from_wall,
        0.0f,
    };

    // 2. Step inward onto ledge (-wall_n * 0.42m) and cast downward to find flat walkable top
    float down_start_z = feet_pos.z + max_rise_m + 0.35f;
    const RaycastHit ceil_above = raycast_world(
        {feet_pos.x, feet_pos.y, feet_pos.z + 0.55f}, {0.0f, 0.0f, 1.0f}, max_rise_m + 0.35f);
    if (ceil_above.hit) {
        down_start_z = std::min(down_start_z, ceil_above.point.z - 0.05f);
    }

    const Vec3 down_probe_xy{
        wall_plane_xy.x - wall_n.x * 0.42f,
        wall_plane_xy.y - wall_n.y * 0.42f,
        0.0f,
    };
    const float min_top_z = feet_pos.z + 0.30f;

    RaycastHit top_hit{};
    float cur_top_z = down_start_z;
    for (int attempt = 0; attempt < 3 && cur_top_z > min_top_z + 0.05f; ++attempt) {
        const float cast_dist = cur_top_z - min_top_z;
        const RaycastHit dh = raycast_world(
            {down_probe_xy.x, down_probe_xy.y, cur_top_z}, {0.0f, 0.0f, -1.0f}, cast_dist);
        if (!dh.hit) break;

        const float cand_rise = dh.point.z - feet_pos.z;
        if (dh.normal.z > 0.70f && cand_rise > 0.35f && cand_rise <= max_rise_m) {
            top_hit = dh;
            break;
        }
        // Step just below an upper roof/slab or non-walkable underside and retry
        cur_top_z = dh.point.z - 0.06f;
    }
    if (!top_hit.hit) return false;

    const float top_z = top_hit.point.z;
    const float rise  = top_z - feet_pos.z;
    if (!(rise > 0.35f && rise <= max_rise_m)) return false;

    // 3. Construct start & lip (offset cleanly >= 0.38m off wall so capsule does not intersect wall)
    const Vec3 start = feet_pos;
    const float lip_standoff = std::max(dist_from_wall, kPlayerRadius + 0.03f);
    const Vec3 lip{
        wall_plane_xy.x + wall_n.x * lip_standoff,
        wall_plane_xy.y + wall_n.y * lip_standoff,
        top_z,
    };

    // Verify vertical climb clearance from start to lip + crouched capsule headroom
    const Vec3 wall_tangent{-wall_n.y, wall_n.x, 0.0f};
    const float climb_clear_top = top_z + body_.crouch - 0.05f;
    const float climb_check_start_z = start.z + 0.55f;
    if (climb_clear_top > climb_check_start_z + 0.05f) {
        const float climb_span = climb_clear_top - climb_check_start_z;
        const float lat_offsets[3] = {0.0f, 0.26f, -0.26f};
        for (float lat : lat_offsets) {
            const Vec3 ro{
                lip.x + wall_tangent.x * lat,
                lip.y + wall_tangent.y * lat,
                climb_check_start_z,
            };
            if (raycast_world(ro, {0.0f, 0.0f, 1.0f}, climb_span).hit) {
                return false;
            }
        }
    }

    // 4. Validate top landing point (prefer 0.55m onto ledge; fallback 0.42m for narrower ledges)
    auto has_top_clearance = [&](Vec3 cand_top) -> bool {
        // Horizontal distance from lip to top must exceed 0.1m per qm_traversal.h contract
        const Vec3 pull_vec{cand_top.x - lip.x, cand_top.y - lip.y, 0.0f};
        const float pull_dist = length(pull_vec);
        if (pull_dist <= 0.1f) return false;
        const Vec3 pull_dir = pull_vec / pull_dist;

        // Confirm walkable surface directly under cand_top within 0.12m of top_z
        const RaycastHit support = raycast_world(
            {cand_top.x, cand_top.y, top_z + 0.25f}, {0.0f, 0.0f, -1.0f}, 0.45f);
        if (!support.hit || support.normal.z <= 0.70f || std::fabs(support.point.z - top_z) > 0.12f) {
            return false;
        }

        // Check horizontal pull corridor from lip to cand_top
        const float pull_heights[2] = {0.35f, 0.90f};
        for (float ph : pull_heights) {
            const Vec3 ro{lip.x, lip.y, top_z + ph};
            if (raycast_world(ro, pull_dir, pull_dist).hit) {
                return false;
            }
        }

        // Check overhead capsule clearance above cand_top (at least crouched capsule height 1.10m)
        const float clear_r = kPlayerRadius * 0.80f;
        const float clear_h = body_.crouch - 0.08f;
        const Vec3 up_offsets[5] = {
            {0.0f, 0.0f, 0.0f},
            { clear_r, 0.0f, 0.0f},
            {-clear_r, 0.0f, 0.0f},
            {0.0f,  clear_r, 0.0f},
            {0.0f, -clear_r, 0.0f},
        };
        for (const Vec3& off : up_offsets) {
            const Vec3 ro{cand_top.x + off.x, cand_top.y + off.y, top_z + 0.08f};
            if (raycast_world(ro, {0.0f, 0.0f, 1.0f}, clear_h).hit) {
                return false;
            }
        }

        // Check radial horizontal clearance around cand_top at hip & shoulder heights
        const float radial_dist = kPlayerRadius - 0.03f;
        const float radial_heights[2] = {0.38f, 0.90f};
        constexpr float kInvSqrt2 = 0.70710678f;
        const Vec3 radial_dirs[8] = {
            { 1.0f,  0.0f, 0.0f}, {-1.0f,  0.0f, 0.0f},
            { 0.0f,  1.0f, 0.0f}, { 0.0f, -1.0f, 0.0f},
            { kInvSqrt2,  kInvSqrt2, 0.0f}, {-kInvSqrt2,  kInvSqrt2, 0.0f},
            { kInvSqrt2, -kInvSqrt2, 0.0f}, {-kInvSqrt2, -kInvSqrt2, 0.0f},
        };
        for (float rh : radial_heights) {
            const Vec3 ro{cand_top.x, cand_top.y, top_z + rh};
            for (const Vec3& rd : radial_dirs) {
                if (raycast_world(ro, rd, radial_dist).hit) {
                    return false;
                }
            }
        }
        return true;
    };

    const float top_steps[2] = {0.55f, 0.42f};
    bool found_top = false;
    Vec3 best_top{};
    for (float step_in : top_steps) {
        const Vec3 cand{
            wall_plane_xy.x - wall_n.x * step_in,
            wall_plane_xy.y - wall_n.y * step_in,
            top_z,
        };
        if (has_top_clearance(cand)) {
            best_top  = cand;
            found_top = true;
            break;
        }
    }
    if (!found_top) return false;

    out.hit         = true;
    out.start       = start;
    out.lip         = lip;
    out.top         = best_top;
    out.top.z       = out.lip.z; // Guarantee exact lip.z == top.z per qm_traversal.h
    out.wall_normal = wall_n;
    out.rise_m      = rise;
    out.gap_m       = std::max(0.0f, dist_from_wall - body_.radius);
    return true;
}

bool PhysicsWorld::step_traversal_move(Vec3 target_feet_pos, bool want_crouch, Vec3& out_actual_feet_pos) {
    if (!impl_->initialized) {
        out_actual_feet_pos = target_feet_pos;
        return false;
    }

    const Vec3 start_pos = from_jph_r(impl_->character->GetPosition());
    if (!std::isfinite(target_feet_pos.x) || !std::isfinite(target_feet_pos.y) || !std::isfinite(target_feet_pos.z)) {
        out_actual_feet_pos = start_pos;
        return false;
    }

    JPH::DefaultBroadPhaseLayerFilter bp_filter(impl_->obj_vs_bp_filter, Layers::MOVING);
    JPH::DefaultObjectLayerFilter     obj_filter(impl_->obj_pair_filter, Layers::MOVING);
    JPH::BodyFilter                   body_filter;
    JPH::ShapeFilter                  shape_filter;

    if (want_crouch && !impl_->is_crouching) {
        if (impl_->character->SetShape(impl_->crouch_shape, 0.05f, bp_filter, obj_filter, body_filter, shape_filter, *impl_->temp_alloc)) {
            impl_->is_crouching = true;
        }
    } else if (!want_crouch && impl_->is_crouching) {
        if (impl_->character->SetShape(impl_->stand_shape, 0.05f, bp_filter, obj_filter, body_filter, shape_filter, *impl_->temp_alloc)) {
            impl_->is_crouching = false;
        }
    }

    const Vec3 delta = target_feet_pos - start_pos;
    const float delta_len = length(delta);
    if (delta_len < 1e-5f) {
        out_actual_feet_pos = start_pos;
        return true;
    }

    const float step_dt = std::clamp(delta_len / 8.0f, 1.0f / 240.0f, 1.0f / 30.0f);
    const Vec3 move_vel = delta / step_dt;
    impl_->character->SetLinearVelocity(to_jph(move_vel));

    JPH::CharacterVirtual::ExtendedUpdateSettings upd{};
    upd.mWalkStairsStepUp     = JPH::Vec3::sZero();
    upd.mStickToFloorStepDown = JPH::Vec3::sZero();

    impl_->character->ExtendedUpdate(
        step_dt,
        JPH::Vec3::sZero(),
        upd,
        bp_filter,
        obj_filter,
        body_filter,
        shape_filter,
        *impl_->temp_alloc);

    out_actual_feet_pos = from_jph_r(impl_->character->GetPosition());
    const float err = length(target_feet_pos - out_actual_feet_pos);
    const bool obstructed = (err > 0.06f) || (delta_len > 0.005f && err > std::max(0.015f, 0.55f * delta_len));
    if (obstructed) {
        impl_->character->SetLinearVelocity(JPH::Vec3::sZero());
        return false;
    }

    const Vec3 actual_vel = (out_actual_feet_pos - start_pos) / step_dt;
    impl_->character->SetLinearVelocity(to_jph(actual_vel));
    return true;
}

uint32_t PhysicsWorld::add_box(Vec3 center, Vec3 half, Vec3 right, Vec3 forward, Vec3 up) {
    if (!impl_->initialized) return 0;
    // Box axes in Jolt space: x = right, y = up, z = -forward (world_to_jolt, det = +1)
    const JPH::Mat44 rot(JPH::Vec4(to_jph(right), 0.0f), JPH::Vec4(to_jph(up), 0.0f), JPH::Vec4(-to_jph(forward), 0.0f),
                         JPH::Vec4(0.0f, 0.0f, 0.0f, 1.0f));
    // No convex radius: edges stay as sharp as the gym's triangles
    const JPH::BodyCreationSettings body(new JPH::BoxShape(JPH::Vec3(half.x, half.z, half.y), 0.0f), to_jph_r(center),
                                         rot.GetQuaternion().Normalized(), JPH::EMotionType::Static, Layers::NON_MOVING);
    const JPH::BodyID id = impl_->physics_system->GetBodyInterface().CreateAndAddBody(body, JPH::EActivation::DontActivate);
    return id.IsInvalid() ? 0u : id.GetIndexAndSequenceNumber() + 1u;
}

void PhysicsWorld::remove_box(uint32_t id) {
    if (!impl_->initialized || id == 0u) return;
    JPH::BodyInterface& body_if = impl_->physics_system->GetBodyInterface();
    body_if.RemoveBody(JPH::BodyID(id - 1u));
    body_if.DestroyBody(JPH::BodyID(id - 1u));
}

void PhysicsWorld::commit_boxes() {
    // The world is never stepped with Update(), so this is also what frees the broad phase's old nodes
    if (impl_->initialized) impl_->physics_system->OptimizeBroadPhase();
}

void PhysicsWorld::set_gym_solid(bool solid) {
    if (!impl_->initialized) return;
    JPH::BodyInterface& body_if = impl_->physics_system->GetBodyInterface();
    bool changed = false;
    for (const JPH::BodyID& id : {impl_->gym_body_id, impl_->second_body_id, impl_->third_body_id}) {
        if (id.IsInvalid() || body_if.IsAdded(id) == solid) continue;
        if (solid) body_if.AddBody(id, JPH::EActivation::DontActivate);
        else       body_if.RemoveBody(id);
        changed = true;
    }
    if (changed) commit_boxes();
}

void PhysicsWorld::shift_player(Vec3 delta) {
    if (!impl_->initialized) return;
    impl_->character->SetPosition(impl_->character->GetPosition() + to_jph(delta));
    JPH::DefaultBroadPhaseLayerFilter bp_filter(impl_->obj_vs_bp_filter, Layers::MOVING);
    JPH::DefaultObjectLayerFilter     obj_filter(impl_->obj_pair_filter, Layers::MOVING);
    impl_->character->RefreshContacts(bp_filter, obj_filter, {}, {}, *impl_->temp_alloc);
}

RaycastHit PhysicsWorld::raycast_world(Vec3 origin, Vec3 dir_unit, float max_dist) const {
    RaycastHit out{};
    if (!impl_->initialized || max_dist <= 0.0f) return out;

    const JPH::RRayCast ray(to_jph_r(origin), to_jph(dir_unit * max_dist));
    JPH::RayCastResult hit{};
    if (impl_->physics_system->GetNarrowPhaseQuery().CastRay(ray, hit)) {
        out.hit = true;
        out.distance = hit.mFraction * max_dist;
        out.point = origin + dir_unit * out.distance;
        out.target_id = -1;

        JPH::BodyLockRead lock(impl_->physics_system->GetBodyLockInterface(), hit.mBodyID);
        if (lock.Succeeded()) {
            const JPH::Body& body = lock.GetBody();
            const JPH::RVec3 hp = ray.GetPointOnRay(hit.mFraction);
            const JPH::Vec3 n = body.GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, hp);
            out.normal = normalize(from_jph(n));
        }
    }
    return out;
}

RaycastHit PhysicsWorld::sweep_ball(Vec3 origin, Vec3 dir_unit, float max_dist, float radius) const {
    RaycastHit out{};
    if (!impl_->initialized || max_dist <= 0.0f) return out;
    if (radius < 1e-3f) return raycast_world(origin, dir_unit, max_dist);

    struct Nearest : JPH::CastShapeCollector {
        Vec3  dir{};
        float frac = 2.0f;
        Vec3  normal{}, point{};
        void AddHit(const JPH::ShapeCastResult& r) override {
            const Vec3 n = normalize(from_jph(-r.mPenetrationAxis));
            const float f = std::max(0.0f, r.mFraction);
            if (f >= frac || dot(n, dir) > -1e-4f) return; // it slides along or leaves that surface
            frac = f;
            normal = n;
            point = from_jph(r.mContactPointOn2);
        }
    } nearest;
    nearest.dir = dir_unit;
    JPH::SphereShape ball(radius);
    ball.SetEmbedded();
    JPH::ShapeCastSettings settings;
    const JPH::RShapeCast cast(&ball, JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sTranslation(to_jph_r(origin)), to_jph(dir_unit * max_dist));
    impl_->physics_system->GetNarrowPhaseQuery().CastShape(cast, settings, JPH::RVec3::sZero(), nearest);
    if (nearest.frac > 1.0f) return out;
    out.hit = true;
    out.distance = nearest.frac * max_dist;
    out.point = nearest.point;
    out.normal = nearest.normal;
    out.target_id = -1;
    return out;
}

static bool ray_aabb_intersect(Vec3 orig, Vec3 dir, float max_dist, Vec3 center, Vec3 half_ext,
                               float& out_t, Vec3& out_normal) {
    float tmin = 0.0f;
    float tmax = max_dist;
    int hit_axis = -1;
    float hit_sign = 0.0f;

    for (int i = 0; i < 3; ++i) {
        const float bmin = center[i] - half_ext[i];
        const float bmax = center[i] + half_ext[i];
        if (std::fabs(dir[i]) < 1e-6f) {
            if (orig[i] < bmin || orig[i] > bmax) return false;
        } else {
            const float inv_d = 1.0f / dir[i];
            float t1 = (bmin - orig[i]) * inv_d;
            float t2 = (bmax - orig[i]) * inv_d;
            float sign = -1.0f;
            if (t1 > t2) {
                std::swap(t1, t2);
                sign = 1.0f;
            }
            if (t1 > tmin) {
                tmin = t1;
                hit_axis = i;
                hit_sign = sign;
            }
            tmax = std::min(tmax, t2);
            if (tmin > tmax) return false;
        }
    }

    if (tmin < 0.0f || tmin > max_dist) return false;
    out_t = tmin;
    out_normal = {0.0f, 0.0f, 0.0f};
    if (hit_axis >= 0) out_normal[hit_axis] = hit_sign;
    else out_normal = -dir;
    return true;
}

RaycastHit PhysicsWorld::raycast_hitscan(Vec3 origin, Vec3 dir_unit, float max_dist,
                                         const std::vector<RangeTarget>& targets) const {
    RaycastHit best = raycast_world(origin, dir_unit, max_dist);
    float best_dist = best.hit ? best.distance : max_dist;

    for (const auto& t : targets) {
        if (t.hidden) continue;
        float hit_t = 0.0f;
        Vec3 hit_n{};
        if (ray_aabb_intersect(origin, dir_unit, best_dist, t.current_pos, t.half_extents, hit_t, hit_n)) {
            best_dist = hit_t;
            best.hit = true;
            best.distance = hit_t;
            best.point = origin + dir_unit * hit_t;
            best.normal = hit_n;
            best.target_id = t.id;
        }
    }
    return best;
}

bool PhysicsWorld::probe_wall(Vec3 player_feet_pos, Vec3 probe_dir, float max_dist, qm_wall_probe_result_t* out_hit, float max_lean) const {
    if (!impl_->initialized || !out_hit) return false;
    out_hit->hit = 0;

    const float dir_len = length(probe_dir);
    if (dir_len < 1e-5f) return false;
    const Vec3 dir = probe_dir / dir_len;

    // Probe from torso height so walls at chest level trigger wall-bounce cleanly
    const Vec3 origin = {player_feet_pos.x, player_feet_pos.y, player_feet_pos.z + 0.95f};
    const RaycastHit rh = raycast_world(origin, dir, max_dist + body_.radius);
    if (!rh.hit) return false;

    // Reject floors and ceilings; require a mostly vertical wall surface
    if (rh.normal.z < -0.35f || rh.normal.z > max_lean) return false;

    out_hit->hit = 1;
    out_hit->normal[0] = rh.normal.x;
    out_hit->normal[1] = rh.normal.y;
    out_hit->normal[2] = rh.normal.z;
    out_hit->distance_m = std::max(0.0f, rh.distance - body_.radius);
    return true;
}

int PhysicsWorld::qm_wall_probe_callback(
    const float pos[3],
    const float probe_dir[3],
    float max_dist_m,
    qm_wall_probe_result_t* out_hit,
    void* user_ctx) {
    auto* self = static_cast<const PhysicsWorld*>(user_ctx);
    if (!self || !pos || !probe_dir || !out_hit) return 0;
    return self->probe_wall(
        {pos[0], pos[1], pos[2]},
        {probe_dir[0], probe_dir[1], probe_dir[2]},
        max_dist_m,
        out_hit,
        0.72f) ? 1 : 0; // the solver has its own, stricter limit where it needs one
}

} // namespace sb
