#pragma once

#include "weighty_aim.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sb {

// Left Ctrl also crouches (C always does). OFF by default in browsers: holding W and pressing Ctrl to
// crouch is Ctrl+W, which closes the tab (only Chromium fullscreen Keyboard Lock can stop that).
#if defined(__EMSCRIPTEN__)
constexpr bool kCtrlCrouchDefault = false;
#else
constexpr bool kCtrlCrouchDefault = true;
#endif

// Bindable gamepad input for the weighty-aim Gyro Button Mode (persisted as int in sandbox_settings.ini).
// Face, shoulder and trigger buttons only (no D-pad, no stick clicks).
enum class GyroButton : int {
    RightShoulder = 0, // default: unused by FPS gameplay in the sandbox
    LeftShoulder,
    RightTrigger,
    LeftTrigger,
    North,
    West,
    East,
    South,
    Count
};

inline const char* gyro_button_name(int b) {
    switch (static_cast<GyroButton>(b)) {
    case GyroButton::RightShoulder:   return "Right Shoulder (RB/R1)";
    case GyroButton::LeftShoulder:    return "Left Shoulder (LB/L1)";
    case GyroButton::RightTrigger:    return "Right Trigger (RT/R2)";
    case GyroButton::LeftTrigger:     return "Left Trigger (LT/L2)";
    case GyroButton::North:           return "North (Y/Triangle)";
    case GyroButton::West:            return "West (X/Square)";
    case GyroButton::East:            return "East (B/Circle)";
    case GyroButton::South:           return "South (A/Cross)";
    default:                          return "Right Shoulder (RB/R1)";
    }
}

// Sandbox reticle style & appearance (high-contrast defaults visible on bright & dark surfaces)
enum class ReticleStyle : int {
    CrosshairDot = 0,
    Crosshair    = 1,
    Dot          = 2,
    CircleDot    = 3,
    Count        = 4,
};

struct ReticleConfig {
    ReticleStyle style             = ReticleStyle::Dot;
    float        arm_size          = 10.0f; // px (or circle radius in CircleDot mode)
    float        gap               = 4.0f;  // px
    float        thickness         = 2.4f;  // px
    float        dot_size          = 1.6f;  // px radius
    bool         outline           = true;
    float        outline_thickness = 1.6f;  // px dark border around strokes/dots
    float        color[3]          = {0.16f, 1.00f, 0.37f}; // Crisp neon green
    float        opacity           = 0.95f; // 0.10..1.00
    bool         shot_ready_indicator = true; // Shotgun / Sniper cycle arc & fire-ready flash around reticle
};

// Sandbox-specific weighty-aim defaults (0.03 inner deadzone, 0.98 outer saturation radius,
// Balanced curve). Does not alter core weighty_aim.c defaults so core unit tests stay untouched.
constexpr float kSandboxWaInnerDeadzone = 0.03f;
constexpr float kSandboxWaOuterDeadzone = 0.98f;

inline void apply_sandbox_wa_defaults(wa_stick_cfg_t& cfg) {
    wa_stick_cfg_defaults(&cfg);
    wa_select_curve(&cfg, WA_CURVE_BALANCED);
    cfg.inner_deadzone = kSandboxWaInnerDeadzone;
    cfg.outer_deadzone = kSandboxWaOuterDeadzone;
}

// Default Gyro Space per device: Local on handheld/phone (the Android build), Player with a
// controller on desktop. World stays selectable everywhere.
#if defined(__ANDROID__)
inline constexpr wa_gyro_space_t kSandboxDefaultGyroSpace = WA_GYRO_SPACE_LOCAL;
#else
inline constexpr wa_gyro_space_t kSandboxDefaultGyroSpace = WA_GYRO_SPACE_PLAYER;
#endif

