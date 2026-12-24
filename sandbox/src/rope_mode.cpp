#include "rope_mode.h"

#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sb {

namespace {

Vec3 to_vec(const float v[3]) { return {v[0], v[1], v[2]}; }

int raycast(const float origin[3], const float dir[3], float max_dist, rs_raycast_hit_t* out, void* ctx) {
    const RaycastHit h = static_cast<const PhysicsWorld*>(ctx)->raycast_world(to_vec(origin), to_vec(dir), max_dist);
    if (!h.hit) return 0;
    out->hit        = 1;
    out->distance_m = h.distance;
    const float p[3] = {h.point.x, h.point.y, h.point.z};
    const float n[3] = {h.normal.x, h.normal.y, h.normal.z};
    std::copy(p, p + 3, out->point);
    std::copy(n, n + 3, out->normal);
    return 1;
}

// Repeatable 0..1 value per building.
float pick(int a, int b, int salt) {
    RangeRng r(static_cast<uint64_t>(a * 73 + b * 1009 + salt * 9176 + 5));
    return r.uniform();
}

} // namespace

void add_rope_district(MeshData& m) {
    constexpr float kPitch = 52.0f; // 30 m blocks, 22 m streets
    constexpr float kHalf  = 15.0f;
    constexpr int   kRows  = 15;
    constexpr float kY0    = -1258.0f;
    const Vec3 street{0.33f, 0.35f, 0.39f}, park{0.30f, 0.45f, 0.32f}, trim{0.92f, 0.62f, 0.24f};
    const Vec3 walls[5] = {{0.52f, 0.44f, 0.40f}, {0.42f, 0.49f, 0.58f}, {0.58f, 0.54f, 0.46f},
                           {0.38f, 0.42f, 0.47f}, {0.50f, 0.39f, 0.44f}};

    m.add_box({0.0f, -880.0f, -0.5f}, {190.0f, 450.0f, 0.5f}, street, 0.25f);

    // Start terrace across the avenue
    m.add_box({0.0f, -1295.0f, 15.0f}, {11.0f, 9.0f, 15.0f}, {0.30f, 0.34f, 0.42f}, 0.25f);
    m.add_box({0.0f, -1286.3f, 30.02f}, {11.0f, 0.3f, 0.03f}, trim, 0.0f);

    for (int row = 0; row < kRows; ++row) {
        for (int col = -3; col < 3; ++col) {
            const float x = (static_cast<float>(col) + 0.5f) * kPitch;
            const float y = kY0 + static_cast<float>(row) * kPitch;
            const bool  avenue = col == -1 || col == 0;
            if (pick(row, col, 1) < (avenue ? 0.0f : 0.16f)) {
                m.add_box({x, y, 0.05f}, {kHalf, kHalf, 0.05f}, park, 0.25f); // Open square
                continue;
            }
            const float h   = 34.0f + 44.0f * pick(row, col, 2);
            const Vec3  col_wall = walls[static_cast<int>(pick(row, col, 3) * 4.99f)];
            m.add_box({x, y, h * 0.5f}, {kHalf, kHalf, h * 0.5f}, col_wall, 0.25f);
            m.add_box({x, y, h + 0.3f}, {kHalf + 0.4f, kHalf + 0.4f, 0.3f}, trim * 0.8f, 0.0f); // Roof ledge
            if (pick(row, col, 4) > 0.45f) {
                const float th = 10.0f + 22.0f * pick(row, col, 5);
                m.add_box({x, y, h + 0.6f + th * 0.5f}, {8.5f, 8.5f, th * 0.5f}, col_wall * 1.12f, 0.25f);
            }
        }
        // Footbridges over the avenue here and there: something to swing under or land on
        if (row % 4 == 2) {
            m.add_box({0.0f, kY0 + static_cast<float>(row) * kPitch, 33.0f}, {11.2f, 2.0f, 0.5f}, {0.60f, 0.63f, 0.68f}, 0.25f);
        }
    }
}

void RopeMode::set_preset(rs_preset_id_t p) {
    preset = (p >= 0 && p < RS_PRESET_COUNT) ? p : RS_PRESET_RELAXED;
    if (preset != RS_PRESET_CUSTOM) rs_params_defaults(preset, &params);
}

void RopeMode::enter(PhysicsWorld& phys) {
    active = true;
    top_speed_seen = 0.0f;
    swings = 0;
    respawn(phys);
}

void RopeMode::respawn(PhysicsWorld& phys) {
    phys.teleport_player(kRopeSpawn);
    const CharacterMoveResult c = phys.query_character_state();
    rs_state_init(&state);
    rs_motion_init(&motion);
    fx.reset();
    body.cut();
    wall_lost_ = {};
    feet        = c.feet_pos;
    on_floor    = c.on_ground;
    marker_on_  = false;
    bot_hold_   = false;
    bot_wait_   = 0.0f;
    view_speed_ = 0.0f;
}

