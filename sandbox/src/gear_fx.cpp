#include "gear_fx.h"

#include "renderer.h"

#include <algorithm>
#include <cmath>

namespace sb {

namespace {

constexpr float  kRetractTime = 0.22f;
constexpr float  kStreakTime  = 0.26f;
constexpr size_t kMaxPuffs    = 120;

Vec3 to_vec(const float v[3]) { return {v[0], v[1], v[2]}; }

float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

void GearFx::reset() {
    puffs_.clear();
    streaks_.clear();
    cable_[0] = cable_[1] = {};
    kick_ = kick_vel_ = {};
    gas_debt_ = dust_debt_ = wind_debt_ = 0.0f;
    fresh_ = true;
}

void GearFx::dust(Vec3 at, Vec3 normal, Vec3 drift, int count, float speed) {
    if (!show_smoke) return;
    for (int i = 0; i < count && puffs_.size() < kMaxPuffs; ++i) {
        Vec3 d{rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f)};
        d = d - normal * dot(d, normal) * 0.7f; // Mostly along the surface
        const float shade = rnd(0.62f, 0.82f);
        puffs_.push_back({at + d * 0.2f, d * speed + normal * (speed * rnd(0.2f, 0.7f)) + drift * rnd(0.1f, 0.35f),
                          {shade, shade * 0.97f, shade * 0.90f}, 0.0f, rnd(0.25f, 0.6f), rnd(0.04f, 0.10f), 1.2f, 0.15f});
    }
}

// How the line hangs and hums. Only looks at the pull; the reel does not wait for it.
void GearFx::strain(Cable& c, const mg_hook_t& h, Vec3 hip, float dt) {
    const bool  held  = h.phase == MG_HOOK_ATTACHED;
    const bool  load  = held && (h.taut || h.reeling); // Reeling draws it tight too, although nothing stops the player at its end
    const float far   = length(to_vec(h.tip) - hip);
    const float hang  = held ? std::min(3.0f, std::sqrt(0.375f * std::max(0.0f, h.length) * std::max(0.0f, h.length - far)))
                             : std::min(1.4f, 0.045f * far); // It flies out a little loose: that is what the first pull takes up
    const float pull  = load ? std::max(0.0f, h.tension) / (std::max(0.0f, h.tension) + 22.0f) : 0.0f;
    const int   n     = std::max(1, static_cast<int>(std::ceil(dt / 0.004f)));
    const float t     = dt / static_cast<float>(n);
    for (int i = 0; i < n; ++i) {
        if (load) { // Fast at first, tight after 0.15 to 0.3 s: later with much slack, sooner with a hard pull
            if (c.loose > 0.0f) c.slack = c.sag;
            c.loose = 0.0f;
            const float slow = (0.045f + 0.045f * std::min(1.0f, c.slack / 2.5f)) * (1.0f - 0.35f * pull);
            c.sag = std::max(0.0f, c.sag * std::exp(-t / slow) - 0.12f * t);
        } else { // Comes back gently, and not at all between two quick pulls
            c.loose += t;
            const float rate = held ? 9.0f * smooth(0.05f, 0.30f, c.loose) : 14.0f;
            c.sag += (hang - c.sag) * (1.0f - std::exp(-rate * t));
        }
        const float was = c.strain;
        c.strain += (pull - c.strain) * (1.0f - std::exp(-(pull > c.strain ? 18.0f : 9.0f) * t));
        c.hum = std::min(1.0f, c.hum * std::exp(-7.0f * t) + 1.3f * std::max(0.0f, c.strain - was));
        c.phase = std::fmod(c.phase + (55.0f + 45.0f * c.strain) * t, 2.0f * kPi);
    }
    if (cable_life <= 0.0f) c.sag = 0.0f;
}

float GearFx::cable_quiver(int k) const {
    const Cable& c = cable_[k];
    return cable_life * (0.012f * c.strain + 0.085f * c.hum);
}

void GearFx::step(const mg_state_t& s, const Vec3 hip[2], Vec3 back, float top_speed, float dt) {
    if (!(dt > 0.0f)) return;
    const Vec3 feet = to_vec(s.pos), vel = to_vec(s.vel), wall = to_vec(s.wall_normal);
    const Vec3 body = feet + Vec3{0.0f, 0.0f, MG_BODY_HEIGHT};
    if (fresh_) back_was_ = back;
    fresh_ = false;

    for (int k = 0; k < 2; ++k) {
        const mg_hook_t& h = s.hook[k];
        Cable& c = cable_[k];
        c.age  += dt;
        c.back += dt;
        if (h.events & MG_HOOK_FIRED) c.sag = c.slack = c.loose = c.strain = c.hum = 0.0f;
        if (h.phase != MG_HOOK_READY) strain(c, h, hip[k], dt);
        if (h.events & MG_HOOK_FIRED) sound.play(RopeSound::Kind::Shoot, 1.0f);
        if (h.events & MG_HOOK_CAUGHT) {
            const Vec3 at = to_vec(h.anchor), n = to_vec(h.normal);
            c.age = 0.0f;
            sound.play(RopeSound::Kind::Catch, smooth(5.0f, 45.0f, s.speed));
            kick_vel_ = kick_vel_ + normalize(at - body) * 0.5f;
            dust(at, n, {}, 5, 2.0f);
            for (int i = 0; i < 5 && show_smoke && puffs_.size() < kMaxPuffs; ++i) { // Chips in the color of the hook
                const Vec3 d{rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f), rnd(-0.4f, 1.0f)};
                puffs_.push_back({at + n * 0.1f, d * 4.0f + n * rnd(2.0f, 5.0f), kGearHookColor[k], 0.0f, rnd(0.12f, 0.25f), 0.05f, -0.4f, 1.0f});
            }
        }
        if (h.events & MG_HOOK_MISSED) sound.play(RopeSound::Kind::Miss, 1.0f);
        if (h.events & MG_HOOK_RELEASED) {
            c.back = 0.0f;
            sound.play(RopeSound::Kind::Release, 0.3f * smooth(5.0f, 45.0f, s.speed));
        }
        if (h.phase != MG_HOOK_READY) c.last = to_vec(h.tip);
    }

