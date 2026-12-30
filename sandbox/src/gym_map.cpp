#include "gym_map.h"
#include "range_discs.h"
#include "gear_mode.h"
#include "rope_mode.h"
#include "wall_ride_mode.h"

#include <cmath>

namespace sb {

void MeshData::add_tri(Vec3 a, Vec3 b, Vec3 c, Vec3 color, float grid_scale) {
    const Vec3 n = normalize(cross(b - a, c - a));
    const uint32_t base = static_cast<uint32_t>(vertices.size());
    const Vec3 pts[3] = {a, b, c};
    for (int i = 0; i < 3; ++i) {
        GymVertex v{};
        v.pos[0] = pts[i].x;
        v.pos[1] = pts[i].y;
        v.pos[2] = pts[i].z;
        v.normal[0] = n.x;
        v.normal[1] = n.y;
        v.normal[2] = n.z;
        v.color[0] = color.x;
        v.color[1] = color.y;
        v.color[2] = color.z;
        v.grid_scale = grid_scale;
        vertices.push_back(v);
    }
    indices.push_back(base);
    indices.push_back(base + 1);
    indices.push_back(base + 2);
}

void MeshData::add_quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 color, float grid_scale) {
    add_tri(a, b, c, color, grid_scale);
    add_tri(a, c, d, color, grid_scale);
}

void MeshData::add_box(Vec3 center, Vec3 h, Vec3 color, float grid_scale, float yaw_rad) {
    const float cs = std::cos(yaw_rad);
    const float sn = std::sin(yaw_rad);
    auto pt = [&](float x, float y, float z) -> Vec3 {
        return {
            center.x + x * cs - y * sn,
            center.y + x * sn + y * cs,
            center.z + z,
        };
    };

    const Vec3 p000 = pt(-h.x, -h.y, -h.z);
    const Vec3 p100 = pt( h.x, -h.y, -h.z);
    const Vec3 p110 = pt( h.x,  h.y, -h.z);
    const Vec3 p010 = pt(-h.x,  h.y, -h.z);
    const Vec3 p001 = pt(-h.x, -h.y,  h.z);
    const Vec3 p101 = pt( h.x, -h.y,  h.z);
    const Vec3 p111 = pt( h.x,  h.y,  h.z);
    const Vec3 p011 = pt(-h.x,  h.y,  h.z);

    // Outward CCW faces in right-handed Z-up space
    add_quad(p001, p101, p111, p011, color, grid_scale); // +Z top
    add_quad(p000, p010, p110, p100, color, grid_scale); // -Z bottom
    add_quad(p100, p110, p111, p101, color, grid_scale); // +X right
    add_quad(p010, p000, p001, p011, color, grid_scale); // -X left
    add_quad(p110, p010, p011, p111, color, grid_scale); // +Y front
    add_quad(p000, p100, p101, p001, color, grid_scale); // -Y back
}

void MeshData::add_ramp(Vec3 base_center, float width, float run_y, float height_z, Vec3 color, float grid_scale) {
    add_ramp_oriented(base_center, width, run_y, height_z, 0.0f, color, grid_scale);
}

void MeshData::add_ramp_oriented(Vec3 base_center, float width, float run_len, float height_z, float yaw_rad, Vec3 color, float grid_scale) {
    const float hx = width * 0.5f;
    const float cs = std::cos(yaw_rad);
    const float sn = std::sin(yaw_rad);
    auto pt = [&](float x, float y, float z) -> Vec3 {
        return {
            base_center.x + x * cs - y * sn,
            base_center.y + x * sn + y * cs,
            base_center.z + z,
        };
    };

    const Vec3 bl      = pt(-hx, 0.0f,    0.0f);
    const Vec3 br      = pt( hx, 0.0f,    0.0f);
    const Vec3 tr_base = pt( hx, run_len, 0.0f);
    const Vec3 tl_base = pt(-hx, run_len, 0.0f);
    const Vec3 tr_top  = pt( hx, run_len, height_z);
    const Vec3 tl_top  = pt(-hx, run_len, height_z);

    // Sloped face facing local -Y and +Z
    add_quad(bl, br, tr_top, tl_top, color, grid_scale);
    // Back vertical face (local +Y)
    add_quad(tr_base, tl_base, tl_top, tr_top, color * 0.82f, grid_scale);
    // Left vertical triangle (local -X)
    add_tri(tl_base, bl, tl_top, color * 0.88f, grid_scale);
    // Right vertical triangle (local +X)
    add_tri(br, tr_base, tr_top, color * 0.88f, grid_scale);
    // Bottom face (-Z)
    add_quad(bl, tl_base, tr_base, br, color * 0.7f, 0.0f);
}

static void add_gate(MeshData& m, Vec3 base_center, float inner_w, float inner_h, float yaw_rad, Vec3 color) {
    const float post_t = 0.25f;
    const float half_w = inner_w * 0.5f + post_t;
    const float cs = std::cos(yaw_rad);
    const float sn = std::sin(yaw_rad);
    auto offset = [&](float lx, float ly, float lz) -> Vec3 {
        return {
            base_center.x + lx * cs - ly * sn,
            base_center.y + lx * sn + ly * cs,
            base_center.z + lz,
        };
    };

    // Left post, right post, top bar, low threshold bar
    m.add_box(offset(-half_w, 0.0f, inner_h * 0.5f), {post_t, post_t, inner_h * 0.5f}, color, 0.0f, yaw_rad);
    m.add_box(offset( half_w, 0.0f, inner_h * 0.5f), {post_t, post_t, inner_h * 0.5f}, color, 0.0f, yaw_rad);
    m.add_box(offset(0.0f, 0.0f, inner_h + post_t), {half_w + post_t, post_t, post_t}, color, 0.0f, yaw_rad);
    m.add_box(offset(0.0f, 0.0f, 0.12f), {half_w + post_t, post_t, 0.12f}, color * 0.7f, 0.0f, yaw_rad);
}

// Rendering, player collision and drone collision all consume this mesh.
static void place_wing(MeshData& mesh, size_t first, Vec3 offset) {
    for (size_t i = first; i < mesh.vertices.size(); ++i) {
        mesh.vertices[i].pos[0] += offset.x;
        mesh.vertices[i].pos[1] += offset.y;
    }
}

static void place_playground(MeshData& mesh, size_t first, ApexPlaygroundLayout& ap) {
    for (size_t i = first; i < mesh.vertices.size(); ++i) {
        auto& v = mesh.vertices[i];
        const Vec3 p = apex_world({v.pos[0], v.pos[1], v.pos[2]});
        const Vec3 n = apex_direction({v.normal[0], v.normal[1], v.normal[2]});
        v.pos[0] = p.x;
        v.pos[1] = p.y;
        v.normal[0] = n.x;
        v.normal[1] = n.y;
    }
    const Vec3 sw = apex_world({ap.max_x, ap.min_y, 0});
    const Vec3 ne = apex_world({ap.min_x, ap.max_y, 0});
    ap.min_x = sw.x;
    ap.min_y = sw.y;
    ap.max_x = ne.x;
    ap.max_y = ne.y;
    auto move_point = [](Vec3& p) { p = apex_world(p); };
    move_point(ap.range_wall_max_line);
    for (auto* spawn : {&ap.main_spawn, &ap.zone1_climb_spawn, &ap.zone2_superglide_spawn,
                        &ap.zone2_mantle_jump_spawn, &ap.zone3_slide_strafe_spawn, &ap.zone4a_grapple_jump_spawn,
                        &ap.zone4b_slingshot_spawn, &ap.zone4c_pendulum_spawn, &ap.zone4d_tower_spawn,
                        &ap.zone5_course_spawn}) {
        move_point(spawn->position);
        spawn->yaw_rad += kApexYaw;
    }
    for (auto* walls : {&ap.climb_walls, &ap.tall_climb_walls}) {
        for (auto& wall : *walls) {
            move_point(wall.approach_pos);
            move_point(wall.lip_center);
            move_point(wall.top_center);
        }
    }
    for (auto& lane : ap.superglide_lanes) {
        move_point(lane.approach_pos);
        move_point(lane.lip_center);
        move_point(lane.launch_edge);
        move_point(lane.landing_front);
        move_point(lane.landing_center);
    }
    for (auto* points : {&ap.bhop_pad_centers, &ap.slingshot_pillars, &ap.pendulum_beams,
                         &ap.ascent_tower_decks, &ap.grapple_anchor_markers})
        for (auto& p : *points) move_point(p);
    for (auto& gate : ap.course_checkpoints) {
        move_point(gate.center);
        gate.yaw_rad += kApexYaw;
    }
    for (auto* p : {&ap.mantle_shaft_ledge_lip, &ap.mantle_shaft_overhang_bottom, &ap.mantle_shaft_high_landing,
                    &ap.ramp22_sample_xy, &ap.ramp28_sample_xy, &ap.tap_strafe_90_pillar, &ap.tap_strafe_180_divider,
                    &ap.wall_bounce_panel_center, &ap.grapple_strip_curb_16m, &ap.grapple_strip_curb_20m,
                    &ap.grapple_strip_hurdle_top, &ap.corner_slingshot_anchor, &ap.corner_slingshot_gate,
                    &ap.range_wall_face, &ap.course_stage3_ledge_lip, &ap.course_stage3_landing, &ap.course_grapple_curb,
                    &ap.course_grapple_pillar, &ap.course_wall_bounce_panel, &ap.course_chasm_beam,
                    &ap.course_stage7_ledge_lip}) move_point(*p);
}