void RopeMode::say(const char* text) {
    note       = text;
    note_timer = 1.4f;
}

rs_input_t RopeMode::make_input(PhysicsWorld& phys) const {
    rs_input_t in{};
    in.pos[0] = feet.x;
    in.pos[1] = feet.y;
    in.pos[2] = feet.z;
    std::copy(state.vel, state.vel + 3, in.vel);
    in.raycast     = &raycast;
    in.raycast_ctx = &phys;
    return in;
}

void RopeMode::step(PhysicsWorld& phys, const RopeFrameInput& fin, float dt, float& cam_yaw_rad, float cam_pitch_rad) {
    if (!(dt > 0.0f)) return;
    RopeFrameInput use = fin;
    if (autopilot) {
        // Hold until climbing, let go, catch again on the way down.
        const float climb = std::atan2(state.vel[2], std::hypot(state.vel[0], state.vel[1]));
        bot_wait_ += dt;
        if (state.line.active) {
            bot_hold_ = !(climb > 0.40f && state.swing_time_sec > 0.3f);
            bot_wait_ = 0.0f;
        } else if (!bot_hold_) {
            bot_hold_ = bot_wait_ > 0.12f && !on_floor && state.vel[2] < 1.0f;
        }
        use = {};
        use.move_y       = 1.0f;
        use.swing_held   = bot_hold_;
        use.jump_pressed = on_floor && feet.z > 25.0f && feet.y > kRopeSpawn.y + 2.0f;
        const float home = std::atan2(feet.x * 0.03f, 1.0f); // Look back down the avenue
        cam_yaw_rad += (home - cam_yaw_rad) * std::min(1.0f, 3.0f * dt);
    }

    events = 0;
    // Split long frames so the character sweep stays short; the core splits further on its own.
    const int   parts = std::max(1, static_cast<int>(std::ceil(dt * 120.0f - 0.01f)));
    const float h     = dt / static_cast<float>(parts);
    for (int i = 0; i < parts; ++i) {
        rs_input_t in = make_input(phys);
        in.dt_sec        = h;
        in.wish_forward  = use.move_y;
        in.wish_right    = use.move_x;
        in.cam_yaw_rad   = cam_yaw_rad;
        in.cam_pitch_rad = cam_pitch_rad;
        in.swing_held    = use.swing_held;
        in.jump_held     = use.jump_held;
        in.jump_pressed  = use.jump_pressed && i == 0;
        in.looking       = use.looking;
        in.on_ground     = on_floor ? 1 : 0;
        // Walls that only the capsule touched still count as walls to the core
        in.wall_speed    = length(wall_lost_);
        if (in.wall_speed > 0.3f) {
            in.wall_normal[0] = wall_lost_.x / in.wall_speed;
            in.wall_normal[1] = wall_lost_.y / in.wall_speed;
        } else {
            in.wall_speed = 0.0f;
        }
        rs_step(&params, &in, &state, &state);
        cam_yaw_rad += state.camera_yaw_delta_rad;

        // Jolt owns the real collision: move by the core's step, then keep what the capsule lost.
        const Vec3 want     = to_vec(state.move_delta) / h;
        const bool airborne = !state.on_ground;
        const CharacterMoveResult moved = phys.step_character(want, h, false, airborne, airborne);
        feet     = moved.feet_pos;
        on_floor = moved.on_ground && !(airborne && state.vel[2] > 0.5f);
        // `want` is the average over the step, so the core may already have stopped at this surface:
        // only take away what still goes into it.
        const Vec3  blocked = moved.velocity - want;
        const float size    = length(blocked);
        wall_lost_ = {};
        if (size > 0.01f) {
            const Vec3  out  = blocked / size;
            const float left = std::clamp(-dot(to_vec(state.vel), out), 0.0f, size);
            state.vel[0] += out.x * left;
            state.vel[1] += out.y * left;
            state.vel[2] += out.z * left;
            if (airborne) wall_lost_ = Vec3{out.x, out.y, 0.0f} * left;
        }

        events |= state.events;
        rs_motion_update(&params, &state, h, &motion);
        fx.step(state, motion, h);

        if (state.events & RS_EVENT_ATTACHED) ++swings;
        if ((state.events & RS_EVENT_JUMPED) && state.jump_kind == RS_JUMP_WALL) say("Wall kick");
        if (state.events & RS_EVENT_LAUNCHED) say(state.launch_quality > 0.9f ? "Great release" : "Good release");
        if ((state.events & RS_EVENT_RELEASED) && state.release_reason != RS_RELEASE_BUTTON &&
            state.release_reason != RS_RELEASE_JUMP) {
            say(rs_release_reason_name(state.release_reason));
        }
    }

    body.step(phys, params, state, motion, dt);

    note_timer   = std::max(0.0f, note_timer - dt);
    view_speed_ += (state.speed - view_speed_) * (1.0f - std::exp(-3.0f * dt));
    top_speed_seen = std::max(top_speed_seen, state.speed);

    marker_timer_ -= dt;
    if (state.line.active || !show_marker) {
        marker_on_ = false;
    } else if (marker_timer_ <= 0.0f) {
        marker_timer_ = 0.1f;
        rs_input_t in = make_input(phys);
        in.cam_yaw_rad   = cam_yaw_rad;
        in.cam_pitch_rad = cam_pitch_rad;
        marker_on_ = rs_find_anchor(&params, &in, &marker_) != 0;
    }

    if (feet.z < -25.0f) respawn(phys); // Fell off the edge of the district
}

