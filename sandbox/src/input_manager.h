#pragma once

#include "control_helpers.h"
#include <SDL3/SDL.h>
#include "trackpad_aim.h"
#include "weighty_aim.h"

#include <string>

namespace sb {

struct InputFrame {
    // Movement wish in [-1, 1]
    float move_forward = 0.0f;
    float move_right   = 0.0f;

    // Action states (held & rising edges)
    bool jump_held      = false;
    bool jump_pressed   = false;
    bool crouch_held    = false;
    bool crouch_pressed = false;
    bool crouch_toggled_on = false; // a toggle button was pressed to crouch, just now
    bool key_crouch_held = false; // crouch_held on the keyboard: Maneuver Gear has its own controller buttons
    bool dash_pressed   = false;
    bool fire_held      = false;
    bool fire_pressed   = false;
    bool ads_held        = false;
    bool ads_pressed     = false;
    bool kbm_ads_pressed = false;
    bool gp_ads_pressed  = false;
    bool touch_ads_held  = false; // Touch ADS (Toggle/Hold owned by mods/touch-controls)
    bool touch_gyro_held = false; // Touch Gyro button pill (drives wa_process_gyro button_mode)

    // Raw mouse look delta accumulated since last step (pixels)
    float mouse_dx = 0.0f;
    float mouse_dy = 0.0f;

    // Raw un-deadzoned right look stick [-1, 1] (+X right, +Y up)
    float look_stick_x = 0.0f;
    float look_stick_y = 0.0f;

    // Raw un-deadzoned left stick [-1, 1] (used for FPV throttle/yaw too)
    float left_stick_x = 0.0f;
    float left_stick_y = 0.0f;
    float left_trigger = 0.0f;
    float right_trigger = 0.0f;

    // Controller motion sensors (degrees/sec gyro, m/s^2 accel)
    wa_gyro_sensor_t sensor{};

    // Gamepad buttons useful for FPV AUX switches & menu toggle
    bool gp_south = false;
    bool gp_east  = false;
    bool gp_west  = false;
    bool gp_north = false;
    bool gp_lb    = false;
    bool gp_rb    = false;
    bool gp_start = false;

    // Grenades
    bool nade_held    = false;
    bool nade_pressed = false;
    bool nade_set_off = false;
    int  nade_step    = 0; // to the next (+1) or the last (-1) grenade

    // Apex traversal, grapple, practice actions, scroll-wheel & digital-vs-analog lurch metadata
    bool     sprint_held                   = false;
    bool     grapple_pressed               = false;
    bool     grapple_held                  = false;
    bool     boost_pressed                 = false;
    bool     quick_reset_pressed           = false;
    bool     slowmo_toggle_pressed         = false;
    bool     bookmark_save_pressed         = false;
    bool     analog_move_active            = false; // left stick drives movement and no digital move key was pressed -> move_press = -1
    int      digital_move_press_count      = 0;     // fresh non-repeat W/A/S/D key-down or wheel tap-strafe tick
    int      tap_strafe_w_pulses           = 0;     // discrete mouse-wheel forward ticks
    int      wheel_up_ticks                = 0;     // discrete wheel-up notches this frame
    int      wheel_down_ticks              = 0;     // discrete wheel-down notches this frame
    bool     jump_before_crouch_this_frame = false; // jump & crouch both pressed this frame with jump_event_ns < crouch_event_ns
    uint64_t jump_event_ns                 = 0;     // SDL event timestamp (ns) of jump press this frame (0 if none)
    uint64_t crouch_event_ns               = 0;     // SDL event timestamp (ns) of crouch press this frame (0 if none)
};

// Is the bound Gyro Button (sb::GyroButton, see control_helpers.h) held this frame?
inline bool gyro_button_held(const InputFrame& in, int b) {
    switch (static_cast<GyroButton>(b)) {
    case GyroButton::RightShoulder:   return in.gp_rb;
    case GyroButton::LeftShoulder:    return in.gp_lb;
    case GyroButton::RightTrigger:    return in.right_trigger > 0.35f;
    case GyroButton::LeftTrigger:     return in.left_trigger > 0.35f;
    case GyroButton::North:           return in.gp_north;
    case GyroButton::West:            return in.gp_west;
    case GyroButton::East:            return in.gp_east;
    case GyroButton::South:           return in.gp_south;
    default:                          return false;
    }
}

class InputManager {
public:
    InputManager() { tpa_init(&trackpad_); }
    ~InputManager();

    void init();
    // Verification captures (--no-gamepad): never open controllers, so a pad in use elsewhere can't steer the run
    bool gamepads_disabled = false;
    void shutdown();

    void begin_frame();
    void process_event(const SDL_Event& e, bool mouse_captured, bool menu_open = false);