GymMap GymMap::build() {
    GymMap gym{};
    MeshData& m = gym.static_mesh;

    // -----------------------------------------------------------------------
    // Main floor ends at X=40, clear of the armoured targets and their blast radius.
    const Vec3 floor_col{0.46f, 0.49f, 0.53f};
    m.add_box({-25.0f, -5.0f, -0.5f}, {65.0f, 105.0f, 0.5f}, floor_col, 1.0f);

    // Subtle perimeter low curb walls so player/drone have clear arena boundaries
    // North perimeter splits cleanly around X in [-60, -36] to open a 24m portal into the FPV Yard.
    const Vec3 wall_col{0.34f, 0.37f, 0.42f};
    m.add_box({-75.0f,  100.0f, 4.0f}, { 15.0f, 0.5f, 4.0f}, wall_col, 0.5f);
    m.add_box({ 37.0f,  100.0f, 4.0f}, { 73.0f, 0.5f, 4.0f}, wall_col, 0.5f);
    m.add_box({-48.0f,  100.0f, 7.6f}, { 12.5f, 0.5f, 0.4f}, {0.14f, 0.84f, 0.94f}, 0.0f);
    m.add_box({-25.0f, -110.0f, 4.0f}, { 65.0f, 0.5f, 4.0f}, wall_col, 0.5f);
    m.add_box({-90.0f,   -5.0f, 4.0f}, {  0.5f, 105.0f, 4.0f}, wall_col, 0.5f);
    m.add_box({40.0f,  88.0f, 4.0f}, {0.5f, 12.0f, 4.0f}, wall_col, 0.5f);

    // Hub Spawn Plaza landmark pad at (0, -6, 0)
    m.add_box({0.0f, -6.0f, 0.02f}, {4.5f, 4.5f, 0.02f}, {0.26f, 0.58f, 0.78f}, 1.0f);

    // Color-coded floor signposts leading to the wings
    m.add_box({-10.0f, -6.0f, 0.015f}, {3.0f, 1.5f, 0.015f}, {0.92f, 0.56f, 0.16f}, 1.0f); // Movement Wing (-X)
    m.add_box({  0.0f,  6.0f, 0.015f}, {2.0f, 3.5f, 0.015f}, {0.82f, 0.25f, 0.25f}, 1.0f); // Aiming Range (+Y)
    m.add_box({ 14.0f, -6.0f, 0.015f}, {3.5f, 1.5f, 0.015f}, {0.14f, 0.84f, 0.94f}, 1.0f); // Apex Playground (+X)
    m.add_box({  0.0f, -14.5f, 0.015f}, {2.5f, 2.5f, 0.015f}, {0.52f, 0.34f, 0.92f}, 1.0f); // Advanced Trainer (-Y)

    // -----------------------------------------------------------------------
    // 2. Movement Wing (X: -66 .. -14, Y: -32 .. +44)
    // -----------------------------------------------------------------------
    // 2a. Flat Strafe Runway with high-contrast 1m grid strip (X=-18, Y=-24..+32)
    m.add_box({-18.0f, 4.0f, 0.015f}, {4.0f, 28.0f, 0.015f}, {0.72f, 0.75f, 0.78f}, 1.0f);

    // 2b. Surf Ramps: 20 deg, 25 deg, 30 deg, and 35 deg (side by side along X, facing -Y)
    //     Players can walk/jump up the back stairs or launch from the top deck to downhill surf!
    const float ramp_angles_deg[4] = {20.0f, 25.0f, 30.0f, 35.0f};
    const Vec3  ramp_colors[4] = {
        {0.25f, 0.68f, 0.85f},
        {0.25f, 0.78f, 0.62f},
        {0.92f, 0.64f, 0.20f},
        {0.90f, 0.34f, 0.26f},
    };
    const float ramp_run = 11.0f;
    const float ramp_y0  = 8.0f;
    for (int i = 0; i < 4; ++i) {
        const float rx = -24.0f - i * 6.5f;
        const float h  = ramp_run * std::tan(ramp_angles_deg[i] * kDegToRad);
        m.add_ramp({rx, ramp_y0, 0.0f}, 5.4f, ramp_run, h, ramp_colors[i], 1.0f);
        // Flat top launch deck behind each ramp
        m.add_box({rx, ramp_y0 + ramp_run + 2.5f, h * 0.5f}, {2.7f, 2.5f, h * 0.5f}, ramp_colors[i] * 0.85f, 1.0f);
    }
    // Note: 30 deg ramp is at index 2 -> rx = -24 - 13 = -37.0f, Y in [8, 19].
    gym.ramp30_sample_xy = {-37.0f, 13.5f, 0.0f};

    // Access ramp beside the 20-deg ramp: rises from flat floor (Y=13.6) up to the connecting walkway (Y=23.6, Z=4.0m)
    m.add_ramp({-17.0f, ramp_y0 + 5.6f, 0.0f}, 3.5f, 10.0f, 4.0f, {0.55f, 0.60f, 0.66f}, 1.0f);
    // Connecting walkway at top behind all 4 ramps + access ramp landing (Y=23.6..26.0, Z=4.0m)
    m.add_box({-32.875f, ramp_y0 + ramp_run + 5.8f, 3.875f}, {17.625f, 1.2f, 0.125f}, {0.52f, 0.56f, 0.62f}, 1.0f);

    // 2c. Parallel Wall-Bounce Corridor (X = -50 +/- 3.0m, Y = -4 .. +22, height 5.5m)
    const Vec3 wb_wall_col{0.28f, 0.52f, 0.82f};
    m.add_box({-53.25f, 9.0f, 2.75f}, {0.25f, 13.0f, 2.75f}, wb_wall_col, 1.0f);
    m.add_box({-46.75f, 9.0f, 2.75f}, {0.25f, 13.0f, 2.75f}, wb_wall_col, 1.0f);
    gym.wall_lane_center = {-50.0f, 9.0f, 1.5f};

    // 2d. Bhop Stepped Platforms (X = -28 .. -36, Y = -22 .. +2)
    for (int i = 0; i < 6; ++i) {
        const float py = -22.0f + i * 4.2f;
        const float pz = 0.25f + i * 0.22f;
        m.add_box({-31.0f, py, pz * 0.5f}, {1.6f, 1.2f, pz * 0.5f}, {0.40f, 0.72f, 0.52f}, 1.0f);
    }

    // 2e. Low Crouch-Slide Tunnel (clearance = 1.35m: nobody can pass standing, every player height slides through crouched)
    const Vec3 tunnel_col{0.78f, 0.42f, 0.18f};
    const float tun_x = -41.0f;
    const float tun_y = -14.0f;
    m.add_box({tun_x - 2.2f, tun_y, 1.2f}, {0.3f, 5.5f, 1.2f}, tunnel_col, 1.0f);
    m.add_box({tun_x + 2.2f, tun_y, 1.2f}, {0.3f, 5.5f, 1.2f}, tunnel_col, 1.0f);
    // Overhead beam bottom at Z = 1.35m (center Z = 1.85m, half_z = 0.50m)
    m.add_box({tun_x, tun_y, 1.85f}, {2.5f, 5.5f, 0.50f}, tunnel_col * 1.1f, 1.0f);

    // 2f. Dash-Jump Gap Platforms (X = -58, elevated 2.0m with increasing gaps: 5m, 7m, 9m)
    const Vec3 dash_col{0.66f, 0.34f, 0.80f};
    m.add_ramp({-58.0f, -28.0f, 0.0f}, 4.0f, 6.0f, 2.0f, dash_col * 0.85f, 1.0f);
    m.add_box({-58.0f, -20.0f, 1.0f}, {2.2f, 2.5f, 1.0f}, dash_col, 1.0f);
    m.add_box({-58.0f, -10.5f, 1.0f}, {2.2f, 2.0f, 1.0f}, dash_col, 1.0f);
    m.add_box({-58.0f,   0.5f, 1.0f}, {2.2f, 2.0f, 1.0f}, dash_col, 1.0f);
    m.add_box({-58.0f,  13.5f, 1.0f}, {2.5f, 2.5f, 1.0f}, dash_col * 1.1f, 1.0f);

    // -----------------------------------------------------------------------
    // 3. Aiming Range (X: -14 .. +14, Y: +12 .. +76)
    // -----------------------------------------------------------------------
    // Side lane dividers & range backstop
    m.add_box({-14.0f, 44.0f, 2.5f}, {0.35f, 32.0f, 2.5f}, {0.38f, 0.40f, 0.45f}, 1.0f);
    // The right one starts later: the gap is the line of fire to the armoured targets (armour_target.cpp)
    m.add_box({ 14.0f, 0.5f * (kRangeRightWallY + 76.0f), 2.5f}, {0.35f, 0.5f * (76.0f - kRangeRightWallY), 2.5f}, {0.38f, 0.40f, 0.45f}, 1.0f);
    m.add_box({  0.0f, 76.0f, 4.0f}, {14.35f, 0.5f, 4.0f}, {0.30f, 0.32f, 0.36f}, 1.0f);

    // Shooting booth low counter at Y = 16.5 (player stands at Y = 14 facing +Y)
    m.add_box({0.0f, 16.5f, 0.45f}, {8.0f, 0.35f, 0.45f}, {0.50f, 0.44f, 0.38f}, 0.5f);

    // Distance stripe markers at 10m (Y=24), 25m (Y=39), 50m (Y=64) from firing line Y=14
    m.add_box({0.0f, 24.0f, 0.015f}, {13.0f, 0.25f, 0.015f}, {0.88f, 0.82f, 0.22f}, 0.0f);
    m.add_box({0.0f, 39.0f, 0.015f}, {13.0f, 0.25f, 0.015f}, {0.92f, 0.54f, 0.18f}, 0.0f);
    m.add_box({0.0f, 64.0f, 0.015f}, {13.0f, 0.25f, 0.015f}, {0.88f, 0.22f, 0.22f}, 0.0f);

    // Static & Moving Range Targets (tested dynamically by hitscan raycast + rendered)
    auto add_target = [&](int id, const char* label, Vec3 pos, Vec3 half_ext, Vec3 col,
                          bool moving = false, Vec3 axis = {1, 0, 0}, float amp = 0.0f, float spd = 0.0f, float ph = 0.0f) {
        RangeTarget t{};
        t.id = id;
        t.label = label;
        t.base_pos = pos;
        t.current_pos = pos;
        t.half_extents = half_ext;
        t.color = col;
        t.moving = moving;
        t.move_axis = axis;
        t.move_amplitude = amp;
        t.move_speed = spd;
        t.move_phase = ph;
        gym.targets.push_back(t);
    };

    // The 10 / 25 / 50 m rows (Y = 24 / 39 / 64) are the strafe dummies' lanes: no static boxes sit in
    // them any more, so dummies strafe freely. The old static plates were replaced by clay discs
    // (range_discs.h) thrown from launchers high above the dummy plane: near set on the side walls + an
    // free-floating centre launcher, far set (left / centre / right) on the backstop.
    {
        const Vec3 housing{0.22f, 0.30f, 0.26f};
        const Vec3 stripe{0.98f, 0.55f, 0.14f};
        for (int side = 0; side < 2; ++side) {
            const float sx = side == 0 ? -1.0f : 1.0f;
            // Near pair: launcher housing bolted to inner face of side wall (X = +-13.65), mouth facing across
            m.add_box({sx * 13.38f, kDiscLauncherY, kDiscLauncherZ - 0.05f}, {0.27f, 0.55f, 0.32f}, housing, 1.0f);
            m.add_box({sx * 13.10f, kDiscLauncherY, kDiscLauncherZ + 0.30f}, {0.06f, 0.56f, 0.03f}, stripe, 0.0f);
            // Support strut down to a wall plate (well above dummy height)
            m.add_box({sx * 13.50f, kDiscLauncherY, kDiscLauncherZ - 0.72f}, {0.12f, 0.12f, 0.36f}, housing * 0.85f, 0.0f);
            // Mid pair: opposing side-wall housings between the 25 m and 50 m dummy rows
            m.add_box({sx * 13.38f, kDiscMidLauncherY, kDiscMidLauncherZ - 0.05f}, {0.27f, 0.55f, 0.32f}, housing, 1.0f);
            m.add_box({sx * 13.10f, kDiscMidLauncherY, kDiscMidLauncherZ + 0.30f}, {0.06f, 0.56f, 0.03f}, stripe, 0.0f);
            m.add_box({sx * 13.50f, kDiscMidLauncherY, kDiscMidLauncherZ - 0.72f}, {0.12f, 0.12f, 0.36f}, housing * 0.85f, 0.0f);
            // Far pair: housings on the backstop (inner face Y = 75.5) behind the 50 m row, high up
            m.add_box({sx * kDiscFarLauncherX, 75.12f, kDiscFarLauncherZ - 0.05f}, {0.55f, 0.37f, 0.32f}, housing, 1.0f);
            m.add_box({sx * kDiscFarLauncherX, 74.82f, kDiscFarLauncherZ + 0.30f}, {0.56f, 0.06f, 0.03f}, stripe, 0.0f);
        }
        // Near centre: no static geometry; it roams along a left-right line and is drawn only for its short
        // telegraph before each throw (DiscThrower::append_render)
        // Far centre: on the backstop centre line, a little higher than the far side launchers
        m.add_box({0.0f, 75.12f, kDiscFarCentreZ - 0.05f}, {0.55f, 0.37f, 0.32f}, housing, 1.0f);
        m.add_box({0.0f, 74.82f, kDiscFarCentreZ + 0.30f}, {0.56f, 0.06f, 0.03f}, stripe, 0.0f);
    }

    // Moving / Strafing targets (near, mid, far)
    add_target(9,  "Strafe Near (17m)", {0.0f, 31.0f, 1.6f}, {0.48f, 0.14f, 0.85f}, {0.18f, 0.86f, 0.78f},
               true, {1.0f, 0.0f, 0.0f}, 5.5f, 1.4f, 0.0f);
    add_target(10, "Strafe Mid (35m)",  {0.0f, 49.0f, 2.0f}, {0.58f, 0.16f, 0.95f}, {0.22f, 0.78f, 0.95f},
               true, {1.0f, 0.0f, 0.0f}, 7.5f, 1.9f, 1.7f);
    add_target(11, "Aerial Bob (45m)",  {0.0f, 58.0f, 3.8f}, {0.65f, 0.18f, 0.65f}, {0.40f, 0.92f, 0.36f},
               true, {0.8f, 0.0f, 0.45f}, 6.0f, 1.2f, 0.8f);

    // -----------------------------------------------------------------------
    // 4. FPV Yard uses the existing north floor and perimeter, reached via X=-48.
    // -----------------------------------------------------------------------
    const Vec3 yard_wall{0.20f, 0.23f, 0.29f};
    m.add_box({-10.0f, 175.0f, -0.5f}, {120.0f, 75.0f, 0.5f}, {0.24f, 0.27f, 0.33f}, 1.0f);
    m.add_box({-10.0f, 250.0f, 4.0f}, {120.5f, 0.5f, 4.0f}, yard_wall, 0.5f);
    for (float x : {-130.0f, 110.0f})
        m.add_box({x, 175.0f, 4.0f}, {0.5f, 75.0f, 4.0f}, yard_wall, 0.5f);
    m.add_box({-110.0f, 100.0f, 4.0f}, {20.0f, 0.5f, 4.0f}, wall_col, 0.5f);

    const size_t fpv_first = m.vertices.size(); // Below in yard-local coordinates
    // Drone Launch Pad at (38, -6, 0)
    m.add_box({38.0f, -6.0f, 0.06f}, {1.6f, 1.6f, 0.06f}, {0.95f, 0.82f, 0.16f}, 0.5f);

    // 5 Brightly Colored Slalom Gates forming an open racing loop
    add_gate(m, {50.0f,  6.0f, 0.0f}, 3.6f, 3.2f,  0.35f, {1.00f, 0.36f, 0.10f});
    add_gate(m, {68.0f, 18.0f, 0.0f}, 3.8f, 3.4f,  0.85f, {0.14f, 0.84f, 0.46f});
    add_gate(m, {86.0f,  4.0f, 0.0f}, 4.0f, 3.6f,  1.55f, {0.16f, 0.62f, 0.96f});
    add_gate(m, {76.0f, -18.0f, 0.0f}, 3.8f, 3.2f, 2.35f, {0.96f, 0.22f, 0.58f});
    add_gate(m, {54.0f, -24.0f, 0.0f}, 3.6f, 3.2f, 2.90f, {0.98f, 0.76f, 0.14f});

    // Twin Fly-Through Arches (elevated power-loop / split-S practice)
    add_gate(m, {58.0f, 32.0f, 0.0f}, 5.5f, 5.2f, 0.0f, {0.92f, 0.42f, 0.16f});
    add_gate(m, {74.0f, 32.0f, 0.0f}, 5.5f, 5.2f, 0.0f, {0.22f, 0.82f, 0.86f});

    // 18m Tall Dive Tower at (94, 24, 0) with 4 corner pillars + top hoop platform + mid window beams
    const Vec3 tower_col{0.58f, 0.62f, 0.68f};
    const Vec3 accent_col{0.96f, 0.46f, 0.12f};
    const float tx = 94.0f, ty = 24.0f, tw = 4.2f, th = 18.0f;
    m.add_box({tx - tw, ty - tw, th * 0.5f}, {0.45f, 0.45f, th * 0.5f}, tower_col, 1.0f);
    m.add_box({tx + tw, ty - tw, th * 0.5f}, {0.45f, 0.45f, th * 0.5f}, tower_col, 1.0f);
    m.add_box({tx - tw, ty + tw, th * 0.5f}, {0.45f, 0.45f, th * 0.5f}, tower_col, 1.0f);
    m.add_box({tx + tw, ty + tw, th * 0.5f}, {0.45f, 0.45f, th * 0.5f}, tower_col, 1.0f);

    // Mid-level ring beams (at Z=9m) & top ring beams (at Z=18m) leaving the center shaft open to dive through!
    for (float bz : {9.0f, 18.0f}) {
        m.add_box({tx, ty - tw, bz}, {tw + 0.45f, 0.45f, 0.45f}, accent_col, 0.5f);
        m.add_box({tx, ty + tw, bz}, {tw + 0.45f, 0.45f, 0.45f}, accent_col, 0.5f);
        m.add_box({tx - tw, ty, bz}, {0.45f, tw - 0.45f, 0.45f}, accent_col, 0.5f);
        m.add_box({tx + tw, ty, bz}, {0.45f, tw - 0.45f, 0.45f}, accent_col, 0.5f);
    }

    // Elevated Slalom Bridge / Low Canopy for proximity flying
    m.add_box({42.0f, 24.0f, 4.6f}, {5.0f, 3.0f, 0.35f}, {0.48f, 0.52f, 0.58f}, 1.0f);
    m.add_box({37.5f, 21.5f, 2.3f}, {0.4f, 0.4f, 2.3f}, {0.45f, 0.48f, 0.52f}, 0.5f);
    m.add_box({46.5f, 21.5f, 2.3f}, {0.4f, 0.4f, 2.3f}, {0.45f, 0.48f, 0.52f}, 0.5f);
    m.add_box({37.5f, 26.5f, 2.3f}, {0.4f, 0.4f, 2.3f}, {0.45f, 0.48f, 0.52f}, 0.5f);
    m.add_box({46.5f, 26.5f, 2.3f}, {0.4f, 0.4f, 2.3f}, {0.45f, 0.48f, 0.52f}, 0.5f);
    place_wing(m, fpv_first, kFpvOffset);

    // -----------------------------------------------------------------------
    // 5. Advanced Aim Trainer Wing (X: -20 .. +20, Y: -56 .. -18)
    //    Separate from the classic Aiming Range (+Y). Clean high-contrast studio
    //    backdrop, wide strafe deck for movement-aiming scenarios, and calibration lines.
    // -----------------------------------------------------------------------
    {
        const Vec3 studio_wall{0.20f, 0.23f, 0.29f};
        const Vec3 studio_back{0.15f, 0.18f, 0.24f};
        const Vec3 studio_floor{0.28f, 0.31f, 0.37f};
        const Vec3 accent_cyan{0.18f, 0.80f, 0.94f};
        const Vec3 accent_violet{0.58f, 0.36f, 0.96f};

        // Elevated studio floor mat (subtle 2cm mat with clean 1m grid)
        m.add_box({0.0f, -37.0f, 0.01f}, {19.5f, 19.0f, 0.01f}, studio_floor, 1.0f);
        // Side acoustic walls & tall studio backstop wall (8.5m high for vertical flick scenarios)
        m.add_box({-20.0f, -37.0f, 4.25f}, {0.40f, 19.5f, 4.25f}, studio_wall, 0.5f);
        m.add_box({ 20.0f, -37.0f, 4.25f}, {0.40f, 19.5f, 4.25f}, studio_wall, 0.5f);
        m.add_box({  0.0f, -56.5f, 4.50f}, {20.4f,  0.5f, 4.50f}, studio_back, 0.5f);
        // Entrance archway pillars at Y = -18 (wide 16m opening from Hub)
        m.add_box({-14.0f, -18.0f, 3.0f}, {6.0f, 0.40f, 3.0f}, studio_wall, 0.5f);
        m.add_box({ 14.0f, -18.0f, 3.0f}, {6.0f, 0.40f, 3.0f}, studio_wall, 0.5f);
        m.add_box({  0.0f, -18.0f, 5.6f}, {8.4f, 0.45f, 0.45f}, accent_violet, 0.0f);
        // Subtle horizontal accent strips on backstop & side walls for spatial horizon reference
        m.add_box({  0.0f, -55.9f, 1.62f}, {19.2f, 0.06f, 0.05f}, accent_cyan, 0.0f);
        m.add_box({  0.0f, -55.9f, 5.20f}, {19.2f, 0.06f, 0.05f}, accent_violet, 0.0f);
        m.add_box({-19.5f, -37.0f, 1.62f}, {0.06f, 18.5f, 0.05f}, accent_cyan * 0.8f, 0.0f);
        m.add_box({ 19.5f, -37.0f, 1.62f}, {0.06f, 18.5f, 0.05f}, accent_cyan * 0.8f, 0.0f);
        // Strafe deck firing-zone boundary stripe at Y = -25 (open deck Y = -19..-25 for movement aiming)
        m.add_box({0.0f, -25.0f, 0.02f}, {14.0f, 0.14f, 0.015f}, accent_cyan, 0.0f);
        // Distance calibration stripes at 12m (Y=-34) and 24m (Y=-46) from firing line Y=-22
        m.add_box({0.0f, -34.0f, 0.02f}, {16.0f, 0.12f, 0.015f}, accent_violet, 0.0f);
        m.add_box({0.0f, -46.0f, 0.02f}, {16.0f, 0.12f, 0.015f}, {0.92f, 0.46f, 0.24f}, 0.0f);
    }

    // -----------------------------------------------------------------------
    // 6. Symmetric 1v1 Duel Arena (X: -22 .. +22, Y: -104 .. -60, Center Y = -82)
    //    Perfect North/South and East/West mirror symmetry: cover pillars, peek boxes,
    //    waist-high center barrier, and twin elevated side decks with dual ramps.
    //    All static boxes/ramps compile directly into Jolt MeshShape for physics & LOS.
    // -----------------------------------------------------------------------
    {
        const float cy = -82.0f;
        const Vec3 arena_floor{0.25f, 0.28f, 0.34f};
        const Vec3 arena_wall{0.22f, 0.25f, 0.31f};
        const Vec3 pillar_col{0.36f, 0.41f, 0.49f};
        const Vec3 crate_col{0.44f, 0.47f, 0.54f};
        const Vec3 deck_col{0.31f, 0.36f, 0.44f};
        const Vec3 ramp_col{0.38f, 0.46f, 0.56f};
        const Vec3 north_accent{0.16f, 0.80f, 0.96f}; // Player / North side cyan
        const Vec3 south_accent{0.96f, 0.38f, 0.22f}; // Bot / South side crimson-orange
        const Vec3 mid_gold{0.94f, 0.78f, 0.24f};

        // Arena floor mat (X: -21.5..+21.5, Y: -103.5..-60.5) & center divider stripe
        m.add_box({0.0f, cy, 0.01f}, {21.5f, 21.5f, 0.01f}, arena_floor, 1.0f);
        m.add_box({0.0f, cy, 0.022f}, {21.2f, 0.14f, 0.012f}, mid_gold, 0.0f);

        // 4 Perimeter enclosure walls (7.4 m high, above the highest Apex climb)
        m.add_box({-22.0f, cy,     3.7f}, { 0.45f, 22.45f, 3.7f}, arena_wall, 0.5f);
        m.add_box({ 22.0f, cy,     3.7f}, { 0.45f, 22.45f, 3.7f}, arena_wall, 0.5f);
        m.add_box({  0.0f, -60.0f, 3.7f}, {22.45f,  0.45f, 3.7f}, arena_wall, 0.5f);
        m.add_box({  0.0f, -104.0f,3.7f}, {22.45f,  0.45f, 3.7f}, arena_wall, 0.5f);

        // Side orientation trim strips (North cyan, South crimson-orange)
        m.add_box({  0.0f,  -60.52f, 2.8f}, {21.2f, 0.06f, 0.10f}, north_accent, 0.0f);
        m.add_box({  0.0f, -103.48f, 2.8f}, {21.2f, 0.06f, 0.10f}, south_accent, 0.0f);
        m.add_box({-21.48f, -71.0f,  2.8f}, { 0.06f, 10.2f, 0.08f}, north_accent * 0.85f, 0.0f);
        m.add_box({ 21.48f, -71.0f,  2.8f}, { 0.06f, 10.2f, 0.08f}, north_accent * 0.85f, 0.0f);
        m.add_box({-21.48f, -93.0f,  2.8f}, { 0.06f, 10.2f, 0.08f}, south_accent * 0.85f, 0.0f);
        m.add_box({ 21.48f, -93.0f,  2.8f}, { 0.06f, 10.2f, 0.08f}, south_accent * 0.85f, 0.0f);

        // Symmetric Spawn Pads: North Player (0, -64.5), South Bot (0, -99.5)
        m.add_box({0.0f, -64.5f, 0.022f}, {2.4f, 1.8f, 0.014f}, north_accent * 0.72f, 1.0f);
        m.add_box({0.0f, -99.5f, 0.022f}, {2.4f, 1.8f, 0.014f}, south_accent * 0.72f, 1.0f);

        // Center low barrier (1.05 m high: standing eye 1.62m sees over it; crouch 0.94m breaks LOS)
        m.add_box({0.0f, cy, 0.525f}, {2.0f, 0.55f, 0.525f}, crate_col, 1.0f);
        m.add_box({0.0f, cy, 1.06f},  {2.04f, 0.58f, 0.03f}, mid_gold, 0.0f);

        // Mid-line tall full-cover pillars (3.5 m high, split center lane from side ramp lanes)
        for (float sx : {-6.5f, 6.5f}) {
            m.add_box({sx, cy, 1.75f}, {1.15f, 1.15f, 1.75f}, pillar_col, 1.0f);
            m.add_box({sx, cy, 3.54f}, {1.20f, 1.20f, 0.06f}, mid_gold * 0.9f, 0.0f);
        }

        // Symmetric North/South tall peek boxes (2.7 m high) flanking the center lane
        // Center lane X in [-2.85, +2.85] remains open for immediate long-lane sightlines,
        // while stepping behind X = +-3.8 provides clean full-cover peek geometry.
        for (float sy : {-73.0f, -91.0f}) {
            const Vec3 trim = (sy > cy) ? north_accent : south_accent;
            for (float sx : {-3.8f, 3.8f}) {
                m.add_box({sx, sy, 1.35f}, {0.95f, 0.65f, 1.35f}, pillar_col * 0.96f, 1.0f);
                m.add_box({sx, sy, 2.74f}, {0.98f, 0.68f, 0.04f}, trim * 0.85f, 0.0f);
            }
        }

        // Symmetric North/South outer crouch/flank cover crates (1.35 m high) near ramp approaches
        for (float sy : {-68.0f, -96.0f}) {
            const Vec3 trim = (sy > cy) ? north_accent : south_accent;
            for (float sx : {-9.5f, 9.5f}) {
                m.add_box({sx, sy, 0.675f}, {1.40f, 0.55f, 0.675f}, crate_col, 1.0f);
                m.add_box({sx, sy, 1.37f},  {1.43f, 0.58f, 0.03f},  trim * 0.80f, 0.0f);
            }
        }

        // Twin Symmetric Elevated Side Platforms (X = +-15.5, Y = -87..-77, Top Z = 2.0 m)
        // with dual walkable 18.4-deg ramps on both North and South ends + inner chest parapet
        for (float sx : {-15.5f, 15.5f}) {
            // Main deck block (X: sx +- 3.2, Y: -87 .. -77, Z: 0 .. 2.0)
            m.add_box({sx, cy, 1.0f}, {3.2f, 5.0f, 1.0f}, deck_col, 1.0f);
            // South ramp: Y = -93 -> -87, Z = 0 -> 2.0 (rises along +Y)
            m.add_ramp_oriented({sx, -93.0f, 0.0f}, 5.2f, 6.0f, 2.0f, 0.0f, ramp_col, 1.0f);
            // North ramp: Y = -71 -> -77, Z = 0 -> 2.0 (rises along -Y)
            m.add_ramp_oriented({sx, -71.0f, 0.0f}, 5.2f, 6.0f, 2.0f, kPi,  ramp_col, 1.0f);
            // Inner chest-high parapet (Z: 2.0 .. 3.05 m) centered along inner deck edge
            const float inner_x = (sx < 0.0f) ? (sx + 2.95f) : (sx - 2.95f);
            m.add_box({inner_x, cy, 2.525f}, {0.22f, 1.9f, 0.525f}, crate_col * 1.06f, 0.5f);
            m.add_box({inner_x, cy, 3.08f},  {0.25f, 1.93f, 0.03f}, mid_gold * 0.9f, 0.0f);
        }

        gym.duel_arena.center           = {0.0f, cy, 0.0f};
        gym.duel_arena.min_x            = -21.2f;
        gym.duel_arena.max_x            =  21.2f;
        gym.duel_arena.min_y            = -103.2f;
        gym.duel_arena.max_y            =  -60.8f;
        gym.duel_arena.player_spawn     = {0.0f, -64.5f, 0.05f};
        gym.duel_arena.player_spawn_yaw = kPi;
        gym.duel_arena.bot_spawn        = {0.0f, -99.5f, 0.05f};
        gym.duel_arena.bot_spawn_yaw    = 0.0f;
    }

    // -----------------------------------------------------------------------
    // 7. Apex Movement Playground (world X: 40..190, Y: -164..76)
    //    Build mesh and gameplay points together in course-local coordinates.
    //    6 interactive zones calibrated to C11 Apex physics:
    //      max_rise = 3.0m, superglide = 13 m/s + 4 m/s Z, grapple max_length = 21.6m
    // -----------------------------------------------------------------------
    {
        ApexPlaygroundLayout& ap = gym.apex_playground;
        const size_t first = m.vertices.size();

        // Aesthetic palette: dark slate procedural grid decks + crisp color-coded accents
        const Vec3 slate_deck{0.24f, 0.27f, 0.33f};
        const Vec3 slate_wall{0.20f, 0.23f, 0.29f};
        const Vec3 block_body{0.33f, 0.37f, 0.44f};
        const Vec3 dark_pillar{0.26f, 0.30f, 0.37f};
        const Vec3 cyan_grapple{0.14f, 0.84f, 0.94f};
        const Vec3 amber_ledge{0.96f, 0.56f, 0.16f};
        const Vec3 lime_pad{0.26f, 0.86f, 0.38f};
        const Vec3 coral_wall{0.94f, 0.32f, 0.36f};
        const Vec3 gold_mark{0.96f, 0.80f, 0.20f};
        const Vec3 ramp_blue{0.24f, 0.66f, 0.88f};
        const Vec3 ramp_teal{0.18f, 0.78f, 0.68f};

        // Helper: flat-top block with flush high-contrast cap (exact top Z = z0 + h, zero lip snag)
        auto add_capped_block = [&](float cx, float cy, float z0, float hx, float hy, float h,
                                    Vec3 body_col, Vec3 cap_col, float cap_t = 0.10f) {
            const float ct = std::min(cap_t, h * 0.35f);
            const float bh = h - ct;
            if (bh > 1e-4f) {
                m.add_box({cx, cy, z0 + bh * 0.5f}, {hx, hy, bh * 0.5f}, body_col, 1.0f);
            }
            m.add_box({cx, cy, z0 + bh + ct * 0.5f}, {hx, hy, ct * 0.5f}, cap_col, 1.0f);
        };

        m.add_box({-10.0f, 175.0f, -0.5f}, {120.0f, 75.0f, 0.5f}, slate_deck, 1.0f);
        // Local south becomes world west. The 24 m opening is centred on the plaza and entry strip.
        for (float x : {-130.0f, 110.0f})
            m.add_box({x, 175.0f, 4.0f}, {0.5f, 75.0f, 4.0f}, slate_wall, 0.5f);
        m.add_box({-10.0f, 250.0f, 4.0f}, {119.5f, 0.5f, 4.0f}, slate_wall, 0.5f);
        m.add_box({-94.75f, 100.0f, 4.0f}, {34.75f, 0.5f, 4.0f}, slate_wall, 0.5f);
        m.add_box({36.75f, 100.0f, 4.0f}, {72.75f, 0.5f, 4.0f}, slate_wall, 0.5f);
        m.add_box({-48.0f, 100.0f, 7.6f}, {12.0f, 0.5f, 0.4f}, cyan_grapple);

        // Central Spawn Plaza at (-48, 110, 0) & color-coded floor guide strips to every zone
        m.add_box({-48.0f, 110.0f, 0.012f}, {4.5f, 4.0f, 0.012f}, lime_pad * 0.72f, 1.0f);
        m.add_box({-48.0f,  98.0f, 0.012f}, {2.0f, 8.0f, 0.012f}, cyan_grapple * 0.65f, 1.0f); // Portal entry strip
        m.add_box({-39.0f, 114.0f, 0.010f}, {5.0f, 0.9f, 0.010f}, amber_ledge * 0.85f, 0.0f);  // -> Zone 1/2 East
        m.add_box({-64.0f, 110.0f, 0.010f}, {11.0f, 0.9f, 0.010f}, cyan_grapple * 0.85f, 0.0f);// -> Zone 4 West
        m.add_box({-48.0f, 140.0f, 0.010f}, {0.9f, 26.0f, 0.010f}, coral_wall * 0.80f, 0.0f);  // -> Zone 4b/4c North

        ap.main_spawn = {"Apex Playground", {-48.0f, 110.0f, 0.05f}, 0.0f, -0.02f};

        // -------------------------------------------------------------------
        // Zone 1 — Wall Climb & Mantle Gallery (X: -32 .. -10, Y: 115 .. 136)
        //   Blocks of 1.0, 1.6, 2.2, 2.8 and 3.6m; the original port values stop at 3.0m
        //   West of them: 5.2m (Apex Legends reaches it with a jump first) and 7.5m (climb, then fall off)
        // -------------------------------------------------------------------
        ap.zone1_climb_spawn = {"Zone 1: Wall Climb & Mantle", {-21.0f, 116.0f, 0.05f}, 0.0f, -0.02f};
        m.add_box({-21.0f, 116.0f, 0.010f}, {9.5f, 1.8f, 0.010f}, amber_ledge * 0.35f, 1.0f);

        const float climb_heights[5] = {1.0f, 1.6f, 2.2f, 2.8f, 3.6f};
        const float climb_y0 = 123.0f;
        const float climb_depth = 4.0f;
        const float climb_width = 3.5f;
        for (int i = 0; i < 5; ++i) {
            const float cx = -30.0f + static_cast<float>(i) * 4.5f;
            const float h  = climb_heights[i];
            const bool within_limit = (h <= 3.0f);
            const Vec3 cap_col = amber_ledge;
            add_capped_block(cx, climb_y0 + climb_depth * 0.5f, 0.0f,
                             climb_width * 0.5f, climb_depth * 0.5f, h,
                             block_body, cap_col, 0.12f);
            // Approach marker pad on floor in front of each block
            m.add_box({cx, climb_y0 - 2.2f, 0.010f}, {1.4f, 0.6f, 0.010f}, cap_col * 0.78f, 0.0f);

            ApexClimbWallSpec spec{};
            spec.height_m = h;
            spec.approach_pos = {cx, climb_y0 - 2.0f, 0.05f};
            spec.lip_center   = {cx, climb_y0, h};
            spec.top_center   = {cx, climb_y0 + climb_depth * 0.5f, h};
            spec.within_climb_limit = within_limit;
            ap.climb_walls.push_back(spec);
        }
        for (int i = 0; i < 2; ++i) {
            const float cx = -34.5f - static_cast<float>(i) * 4.5f;
            const float h  = i == 0 ? 5.2f : 7.5f;
            const Vec3 cap_col = i == 0 ? cyan_grapple : coral_wall;
            add_capped_block(cx, climb_y0 + climb_depth * 0.5f, 0.0f,
                             climb_width * 0.5f, climb_depth * 0.5f, h, block_body, cap_col, 0.12f);
            m.add_box({cx, climb_y0 - 2.2f, 0.010f}, {1.4f, 0.6f, 0.010f}, cap_col * 0.78f, 0.0f);

            ApexClimbWallSpec spec{};
            spec.height_m     = h;
            spec.approach_pos = {cx, climb_y0 - 2.0f, 0.05f};
            spec.lip_center   = {cx, climb_y0, h};
            spec.top_center   = {cx, climb_y0 + climb_depth * 0.5f, h};
            ap.tall_climb_walls.push_back(spec);
        }
        // Return ramp behind the 2.8m block (Y=127..135, slopes down to Z=0 along +Y)
        m.add_ramp_oriented({-16.5f, 135.0f, 0.0f}, 3.5f, 8.0f, 2.8f, kPi, slate_deck * 1.45f, 1.0f);

        // -------------------------------------------------------------------
        // Zone 2 — Superglide, Ledge Boost & Mantle Jump Terrace (X: -4 .. +32, Y: 103 .. 150)
        //   Elevated launch terrace (Z=4.4m) with 1.4m, 2.0m, 2.6m climb blocks facing
        //   7.5m, 10.5m, and 13.5m gaps + dedicated Mantle Jump Shaft (2.2m ledge under 5.2m balcony)
        // -------------------------------------------------------------------
        const float terrace_z = 4.4f;
        ap.zone2_superglide_spawn = {"Zone 2: Superglide Terrace", {10.0f, 114.0f, terrace_z + 0.05f}, 0.0f, -0.02f};
        // Main elevated launch terrace (X: 0..20, Y: 111..124, top Z=4.4m)
        m.add_box({10.0f, 117.5f, terrace_z * 0.5f}, {10.0f, 6.5f, terrace_z * 0.5f}, block_body * 0.92f, 1.0f);
        // Walkable west access ramp (X: -4..0, Y: 103..117 -> Z=0..4.4m) + flush top landing (Y: 117..121)
        m.add_ramp_oriented({-2.0f, 103.0f, 0.0f}, 4.0f, 14.0f, terrace_z, 0.0f, ramp_blue * 0.85f, 1.0f);
        m.add_box({-2.0f, 119.0f, terrace_z * 0.5f}, {2.0f, 2.0f, terrace_z * 0.5f}, block_body * 0.92f, 1.0f);

        struct SgDef { float cx; float climb_h; float gap; float land_z; float land_depth; };
        const SgDef sg_defs[3] = {
            { 3.2f, 1.4f,  7.5f, 2.6f,  8.0f}, // Ledge-boost (10 m/s) & superglide (dZ=3.2m)
            {10.0f, 2.0f, 10.5f, 2.6f,  9.0f}, // Superglide standard (dZ=3.8m)
            {16.8f, 2.6f, 13.5f, 0.2f, 10.0f}, // Max superglide (dZ=6.8m)
        };
        const float sg_block_y0 = 123.1f;
        const float sg_block_y1 = 124.0f;
        const float sg_block_w  = 4.4f;
        for (int i = 0; i < 3; ++i) {
            const SgDef& d = sg_defs[i];
            const float top_z = terrace_z + d.climb_h;
            add_capped_block(d.cx, (sg_block_y0 + sg_block_y1) * 0.5f, terrace_z,
                             sg_block_w * 0.5f, (sg_block_y1 - sg_block_y0) * 0.5f, d.climb_h,
                             block_body, amber_ledge, 0.12f);

            const float land_y0 = sg_block_y1 + d.gap;
            const float land_y1 = land_y0 + d.land_depth;
            add_capped_block(d.cx, (land_y0 + land_y1) * 0.5f, 0.0f,
                             (sg_block_w + 1.0f) * 0.5f, d.land_depth * 0.5f, d.land_z,
                             block_body * 0.95f, lime_pad, 0.10f);
            // Return ramp down to ground for elevated landing decks
            if (d.land_z > 1.0f) {
                const float ret_run = std::min(7.0f, d.land_z * 2.2f);
                m.add_ramp_oriented({d.cx, land_y1 + ret_run, 0.0f}, 3.6f, ret_run, d.land_z, kPi,
                                    slate_deck * 1.45f, 1.0f);
            }

            ApexSuperglideLaneSpec lane{};
            lane.climb_height_m = d.climb_h;
            lane.gap_m          = d.gap;
            lane.approach_pos   = {d.cx, sg_block_y0 - 3.0f, terrace_z + 0.05f};
            lane.lip_center     = {d.cx, sg_block_y0, top_z};
            lane.launch_edge    = {d.cx, sg_block_y1, top_z};
            lane.landing_front  = {d.cx, land_y0, d.land_z};
            lane.landing_center = {d.cx, (land_y0 + land_y1) * 0.5f, d.land_z};
            ap.superglide_lanes.push_back(lane);
        }

        // Mantle Jump Shaft / Overhang (X: 22..31, Y: 106..129)
        ap.zone2_mantle_jump_spawn = {"Zone 2: Mantle Jump Shaft", {26.5f, 120.0f, 0.05f}, 0.0f, 0.05f};
        // 2.2m climbable ledge facing -Y
        add_capped_block(26.5f, 126.0f, 0.0f, 3.5f, 2.0f, 2.2f, block_body, amber_ledge, 0.12f);
        // Side framing walls supporting overhead balcony
        m.add_box({22.5f, 125.5f, 2.85f}, {0.5f, 3.5f, 2.85f}, dark_pillar, 1.0f);
        m.add_box({30.5f, 125.5f, 2.85f}, {0.5f, 3.5f, 2.85f}, dark_pillar, 1.0f);
        // Overhead balcony overhang (exact bottom at Z = 5.2m, top at Z = 5.7m)
        m.add_box({26.5f, 125.5f, 5.45f}, {4.5f, 3.5f, 0.25f}, block_body * 1.1f, 1.0f);
        m.add_box({26.5f, 122.05f, 5.45f}, {4.5f, 0.10f, 0.26f}, cyan_grapple, 0.0f);
        // High landing platform across shaft (south side, Z = 3.4m) + south return ramp
        add_capped_block(26.5f, 115.5f, 0.0f, 3.5f, 2.5f, 3.4f, block_body, lime_pad, 0.12f);
        m.add_ramp_oriented({26.5f, 106.0f, 0.0f}, 4.5f, 7.0f, 3.4f, 0.0f, slate_deck * 1.45f, 1.0f);
        ap.mantle_shaft_ledge_lip       = {26.5f, 124.0f, 2.2f};
        ap.mantle_shaft_overhang_bottom = {26.5f, 124.0f, 5.2f};
        ap.mantle_shaft_high_landing    = {26.5f, 115.5f, 3.4f};

        // -------------------------------------------------------------------
        // Zone 3 — Slide-Jump, Bhop & Tap-Strafe Corner Arena (X: -4 .. +35, Y: 154 .. 210)
        //   22-deg and 28-deg downhill slide-jump ramps (14m run), stepped bhop pads (4.5m spacing),
        //   90-deg and 180-deg tap-strafe corner gates/pillars, and 6m tall parallel wall-bounce panel
        // -------------------------------------------------------------------
        const float z3_run = 14.0f;
        const float z3_h22 = z3_run * std::tan(22.0f * kDegToRad); // ~5.656m
        const float z3_h28 = z3_run * std::tan(28.0f * kDegToRad); // ~7.444m
        ap.zone3_slide_strafe_spawn = {"Zone 3: Slide & Tap-Strafe", {4.0f, 156.5f, z3_h22 + 0.05f}, 0.0f, -0.08f};

        // Downhill ramps sloping down toward +Y (base at Y=174, top at Y=160)
        m.add_ramp_oriented({ 4.0f, 174.0f, 0.0f}, 6.0f, z3_run, z3_h22, kPi, ramp_blue, 1.0f);
        m.add_ramp_oriented({12.0f, 174.0f, 0.0f}, 6.0f, z3_run, z3_h28, kPi, ramp_teal, 1.0f);
        // Flat top launch decks behind each ramp (Y: 154..160)
        m.add_box({ 4.0f, 157.0f, z3_h22 * 0.5f}, {3.0f, 3.0f, z3_h22 * 0.5f}, ramp_blue * 0.80f, 1.0f);
        m.add_box({12.0f, 157.0f, z3_h28 * 0.5f}, {3.0f, 3.0f, z3_h28 * 0.5f}, ramp_teal * 0.80f, 1.0f);
        // Walkable west access ramp up to 22-deg deck + connecting ramp from 22-deg to 28-deg deck
        m.add_ramp_oriented({-1.5f, 174.0f, 0.0f}, 3.6f, 16.0f, z3_h22, kPi, slate_deck * 1.45f, 1.0f);
        m.add_box({-1.5f, 156.0f, z3_h22 * 0.5f}, {1.8f, 2.0f, z3_h22 * 0.5f}, slate_deck * 1.45f, 1.0f);
        m.add_ramp_oriented({ 7.0f, 157.0f, z3_h22}, 5.0f, 2.0f, z3_h28 - z3_h22, -kPi * 0.5f, slate_deck * 1.55f, 1.0f);
        m.add_box({ 8.0f, 157.0f, z3_h22 * 0.5f}, {1.0f, 2.5f, z3_h22 * 0.5f}, block_body * 0.85f, 1.0f);

        ap.ramp22_sample_xy = { 4.0f, 167.0f, 0.0f};
        ap.ramp28_sample_xy = {12.0f, 167.0f, 0.0f};

        // Smooth high-contrast runway strip
        m.add_box({8.0f, 189.0f, 0.008f}, {8.0f, 15.0f, 0.008f}, {0.34f, 0.39f, 0.46f}, 1.0f);

        // Stepped Bhop Pads (4.5m spacing along X = 4.0)
        for (int i = 0; i < 5; ++i) {
            const float py = 178.5f + static_cast<float>(i) * 4.5f;
            const float pz = 0.20f + static_cast<float>(i) * 0.10f;
            add_capped_block(4.0f, py, 0.0f, 1.3f, 0.9f, pz, block_body, lime_pad, 0.06f);
            ap.bhop_pad_centers.push_back({4.0f, py, pz});
        }

        // 90-deg Tap-Strafe Corner Pillar & Exit Gate
        m.add_box({15.0f, 198.0f, 3.0f}, {0.8f, 0.8f, 3.0f}, dark_pillar, 1.0f);
        m.add_box({15.0f, 198.0f, 2.2f}, {0.86f, 0.86f, 0.22f}, amber_ledge, 0.0f);
        add_gate(m, {20.5f, 198.0f, 0.0f}, 5.2f, 4.4f, kPi * 0.5f, amber_ledge);
        ap.tap_strafe_90_pillar = {15.0f, 198.0f, 3.0f};

        // 180-deg Tap-Strafe Hairpin Divider & Arch Gate
        m.add_box({26.0f, 201.0f, 2.75f}, {0.5f, 2.5f, 2.75f}, dark_pillar, 1.0f);
        m.add_box({26.0f, 201.0f, 2.20f}, {0.56f, 2.54f, 0.22f}, coral_wall, 0.0f);
        add_gate(m, {26.0f, 205.5f, 0.0f}, 7.0f, 4.4f, 0.0f, coral_wall);
        ap.tap_strafe_180_divider = {26.0f, 201.0f, 2.75f};

        // Parallel 6m Tall Wall-Bounce Panel facing -X (inner face at X = 33.2)
        m.add_box({33.5f, 184.0f, 3.0f}, {0.3f, 12.0f, 3.0f}, dark_pillar, 1.0f);
        m.add_box({33.17f, 184.0f, 1.8f}, {0.04f, 11.8f, 0.22f}, coral_wall, 0.0f);
        m.add_box({33.17f, 184.0f, 3.4f}, {0.04f, 11.8f, 0.16f}, cyan_grapple, 0.0f);
        ap.wall_bounce_panel_center = {33.2f, 184.0f, 3.0f};

        // -------------------------------------------------------------------
        // Zone 4 — Pathfinder Grapple Jump & Slingshot Yard
        // -------------------------------------------------------------------
        // 4a. Flat Ground Grapple-Jump Strip (26m x 60m, X: -124..-98, Y: 106..166)
        ap.zone4a_grapple_jump_spawn = {"Zone 4a: Grapple-Jump Strip", {-111.0f, 108.0f, 0.05f}, 0.0f, -0.02f};
        m.add_box({-111.0f, 136.0f, 0.008f}, {13.0f, 30.0f, 0.008f}, {0.28f, 0.32f, 0.39f}, 1.0f);
        // Marked spawn pad (Y = 108 = 0m reference)
        m.add_box({-111.0f, 108.0f, 0.015f}, {2.5f, 1.6f, 0.015f}, lime_pad * 0.85f, 1.0f);
        // Highlighted ground anchor strips/curbs at 16m (Y=124) and 20m (Y=128)
        add_capped_block(-111.0f, 124.0f, 0.0f, 8.0f, 0.45f, 0.45f, dark_pillar, cyan_grapple, 0.12f);
        add_capped_block(-111.0f, 128.0f, 0.0f, 8.0f, 0.45f, 0.80f, dark_pillar, cyan_grapple, 0.14f);
        ap.grapple_strip_curb_16m = {-111.0f, 124.0f, 0.45f};
        ap.grapple_strip_curb_20m = {-111.0f, 128.0f, 0.80f};
        ap.grapple_anchor_markers.push_back(ap.grapple_strip_curb_16m);
        ap.grapple_anchor_markers.push_back(ap.grapple_strip_curb_20m);
        // 4.0m tall hurdle wall at 24m (Y=132) — impossible to jump/climb; cleared with timed grapple-jump!
        add_capped_block(-111.0f, 132.0f, 0.0f, 11.0f, 0.40f, 4.0f, block_body, coral_wall, 0.25f);
        ap.grapple_strip_hurdle_top = {-111.0f, 132.0f, 4.0f};
        // Floor distance markers at 25m (133), 35m (143), 45m (153), 55m (163)
        const float strip_marks[4] = {25.0f, 35.0f, 45.0f, 55.0f};
        const Vec3  strip_cols[4]  = {gold_mark, cyan_grapple, lime_pad, amber_ledge};
        for (int i = 0; i < 4; ++i) {
            const float my = 108.0f + strip_marks[i];
            m.add_box({-111.0f, my, 0.016f}, {11.0f, 0.24f, 0.016f}, strip_cols[i], 0.0f);
            // Side distance bollards
            m.add_box({-122.5f, my, 0.8f}, {0.25f, 0.25f, 0.8f}, strip_cols[i], 0.0f);
            m.add_box({ -99.5f, my, 0.8f}, {0.25f, 0.25f, 0.8f}, strip_cols[i], 0.0f);
        }

        // 4b. Pillar & 90-deg Corner Slingshot Alley (X: -124..-12, Y: 168..208)
        ap.zone4b_slingshot_spawn = {"Zone 4b: Pillar Slingshot Alley", {-118.0f, 190.0f, 0.05f}, -kPi * 0.5f, -0.02f};
        m.add_box({-118.0f, 190.0f, 0.015f}, {2.0f, 2.5f, 0.015f}, lime_pad * 0.85f, 1.0f);
        // 3 freestanding 1.2m x 1.2m x 12m anchor pillars spaced 18m apart (18m lateral clearance each side!)
        for (int i = 0; i < 3; ++i) {
            const float px = -100.0f + static_cast<float>(i) * 18.0f;
            m.add_box({px, 190.0f, 6.0f}, {0.6f, 0.6f, 6.0f}, dark_pillar, 1.0f);
            for (float rz : {4.0f, 7.5f, 11.0f}) {
                m.add_box({px, 190.0f, rz}, {0.66f, 0.66f, 0.20f}, cyan_grapple, 0.0f);
            }
            ap.slingshot_pillars.push_back({px, 190.0f, 7.5f});
            ap.grapple_anchor_markers.push_back({px, 190.0f, 7.5f});
        }
        // 10m tall 90-deg L-corner building + blind-corner exit gate (south lane)
        m.add_box({-40.0f, 185.0f, 5.0f}, {6.0f, 3.0f, 5.0f}, block_body * 0.88f, 1.0f);
        m.add_box({-37.0f, 175.0f, 5.0f}, {3.0f, 7.0f, 5.0f}, block_body * 0.88f, 1.0f);
        // Highlighted corner anchor band at (-34.0, 188.0, Z=5..9)
        m.add_box({-34.0f, 188.0f, 7.0f}, {0.35f, 0.35f, 2.0f}, cyan_grapple, 0.0f);
        ap.corner_slingshot_anchor = {-34.0f, 188.0f, 7.0f};
        ap.grapple_anchor_markers.push_back(ap.corner_slingshot_anchor);
        // Blind corner exit target gate 14m around the corner
        add_gate(m, {-26.0f, 174.0f, 0.0f}, 6.0f, 5.0f, 0.0f, lime_pad);
        ap.corner_slingshot_gate = {-26.0f, 174.0f, 0.0f};

        // 4c. Overhead "Spider-Man" Pendulum Beams (X: -124..-10, Y: 216..244)
        ap.zone4c_pendulum_spawn = {"Zone 4c: Spider-Man Beams", {-116.0f, 230.0f, 4.05f}, -kPi * 0.5f, 0.06f};
        // Elevated start deck (Z=4m) + south access ramp
        add_capped_block(-117.0f, 230.0f, 0.0f, 5.0f, 7.0f, 4.0f, block_body, lime_pad, 0.14f);
        m.add_ramp_oriented({-117.0f, 213.0f, 0.0f}, 4.5f, 10.0f, 4.0f, 0.0f, slate_deck * 1.45f, 1.0f);
        // Elevated end deck (Z=4m) + south return ramp
        add_capped_block(-15.0f, 230.0f, 0.0f, 5.0f, 7.0f, 4.0f, block_body, lime_pad, 0.14f);
        m.add_ramp_oriented({-15.0f, 213.0f, 0.0f}, 4.5f, 10.0f, 4.0f, 0.0f, slate_deck * 1.45f, 1.0f);
        // 4 overhead crossbeams (0.8m x 1.0m, 14m wide) at Z = 11, 12, 13, 12m, spaced 22m apart
        const float beam_zs[4] = {11.0f, 12.0f, 13.0f, 12.0f};
        for (int i = 0; i < 4; ++i) {
            const float bx = -98.0f + static_cast<float>(i) * 22.0f;
            const float bz = beam_zs[i];
            // Overhead beam
            m.add_box({bx, 230.0f, bz}, {0.4f, 7.0f, 0.5f}, dark_pillar, 1.0f);
            m.add_box({bx, 230.0f, bz - 0.52f}, {0.42f, 6.8f, 0.08f}, cyan_grapple, 0.0f);
            // Outer support pylons outside the 14m clear swing lane
            m.add_box({bx, 222.5f, bz * 0.5f}, {0.45f, 0.45f, bz * 0.5f}, slate_wall * 1.35f, 1.0f);
            m.add_box({bx, 237.5f, bz * 0.5f}, {0.45f, 0.45f, bz * 0.5f}, slate_wall * 1.35f, 1.0f);
            // Floor lane stripe under beam
            m.add_box({bx, 230.0f, 0.012f}, {0.22f, 7.0f, 0.012f}, cyan_grapple * 0.55f, 0.0f);
            ap.pendulum_beams.push_back({bx, 230.0f, bz});
            ap.grapple_anchor_markers.push_back({bx, 230.0f, bz - 0.5f});
        }

        // 4d. Vertical Ascent Tower & Range Calibration Wall (X: -90..-55, Y: 108..164)
        ap.zone4d_tower_spawn = {"Zone 4d: Ascent Tower & Range", {-80.0f, 117.5f, 0.05f}, 0.0f, 0.0f};
        // Tall Range Calibration Wall (front face at Y=138.0 facing -Y, 16m wide x 12m tall)
        m.add_box({-80.0f, 138.5f, 6.0f}, {8.0f, 0.5f, 6.0f}, dark_pillar, 1.0f);
        m.add_box({-80.0f, 137.97f, 1.62f}, {7.8f, 0.04f, 0.14f}, cyan_grapple, 0.0f);
        m.add_box({-80.0f, 137.97f, 4.50f}, {7.8f, 0.04f, 0.14f}, amber_ledge, 0.0f);
        m.add_box({-80.0f, 137.97f, 8.50f}, {7.8f, 0.04f, 0.14f}, gold_mark, 0.0f);
        ap.range_wall_face = {-80.0f, 138.0f, 1.62f};
        ap.range_wall_max_line = {-80.0f, 138.0f - 21.6f, 0.0f}; // 116.4m (exact R5 850 hu max)
        // Floor calibration ticks at 15m, 18m, 20m, 21.6m (max), 25m from Y=138.0
        const float cal_dists[5] = {15.0f, 18.0f, 20.0f, 21.6f, 25.0f};
        const Vec3  cal_cols[5]  = {lime_pad, cyan_grapple, amber_ledge, coral_wall, {0.55f, 0.24f, 0.26f}};
        for (int i = 0; i < 5; ++i) {
            const float tick_y = 138.0f - cal_dists[i];
            const float thick = (i == 3) ? 0.24f : 0.14f;
            m.add_box({-80.0f, tick_y, 0.015f}, {7.8f, thick, 0.015f}, cal_cols[i], 0.0f);
        }

        // Vertical Ascent Tower: 4 staggered stepped platforms (Z=5, 11, 17, 23m) with 1.0m lip overhangs
        const float tw_cx = -63.0f;
        const float tw_cy = 154.0f;
        m.add_box({tw_cx, tw_cy, 12.0f}, {1.5f, 1.5f, 12.0f}, slate_wall * 1.35f, 1.0f); // Core shaft
        struct TowerTier { float dx; float dy; float z; float over_dx; float over_dy; };
        const TowerTier tiers[4] = {
            { 0.0f, -4.5f,  5.0f,  0.0f, -0.5f}, // Tier 1 South (1.0m south lip overhang)
            { 4.5f,  0.0f, 11.0f,  0.5f,  0.0f}, // Tier 2 East  (1.0m east lip overhang)
            { 0.0f,  4.5f, 17.0f,  0.0f,  0.5f}, // Tier 3 North (1.0m north lip overhang)
            {-4.5f,  0.0f, 23.0f, -0.5f,  0.0f}, // Tier 4 West  (1.0m west lip overhang)
        };
        for (int i = 0; i < 4; ++i) {
            const TowerTier& t = tiers[i];
            const float px = tw_cx + t.dx;
            const float py = tw_cy + t.dy;
            // Top overhang slab (6m x 6m, 0.4m thick, exact top at Z = t.z)
            add_capped_block(px, py, t.z - 0.4f, 3.0f, 3.0f, 0.4f, block_body, cyan_grapple, 0.10f);
            // Recessed support bracket inset by 1.0m on the overhang edge so player tests grapple_lift cleanly
            m.add_box({px - t.over_dx, py - t.over_dy, t.z - 1.0f},
                      {3.0f - std::fabs(t.over_dx), 3.0f - std::fabs(t.over_dy), 0.6f},
                      dark_pillar, 1.0f);
            ap.ascent_tower_decks.push_back({px, py, t.z});
            ap.grapple_anchor_markers.push_back({px + t.over_dx * 5.6f, py + t.over_dy * 5.6f, t.z - 0.1f});
        }

        // -------------------------------------------------------------------
        // Zone 5 — Unified 7-Stage Apex Chaining Obstacle Course (X: +42 .. +100, Y: 106 .. 243)
        //   1. Downhill slide-jump ramp -> speed entry
        //   2. 90-deg tap-strafe corner gate around central pillar
        //   3. 2.2m climbable wall -> mantle -> superglide across 10.5m gap
        //   4. Ground/pillar Pathfinder grapple slingshot over 4.5m wall onto elevated deck
        //   5. High-speed landing crouch-slide -> slide-jump -> wall-bounce off angled wall panel
        //   6. Overhead beam grapple swing across 20m chasm
        //   7. Final 1.8m mantle -> ledge-boost/superglide through Finish Gate
        // -------------------------------------------------------------------
        const float c1_h = 14.0f * std::tan(22.0f * kDegToRad); // 5.656m
        ap.zone5_course_spawn = {"Zone 5: Apex Course Start", {61.0f, 111.0f, c1_h + 0.05f}, 0.0f, -0.06f};

        // Stage 1: Elevated Start Deck (Z=5.656m) + 22-deg downhill ramp + west recovery ramp
        add_capped_block(61.0f, 111.0f, 0.0f, 5.0f, 3.0f, c1_h, block_body, lime_pad, 0.14f);
        m.add_ramp_oriented({61.0f, 128.0f, 0.0f}, 8.0f, 14.0f, c1_h, kPi, ramp_blue, 1.0f);
        m.add_ramp_oriented({53.0f, 128.0f, 0.0f}, 3.6f, 14.0f, c1_h, kPi, slate_deck * 1.45f, 1.0f);
        m.add_box({53.6f, 111.0f, c1_h * 0.5f}, {2.4f, 3.0f, c1_h * 0.5f}, slate_deck * 1.45f, 1.0f);

        // Stage 2: 90-deg Tap-Strafe Corner around central pillar (turning +Y -> +X)
        m.add_box({66.5f, 141.5f, 3.25f}, {0.9f, 0.9f, 3.25f}, dark_pillar, 1.0f);
        m.add_box({66.5f, 141.5f, 2.40f}, {0.96f, 0.96f, 0.24f}, amber_ledge, 0.0f);
        // Outer corner guide wall channeling speed around the 90-deg bend
        m.add_box({63.5f, 148.4f, 2.2f}, {8.5f, 0.4f, 2.2f}, slate_wall * 1.45f, 1.0f);
        m.add_box({63.5f, 147.96f, 1.8f}, {8.2f, 0.05f, 0.18f}, amber_ledge, 0.0f);

        // Stage 3: Gentle rise ramp (+X) -> Z=2.0m deck -> 2.2m climb wall (Z=4.2m) -> 10.5m superglide gap -> Z=0.2m deck
        m.add_ramp_oriented({76.0f, 142.0f, 0.0f}, 8.0f, 8.0f, 2.0f, -kPi * 0.5f, ramp_teal * 0.85f, 1.0f);
        m.add_box({88.5f, 144.75f, 1.0f}, {4.5f, 6.75f, 1.0f}, block_body * 0.95f, 1.0f);
        // 2.2m climbable wall (Z: 2.0..4.2, Y: 150.6..151.5 — 0.9m thick lip so superglide clears 10.5m gap cleanly!)
        add_capped_block(88.5f, 151.05f, 2.0f, 4.5f, 0.45f, 2.2f, block_body, amber_ledge, 0.12f);
        // Landing deck across exact 10.5m gap (Y: 162.0..174.0, top Z=0.2m, dZ=4.0m -> superglide clears easily!)
        add_capped_block(88.5f, 168.0f, 0.0f, 5.5f, 6.0f, 0.2f, block_body, lime_pad, 0.08f);
        ap.course_stage3_ledge_lip = {88.5f, 150.6f, 4.2f};
        ap.course_stage3_landing   = {88.5f, 165.0f, 0.2f};

        // Stage 4: Grapple curb (Y=178) & slingshot pillar (83, 181) -> 4.5m wall (Y=184.5) -> Elevated deck (Z=3.2m)
        add_capped_block(88.5f, 178.0f, 0.0f, 5.0f, 0.45f, 0.60f, dark_pillar, cyan_grapple, 0.14f);
        m.add_box({83.0f, 181.0f, 5.0f}, {0.6f, 0.6f, 5.0f}, dark_pillar, 1.0f);
        m.add_box({83.0f, 181.0f, 6.0f}, {0.66f, 0.66f, 0.24f}, cyan_grapple, 0.0f);
        // 4.5m tall barrier wall
        add_capped_block(88.5f, 184.5f, 0.0f, 9.5f, 0.50f, 4.5f, block_body, coral_wall, 0.24f);
        // Elevated landing runway (Z=3.2m, Y: 185..198)
        m.add_box({88.5f, 191.5f, 1.6f}, {9.5f, 6.5f, 1.6f}, block_body * 0.94f, 1.0f);
        ap.course_grapple_curb   = {88.5f, 178.0f, 0.60f};
        ap.course_grapple_pillar = {83.0f, 181.0f, 6.00f};
        ap.grapple_anchor_markers.push_back(ap.course_grapple_curb);
        ap.grapple_anchor_markers.push_back(ap.course_grapple_pillar);

        // Stage 5: Speed-preserving crouch-slide decline (Z=3.2->1.6m) -> angled wall-bounce panel -> Stage 6 launch deck
        m.add_ramp_oriented({88.5f, 206.0f, 1.6f}, 19.0f, 8.0f, 1.6f, kPi, ramp_blue * 0.90f, 1.0f);
        m.add_box({88.5f, 202.0f, 0.8f}, {9.5f, 4.0f, 0.8f}, block_body * 0.85f, 1.0f);
        // Elevated Stage 5/6 deck (X: 72..95, Y: 206..221, Z=1.6m)
        m.add_box({83.5f, 213.5f, 0.8f}, {11.5f, 7.5f, 0.8f}, block_body * 0.92f, 1.0f);
        // Angled 6m tall wall-bounce panel (yaw = 25 deg, kicks player smoothly west toward Chasm Launch Deck!)
        const float wb_yaw = 25.0f * kDegToRad;
        m.add_box({91.0f, 212.0f, 4.6f}, {0.30f, 6.0f, 3.0f}, dark_pillar, 1.0f, wb_yaw);
        m.add_box({90.65f, 211.84f, 3.6f}, {0.06f, 5.8f, 0.24f}, coral_wall, 0.0f, wb_yaw);
        ap.course_wall_bounce_panel = {91.0f, 212.0f, 4.6f};

        // Stage 6: 20.0m Chasm (X: 72 -> 52) with overhead grapple beam at X=62, Z=10.5m
        // Chasm recovery ramp on south side of launch deck
        m.add_ramp_oriented({74.5f, 201.0f, 0.0f}, 3.6f, 5.0f, 1.6f, 0.0f, slate_deck * 1.45f, 1.0f);
        // Overhead swing beam (1.0m x 1.0m, 14m wide across Y: 208..222)
        m.add_box({62.0f, 215.0f, 10.5f}, {0.5f, 7.0f, 0.5f}, dark_pillar, 1.0f);
        m.add_box({62.0f, 215.0f,  9.98f}, {0.52f, 6.8f, 0.08f}, cyan_grapple, 0.0f);
        m.add_box({62.0f, 207.5f, 5.25f}, {0.45f, 0.45f, 5.25f}, slate_wall * 1.35f, 1.0f);
        m.add_box({62.0f, 222.5f, 5.25f}, {0.45f, 0.45f, 5.25f}, slate_wall * 1.35f, 1.0f);
        ap.course_chasm_beam = {62.0f, 215.0f, 10.5f};
        ap.grapple_anchor_markers.push_back({62.0f, 215.0f, 10.0f});
        // Chasm landing deck (X: 44..52, Y: 209..221, Z=1.6m)
        m.add_box({48.0f, 215.0f, 0.8f}, {4.0f, 6.0f, 0.8f}, block_body * 0.94f, 1.0f);

        // Stage 7: Final 1.8m climb wall (Z: 1.6..3.4) -> 7.5m gap -> Finish Platform (Z=1.0m)
        add_capped_block(48.5f, 222.0f, 1.6f, 4.5f, 1.5f, 1.8f, block_body, amber_ledge, 0.12f);
        ap.course_stage7_ledge_lip = {48.5f, 220.5f, 3.4f};
        // Finish Platform across exact 7.5m gap (Y: 231.0..241.0, top Z=1.0m, dZ=2.4m)
        add_capped_block(48.5f, 236.0f, 0.0f, 5.0f, 5.0f, 1.0f, block_body, lime_pad, 0.14f);
        // Return ramp off west side of Finish Platform (X: 39.5 -> 43.5, Z: 0 -> 1.0)
        m.add_ramp_oriented({39.5f, 236.0f, 0.0f}, 4.0f, 4.0f, 1.0f, -kPi * 0.5f, slate_deck * 1.45f, 1.0f);

        // Export ordered 7-Stage Course Checkpoints (index 0 = Start Gate .. index 7 = Finish Gate)
        ap.course_checkpoints = {
            {"Start: Slide-Jump Ramp",  {61.0f, 114.5f, c1_h}, 0.0f,          2.6f, 3.2f, 7.6f, 4.2f},
            {"Stage 1: Ramp Exit",      {61.0f, 132.0f, 0.0f}, 0.0f,          4.8f, 3.8f, 8.0f, 4.4f},
            {"Stage 2: 90 Tap-Strafe",  {74.0f, 142.0f, 0.0f}, -kPi * 0.5f,   4.4f, 3.8f, 7.2f, 4.4f},
            {"Stage 3: Superglide Gap", {88.5f, 165.0f, 0.2f}, 0.0f,          5.2f, 4.2f, 8.4f, 4.6f},
            {"Stage 4: Grapple Wall",   {88.5f, 190.0f, 3.2f}, 0.0f,          5.8f, 4.8f, 9.6f, 5.0f},
            {"Stage 5: Wall-Bounce",    {78.0f, 215.0f, 1.6f},  kPi * 0.5f,   4.6f, 4.2f, 8.0f, 4.6f},
            {"Stage 6: Chasm Swing",    {48.5f, 215.0f, 1.6f}, 0.0f,          4.8f, 4.5f, 7.8f, 4.6f},
            {"Finish: Ledge Boost",     {48.5f, 234.0f, 1.0f}, 0.0f,          5.0f, 4.5f, 8.6f, 5.0f},
        };
        place_playground(m, first, ap);
    }

    // -----------------------------------------------------------------------
    // 8. Pilot Course & Yard (X: +111 .. +173, Y: +101 .. +251): wall-run lanes, slide hill
    // -----------------------------------------------------------------------
    {
        const PilotCourseLayout& pc = gym.pilot_course;
        const Vec3 deck{0.36f, 0.40f, 0.46f};
        const Vec3 deck_edge{0.96f, 0.62f, 0.20f};
        const Vec3 run_wall{0.23f, 0.46f, 0.70f};
        const Vec3 run_stripe{0.98f, 0.74f, 0.24f};
        const Vec3 slope{0.28f, 0.66f, 0.62f};
        const Vec3 border{0.20f, 0.23f, 0.29f};
        const float cx = pc.lane_x;

        m.add_box({142.0f, 176.0f, -0.5f}, {31.0f, 75.0f, 0.5f}, {0.25f, 0.28f, 0.34f}, 1.0f);
        // 8 m tall like the playground walls, above the highest climb of any movement
        m.add_box({142.0f, 251.0f, 4.0f}, {31.0f, 0.4f, 4.0f}, border, 0.5f);
        m.add_box({142.0f, 101.0f, 4.0f}, {31.0f, 0.4f, 4.0f}, border, 0.5f);
        m.add_box({111.0f, 176.0f, 4.0f}, {0.4f, 75.0f, 4.0f}, border, 0.5f);
        m.add_box({173.0f, 176.0f, 4.0f}, {0.4f, 75.0f, 4.0f}, border, 0.5f);

        auto platform = [&](float x0, float x1, float y0, float y1, float top) {
            m.add_box({(x0 + x1) * 0.5f, (y0 + y1) * 0.5f, top * 0.5f},
                      {(x1 - x0) * 0.5f, (y1 - y0) * 0.5f, top * 0.5f}, deck, 1.0f);
            m.add_box({(x0 + x1) * 0.5f, y1 - 0.2f, top + 0.004f}, {(x1 - x0) * 0.5f, 0.2f, 0.004f}, deck_edge, 0.0f);
        };
        // Wall whose running face is at face_x; side = +1 puts the slab on the +X side of the face.
        auto running_wall = [&](float face_x, float side, float y0, float y1, float z0, float z1) {
            // Three flush bands: a raised stripe would catch the player
            const float yc = (y0 + y1) * 0.5f, hy = (y1 - y0) * 0.5f, zs = z0 + (z1 - z0) * 0.45f;
            auto band = [&](float a, float b, Vec3 col, float grid) {
                m.add_box({face_x + side * 0.3f, yc, (a + b) * 0.5f}, {0.3f, hy, (b - a) * 0.5f}, col, grid);
            };
            band(z0, zs - 0.12f, run_wall, 1.0f);
            band(zs - 0.12f, zs + 0.12f, run_stripe, 0.0f);
            band(zs + 0.12f, z1, run_wall, 1.0f);
        };

        // Stage 1: slide down from the start deck onto the runway (recovery ramp on the right)
        platform(cx - 4.0f, cx + 4.0f, 103.0f, 110.0f, 6.5f);
        m.add_box({cx, 117.0f, 1.0f}, {4.0f, 7.0f, 1.0f}, deck, 1.0f);
        m.add_ramp_oriented({cx, 124.0f, 2.0f}, 8.0f, 14.0f, 4.5f, kPi, slope, 1.0f);
        platform(cx - 4.0f, cx + 9.0f, 124.0f, 134.0f, 2.0f);
        m.add_ramp_oriented({cx + 6.5f, 114.0f, 0.0f}, 5.0f, 10.0f, 2.0f, 0.0f, deck * 1.15f, 1.0f);

        // Stage 2: one long wall across a 20 m gap
        running_wall(pc.single_wall_x, 1.0f, 135.0f, 153.0f, 0.5f, 10.0f);
        platform(cx - 6.0f, cx + 6.0f, 154.0f, 162.0f, pc.stage2_deck.z);

        // Stage 3: left, right, left across a 32 m gap
        running_wall(cx - pc.chain_half_gap, -1.0f, 163.0f, 175.0f, 0.5f, 12.0f);
        running_wall(cx + pc.chain_half_gap,  1.0f, 173.0f, 185.0f, 0.5f, 12.0f);
        running_wall(cx - pc.chain_half_gap, -1.0f, 183.0f, 194.0f, 0.5f, 12.0f);
        platform(cx - 6.0f, cx + 6.0f, 194.0f, 216.0f, pc.stage3_deck.z);

        // Stage 4: climb between two facing walls, then mantle onto the tower deck
        running_wall(cx - 1.8f, -1.0f, 204.0f, 216.0f, 2.0f, 13.0f);
        running_wall(cx + 1.8f,  1.0f, 204.0f, 216.0f, 2.0f, 13.0f);
        platform(cx - 4.0f, cx + 4.0f, 216.0f, 226.0f, pc.tower_deck.z);

        // Stage 5: double-jump gap to the finish, with a ramp back to the floor
        platform(cx - 4.0f, cx + 4.0f, 236.0f, 246.0f, pc.finish_deck.z);
        m.add_ramp_oriented({cx - 14.0f, 241.0f, 0.0f}, 5.0f, 10.0f, pc.finish_deck.z, -kPi * 0.5f, deck * 1.15f, 1.0f);

        // Yard: a long parallel pair, a round tower to run around, and a slide hill
        running_wall(pc.yard_x - 2.2f, -1.0f, 112.0f, 172.0f, 0.0f, 12.0f);
        running_wall(pc.yard_x + 2.2f,  1.0f, 112.0f, 172.0f, 0.0f, 12.0f);
        for (int i = 0; i < 24; ++i) {
            const float a = static_cast<float>(i) * (2.0f * kPi / 24.0f);
            const float r = 7.0f;
            m.add_box({pc.yard_x + r * std::cos(a), 199.0f + r * std::sin(a), 4.5f}, {0.3f, 0.965f, 4.5f},
                      run_wall, 1.0f, a);
        }
        m.add_ramp_oriented({pc.yard_x, 233.0f, 0.0f}, 9.0f, 10.0f, pc.slide_hill_top.z, 0.0f, slope, 1.0f);
        platform(pc.yard_x - 4.5f, pc.yard_x + 4.5f, 243.0f, 249.0f, pc.slide_hill_top.z);

        // Yard grapple line: three beams to swing under, then a tall block to pull up and mantle
        const Vec3 grapple_mark{0.14f, 0.84f, 0.94f};
        for (const Vec3& b : pc.grapple_beams) {
            m.add_box(b, {3.5f, 0.4f, 0.4f}, grapple_mark, 0.0f);
            for (float side : {-1.0f, 1.0f}) {
                m.add_box({b.x + side * 3.75f, b.y, (b.z + 0.4f) * 0.5f}, {0.25f, 0.4f, (b.z + 0.4f) * 0.5f}, border, 0.5f);
            }
        }
        // Flush bands again: a raised marker would catch a player going up the side
        auto deck_band = [&](float z0, float z1, Vec3 col, float grid) {
            m.add_box({pc.grapple_deck.x, pc.grapple_deck.y, (z0 + z1) * 0.5f}, {4.0f, 4.0f, (z1 - z0) * 0.5f}, col, grid);
        };
        deck_band(0.0f, pc.grapple_deck.z - 1.4f, deck, 1.0f);
        deck_band(pc.grapple_deck.z - 1.4f, pc.grapple_deck.z - 0.6f, grapple_mark, 0.0f);
        deck_band(pc.grapple_deck.z - 0.6f, pc.grapple_deck.z, deck, 1.0f);
    }

    add_rope_district(m);
    add_wall_ride_area(m);
    gym.gear_town_index = m.indices.size();
    add_gear_town(m);
    gym.gear_course_index = m.indices.size();
    add_gear_course(m);
    return gym;
}

