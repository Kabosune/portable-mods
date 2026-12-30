#include "weapon_audio.h"
#include "math_types.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sb {

uint32_t WeaponAudioSynth::next_u32(uint32_t& state) {
    uint32_t x = state ? state : 0x6D2B79F5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return x;
}

float WeaponAudioSynth::next_signed_unit(uint32_t& state) {
    // Map upper 24 bits uniformly to [-1.0, +1.0]
    const uint32_t bits = next_u32(state) >> 8;
    return (static_cast<float>(bits) / 8388607.5f) - 1.0f;
}

WeaponAudioSynth::Voice& WeaponAudioSynth::alloc_voice_locked() {
    int oldest_idx = 0;
    int oldest_age = -1;
    for (int i = 0; i < kMaxVoices; ++i) {
        if (voices_[i].kind == VoiceKind::None) {
            return voices_[i];
        }
        if (voices_[i].sample_index > oldest_age) {
            oldest_age = voices_[i].sample_index;
            oldest_idx = i;
        }
    }
    return voices_[oldest_idx];
}

void WeaponAudioSynth::set_volume(float vol) {
    std::lock_guard<std::mutex> lock(mutex_);
    volume_ = std::clamp(vol, 0.0f, 1.5f);
}

void WeaponAudioSynth::set_muted(bool muted) {
    std::lock_guard<std::mutex> lock(mutex_);
    muted_ = muted;
}

void WeaponAudioSynth::set_hit_confirm_enabled(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    hit_confirm_enabled_ = enabled;
}

float WeaponAudioSynth::volume() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return volume_;
}

bool WeaponAudioSynth::muted() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return muted_;
}

bool WeaponAudioSynth::hit_confirm_enabled() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return hit_confirm_enabled_;
}

void WeaponAudioSynth::trigger_gunshot(float pitch, float length) {
    std::lock_guard<std::mutex> lock(mutex_);
    Voice& v = alloc_voice_locked();
    v = {};
    v.kind          = VoiceKind::Gunshot;
    v.sample_index  = 0;
    const float len = std::clamp(length, 0.5f, 3.0f);
    v.total_samples = static_cast<int>(static_cast<float>((kSampleRate * 105) / 1000) * len); // 105 ms crisp shot (x length)
    seed_counter_  += 0x9E3779B9u;
    v.rng_state     = seed_counter_ ^ 0xA511E9B3u;
    // Slight pitch randomization (+/-4.5%) so rapid full-auto sounds natural & non-fatiguing
    const float jitter = next_signed_unit(v.rng_state);
    v.pitch_mult = (1.0f + jitter * 0.045f) * std::clamp(pitch, 0.3f, 2.0f);
}

void WeaponAudioSynth::trigger_shotgun_blast() {
    std::lock_guard<std::mutex> lock(mutex_);
    Voice& v = alloc_voice_locked();
    v = {};
    v.kind          = VoiceKind::ShotgunBlast;
    v.sample_index  = 0;
    v.total_samples = (kSampleRate * 540) / 1000; // 210 ms boom + mechanical pump rack at 280..480 ms
    seed_counter_  += 0x9E3779B9u;
    v.rng_state     = seed_counter_ ^ 0xD1B54A32u;
    const float jitter = next_signed_unit(v.rng_state);
    v.pitch_mult = 1.0f + jitter * 0.03f;
}

void WeaponAudioSynth::trigger_hit_confirm(float gain) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!hit_confirm_enabled_) return;
    Voice& v = alloc_voice_locked();
    v = {};
    v.kind          = VoiceKind::HitConfirm;
    v.gain          = std::clamp(gain, 0.0f, 1.0f);
    v.sample_index  = 0;
    v.total_samples = (kSampleRate * 36) / 1000; // 36 ms crisp tick/ping
    seed_counter_  += 0x7F4A7C15u;
    v.rng_state     = seed_counter_ ^ 0x3C6EF372u;
    const float jitter = next_signed_unit(v.rng_state);
    v.pitch_mult = 1.0f + jitter * 0.015f;
}

