#include "gear_dummies.h"

#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sb {

namespace {

constexpr Vec3  kLampSign{1.0f, 0.80f, 0.15f}, kLampOpen{0.40f, 1.0f, 0.55f}; // Watch out, and go ahead
constexpr float kWheel = 0.40f; // Radius, for a drum of radius 1
constexpr float kClear = 0.8f; // s in which one that is down sinks out of the way, in the chase
constexpr float kPause = 0.055f, kSwing = 0.24f, kTrail = 0.16f;

Vec3 to_vec(const float v[3]) { return {v[0], v[1], v[2]}; }
struct Local { float v[3]; };
Local to_local(Vec3 v) { return {{v.x, v.y, v.z}}; }

// Upright: round shapes from a profile of radius and height
void turned(MeshData& m, Vec3 at, const float (*profile)[2], int rings, int sides, Vec3 even, Vec3 odd) {
    auto pt = [&](int side, int k) {
        const float a = 2.0f * kPi * static_cast<float>(side) / static_cast<float>(sides);
        return at + Vec3{std::cos(a) * profile[k][0], std::sin(a) * profile[k][0], profile[k][1]};
    };
    for (int i = 0; i < sides; ++i)
        for (int k = 0; k + 1 < rings; ++k) m.add_quad(pt(i, k), pt(i + 1, k), pt(i + 1, k + 1), pt(i, k + 1), i & 1 ? odd : even);
}

// A square timber from a to b
void timber(MeshData& m, Vec3 a, Vec3 b, float half, Vec3 color) {
    const Vec3 dir = normalize(b - a);
    const Vec3 side = normalize(cross(dir, std::fabs(dir.z) < 0.9f ? Vec3{0, 0, 1} : Vec3{1, 0, 0})) * half, up = cross(side, dir);
    const Vec3 c[4] = {side * -1.0f - up, side - up, side + up, up - side};
    for (int i = 0; i < 4; ++i) m.add_quad(a + c[i], b + c[i], b + c[(i + 1) & 3], a + c[(i + 1) & 3], color);
    m.add_quad(a + c[0], a + c[1], a + c[2], a + c[3], color);
    m.add_quad(b + c[3], b + c[2], b + c[1], b + c[0], color);
}

// Its Z axis along a-b, 1 long there and `wide` across
Mat4 along(Vec3 a, Vec3 b, float wide) {
    const Vec3 way = b - a, z = normalize(way + Vec3{0, 0, 1e-5f}), x = normalize(cross(std::fabs(z.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, z)), y = cross(z, x);
    Mat4 m{};
    const Vec3 col[4] = {x * wide, y * wide, way, a};
    for (int i = 0; i < 4; ++i) { m.m[4 * i] = col[i].x; m.m[4 * i + 1] = col[i].y; m.m[4 * i + 2] = col[i].z; }
    return m;
}

// What the lantern of a cart or a walker shows. Calm: rose and small. Sign: a yellow flare. Guard: yellow, blinking fast. Resting, dazed or on its knees: green and steady
struct Light { Vec3 color = kDummyRose; float lamp = 1.2f, light = 1.0f, flare = 0.0f; };
Light light_of(int mood, float time, float sign, bool open) {
    Light l;
    if (mood == GC_SIGN) {
        const float t = std::clamp(time / sign, 0.0f, 1.0f);
        l.color = kLampSign;
        l.flare = 1.0f - 0.5f * t;
        l.lamp  = 1.6f + 1.8f * l.flare;
        l.light = 3.0f;
    } else if (mood == GC_GUARD) {
        const bool lit = std::fmod(time * 4.0f, 1.0f) < 0.6f;
        l.color = lit ? kLampSign : kLampSign * 0.35f;
        l.lamp  = lit ? 2.0f : 1.3f;
        l.light = lit ? 2.0f : 1.0f;
    } else if (open) {
        l.color = kLampOpen;
        l.lamp  = 1.6f;
        l.light = 1.6f;
    }
    return l;
}

// A star at the lantern, as large on screen from far away
void star(Vec3 at, Vec3 body, float size, float flare, Vec3 color, std::vector<OrientedBeam>& beams) {
    const Vec3 to = normalize(at - body + Vec3{0.01f, 0, 0}), side = normalize(Vec3{to.y, -to.x, 0.0f}), up = cross(side, to);
    const float wide = (1.2f * size + 0.05f * length(at - body)) * flare;
    for (int k = 0; k < 4; ++k) {
        const float a = kPi / 4.0f * static_cast<float>(k);
        const Vec3  d = (side * std::cos(a) + up * std::sin(a)) * (wide * (k & 1 ? 0.6f : 1.0f));
        beams.push_back({at - d, at + d, 0.03f * wide, color, 1.0f});
    }
}

// A flat ring that looks to -Y
void ring(MeshData& m, float y, float inner, float outer, int sides, Vec3 color) {
    for (int i = 0; i < sides; ++i) {
        const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(sides), b = 2.0f * kPi * static_cast<float>(i + 1) / static_cast<float>(sides);
        const Vec3 u{std::cos(a), 0, std::sin(a)}, v{std::cos(b), 0, std::sin(b)}, at{0, y, 0};
        m.add_quad(at + u * inner, at + u * outer, at + v * outer, at + v * inner, color);
    }
}

} // namespace

void build_dummy_mesh(int which, MeshData& m) {
    const Vec3 brass{0.74f, 0.56f, 0.24f}, rope{0.78f, 0.66f, 0.44f};
    const Vec3 wood{0.50f, 0.34f, 0.20f}, dark{0.36f, 0.24f, 0.15f}, steel{0.27f, 0.29f, 0.33f}, canvas{0.86f, 0.79f, 0.62f}, ochre{0.74f, 0.55f, 0.27f};
    switch (which) {
    case kDummyBase:
        for (int i = 0; i < 2; ++i) m.add_box({0, 0, 0.13f + 0.02f * static_cast<float>(i)}, {1.55f, 0.17f, 0.13f}, wood, 0.0f, 0.785f + 1.571f * static_cast<float>(i));
        for (int i = 0; i < 4; ++i) {
            const float a = 0.785f + 1.571f * static_cast<float>(i);
            timber(m, {1.25f * std::cos(a), 1.25f * std::sin(a), 0.2f}, {0, 0, 1.7f}, 0.07f, dark);
        }
        m.add_box({0, 0, 0.30f}, {0.24f, 0.24f, 0.10f}, steel);
        break;
    case kDummyMast: { // 1 high
        for (int i = 0; i < 8; ++i) {
            const float z = static_cast<float>(i) / 8.0f, p[2][2] = {{PD_MAST, z}, {PD_MAST, z + 0.125f}};
            turned(m, {}, p, 2, 8, i & 1 ? wood : dark, i & 1 ? wood * 0.9f : dark * 0.9f);
        }
        const float top[2][2] = {{PD_MAST, 1.0f}, {0.0f, 1.0f}};
        turned(m, {}, top, 2, 8, steel, steel);
        break;
    }
    case kDummyDrum: {
        const float skin[6][2] = {{0.84f, -PD_LONG}, {0.94f, -1.16f}, {1.0f, -0.7f}, {1.0f, 0.7f}, {0.94f, 1.16f}, {0.84f, PD_LONG}};
        turned(m, {}, skin, 6, 16, canvas, ochre);
        for (const float z : {-1.22f, 1.10f}) { // Hoops
            const float hoop[4][2] = {{0.92f, z}, {1.0f, z}, {1.0f, z + 0.12f}, {0.92f, z + 0.12f}};
            turned(m, {}, hoop, 4, 16, steel, steel);
        }
        const float low[2][2] = {{0.0f, -PD_LONG}, {0.84f, -PD_LONG}}, high[2][2] = {{0.84f, PD_LONG}, {0.0f, PD_LONG + 0.32f}};
        turned(m, {}, low, 2, 16, wood, dark);
        turned(m, {}, high, 2, 16, wood, dark);
        for (int i = -2; i <= 2; ++i) { // Shield boards in front, curved with the drum, and two crossed straps
            const float a = 0.27f * static_cast<float>(i);
            m.add_box({-1.03f * std::sin(a), 1.03f * std::cos(a), 0.03f * static_cast<float>(i & 1)}, {0.125f, 0.05f, 0.88f}, i & 1 ? wood : dark, 0.0f, a);
        }
        for (const float s : {-1.0f, 1.0f}) {
            timber(m, {-0.52f * s, 1.08f, -0.72f}, {0.52f * s, 1.08f, 0.72f}, 0.05f, steel);
            const Vec3 hub{s * 1.0f, 0, 0}; // A winding wheel on each side
            for (int i = 0; i < 6; ++i) {
                const float a = kPi / 3.0f * static_cast<float>(i), b = a + kPi / 3.0f;
                const Vec3 u{0, std::cos(a) * 0.36f, std::sin(a) * 0.36f}, v{0, std::cos(b) * 0.36f, std::sin(b) * 0.36f}, out{0.10f * s, 0, 0};
                timber(m, hub + out + u, hub + out + v, 0.045f, steel);
                if (i & 1) timber(m, hub, hub + out + u, 0.03f, steel);
            }
        }
        ring(m, -1.03f, PD_DISC + 0.03f, 0.68f, 20, steel); // Around the plate, with bolts
        for (int i = 0; i < 6; ++i) {
            const float a = kPi / 3.0f * static_cast<float>(i);
            m.add_box({0.60f * std::cos(a), -1.04f, 0.60f * std::sin(a)}, {0.035f, 0.03f, 0.035f}, canvas);
        }
        ring(m, -1.02f, 0.0f, PD_DISC + 0.04f, 20, {0.10f, 0.09f, 0.11f});
        timber(m, {0, 0.30f, PD_LONG + 0.30f}, {0, -1.75f, PD_LONG + 0.52f}, 0.06f, dark); // The boom: it points to the plate's side
        timber(m, {0, 0, PD_LONG + 0.1f}, {0, 0, PD_LONG + 0.62f}, 0.07f, steel);
        timber(m, {0, -1.70f, PD_LONG + 0.50f}, {0, -1.70f, PD_LONG + 0.28f}, 0.02f, steel);
        break;
    }
    case kDummyPlate: // Around its own middle, white: it takes its colour from its state
        ring(m, -0.02f, 0.0f, 0.17f, 20, {1.0f, 1.0f, 1.0f});
        ring(m, -0.015f, 0.17f, 0.27f, 20, {0.45f, 0.45f, 0.45f});
        ring(m, -0.01f, 0.27f, PD_DISC, 20, {1.0f, 1.0f, 1.0f});
        break;
    case kDummyLamp: {
        const float lamp[4][2] = {{0.0f, -0.20f}, {0.15f, -0.08f}, {0.15f, 0.10f}, {0.0f, 0.20f}};
        turned(m, {}, lamp, 4, 8, {1, 1, 1}, {0.85f, 0.85f, 0.85f});
        break;
    }
    case kDummyWagon: // The way it rolls: +Y. The mast stands in the middle
        m.add_box({0, 0, 0.62f}, {0.80f, 1.45f, 0.09f}, wood);
        for (const float s : {-1.0f, 1.0f}) {
            m.add_box({0.62f * s, 0, 0.78f}, {0.07f, 1.50f, 0.07f}, dark);
            m.add_box({0, 1.0f * s, kWheel}, {0.95f, 0.07f, 0.07f}, steel); // Axles
            m.add_box({0, 1.50f * s, 0.66f}, {0.84f, 0.07f, 0.16f}, ochre); // Bumpers
            for (const float t : {-1.0f, 1.0f}) timber(m, {0.60f * s, 1.20f * t, 0.7f}, {0, 0, 2.1f}, 0.06f, dark);
        }
        m.add_box({0, 0, 0.80f}, {0.24f, 0.24f, 0.12f}, steel);
        break;
    case kDummyWheel: // Around its own axle, along X
        for (int i = 0; i < 12; ++i) {
            const float a = kPi / 6.0f * static_cast<float>(i), b = a + kPi / 6.0f;
            const Vec3 u{0, std::cos(a) * (kWheel - 0.05f), std::sin(a) * (kWheel - 0.05f)}, v{0, std::cos(b) * (kWheel - 0.05f), std::sin(b) * (kWheel - 0.05f)};
            timber(m, u, v, 0.05f, steel);
            if (i % 3 == 0) timber(m, {}, u, 0.045f, i ? wood : canvas); // One light spoke shows how fast it turns
        }
        break;
    case kWalkerBody: { // A barrel of canvas between timber ribs, with a low roof
        const float skin[6][2] = {{0.70f, -GW_HALF}, {0.90f, -0.95f}, {0.97f, -0.45f}, {0.97f, 0.45f}, {0.92f, 0.85f}, {0.84f, GW_HALF}};
        turned(m, {}, skin, 6, 18, canvas, ochre);
        const float belly[3][2] = {{0.0f, -1.32f}, {0.34f, -1.30f}, {0.70f, -GW_HALF}}, roof[4][2] = {{0.80f, 1.02f}, {1.10f, 1.00f}, {0.50f, 1.32f}, {0.0f, 1.48f}};
        turned(m, {}, belly, 3, 18, wood, dark);
        turned(m, {}, roof, 4, 18, wood, dark);
        for (const float z : {-0.92f, 0.62f}) { // Hoops
            const float hoop[4][2] = {{0.92f, z}, {1.01f, z}, {1.01f, z + 0.10f}, {0.92f, z + 0.10f}};
            turned(m, {}, hoop, 4, 18, brass, brass * 0.92f);
        }
        for (int k = 0; k < 3; ++k) { // A coil of rope round the waist
            const float z = -0.72f + 0.07f * static_cast<float>(k), coil[4][2] = {{0.93f, z}, {1.0f, z + 0.015f}, {1.0f, z + 0.045f}, {0.93f, z + 0.06f}};
            turned(m, {}, coil, 4, 18, rope, rope * 0.8f);
        }
        for (int k = 0; k < 9; ++k) { // Ribs, but not across the plate
            const float a = kPi / 9.0f * static_cast<float>(2 * k);
            const Vec3  d{-std::sin(a), std::cos(a), 0.0f};
            if (d.y < -0.7f) continue;
            timber(m, d * 0.95f + Vec3{0, 0, -0.95f}, d * 1.0f, 0.035f, dark);
            timber(m, d * 1.0f, d * 0.95f + Vec3{0, 0, 0.95f}, 0.035f, dark);
        }
        for (int k = -3; k <= 3; ++k) { // Shield boards in front, the middle ones higher
            const float a = 0.25f * static_cast<float>(k), high = 0.86f - 0.07f * static_cast<float>(std::abs(k));
            m.add_box({-1.06f * std::sin(a), 1.06f * std::cos(a), 0.05f}, {0.122f, 0.05f, high}, k & 1 ? wood : dark, 0.0f, a);
            m.add_box({-1.10f * std::sin(a), 1.10f * std::cos(a), 0.05f}, {0.128f, 0.03f, 0.06f}, brass, 0.0f, a); // A band across, with studs
            m.add_box({-1.13f * std::sin(a), 1.13f * std::cos(a), high - 0.12f}, {0.03f, 0.02f, 0.03f}, brass, 0.0f, a);
        }
        for (int k = 0; k < GW_LEGS; ++k) { // Sockets of the legs
            const float a = 2.0f * kPi / 3.0f * static_cast<float>(k);
            m.add_box({-0.80f * std::sin(a), 0.80f * std::cos(a), -0.80f}, {0.19f, 0.19f, 0.17f}, steel, 0.0f, a);
        }
        for (const float s : {-1.0f, 1.0f}) { // A winding wheel on each side
            const Vec3 hub{s * 1.0f, 0, 0.0f};
            for (int k = 0; k < 8; ++k) {
                const float a = kPi / 4.0f * static_cast<float>(k), b = a + kPi / 4.0f;
                const Vec3 u{0, std::cos(a) * 0.40f, std::sin(a) * 0.40f}, v{0, std::cos(b) * 0.40f, std::sin(b) * 0.40f}, out{0.10f * s, 0, 0};
                timber(m, hub + out + u, hub + out + v, 0.04f, brass);
                if (k & 1) timber(m, hub, hub + out + u, 0.028f, steel);
            }
        }
        break;
    }
    case kWalkerPlate: // The frame on its back
        ring(m, -1.035f, 0.0f, 0.67f, 24, {0.10f, 0.09f, 0.11f});
        ring(m, -1.045f, 0.65f, 0.80f, 24, brass);
        for (int k = 0; k < 24; ++k) { // Closes it to the canvas
            const float a = 2.0f * kPi * static_cast<float>(k) / 24.0f, b = 2.0f * kPi * static_cast<float>(k + 1) / 24.0f;
            const Vec3 u{0.80f * std::cos(a), 0, 0.80f * std::sin(a)}, v{0.80f * std::cos(b), 0, 0.80f * std::sin(b)};
            m.add_quad(u + Vec3{0, -0.55f, 0}, v + Vec3{0, -0.55f, 0}, v + Vec3{0, -1.045f, 0}, u + Vec3{0, -1.045f, 0}, k & 1 ? wood : dark);
        }
        for (int k = 0; k < 8; ++k) {
            const float a = kPi / 4.0f * static_cast<float>(k);
            m.add_box({0.725f * std::cos(a), -1.055f, 0.725f * std::sin(a)}, {0.035f, 0.03f, 0.035f}, steel);
        }
        break;
    case kWalkerBoom: // Turns on the roof
        timber(m, {0, 0, -0.10f}, {0, 0, 0.34f}, 0.06f, steel);
        timber(m, {0, 0.35f, 0.24f}, {0, -1.50f, 0.36f}, 0.05f, dark);
        timber(m, {0, -1.45f, 0.36f}, {0, -1.45f, 0.18f}, 0.018f, steel);
        m.add_box({0, 0.42f, 0.23f}, {0.12f, 0.12f, 0.10f}, brass); // A weight at the other end
        break;
    case kWalkerThigh: { // Down to the brass sleeve that the shin slides in
        const float beam[3][2] = {{0.95f, 0.0f}, {0.86f, 0.62f}, {0.86f, 0.64f}}, sleeve[4][2] = {{0.86f, 0.62f}, {1.22f, 0.63f}, {1.22f, 0.94f}, {0.80f, 1.0f}};
        turned(m, {}, beam, 3, 8, wood, dark);
        turned(m, {}, sleeve, 4, 8, brass, brass * 0.88f);
        for (const float z : {0.16f, 0.40f}) { // Ropes wound round it
            const float coil[4][2] = {{0.85f, z}, {1.12f, z + 0.01f}, {1.12f, z + 0.06f}, {0.85f, z + 0.07f}};
            turned(m, {}, coil, 4, 8, rope, rope * 0.8f);
        }
        break;
    }
    case kWalkerShin: {
        const float beam[3][2] = {{0.72f, 0.0f}, {0.80f, 0.5f}, {1.0f, 1.0f}};
        turned(m, {}, beam, 3, 8, wood * 0.92f, dark);
        for (const float z : {0.30f, 0.58f, 0.86f}) {
            const float iron[4][2] = {{0.80f, z}, {1.10f, z}, {1.10f, z + 0.025f}, {0.80f, z + 0.025f}};
            turned(m, {}, iron, 4, 8, steel, steel);
        }
        break;
    }
    case kWalkerKnee: {
        const float ball[7][2] = {{0.0f, -1.7f}, {1.0f, -1.4f}, {1.6f, -0.7f}, {1.7f, 0.0f}, {1.6f, 0.7f}, {1.0f, 1.4f}, {0.0f, 1.7f}};
        turned(m, {}, ball, 7, 10, brass, steel);
        break;
    }
    case kWalkerBand: { // White: it takes its colour from its state
        const float band[4][2] = {{1.6f, -0.40f}, {1.95f, -0.34f}, {1.95f, 0.34f}, {1.6f, 0.40f}};
        turned(m, {}, band, 4, 12, {1, 1, 1}, {0.7f, 0.7f, 0.7f});
        break;
    }
    case kWalkerFoot: { // A wide wooden hoof with an iron rim, 1 = its radius for contact
        const float pad[6][2] = {{1.25f, 0.0f}, {1.30f, 0.10f}, {1.30f, 0.42f}, {1.10f, 0.62f}, {0.62f, 1.15f}, {0.0f, 1.25f}};
        turned(m, {}, pad, 3, 10, steel, steel * 0.85f);
        turned(m, {}, pad + 2, 4, 10, wood, dark);
        break;
    }
    default: break;
    }
}

void GearDummies::start() {
    on = true;
    if (walkers) tw_restart(&run, walker);
    else if (chase) ch_restart(&run, this);
    else if (carts) tc_restart(&run, cart);
    else pd_restart(&run);
    std::fill(cart_news_, cart_news_ + TC_COUNT, 0);
    std::fill(walker_news_, walker_news_ + TW_COUNT, 0);
    std::fill(boom_, boom_ + TW_COUNT, 0.0f);
    for (Machine& m : machine_) m = {};
    news_.clear();
    hits = bounces = 0;
    last = {};
    preset_ = -1;
    auto_ = aimed_ = false;
    pause_ = 0.0f;
    cut();
}

void GearDummies::stop() {
    carts = chase = walkers = false;
    start();
    on = false;
}

void GearDummies::cut() {
    gs_reset(&slash);
    spark_.clear();
    trail_.clear();
    ring_.clear();
    shake_ = {};
    swing_ = 9.0f;
    began_ = false;
}

float GearDummies::flight_time(float dt) {
    if (!on || pause_ <= 0.0f) return dt;
    const float held = std::min(pause_, dt);
    pause_ -= held;
    return dt - 0.92f * held;
}

bool GearDummies::raycast(Vec3 from, Vec3 dir, float max_dist, float& distance, Vec3& normal) const {
    const Local o = to_local(from - origin), d = to_local(dir);
    bool hit = false;
    for (int i = 0; i < PD_COUNT && !carts && !walkers; ++i) { // Hooks find carts and walkers by holds()
        float n[3];
        const float t = run.target[i].health > 0.0f ? pd_ray(&pd_spots[i], o.v, d.v, max_dist, n) : -1.0f;
        if (t < 0.0f) continue;
        hit = true;
        max_dist = distance = t;
        normal = to_vec(n);
    }
    return hit;
}

Vec3 GearDummies::lead(Vec3 body, mg_state_t& s, float dt) const {
    const Vec3  was = to_vec(s.vel);
    const Local at = to_local(body - origin);
    Vec3 out{};
    for (int i = 0; i < count(); ++i) {
        if (run.target[i].health <= 0.0f) continue;
        if (walkers) {
            float dir[3];
            gw_lead_round(&tw_specs[i], &walker[i], at.v, s.vel, dt);
            const float over = gw_overlap(&tw_specs[i], &walker[i], at.v, dir);
            if (over > 0.0f) out = out + to_vec(dir) * std::min(over / dt, 12.0f);
            continue;
        }
        if (chase) {
            float dir[3];
            ch_lead_round(i, &cart[i], at.v, s.vel, dt);
            const float over = ch_overlap(i, &cart[i], at.v, dir);
            if (over > 0.0f) out = out + to_vec(dir) * std::min(over / dt, 12.0f);
            continue;
        }
        const pd_spot_t where = spot(i);
        if (carts) tc_lead_round(i, &cart[i], at.v, s.vel, dt);
        else if (machine_aim) tc_lead(&where, Local{}.v, at.v, s.vel, dt); // Pulled toward them: no hard bump
        else pd_lead_round(&where, at.v, s.vel, dt);
        float dir[3];
        const float over = pd_overlap(&where, at.v, dir);
        if (over > 0.0f) out = out + to_vec(dir) * std::min(over / dt, 12.0f);
    }
    return out + to_vec(s.vel) - was;
}

float GearDummies::open_view(Vec3 from, Vec3 dir, float len) const {
    const Local o = to_local(from - origin), d = to_local(dir);
    for (int i = 0; i < TW_COUNT && on && walkers; ++i) {
        const gw_walker_t& w = walker[i];
        const float r = tw_specs[i].size, out = std::hypot(o.v[0] - w.body[0], o.v[1] - w.body[1]);
        float n[3];
        if (out < 1.05f * r || out > 1.05f * r + len) continue; // Under it or over it: nothing helps
        const float t = pd_ray_cylinder(o.v, d.v, w.body[0], w.body[1], w.body[2] - 1.3f * r, w.body[2] + 1.45f * r, 1.05f * r, n);
        if (t >= 0.0f) len = std::min(len, t);
    }
    return len;
}

gm_traffic_t GearDummies::holds() {
    int n = 0;
    for (int i = 0; i < TW_COUNT && on && walkers; ++i) {
        if (run.target[i].health <= 0.0f) continue;
        const int from = n;
        n += tw_holds(i, &walker[i], &hold_[n]);
        for (int k = from; k < n; ++k) {
            hold_[k].pos[0] += origin.x;
            hold_[k].pos[1] += origin.y;
            hold_[k].pos[2] += origin.z;
        }
    }
    for (int i = 0; i < count() && on && !walkers && (carts || machine_aim); ++i) {
        if (run.target[i].health <= 0.0f) continue;
        gm_vehicle_t& v = hold_[n++];
        v = carts ? tc_hold_of(&cart_spec(i), i, &cart[i]) : tc_hold_still(i);
        v.pos[0] += origin.x;
        v.pos[1] += origin.y;
        v.pos[2] += origin.z;
    }
    holds_ = n;
    return {hold_, n};
}

float GearDummies::best_time() const { return preset_ >= 0 ? records()[auto_][preset_] : 0.0f; }

std::string GearDummies::step(bool pressed, Vec3 body, const mg_state_t& s, bool left_start, const mg_params_t& p, mg_preset_id_t preset, bool automatic, bool counts, float dt, Sight sees, void* sees_ctx, bool towed) {
    if (!run.started) { // Whatever is chosen before the clock runs is what counts
        preset_ = preset;
        params_ = p;
        auto_   = automatic;
        aimed_  = machine_aim && !automatic; // Automatic hooks do not use it
    } else if (!run.done) {
        if (preset != preset_ || std::memcmp(&params_, &p, sizeof p) != 0) preset_ = -2;
        auto_ = auto_ || automatic;
        aimed_ = aimed_ || (machine_aim && !automatic);
    }
    gs_params_t g;
    gs_params_default(&g);
    g.full_speed = std::min(g.full_speed, 0.62f * p.top_speed); // One good hit is enough with every preset
    const Local at = to_local(body - origin);
    if (chase) ch_step(&run, this, at.v, towed, sees, sees_ctx, dt, cart_news_);
    else if (carts) tc_step(&run, cart, at.v, sees, sees_ctx, dt, cart_news_);
    if (walkers) tw_step(&run, walker, at.v, sees, sees_ctx, dt, walker_news_);
    gs_hit_t  hit[4];
    gw_spot_t met[4] = {};
    const int n = walkers ? tw_slash(&g, &slash, pressed, at.v, s.vel, &run, walker, dt, hit, met, 4) : gs_step(&g, &slash, pressed, at.v, s.vel, run.target, PD_COUNT, dt, hit, 4);
    vel_ = to_vec(s.vel);
    if (slash.began) {
        ++run.slashes;
        began_ = true;
    }
    const bool finished = pd_update(&run, left_start, dt) != 0;
    char text[96] = "";
    for (int i = 0; i < n; ++i) {
        last = hit[i];
        const bool knee = walkers && met[i] == GW_KNEE;
        news_.push_back({hit[i], knee});
        if (chase) ch_hit(this, &hit[i], s.vel);
        else if (carts) tc_hit(cart, &hit[i], s.vel);
        if (knee) {
            ++hits; // It takes no health, but it is what brings the plate down
            if (hit_pause) pause_ = kPause;
            std::snprintf(text, sizeof text, "To its knees! Now the glowing plate");
            continue;
        }
        if (hit[i].kind == GS_BOUNCE) {
            ++bounces;
            std::snprintf(text, sizeof text, walkers && walker[hit[i].target].mood == GW_KNEEL ? "It bounced off. The glowing plate is on its back" : walkers ? "It bounced off the shield, and it sways. Get behind it, or slash a knee" : carts ? "It bounced off, and the cart is rattled. Now get behind it" : "It bounced off. Only the glowing plate on the back counts");
            continue;
        }
        ++hits;
        if (hit_pause) pause_ = kPause;
        if (hit[i].down) std::snprintf(text, sizeof text, "Down! %d left", run.left);
        else if (walkers) std::snprintf(text, sizeof text, "The plate cracks, %.0f%% left. Once more when it kneels", std::max(1.0f, 100.0f * health(hit[i].target)));
        else std::snprintf(text, sizeof text, "Hit for %.0f%%, %.0f%% left. Faster hits harder", 100.0f * hit[i].damage, std::max(1.0f, 100.0f * health(hit[i].target)));
    }
    if (finished) {
        const bool valid = counts && preset_ >= 0;
        float* record = valid ? &(chase ? best_chase[aimed_] : walkers ? best_walkers[aimed_] : aimed_ ? best_aimed[carts] : carts ? best_carts : best)[auto_][preset_] : nullptr;
        const bool better = record && (*record <= 0.0f || run.time < *record);
        if (better) *record = run.time;
        std::snprintf(text, sizeof text, better ? "All down in %.1f s, your best%s" : "All down in %.1f s", run.time, aimed_ ? " with machine aim" : "");
    }
    return text;
}

void GearDummies::burst(Vec3 at, Vec3 way, int count, float speed, Vec3 color, float glow) {
    for (int i = 0; i < count && spark_.size() < 70; ++i) {
        const Vec3 d{rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f)};
        spark_.push_back({at + d * 0.2f, d * speed + way * rnd(0.2f, 0.9f), color * rnd(0.8f, 1.0f), 0.0f, rnd(0.25f, 0.65f), rnd(0.05f, 0.13f), glow});
    }
}