// Gyro aim is ON by default in the sandbox (Always On) so a controller with a gyro (DualSense, DualShock 4,
// Switch Pro, ...) aims with it out of the box. The weighty-aim core default stays Off; the phone's own gyro
// has a separate opt-in (Phone Gyro Aim, off by default, see gyro_aim_allowed) so touch play is unchanged.
inline constexpr wa_gyro_mode_t kSandboxDefaultGyroMode = WA_GYRO_ALWAYS;

inline void apply_sandbox_gyro_defaults(wa_gyro_cfg_t& cfg) {
    wa_gyro_cfg_defaults(&cfg);
    cfg.space = kSandboxDefaultGyroSpace;
    cfg.mode  = kSandboxDefaultGyroMode;
}

// Which gyro may drive aim this frame. A controller gyro follows Gyro Mode alone. A device (phone /
// tablet) gyro is only a fallback when no controller gyro exists, and also needs the Phone Gyro Aim
// opt-in, so the controller default never switches phone gyro on. No gyro at all -> nothing to process.
inline bool gyro_aim_allowed(int gyro_mode, bool controller_gyro, bool device_gyro, bool phone_gyro_enabled) {
    if (gyro_mode == static_cast<int>(WA_GYRO_OFF)) return false;
    if (controller_gyro) return true;
    return device_gyro && phone_gyro_enabled;
}

// One-shot HUD toggle notice (gyro toggle, L1 Force Original Aim): pops up at full alpha, holds, then fades.
// The timer counts the seconds left; a new toggle restarts it from the top.
inline constexpr float kToggleToastHoldS = 1.5f;
inline constexpr float kToggleToastFadeS = 0.5f;
inline constexpr float kToggleToastTotalS = kToggleToastHoldS + kToggleToastFadeS;

inline float toggle_toast_alpha(float remaining_s) {
    if (remaining_s <= 0.0f) return 0.0f;
    return std::clamp(remaining_s / kToggleToastFadeS, 0.0f, 1.0f);
}

// Restarts the toast when a watched on/off state flips (state 0/1), else counts it down. A state of -1 means
// "not shown" (e.g. gyro not in Toggle mode): it clears the toast, and the next real state is taken silently,
// so switching modes or launching never pops a notice by itself.
inline void toggle_toast_step(int& prev_state, int state, float& remaining_s, float dt) {
    if (state < 0) {
        remaining_s = 0.0f;
    } else if (prev_state >= 0 && state != prev_state) {
        remaining_s = kToggleToastTotalS;
    } else {
        remaining_s = std::max(0.0f, remaining_s - dt);
    }
    prev_state = state;
}

// "Reset Gyro Tuning": core defaults (keeps mode) + per-device default space
inline void reset_sandbox_gyro_tuning(wa_gyro_cfg_t& cfg) {
    wa_reset_gyro(&cfg);
    cfg.space = kSandboxDefaultGyroSpace;
}

inline void reset_sandbox_wa_stick_response(wa_stick_cfg_t& cfg) {
    wa_reset_stick_response(&cfg);
    wa_select_curve(&cfg, WA_CURVE_BALANCED);
    cfg.inner_deadzone = kSandboxWaInnerDeadzone;
    cfg.outer_deadzone = kSandboxWaOuterDeadzone;
}

// Latches rising-edge button presses across frames where render FPS > physics tick rate
// (so 0-substep frames never drop jump/crouch/dash edges before the next physics tick).
struct InputEdgeLatch {
    bool jump_pressed   = false;
    bool crouch_pressed = false;
    bool dash_pressed   = false;

    void accumulate(bool jump, bool crouch, bool dash) {
        jump_pressed   = jump_pressed   || jump;
        crouch_pressed = crouch_pressed || crouch;
        dash_pressed   = dash_pressed   || dash;
    }

    void clear() {
        jump_pressed   = false;
        crouch_pressed = false;
        dash_pressed   = false;
    }
};

