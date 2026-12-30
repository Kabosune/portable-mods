#pragma once

#include <cstdint>
#include <mutex>

namespace sb {

// Lightweight procedural float-PCM weapon & hit-confirm synthesizer (48 kHz stereo).
// Zero OS/SDL dependencies so both the live SDL3 audio stream and headless unit tests
// exercise the exact same synthesis code.
class WeaponAudioSynth {
public:
    static constexpr int kSampleRate = 48000;
    static constexpr int kChannels   = 2;
    static constexpr int kMaxVoices  = 16;

    WeaponAudioSynth() = default;

    void set_volume(float vol);
    void set_muted(bool muted);
    void set_hit_confirm_enabled(bool enabled);

    float volume() const;
    bool  muted() const;
    bool  hit_confirm_enabled() const;

    // Trigger a short punchy gunshot (~105 ms) with slight per-shot pitch randomization.
    // pitch / length scale the procedural shot per weapon (1 = original auto rifle).
    void trigger_gunshot(float pitch = 1.0f, float length = 1.0f);
    // Trigger a distinct pump-action shotgun blast (deep chest thump + wide blast + mechanical pump rack).
    void trigger_shotgun_blast();
    // Trigger a crisp high-pitched hit-confirm tick/ping (~36 ms) when enabled.
    void trigger_hit_confirm(float gain = 1.0f);
    // Trigger a distinct two-note rising headshot "ding" (~140 ms) when hit-confirm is enabled.
    void trigger_headshot_confirm(float pitch = 0);
    // Trigger a low punchy player-damaged thud (~110 ms) for 1v1 Duel Arena feedback.
    void trigger_player_damaged(bool headshot = false);
    // Short metallic bolt-handling click for one bolt-action phase (1 = lift, 2 = pull back, 3 = push forward).
    void trigger_bolt_mech(int stage);
    // Crisp two-part "clack-tick" when the bolt locks: the next shot is ready.
    void trigger_bolt_ready(float pitch = 1.0f);
    // Bright crackling shatter when a clay disc breaks (~150 ms).
    void trigger_disc_break();
    // An explosion. size 0.3 = a small rocket .. 1.5 = a big charge; gain 0..1 = by distance.
    void trigger_explosion(float size, float gain = 1.0f);
    // The hollow thump of a launcher, or of a thrown grenade with a high pitch and little gain.
    void trigger_launch(float pitch = 1.0f, float gain = 1.0f);
    // An electric crackle (~120 ms).
    void trigger_zap(float gain = 1.0f);
    // Half a second of fire (pitch 1) or hissing smoke (pitch 3). Ask again while it goes on.
    void trigger_burning(float pitch = 1.0f, float gain = 1.0f);
    // A low swelling hum of a pull, length in seconds.
    void trigger_pull_hum(float seconds, float gain = 1.0f);
    // Silence all active voices immediately.
    void clear_voices();

    // Render `frame_count` interleaved stereo float samples into `out_stereo` (size >= frame_count * 2).
    // Always outputs finite samples soft-limited to [-1, +1].
    void render_stereo(float* out_stereo, int frame_count);

    int active_voice_count() const;

private:
    enum class VoiceKind : uint8_t {
        None = 0,
        Gunshot,
        ShotgunBlast,
        HitConfirm,
        HeadshotConfirm,
        PlayerDamaged,
        BoltMech,
        BoltReady,
        DiscBreak,
        Explosion,
        Launch,
        Zap,
        Burning,
        PullHum,
    };

    struct Voice {
        VoiceKind kind           = VoiceKind::None;
        int       sample_index   = 0;
        int       total_samples  = 0;
        float     pitch_mult     = 1.0f;
        float     gain           = 1.0f;
        float     phase_body     = 0.0f;
        float     phase_overtone = 0.0f;
        float     lp_body_l      = 0.0f;
        float     lp_body_r      = 0.0f;
        float     hp_prev_in     = 0.0f;
        float     hp_prev_out    = 0.0f;
        float     bp_lp_state    = 0.0f;
        int       variant        = 0;
        uint32_t  rng_state      = 1u;
    };

    static uint32_t next_u32(uint32_t& state);
    static float    next_signed_unit(uint32_t& state);
    Voice&          alloc_voice_locked();
    void            start(VoiceKind kind, float seconds, float pitch, float gain);

    mutable std::mutex mutex_;
    Voice              voices_[kMaxVoices]{};
    uint32_t           seed_counter_        = 0x9E3779B9u;
    float              volume_              = 0.70f;
    bool               muted_               = false;
    bool               hit_confirm_enabled_ = true;
};

} // namespace sb
