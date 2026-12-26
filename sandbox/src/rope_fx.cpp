#include "rope_fx.h"

#include "renderer.h"

#include <algorithm>
#include <cmath>

namespace sb {

namespace {

constexpr float kShootTime   = 0.07f;
constexpr float kRetractTime = 0.24f;
constexpr float kMissTime    = 0.25f;

Vec3 to_vec(const float v[3]) { return {v[0], v[1], v[2]}; }

float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

// ---- Sound ----------------------------------------------------------------------------------

float RopeSound::noise() {
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return static_cast<float>(seed_ >> 8) / 8388607.5f - 1.0f;
}

void RopeSound::set_volume(float v) {
    std::lock_guard<std::mutex> lock(mutex_);
    volume_ = std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.5f;
}

float RopeSound::volume() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return volume_;
}

void RopeSound::set_muted(bool m) {
    std::lock_guard<std::mutex> lock(mutex_);
    muted_ = m;
}

void RopeSound::set_air(float wind, float scrape) {
    std::lock_guard<std::mutex> lock(mutex_);
    wind_goal_   = std::isfinite(wind) ? std::clamp(wind, 0.0f, 1.0f) : 0.0f;
    scrape_goal_ = std::isfinite(scrape) ? std::clamp(scrape, 0.0f, 1.0f) : 0.0f;
    fresh_       = 0.15f;
}

void RopeSound::play(Kind kind, float strength) {
    std::lock_guard<std::mutex> lock(mutex_);
    const float s = std::isfinite(strength) ? std::clamp(strength, 0.0f, 1.0f) : 0.0f;
    const float vary = 1.0f + 0.06f * noise();
    Voice v;
    v.on = true;
    auto set = [&](float length, float gain, float noise_level, float cut0, float cut1, float tone, float hz0, float hz1) {
        v.length = length; v.gain = gain; v.noise = noise_level; v.cut0 = cut0 * vary; v.cut1 = cut1 * vary;
        v.tone = tone; v.hz0 = hz0 * vary; v.hz1 = hz1 * vary;
    };
    switch (kind) {
    case Kind::Shoot:   set(0.13f, 0.30f, 1.0f, 5200, 1400, 0.10f, 900, 420); break;
    case Kind::Miss:    set(0.16f, 0.16f, 1.0f, 3200, 700, 0.0f, 200, 200); break;
    case Kind::Catch:   set(0.20f, 0.20f + 0.18f * s, 0.25f, 1500, 300, 0.8f, 210, 130); break; // Line pulling tight
    case Kind::Release: set(0.18f, 0.12f + 0.14f * s, 1.0f, 900, 3200, 0.0f, 200, 200); break;
    case Kind::Jump:    set(0.16f, 0.20f, 0.6f, 1600, 500, 0.5f, 150, 260); break;
    case Kind::Wall:    set(0.12f + 0.14f * s, 0.16f + 0.42f * s, 0.7f, 1900 - 900 * s, 250, 0.9f, 130 - 50 * s, 55); break;
    case Kind::Land:    set(0.14f + 0.16f * s, 0.16f + 0.44f * s, 0.6f, 1300, 220, 1.0f, 105 - 35 * s, 45); break;
    case Kind::Slash:   set(0.17f, 0.16f + 0.10f * s, 1.0f, 1300, 5200, 0.0f, 200, 200); break;
    case Kind::Hit:     set(0.20f + 0.18f * s, 0.22f + 0.26f * s, 0.6f, 3600, 260, 0.9f, 420 - 120 * s, 70); break;
    case Kind::Bounce:  set(0.24f, 0.18f, 0.25f, 4200, 1600, 0.8f, 1180, 1120); break; // Metal
    case Kind::Topple:  set(0.55f, 0.10f + 0.42f * s, 0.8f, 800, 130, 0.9f, 78, 36); break;
    case Kind::Stomp:   set(0.42f, 0.04f + 0.44f * s, 0.7f, 420, 90, 1.0f, 64, 30); break; // The foot of a walker
    case Kind::Notice:  set(0.34f, 0.06f + 0.16f * s, 0.12f, 2600, 2600, 1.0f, 520, 930); break; // A cart has seen the player: up,
    case Kind::Ease:    set(0.36f, 0.04f + 0.10f * s, 0.05f, 900, 500, 1.0f, 560, 350); break;     // and gives up: down
    case Kind::Flow:    set(0.30f, 0.09f, 0.0f, 1000, 1000, 1.0f, 440 + 440 * s, 440 + 440 * s); break; // A soft note, higher with the combo
    case Kind::Timed: // One note, a fifth higher at full strength: played as a pair, always in tune
        set(0.34f, 0.13f, 0.0f, 1000, 1000, 1.0f, 0, 0);
        v.hz0 = v.hz1 = s < 0.5f ? 784.0f : 1175.0f;
        break;
    }
    voices_[next_] = v;
    next_ = (next_ + 1) % 8;
}

void RopeSound::mix(float* out, int frames, int rate) {
    if (!out || frames <= 0 || rate <= 0) return;
    std::lock_guard<std::mutex> lock(mutex_);
    const float dt = 1.0f / static_cast<float>(rate);
    const float gain = muted_ ? 0.0f : volume_;
    auto lowpass = [dt](float hz) { return 1.0f - std::exp(-2.0f * kPi * hz * dt); };
    for (int i = 0; i < frames; ++i) {
        fresh_ -= dt;
        const float ease = dt * 9.0f;
        wind_   += ((fresh_ > 0.0f ? wind_goal_ : 0.0f) - wind_) * ease;
        scrape_ += ((fresh_ > 0.0f ? scrape_goal_ : 0.0f) - scrape_) * ease;
        float mono = 0.0f, left = 0.0f, right = 0.0f;
        for (Voice& v : voices_) {
            if (!v.on) continue;
            const float t = v.age / v.length;
            if (t >= 1.0f) { v.on = false; continue; }
            v.low   += (noise() - v.low) * lowpass(v.cut0 + (v.cut1 - v.cut0) * t);
            v.phase += (v.hz0 + (v.hz1 - v.hz0) * t) * dt;
            v.phase -= std::floor(v.phase);
            const float env = std::min(1.0f, v.age / 0.004f) * (1.0f - t) * (1.0f - t);
            mono += v.gain * env * (1.6f * v.noise * v.low + v.tone * std::sin(2.0f * kPi * v.phase));
            v.age += dt;
        }
        if (wind_ > 1e-4f) {
            const float a = lowpass(220.0f + 900.0f * wind_);
            wind_low_[0] += (noise() - wind_low_[0]) * a;
            wind_low_[1] += (noise() - wind_low_[1]) * a;
            left  = wind_low_[0] * wind_ * wind_ * 0.75f;
            right = wind_low_[1] * wind_ * wind_ * 0.75f;
        }
        if (scrape_ > 1e-4f) {
            scrape_low_  += (noise() - scrape_low_) * lowpass(1500.0f);
            scrape_slow_ += (scrape_low_ - scrape_slow_) * lowpass(300.0f);
            mono += (scrape_low_ - scrape_slow_) * scrape_ * 0.35f;
        }
        out[2 * i]     = std::clamp(out[2 * i] + (mono + left) * gain, -1.0f, 1.0f);
        out[2 * i + 1] = std::clamp(out[2 * i + 1] + (mono + right) * gain, -1.0f, 1.0f);
    }
}

// ---- Effects --------------------------------------------------------------------------------

void RopeFx::reset() {
    dust_.clear();
    streaks_.clear();
    kick_ = kick_vel_ = {};
    retract_time_ = miss_time_ = 9.0f;
    sag_ = slide_dust_ = wind_debt_ = 0.0f;
}

void RopeFx::puff(Vec3 at, Vec3 normal, Vec3 drift, int count, float speed) {
    if (!show_dust) return;
    for (int i = 0; i < count && dust_.size() < 90; ++i) {
        Vec3 d{rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f)};
        d = d - normal * dot(d, normal) * 0.7f; // Mostly along the surface
        dust_.push_back({at + d * 0.2f, d * speed + normal * (speed * rnd(0.2f, 0.7f)) + drift * rnd(0.1f, 0.35f), 0.0f,
                         rnd(0.25f, 0.6f), rnd(0.04f, 0.10f), rnd(0.62f, 0.82f)});
    }
}