// Continuous (Full-Auto) & Semi-Auto weapon cadence controller.
// - Full-Auto (default): holding Fire fires cleanly at 60.0 / fire_rpm seconds per shot.
//   Releasing & re-pressing respects remaining cooldown (no burst exploit), and pressing
//   after cooldown reaches 0 fires immediately with zero dropped first shot.
// - Semi-Auto: fires at most once per rising-edge press, also respecting fire_rpm cooldown.
struct WeaponFireController {
    bool  auto_fire    = true;
    float fire_rpm     = 600.0f; // 60..1500 RPM
    float cooldown_sec = 0.0f;

    float shot_interval_sec() const {
        const float rpm = std::clamp(fire_rpm, 60.0f, 1500.0f);
        return 60.0f / rpm;
    }

    void reset() {
        cooldown_sec = 0.0f;
    }

    // Returns number of shots triggered on this frame (typically 0 or 1; capped at 4 for huge dt).
    int update(float dt_sec, bool active, bool fire_held, bool fire_pressed) {
        const float dt = std::max(0.0f, dt_sec);
        const float interval = shot_interval_sec();

        if (!active) {
            cooldown_sec = std::max(0.0f, cooldown_sec - dt);
            return 0;
        }

        if (!auto_fire) {
            cooldown_sec = std::max(0.0f, cooldown_sec - dt);
            if (fire_pressed && cooldown_sec <= 0.0f) {
                cooldown_sec = interval;
                return 1;
            }
            return 0;
        }

        // Full-auto mode:
        // If trigger is not held (and not just pressed), decay cooldown cleanly down to 0.
        if (!fire_held && !fire_pressed) {
            cooldown_sec = std::max(0.0f, cooldown_sec - dt);
            return 0;
        }

        // Trigger is held or newly pressed: advance timer and fire whenever cooldown <= 0,
        // carrying fractional remainder so average cadence matches fire_rpm accurately.
        int shots = 0;
        if (cooldown_sec <= 0.0f) {
            // Immediate first shot on rising press or ready hold
            shots = 1;
            cooldown_sec = interval;
        } else {
            cooldown_sec -= dt;
            while (cooldown_sec <= 1e-6f && shots < 4) {
                shots++;
                cooldown_sec += interval;
            }
            if (cooldown_sec < 0.0f) {
                cooldown_sec = 0.0f;
            }
        }
        return shots;
    }
};

// Pure routing policy for Tuning Panel menu bypass & gamepad Start-button toggle.
struct MenuRoutingResult {
    bool allow_kbm     = false; // Keyboard + Mouse drive game simulation
    bool allow_gamepad = false; // Gamepad sticks, triggers, buttons & gyro drive game simulation
    bool toggle_ui     = false; // Rising-edge Start button requested toggling ui_open
};

struct MenuInputRouter {
    bool prev_start = false;

    void reset() {
        prev_start = false;
    }

    MenuRoutingResult evaluate(
        bool window_focused,
        bool ui_open,
        bool fpv_overlay_wants_input,
        bool controller_bypasses_menu,
        bool start_held) {
        MenuRoutingResult r{};
        // Start button rising edge toggles the menu only when the window is focused
        // (SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS is enabled for sensors/connect events).
        r.toggle_ui = window_focused && start_held && !prev_start;
        prev_start = start_held;

        const bool effective_ui_open = r.toggle_ui ? !ui_open : ui_open;
        r.allow_kbm = window_focused && !effective_ui_open && !fpv_overlay_wants_input;
        r.allow_gamepad = window_focused && !fpv_overlay_wants_input &&
                          (!effective_ui_open || controller_bypasses_menu);
        return r;
    }
};

// Pure routing policy for Select / View (SDL_GAMEPAD_BUTTON_BACK) controller UI focus toggle.
// - When all UI windows are closed: pressing Select/View opens the Tuning Panel and routes the
//   controller to ImGui navigation (blocking gameplay inputs).
// - When any UI window is open: pressing Select/View toggles controller focus between driving
//   the ImGui UI and driving gameplay (when Controller Bypasses Menu is enabled).
// - Whenever all UI windows close, controller UI focus automatically resets to false.
struct ControllerUiFocusResult {
    bool open_tuning_panel   = false;
    bool controller_ui_focus = false;
};

