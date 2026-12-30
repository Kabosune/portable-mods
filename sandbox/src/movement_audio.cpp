#include "movement_audio.h"

#include "math_types.h"
#include "pogo_action.h"

#include <algorithm>
#include <cmath>

namespace sb {

namespace {

constexpr float kHoldLoops   = 0.15f; // A loop nobody refreshes starts to fade after this
constexpr float kStaleAudio  = 0.25f; // The device is not running: do not save sounds up for later
constexpr int   kControlRate = 16;    // Samples between filter and pitch updates

float unit(float v, float fallback = 0.0f) { return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : fallback; }
float ramp(float a, float b, float x) { return unit((x - a) / (b - a)); }

// One ingredient of a sound. "s" fields are added in proportion to the strength.
struct Layer {
    bool  tone;
    float delay, attack, tau, gain; // Seconds; decay is exponential
    float f0, f1, q;                // Pitch or filter centre glides from f0 to f1
    float gain_s = 0, tau_s = 0;
};
constexpr bool kTone = true, kNoise = false;

struct Recipe { float gap; std::array<Layer, 4> layers; };

// Order of MoveSound. Low thump = body, mid noise = cloth and soles, high noise = air.
constexpr Recipe kRecipes[] = {
    /* Jump */           {0.08f, {{{kTone, 0, .003f, .034f, .24f, 150, 72, 1}, {kNoise, 0, .003f, .030f, .50f, 950, 430, .9f}, {kNoise, .012f, .014f, .050f, .17f, 1500, 2300, .8f}}}},
    /* DoubleJump */     {0.08f, {{{kTone, 0, .003f, .055f, .34f, 125, 58, 1}, {kNoise, 0, .005f, .075f, .80f, 800, 2500, .9f}, {kNoise, .045f, .008f, .055f, .42f, 1900, 850, 1.1f}, {kTone, 0, .010f, .045f, .045f, 390, 720, 1}}}},
    /* SlideJump */      {0.08f, {{{kTone, 0, .003f, .038f, .28f, 160, 70, 1}, {kNoise, 0, .003f, .035f, .55f, 1200, 480, .9f}, {kNoise, .010f, .025f, .085f, .34f, 700, 2000, .8f}}}},
    /* WallJump */       {0.08f, {{{kTone, 0, .002f, .042f, .36f, 175, 74, 1}, {kNoise, 0, .002f, .034f, .72f, 1400, 520, .9f}, {kNoise, .012f, .028f, .085f, .40f, 650, 1900, .8f}}}},
    /* WallRunStart */   {0.20f, {{{kTone, 0, .002f, .030f, .26f, 140, 78, 1}, {kNoise, 0, .002f, .026f, .55f, 1150, 600, .9f}, {kNoise, .010f, .045f, .110f, .26f, 480, 1300, .8f}}}},
    /* WallStep */       {0.05f, {{{kTone, 0, .002f, .018f, .07f, 132, 84, 1, .09f}, {kNoise, 0, .002f, .017f, .15f, 900, 480, 1.0f, .20f}}}},
    /* ClimbStep */      {0.05f, {{{kTone, 0, .003f, .022f, .12f, 108, 72, 1}, {kNoise, 0, .005f, .030f, .28f, 620, 380, .9f}}}},
    /* SlideStart */     {0.10f, {{{kTone, 0, .004f, .055f, .24f, 98, 54, 1}, {kNoise, 0, .008f, .080f, .52f, 1700, 620, .8f, .24f}}}},
    /* Land */           {0.10f, {{{kTone, 0, .002f, .028f, .13f, 118, 48, 1, .50f, .060f}, {kNoise, 0, .002f, .022f, .24f, 720, 260, .7f, .62f, .045f}, {kNoise, .014f, .003f, .016f, .06f, 2500, 1900, 1.2f, .22f, .015f}, {kNoise, .045f, .010f, .030f, .00f, 1300, 700, .8f, .26f, .060f}}}},
    /* GrappleFire */    {0.10f, {{{kTone, 0, .001f, .026f, .26f, 520, 170, 1}, {kNoise, 0, .001f, .022f, .46f, 3100, 1300, 1.0f}, {kNoise, .012f, .022f, .070f, .24f, 1900, 3800, 1.4f}}}},
    /* GrappleAttach */  {0.10f, {{{kTone, 0, .001f, .030f, .28f, 230, 118, 1}, {kNoise, 0, .001f, .012f, .48f, 2300, 1500, 1.0f}, {kTone, 0, .001f, .040f, .070f, 1730, 1718, 1}, {kTone, .004f, .001f, .024f, .045f, 2680, 2660, 1}}}},
    /* GrappleMiss */    {0.20f, {{{kNoise, 0, .012f, .055f, .44f, 1500, 560, 1.0f}}}},
    /* GrappleRelease */ {0.10f, {{{kTone, 0, .001f, .014f, .16f, 760, 430, 1}, {kNoise, 0, .006f, .055f, .58f, 850, 2500, 1.0f, .24f}}}},
    /* Mantle */         {0.25f, {{{kTone, 0, .002f, .026f, .21f, 122, 76, 1}, {kNoise, 0, .002f, .016f, .42f, 1150, 700, .9f}, {kNoise, .050f, .045f, .075f, .38f, 460, 850, .8f}}}},
    /* Boost */          {0.12f, {{{kTone, 0, .004f, .080f, .32f, 82, 118, 1}, {kNoise, 0, .012f, .110f, .74f, 620, 2700, .9f}, {kTone, 0, .012f, .075f, .055f, 330, 640, 1}}}},
    /* Dash */           {0.12f, {{{kTone, 0, .003f, .050f, .28f, 135, 60, 1}, {kNoise, 0, .005f, .085f, .56f, 2300, 720, .9f}}}},
    /* TapStrafe */      {0.18f, {{{kNoise, 0, .010f, .030f, .22f, 1300, 2100, 1.0f}}}},
#if SB_WITH_POGO
    /* PogoBounce */     {0.06f, {{{kTone, 0, .002f, .075f, .32f, 150, 310, 1}, {kTone, 0, .002f, .040f, .080f, 302, 640, 1}, {kNoise, 0, .001f, .018f, .42f, 1500, 800, .9f}}}},
    /* Dive */           {0.25f, {{{kNoise, 0, .030f, .110f, .50f, 2300, 620, .9f}, {kTone, 0, .015f, .080f, .085f, 290, 125, 1}}}},
    /* Swing */          {0.10f, {{{kNoise, 0, .024f, .042f, .56f, 850, 2100, 1.1f}}}},
#endif
    /* StimStart */      {0.10f, {{{kNoise, 0, .004f, .070f, .52f, 2600, 900, 1.0f}, {kTone, .020f, .030f, .140f, .20f, 180, 420, 1}, {kTone, .060f, .040f, .125f, .070f, 360, 840, 1}, {kNoise, .040f, .060f, .125f, .22f, 600, 2200, .8f}}}},
    /* StimEnd */        {0.10f, {{{kTone, 0, .020f, .110f, .16f, 400, 170, 1}, {kNoise, 0, .030f, .100f, .24f, 1900, 600, .9f}}}},
    /* StimReady */      {0.10f, {{{kTone, 0, .004f, .070f, .11f, 520, 524, 1}, {kTone, .080f, .004f, .100f, .11f, 780, 784, 1}}}},
    /* StimDenied */     {0.15f, {{{kTone, 0, .002f, .030f, .14f, 210, 150, 1}, {kNoise, 0, .001f, .014f, .20f, 1100, 700, 1.0f}}}},
};
static_assert(sizeof(kRecipes) / sizeof(kRecipes[0]) == static_cast<size_t>(MoveSound::Count));

// Straight up to the knee, then bends towards 1: guns, rope and movement together never clip hard.
float soft_limit(float x) {
    constexpr float kKnee = 0.8f;
    const float m = std::fabs(x);
    return m <= kKnee ? x : std::copysign(kKnee + (1.0f - kKnee) * std::tanh((m - kKnee) / (1.0f - kKnee)), x);
}

} // namespace

// ---- Synth ----------------------------------------------------------------------------------

float MovementAudio::noise() {
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return static_cast<float>(seed_ >> 8) / 8388607.5f - 1.0f;
}

// Band-pass with unity gain at the centre; stays stable while the centre moves.
float MovementAudio::band(Filter& f, float in, float g, float k) {
    const float v1 = (f.a + g * (in - f.b)) / (1.0f + g * (g + k));
    const float v2 = f.b + g * v1;
    f.a = 2.0f * v1 - f.a;
    f.b = 2.0f * v2 - f.b;
    return v1 * k;
}

void MovementAudio::set_volume(float v) {
    std::lock_guard<std::mutex> lock(mutex_);
    volume_ = std::isfinite(v) ? std::clamp(v, 0.0f, 1.5f) : kDefaultVolume;
}
float MovementAudio::volume() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return volume_;
}
void MovementAudio::set_muted(bool m) {
    std::lock_guard<std::mutex> lock(mutex_);
    muted_ = m;
}
bool MovementAudio::muted() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return muted_;
}