Vec3 GearDummies::weak_spot(int i) const { return origin + to_vec(run.target[i].weak); }

int GearDummies::nearest(Vec3 body) const {
    int   found = -1;
    float least = 1e9f;
    for (int i = 0; i < count(); ++i) {
        const float d = length(weak_spot(i) - body);
        if (run.target[i].health > 0.0f && d < least) { least = d; found = i; }
    }
    return found;
}

void GearDummies::animate(Vec3 body, float yaw, const ga_state_t* shown, RopeSound& sound, float dt) {
    clock_ += dt;
    swing_ += dt;
    if (began_) {
        sound.play(RopeSound::Kind::Slash, std::min(1.0f, length(vel_) / 40.0f));
        swing_ = 0.0f;
        back_  = !back_;
        began_ = false;
    }
    for (const auto& [h, knee] : news_) {
        Machine&   m  = machine_[h.target];
        const Vec3 at = origin + to_vec(h.at), out = to_vec(run.target[h.target].out);
        const Vec3 flat{vel_.x, vel_.y, 0.0f};
        m.way = length(flat) > 1.0f ? normalize(flat) : out * -1.0f;
        if (knee) {
            const Vec3 side = normalize(at - origin - to_vec(run.target[h.target].a) + Vec3{0.01f, 0, 0});
            sound.play(RopeSound::Kind::Hit, 0.6f);
            burst(at, vel_ * 0.35f, 16, 7.0f, kDummyRose, 1.0f);
            burst(at, vel_ * 0.3f, 10, 5.0f, {0.78f, 0.66f, 0.44f}, 0.2f); // Ends of rope
            ring_.push_back({at, normalize(Vec3{side.x, side.y, 0.0f}), 0.0f, 1.6f});
            shake_ = shake_ + normalize(vel_ + Vec3{0, 0, 0.01f}) * 0.12f;
        } else if (h.kind == GS_WEAK) {
            const float hard = std::clamp(h.damage, 0.15f, 1.0f);
            sound.play(RopeSound::Kind::Hit, hard);
            burst(at, vel_ * 0.35f + out * 4.0f, 8 + static_cast<int>(18.0f * hard), 5.0f + 6.0f * hard, kDummyRose, 1.0f);
            burst(at, vel_ * 0.5f, 4 + static_cast<int>(10.0f * hard), 4.0f, {1.0f, 0.86f, 0.45f}, 1.0f);
            ring_.push_back({weak_spot(h.target), out, 0.0f, (0.5f + hard) * spot(h.target).size});
            m.flash = 1.0f;
            m.tilt_speed += (1.5f + 2.5f * hard) * (carts ? 1.4f : 1.0f);
            shake_ = shake_ + normalize(vel_ + Vec3{0, 0, 0.01f}) * (0.06f + 0.16f * hard);
            if (h.down) {
                m.down = true;
                m.spin = (back_ ? 1.0f : -1.0f) * (3.0f + 5.0f * hard);
            }
        } else {
            sound.play(RopeSound::Kind::Bounce, 1.0f);
            burst(at, vel_ * 0.15f, 9, 5.0f, {0.62f, 0.64f, 0.68f}, 0.25f);
            m.tilt_speed += carts ? 1.8f : 0.9f;
            shake_ = shake_ - normalize(vel_ + Vec3{0, 0, 0.01f}) * 0.05f;
        }
    }
    news_.clear();
    shake_ = shake_ * std::exp(-14.0f * dt);
    if (carts) animate_carts(body, sound);
    if (walkers) animate_walkers(body, sound, dt);

    for (int i = 0; i < count(); ++i) { // They wobble, and fall
        Machine& m = machine_[i];
        const pd_spot_t& spot = pd_spots[i];
        m.flash = std::max(0.0f, m.flash - 5.0f * dt);
        for (float left = dt; left > 0.0f; left -= 0.01f) {
            const float h = std::min(left, 0.01f), rest = m.landed ? 0.16f : 0.0f;
            m.tilt_speed += ((rest - m.tilt) * 130.0f - m.tilt_speed * 5.0f) * h;
            m.tilt = std::clamp(m.tilt + m.tilt_speed * h, -0.3f, 0.3f);
        }
        if (!m.down || m.landed || carts || walkers) continue; // Those go down by themselves, in gear_cart.c and gear_walker.c
        const float low = spot.height - (PD_LONG + 0.32f) * spot.size;
        m.fall += 20.0f * dt;
        m.drop += m.fall * dt;
        m.turn += m.spin * dt;
        if (m.drop < low) continue;
        m.drop = low;
        m.landed = true;
        m.tilt_speed += 1.6f;
        const Vec3  foot = origin + to_vec(spot.foot);
        sound.play(RopeSound::Kind::Topple, std::clamp(1.15f - length(foot - body) / 130.0f, 0.12f, 1.0f));
        burst(foot + Vec3{0, 0, 0.5f}, {0, 0, 3.0f}, 26, 2.6f * spot.size, {0.72f, 0.66f, 0.55f}, 0.1f);
    }

    for (Spark& s : spark_) {
        s.age += dt;
        s.vel = s.vel * std::exp(-1.8f * dt) - Vec3{0, 0, 9.0f * dt};
        s.pos = s.pos + s.vel * dt;
    }
    std::erase_if(spark_, [](const Spark& s) { return s.age >= s.life; });
    for (Ring& r : ring_) r.age += dt;
    std::erase_if(ring_, [](const Ring& r) { return r.age >= 0.3f; });

    // The trail goes along with the body: the way through the air alone would be a line of ten metres
    for (Trail& t : trail_) t.age += dt;
    std::erase_if(trail_, [](const Trail& t) { return t.age >= kTrail; });
    if (shown) {
        if (shown->blade > 0.3f && swing_ < 0.35f) trail_.push_back({to_vec(shown->blade_hand) - body, to_vec(shown->blade_tip) - body, 0.0f});
    } else if (swing_ < kSwing) {
        const float a = (swing_ / kSwing * 2.6f - 1.3f) * (back_ ? 1.0f : -1.0f) + yaw;
        const Vec3  d{-std::sin(a), std::cos(a), -0.12f};
        trail_.push_back({d * 0.8f, d * 1.8f, 0.0f});
    }
}