void RopeFx::step(const rs_state_t& s, const rs_motion_t& m, float dt) {
    if (!(dt > 0.0f)) return;
    const Vec3 feet = to_vec(s.pos);
    const Vec3 vel  = to_vec(s.vel);
    const Vec3 body = feet + Vec3{0.0f, 0.0f, RS_BODY_HEIGHT};
    const Vec3 wall = to_vec(m.wall_normal);
    line_age_ += dt;
    retract_time_ += dt;
    miss_time_ += dt;

    if (s.events & RS_EVENT_ATTACHED) {
        line_age_ = 0.0f;
        retract_time_ = 9.0f;
        sound.play(RopeSound::Kind::Shoot, 1.0f);
        sound.play(RopeSound::Kind::Catch, m.speed_share);
        kick_vel_ = kick_vel_ + to_vec(m.line_dir) * 0.6f;
        puff(to_vec(s.anchor.point), to_vec(s.anchor.normal), {}, 4, 1.5f);
    }
    if (s.events & RS_EVENT_MISSED) {
        miss_point_ = to_vec(s.miss_point);
        miss_time_  = 0.0f;
        sound.play(RopeSound::Kind::Miss, 1.0f);
    }
    if ((s.events & RS_EVENT_RELEASED) && s.release_reason != RS_RELEASE_ABORT) {
        retract_to_   = to_vec(s.anchor.point);
        retract_time_ = 0.0f;
        sound.play(RopeSound::Kind::Release, s.launch_quality);
    }
    if (s.events & RS_EVENT_JUMPED) {
        sound.play(RopeSound::Kind::Jump, 1.0f);
        kick_vel_.z -= 0.9f;
        if (s.jump_kind == RS_JUMP_WALL) puff(body - wall * RS_BODY_RADIUS - Vec3{0, 0, 0.7f}, wall, {}, 9, 2.5f);
    }
    if (s.events & RS_EVENT_WALL_HIT) {
        const float hard = smooth(3.0f, 25.0f, s.wall_speed);
        sound.play(RopeSound::Kind::Wall, hard);
        kick_vel_ = kick_vel_ - wall * (0.8f + 5.0f * hard);
        puff(body - wall * RS_BODY_RADIUS, wall, vel, 3 + static_cast<int>(14.0f * hard), 1.5f + 3.0f * hard);
    }
    if (s.events & RS_EVENT_LANDED) {
        const float hard = smooth(2.0f, 28.0f, s.impact_speed);
        sound.play(RopeSound::Kind::Land, hard);
        kick_vel_.z -= 0.8f + 7.0f * hard;
        puff(feet, {0, 0, 1}, vel, 2 + static_cast<int>(16.0f * hard), 1.5f + 3.5f * hard);
    }

    // Dragging along floor or wall
    const bool sliding  = m.action == RS_ACTION_SLIDE;
    const bool scraping = m.wall_touching && s.speed > 6.0f;
    if (sliding || scraping) {
        slide_dust_ += dt * std::min(28.0f, s.speed * 1.2f) * (sliding ? 1.0f : 0.5f);
        while (slide_dust_ >= 1.0f) {
            slide_dust_ -= 1.0f;
            if (sliding) puff(feet, {0, 0, 1}, vel, 1, 0.8f);
            else         puff(body - wall * RS_BODY_RADIUS, wall, vel, 1, 0.6f);
        }
    }

    // Wind: only near and above top speed, or in a fast fall
    const float rush = smooth(0.65f, 1.25f, m.speed_share) * smooth(12.0f, 26.0f, s.speed);
    sound.set_air(s.on_ground ? 0.0f : 0.15f * smooth(6.0f, 16.0f, s.speed) + 0.75f * smooth(12.0f, 85.0f, s.speed),
                  sliding || scraping ? smooth(3.0f, 30.0f, s.speed) * (sliding ? 1.0f : 0.6f) : 0.0f);
    if (!s.on_ground && s.speed > 1.0f) {
        const Vec3 dir = vel / s.speed;
        wind_debt_ += dt * 45.0f * rush * wind_lines;
        while (wind_debt_ >= 1.0f && streaks_.size() < 40) {
            wind_debt_ -= 1.0f;
            Vec3 off{rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f), rnd(-1.0f, 1.0f)};
            off = normalize(off - dir * dot(off, dir)) * rnd(2.5f, 6.0f);
            streaks_.push_back({body + dir * (s.speed * 0.22f) + off, dir, 0.0f, 0.5f + s.speed * 0.025f});
        }
        wind_debt_ = std::min(wind_debt_, 1.0f);
    }

    for (Dust& d : dust_) {
        d.age += dt;
        d.vel = d.vel * std::exp(-3.5f * dt);
        d.vel.z -= 1.5f * dt;
        d.pos = d.pos + d.vel * dt;
    }
    for (Streak& w : streaks_) w.age += dt;
    dust_.erase(std::remove_if(dust_.begin(), dust_.end(), [](const Dust& d) { return d.age >= d.life; }), dust_.end());
    streaks_.erase(std::remove_if(streaks_.begin(), streaks_.end(), [](const Streak& w) { return w.age >= 0.28f; }), streaks_.end());

    // Loose line hangs in a shallow curve; its depth follows from the spare length.
    const float sag_goal = std::min(4.0f, std::sqrt(0.375f * m.line_length * m.line_slack));
    sag_ += ((s.line.active ? sag_goal : 0.0f) - sag_) * (1.0f - std::exp(-12.0f * dt));

    // Camera nudge: a well damped spring back to rest, stepped finely so it never rings
    const int   n = std::max(1, static_cast<int>(std::ceil(dt / 0.008f)));
    const float h = dt / static_cast<float>(n);
    for (int i = 0; i < n; ++i) {
        kick_vel_ = kick_vel_ + (kick_ * -190.0f - kick_vel_ * 25.0f) * h;
        kick_     = kick_ + kick_vel_ * h;
    }
    const float size = length(kick_);
    if (size > 0.5f) kick_ = kick_ * (0.5f / size);
}