void MovementAudio::play(MoveSound s, float strength, float pan) {
    const auto id = static_cast<size_t>(s);
    if (id >= counts_.size()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (gap_[id] > 0.0f) return;
    const Recipe& recipe = kRecipes[id];
    gap_[id] = recipe.gap;
    ++counts_[id];
    if (unmixed_ > kStaleAudio) return;

    const float power = unit(strength, 0.5f);
    // Repeats never sound identical: pitch, length and level all move a little
    const float pitch = 1.0f + 0.055f * noise();
    const float decay = 1.0f + 0.10f * noise();
    const float level = 1.0f + 0.10f * noise();
    pan = std::clamp((std::isfinite(pan) ? pan : 0.0f) + 0.06f * noise(), -1.0f, 1.0f);
    for (const Layer& l : recipe.layers) {
        const float gain = (l.gain + l.gain_s * power) * level;
        if (l.tau <= 0.0f || gain <= 0.0f) continue;
        Voice* slot = &voices_[0];
        float  spent = -1.0f; // All busy: take the one closest to its end
        for (Voice& v : voices_) {
            if (!v.on) { slot = &v; break; }
            if (v.age / v.length > spent) { spent = v.age / v.length; slot = &v; }
        }
        Voice v;
        v.on     = true;
        v.tone   = l.tone;
        v.wait   = l.delay;
        v.attack = l.attack;
        v.tau    = (l.tau + l.tau_s * power) * decay;
        v.length = v.attack + v.tau * 6.0f;
        v.gain   = gain;
        v.f0     = l.f0 * pitch;
        v.f1     = l.f1 * pitch;
        v.q      = l.q;
        v.left   = 1.0f - 0.6f * std::max(0.0f, pan);
        v.right  = 1.0f + 0.6f * std::min(0.0f, pan);
        *slot = v;
    }
}

void MovementAudio::set_loop(MoveLoop l, float level, float speed, float pan) {
    const auto id = static_cast<size_t>(l);
    if (id >= loops_.size()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    Loop& p = loops_[id];
    p.goal       = unit(level);
    p.speed_goal = unit(speed);
    p.pan_goal   = std::isfinite(pan) ? std::clamp(pan, -1.0f, 1.0f) : 0.0f;
    fresh_ = kHoldLoops;
    quick_ = false;
}

void MovementAudio::stop_loops() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (Loop& l : loops_) l.goal = 0.0f;
    quick_ = true;
}

void MovementAudio::silence() {
    std::lock_guard<std::mutex> lock(mutex_);
    voices_ = {};
    loops_  = {};
}

void MovementAudio::tick(float dt) {
    if (!(dt > 0.0f)) return;
    std::lock_guard<std::mutex> lock(mutex_);
    for (float& g : gap_) g = std::max(0.0f, g - dt);
    unmixed_ += dt;
    if (unmixed_ > kStaleAudio) voices_ = {}; // Browser not unlocked yet, or no device
}

int MovementAudio::play_count(MoveSound s) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return s < MoveSound::Count ? counts_[static_cast<size_t>(s)] : 0;
}
float MovementAudio::loop_level(MoveLoop l) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return l < MoveLoop::Count ? loops_[static_cast<size_t>(l)].goal : 0.0f;
}
bool MovementAudio::idle() const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const Voice& v : voices_) if (v.on) return false;
    for (const Loop& l : loops_) if (l.goal > 0.0f || l.level > 0.0f) return false;
    return true;
}

