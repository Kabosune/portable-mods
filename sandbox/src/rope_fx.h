#pragma once

// Small effects for Rope Swing: line look, dust, wind lines, camera reactions and synthesised
// sounds. Everything reads rs_motion_t and rs_state_t; nothing here moves the player.

#include "range_common.h"
#include "rope_motion.h"

#include <mutex>
#include <vector>

namespace sb {

struct OrientedBeam;

// Tiny additive synth, mixed into the sandbox's own audio stream. Silent when nothing feeds it.
class RopeSound {
public:
    enum class Kind { Shoot, Miss, Catch, Release, Jump, Wall, Land, Slash, Hit, Bounce, Topple, Timed, Notice, Ease, Flow, Stomp }; // From Slash on: Maneuver Gear

    void  set_volume(float v);
    float volume() const;
    void  set_muted(bool m);
    void  play(Kind kind, float strength);           // strength 0..1
    void  set_air(float wind, float scrape);         // 0..1 levels; fade out by themselves when not refreshed
    void  mix(float* stereo, int frames, int rate);  // Adds to the buffer and keeps it within -1..1

private:
    struct Voice {
        bool  on = false;
        float age = 0, length = 0.1f, gain = 0, noise = 0, tone = 0;
        float cut0 = 1000, cut1 = 1000, hz0 = 200, hz1 = 200, phase = 0, low = 0;
    };
    mutable std::mutex mutex_;
    Voice    voices_[8]{};
    int      next_ = 0;
    float    volume_ = 0.5f;
    bool     muted_  = false;
    float    wind_goal_ = 0, scrape_goal_ = 0, wind_ = 0, scrape_ = 0;
    float    fresh_ = 0; // Seconds the levels stay valid
    float    wind_low_[2]{}, scrape_low_ = 0, scrape_slow_ = 0;
    uint32_t seed_ = 0x51F15EEDu;
    float noise();
};

class RopeFx {
public:
    float     camera_strength = 0.5f; // 0..1
    float     wind_lines      = 0.5f; // 0..1
    bool      show_line       = true;
    bool      show_dust       = true;  // Puffs from impacts and sliding
    RopeSound sound;

    void reset();
    // Once per rs_step, after rs_motion_update.
    void step(const rs_state_t& s, const rs_motion_t& m, float dt);
    void draw(const rs_state_t& s, const rs_motion_t& m, Vec3 hand, std::vector<RenderBox>& boxes,
              std::vector<OrientedBeam>& beams) const;
    Vec3 camera_offset() const { return kick_ * camera_strength; }
    size_t particle_count() const { return dust_.size() + streaks_.size(); }

private:
    struct Dust { Vec3 pos, vel; float age, life, size, shade; };
    struct Streak { Vec3 pos, dir; float age, length; };
    std::vector<Dust>   dust_;
    std::vector<Streak> streaks_;
    RangeRng rng_{77};
    Vec3  kick_{}, kick_vel_{};
    Vec3  retract_to_{};
    float retract_time_ = 9.0f;
    float line_age_ = 0.0f;
    float sag_ = 0.0f;
    float slide_dust_ = 0.0f, wind_debt_ = 0.0f;
    Vec3  miss_point_{};
    float miss_time_ = 9.0f;

    float rnd(float lo, float hi) { return lo + (hi - lo) * rng_.uniform(); }
    void puff(Vec3 at, Vec3 normal, Vec3 drift, int count, float speed);
};

} // namespace sb