    if (s.events & (MG_EVENT_JUMPED | MG_EVENT_WALL_KICK)) {
        sound.play(RopeSound::Kind::Jump, 1.0f);
        kick_vel_.z -= 0.9f;
        if (s.events & MG_EVENT_WALL_KICK) dust(body - wall * MG_BODY_RADIUS - Vec3{0.0f, 0.0f, 0.7f}, wall, {}, 9, 2.5f);
    }
    if (s.events & MG_EVENT_WALL_HIT) {
        const float hard = smooth(3.0f, 25.0f, s.wall_speed);
        sound.play(RopeSound::Kind::Wall, hard);
        kick_vel_ = kick_vel_ - wall * (0.6f + 4.5f * hard);
        dust(body - wall * MG_BODY_RADIUS, wall, vel, 3 + static_cast<int>(12.0f * hard), 1.5f + 3.0f * hard);
    }
    if (s.events & MG_EVENT_LANDED) {
        const float hard = smooth(2.0f, 28.0f, s.impact_speed);
        sound.play(RopeSound::Kind::Land, hard);
        kick_vel_.z -= 0.8f + 6.0f * hard;
        dust(feet, {0.0f, 0.0f, 1.0f}, vel, 2 + static_cast<int>(14.0f * hard), 1.5f + 3.5f * hard);
    }