void MovementAudio::mix(float* out, int frames, int rate) {
    if (!out || frames <= 0 || rate <= 0) return;
    std::lock_guard<std::mutex> lock(mutex_);
    const float fs = static_cast<float>(rate), dt = 1.0f / fs;
    unmixed_ = 0.0f;
    const auto  tune = [fs](float hz) { return std::tan(kPi * std::min(hz, 0.45f * fs) / fs); };
    const auto  ease = [dt](float sec) { return 1.0f - std::exp(-dt / sec); };
    const float gain_ease = ease(0.008f), rise = ease(0.035f), fall = ease(quick_ ? 0.018f : 0.060f), glide = ease(0.050f);

    for (int start = 0; start < frames; start += kControlRate) {
        const int count = std::min(kControlRate, frames - start);
        float left[kControlRate]{}, right[kControlRate]{};
        fresh_ -= dt * static_cast<float>(count);
        if (fresh_ <= 0.0f) for (Loop& l : loops_) l.goal = 0.0f;

        for (Voice& v : voices_) {
            if (!v.on) continue;
            const float share = std::min(1.0f, v.age / (v.attack + 3.0f * v.tau));
            const float hz = v.f0 * std::pow(v.f1 / v.f0, share);
            const float g = v.tone ? 0.0f : tune(hz), k = 1.0f / v.q;
            const float shrink = std::exp(-dt / v.tau);
            float decay = v.age > v.attack ? std::exp(-(v.age - v.attack) / v.tau) : 1.0f;
            for (int i = 0; i < count; ++i) {
                if (v.wait > 0.0f) { v.wait -= dt; continue; }
                if (v.age >= v.length) { v.on = false; break; }
                float env = decay;
                if (v.age < v.attack) env = 0.5f - 0.5f * std::cos(kPi * v.age / v.attack);
                else                  decay *= shrink;
                env *= std::min(1.0f, (v.length - v.age) / (0.1f * v.length)); // Ends at exactly zero
                float x;
                if (v.tone) {
                    v.phase += hz * dt;
                    v.phase -= std::floor(v.phase);
                    x = std::sin(2.0f * kPi * v.phase);
                } else {
                    x = band(v.filter, noise(), g, k);
                }
                x *= env * v.gain;
                left[i]  += x * v.left;
                right[i] += x * v.right;
                v.age += dt;
            }
        }

        for (int id = 0; id < kLoops; ++id) {
            Loop& l = loops_[static_cast<size_t>(id)];
            const float goal = l.goal;
            if (goal <= 0.0f && l.level < 1e-4f) {
                l.level = 0.0f;
                l.speed = l.speed_goal; // The next start does not sweep up from an old speed
                l.pan   = l.pan_goal;
                continue;
            }
            float main_hz = 0, main_q = 1, low_hz = 0, main_gain = 0, low_gain = 0, flutter = 0;
            switch (static_cast<MoveLoop>(id)) {
            case MoveLoop::WallRun: main_hz = 480 + 600 * l.speed;   main_q = .8f;  low_hz = 170; main_gain = .19f + .13f * l.speed; low_gain = .22f; flutter = .35f; break;
            case MoveLoop::Slide:   main_hz = 700 + 700 * l.speed;   main_q = .7f;  low_hz = 130; main_gain = .18f + .13f * l.speed; low_gain = .40f; flutter = .60f; break;
            case MoveLoop::Reel:
            default:                main_hz = 1400 + 900 * l.speed; main_q = 1.6f; low_hz = 105 + 95 * l.speed; main_gain = .12f + .12f * l.speed; low_gain = .055f; flutter = .15f; break;
            }
            const float g = tune(main_hz), k = 1.0f / main_q, low_g = tune(low_hz);
            const float flutter_ease = ease(0.012f);
            const bool  motor = static_cast<MoveLoop>(id) == MoveLoop::Reel;
            for (int i = 0; i < count; ++i) {
                l.level += (goal - l.level) * (goal > l.level ? rise : fall);
                l.speed += (l.speed_goal - l.speed) * glide;
                l.pan   += (l.pan_goal - l.pan) * glide;
                if ((l.flutter_wait -= dt) <= 0.0f) { // Uneven surface: a new random level every few hundredths
                    l.flutter_wait = 0.022f + 0.014f * noise();
                    l.flutter_goal = noise();
                }
                l.flutter += (l.flutter_goal - l.flutter) * flutter_ease;
                float x = band(l.band, noise(), g, k) * main_gain;
                if (motor) { // A small winch: hum with a few overtones
                    l.phase += low_hz * dt;
                    l.phase -= std::floor(l.phase);
                    const float w = 2.0f * kPi * l.phase;
                    x += low_gain * (std::sin(w) + 0.55f * std::sin(2.0f * w) + 0.30f * std::sin(3.0f * w) + 0.16f * std::sin(5.0f * w));
                } else {
                    x += band(l.low, noise(), low_g, 1.0f) * low_gain;
                }
                x *= l.level * (1.0f + flutter * l.flutter);
                left[i]  += x * (1.0f - 0.6f * std::max(0.0f, l.pan));
                right[i] += x * (1.0f + 0.6f * std::min(0.0f, l.pan));
            }
        }

        for (int i = 0; i < count; ++i) {
            gain_ += ((muted_ ? 0.0f : volume_) - gain_) * gain_ease;
            float* s = out + 2 * (start + i);
            s[0] = soft_limit(s[0] + left[i] * gain_);
            s[1] = soft_limit(s[1] + right[i] * gain_);
        }
    }
}