struct ControllerUiFocusRouter {
    bool prev_back = false;

    void reset() {
        prev_back = false;
    }

    ControllerUiFocusResult evaluate(
        bool window_focused,
        bool any_ui_open,
        bool fpv_overlay_wants_input,
        bool current_ui_focus,
        bool back_held) {
        ControllerUiFocusResult r{};
        const bool back_pressed = window_focused && !fpv_overlay_wants_input && back_held && !prev_back;
        prev_back = back_held;

        bool focus = current_ui_focus;
        if (!any_ui_open) {
            focus = false;
            if (back_pressed) {
                r.open_tuning_panel = true;
                focus = true;
            }
        } else if (back_pressed) {
            focus = !focus;
        }
        r.controller_ui_focus = focus;
        return r;
    }
};

// Uniform ADS toggle policy for both RMB (KB+Mouse) and L2 (Gamepad) across normal
// FPS gameplay and Tuning Panel controller-bypass modes.
inline bool should_toggle_ads(
    bool ads_toggle_mode,
    bool fpv_mode,
    const MenuRoutingResult& routing,
    bool kbm_ads_pressed,
    bool gamepad_ads_pressed) {
    if (!ads_toggle_mode || fpv_mode) return false;
    return (routing.allow_kbm && kbm_ads_pressed) ||
           (routing.allow_gamepad && gamepad_ads_pressed);
}

// Holds a synthetic key-down pulse for at least hold_sec (default 25 ms) AND skips the
// triggering frame's pre-event dt so asynchronous threads (e.g. libfpv's 1 kHz sim thread)
// reliably poll the key-down state before key-up (0) is emitted.
struct KeyPulseTimer {
    static constexpr float kDefaultHoldSec = 0.025f;

    bool  active        = false;
    bool  armed_to_tick = false;
    float remaining_sec = 0.0f;

    void trigger(float hold_sec = kDefaultHoldSec) {
        active        = true;
        armed_to_tick = false;
        remaining_sec = std::max(0.0f, hold_sec);
    }

    void clear() {
        active        = false;
        armed_to_tick = false;
        remaining_sec = 0.0f;
    }

    // Returns true once when the pulse has been held long enough and key-up (0) should be sent.
    bool advance(float dt_sec) {
        if (!active) return false;
        if (!armed_to_tick) {
            armed_to_tick = true;
            return false;
        }
        remaining_sec -= std::max(0.0f, dt_sec);
        if (remaining_sec <= 1e-6f) {
            clear();
            return true;
        }
        return false;
    }
};

// Aiming Range live accuracy & hit-streak statistics
struct AimStats {
    int shots_fired    = 0;
    int target_hits    = 0;
    int pellets_fired  = 0;
    int pellets_hit    = 0;
    int current_streak = 0;
    int best_streak    = 0;

    float accuracy_pct() const {
        return shots_fired > 0
            ? (100.0f * static_cast<float>(target_hits) / static_cast<float>(shots_fired))
            : 0.0f;
    }

    float pellet_hit_pct() const {
        return pellets_fired > 0
            ? (100.0f * static_cast<float>(pellets_hit) / static_cast<float>(pellets_fired))
            : 0.0f;
    }

    void record_shot(bool hit_target, int shot_pellets = 1, int shot_pellets_hit = -1) {
        shots_fired++;
        pellets_fired += std::max(1, shot_pellets);
        pellets_hit   += (shot_pellets_hit >= 0) ? shot_pellets_hit : (hit_target ? 1 : 0);
        if (hit_target) {
            target_hits++;
            current_streak++;
            if (current_streak > best_streak) {
                best_streak = current_streak;
            }
        } else {
            current_streak = 0;
        }
    }

