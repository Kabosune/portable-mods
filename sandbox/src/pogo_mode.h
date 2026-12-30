#pragma once

// Third-person Pogo Action mode: host adapter for mods/pogo-action.
// The core runs in Y-up meters (x right, y up, z back); the sandbox world is Z-up meters
// (x right, y forward, z up). Conversion: zup = (x, -z, y), yup = (X, Z, -Y).

#include "pogo_tower.h"
#include "pogo_spar.h"
#include "physics_world.h"
#include "pogo_action.h"
#include "range_common.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sb {

#if !SB_WITH_POGO
// Left out of this build. Only the saved values stay, so that saving does not lose them
struct PogoMode {
    static constexpr bool active = false;
    struct Tower {
        static constexpr bool active = false, hard = false;
        float best = 0.0f;
    } tower;
    pa_preset_id_t preset = PA_PRESET_PROTOTYPE;
    int quirks = 255;
    void set_preset(pa_preset_id_t p) { preset = p; }
    int  quirk_mask() const { return quirks; }
    void apply_quirk_mask(int m) { quirks = m; }
};
#else

inline Vec3 pogo_to_zup(const float y[3]) { return {y[0], -y[2], y[1]}; }
inline void pogo_to_yup(Vec3 z, float out[3]) {
    out[0] = z.x;
    out[1] = z.z;
    out[2] = -z.y;
}

// Per-frame host input already mapped to pogo actions (PA_BTN_* held mask).
struct PogoFrameInput {
    float    move_x  = 0.0f; // right +
    float    move_y  = 0.0f; // forward +
    uint32_t held    = 0;
    float    look_x  = 0.0f; // look stick right +
    float    look_y  = 0.0f; // look stick up +
    float    mouse_dx = 0.0f; // pixels, right +
    float    mouse_dy = 0.0f; // pixels, down +
};

// Pogo target: ground "enemy" or floating "lantern". Visual + hitbox only (no collision body).
struct PogoPost {
    int   id        = 0;
    Vec3  center{};           // Z-up
    Vec3  half{0.45f, 0.45f, 0.8f};
    int   hp        = 3;
    int   max_hp    = 3;
    bool  floating  = false;
    float flash     = 0.0f;   // hit flash (s)
    float respawn   = 0.0f;   // seconds until respawn when hp <= 0
    bool  hit_this_window = false;
};

class PogoMode {
public:
    TowerRun tower;
    PlayerMotion motion;
    Spar spar;
    void start_spar(int room=0);
    bool shortcut=false, medal=false, down=false;
    float recovery=0, swing_yaw=0;
    int swings=0;
    bool retry_down = false;
    float camera_lift = 0;
    void start_tower(bool timed, bool hard=false);
    void retry();
    float bounce_height(float speed) const;
    bool load_tune(const char* code);
    void export_tune(char (&code)[96]) const;
    bool in_reach(const PogoPost& p) const;
    bool           active = false;
    pa_preset_id_t preset = PA_PRESET_PROTOTYPE;
    pa_params_t    params{};
    pa_state_t     state{};
    pa_output_t    last_out{};
    int            tick_hz         = 60;   // Prototype engine tick
    bool           show_slash      = true;
    float          time_scale      = 1.0f;

    // Character (Z-up feet position) and floor flag from the last move
    Vec3 feet{};
    bool on_floor = true;

    // Telemetry
    int         pogo_total     = 0;
    int         hit_total      = 0;
    int         hitstop_total  = 0;
    float       slash_timer    = 0.0f;
    float       pogo_fx        = 0.0f;
    bool        use_model      = false; // host loaded the player model: skip the box actor
    float       peak_height    = 0.0f; // above the entry floor
    float       entry_floor_z  = 0.0f;
    std::string last_event;
    float       last_event_timer = 0.0f;

    // Sounds: everything since the host last read and cleared it
    uint32_t sound_events = 0;    // PA_EV_*; a held dive counts once
    float    sound_land   = 0.0f; // Fastest landing (m/s)

    std::vector<PogoPost> posts;

    PogoMode() { set_preset(PA_PRESET_PROTOTYPE); }

    void set_preset(pa_preset_id_t p);              // load preset values (keeps runtime state)
    void enter(PhysicsWorld& phys, float fps_yaw_rad); // start at the current character position
    void spawn_posts(PhysicsWorld& phys);           // ring of enemies + lantern stairs around the character
    void step(PhysicsWorld& phys, const PogoFrameInput& in, float real_dt);
    void append_render_boxes(std::vector<RenderBox>& out) const;
    ActorPose actor_pose() const;                   // player model pose (visible only with use_model)
    // Third-person camera with world collision. Returns eye position, basis and vertical FOV.
    void camera(const PhysicsWorld& phys, Vec3& eye, Vec3& right, Vec3& up, Vec3& forward, float& fovy) const;
    float fps_yaw_rad() const { return state.cam_yaw_deg * kDegToRad; } // core yaw == qm yaw convention

    // Quirk toggles packed as bits (persisted in sandbox_settings.ini), in pa_params_t field order.
    static constexpr int kQuirkCount = 8;
    int* quirk_field(int i) {
        int* f[kQuirkCount] = {&params.quirk_dash_double_move, &params.quirk_hitstop_short,
                               &params.quirk_pogo_any_hit, &params.quirk_pogo_double_on_damage,
                               &params.quirk_combo_dive_lock_always, &params.quirk_move_basis_pitch,
                               &params.quirk_stick_look_per_frame, &params.quirk_dash_no_input_friction};
        return (i >= 0 && i < kQuirkCount) ? f[i] : nullptr;
    }
    int quirk_mask() const {
        const int v[kQuirkCount] = {params.quirk_dash_double_move, params.quirk_hitstop_short,
                                    params.quirk_pogo_any_hit, params.quirk_pogo_double_on_damage,
                                    params.quirk_combo_dive_lock_always, params.quirk_move_basis_pitch,
                                    params.quirk_stick_look_per_frame, params.quirk_dash_no_input_friction};
        int m = 0;
        for (int i = 0; i < kQuirkCount; ++i) m |= (v[i] ? 1 : 0) << i;
        return m;
    }
    // Quirks follow the preset; the stick-look rate follows the per-frame quirk (2.5 deg/frame or 150 deg/s).
    void apply_quirk_mask(int m) {
        for (int i = 0; i < kQuirkCount; ++i) *quirk_field(i) = (m >> i) & 1;
        params.stick_look_deg = params.quirk_stick_look_per_frame ? 2.5f : 150.0f;
    }

private:
    struct Spark {
        Vec3 pos, velocity, color;
        float life, duration, stretch;
    };
    Spark sparks_[48]{};
    unsigned next_spark_=0;
    float trail_delay_=0;
    Vec3 lead_{};
    void burst(Vec3 origin, Vec3 color, int count, float spread, float rise, float duration);
    void reset_effects();
    uint32_t prev_held_       = 0;
    uint32_t latch_pressed_   = 0;
    uint32_t latch_released_  = 0;
    float    accum_           = 0.0f;
    bool     world_hit_window_ = false;
    uint32_t prev_events_     = 0;
    bool     window_open_prev_ = false;

    void physics_tick(PhysicsWorld& phys, float dt, const PogoFrameInput& in);
    void note(const char* text);
};

#endif

} // namespace sb
