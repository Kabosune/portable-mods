#pragma once

#include <cstdint>

#include "touch_controls.h"

namespace sb {

// ---------------------------------------------------------------------------
// TouchInputAdapter — sandbox boundary over the pure-C11 `mods/touch-controls` core.
//
// All multi-touch tracking, sticks, look pad, drag-to-aim, buttons, layout
// presets, scale / opacity / left-handed mirror and safe-area clamping live in
// `tc_ctx_t`. This adapter only adds sandbox policy on top:
//   - FPS preset (Two-Thumb or Claw, user-selectable) vs automatic FPV Mode-2.
//   - Extra sandbox buttons (Dash in FPS, Cam in FPV), ADS forced momentary so
//     SandboxApp's own hold/toggle ADS logic never double-toggles.
//   - Every control (and the Reset / Mode / Menu pills) is at least 48dp.
//   - "Pills only" gate while the Tuning Panel (or libfpv overlay) is open, so
//     ImGui receives every other touch.
//   - Unit conversion: tc look output (radians at sens 1 rad / ss) -> degrees.
//
// Coordinates: finger positions are normalized [0, 1] (+y down) like SDL_EVENT_FINGER_*.
// ---------------------------------------------------------------------------

enum class TouchFpsPreset : int {
    TwoThumb = 0,
    Claw     = 1,
    Count    = 2,
};

const char* touch_fps_preset_name(TouchFpsPreset p);

// Sandbox action aliases for host-defined tc actions
constexpr tc_action_t kTouchActionDash   = TC_ACTION_CUSTOM1;
constexpr tc_action_t kTouchActionFpvCam = TC_ACTION_CUSTOM2;

// Touch look acceleration (velocity-based, mods/touch-controls tc_look_cfg_t accel_* / edge_*).
// Finger speed is in screen-heights per second (tc short-side units in landscape), so the
// curve feels the same on any resolution or DPI. Defaults: slow aiming is untouched; a quick
// flick across a third of the screen turns ~180 deg at the default 140 deg/swipe sensitivity.
struct TouchLookAccel {
    bool  enabled       = true;
    float threshold     = TC_LOOK_ACCEL_THRESHOLD;   // screen-heights/s with gain exactly 1 (0..6)
    float amount        = TC_LOOK_ACCEL_RECOMMENDED; // gain per (speed over threshold)^exponent (0.01..1)
    float exponent      = TC_LOOK_ACCEL_EXPONENT;    // 0.5..3 (1 = linear ramp)
    float max_mult      = TC_LOOK_ACCEL_MAX;         // multiplier cap (1..5)
    float vertical      = TC_LOOK_ACCEL_Y_SCALE;     // share of the extra gain applied to pitch (0..1)
    bool  edge_turn     = false;                     // keep turning while held at the look-zone edge
    float edge_rate_deg = 180.0f;                    // deg/s at the very edge (30..540)

    void clamp();
};

struct TouchFrameOutput {
    // FPS move stick [-1, +1] (+x right, +y forward)
    float move_x = 0.0f;
    float move_y = 0.0f;

    // FPS look delta in degrees (+x right, +y up): look pad + drag-to-aim Fire
    float look_dx_deg = 0.0f;
    float look_dy_deg = 0.0f;
    bool  look_active = false;
    float look_gain   = 1.0f;  // Acceleration multiplier applied this frame (1 = none)
    float look_speed  = 0.0f;  // Filtered finger speed, screen-heights/s

    // FPV Mode-2 sticks: throttle is non-centering [-1 idle .. +1 full], others self-centering
    float fpv_throttle = -1.0f;
    float fpv_yaw      = 0.0f;
    float fpv_pitch    = 0.0f;
    float fpv_roll     = 0.0f;
    bool  fpv_sticks_active = false;