    void reset() {
        shots_fired    = 0;
        target_hits    = 0;
        pellets_fired  = 0;
        pellets_hit    = 0;
        current_streak = 0;
        best_streak    = 0;
    }
};

// Mode-2 gamepad -> Betaflight RC channel mapper matching libfpv's mapGamepad():
//   - Self-centering left stick Y: center (0) maps to idle throttle (-1.0), +1 maps to full (+1.0)
//   - Optional non-centering throttle gimbal mode maps full [-1, +1] directly
//   - Rising-edge latched toggles for Arm (South) and Turtle (North)
struct FpvGamepadInput {
    float left_x  = 0.0f; // Yaw
    float left_y  = 0.0f; // Throttle (+up)
    float right_x = 0.0f; // Roll
    float right_y = 0.0f; // Pitch (+up)
    bool  btn_arm    = false; // South (A / Cross)
    bool  btn_beeper = false; // East (B / Circle)
    bool  btn_turtle = false; // North (Y / Triangle)
    // Touch Mode-2 gimbals (mods/touch-controls): throttle is already non-centering [-1 idle, +1 full]
    // and all axes are already deadzoned by the touch core, so the mapper passes them straight through.
    bool  pre_conditioned = false;
};

struct FpvGamepadRcMapper {
    bool armed           = false;
    bool turtle          = false;
    bool prev_arm_btn    = false;
    bool prev_turtle_btn = false;
    bool non_centering_throttle = false;
    float deadband_radius       = 0.08f;

    static float apply_deadband(float v, float db) {
        if (std::fabs(v) < db) return 0.0f;
        return std::clamp((v - std::copysign(db, v)) / (1.0f - db), -1.0f, 1.0f);
    }

    void reset_switches() {
        armed  = false;
        turtle = false;
    }

    // Fills AETR + AUX1..AUX6 (count >= 10)
    void map_channels(const FpvGamepadInput& in, bool angle_mode, bool show_osd, float out_ch[10]) {
        if (in.btn_arm && !prev_arm_btn) {
            armed = !armed;
        }
        prev_arm_btn = in.btn_arm;

        if (in.btn_turtle && !prev_turtle_btn) {
            turtle = !turtle;
        }
        prev_turtle_btn = in.btn_turtle;

        float thr = -1.0f;
        if (in.pre_conditioned) {
            thr = std::clamp(in.left_y, -1.0f, 1.0f);
        } else if (non_centering_throttle) {
            thr = std::clamp(in.left_y, -1.0f, 1.0f);
        } else {
            const float pos = std::max(0.0f, apply_deadband(in.left_y, deadband_radius));
            thr = pos * 2.0f - 1.0f; // Center (0) -> -1.0 idle, full up (+1) -> +1.0
        }

        const float db = in.pre_conditioned ? 0.0f : deadband_radius;
        out_ch[0] = apply_deadband(in.right_x, db); // Aileron (Roll)
        out_ch[1] = apply_deadband(in.right_y, db); // Elevator (Pitch)
        out_ch[2] = thr;                            // Throttle
        out_ch[3] = apply_deadband(in.left_x,  db); // Rudder (Yaw)
        out_ch[4] = armed ? 1.0f : -1.0f;                        // AUX1: ARM
        out_ch[5] = angle_mode ? 1.0f : -1.0f;                   // AUX2: ANGLE mode
        out_ch[6] = in.btn_beeper ? 1.0f : -1.0f;                // AUX3: BEEPER
        out_ch[7] = turtle ? 1.0f : -1.0f;                       // AUX4: TURTLE
        out_ch[8] = 1.0f;                                        // AUX5: AIR MODE
        out_ch[9] = show_osd ? -1.0f : 1.0f;                     // AUX6: OSD DISABLE
    }
};

