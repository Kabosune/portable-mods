#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace sb {

// ---------------------------------------------------------------------------
// TouchInputAdapter — Clean Sandbox Integration Boundary for Touch Controls
//
// Provides a standalone, zero-SDL, zero-ImGui multi-touch gameplay controller
// & HUD layout descriptor so Android builds are immediately playable out of
// the box, and integrating the pure-C11 `mods/touch-controls/` portable mod
// is a drop-in swap inside TouchInputAdapter (without touching main.cpp,
// sandbox_app.cpp, or ui_hud.cpp).
//
// Coordinate conventions:
//   - Input finger positions (nx, ny) are normalized to [0, 1] x [0, 1]
//     with origin (0, 0) at top-left (matching SDL_EVENT_FINGER_* directly).
//   - Output move_x / move_y / right_stick_x / right_stick_y are [-1, +1]
//     with +X right and +Y up/forward.
//   - Output look_dx_deg / look_dy_deg are incremental camera/reticle look
//     deltas in degrees (+X right, +Y up) ready to feed free_aim directly.
// ---------------------------------------------------------------------------

enum class TouchButtonId : int {
    Fire = 0,
    Ads,
    Jump,
    Crouch,
    Dash,
    FpvArm,
    FpvCam,
    Reset,
    ToggleMode,
    ToggleMenu,
    Count,
};

struct TouchFrameOutput {
    // Left virtual stick [-1, +1]: FPS movement (X=strafe, Y=forward) or FPV Mode-2 (X=yaw, Y=throttle)
    float move_x = 0.0f;
    float move_y = 0.0f;

    // Right look pad delta in degrees (+X right, +Y up) for FPS aiming
    float look_dx_deg = 0.0f;
    float look_dy_deg = 0.0f;

    // Right virtual stick [-1, +1] for FPV Mode-2 (X=roll, Y=pitch)
    float right_stick_x = 0.0f;
    float right_stick_y = 0.0f;

    // Held action states
    bool jump_held   = false;
    bool crouch_held = false;
    bool dash_held   = false;
    bool fire_held   = false;
    bool ads_held    = false;

    // Rising-edge one-shot action pulses (consumed on sample_and_consume())
    bool jump_pressed        = false;
    bool crouch_pressed      = false;
    bool dash_pressed        = false;
    bool fire_pressed        = false;
    bool ads_pressed         = false;
    bool fpv_arm_pressed     = false;
    bool fpv_cam_pressed     = false;
    bool reset_pressed       = false;
    bool toggle_mode_pressed = false;
    bool toggle_menu_pressed = false;

    // True when at least one gameplay touch control is active (useful for FPV host-channel gating)
    bool any_gameplay_touch  = false;
};

struct TouchStickVisual {
    bool  visible  = false;
    bool  active   = false;
    float center_x = 0.0f; // Screen pixels
    float center_y = 0.0f;
    float knob_x   = 0.0f; // Screen pixels
    float knob_y   = 0.0f;
    float radius   = 0.0f; // Screen pixels
    const char* label = "";
};

struct TouchButtonVisual {
    TouchButtonId id = TouchButtonId::Fire;
    float cx         = 0.0f; // Screen pixels
    float cy         = 0.0f;
    float radius     = 0.0f; // Screen pixels (circular hit target)
    bool  is_pill    = false;
    float half_w     = 0.0f; // Used when is_pill == true
    float half_h     = 0.0f;
    bool  pressed    = false;
    bool  accent     = false;
    const char* label = "";
};

struct TouchOverlayVisuals {
    TouchStickVisual               left_stick{};
    TouchStickVisual               right_stick{}; // Visible in FPV mode (Mode-2 Roll/Pitch)
    std::vector<TouchButtonVisual> buttons;
    std::vector<TouchButtonVisual> top_pills;     // Always-reachable Menu / Mode / Reset pills
};

class TouchInputAdapter {
public:
    static constexpr int kMaxFingers = 10;

    TouchInputAdapter() = default;

    void set_viewport(float width_px, float height_px);
    void set_display_scale(float scale);
    float display_scale() const { return display_scale_; }
    void set_fpv_mode(bool fpv_mode);
    void set_ui_open(bool ui_open);
    void set_look_sensitivity(float deg_per_screen_width);
    float look_sensitivity() const { return look_sens_deg_per_screen_; }
    float top_pills_bottom_y() const;

    // Process normalized SDL_EVENT_FINGER_* coordinates ([0, 1] x [0, 1]).
    // Returns true if the touch was claimed by a gameplay control or top utility pill.
    bool on_finger_down(int64_t finger_id, float nx, float ny);
    void on_finger_motion(int64_t finger_id, float nx, float ny, float dx_norm, float dy_norm);
    void on_finger_up(int64_t finger_id);
    void on_finger_cancel(int64_t finger_id);

    // Clear all active touches and reset outputs (call on background, pause, or mode/menu transitions).
    void clear_all();

    // Sample current continuous outputs and consume accumulated look deltas + rising-edge pulses.
    TouchFrameOutput sample_and_consume();

    // Query screen-space layout descriptors for rendering the on-screen touch HUD.
    TouchOverlayVisuals visuals() const;

    int active_finger_count() const;

private:
    enum class FingerRole : int {
        None = 0,
        LeftStick,
        RightLookOrStick,
        Button,
    };

    struct ActiveFinger {
        bool          in_use     = false;
        int64_t       id         = 0;
        FingerRole    role       = FingerRole::None;
        TouchButtonId button_id  = TouchButtonId::Fire;
        float         origin_x   = 0.0f; // Pixels
        float         origin_y   = 0.0f;
        float         current_x  = 0.0f;
        float         current_y  = 0.0f;
    };

    void rebuild_layout() const;
    int  find_finger(int64_t id) const;
    int  alloc_finger();
    bool has_role(FingerRole role) const;
    bool hit_test_button(const TouchButtonVisual& b, float px, float py) const;

    float vp_w_ = 1280.0f;
    float vp_h_ = 720.0f;
    float display_scale_ = 1.0f;
    bool  fpv_mode_ = false;
    bool  ui_open_  = false;
    float look_sens_deg_per_screen_ = 220.0f; // Full horizontal swipe = 220 deg yaw

    std::array<ActiveFinger, kMaxFingers> fingers_{};

    // Accumulated per-frame deltas & rising-edge pulses
    float look_dx_deg_accum_ = 0.0f;
    float look_dy_deg_accum_ = 0.0f;
    std::array<bool, static_cast<size_t>(TouchButtonId::Count)> pending_press_{};

    // Cached layout (rebuilt on viewport/mode/ui changes)
    mutable bool layout_dirty_ = true;
    mutable TouchOverlayVisuals cached_layout_{};
};

} // namespace sb
