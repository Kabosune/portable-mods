#include "gear_traffic.h"

#include "practice_chase.h"
#include "practice_traffic.h"
#include "renderer.h"

#include <algorithm>
#include <cmath>

namespace sb {

void GearTraffic::place() {
    if (!on) {
        list.clear();
        return;
    }
    clock_ = std::fmod(clock_, chase ? ch_car_period() : PV_LONG / PV_SPEED);
    const int count = chase ? int{CH_CARS} : int{PV_COUNT};
    list.resize(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        gm_vehicle_t& v = list[static_cast<size_t>(i)];
        if (chase) ch_car(i, clock_, &v);
        else pv_vehicle(i, clock_, &v);
        v.pos[0] += origin.x;
        v.pos[1] += origin.y;
        v.pos[2] += origin.z;
    }
}

Vec3 GearTraffic::shove(Vec3 feet, float vel[3], float dt) const {
    Vec3 out{};
    for (const gm_vehicle_t& v : list) {
        const Vec3 to{feet.x - v.pos[0], feet.y - v.pos[1], feet.z - v.pos[2]};
        if (std::fabs(to.x) > 5.0f || std::fabs(to.y) > 5.0f || to.z > 2.0f * v.half[2] || to.z < -1.8f) continue;
        const Vec3  right{std::cos(v.yaw), std::sin(v.yaw), 0.0f}, ahead{-right.y, right.x, 0.0f};
        const float x = dot(to, right), y = dot(to, ahead);
        const float in_x = v.half[0] + 0.35f - std::fabs(x), in_y = v.half[1] + 0.35f - std::fabs(y);
        if (in_x <= 0.0f || in_y <= 0.0f) continue;
        if (to.z > 2.0f * v.half[2] - 0.5f && vel[2] <= 0.0f) { // Onto its roof: off again with a hop
            vel[2] = 5.0f;
            continue;
        }
        const Vec3  way  = in_x < in_y ? right * (x < 0.0f ? -1.0f : 1.0f) : ahead * (y < 0.0f ? -1.0f : 1.0f);
        const float into = (v.vel[0] - vel[0]) * way.x + (v.vel[1] - vel[1]) * way.y;
        if (into > 0.0f) {
            vel[0] += way.x * into;
            vel[1] += way.y * into;
            out = out + way * into;
        }
        out = out + way * std::min(std::min(in_x, in_y) / dt, 8.0f);
    }
    return out;
}

void GearTraffic::draw(Vec3 eye, int marked, std::vector<RenderBox>& boxes) const {
    static constexpr Vec3 kPaint[5] = {{0.70f, 0.22f, 0.18f}, {0.20f, 0.38f, 0.62f}, {0.80f, 0.78f, 0.72f}, {0.24f, 0.46f, 0.34f}, {0.84f, 0.62f, 0.20f}};
    for (const gm_vehicle_t& v : list) {
        const Vec3 at{v.pos[0], v.pos[1], v.pos[2]};
        if (length(at - eye) > 260.0f) continue;
        const Vec3  ahead{-std::sin(v.yaw), std::cos(v.yaw), 0.0f}, up{0.0f, 0.0f, 1.0f};
        const Vec3  paint = kPaint[v.id % 5];
        const float w = v.half[0], l = v.half[1], h = 2.0f * v.half[2], glow = v.id == marked ? 0.55f : 0.05f;
        const bool  van = v.half[2] > 1.0f;
        const float body = van ? 0.80f * h : 0.45f * h, floor = 0.28f;
        boxes.push_back({at + up * (floor + 0.5f * body), {w, l, 0.5f * body}, v.yaw, paint, glow});
        boxes.push_back({at + up * (0.5f * floor + 0.05f), {w * 0.92f, l * 0.86f, 0.5f * floor}, v.yaw, {0.09f, 0.09f, 0.10f}, 0.0f}); // Wheels, in one
        if (van) boxes.push_back({at + ahead * (l - 0.35f) + up * (0.72f * h), {w * 0.9f, 0.37f, 0.12f * h}, v.yaw, {0.12f, 0.16f, 0.20f}, 0.1f}); // Windscreen
        else     boxes.push_back({at - ahead * (0.12f * l) + up * (floor + body + 0.5f * (h - floor - body)), {w * 0.86f, l * 0.52f, 0.5f * (h - floor - body)}, v.yaw, {0.12f, 0.16f, 0.20f}, 0.1f});
        boxes.push_back({at - ahead * l + up * (floor + 0.6f * body), {w * 0.85f, 0.03f, 0.06f}, v.yaw, {1.0f, 0.16f, 0.10f}, 0.9f}); // Tail lights
        boxes.push_back({at + ahead * l + up * (floor + 0.5f * body), {w * 0.85f, 0.03f, 0.07f}, v.yaw, {1.0f, 0.95f, 0.75f}, 0.9f});
    }
}

} // namespace sb