// Display orientation enum mirroring SDL_DisplayOrientation without requiring SDL headers
// so sensor remapping is directly unit-testable in headless smoke tests.
enum class SensorDisplayOrientation : int {
    Unknown          = 0,
    Landscape        = 1, // Phone rotated 90 deg CCW from portrait (earpiece on left)
    LandscapeFlipped = 2, // Phone rotated 90 deg CW from portrait (earpiece on right)
    Portrait         = 3, // Natural upright portrait
    PortraitFlipped  = 4, // Upside-down portrait
};

// Maps orientation to 90-deg CCW step index relative to Portrait:
//   Portrait=0, Landscape=1, PortraitFlipped=2, LandscapeFlipped=3.
inline int sensor_orientation_ccw_index(SensorDisplayOrientation o) {
    switch (o) {
    case SensorDisplayOrientation::Landscape:        return 1;
    case SensorDisplayOrientation::PortraitFlipped:  return 2;
    case SensorDisplayOrientation::LandscapeFlipped: return 3;
    case SensorDisplayOrientation::Portrait:
    case SensorDisplayOrientation::Unknown:
    default:                                         return 0;
    }
}

// Remaps raw device-frame 3-axis sensor readings (relative to device natural orientation:
// +X right, +Y top, +Z out of screen) into screen-aligned controller axes expected by
// weighty_aim (wa_gyro_sensor_t), composing natural and current display orientations so
// both natural-portrait phones and natural-landscape tablets remap accurately.
// Determinant is strictly +1 across all combinations (proper SO(3) rotation).
inline void remap_sensor_for_display_orientation(
    const float raw_xyz[3],
    SensorDisplayOrientation natural_orientation,
    SensorDisplayOrientation current_orientation,
    float out_xyz[3]) {
    const float x = raw_xyz[0];
    const float y = raw_xyz[1];
    const float z = raw_xyz[2];
    const int nat_idx = sensor_orientation_ccw_index(natural_orientation);
    const int cur_idx = sensor_orientation_ccw_index(current_orientation);
    const int steps_ccw = (cur_idx - nat_idx + 4) % 4;
    switch (steps_ccw) {
    case 1: // Rotated 90 deg CCW from natural
        out_xyz[0] = -y;
        out_xyz[1] =  x;
        out_xyz[2] =  z;
        break;
    case 2: // Rotated 180 deg from natural
        out_xyz[0] = -x;
        out_xyz[1] = -y;
        out_xyz[2] =  z;
        break;
    case 3: // Rotated 90 deg CW from natural
        out_xyz[0] =  y;
        out_xyz[1] = -x;
        out_xyz[2] =  z;
        break;
    case 0:
    default:
        out_xyz[0] =  x;
        out_xyz[1] =  y;
        out_xyz[2] =  z;
        break;
    }
}

// Convenience overload assuming natural-portrait phone orientation.
inline void remap_sensor_for_display_orientation(
    const float raw_xyz[3],
    SensorDisplayOrientation current_orientation,
    float out_xyz[3]) {
    remap_sensor_for_display_orientation(
        raw_xyz, SensorDisplayOrientation::Portrait, current_orientation, out_xyz);
}

// Convert W3C screen.orientation.angle (or legacy window.orientation, e.g. -90) into
// SensorDisplayOrientation relative to natural orientation (0=Portrait, 90=Landscape CCW,
// 180=PortraitFlipped, 270/-90=LandscapeFlipped CW).
inline SensorDisplayOrientation orientation_from_screen_angle(int angle_deg) {
    const int norm = ((angle_deg % 360) + 360) % 360;
    if (norm >= 45 && norm < 135)  return SensorDisplayOrientation::Landscape;
    if (norm >= 135 && norm < 225) return SensorDisplayOrientation::PortraitFlipped;
    if (norm >= 225 && norm < 315) return SensorDisplayOrientation::LandscapeFlipped;
    return SensorDisplayOrientation::Portrait;
}