void GearDummies::animate_carts(Vec3 body, RopeSound& sound) {
    for (int i = 0; i < TC_COUNT; ++i) {
        const int  said = cart_news_[i];
        const gc_spec_t& spec = cart_spec(i);
        const Vec3 foot = origin + to_vec(cart[i].pos), top = foot + Vec3{0, 0, spec.height + PD_LONG * spec.size};
        const float near_by = std::clamp(1.15f - length(top - body) / 90.0f, 0.1f, 1.0f);
        cart_news_[i] = 0;
        if (said & GC_EVENT_SIGN) {
            sound.play(RopeSound::Kind::Notice, near_by);
            burst(top + Vec3{0, 0, 1.0f}, {0, 0, 5.0f}, 12, 5.0f, kLampSign, 1.0f);
            machine_[i].tilt_speed += 0.7f; // It starts
        }
        if (said & GC_EVENT_REST) sound.play(RopeSound::Kind::Ease, near_by);
        if (said & GC_EVENT_LANDED) {
            const Vec3 at = foot + Vec3{cart[i].fall_way[0], cart[i].fall_way[1], 0.0f} * (spec.height * 0.95f) + Vec3{0, 0, 0.5f};
            sound.play(RopeSound::Kind::Topple, std::clamp(1.15f - length(at - body) / 130.0f, 0.12f, 1.0f));
            burst(at, {0, 0, 3.0f}, 26, 2.6f * spec.size, {0.72f, 0.66f, 0.55f}, 0.1f);
        }
        if (chase && !machine_[i].landed && cart[i].mood == GC_DOWN && cart[i].time > CH_CLEAR - kClear) { // The lane has to be free for the others
            machine_[i].landed = true;
            burst(foot + Vec3{cart[i].fall_way[0], cart[i].fall_way[1], 0.0f} * (0.5f * spec.height) + Vec3{0, 0, 0.4f}, {0, 0, 2.0f}, 24, 2.2f * spec.size, {0.72f, 0.66f, 0.55f}, 0.1f);
        }
    }
}

