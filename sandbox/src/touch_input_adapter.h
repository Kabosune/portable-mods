#pragma once

#include <cstdint>

#include "gear_hints.h"
#include "touch_controls.h"

namespace sb {

// ---------------------------------------------------------------------------
// TouchInputAdapter — sandbox boundary over the pure-C11 `mods/touch-controls` core.
//
// All multi-touch tracking, sticks, look pad, drag-to-aim, release-to-fire,
// buttons, layout presets, per-control overrides, scale / opacity / left-handed
// mirror and safe-area clamping live in `tc_ctx_t`. This adapter adds sandbox
// policy on top:
//   - FPS preset (Two-Thumb or Claw, user-selectable) vs automatic FPV Mode-2.
//   - Contextual Dash button (enabled only when Dash is enabled & ready, or in Edit Mode).
//   - Contextual Reload button (only while a gun with a magazine is out).
//   - Contextual Grapple button (enabled only while the movement has a grapple and it is switched on).
//   - Rope Swing: a layout of its own (build_rope_layout), with its own slots for Swing, Jump and View.
//   - Maneuver Gear: a layout of its own (build_gear_layout) with a hook beside each thumb;
//     automatic hooks take the hook buttons away.
//   - Release-to-Fire for Shotgun / Sniper (user-configurable, default ON).
//   - Stable per-control layout override slots persisted via SandboxSettings.
//   - Every control (and top utility pills) respects a 48dp minimum touch target.
//   - "Pills only" gate while the Tuning Panel (or libfpv overlay) is open.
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
constexpr tc_action_t kTouchActionGrapple = TC_ACTION_USE;
constexpr tc_action_t kTouchActionHookBoth = TC_ACTION_RELOAD;     // Maneuver Gear only
constexpr tc_action_t kTouchActionGearAuto = TC_ACTION_AIM_TOGGLE; // Maneuver Gear only
constexpr tc_action_t kTouchActionSlash = TC_ACTION_WEAPON_PREV;   // Maneuver Gear, with the training dummies

// Stable per-control slots for custom touch layout persistence & editing.
enum class TouchControlSlot : int {
    MoveStick = 0, // Left stick (FPS Move / FPV Throttle-Yaw)
    RightStick,    // Right stick (FPV Pitch-Roll)
    Fire,          // Primary (right-side) Fire button
    FireLeft,      // Optional left hipfire (Two-Thumb) / upper-left index Fire (Claw)
    Ads,           // ADS / Alt-Fire
    Jump,          // Jump
    Crouch,        // Crouch / Slide
    Dash,          // Contextual Dash
    Weapon,        // Weapon Switch
    Gyro,          // Contextual Gyro Toggle pill
    Menu,          // Menu / Close pill (constrained: never hidden or off-screen)
    Reset,         // Reset pill
    Hud,           // HUD +/- pill
    Mode,          // Mode (FPS/FPV) pill
    Reload,        // Contextual Reload
    Grapple,       // Contextual Grapple
    Swing,         // Rope Swing: hold to swing
    SwingJump,     // Rope Swing: jump beside Swing
    SwingJumpLeft, // Rope Swing: jump for the steering thumb
    View,          // Rope Swing, Maneuver Gear: first / third person pill
    HookLeft,      // Maneuver Gear: left hook
    HookRight,     // Maneuver Gear: right hook
    Gas,           // Maneuver Gear: gas
    GearJump,      // Maneuver Gear: jump
    HookBoth,      // Maneuver Gear: both hooks with one thumb
    GearAuto,      // Maneuver Gear: automatic hooks on / off pill
    GearSlash,     // Maneuver Gear: slash, with the training dummies
    WallJump,      // Wall Ride: hold to jump and ride
    WallDrop,      // Wall Ride: let go without a jump
    WallHop,       // Wall Ride: wall jump for the steering thumb
    Throw,         // Contextual: grenades
    SetOff,        // Contextual: satchels that lie out there
    Count
};
constexpr int kTouchControlSlotCount = static_cast<int>(TouchControlSlot::Count);

const char* touch_control_slot_name(TouchControlSlot slot);
const char* touch_control_slot_key(TouchControlSlot slot);
bool        touch_control_slot_from_key(const char* key, TouchControlSlot& out_slot);

// Menu pill safety bounds: always visible and comfortably tappable
constexpr float kTouchMenuMinScale   = 0.70f;
constexpr float kTouchMenuMaxScale   = 1.50f;
constexpr float kTouchMenuMinOpacity = 0.50f;

struct TouchControlOverride {
    bool  customized = false;
    bool  has_pos    = false;
    float nx         = 0.5f; // Pre-mirror normalized [0..1]
    float ny         = 0.5f;
    float scale      = 1.0f; // TC_OVERRIDE_SCALE_MIN..TC_OVERRIDE_SCALE_MAX (Menu: 0.70..1.50)
    float opacity    = 1.0f; // TC_OVERRIDE_OPACITY_MIN..TC_OVERRIDE_OPACITY_MAX (Menu: 0.50..1.00)