// Stable bitmask shared between sandbox/web/webhid_controller.js and InputManager
// so WebHID DualSense/DS4 input reports drive sticks, triggers, D-pad, and all buttons
// directly even when Chrome's Web Gamepad API stops updating after BT report 0x31/0x11.
inline constexpr uint32_t kWebHidBtnSouth         = 1u << 0;  // Cross / A
inline constexpr uint32_t kWebHidBtnEast          = 1u << 1;  // Circle / B
inline constexpr uint32_t kWebHidBtnWest          = 1u << 2;  // Square / X
inline constexpr uint32_t kWebHidBtnNorth         = 1u << 3;  // Triangle / Y
inline constexpr uint32_t kWebHidBtnBack          = 1u << 4;  // Create / Share / View
inline constexpr uint32_t kWebHidBtnGuide         = 1u << 5;  // PS button
inline constexpr uint32_t kWebHidBtnStart         = 1u << 6;  // Options / Menu
inline constexpr uint32_t kWebHidBtnLeftStick     = 1u << 7;  // L3
inline constexpr uint32_t kWebHidBtnRightStick    = 1u << 8;  // R3
inline constexpr uint32_t kWebHidBtnLeftShoulder  = 1u << 9;  // L1
inline constexpr uint32_t kWebHidBtnRightShoulder = 1u << 10; // R1
inline constexpr uint32_t kWebHidBtnDpadUp        = 1u << 11;
inline constexpr uint32_t kWebHidBtnDpadDown      = 1u << 12;
inline constexpr uint32_t kWebHidBtnDpadLeft      = 1u << 13;
inline constexpr uint32_t kWebHidBtnDpadRight     = 1u << 14;
inline constexpr uint32_t kWebHidBtnTouchpad      = 1u << 15; // Touchpad click

struct WebHidGamepadSnapshot {
    float    lx      = 0.0f; // [-1, +1], +right
    float    ly      = 0.0f; // [-1, +1], +up
    float    rx      = 0.0f; // [-1, +1], +right
    float    ry      = 0.0f; // [-1, +1], +up
    float    lt      = 0.0f; // [0, 1]
    float    rt      = 0.0f; // [0, 1]
    uint32_t buttons = 0u;   // kWebHidBtn* bitmask
};

// Decode Sony PlayStation HID 4-bit D-pad hat (0=U, 1=UR, 2=R, 3=DR, 4=D, 5=DL, 6=L, 7=UL, 8+=center)
inline uint32_t webhid_dpad_hat_to_mask(uint8_t hat_nibble) {
    switch (hat_nibble & 0x0Fu) {
    case 0: return kWebHidBtnDpadUp;
    case 1: return kWebHidBtnDpadUp | kWebHidBtnDpadRight;
    case 2: return kWebHidBtnDpadRight;
    case 3: return kWebHidBtnDpadDown | kWebHidBtnDpadRight;
    case 4: return kWebHidBtnDpadDown;
    case 5: return kWebHidBtnDpadDown | kWebHidBtnDpadLeft;
    case 6: return kWebHidBtnDpadLeft;
    case 7: return kWebHidBtnDpadUp | kWebHidBtnDpadLeft;
    default: return 0u;
    }
}

// Convert unsigned 8-bit HID stick axis [0..255] into [-1, +1] matching SDL3 PS4/PS5 HID driver
inline float webhid_normalize_u8_stick(uint8_t raw) {
    const int s16 = static_cast<int>(raw) * 257 - 32768;
    return s16 < 0 ? (static_cast<float>(s16) / 32768.0f) : (static_cast<float>(s16) / 32767.0f);
}