void GearDummies::animate_walkers(Vec3 body, RopeSound& sound, float dt) {
    const Vec3 dust{0.72f, 0.66f, 0.55f};
    for (int i = 0; i < TW_COUNT; ++i) {
        const int  said = walker_news_[i];
        const gw_walker_t& w = walker[i];
        const float r = tw_specs[i].size;
        const Vec3 mid = origin + to_vec(w.body);
        const auto near_by = [&](Vec3 at, float far) { return std::clamp(1.1f - length(at - body) / far, 0.0f, 1.0f); };
        walker_news_[i] = 0;
        const float want = w.mood == GW_DOWN || w.mood == GW_KNEEL ? 0.0f : 1.1f * static_cast<float>(w.side);
        boom_[i] += (want - boom_[i]) * (1.0f - std::exp(-5.0f * dt));
        for (int k = 0; k < GW_LEGS; ++k) { // Every step is felt close by
            if (!(said & (GW_EVENT_STEP << k))) continue;
            const Vec3  foot = origin + to_vec(w.foot[k]);
            const float loud = near_by(foot, 85.0f);
            if (loud <= 0.05f) continue;
            sound.play(RopeSound::Kind::Stomp, loud);
            burst(foot + Vec3{0, 0, 0.4f}, {0, 0, 1.0f}, 3 + static_cast<int>(6.0f * loud), 1.6f * r, dust, 0.1f);
            shake_ = shake_ - Vec3{0, 0, 0.10f * near_by(foot, 40.0f)};
        }
        if (said & GW_EVENT_SIGN) {
            sound.play(RopeSound::Kind::Notice, std::max(0.1f, near_by(mid, 90.0f)));
            burst(mid + Vec3{0, 0, 1.9f * r}, {0, 0, 5.0f}, 14, 6.0f, kLampSign, 1.0f);
        }
        if (said & GW_EVENT_REST) sound.play(RopeSound::Kind::Ease, std::max(0.1f, near_by(mid, 90.0f)));
        if (said & (GW_EVENT_KNELT | GW_EVENT_LANDED)) {
            const bool  down = (said & GW_EVENT_LANDED) != 0;
            const float loud = std::max(0.15f, near_by(mid, 140.0f));
            sound.play(RopeSound::Kind::Topple, down ? loud : 0.7f * loud);
            sound.play(RopeSound::Kind::Stomp, loud);
            for (int k = 0; k < GW_LEGS; ++k) burst(origin + to_vec(w.foot[k]) + Vec3{0, 0, 0.5f}, {0, 0, 2.0f}, down ? 9 : 5, 2.2f * r, dust, 0.1f);
            if (down) burst({mid.x, mid.y, origin.z + 0.6f}, {0, 0, 4.0f}, 24, 3.0f * r, dust, 0.1f);
            shake_ = shake_ - Vec3{0, 0, (down ? 0.30f : 0.16f) * near_by(mid, 70.0f)};
        }
    }
}