void RopeFx::draw(const rs_state_t& s, const rs_motion_t& m, Vec3 hand, std::vector<RenderBox>& boxes,
                  std::vector<OrientedBeam>& beams) const {
    // `shake` is a sideways hum that dies away after the catch
    auto line = [&](Vec3 to, float sag, float shake, float phase, float radius, Vec3 color, float glow) {
        const Vec3 along = to - hand;
        const float len = length(along);
        if (len < 0.05f || !show_line) return;
        Vec3 side = cross(along, {0.0f, 0.0f, 1.0f});
        side = length(side) > 0.01f ? normalize(side) : Vec3{1.0f, 0.0f, 0.0f};
        const int parts = sag > 0.03f || shake > 0.01f ? 12 : 1;
        Vec3 from = hand;
        for (int i = 1; i <= parts; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(parts);
            const Vec3 next = hand + along * t - Vec3{0.0f, 0.0f, 4.0f * sag * t * (1.0f - t)} +
                              side * (shake * std::sin(kPi * 3.0f * t) * std::cos(phase));
            beams.push_back({from, next, radius, color, glow});
            from = next;
        }
    };
    const Vec3 rest{0.80f, 0.84f, 0.92f}, tight{1.0f, 0.97f, 0.88f};
    if (s.line.active) {
        const Vec3 anchor = to_vec(s.anchor.point);
        const float shot  = std::min(1.0f, line_age_ / kShootTime); // Already holding; shown flying out
        const float pull  = smooth(0.5f, 4.0f, m.line_load);
        const float since = std::max(0.0f, line_age_ - kShootTime);
        const float shake = 0.16f * std::exp(-8.0f * since) * (1.0f - 0.5f * pull);
        line(hand + (anchor - hand) * shot, sag_ * shot, shake, since * 75.0f, 0.024f - 0.007f * pull,
             rest + (tight - rest) * pull, 0.65f + 0.3f * pull);
        if (shot >= 1.0f && show_line) boxes.push_back({anchor, {0.12f, 0.12f, 0.12f}, 0.785f, {0.95f, 0.45f, 0.18f}, 0.9f});
    } else if (retract_time_ < kRetractTime) {
        const float t = retract_time_ / kRetractTime;
        const float left = (1.0f - t) * (1.0f - t);
        line(hand + (retract_to_ - hand) * left, 2.2f * t * left, 0.25f * left, retract_time_ * 60.0f, 0.02f, rest, 0.6f);
    } else if (miss_time_ < kMissTime) {
        line(hand + (miss_point_ - hand) * (0.6f * std::sin(miss_time_ / kMissTime * kPi)), 0.3f, 0.0f, 0.0f, 0.016f, rest, 0.6f);
    }
    for (const Dust& d : dust_) {
        const float t = d.age / d.life;
        const float r = d.size * (0.6f + 1.2f * t) * (1.0f - t * t);
        boxes.push_back({d.pos, {r, r, r}, d.life * 20.0f, {d.shade, d.shade * 0.97f, d.shade * 0.90f}, 0.15f});
    }
    for (const Streak& w : streaks_) {
        const float t = w.age / 0.28f;
        const float grow = std::sin(kPi * t);
        beams.push_back({w.pos, w.pos - w.dir * (w.length * grow), 0.009f * grow, {0.88f, 0.94f, 1.0f}, 0.8f});
    }
}

} // namespace sb