void WeaponAudioSynth::trigger_headshot_confirm(float pitch) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!hit_confirm_enabled_) return;
    Voice& v = alloc_voice_locked();
    v = {};
    v.kind          = VoiceKind::HeadshotConfirm;
    v.sample_index  = 0;
    v.total_samples = (kSampleRate * 140) / 1000; // 140 ms two-note ding
    seed_counter_  += 0x7F4A7C15u;
    v.rng_state     = seed_counter_ ^ 0x5BD1E995u;
    v.pitch_mult    = pitch > 0 ? pitch : 1.0f + next_signed_unit(v.rng_state) * 0.01f;
}

void WeaponAudioSynth::trigger_player_damaged(bool headshot) {
    std::lock_guard<std::mutex> lock(mutex_);
    Voice& v = alloc_voice_locked();
    v = {};
    v.kind          = VoiceKind::PlayerDamaged;
    v.sample_index  = 0;
    v.total_samples = (kSampleRate * (headshot ? 155 : 110)) / 1000;
    seed_counter_  += 0x6C8E9CF5u;
    v.rng_state     = seed_counter_ ^ 0x27D4EB2Du;
    v.pitch_mult    = headshot ? 1.35f : 1.0f;
}

void WeaponAudioSynth::trigger_bolt_mech(int stage) {
    std::lock_guard<std::mutex> lock(mutex_);
    Voice& v = alloc_voice_locked();
    v = {};
    v.kind          = VoiceKind::BoltMech;
    v.sample_index  = 0;
    // 1 = handle lift (short click), 2 = pull back (longer slide), 3 = push forward (slide)
    v.variant       = std::clamp(stage, 1, 3);
    v.total_samples = (kSampleRate * (v.variant == 1 ? 32 : (v.variant == 2 ? 70 : 60))) / 1000;
    seed_counter_  += 0x2545F491u;
    v.rng_state     = seed_counter_ ^ 0x1B873593u;
    v.pitch_mult    = (v.variant == 1 ? 1.25f : (v.variant == 2 ? 0.85f : 1.0f)) * (1.0f + next_signed_unit(v.rng_state) * 0.03f);
}

void WeaponAudioSynth::trigger_bolt_ready(float pitch) {
    std::lock_guard<std::mutex> lock(mutex_);
    Voice& v = alloc_voice_locked();
    v = {};
    v.kind          = VoiceKind::BoltReady;
    v.sample_index  = 0;
    v.total_samples = (kSampleRate * 75) / 1000; // 75 ms clack + bright tick
    seed_counter_  += 0x2545F491u;
    v.rng_state     = seed_counter_ ^ 0x68E31DA4u;
    v.pitch_mult    = pitch * (1.0f + next_signed_unit(v.rng_state) * 0.01f);
}

void WeaponAudioSynth::start(VoiceKind kind, float seconds, float pitch, float gain) {
    if (gain < 0.02f) return;
    std::lock_guard<std::mutex> lock(mutex_);
    Voice& v = alloc_voice_locked();
    v = {};
    v.kind          = kind;
    v.total_samples = static_cast<int>(seconds * static_cast<float>(kSampleRate));
    seed_counter_  += 0x9E3779B9u;
    v.rng_state     = seed_counter_ | 1u;
    v.pitch_mult    = std::clamp(pitch, 0.2f, 4.0f) * (1.0f + 0.05f * next_signed_unit(v.rng_state));
    v.gain          = std::clamp(gain, 0.0f, 1.0f);
}

void WeaponAudioSynth::trigger_explosion(float size, float gain) {
    const float s = std::clamp(size, 0.2f, 1.6f);
    start(VoiceKind::Explosion, 0.35f + 0.55f * s, 1.55f - 0.55f * s, gain * std::min(1.0f, 0.5f + 0.5f * s));
}
void WeaponAudioSynth::trigger_launch(float pitch, float gain) { start(VoiceKind::Launch, 0.22f, pitch, gain); }
void WeaponAudioSynth::trigger_zap(float gain) { start(VoiceKind::Zap, 0.12f, 1.0f, gain); }
void WeaponAudioSynth::trigger_burning(float pitch, float gain) { start(VoiceKind::Burning, 0.55f, pitch, gain); }
void WeaponAudioSynth::trigger_pull_hum(float seconds, float gain) { start(VoiceKind::PullHum, std::clamp(seconds, 0.2f, 4.0f), 1.0f, gain); }