void RopeMode::append_visuals(std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams, MeshData& character, float cam_yaw_rad) const {
    character.vertices.clear();
    character.indices.clear();
    if (!active) return;
    const Vec3 chest = feet + Vec3{0.0f, 0.0f, RS_BODY_HEIGHT};
    const Vec3 vel  = to_vec(state.vel);
    const Vec3 anchor = to_vec(state.anchor.point);

    // Animation off: a simple figure that hangs from the line, legs trail behind the movement
    Vec3 up{0.0f, 0.0f, 1.0f};
    if (state.line.active) up = normalize(normalize(anchor - chest) + Vec3{0.0f, 0.0f, 0.6f});
    const Vec3 head = chest + up * 0.52f;
    const Vec3 hips = chest - up * 0.25f;
    Vec3 legs = up * -1.0f;
    if (!on_floor) legs = normalize(legs - vel * std::min(0.03f, 0.8f / std::max(1.0f, length(vel))));
    const float yaw = length(Vec3{vel.x, vel.y, 0.0f}) > 1.0f ? dir_yaw_rad(vel) : cam_yaw_rad;
    const Vec3  side{std::cos(yaw), std::sin(yaw), 0.0f};
    const Vec3  suit{0.16f, 0.24f, 0.42f}, skin{0.92f, 0.70f, 0.52f}, accent{0.95f, 0.45f, 0.18f};
    Vec3 hand = state.line.active ? chest + normalize(anchor - chest) * 0.75f : chest + side * 0.34f - up * 0.25f;
    if (!first_person && body.visible()) {
        body.build_mesh(character);
        hand = body.hand();
    } else if (!first_person) {
        boxes.push_back({head, {0.13f, 0.14f, 0.15f}, yaw, skin, 0.1f});
        beams.push_back({hips, chest + up * 0.34f, 0.19f, suit, 0.1f});
        for (float s : {-1.0f, 1.0f}) {
            const Vec3 hip = hips + side * (0.11f * s);
            beams.push_back({hip, hip + legs * 0.82f, 0.075f, suit * 0.8f, 0.1f});
        }
        beams.push_back({chest + side * 0.22f + up * 0.25f, hand, 0.055f, accent, 0.1f});
        beams.push_back({chest - side * 0.22f + up * 0.25f, chest - side * 0.36f - up * 0.25f, 0.055f, accent, 0.1f});
    }

    const Vec3 from = first_person ? chest + side * 0.3f - up * 0.2f : hand;
    fx.draw(state, motion, from, boxes, beams);
    if (marker_on_) boxes.push_back({to_vec(marker_.point), {0.28f, 0.28f, 0.28f}, 0.785f, accent, 1.0f});
}

void RopeMode::camera(const PhysicsWorld& phys, Vec3 forward, Vec3 right, float base_fovy, Vec3& eye, float& fovy) const {
    const float rush = std::clamp(view_speed_ / 60.0f, 0.0f, 1.0f);
    fovy = std::min(110.0f, base_fovy + 16.0f * rush);
    if (first_person) {
        eye = feet + Vec3{0.0f, 0.0f, PhysicsWorld::kStandEyeHeight} + fx.camera_offset() * 0.4f;
        return;
    }
    const Vec3  pivot = feet + Vec3{0.0f, 0.0f, 1.65f} + fx.camera_offset();
    const Vec3  arm   = forward * -(5.0f + 1.8f * rush) + right * 0.35f + Vec3{0.0f, 0.0f, 0.55f};
    const float len   = length(arm);
    const Vec3  dir   = arm / len;
    const RaycastHit hit = phys.raycast_world(pivot, dir, len + 0.25f);
    eye = pivot + dir * (hit.hit ? std::max(0.3f, hit.distance - 0.25f) : len);
}

} // namespace sb