    // Held states
    bool jump_held     = false;
    bool crouch_held   = false;
    bool sprint_held   = false;
    bool sprint_locked = false;
    bool fire_held     = false;
    bool ads_held      = false;
    bool gyro_held     = false;

    // One-frame rising edges
    bool jump_pressed        = false;
    bool crouch_pressed      = false;
    bool dash_pressed        = false;
    bool fire_pressed        = false;
    bool ads_pressed         = false;
    bool gyro_pressed        = false;
    bool weapon_next_pressed = false;
    bool weapon_prev_pressed = false;
    bool fpv_arm_pressed     = false;
    bool fpv_flight_mode_pressed = false;
    bool fpv_cam_pressed     = false;
    bool reset_pressed       = false;
    bool toggle_mode_pressed = false;
    bool toggle_hud_pressed  = false;
    bool toggle_menu_pressed = false;

    bool any_gameplay_touch  = false;
};

class TouchInputAdapter {
public:
    // Default look sensitivity: degrees of yaw per full short-side swipe
    static constexpr float kDefaultLookSensDeg = 140.0f;
    static constexpr float kMinLookSensDeg     = 40.0f;
    static constexpr float kMaxLookSensDeg     = 400.0f;
    static constexpr float kMinTargetDp        = 48.0f;

    TouchInputAdapter();

    // Screen / density / safe area
    void  set_viewport(float width_px, float height_px);
    void  set_display_scale(float scale); // px per dp
    float display_scale() const { return display_scale_; }
    void  set_safe_area(float left_frac, float right_frac, float top_frac, float bottom_frac);

    // Mode / UI gating
    void set_fpv_mode(bool fpv_mode);
    void set_ui_open(bool ui_open);             // Tuning Panel open -> pills only
    void set_overlay_open(bool overlay_open);   // libfpv overlay open -> Menu/Close pill only
    void set_hud_expanded(bool expanded);       // Syncs HUD + / HUD - pill label
    void set_weapon_label(const char* short_name); // Syncs "Wpn: <short_name>" pill label
    void set_gyro_pill(bool visible, bool active, const char* label); // Syncs optional Gyro button pill
    bool gyro_pill_visible() const { return show_gyro_pill_; }
    bool gyro_pill_active() const { return gyro_pill_active_; }
    bool fpv_mode() const { return fpv_mode_; }
    bool ui_open() const { return ui_open_; }
    bool overlay_open() const { return overlay_open_; }
    bool hud_expanded() const { return hud_expanded_; }

    // User settings
    void  set_fps_preset(TouchFpsPreset preset);
    TouchFpsPreset fps_preset() const { return fps_preset_; }
    void  set_look_sensitivity(float deg_per_short_side);
    float look_sensitivity() const { return look_sens_deg_; }
    void  set_controls_scale(float scale);      // 0.7 .. 1.5
    float controls_scale() const { return scale_; }
    void  set_opacity(float opacity);           // 0.25 .. 1.0
    float opacity() const { return opacity_; }
    void  set_left_handed(bool mirror);
    bool  left_handed() const { return left_handed_; }
    void  set_ads_toggle(bool toggle);          // Default true (Toggle ADS); false = Hold ADS (+ drag-to-aim)
    bool  ads_toggle() const { return ads_toggle_; }
    void  clear_ads_toggle();                   // Cleanly exits latched touch ADS (weapon swap, reset, etc.)
    void  set_fire_drag_aim(bool enable);       // Primary Fire button drag-to-aim (default true)
    bool  fire_drag_aim() const { return fire_drag_aim_; }
    void  set_one_tap_ads_fire(bool enable);    // Primary Fire also holds ADS while firing (default false)
    bool  one_tap_ads_fire() const { return one_tap_ads_fire_; }
    void  set_left_fire_button(bool enable);    // Optional left-side hipfire button in Two-Thumb (default false)
    bool  left_fire_button() const { return left_fire_button_; }
    void  set_auto_sprint_lock(bool enable);    // Move-stick upper rim Auto-Sprint / Sprint-Lock (default true)
    bool  auto_sprint_lock() const { return auto_sprint_lock_; }
    void  set_floating_stick(bool floating);    // Floating (dynamic) vs Fixed left move stick (default true)
    bool  floating_stick() const { return floating_stick_; }
    void  set_look_accel(const TouchLookAccel& accel); // Clamped to the UI ranges
    const TouchLookAccel& look_accel() const { return look_accel_; }
    float last_look_gain() const { return last_look_gain_; }   // From the latest FPS sample
    float last_look_speed() const { return last_look_speed_; } // screen-heights/s