// ---- Movement to sound ----------------------------------------------------------------------

void MovementSounds::reset() {
    audio.stop_loops();
    goals_ = {};
    was_ground_ = true;
    was_sliding_ = was_mantling_ = was_shooting_ = was_climbing_ = false;
    since_slide_ = 9.0f;
    vel_z_ = air_ = step_ = rope_ = reel_ = 0.0f;
}

void MovementSounds::step(const MoveSoundInput& in, bool audible) {
    const float pace = ramp(3.0f, 18.0f, in.speed);
    const auto  play = [&](MoveSound s, float strength = 0.5f, float pan = 0.0f) { if (audible) audio.play(s, strength, pan); };

    // Take-offs: one per step, the most specific name wins
    if (in.wall_jumped)       play(MoveSound::WallJump, pace, 0.6f * in.wall_pan);
    else if (in.boosted)      play(MoveSound::Boost, pace);
    else if (in.air_jumped)   play(MoveSound::DoubleJump, pace);
    else if (in.slide_jumped) play(MoveSound::SlideJump, pace);
    else if (in.jumped)       play(MoveSound::Jump, pace);
    if (in.dashed)            play(MoveSound::Dash, pace);
    if (in.tap_strafed)       play(MoveSound::TapStrafe, pace);

    // Landing: scaled by the fall; steps and seams stay silent
    const bool held = in.wall_running || in.climbing || in.mantling;
    const bool ground = in.on_ground && !held;
    if (ground && !was_ground_ && !was_mantling_) {
        const float fall = -vel_z_;
        if (fall > 1.5f && (air_ > 0.12f || fall > 4.0f)) play(MoveSound::Land, ramp(2.0f, 17.0f, fall));
    } else if (ground && was_mantling_) {
        play(MoveSound::Land, 0.05f); // Feet arrive on the ledge
    }
    air_ = ground || held ? 0.0f : air_ + in.dt;

    // Slide
    const bool sliding = in.sliding && in.on_ground;
    // Every boost is heard; losing the floor for a moment is not a new slide
    if (sliding && !was_sliding_ && (in.slide_boosted || since_slide_ > 0.3f)) play(MoveSound::SlideStart, pace);
    since_slide_ = sliding ? 0.0f : since_slide_ + in.dt;
    goals_[static_cast<size_t>(MoveLoop::Slide)] = {sliding ? ramp(0.5f, 9.0f, in.speed) : 0.0f, pace, 0.0f};

    // Wall run and climb: a surface loop plus footfalls that speed up with the player
    if (in.wall_run_started) play(MoveSound::WallRunStart, pace, 0.6f * in.wall_pan);
    goals_[static_cast<size_t>(MoveLoop::WallRun)] = {in.wall_running ? 0.35f + 0.65f * ramp(2.0f, 12.0f, in.speed) : 0.0f, pace, 0.6f * in.wall_pan};
    if (in.climbing && !was_climbing_) step_ = 1.0f;
    if (in.wall_running || in.climbing) {
        step_ += in.dt * (in.wall_running ? 4.2f + 3.6f * pace : 3.6f);
        if (step_ >= 1.0f) {
            step_ -= std::floor(step_);
            foot_ ^= 1;
            const float side = foot_ ? 0.15f : -0.15f;
            if (in.wall_running) play(MoveSound::WallStep, 0.3f + 0.7f * pace, 0.6f * in.wall_pan + side);
            else                 play(MoveSound::ClimbStep, 0.5f, side);
        }
    } else {
        step_ = 0.0f;
    }
    if (in.mantling && !was_mantling_) play(MoveSound::Mantle);

    // Grapple. The winch follows how fast the rope gets shorter.
    if (in.grapple_fired)    play(MoveSound::GrappleFire);
    if (in.grapple_attached) play(MoveSound::GrappleAttach);
    if (was_shooting_ && !in.grapple_shooting && !in.grapple_attached && !in.grapple_pulling) play(MoveSound::GrappleMiss);
    if (in.grapple_released) play(MoveSound::GrappleRelease, pace);
    const float closing = in.grapple_pulling && rope_ > 0.0f && in.dt > 0.0f ? (rope_ - in.rope_length) / in.dt : 0.0f;
    reel_ += (std::clamp(closing, 0.0f, 40.0f) - reel_) * std::min(1.0f, in.dt * 12.0f);
    if (!in.grapple_pulling) reel_ = 0.0f;
    rope_ = in.grapple_pulling ? in.rope_length : 0.0f;
    goals_[static_cast<size_t>(MoveLoop::Reel)] = {in.grapple_pulling ? 0.30f + 0.70f * ramp(1.0f, 16.0f, reel_) : 0.0f, ramp(1.0f, 28.0f, reel_), 0.0f};

    if (in.stim_started) play(MoveSound::StimStart);
    if (in.stim_ended)   play(MoveSound::StimEnd);
    if (in.stim_ready)   play(MoveSound::StimReady);
    if (in.stim_denied)  play(MoveSound::StimDenied);

    was_ground_   = ground;
    was_sliding_  = sliding;
    was_mantling_ = in.mantling;
    was_climbing_ = in.climbing;
    was_shooting_ = in.grapple_shooting;
    vel_z_        = in.vel_z;
}