// Its state shows in the lantern, in the light above it that is seen over the roofs, and in what the drum does
void GearDummies::draw_cart(int i, Vec3 body, std::vector<RenderProp>& props, std::vector<OrientedBeam>& beams) const {
    const gc_spec_t& spec = cart_spec(i);
    const gc_cart_t& c = cart[i];
    if (chase && ch_gone(&c)) return;
    const Machine&   m = machine_[i];
    const float r = spec.size, sunk = chase && c.mood == GC_DOWN ? std::max(0.0f, (c.time - CH_CLEAR) / kClear + 1.0f) : 0.0f;
    const Vec3  foot = origin + to_vec(c.pos) - Vec3{0, 0, 2.6f * r * sunk * sunk}, one{1, 1, 1};
    const Mat4  big = mat4_scale({r, r, r});
    auto leaning = [](Vec3 way, float angle) {
        const float a = std::atan2(-way.x, way.y);
        return mat4_mul(mat4_rot_z(a), mat4_mul(mat4_rot_x(-angle), mat4_rot_z(-a)));
    };
    const Mat4 root = mat4_mul(mat4_translate(foot), leaning({c.fall_way[0], c.fall_way[1] + (c.fall > 0.0f ? 0.0f : 1.0f), 0.0f}, c.fall));
    const Mat4 wagon = mat4_mul(root, mat4_mul(mat4_rot_z(c.heading), big));
    props.push_back({kDummyWagon, wagon, one, 0.0f});
    for (int k = 0; k < 4; ++k)
        props.push_back({kDummyWheel, mat4_mul(wagon, mat4_mul(mat4_translate({k & 1 ? 0.92f : -0.92f, k & 2 ? 1.0f : -1.0f, kWheel}), mat4_rot_x(-std::fmod(c.along / (kWheel * r), 2.0f * kPi)))), one, 0.0f});
    props.push_back({kDummyMast, mat4_mul(root, mat4_scale({r, r, spec.height + PD_LONG * r})), one, 0.0f});

    const bool  stands = run.target[i].health > 0.0f, dazed = c.mood == GC_DAZED;
    const float sway = m.tilt + (dazed ? 0.10f * std::sin(clock_ * 9.0f) * std::min(1.0f, -c.time) : 0.0f);
    const Mat4  drum = mat4_mul(root, mat4_mul(mat4_translate({0, 0, spec.height}), mat4_mul(leaning(m.way, sway), mat4_mul(mat4_rot_z(c.yaw), big))));
    props.push_back({kDummyDrum, drum, stands ? one : Vec3{0.62f, 0.60f, 0.58f}, 0.35f * m.flash});
    const float pulse = 0.5f + 0.5f * std::sin(clock_ * 4.0f), size = (stands ? 0.5f + 0.5f * health(i) : 0.5f) * spec.plate / PD_DISC;
    const Vec3  plate = stands ? kDummyRose * (0.82f + 0.18f * pulse) : Vec3{0.16f, 0.13f, 0.15f};
    props.push_back({kDummyPlate, mat4_mul(drum, mat4_mul(mat4_translate({0, -1.05f, 0}), mat4_scale({size, 1.0f, size}))), plate + (one - plate) * m.flash, stands || m.flash > 0.0f ? 1.0f : 0.0f});

    const Light l = light_of(c.mood, c.time, spec.sign, c.mood == GC_REST || dazed);
    Vec3 color = l.color;
    const float lamp = l.lamp, light = l.light;
    if (!stands) color = {0.2f, 0.18f, 0.2f};
    props.push_back({kDummyLamp, mat4_mul(drum, mat4_mul(mat4_translate({0, -1.70f, PD_LONG + 0.16f}), mat4_scale({lamp, lamp, lamp}))), color, stands ? 1.0f : 0.0f});
    if (!stands) return;
    const Vec3  top = foot + Vec3{0, 0, spec.height + (PD_LONG + 0.7f) * r};
    const float far = length(top - body);
    beams.push_back({top, top + Vec3{0, 0, 70.0f}, (0.03f + 0.0016f * far) * light, color, 1.0f});
    if (l.flare > 0.0f) star(foot + Vec3{std::sin(c.yaw), -std::cos(c.yaw), 0.0f} * (1.70f * r) + Vec3{0, 0, spec.height + (PD_LONG + 0.16f) * r}, body, r, l.flare, color, beams);
}

