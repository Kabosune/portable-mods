#include "rope_body.h"

#include "physics_world.h"

#include <algorithm>
#include <cmath>

namespace sb {

static int raycast(const float origin[3], const float dir[3], float max_dist, rs_raycast_hit_t* out, void* ctx) {
    const RaycastHit h = static_cast<const PhysicsWorld*>(ctx)->raycast_world({origin[0], origin[1], origin[2]}, {dir[0], dir[1], dir[2]}, max_dist);
    if (!h.hit) return 0;
    out->hit = 1;
    out->point[0] = h.point.x;   out->point[1] = h.point.y;   out->point[2] = h.point.z;
    out->normal[0] = h.normal.x; out->normal[1] = h.normal.y; out->normal[2] = h.normal.z;
    out->distance_m = h.distance;
    return 1;
}

void RopeBody::step(PhysicsWorld& phys, const rs_params_t& p, const rs_state_t& s, const rs_motion_t& m, float dt) {
    if (style == RA_STYLE_OFF) {
        if (state_.ready) cut();
        return;
    }
    ra_near_t around;
    ra_look_around(&raycast, &phys, &s, &m, &around);
    ra_step(style, &p, &s, &m, &around, dt, &state_);
}

// A rounded cone, wider along `side`: a cap, the walls and a cap, with normals that round it off
void add_courier_part(MeshData& m, const courier_part_t& p) {
    const Vec3 a{p.a[0], p.a[1], p.a[2]}, b{p.b[0], p.b[1], p.b[2]};
    Vec3 axis = b - a, x{p.side[0], p.side[1], p.side[2]};
    const float len = length(axis), wide = std::max(1.0f, std::fabs(p.flat));
    axis = len > 1e-5f ? axis / len : Vec3{0.0f, 0.0f, 1.0f};
    x = x - axis * dot(x, axis);
    if (length(x) < 0.05f) {
        const Vec3 other = std::fabs(axis.z) < 0.9f ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{1.0f, 0.0f, 0.0f};
        x = cross(other, axis);
    }
    x = normalize(x);
    const Vec3 y = cross(axis, x);
    const int around = std::max(p.ra, p.rb) > 0.03f ? 12 : 6;
    static constexpr float kRing[6][2] = {{0.0f, -1.0f}, {0.7071f, -0.7071f}, {1.0f, 0.0f}, {1.0f, 0.0f}, {0.7071f, 0.7071f}, {0.0f, 1.0f}}; // out, along
    const auto first = static_cast<uint32_t>(m.vertices.size());
    for (int r = 0; r < 6; ++r) {
        const Vec3  mid = r < 3 ? a : b;
        const float radius = r < 3 ? p.ra : p.rb;
        for (int i = 0; i < around; ++i) {
            const float t = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(around), c = std::cos(t), s = std::sin(t);
            const Vec3 at = mid + (x * (c * wide) + y * s) * (radius * kRing[r][0]) + axis * (radius * kRing[r][1]);
            const Vec3 n = normalize((x * (c / wide) + y * s) * kRing[r][0] + axis * kRing[r][1]);
            m.vertices.push_back({{at.x, at.y, at.z}, {n.x, n.y, n.z}, {p.color[0], p.color[1], p.color[2]}, 0.0f});
        }
    }
    for (uint32_t r = 0; r + 1 < 6; ++r) {
        for (uint32_t i = 0; i < static_cast<uint32_t>(around); ++i) {
            const uint32_t j = (i + 1) % static_cast<uint32_t>(around), n = static_cast<uint32_t>(around);
            const uint32_t q[4] = {first + r * n + i, first + r * n + j, first + (r + 1) * n + j, first + (r + 1) * n + i};
            for (int k : {0, 1, 2, 0, 2, 3}) m.indices.push_back(q[k]);
        }
    }
}

void RopeBody::build_mesh(MeshData& out) const {
    out.vertices.clear();
    out.indices.clear();
    if (!visible()) return;
    courier_part_t part[COURIER_PARTS];
    const int n = courier_parts(&state_.courier, &state_.body, part);
    for (int i = 0; i < n; ++i) add_courier_part(out, part[i]);
}

} // namespace sb