    // Configurable KB+Mouse / Wheel / Controller bindings
    ControlBindings bindings{};
    // Before sample(): may crouch latch here (not in modes with their own use of the buttons), and is a crouch only a tap now
    void set_crouch_context(bool latching, bool tap_only) { crouch_latching_ = latching; crouch_tap_only_ = tap_only; }
    void release_crouch() { crouch_buttons_.release(); } // Stand up again (jump, mantle, reset, mode change)
    bool crouch_latched() const { return crouch_buttons_.latched; }

    void reset_bindings() { bindings.reset_defaults(); }

    // Recent discrete input history ring buffer (last 32 events) for Practice Mode HUD
    const InputHistoryBuffer& history() const { return history_; }
    InputHistoryBuffer&       history() { return history_; }
    void                      clear_history() { history_.clear(); }

    // Poll current Start button state directly (always live regardless of menu state)
    bool is_start_held() const;
    // Back/Select/View button (switches controller focus between UI navigation and gameplay)
    bool is_back_held() const;
    // Any SDL_GamepadButton (weapon cycle on the D-pad)
    bool is_button_held(SDL_GamepadButton b) const;

    // Raw opened SDL_Gamepad handle for ImGui_ImplSDL3 manual gamepad navigation when UI has controller focus
    SDL_Gamepad* gamepad_handle() const { return gamepad_; }

    // Player option (saved): left stick looks, right stick moves. Fallback for browsers / Steam Input
    // layouts that report the sticks the other way round.
    bool swap_sticks = false;

    // Multi-line report of every connected controller (browser Gamepad.id / mapping and raw axes +
    // buttons on the web, SDL GUID / mapping / layout / raw values everywhere) for Controller diagnostics.
    std::string controller_report() const;

    // Build current input snapshot with independent KB+Mouse and Gamepad gating.
    InputFrame sample(bool allow_kbm, bool allow_gamepad);
    // This key does something else right now (a grenade): a player's binding on it stays silent until it is let go. 0 = none
    void reserve_key(int scancode) { reserved_key_ = scancode; }
    // Reset mouse delta accumulator after consuming in simulation step
    void consume_mouse_delta();
    // Clear held buttons, deltas, and edge trackers (call on app background / focus loss)
    void clear_transient_state();
    // Track natural & current display orientation so device gyro/accel axes align on phones & tablets
    void set_display_orientation(SDL_DisplayOrientation natural_orientation, SDL_DisplayOrientation current_orientation);

    // Browser / external motion & WebHID sensor bridges (Emscripten DeviceMotionEvent + optional DualSense/DS4 WebHID)
    void push_web_device_motion(float gx_rad_s, float gy_rad_s, float gz_rad_s,
                                float ax, float ay, float az, int screen_angle_deg);
    void push_webhid_imu(float gx_rad_s, float gy_rad_s, float gz_rad_s,
                         float ax, float ay, float az);
    void push_webhid_gamepad(float lx, float ly, float rx, float ry,
                             float lt, float rt, uint32_t buttons_mask);
    void push_webhid_touchpad(int touchpad, int finger, int phase, float x, float y);
    void set_webhid_connected(bool connected, int num_touchpads);
    // Multiplier on relative mouse motion (web: devicePixelRatio in Firefox, whose movementX is in CSS px)
    void set_mouse_motion_scale(float s) { mouse_motion_scale_ = (s > 0.0f && s < 16.0f) ? s : 1.0f; }

    bool        has_gamepad() const { return gamepad_ != nullptr || has_webhid_gamepad_; }
    std::string gamepad_name() const {
        if (has_webhid_gamepad_) {
            return gamepad_name_.empty() ? std::string("PlayStation Controller (WebHID)") : (gamepad_name_ + " (WebHID)");
        }
        return gamepad_name_;
    }
    bool        has_gyro() const { return has_gyro_ || has_webhid_gyro_ || has_dev_gyro_; }
    bool        has_accel() const { return has_accel_ || has_webhid_accel_ || has_dev_accel_; }
    bool        has_device_gyro() const { return has_dev_gyro_; }
    bool        has_controller_gyro() const { return has_gyro_ || has_webhid_gyro_; }
    bool        has_device_accel() const { return has_dev_accel_; }
    bool        has_webhid() const { return has_webhid_gyro_ || has_webhid_gamepad_; }
    const char* sensor_source_name() const {
        if (has_gyro_) return "Gamepad";
        if (has_webhid_gyro_) return "WebHID";
        if (has_dev_gyro_) return "Device";
        return "None";
    }
    const wa_gyro_sensor_t& last_sensor() const { return sensor_; }
    float       raw_right_stick_x() const { return last_raw_right_stick_[0]; }
    float       raw_right_stick_y() const { return last_raw_right_stick_[1]; }