// The big sibling: the same lights, on three legs. The lantern swings to the side it turns to
void GearDummies::draw_walker(int i, Vec3 body, std::vector<RenderProp>& props, std::vector<OrientedBeam>& beams) const {
    const gw_spec_t&   spec = tw_specs[i];
    const gw_walker_t& w = walker[i];
    const Machine&     m = machine_[i];
    const float r = spec.size, pulse = 0.5f + 0.5f * std::sin(clock_ * 4.0f);
    const bool  stands = run.target[i].health > 0.0f, kneels = w.mood == GW_KNEEL || w.low > 0.0f;
    const Vec3  one{1, 1, 1}, wood = stands ? one : Vec3{0.62f, 0.60f, 0.58f}, mid = origin + to_vec(w.body);
    const float sway = 0.25f * m.tilt + (w.mood == GW_DAZED ? 0.045f * std::sin(w.time * 7.0f) * std::max(0.0f, 1.6f - w.time) : 0.0f);
    const Mat4  hull = mat4_mul(mat4_translate(mid), mat4_mul(mat4_rot_z(w.yaw), mat4_mul(mat4_rot_x(-w.tilt), mat4_mul(mat4_rot_y(sway), mat4_scale({r, r, r})))));
    props.push_back({kWalkerBody, hull, wood, 0.25f * m.flash});
    const float size = (stands ? 0.55f + 0.45f * health(i) : 0.5f) * spec.plate / PD_DISC;
    const Vec3  plate = stands ? kDummyRose * (0.82f + 0.18f * pulse) : Vec3{0.16f, 0.13f, 0.15f};
    props.push_back({kWalkerPlate, hull, wood, 0.0f});
    props.push_back({kDummyPlate, mat4_mul(hull, mat4_mul(mat4_translate({0, -1.05f, 0}), mat4_scale({size, 1.0f, size}))), plate + (one - plate) * m.flash, stands || m.flash > 0.0f ? 1.0f : 0.0f});

    for (int k = 0; k < GW_LEGS; ++k) {
        const Vec3  hip = origin + to_vec(w.hip[k]), knee = origin + to_vec(w.knee[k]), foot = origin + to_vec(w.foot[k]);
        const float leg = GW_LEG * r;
        props.push_back({kWalkerThigh, along(hip, knee, leg), wood, 0.0f});
        props.push_back({kWalkerShin, along(knee, foot, leg), wood, 0.0f});
        props.push_back({kWalkerKnee, along(knee, knee + normalize(hip - foot) * leg, leg), wood, 0.0f});
        const bool cut = stands && !kneels; // A knee can be slashed: it glows like everything that can
        props.push_back({kWalkerBand, along(knee, knee + normalize(hip - foot) * leg, leg), cut ? kDummyRose * (0.7f + 0.2f * pulse) : Vec3{0.30f, 0.22f, 0.22f}, cut ? 0.9f : 0.0f});
        props.push_back({kWalkerFoot, mat4_mul(mat4_translate(foot), mat4_mul(mat4_rot_z(w.yaw), mat4_scale({GW_FOOT * r, GW_FOOT * r, GW_FOOT * r}))), wood, 0.0f});
    }

    const Light l = light_of(w.mood, w.time, spec.sign, w.mood >= GW_REST);
    const Vec3  color = stands ? l.color : Vec3{0.2f, 0.18f, 0.2f};
    const Mat4  boom = mat4_mul(hull, mat4_mul(mat4_translate({0, 0, 1.45f}), mat4_rot_z(boom_[i])));
    props.push_back({kWalkerBoom, boom, wood, 0.0f});
    const Mat4 lamp = mat4_mul(boom, mat4_mul(mat4_translate({0, -1.45f, 0.10f}), mat4_scale({l.lamp, l.lamp, l.lamp})));
    props.push_back({kDummyLamp, lamp, color, stands ? 1.0f : 0.0f});
    if (!stands) return;
    const Vec3 top = mid + Vec3{0, 0, 1.8f * r}, at{lamp.m[12], lamp.m[13], lamp.m[14]};
    beams.push_back({top, top + Vec3{0, 0, 70.0f}, (0.03f + 0.0016f * length(top - body)) * l.light, color, 1.0f});
    if (l.flare > 0.0f) star(at, body, r, l.flare, color, beams);
    if ((w.mood == GW_SIGN || w.mood == GW_GUARD) && w.side) { // Arrows round its roof, the way it is going to turn
        const float s = static_cast<float>(w.side), run_on = std::fmod(clock_ * 1.6f, 1.0f), wide = 0.03f * r + 0.0016f * length(mid - body);
        for (int k = 0; k < 9; ++k) {
            const float a = w.yaw + s * (2.0f * kPi / 9.0f) * (static_cast<float>(k) + run_on);
            const auto  rim = [&](float turn, float up) { return mid + Vec3{-std::sin(a + turn) * 1.32f * r, std::cos(a + turn) * 1.32f * r, (0.98f + up) * r}; };
            for (const float up : {-0.16f, 0.16f}) beams.push_back({rim(-0.14f * s, up), rim(0.06f * s, 0.0f), wide, color, 1.0f});
        }
    }
}

