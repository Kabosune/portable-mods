#pragma once

// Movement sounds: every one is synthesized here from filtered noise and sine layers, so the set shares
// one character and ships no audio files. No SDL dependency: the app mixes it into its one audio stream
// and the tests render it directly.
//
//   MovementAudio   the synth (one-shots, speed-following loops, volume, mute)
//   MovementSounds  turns movement state and events into calls on the synth

#include <array>
#include <cstdint>
#include <mutex>

namespace sb {

enum class MoveSound : uint8_t {
    Jump, DoubleJump, SlideJump, WallJump, WallRunStart, WallStep, ClimbStep, SlideStart, Land,
    GrappleFire, GrappleAttach, GrappleMiss, GrappleRelease, Mantle, Boost, Dash, TapStrafe,
#if SB_WITH_POGO
    PogoBounce, Dive, Swing,
#endif
    StimStart, StimEnd, StimReady, StimDenied,
    Count
};
enum class MoveLoop : uint8_t { WallRun, Slide, Reel, Count };

class MovementAudio {
public:
    static constexpr int   kLoops         = static_cast<int>(MoveLoop::Count);
    static constexpr float kDefaultVolume = 0.7f;

    void  set_volume(float v); // 0..1.5
    float volume() const;
    void  set_muted(bool m);
    bool  muted() const;

    // strength 0..1 (impact, speed), pan -1..1. Repeats within a short per-sound gap are ignored.
    void play(MoveSound s, float strength = 0.5f, float pan = 0.0f);
    // Must be repeated every frame: a loop that is no longer refreshed fades out by itself.
    void set_loop(MoveLoop l, float level, float speed, float pan = 0.0f);
    void stop_loops();  // Quick fade: reset, respawn, mode change, menu, focus loss
    void silence();     // Drop everything at once, for a paused device
    void tick(float dt); // Game time, once per frame

    void mix(float* stereo, int frames, int rate); // Adds to the buffer and keeps it within -1..1

    int   play_count(MoveSound s) const; // Sounds asked for since the start (also when muted)
    float loop_level(MoveLoop l) const;  // Level the loop is heading for
    bool  idle() const;                  // Nothing left to hear

private:
    struct Filter { float a = 0, b = 0; };
    struct Voice {
        bool   on = false, tone = false;
        float  wait = 0, age = 0, attack = 0, tau = 0, length = 0, gain = 0;
        float  f0 = 0, f1 = 0, q = 1, phase = 0, left = 1, right = 1;
        Filter filter;
    };
    struct Loop {
        float  goal = 0, speed_goal = 0, pan_goal = 0;
        float  level = 0, speed = 0, pan = 0;
        float  phase = 0, flutter = 0, flutter_goal = 0, flutter_wait = 0;
        Filter band, low;
    };
    static constexpr int kVoices = 40;

    mutable std::mutex mutex_;
    std::array<Voice, kVoices> voices_{};
    std::array<Loop, kLoops>   loops_{};
    std::array<int, static_cast<size_t>(MoveSound::Count)>   counts_{};
    std::array<float, static_cast<size_t>(MoveSound::Count)> gap_{}; // Seconds until the sound may repeat
    float    volume_   = kDefaultVolume;
    bool     muted_    = false;
    float    gain_     = kDefaultVolume; // Follows volume and mute without a click
    float    fresh_    = 0.0f;           // Seconds the loop goals stay valid
    float    unmixed_  = 0.0f;           // Game time since the device last asked for sound
    bool     quick_    = false;          // Loops are stopping, not easing out
    uint32_t seed_     = 0x2F6E2B1u;

    float noise();
    static float band(Filter& f, float in, float g, float k);
};

// One movement substep of the normal (FPS) mode, as the solvers reported it.
struct MoveSoundInput {
    float dt        = 0.0f;
    bool  on_ground = false;
    float speed     = 0.0f; // Horizontal, m/s
    float vel_z     = 0.0f;
    float wall_pan  = 0.0f; // Side the wall is on, -1 left .. 1 right
    bool  jumped = false, air_jumped = false, slide_jumped = false, wall_jumped = false, dashed = false,
          tap_strafed = false, wall_run_started = false;
    bool  slide_boosted = false; // This slide started with a speed boost
    bool  wall_running = false, sliding = false, climbing = false, mantling = false;
    bool  boosted = false; // Superglide, ledge boost, mantle jump, grapple jump, dash jump
    bool  grapple_fired = false, grapple_attached = false, grapple_released = false;
    bool  grapple_shooting = false, grapple_pulling = false;
    float rope_length = 0.0f;
    bool  stim_started = false, stim_ended = false, stim_ready = false, stim_denied = false;
};

class MovementSounds {
public:
    MovementAudio audio;

    void reset(); // Player was moved or the mode changed: forget the past and stop the loops
    void step(const MoveSoundInput& in, bool audible);
#if SB_WITH_POGO
    // Pogo Action: PA_EV_* bits and landing speed since the last frame.
    void pogo(uint32_t events, float land_speed, bool audible);
#endif
    void frame(float dt, bool audible); // Once per rendered frame, after the substeps

private:
    struct Goal { float level = 0, speed = 0, pan = 0; };
    std::array<Goal, MovementAudio::kLoops> goals_{};
    bool  was_ground_ = true, was_sliding_ = false, was_mantling_ = false, was_shooting_ = false, was_climbing_ = false;
    float vel_z_ = 0, air_ = 0, step_ = 0, rope_ = 0, reel_ = 0, since_slide_ = 9;
    int   foot_ = 0;
};

} // namespace sb