#if SB_WITH_POGO
void MovementSounds::pogo(uint32_t events, float land_speed, bool audible) {
    if (!audible) return;
    if (events & PA_EV_POGO)                      audio.play(MoveSound::PogoBounce);
    if (events & PA_EV_JUMP)                      audio.play(MoveSound::Jump);
    if (events & (PA_EV_DASH | PA_EV_SPRINT_BURST)) audio.play(MoveSound::Dash);
    if (events & PA_EV_AIR_STALL)                 audio.play(MoveSound::DoubleJump);
    if (events & PA_EV_DIVE)                      audio.play(MoveSound::Dive);
    if (events & (PA_EV_ATTACK | PA_EV_COMBO_STEP)) audio.play(MoveSound::Swing);
    if (land_speed > 2.0f)                        audio.play(MoveSound::Land, ramp(3.0f, 32.0f, land_speed));
}

#endif
void MovementSounds::frame(float dt, bool audible) {
    audio.tick(dt);
    if (!audible) {
        audio.stop_loops();
        return;
    }
    for (int i = 0; i < MovementAudio::kLoops; ++i) {
        const Goal& g = goals_[static_cast<size_t>(i)];
        audio.set_loop(static_cast<MoveLoop>(i), g.level, g.speed, g.pan);
    }
}

} // namespace sb
