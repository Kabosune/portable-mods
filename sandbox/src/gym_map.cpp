#include "gym_map.h"
#include "range_discs.h"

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

GymMap GymMap::build() {
    GymMap gym{};
    MeshData& m = gym.static_mesh;

    // -----------------------------------------------------------------------
    // 1. Unified Main Ground Floor (Z = 0, covers all wings cleanly)
    //    X: [-90, +120], Y: [-110, +100]
    // -----------------------------------------------------------------------
    const Vec3 floor_col{0.46f, 0.49f, 0.53f};
    m.add_box({15.0f, -5.0f, -0.5f}, {105.0f, 105.0f, 0.5f}, floor_col, 1.0f);

    // Subtle perimeter low curb walls so player/drone have clear arena boundaries
    const Vec3 wall_col{0.34f, 0.37f, 0.42f};
    m.add_box({ 15.0f,  100.0f, 4.0f}, {105.0f, 0.5f, 4.0f}, wall_col, 0.5f);
    m.add_box({ 15.0f, -110.0f, 4.0f}, {105.0f, 0.5f, 4.0f}, wall_col, 0.5f);
    m.add_box({-90.0f,   -5.0f, 4.0f}, {  0.5f, 105.0f, 4.0f}, wall_col, 0.5f);
    m.add_box({120.0f,   -5.0f, 4.0f}, {  0.5f, 105.0f, 4.0f}, wall_col, 0.5f);

    // Hub Spawn Plaza landmark pad at (0, -6, 0)
    m.add_box({0.0f, -6.0f, 0.02f}, {4.5f, 4.5f, 0.02f}, {0.26f, 0.58f, 0.78f}, 1.0f);

    // Color-coded floor signposts leading to the wings
    m.add_box({-10.0f, -6.0f, 0.015f}, {3.0f, 1.5f, 0.015f}, {0.92f, 0.56f, 0.16f}, 1.0f); // Movement Wing (-X)
    m.add_box({  0.0f,  6.0f, 0.015f}, {2.0f, 3.5f, 0.015f}, {0.82f, 0.25f, 0.25f}, 1.0f); // Aiming Range (+Y)
    m.add_box({ 14.0f, -6.0f, 0.015f}, {3.5f, 1.5f, 0.015f}, {0.20f, 0.76f, 0.42f}, 1.0f); // FPV Yard (+X)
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

    // 2e. Low Crouch-Slide Tunnel (clearance = 1.35m; standing=1.80m cannot pass, crouching=1.10m slides right through!)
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
    m.add_box({ 14.0f, 44.0f, 2.5f}, {0.35f, 32.0f, 2.5f}, {0.38f, 0.40f, 0.45f}, 1.0f);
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
    // overhead gantry centre launcher, far set (left / centre / right) on the backstop.
    {
        const Vec3 housing{0.22f, 0.30f, 0.26f};
        const Vec3 stripe{0.98f, 0.55f, 0.14f};
        for (int side = 0; side < 2; ++side) {
            const float sx = side == 0 ? -1.0f : 1.0f;
            // Launcher housing bolted to the inner face of the side wall (X = +-13.65), mouth facing across the range
            m.add_box({sx * 13.38f, kDiscLauncherY, kDiscLauncherZ - 0.05f}, {0.27f, 0.55f, 0.32f}, housing, 1.0f);
            m.add_box({sx * 13.10f, kDiscLauncherY, kDiscLauncherZ + 0.30f}, {0.06f, 0.56f, 0.03f}, stripe, 0.0f);
            // Support strut down to a wall plate (well above dummy height)
            m.add_box({sx * 13.50f, kDiscLauncherY, kDiscLauncherZ - 0.72f}, {0.12f, 0.12f, 0.36f}, housing * 0.85f, 0.0f);
            // Far pair: housings on the backstop (inner face Y = 75.5) behind the 50 m row, high up
            m.add_box({sx * kDiscFarLauncherX, 75.12f, kDiscFarLauncherZ - 0.05f}, {0.55f, 0.37f, 0.32f}, housing, 1.0f);
            m.add_box({sx * kDiscFarLauncherX, 74.82f, kDiscFarLauncherZ + 0.30f}, {0.56f, 0.06f, 0.03f}, stripe, 0.0f);
            // Gantry posts on top of the side walls (walls are 5 m tall)
            m.add_box({sx * 14.0f, kDiscGantryY, 5.0f + (kDiscGantryZ + 0.18f - 5.0f) * 0.5f},
                      {0.18f, 0.18f, (kDiscGantryZ + 0.18f - 5.0f) * 0.5f}, housing * 0.85f, 0.0f);
        }
        // Near centre: overhead gantry beam wall to wall + a hanging launcher, throwing downrange
        m.add_box({0.0f, kDiscGantryY, kDiscGantryZ}, {14.2f, 0.16f, 0.16f}, housing * 0.9f, 0.0f);
        m.add_box({0.0f, kDiscGantryY + 0.10f, kDiscNearCentreZ + 0.17f}, {0.42f, 0.32f, 0.26f}, housing, 1.0f);
        m.add_box({0.0f, kDiscGantryY - 0.24f, kDiscNearCentreZ + 0.30f}, {0.43f, 0.03f, 0.06f}, stripe, 0.0f);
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
    // 4. FPV Yard (X: +20 .. +105, Y: -42 .. +48)
    // -----------------------------------------------------------------------
    // Drone Launch Pad at (38, -6, 0)
    m.add_box({38.0f, -6.0f, 0.06f}, {1.6f, 1.6f, 0.06f}, {0.95f, 0.82f, 0.16f}, 0.5f);
    gym.drone_spawn = {38.0f, -6.0f, 0.14f};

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

        // 4 Perimeter enclosure walls (4.8 m high)
        m.add_box({-22.0f, cy,     2.4f}, { 0.45f, 22.45f, 2.4f}, arena_wall, 0.5f);
        m.add_box({ 22.0f, cy,     2.4f}, { 0.45f, 22.45f, 2.4f}, arena_wall, 0.5f);
        m.add_box({  0.0f, -60.0f, 2.4f}, {22.45f,  0.45f, 2.4f}, arena_wall, 0.5f);
        m.add_box({  0.0f, -104.0f,2.4f}, {22.45f,  0.45f, 2.4f}, arena_wall, 0.5f);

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
        return {"FPV Yard", {30.0f, -10.0f, 0.05f}, -0.95f, -0.04f};
    case TeleportId::AdvancedTrainer:
        return {"Advanced Trainer", {0.0f, -22.0f, 0.05f}, kPi, 0.0f};
    case TeleportId::DuelArena:
        return {"1v1 Duel Arena", {0.0f, -64.5f, 0.05f}, kPi, -0.02f};
    case TeleportId::HubSpawn:
    default:
        return {"Hub Spawn", {0.0f, -6.0f, 0.05f}, 0.0f, -0.04f};
    }
}

} // namespace sb