// Pure-C++ decoder for DualSense (USB 0x01, BT 0x31, BT simple 0x01) and DualShock 4 (USB 0x01, BT 0x11..0x19)
// WebHID payloads (reportId stripped, matching WebHID event.data) — directly unit-testable in smoke_tests.
inline bool decode_sony_webhid_gamepad(
    bool is_dualsense, uint8_t report_id, const uint8_t* data, size_t len, WebHidGamepadSnapshot& out) {
    if (!data) return false;
    size_t base = 0;
    bool ps5_full_layout = false;

    if (is_dualsense) {
        if (report_id == 0x31 && len >= 11) {
            base = 1; // 1-byte BT header before PS5StatePacket_t
            ps5_full_layout = true;
        } else if (report_id == 0x01 && len >= 40 && len != 77) {
            base = 0; // USB PS5StatePacket_t (63 bytes)
            ps5_full_layout = true;
        } else if (report_id == 0x01 && len >= 9) {
            base = 0; // BT PS5SimpleStatePacket_t (9 or 77 bytes)
            ps5_full_layout = false;
        } else {
            return false;
        }
    } else {
        if (report_id >= 0x11 && report_id <= 0x19 && len >= 11 && (data[0] & 0x80u) != 0) {
            base = 2; // 2-byte BT header before PS4StatePacket_t
            ps5_full_layout = false;
        } else if (report_id == 0x01 && len >= 9) {
            base = 0; // USB or simple BT PS4StatePacket_t
            ps5_full_layout = false;
        } else {
            return false;
        }
    }

    const uint8_t raw_lx = data[base + 0];
    const uint8_t raw_ly = data[base + 1];
    const uint8_t raw_rx = data[base + 2];
    const uint8_t raw_ry = data[base + 3];

    uint8_t btn0 = 0, btn1 = 0, btn2 = 0;
    uint8_t raw_lt = 0, raw_rt = 0;
    if (ps5_full_layout) {
        raw_lt = data[base + 4];
        raw_rt = data[base + 5];
        btn0   = data[base + 7];
        btn1   = data[base + 8];
        btn2   = data[base + 9];
    } else {
        btn0   = data[base + 4];
        btn1   = data[base + 5];
        btn2   = data[base + 6];
        raw_lt = data[base + 7];
        raw_rt = data[base + 8];
    }

    // Digital trigger fallback (mirrors SDL3 PS4/PS5 drivers)
    if (raw_lt == 0 && (btn1 & 0x04u)) raw_lt = 255;
    if (raw_rt == 0 && (btn1 & 0x08u)) raw_rt = 255;

    uint32_t mask = webhid_dpad_hat_to_mask(btn0 & 0x0Fu);
    if (btn0 & 0x10u) mask |= kWebHidBtnWest;
    if (btn0 & 0x20u) mask |= kWebHidBtnSouth;
    if (btn0 & 0x40u) mask |= kWebHidBtnEast;
    if (btn0 & 0x80u) mask |= kWebHidBtnNorth;

    if (btn1 & 0x01u) mask |= kWebHidBtnLeftShoulder;
    if (btn1 & 0x02u) mask |= kWebHidBtnRightShoulder;
    if (btn1 & 0x10u) mask |= kWebHidBtnBack;
    if (btn1 & 0x20u) mask |= kWebHidBtnStart;
    if (btn1 & 0x40u) mask |= kWebHidBtnLeftStick;
    if (btn1 & 0x80u) mask |= kWebHidBtnRightStick;

    if (btn2 & 0x01u) mask |= kWebHidBtnGuide;
    if (btn2 & 0x02u) mask |= kWebHidBtnTouchpad;

    out.lx      =  webhid_normalize_u8_stick(raw_lx);
    out.ly      = -webhid_normalize_u8_stick(raw_ly); // +Y up
    out.rx      =  webhid_normalize_u8_stick(raw_rx);
    out.ry      = -webhid_normalize_u8_stick(raw_ry); // +Y up
    out.lt      = static_cast<float>(raw_lt) / 255.0f;
    out.rt      = static_cast<float>(raw_rt) / 255.0f;
    out.buttons = mask;
    return true;
}

} // namespace sb