    void clamp_for(TouchControlSlot slot);
};

struct TouchLayoutOverrides {
    TouchControlOverride slots[kTouchControlSlotCount]{};

    void reset_slot(TouchControlSlot slot);
    void reset_all();
    bool any_customized() const;
};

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
    int   look_edge   = 0;     // edge turning this frame: -1 left, +1 right
    float look_gain   = 1.0f;  // Acceleration multiplier applied this frame (1 = none)
    float look_speed  = 0.0f;  // Filtered finger speed, screen-heights/s

    // FPV Mode-2 sticks: throttle is non-centering [-1 idle .. +1 full], others self-centering
    float fpv_throttle = -1.0f;
    float fpv_yaw      = 0.0f;
    float fpv_pitch    = 0.0f;
    float fpv_roll     = 0.0f;
    bool  fpv_sticks_active = false;

    // Held states
    bool lock_held = false;
    bool jump_held   = false;
    bool crouch_held = false;
    bool sprint_held = false;
    bool fire_held   = false;
    bool fire_armed  = false; // Release-to-Fire armed (holding Shotgun/Sniper fire button to aim)
    bool ads_held    = false;
    bool gyro_held   = false;
    bool grapple_held = false;
    bool hooks_both_held = false; // Maneuver Gear
    bool throw_held      = false; // Grenades
    bool slash_held      = false; // Maneuver Gear, with the training dummies

    // One-frame rising edges
    bool jump_pressed        = false;
    bool crouch_pressed      = false;
    bool crouch_tapped_off   = false; // the tap that switched a toggled crouch off
    bool dash_pressed        = false;
    bool grapple_pressed     = false;
    bool view_pressed        = false; // Rope Swing, Maneuver Gear: first / third person
    bool gear_auto_pressed   = false; // Maneuver Gear: automatic hooks on / off
    bool fire_pressed        = false;
    bool ads_pressed         = false;
    bool gyro_pressed        = false;
    bool reload_pressed      = false;
    bool throw_pressed       = false;
    bool set_off_pressed     = false;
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

    // Mode / UI / contextual gating
    void set_pogo_mode(bool active, bool fpv_available, bool crown=false);
    void set_parkour_mode(bool active, bool result); // No weapons: Fire is the grapple; two big buttons on the result
    void set_fpv_mode(bool fpv_mode);
    void set_wall_ride_mode(bool active);       // Wall Ride: the Rope Swing places with Jump, Drop and Hop
    void set_rope_mode(bool active);            // Rope Swing layout; a change releases every finger
    void set_gear_mode(bool active, bool left_on, bool right_on, bool automatic = false, bool training = false, bool kick = false); // Maneuver Gear layout; on: that hook is out; training: a slash button; kick: Jump would kick off a wall now
    void set_ui_open(bool ui_open);             // Tuning Panel open -> pills only
    void set_overlay_open(bool overlay_open);   // libfpv overlay open -> Menu/Close pill only
    void set_layout_edit_mode(bool edit_mode);  // Interactive Touch Layout Editor mode
    void set_hud_expanded(bool expanded);       // Syncs HUD + / HUD - pill label
    void set_weapon_label(const char* short_name); // Syncs "Wpn: <short_name>" pill label
    void set_gyro_pill(bool visible, bool active, const char* label); // Syncs optional Gyro button pill
    void set_dash_available(bool available);    // Contextual Dash: shown only when enabled & ready (or Edit Mode)
    void set_grapple_available(bool available); // Contextual Grapple: same rules as Dash
    void set_grapple_label(const char* text);    // What the Grapple button does now: the pilot skill and its time
    void set_reload_available(bool available);  // Contextual Reload: same rules as Dash
    void set_grenades(bool usable, const char* label, bool set_off); // Contextual Throw and Set off: same rules as Dash
    void set_release_to_fire_weapon(bool weapon_uses_release); // True for Shotgun / Sniper
    void cancel_armed_fire();                   // Cancels armed release-to-fire shot cleanly without firing