void WeaponAudioSynth::trigger_disc_break() {
    std::lock_guard<std::mutex> lock(mutex_);
    Voice& v = alloc_voice_locked();
    v = {};
    v.kind          = VoiceKind::DiscBreak;
    v.sample_index  = 0;
    v.total_samples = (kSampleRate * 150) / 1000;
    seed_counter_  += 0x2545F491u;
    v.rng_state     = seed_counter_ ^ 0x7A3C9E11u;
    v.pitch_mult    = 1.0f + next_signed_unit(v.rng_state) * 0.06f;
}

void WeaponAudioSynth::clear_voices() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& v : voices_) {
        v = {};
    }
}

int WeaponAudioSynth::active_voice_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    int count = 0;
    for (const auto& v : voices_) {
        if (v.kind != VoiceKind::None) count++;
    }
    return count;
}

void WeaponAudioSynth::render_stereo(float* out_stereo, int frame_count) {
    if (!out_stereo || frame_count <= 0) return;

    std::lock_guard<std::mutex> lock(mutex_);
    if (muted_ || volume_ <= 0.0001f) {
        std::memset(out_stereo, 0, static_cast<size_t>(frame_count) * kChannels * sizeof(float));
        // Advance active voices so unmuting later does not replay stale shots
        for (auto& v : voices_) {
            if (v.kind == VoiceKind::None) continue;
            v.sample_index += frame_count;
            if (v.sample_index >= v.total_samples) {
                v.kind = VoiceKind::None;
            }
        }
        return;
    }

    constexpr float kInvSr    = 1.0f / static_cast<float>(kSampleRate);
    constexpr float kTwoPi    = 2.0f * kPi;
    // Filter coefficients at 48 kHz
    constexpr float kHpAlpha  = 0.88f; // High-pass ~1.0 kHz for transient crack
    constexpr float kBpLp     = 0.42f; // Low-pass ~5.0 kHz to keep crack smooth, not harsh
    constexpr float kTailLp   = 0.14f; // Low-pass ~1.1 kHz for punchy low-mid blast tail

    const float master_gain = volume_;

    for (int f = 0; f < frame_count; ++f) {
        float mix_l = 0.0f;
        float mix_r = 0.0f;

        for (auto& v : voices_) {
            if (v.kind == VoiceKind::None) continue;

            const int i = v.sample_index;
            if (i >= v.total_samples) {
                v.kind = VoiceKind::None;
                continue;
            }

            const float t = static_cast<float>(i) * kInvSr;
            const int rem = v.total_samples - i;

            if (v.kind == VoiceKind::Gunshot) {
                // Smooth 1.2 ms attack & 12 ms cosine fade-out at end
                const float attack = std::min(1.0f, t / 0.0012f);
                const float fade_out = (rem < 576)
                    ? (0.5f - 0.5f * std::cos(kPi * static_cast<float>(rem) / 576.0f))
                    : 1.0f;

                // 1. Punchy low-mid thump: exponential pitch sweep 195 Hz -> 52 Hz
                const float body_freq = (52.0f + 143.0f * std::exp(-t / 0.016f)) * v.pitch_mult;
                v.phase_body += kTwoPi * body_freq * kInvSr;
                if (v.phase_body > kTwoPi) v.phase_body -= kTwoPi;
                const float body_env = std::exp(-t / 0.028f);
                const float body = std::sin(v.phase_body) * body_env * 0.72f;

                // 2. Band-shaped transient crack (1.0..5.0 kHz)
                const float white_l = next_signed_unit(v.rng_state);
                const float white_r = 0.75f * white_l + 0.25f * next_signed_unit(v.rng_state);
                const float hp = kHpAlpha * (v.hp_prev_out + white_l - v.hp_prev_in);
                v.hp_prev_in  = white_l;
                v.hp_prev_out = hp;
                v.bp_lp_state += (hp - v.bp_lp_state) * kBpLp;
                const float crack_env = std::exp(-t / 0.015f);
                const float crack = v.bp_lp_state * crack_env * 0.78f;

                // 3. Low-mid blast tail (subtle stereo width)
                v.lp_body_l += (white_l - v.lp_body_l) * kTailLp;
                v.lp_body_r += (white_r - v.lp_body_r) * kTailLp;
                const float tail_env = std::exp(-t / 0.036f);
                const float tail_l = v.lp_body_l * tail_env * 0.65f;
                const float tail_r = v.lp_body_r * tail_env * 0.65f;

                const float env = attack * fade_out;
                mix_l += (body + crack + tail_l) * env;
                mix_r += (body + crack + tail_r) * env;
            } else if (v.kind == VoiceKind::ShotgunBlast) {
                const float attack = std::min(1.0f, t / 0.0018f);
                const float fade_out = (rem < 640)
                    ? (0.5f - 0.5f * std::cos(kPi * static_cast<float>(rem) / 640.0f))
                    : 1.0f;

                // 1. Heavy 12-gauge sub-boom: 135 Hz -> 36 Hz
                const float sub_freq = (36.0f + 99.0f * std::exp(-t / 0.028f)) * v.pitch_mult;
                v.phase_body += kTwoPi * sub_freq * kInvSr;
                if (v.phase_body > kTwoPi) v.phase_body -= kTwoPi;
                const float sub_env = std::exp(-t / 0.060f);
                const float sub = std::sin(v.phase_body) * sub_env * 0.92f;

                // 2. Wide stereo blast scatter noise
                const float white_l = next_signed_unit(v.rng_state);
                const float white_r = 0.45f * white_l + 0.55f * next_signed_unit(v.rng_state);
                const float hp = kHpAlpha * (v.hp_prev_out + white_l - v.hp_prev_in);
                v.hp_prev_in  = white_l;
                v.hp_prev_out = hp;
                v.bp_lp_state += (hp - v.bp_lp_state) * 0.52f;
                const float blast_crack = v.bp_lp_state * std::exp(-t / 0.032f) * 0.86f;

                v.lp_body_l += (white_l - v.lp_body_l) * 0.11f;
                v.lp_body_r += (white_r - v.lp_body_r) * 0.11f;
                const float blast_tail = std::exp(-t / 0.075f) * 0.88f;

                // 3. Mechanical pump-action rack ("chk-chk" at 285 ms and 415 ms)
                float pump = 0.0f;
                if (t >= 0.285f && t < 0.355f) {
                    const float tp = t - 0.285f;
                    const float pe = std::sin(std::min(1.0f, tp / 0.070f) * kPi) * std::exp(-tp / 0.028f);
                    v.phase_overtone += kTwoPi * (1450.0f * v.pitch_mult) * kInvSr;
                    if (v.phase_overtone > kTwoPi) v.phase_overtone -= kTwoPi;
                    pump = (v.bp_lp_state * 0.38f + std::sin(v.phase_overtone) * 0.14f) * pe;
                } else if (t >= 0.415f && t < 0.490f) {
                    const float tp = t - 0.415f;
                    const float pe = std::sin(std::min(1.0f, tp / 0.075f) * kPi) * std::exp(-tp / 0.026f);
                    v.phase_overtone += kTwoPi * (1850.0f * v.pitch_mult) * kInvSr;
                    if (v.phase_overtone > kTwoPi) v.phase_overtone -= kTwoPi;
                    pump = (v.bp_lp_state * 0.42f + std::sin(v.phase_overtone) * 0.18f) * pe;
                }

                const float env = attack * fade_out;
                mix_l += (sub + blast_crack + v.lp_body_l * blast_tail + pump) * env;
                mix_r += (sub + blast_crack + v.lp_body_r * blast_tail + pump) * env;
            } else if (v.kind == VoiceKind::HitConfirm) {
                // Crisp dual-harmonic tick/ping (~36 ms)
                const float attack = std::min(1.0f, t / 0.0006f);
                const float fade_out = (rem < 240)
                    ? (0.5f - 0.5f * std::cos(kPi * static_cast<float>(rem) / 240.0f))
                    : 1.0f;

                const float f1 = 2250.0f * v.pitch_mult;
                const float f2 = 3375.0f * v.pitch_mult;
                v.phase_body     += kTwoPi * f1 * kInvSr;
                v.phase_overtone += kTwoPi * f2 * kInvSr;
                if (v.phase_body > kTwoPi) v.phase_body -= kTwoPi;
                if (v.phase_overtone > kTwoPi) v.phase_overtone -= kTwoPi;

                const float tone_env  = std::exp(-t / 0.011f);
                const float click_env = std::exp(-t / 0.0018f);
                const float click = next_signed_unit(v.rng_state) * click_env * 0.25f;
                const float ping = (std::sin(v.phase_body) * 0.68f + std::sin(v.phase_overtone) * 0.32f) * tone_env * 0.55f;
                const float s = (ping + click) * attack * fade_out * v.gain;
                mix_l += s;
                mix_r += s;
            } else if (v.kind == VoiceKind::HeadshotConfirm) {
                // Bright two-note rising "ding" (~140 ms): 1.6 kHz bell, then a perfect fifth up at 45 ms
                const float attack = std::min(1.0f, t / 0.0008f);
                const float fade_out = (rem < 480)
                    ? (0.5f - 0.5f * std::cos(kPi * static_cast<float>(rem) / 480.0f))
                    : 1.0f;
                const bool second = t >= 0.045f;
                const float f1 = (second ? 2400.0f : 1600.0f) * v.pitch_mult;
                v.phase_body     += kTwoPi * f1 * kInvSr;
                v.phase_overtone += kTwoPi * f1 * 2.76f * kInvSr; // inharmonic bell partial
                if (v.phase_body > kTwoPi) v.phase_body -= kTwoPi;
                if (v.phase_overtone > kTwoPi) v.phase_overtone -= kTwoPi;
                const float tn = second ? (t - 0.045f) : t;
                const float env = std::exp(-tn / (second ? 0.050f : 0.022f));
                const float bell = (std::sin(v.phase_body) * 0.75f + std::sin(v.phase_overtone) * 0.18f) * env * 0.62f;
                const float s = bell * attack * fade_out;
                mix_l += s;
                mix_r += s;
            } else if (v.kind == VoiceKind::PlayerDamaged) {
                // Punchy low body impact thud + crisp armor/helmet crunch on headshot
                const float attack = std::min(1.0f, t / 0.0012f);
                const float fade_out = (rem < 480)
                    ? (0.5f - 0.5f * std::cos(kPi * static_cast<float>(rem) / 480.0f))
                    : 1.0f;
                const float thud_freq = (48.0f + 92.0f * std::exp(-t / 0.022f)) * v.pitch_mult;
                v.phase_body += kTwoPi * thud_freq * kInvSr;
                if (v.phase_body > kTwoPi) v.phase_body -= kTwoPi;
                const float thud = std::sin(v.phase_body) * std::exp(-t / 0.036f) * 0.85f;
                const float noise = next_signed_unit(v.rng_state);
                v.lp_body_l += (noise - v.lp_body_l) * 0.18f;
                const float crunch = v.lp_body_l * std::exp(-t / 0.020f) * (v.pitch_mult > 1.1f ? 0.65f : 0.35f);
                const float s = (thud + crunch) * attack * fade_out;
                mix_l += s;
                mix_r += s;
            } else if (v.kind == VoiceKind::BoltMech) {
                // Metallic bolt handling: band-passed noise "scrape" + short ringing steel partial
                const float attack = std::min(1.0f, t / 0.0006f);
                const float fade_out = (rem < 240)
                    ? (0.5f - 0.5f * std::cos(kPi * static_cast<float>(rem) / 240.0f))
                    : 1.0f;
                const float white = next_signed_unit(v.rng_state);
                const float hp = kHpAlpha * (v.hp_prev_out + white - v.hp_prev_in);
                v.hp_prev_in  = white;
                v.hp_prev_out = hp;
                v.bp_lp_state += (hp - v.bp_lp_state) * 0.30f;
                const bool slide = v.variant >= 2;
                const float scrape_env = slide ? (std::sin(std::min(1.0f, t / 0.060f) * kPi) * 0.55f + std::exp(-t / 0.006f) * 0.6f)
                                               : std::exp(-t / 0.005f);
                v.phase_body += kTwoPi * 2900.0f * v.pitch_mult * kInvSr;
                if (v.phase_body > kTwoPi) v.phase_body -= kTwoPi;
                const float ring = std::sin(v.phase_body) * std::exp(-t / 0.009f) * 0.22f;
                const float s = (v.bp_lp_state * scrape_env * 0.42f + ring) * attack * fade_out;
                mix_l += s * 0.9f;
                mix_r += s;
            } else if (v.kind == VoiceKind::BoltReady) {
                // Bolt locks: low "clack" thunk then a bright high tick 18 ms later (the ready cue)
                const float attack = std::min(1.0f, t / 0.0005f);
                const float fade_out = (rem < 240)
                    ? (0.5f - 0.5f * std::cos(kPi * static_cast<float>(rem) / 240.0f))
                    : 1.0f;
                const float white = next_signed_unit(v.rng_state);
                v.lp_body_l += (white - v.lp_body_l) * 0.35f;
                const float clack = v.lp_body_l * std::exp(-t / 0.007f) * 0.55f;
                v.phase_body += kTwoPi * (420.0f * v.pitch_mult) * kInvSr;
                if (v.phase_body > kTwoPi) v.phase_body -= kTwoPi;
                const float thunk = std::sin(v.phase_body) * std::exp(-t / 0.012f) * 0.35f;
                float tick = 0.0f;
                if (t >= 0.018f) {
                    const float tt = t - 0.018f;
                    v.phase_overtone += kTwoPi * (3600.0f * v.pitch_mult) * kInvSr;
                    if (v.phase_overtone > kTwoPi) v.phase_overtone -= kTwoPi;
                    tick = std::sin(v.phase_overtone) * std::exp(-tt / 0.010f) * 0.30f;
                }
                const float s = (clack + thunk + tick) * attack * fade_out;
                mix_l += s;
                mix_r += s;
            } else if (v.kind == VoiceKind::DiscBreak) {
                // Clay shatter: grainy bright crackle + brittle high partials
                const float attack = std::min(1.0f, t / 0.0008f);
                const float fade_out = (rem < 480)
                    ? (0.5f - 0.5f * std::cos(kPi * static_cast<float>(rem) / 480.0f))
                    : 1.0f;
                const float white_l = next_signed_unit(v.rng_state);
                const float white_r = 0.5f * white_l + 0.5f * next_signed_unit(v.rng_state);
                const float hp = kHpAlpha * (v.hp_prev_out + white_l - v.hp_prev_in);
                v.hp_prev_in  = white_l;
                v.hp_prev_out = hp;
                const float grains = 0.55f + 0.45f * std::fabs(std::sin(t * 210.0f * v.pitch_mult));
                const float crackle = hp * std::exp(-t / 0.045f) * grains * 0.70f;
                v.phase_body     += kTwoPi * 3150.0f * v.pitch_mult * kInvSr;
                v.phase_overtone += kTwoPi * 4870.0f * v.pitch_mult * kInvSr;
                if (v.phase_body > kTwoPi) v.phase_body -= kTwoPi;
                if (v.phase_overtone > kTwoPi) v.phase_overtone -= kTwoPi;
                const float brittle = (std::sin(v.phase_body) * 0.6f + std::sin(v.phase_overtone) * 0.4f) * std::exp(-t / 0.020f) * 0.25f;
                v.lp_body_l += (white_r - v.lp_body_l) * 0.25f;
                const float s_l = (crackle + brittle) * attack * fade_out;
                const float s_r = (crackle * 0.6f + v.lp_body_l * std::exp(-t / 0.040f) * 0.30f + brittle) * attack * fade_out;
                mix_l += s_l;
                mix_r += s_r;
            } else if (v.kind >= VoiceKind::Explosion) {
                const float len = static_cast<float>(v.total_samples) * kInvSr;
                const float edge = std::min({1.0f, t / 0.002f, static_cast<float>(rem) / 960.0f});
                const float white = next_signed_unit(v.rng_state);
                float s = 0.0f, wide = 0.0f;
                if (v.kind == VoiceKind::Explosion) { // a falling boom under a long dark rumble
                    v.phase_body += kTwoPi * (30.0f + 85.0f * std::exp(-t / 0.05f)) * v.pitch_mult * kInvSr;
                    v.lp_body_l += (white - v.lp_body_l) * (0.03f + 0.25f * std::exp(-t / 0.04f));
                    v.lp_body_r += (next_signed_unit(v.rng_state) - v.lp_body_r) * 0.05f;
                    const float fall = std::exp(-3.6f * t / len);
                    s = std::sin(v.phase_body) * std::exp(-t / (0.22f * len)) * 0.85f + v.lp_body_l * fall * 1.5f;
                    wide = v.lp_body_r * fall * 0.7f;
                } else if (v.kind == VoiceKind::Launch) {
                    v.phase_body += kTwoPi * (62.0f + 130.0f * std::exp(-t / 0.03f)) * v.pitch_mult * kInvSr;
                    v.lp_body_l += (white - v.lp_body_l) * 0.12f;
                    s = std::sin(v.phase_body) * std::exp(-t / 0.055f) * 0.8f + v.lp_body_l * std::exp(-t / 0.05f) * 0.9f;
                } else if (v.kind == VoiceKind::Zap) {
                    const float hp = kHpAlpha * (v.hp_prev_out + white - v.hp_prev_in);
                    v.hp_prev_in = white;
                    v.hp_prev_out = hp;
                    v.phase_body += kTwoPi * 118.0f * v.pitch_mult * kInvSr;
                    s = hp * (std::sin(v.phase_body) > 0.35f ? 1.0f : 0.12f) * std::exp(-t / 0.05f) * 0.42f;
                } else if (v.kind == VoiceKind::Burning) {
                    v.lp_body_l += (white - v.lp_body_l) * std::min(0.6f, 0.05f * v.pitch_mult);
                    v.phase_body += kTwoPi * 11.0f * kInvSr;
                    const float swell = std::sin(kPi * t / len);
                    s = v.lp_body_l * swell * (0.8f + 0.2f * std::sin(v.phase_body)) * (v.pitch_mult > 2.0f ? 0.35f : 1.1f);
                } else {
                    v.phase_body     += kTwoPi * (48.0f + 34.0f * t / len) * kInvSr;
                    v.phase_overtone += kTwoPi * (72.5f + 51.0f * t / len) * kInvSr;
                    s = (std::sin(v.phase_body) + 0.5f * std::sin(v.phase_overtone)) * 0.4f * std::sin(kPi * std::min(1.0f, 0.15f + 0.85f * t / len));
                }
                if (v.phase_body > kTwoPi) v.phase_body -= kTwoPi;
                if (v.phase_overtone > kTwoPi) v.phase_overtone -= kTwoPi;
                mix_l += (s + wide) * edge * v.gain;
                mix_r += (s - wide) * edge * v.gain;
            }

            v.sample_index++;
            if (v.sample_index >= v.total_samples) {
                v.kind = VoiceKind::None;
            }
        }

        // Anti-clip soft limiter (guarantees finite output strictly in [-1, +1])
        out_stereo[f * 2 + 0] = std::tanh(mix_l * master_gain);
        out_stereo[f * 2 + 1] = std::tanh(mix_r * master_gain);
    }
}

} // namespace sb