    // Gas: puffs strung evenly along the way flown, so the trail has no gaps at any speed or frame rate
    const Vec3 gas = to_vec(s.gas_dir);
    auto puff = [&](Vec3 at, float size, float push) {
        if (!show_smoke || puffs_.size() >= kMaxPuffs) return;
        const Vec3 d{rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f)};
        puffs_.push_back({at + d * 0.05f, vel * 0.25f - gas * push + d * 0.7f, {0.86f, 0.92f, 0.95f}, 0.0f, rnd(0.28f, 0.45f), size * rnd(0.8f, 1.2f), 3.2f, 0.45f});
    };
    if (s.events & MG_EVENT_GAS_BURST) {
        sound.play(RopeSound::Kind::Release, 1.0f);
        kick_vel_ = kick_vel_ - gas * 1.6f;
        for (int i = 0; i < 9; ++i) puff(back, 0.075f, rnd(4.0f, 9.0f));
    }
    if (s.gas_on) {
        gas_debt_ += dt * 60.0f;
        const int n = std::min(8, static_cast<int>(gas_debt_));
        for (int i = 0; i < n; ++i) puff(back_was_ + (back - back_was_) * ((static_cast<float>(i) + 0.5f) / static_cast<float>(n)), 0.05f, 5.0f);
        gas_debt_ -= std::floor(gas_debt_);
    }
    back_was_ = back;

    // Dragging along floor or wall
    const bool sliding = s.phase == MG_SLIDE, scraping = s.wall_near > 0.0f && s.speed > 6.0f && !s.on_ground;
    if (sliding || scraping) {
        dust_debt_ = std::min(4.0f, dust_debt_ + dt * std::min(28.0f, s.speed * 1.2f) * (sliding ? 1.0f : 0.5f));
        for (; dust_debt_ >= 1.0f; dust_debt_ -= 1.0f) {
            if (sliding) dust(feet, {0.0f, 0.0f, 1.0f}, vel, 1, 0.8f);
            else         dust(body - wall * MG_BODY_RADIUS, wall, vel, 1, 0.6f);
        }
    }

    // Wind: sound with speed, lines only when really fast
    const float hiss = s.gas_on ? 0.8f : 0.0f; // The scraping noise of the synth is gas as well
    sound.set_air(s.on_ground ? 0.0f : 0.12f * smooth(6.0f, 16.0f, s.speed) + 0.68f * smooth(14.0f, 90.0f, s.speed),
                  std::max(hiss, sliding || scraping ? smooth(3.0f, 30.0f, s.speed) * (sliding ? 0.9f : 0.5f) : 0.0f));
    if (!s.on_ground && s.speed > 1.0f) {
        const Vec3 dir = vel / s.speed;
        const float rush = smooth(0.70f, 1.3f, s.speed / std::max(1.0f, top_speed)) * smooth(15.0f, 32.0f, s.speed);
        wind_debt_ = std::min(4.0f, wind_debt_ + dt * 45.0f * rush * wind_lines);
        for (; wind_debt_ >= 1.0f; wind_debt_ -= 1.0f) {
            if (streaks_.size() >= 32) continue;
            Vec3 off{rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f)};
            off = normalize(off - dir * dot(off, dir)) * rnd(2.8f, 6.5f); // Never across the character
            streaks_.push_back({body + dir * (s.speed * 0.22f) + off, dir, 0.0f, 0.5f + s.speed * 0.025f});
        }
    }

    for (Puff& p : puffs_) {
        p.age += dt;
        p.vel = p.vel * std::exp(-3.5f * dt);
        p.pos = p.pos + p.vel * dt;
    }
    for (Streak& w : streaks_) w.age += dt;
    puffs_.erase(std::remove_if(puffs_.begin(), puffs_.end(), [](const Puff& p) { return p.age >= p.life; }), puffs_.end());
    streaks_.erase(std::remove_if(streaks_.begin(), streaks_.end(), [](const Streak& w) { return w.age >= kStreakTime; }), streaks_.end());

    // Camera nudge: a well damped spring back to rest, stepped finely so it never rings
    const int   n = std::max(1, static_cast<int>(std::ceil(dt / 0.008f)));
    const float h = dt / static_cast<float>(n);
    for (int i = 0; i < n; ++i) {
        kick_vel_ = kick_vel_ + (kick_ * -190.0f - kick_vel_ * 25.0f) * h;
        kick_     = kick_ + kick_vel_ * h;
    }
    const float size = length(kick_);
    if (size > 0.4f) kick_ = kick_ * (0.4f / size);
}

