#include "gear_dummies.h"

#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sb {

namespace {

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
    default: break;
    }
}

void GearDummies::start() {
    on = true;
    pd_restart(&run);
    for (Machine& m : machine_) m = {};
    news_.clear();
    hits = bounces = 0;
    last = {};
    preset_ = -1;
    auto_ = false;
    pause_ = 0.0f;
    cut();
}

void GearDummies::stop() {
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
    for (int i = 0; i < PD_COUNT; ++i) {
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
    for (int i = 0; i < PD_COUNT; ++i) {
        if (run.target[i].health <= 0.0f) continue;
        pd_lead_round(&pd_spots[i], at.v, s.vel, dt);
        float dir[3];
        const float over = pd_overlap(&pd_spots[i], at.v, dir);
        if (over > 0.0f) out = out + to_vec(dir) * std::min(over / dt, 12.0f);
    }
    return out + to_vec(s.vel) - was;
}

float GearDummies::best_time() const { return preset_ >= 0 ? best[auto_][preset_] : 0.0f; }

std::string GearDummies::step(bool pressed, Vec3 body, const mg_state_t& s, bool left_start, const mg_params_t& p, mg_preset_id_t preset, bool automatic, bool counts, float dt) {
    if (!run.started) { // Whatever is chosen before the clock runs is what counts
        preset_ = preset;
        params_ = p;
        auto_   = automatic;
    } else if (!run.done) {
        if (preset != preset_ || std::memcmp(&params_, &p, sizeof p) != 0) preset_ = -2;
        auto_ = auto_ || automatic;
    }
    gs_params_t g;
    gs_params_default(&g);
    g.full_speed = std::min(g.full_speed, 0.62f * p.top_speed); // One good hit is enough with every preset
    const Local at = to_local(body - origin);
    gs_hit_t hit[4];
    const int n = gs_step(&g, &slash, pressed, at.v, s.vel, run.target, PD_COUNT, dt, hit, 4);
    vel_ = to_vec(s.vel);
    if (slash.began) {
        ++run.slashes;
        began_ = true;
    }
    const bool finished = pd_update(&run, left_start, dt) != 0;
    char text[80] = "";
    for (int i = 0; i < n; ++i) {
        last = hit[i];
        news_.push_back(hit[i]);
        if (hit[i].kind == GS_BOUNCE) {
            ++bounces;
            std::snprintf(text, sizeof text, "It bounced off. Only the glowing plate on the back counts");
            continue;
        }
        ++hits;
        if (hit_pause) pause_ = kPause;
        if (hit[i].down) std::snprintf(text, sizeof text, "Down! %d left", run.left);
        else std::snprintf(text, sizeof text, "Hit for %.0f%%, %.0f%% left. Faster hits harder", 100.0f * hit[i].damage, std::max(1.0f, 100.0f * run.target[hit[i].target].health));
    }
    if (finished) {
        const bool valid = counts && preset_ >= 0;
        float* record = valid ? &best[auto_][preset_] : nullptr;
        const bool better = record && (*record <= 0.0f || run.time < *record);
        if (better) *record = run.time;
        std::snprintf(text, sizeof text, better ? "All down in %.1f s, your best" : "All down in %.1f s", run.time);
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
    for (int i = 0; i < PD_COUNT; ++i) {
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
    for (const gs_hit_t& h : news_) {
        Machine&   m  = machine_[h.target];
        const Vec3 at = origin + to_vec(h.at), out = to_vec(run.target[h.target].out);
        const Vec3 flat{vel_.x, vel_.y, 0.0f};
        m.way = length(flat) > 1.0f ? normalize(flat) : out * -1.0f;
        if (h.kind == GS_WEAK) {
            const float hard = std::clamp(h.damage, 0.15f, 1.0f);
            sound.play(RopeSound::Kind::Hit, hard);
            burst(at, vel_ * 0.35f + out * 4.0f, 8 + static_cast<int>(18.0f * hard), 5.0f + 6.0f * hard, kDummyRose, 1.0f);
            burst(at, vel_ * 0.5f, 4 + static_cast<int>(10.0f * hard), 4.0f, {1.0f, 0.86f, 0.45f}, 1.0f);
            ring_.push_back({weak_spot(h.target), out, 0.0f, (0.5f + hard) * pd_spots[h.target].size});
            m.flash = 1.0f;
            m.tilt_speed += 1.5f + 2.5f * hard;
            shake_ = shake_ + normalize(vel_ + Vec3{0, 0, 0.01f}) * (0.06f + 0.16f * hard);
            if (h.down) {
                m.down = true;
                m.spin = (back_ ? 1.0f : -1.0f) * (3.0f + 5.0f * hard);
            }
        } else {
            sound.play(RopeSound::Kind::Bounce, 1.0f);
            burst(at, vel_ * 0.15f, 9, 5.0f, {0.62f, 0.64f, 0.68f}, 0.25f);
            m.tilt_speed += 0.9f;
            shake_ = shake_ - normalize(vel_ + Vec3{0, 0, 0.01f}) * 0.05f;
        }
    }
    news_.clear();
    shake_ = shake_ * std::exp(-14.0f * dt);

    for (int i = 0; i < PD_COUNT; ++i) { // They wobble, and fall
        Machine& m = machine_[i];
        const pd_spot_t& spot = pd_spots[i];
        m.flash = std::max(0.0f, m.flash - 5.0f * dt);
        for (float left = dt; left > 0.0f; left -= 0.01f) {
            const float h = std::min(left, 0.01f), rest = m.landed ? 0.16f : 0.0f;
            m.tilt_speed += ((rest - m.tilt) * 130.0f - m.tilt_speed * 5.0f) * h;
            m.tilt = std::clamp(m.tilt + m.tilt_speed * h, -0.3f, 0.3f);
        }
        if (!m.down || m.landed) continue;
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

void GearDummies::draw(Vec3 body, std::vector<RenderProp>& props, std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams) const {
    if (!on) return;
    const float pulse = 0.5f + 0.5f * std::sin(clock_ * 4.0f);
    for (int i = 0; i < PD_COUNT; ++i) {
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