    bool gyro_pill_visible() const { return show_gyro_pill_; }
    bool gyro_pill_active() const { return gyro_pill_active_; }
    bool dash_available() const { return dash_available_; }
    bool fpv_mode() const { return fpv_mode_; }
    bool rope_mode() const { return rope_mode_; }
    bool gear_mode() const { return gear_mode_; }
    bool ui_open() const { return ui_open_; }
    bool overlay_open() const { return overlay_open_; }
    bool layout_edit_mode() const { return layout_edit_mode_; }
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
    void  set_crouch_toggle(bool toggle);       // Default true: tap to crouch / slide, tap again to stand; false = hold
    bool  crouch_toggle() const { return crouch_toggle_; }
    void  clear_crouch_toggle();                // Stand up again (jump, mantle, reset, mode change)
    void  set_fire_drag_aim(bool enable);       // Primary Fire button drag-to-aim (default true)
    bool  fire_drag_aim() const { return fire_drag_aim_; }
    void  set_one_tap_ads_fire(bool enable);    // Primary Fire also holds ADS while firing (default false)
    bool  one_tap_ads_fire() const { return one_tap_ads_fire_; }
    void  set_left_fire_button(bool enable);    // Optional left-side hipfire button in Two-Thumb (default false)
    bool  left_fire_button() const { return left_fire_button_; }
    void  set_release_to_fire(bool enable);     // Release-to-Fire for Shotgun / Sniper (default true)
    bool  release_to_fire() const { return release_to_fire_; }
    bool  release_to_fire_active() const { return release_to_fire_ && release_to_fire_weapon_ && !fpv_mode_ && !pogo_mode_ && !rope_mode_ && !gear_mode_ && !wall_mode_; }
    void  set_floating_stick(bool floating);    // Floating (dynamic) vs Fixed left move stick (default true)
    bool  floating_stick() const { return floating_stick_; }
    void  set_look_accel(const TouchLookAccel& accel); // Clamped to the UI ranges
    const TouchLookAccel& look_accel() const { return look_accel_; }
    float last_look_gain() const { return last_look_gain_; }   // From the latest FPS sample
    float last_look_speed() const { return last_look_speed_; } // screen-heights/s

    // Per-control layout overrides (normalized pos, per-control scale & opacity)
    const TouchLayoutOverrides& layout_overrides() const { return layout_overrides_; }
    void set_layout_overrides(const TouchLayoutOverrides& overrides);
    void set_control_override(TouchControlSlot slot, const TouchControlOverride& ov);
    void reset_control_override(TouchControlSlot slot);
    void reset_all_control_overrides();

    // Layout editor queries
    bool hit_test_slot(float nx, float ny, TouchControlSlot& out_slot) const;
    bool slot_screen_center(TouchControlSlot slot, float& out_nx, float& out_ny) const;
    bool slot_is_auto_hidden(TouchControlSlot slot) const;
    TouchControlSlot draw_item_slot(const tc_draw_item_t& item) const;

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
    int   build_draw_list(tc_draw_list_t* out) const; // Filtered by UI / overlay gate (full list in Edit Mode)
    std::vector<HudBox> control_boxes() const;      // Pixel boxes of every button and stick on the screen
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
    void build_rope_layout(tc_layout_t& out) const;
    void build_gear_layout(tc_layout_t& out) const;
    void add_mode_pills(tc_layout_t& out) const;
    void apply_overrides_to_ctx();
    void refresh_layout(bool hard_reset);
    void apply_settings();
    bool gate_allows_action(tc_action_t a) const;
    tc_action_t button_action_at(float nx, float ny) const;
    TouchControlSlot button_slot_for_index(int index) const;

    tc_ctx_t ctx_{};

    float vp_w_ = 1280.0f;
    float vp_h_ = 720.0f;
    float display_scale_ = 1.0f;
    float safe_[4] = {0.0f, 0.0f, 0.0f, 0.0f}; // l, r, t, b

    bool crown_=false;
    bool pogo_mode_ = false;
    bool parkour_mode_ = false;
    bool parkour_result_ = false;
    bool rope_mode_ = false;
    bool wall_mode_ = false;
    bool gear_mode_ = false;
    bool hook_on_[2] = {false, false};
    bool gear_auto_ = false;
    bool gear_slash_ = false;
    bool gear_kick_ = false;
    bool fpv_available_ = false;
    bool fpv_mode_               = false;
    bool ui_open_                = false;
    bool overlay_open_           = false;
    bool layout_edit_mode_       = false;
    bool hud_expanded_           = false;
    char weapon_label_[TC_LABEL_LEN] = "Wpn: Auto";
    bool show_gyro_pill_         = false;
    bool gyro_pill_active_       = true;
    char gyro_pill_label_[TC_LABEL_LEN] = "Gyro";
    bool dash_available_         = false;
    bool grapple_available_      = false;
    char grapple_label_[TC_LABEL_LEN] = "Grapple";
    bool reload_available_ = false;
    bool throw_available_ = false, set_off_available_ = false;
    char throw_label_[TC_LABEL_LEN] = "Throw";
    bool release_to_fire_weapon_ = false;

    TouchFpsPreset fps_preset_   = TouchFpsPreset::TwoThumb;
    float look_sens_deg_         = kDefaultLookSensDeg;
    float scale_                 = 1.0f;
    float opacity_               = 0.75f;
    bool  left_handed_           = false;
    bool  ads_toggle_            = true;
    bool  crouch_toggle_         = true;
    bool  crouch_cleared_        = false; // the game ended the toggled crouch, not a tap
    bool  fire_drag_aim_         = true;
    bool  one_tap_ads_fire_      = false;
    bool  left_fire_button_      = false;
    bool  release_to_fire_       = true;
    bool  floating_stick_        = true;
    TouchLookAccel look_accel_{};
    TouchLayoutOverrides layout_overrides_{};
    float last_look_gain_  = 1.0f;
    float last_look_speed_ = 0.0f;
};

} // namespace sb