void GearDummies::draw(Vec3 body, std::vector<RenderProp>& props, std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams) const {
    if (!on) return;
    const float pulse = 0.5f + 0.5f * std::sin(clock_ * 4.0f);
    for (int i = 0; i < TW_COUNT && walkers; ++i) draw_walker(i, body, props, beams);
    for (int i = 0; i < TC_COUNT && carts; ++i) draw_cart(i, body, props, beams);
    for (int i = 0; i < PD_COUNT && !carts && !walkers; ++i) {
        const pd_spot_t& spot = pd_spots[i];
        const Machine&   m = machine_[i];
        const float r = spot.size;
        const Vec3  foot = origin + to_vec(spot.foot);
        const Vec3  one{1, 1, 1};
        props.push_back({kDummyBase, mat4_mul(mat4_translate(foot), mat4_mul(mat4_rot_z(spot.yaw), mat4_scale({r, r, r}))), one, 0.0f});
        props.push_back({kDummyMast, mat4_mul(mat4_translate(foot), mat4_scale({r, r, spot.height + PD_LONG * r})), one, 0.0f});
        // It leans the way it was hit, about its own middle
        const float lean = std::atan2(-m.way.x, m.way.y);
        const Mat4  tilt = mat4_mul(mat4_rot_z(lean), mat4_mul(mat4_rot_x(-m.tilt), mat4_rot_z(-lean)));
        const Mat4  drum = mat4_mul(mat4_translate(foot + Vec3{0, 0, spot.height - m.drop}), mat4_mul(tilt, mat4_mul(mat4_rot_z(spot.yaw + m.turn), mat4_scale({r, r, r}))));
        const float health = run.target[i].health;
        const bool  stands = health > 0.0f;
        props.push_back({kDummyDrum, drum, stands ? one : Vec3{0.62f, 0.60f, 0.58f}, 0.35f * m.flash});
        const float size = stands ? 0.5f + 0.5f * health : 0.5f;
        const Vec3  plate = stands ? kDummyRose * (0.82f + 0.18f * pulse) : Vec3{0.16f, 0.13f, 0.15f};
        props.push_back({kDummyPlate, mat4_mul(drum, mat4_mul(mat4_translate({0, -1.05f, 0}), mat4_scale({size, 1.0f, size}))), plate + (one - plate) * m.flash, stands || m.flash > 0.0f ? 1.0f : 0.0f});
        props.push_back({kDummyLamp, mat4_mul(drum, mat4_translate({0, -1.70f, PD_LONG + 0.16f})), stands ? kDummyRose : Vec3{0.2f, 0.18f, 0.2f}, stands ? 1.0f : 0.0f});
        if (stands) { // Seen over the roofs
            const Vec3 top = foot + Vec3{0, 0, spot.height + (PD_LONG + 0.7f) * r};
            const float far = length(top - body);
            beams.push_back({top, top + Vec3{0, 0, 70.0f}, 0.03f + 0.0016f * far, kDummyRose, 1.0f});
        }
    }
    for (const Ring& g : ring_) { // Runs outward from the plate
        const float t = g.age / 0.3f, r = g.size * (0.4f + 1.5f * t);
        const Vec3  side{g.out.y, -g.out.x, 0.0f}, up{0, 0, 1};
        Vec3 was{};
        for (int k = 0; k <= 14; ++k) {
            const float a = 2.0f * kPi * static_cast<float>(k) / 14.0f;
            const Vec3  at = g.at + g.out * 0.3f + side * (r * std::cos(a)) + up * (r * std::sin(a));
            if (k) beams.push_back({was, at, 0.10f * (1.0f - t) * g.size * 0.4f + 0.01f, {1.0f, 0.75f, 0.85f}, 1.0f});
            was = at;
        }
    }
    for (const Spark& s : spark_) {
        const float size = s.size * (1.0f - 0.8f * s.age / s.life);
        boxes.push_back({s.pos, {size, size, size}, s.age * 9.0f, s.color, s.glow});
    }
    for (size_t i = 1; i < trail_.size(); ++i) {
        const Trail &a = trail_[i - 1], &b = trail_[i];
        const float  k = 1.0f - a.age / kTrail;
        for (const float along : {0.45f, 0.75f, 1.0f}) {
            const Vec3 from = body + a.hand + (a.tip - a.hand) * along, to = body + b.hand + (b.tip - b.hand) * along;
            beams.push_back({from, to, 0.05f * k * along, Vec3{1.0f, 0.96f, 0.84f} * (0.5f + 0.5f * k), 1.0f});
        }
    }
}

} // namespace sb