    // Finger events (normalized SDL_EVENT_FINGER_* coordinates). Returns true if claimed.
    bool on_finger_down(int64_t finger_id, float nx, float ny);
    void on_finger_motion(int64_t finger_id, float nx, float ny, float dx_norm = 0.0f, float dy_norm = 0.0f);
    void on_finger_up(int64_t finger_id, float nx, float ny);
    void on_finger_up(int64_t finger_id);
    void on_finger_cancel(int64_t finger_id);

    // Release every finger (background / focus loss) / also return throttle to idle
    void clear_all();
    void reset_latched();

    // Per-frame step (tc_update) + sandbox mapping
    TouchFrameOutput sample_and_consume(float dt_sec = 1.0f / 60.0f);

    // Rendering helpers
    int   build_draw_list(tc_draw_list_t* out) const; // Already filtered by UI / overlay gate
    float top_pills_bottom_y() const;               // Bottom pixel edge of top utility pills
    float top_pills_left_x() const;                 // Leftmost pixel edge of centered top utility bar
    float top_pills_right_x() const;                // Rightmost pixel edge of centered top utility bar
    int   active_finger_count() const;
    const tc_ctx_t& ctx() const { return ctx_; }
    tc_preset_t active_preset() const { return ctx_.layout.preset; }

    static bool is_utility_action(tc_action_t a) {
        return a == TC_ACTION_MENU || a == TC_ACTION_MODE_SWITCH || a == TC_ACTION_RESET;
    }
    static bool is_top_bar_action(tc_action_t a) {
        return is_utility_action(a) || a == TC_ACTION_HUD_TOGGLE;
    }

private:
    tc_preset_t wanted_preset() const;
    void build_layout(tc_layout_t& out) const;
    void refresh_layout(bool hard_reset);
    void apply_settings();
    bool gate_allows_action(tc_action_t a) const;
    tc_action_t button_action_at(float nx, float ny) const;

    tc_ctx_t ctx_{};

    float vp_w_ = 1280.0f;
    float vp_h_ = 720.0f;
    float display_scale_ = 1.0f;
    float safe_[4] = {0.0f, 0.0f, 0.0f, 0.0f}; // l, r, t, b

    bool fpv_mode_     = false;
    bool ui_open_      = false;
    bool overlay_open_ = false;
    bool hud_expanded_ = false;
    char weapon_label_[TC_LABEL_LEN] = "Wpn: Auto";
    bool show_gyro_pill_   = false;
    bool gyro_pill_active_ = true;
    char gyro_pill_label_[TC_LABEL_LEN] = "Gyro";

    TouchFpsPreset fps_preset_ = TouchFpsPreset::TwoThumb;
    float look_sens_deg_     = kDefaultLookSensDeg;
    float scale_             = 1.0f;
    float opacity_           = 0.75f;
    bool  left_handed_       = false;
    bool  ads_toggle_        = true;
    bool  fire_drag_aim_     = true;
    bool  one_tap_ads_fire_  = false;
    bool  left_fire_button_  = false;
    bool  auto_sprint_lock_  = true;
    bool  floating_stick_    = true;
    TouchLookAccel look_accel_{};
    float last_look_gain_  = 1.0f;
    float last_look_speed_ = 0.0f;
};

} // namespace sb