void GymMap::update_targets(float sim_time_sec, float dt_sec) {
    for (auto& t : targets) {
        if (t.moving) {
            const float s = std::sin(sim_time_sec * t.move_speed + t.move_phase);
            t.current_pos = t.base_pos + t.move_axis * (s * t.move_amplitude);
        } else {
            t.current_pos = t.base_pos;
        }
        if (t.hit_flash_timer > 0.0f) {
            t.hit_flash_timer = std::max(0.0f, t.hit_flash_timer - dt_sec);
        }
    }
}

TeleportPoint GymMap::get_teleport(TeleportId id) {
    switch (id) {
    case TeleportId::MovementWing:
        return {"Movement Wing", {-18.0f, -20.0f, 0.05f}, 0.0f, -0.05f};
    case TeleportId::AimingRange:
        return {"Aiming Range", {0.0f, 14.0f, 0.05f}, 0.0f, -0.02f};
    case TeleportId::FpvYard:
        return {"FPV Yard", Vec3{30.0f, -10.0f, 0.05f} + kFpvOffset, -0.95f, -0.04f};
    case TeleportId::AdvancedTrainer:
        return {"Advanced Trainer", {0.0f, -22.0f, 0.05f}, kPi, 0.0f};
    case TeleportId::DuelArena:
        return {"1v1 Duel Arena", {0.0f, -64.5f, 0.05f}, kPi, -0.02f};
    case TeleportId::ApexPlayground:
        return {"Apex Playground", apex_world({-48.0f, 110.0f, 0.05f}), kApexYaw, -0.02f};
    case TeleportId::ApexCourseStart: {
        const float c1_h = 14.0f * std::tan(22.0f * kDegToRad);
        return {"Apex Course Start", apex_world({61.0f, 111.0f, c1_h + 0.05f}), kApexYaw, -0.06f};
    }
    case TeleportId::PilotCourse:
        return PilotCourseLayout{}.course_spawn;
    case TeleportId::PilotYard:
        return PilotCourseLayout{}.yard_spawn;
    case TeleportId::HubSpawn:
    default:
        return {"Hub Spawn", {0.0f, -6.0f, 0.05f}, 0.0f, -0.04f};
    }
}

} // namespace sb