void GearFx::draw(const mg_state_t& s, const Vec3 hip[2], std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams) const {
    // `shake` is a sideways hum that dies away after the catch
    auto cable = [&](Vec3 from, Vec3 to, float sag, float shake, float phase, float radius, Vec3 color, float glow) {
        const Vec3 start = from, along = to - from;
        if (length(along) < 0.05f) return;
        Vec3 side = cross(along, {0.0f, 0.0f, 1.0f});
        side = length(side) > 0.01f ? normalize(side) : Vec3{1.0f, 0.0f, 0.0f};
        const int parts = sag > 0.03f || shake > 0.004f ? 12 : 1;
        for (int i = 1; i <= parts; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(parts);
            const Vec3 next = start + along * t - Vec3{0.0f, 0.0f, 4.0f * sag * t * (1.0f - t)} + side * (shake * std::sin(kPi * 3.0f * t) * std::cos(phase));
            beams.push_back({from, next, radius, color, glow});
            from = next;
        }
    };
    const Vec3 rest{0.80f, 0.84f, 0.92f}, tight{1.0f, 0.97f, 0.88f};
    for (int k = 0; k < 2; ++k) {
        const mg_hook_t& h = s.hook[k];
        const Cable& c = cable_[k];
        if (h.phase == MG_HOOK_FLYING) {
            cable(hip[k], to_vec(h.tip), c.sag, 0.10f * cable_life, h.time * 90.0f, 0.020f, rest, 0.7f);
        } else if (h.phase == MG_HOOK_ATTACHED) {
            const float pull = smooth(0.08f, 0.58f, c.strain);
            cable(hip[k], to_vec(h.tip), c.sag, cable_quiver(k) + 0.08f * cable_life * std::exp(-10.0f * c.age), c.phase,
                  0.023f - 0.006f * pull, rest + (tight - rest) * pull, 0.65f + 0.3f * pull);
        } else if (c.back < kRetractTime) {
            const float t = c.back / kRetractTime, left = (1.0f - t) * (1.0f - t);
            cable(hip[k], hip[k] + (c.last - hip[k]) * left, c.sag * left + 1.6f * cable_life * t * left, 0.25f * cable_life * left, c.back * 60.0f, 0.018f, rest, 0.6f);
            boxes.push_back({hip[k] + (c.last - hip[k]) * left, {0.09f, 0.09f, 0.09f}, 0.785f, kGearHookColor[k], 0.9f});
        }
        if (h.phase != MG_HOOK_READY) {
            const float flash = h.phase == MG_HOOK_ATTACHED ? 0.16f * std::exp(-14.0f * c.age) : 0.0f; // The bite
            const float size = 0.12f + flash;
            boxes.push_back({to_vec(h.tip), {size, size, size}, 0.785f, kGearHookColor[k], 0.9f});
        }
    }
    for (const Puff& p : puffs_) {
        const float t = p.age / p.life;
        const float r = std::max(0.004f, p.size * (0.6f + p.grow * t) * (1.0f - t * t));
        boxes.push_back({p.pos, {r, r, r}, p.life * 20.0f, p.color, p.glow});
    }
    for (const Streak& w : streaks_) {
        const float grow = std::sin(kPi * w.age / kStreakTime);
        beams.push_back({w.pos, w.pos - w.dir * (w.length * grow), 0.009f * grow, {0.88f, 0.94f, 1.0f}, 0.8f});
    }
}

} // namespace sb