    // Controller touchpads (DualSense / DS4 touchpad, Steam Deck trackpads) -> mods/trackpad-aim.
    // SDL touchpad events feed it in process_event; the app owns cfg and calls tpa_update per frame.
    tpa_ctx_t&       trackpad() { return trackpad_; }
    const tpa_ctx_t& trackpad() const { return trackpad_; }
    int              num_touchpads() const { return trackpad_.num_pads; }

private:
    SDL_Gamepad* open_gamepad_with_layout_fallback(SDL_JoystickID id);
    void try_open_gamepad(SDL_JoystickID id);
    void activate_gamepad(SDL_Gamepad* gp, SDL_JoystickID id);
    // Clears active-pad state; closes the handle unless it is being moved to standby
    void release_active_gamepad(bool close_handle);
    void close_gamepad() { release_active_gamepad(true); }
    // Swap a standby pad in as the active one (the previous active pad goes to standby)
    void promote_standby(int slot);
    int  standby_slot(SDL_JoystickID id) const;
    void scan_existing_gamepads();
    void open_device_sensors();
    void close_device_sensors();

    SDL_Gamepad*     gamepad_      = nullptr;
    SDL_JoystickID   gamepad_id_   = 0;
    // Other connected pads, kept open so the pad the player actually uses becomes active. Browsers
    // (Firefox especially) and Steam Input often expose several devices for one controller, e.g. a
    // Steam Virtual Gamepad plus the raw Steam Controller; the first one enumerated may be the idle one.
    static constexpr int kMaxStandbyPads = 4;
    SDL_Gamepad*     standby_[kMaxStandbyPads]    = {};
    SDL_JoystickID   standby_id_[kMaxStandbyPads] = {};
    std::string      gamepad_name_;
    // Layout chosen for each opened pad (diagnostics); slots reused when pads come and go.
    static constexpr int kMaxLayoutNotes = 8;
    SDL_JoystickID   layout_note_id_[kMaxLayoutNotes] = {};
    const char*      layout_note_[kMaxLayoutNotes]    = {};
    bool             has_gyro_     = false;
    bool             has_accel_    = false;

    // Standalone device motion sensors (e.g. Android phone gyroscope & accelerometer)
    SDL_Sensor*              dev_gyro_     = nullptr;
    SDL_Sensor*              dev_accel_    = nullptr;
    SDL_SensorID             dev_gyro_id_  = 0;
    SDL_SensorID             dev_accel_id_ = 0;
    bool                     has_dev_gyro_    = false;
    bool                     has_dev_accel_   = false;
    bool                     has_webhid_gyro_    = false;
    bool                     has_webhid_accel_   = false;
    bool                     has_webhid_gamepad_ = false;
    WebHidGamepadSnapshot    webhid_gp_{};
    SensorDisplayOrientation natural_orientation_ = SensorDisplayOrientation::Portrait;
    SensorDisplayOrientation display_orientation_ = SensorDisplayOrientation::Landscape;

    wa_gyro_sensor_t sensor_{};
    tpa_ctx_t        trackpad_{};
    float            last_raw_right_stick_[2] = {0.0f, 0.0f};

    float mouse_motion_scale_ = 1.0f;
    float mouse_dx_accum_ = 0.0f;
    float mouse_dy_accum_ = 0.0f;
    bool  lmb_held_          = false;
    bool  rmb_held_          = false;
    bool  rmb_pressed_accum_ = false;
    bool  mouse4_held_       = false;

    // Per-frame discrete event accumulators (drained by sample() and cleared by clear_transient_state())
    int      wheel_up_ticks_accum_          = 0;
    int      wheel_down_ticks_accum_        = 0;
    int      tap_strafe_w_pulses_accum_     = 0;
    int      digital_move_press_accum_      = 0;
    bool     key_jump_pressed_accum_        = false;
    bool     wheel_jump_pressed_accum_      = false;
    bool     key_grapple_pressed_accum_     = false;
    bool     wheel_grapple_pressed_accum_   = false;
    bool     mouse4_grapple_pressed_accum_  = false;
    bool     key_boost_pressed_accum_       = false;
    bool     key_reset_pressed_accum_       = false;
    bool     key_slowmo_pressed_accum_      = false;
    bool     key_bookmark_pressed_accum_    = false;
    int      reserved_key_ = 0, withheld_key_ = 0;
    uint64_t jump_event_ns_accum_           = 0;
    uint64_t crouch_event_ns_accum_         = 0;
    uint32_t prev_webhid_buttons_           = 0;

    bool prev_jump_        = false;
    bool prev_crouch_      = false;
    CrouchButtons crouch_buttons_{};
    bool          crouch_tapped_[CrouchButtons::Count] = {};
    bool          crouch_latching_ = true, crouch_tap_only_ = false;
    int64_t       crouch_pad_      = 0; // the controller the crouch buttons were last read from: 0 none, -1 WebHID
    bool prev_dash_        = false;
    bool prev_fire_        = false;
    bool prev_kbm_ads_     = false;
    bool prev_gp_ads_      = false;
    bool prev_grapple_     = false;
    bool prev_boost_       = false;
    bool prev_quick_reset_ = false;
    bool prev_slowmo_      = false;
    bool prev_bookmark_    = false;

    InputHistoryBuffer history_{};
};

} // namespace sb
