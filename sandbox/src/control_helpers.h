#pragma once

#include "weighty_aim.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sb {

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

// Mouse wheel bindable actions for Apex movement (scroll-up tap-strafe / scroll-down bhop)
enum class WheelAction : int {
    None             = 0,
    ForwardTapStrafe = 1,
    Jump             = 2,
    Grapple          = 3,
    Count            = 4,
};

inline const char* wheel_action_name(WheelAction a, bool esdf = false) {
    switch (a) {
    case WheelAction::None:             return "None";
    case WheelAction::ForwardTapStrafe: return esdf ? "Tap-Strafe (E)" : "Tap-Strafe (W)";
    case WheelAction::Jump:             return "Jump";
    case WheelAction::Grapple:          return "Grapple";
    default:                            return "None";
    }
}

// Keyboard layout presets:
// - Wasd: traditional W/A/S/D movement + Left Ctrl / C crouch.
// - Esdf: E/S/D/F movement + Z as Ctrl (plus C / Left Ctrl crouch), with colliding action keys shifted
//   one column right (Q->W, E->R, F->G, R->T, T->Y, G->B) so browser Ctrl+W never closes the tab.
enum class KeyboardLayout : int {
    Wasd = 0,
    Esdf = 1,
    Count = 2,
};

inline const char* keyboard_layout_name(KeyboardLayout layout) {
    return layout == KeyboardLayout::Esdf ? "ESDF (Z = Ctrl)" : "WASD";
}

// The four crouch buttons, each held or toggled. Touch has the same rules in mods/touch-controls (TC_BEHAVIOR_TOGGLE).
struct CrouchButtons {
    enum Slot { Key = 0, KeyAlt, Pad, PadAlt, Count };
    struct In {
        bool down[Count]    = {}; // really pressed right now, also while the player may not use it
        bool tapped[Count]  = {}; // went down since the last step, even if it is up again
        bool toggle[Count]  = {};
        bool allowed[Count] = {};
        bool latching       = true;  // false in modes that use the buttons their own way: every button is held
        bool tap_only       = false; // on a wall, ledge or rope: every press is a new crouch, never standing up
    };
    struct Out { bool held = false, pressed = false; bool toggled_on = false; };

    bool latched = false;
    int  owner   = 0;           // the button that latched it
    bool was_down[Count] = {};

    void release() { latched = false; }
    // Focus lost or input reset: a button that is still down counts again only after it was let go
    void reset() {
        latched = false;
        for (bool& w : was_down) w = true;
    }

    Out step(const In& in) {
        Out out;
        if (latched && (!in.latching || !in.toggle[owner] || !in.allowed[owner])) latched = false;
        for (int i = 0; i < Count; ++i) {
            const bool press = !was_down[i] && (in.down[i] || in.tapped[i]);
            was_down[i] = in.down[i];
            if (!in.allowed[i]) continue;
            if (!in.latching || !in.toggle[i]) {
                out.held = out.held || in.down[i];
                if (press) {
                    out.pressed = true;
                    latched = false; // a held button takes over: letting it go stands up
                }
            } else if (press) {
                latched = in.tap_only || !latched;
                owner = i;
                out.toggled_on = latched;
                out.pressed = out.pressed || latched;
            }
        }
        out.held = out.held || latched;
        return out;
    }
};

// Configurable keyboard (SDL_Scancode int values), mouse wheel/side-button, and controller
// (SDL_GamepadButton int values) bindings. Header-only & SDL-free for settings + smoke tests.
struct ControlBindings {
    KeyboardLayout keyboard_layout = KeyboardLayout::Wasd;

    // Keyboard scancodes (USB HID / SDL3 SDL_Scancode values)
    int move_forward  = 26;  // SDL_SCANCODE_W (ESDF: E = 8)
    int move_back     = 22;  // SDL_SCANCODE_S (ESDF: D = 7)
    int move_left     = 4;   // SDL_SCANCODE_A (ESDF: S = 22)
    int move_right    = 7;   // SDL_SCANCODE_D (ESDF: F = 9)
    int jump          = 44;  // SDL_SCANCODE_SPACE
    int crouch        = 224; // SDL_SCANCODE_LCTRL (ESDF: Z = 29, acts as Ctrl)
    int crouch_alt    = 6;   // SDL_SCANCODE_C
    int sprint        = 225; // SDL_SCANCODE_LSHIFT
    int grapple       = 20;  // SDL_SCANCODE_Q (ESDF: W = 26)
    int grapple_alt   = 9;   // SDL_SCANCODE_F (ESDF: B = 5)
    int ledge_boost   = 25;  // SDL_SCANCODE_V
    int quick_reset   = 21;  // SDL_SCANCODE_R (ESDF: T = 23)
    int slowmo_toggle = 23;  // SDL_SCANCODE_T (ESDF: Y = 28)
    int bookmark_save = 13;  // SDL_SCANCODE_J in both layouts: aim drills and practice bookmarks

    // Mouse wheel & side button bindings
    WheelAction wheel_up       = WheelAction::ForwardTapStrafe;
    WheelAction wheel_down     = WheelAction::Jump;
    bool        mouse4_grapple = true;

    // Controller bindings (SDL3 SDL_GamepadButton values)
    int pad_jump        = 0;  // SDL_GAMEPAD_BUTTON_SOUTH (A / Cross)
    int pad_crouch      = 1;  // SDL_GAMEPAD_BUTTON_EAST (B / Circle)
    int pad_crouch_alt  = 8;  // SDL_GAMEPAD_BUTTON_RIGHT_STICK (R3)
    int pad_sprint      = 7;  // SDL_GAMEPAD_BUTTON_LEFT_STICK (L3)
    int pad_grapple     = 9;  // SDL_GAMEPAD_BUTTON_LEFT_SHOULDER (LB / L1)
    int pad_ledge_boost = 10; // SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER (RB / R1)
    int pad_quick_reset = 11; // SDL_GAMEPAD_BUTTON_DPAD_UP
    int pad_slowmo      = 12; // SDL_GAMEPAD_BUTTON_DPAD_DOWN

    // Crouch per button: true = press to crouch or slide, press again or jump to stand up; false = while held
    bool crouch_toggle         = false;
    bool crouch_alt_toggle     = false;
    bool pad_crouch_toggle     = false;
    bool pad_crouch_alt_toggle = true;

    // Auto-sprint in Apex movement when moving forward (provides sprint=1 for superglides)
    bool auto_sprint_apex = true;

    bool is_esdf() const { return keyboard_layout == KeyboardLayout::Esdf; }

    // Apply a keyboard layout preset while keeping wheel, side-button, and gamepad choices intact.
    void apply_keyboard_layout(KeyboardLayout layout) {
        keyboard_layout = (layout == KeyboardLayout::Esdf) ? KeyboardLayout::Esdf : KeyboardLayout::Wasd;
        if (keyboard_layout == KeyboardLayout::Esdf) {
            move_forward  = 8;   // SDL_SCANCODE_E
            move_back     = 7;   // SDL_SCANCODE_D
            move_left     = 22;  // SDL_SCANCODE_S
            move_right    = 9;   // SDL_SCANCODE_F
            jump          = 44;  // SDL_SCANCODE_SPACE
            crouch        = 29;  // SDL_SCANCODE_Z (acts as Ctrl)
            crouch_alt    = 6;   // SDL_SCANCODE_C
            sprint        = 225; // SDL_SCANCODE_LSHIFT
            grapple       = 26;  // SDL_SCANCODE_W
            grapple_alt   = 5;   // SDL_SCANCODE_B
            ledge_boost   = 25;  // SDL_SCANCODE_V
            quick_reset   = 23;  // SDL_SCANCODE_T
            slowmo_toggle = 28;  // SDL_SCANCODE_Y
            bookmark_save = 13;  // SDL_SCANCODE_J
        } else {
            move_forward  = 26;  // SDL_SCANCODE_W
            move_back     = 22;  // SDL_SCANCODE_S
            move_left     = 4;   // SDL_SCANCODE_A
            move_right    = 7;   // SDL_SCANCODE_D
            jump          = 44;  // SDL_SCANCODE_SPACE
            crouch        = 224; // SDL_SCANCODE_LCTRL
            crouch_alt    = 6;   // SDL_SCANCODE_C
            sprint        = 225; // SDL_SCANCODE_LSHIFT
            grapple       = 20;  // SDL_SCANCODE_Q
            grapple_alt   = 9;   // SDL_SCANCODE_F
            ledge_boost   = 25;  // SDL_SCANCODE_V
            quick_reset   = 21;  // SDL_SCANCODE_R
            slowmo_toggle = 23;  // SDL_SCANCODE_T
            bookmark_save = 13;  // SDL_SCANCODE_J
        }
    }

    // The action on this key as the menu calls it, or null
    const char* action_on(int scancode) const {
        const struct { int key; const char* name; } all[] = {
            {move_forward, "Forward"}, {move_back, "Back"}, {move_left, "Left"}, {move_right, "Right"}, {jump, "Jump"},
            {crouch, "Crouch"}, {crouch_alt, "Crouch Alt"}, {sprint, "Sprint"}, {grapple, "Grapple / Stim"},
            {grapple_alt, "Grapple / Stim Alt"}, {ledge_boost, "Ledge Boost"}, {quick_reset, "Quick Reset"},
            {slowmo_toggle, "Slow-Mo"}, {bookmark_save, "Drill / Save Bookmark"},
        };
        for (const auto& a : all) {
            if (a.key == scancode) return a.name;
        }
        return nullptr;
    }
    bool uses_key(int scancode) const { return action_on(scancode) != nullptr; }

    // Grenades: G throws in both layouts, wherever grenades can be thrown. An action the player put on G as well works
    // everywhere else (see SandboxApp::nade_key and InputManager::reserve_key).
    static constexpr int kThrowKey = 10;
    // The next grenade: next to the walking hand. 0: the player uses that key for something else, which wins
    int next_grenade_key() const {
        const int k = is_esdf() ? 4 : 29;
        return uses_key(k) ? 0 : k;
    }

    // Saves from before G threw grenades: the old default keys of drills and bookmarks (G, ESDF B) and of the second
    // grapple key (ESDF G) become today's. Every other key is the player's own and stays, and so does an old default
    // whose new key the player already uses. True: something changed.
    bool move_old_default_keys() {
        bool changed = false;
        if (bookmark_save == (is_esdf() ? 5 : 10) && !uses_key(13)) {
            bookmark_save = 13;
            changed = true;
        }
        if (is_esdf() && grapple_alt == 10 && !uses_key(5)) {
            grapple_alt = 5;
            changed = true;
        }
        return changed;
    }

    static ControlBindings for_layout(KeyboardLayout layout) {
        ControlBindings b{};
        b.apply_keyboard_layout(layout);
        return b;
    }

    void reset_keyboard_defaults() { apply_keyboard_layout(keyboard_layout); }
    void reset_defaults() { *this = ControlBindings{}; }
};

// Lightweight ring buffer of recent discrete input events for Practice Mode HUD overlay.
struct InputHistoryEntry {
    double time_sec = 0.0;
    float  delta_ms = 0.0f; // milliseconds elapsed since previous recorded input event
    char   tag[8]   = {};   // "W", "A", "S", "D", "MWU", "MWD", "JMP", "CRH", "GRP", "BST", "RST", etc.
};

struct InputHistoryBuffer {
    static constexpr int kCapacity = 32;

    InputHistoryEntry entries[kCapacity]{};
    int               head          = 0;
    int               count         = 0;
    double            last_time_sec = -1.0;

    void clear() {
        head          = 0;
        count         = 0;
        last_time_sec = -1.0;
    }

    void push(double time_sec, const char* tag) {
        if (!tag || !tag[0]) return;
        InputHistoryEntry& e = entries[head];
        e.time_sec = time_sec;
        e.delta_ms = (last_time_sec >= 0.0 && time_sec >= last_time_sec)
            ? static_cast<float>((time_sec - last_time_sec) * 1000.0)
            : 0.0f;
        int i = 0;
        for (; i < 7 && tag[i] != '\0'; ++i) {
            e.tag[i] = tag[i];
        }
        e.tag[i]      = '\0';
        last_time_sec = time_sec;
        head          = (head + 1) % kCapacity;
        if (count < kCapacity) count++;
    }

    int size() const { return count; }

    // Index 0 = oldest retained entry, size()-1 = most recent
    const InputHistoryEntry& at_oldest(int idx) const {
        const int clamped = std::clamp(idx, 0, std::max(0, count - 1));
        const int start   = (count < kCapacity) ? 0 : head;
        return entries[(start + clamped) % kCapacity];
    }

    // Index 0 = most recent entry, size()-1 = oldest retained
    const InputHistoryEntry& at_recent(int idx) const {
        const int clamped = std::clamp(idx, 0, std::max(0, count - 1));
        const int pos     = (head - 1 - clamped + kCapacity * 2) % kCapacity;
        return entries[pos];
    }
};

// Single physics-substep edge snapshot emitted by InputEdgeLatch::consume_substep().
struct LatchedSubstepEdges {
    bool jump_pressed          = false;
    bool crouch_pressed        = false;
    bool dash_pressed          = false;
    bool grapple_pressed       = false;
    bool boost_pressed         = false;
    bool quick_reset_pressed   = false;
    bool slowmo_toggle_pressed = false;
    bool bookmark_save_pressed = false;
    bool  tap_strafe_w_pulse    = false; // 1 discrete scroll-wheel forward tap-strafe pulse
    bool  digital_move_press    = false; // 1 fresh digital movement key / wheel pulse
    float digital_wish_fwd      = 0.0f;  // latched wish_forward for a brief key tap on a 0-substep frame
    float digital_wish_rgt      = 0.0f;  // latched wish_right for a brief key tap on a 0-substep frame
};

// Latches rising-edge button presses across frames where render FPS > physics tick rate
// (so 0-substep frames never drop edges before the next physics tick), queues discrete
// scroll-wheel tap-strafe pulses across consecutive substeps, and sequences Jump->Crouch
// pairs onto consecutive substeps (N, N+1) when Jump strictly preceded Crouch within a frame.
struct InputEdgeLatch {
    static constexpr int kMaxQueuedPulses = 16;

    bool jump_pressed              = false;
    bool crouch_pressed            = false;
    bool dash_pressed              = false;
    bool grapple_pressed           = false;
    bool boost_pressed             = false;
    bool quick_reset_pressed       = false;
    bool slowmo_toggle_pressed     = false;
    bool bookmark_save_pressed     = false;
    int   tap_strafe_w_pulses       = 0;
    int   digital_move_press_count  = 0;
    float latched_wish_fwd          = 0.0f;
    float latched_wish_rgt          = 0.0f;
    bool  deferred_crouch_next_tick = false;

    void accumulate(bool jump, bool crouch, bool dash) {
        jump_pressed   = jump_pressed   || jump;
        crouch_pressed = crouch_pressed || crouch;
        dash_pressed   = dash_pressed   || dash;
    }

    void accumulate_extended(
        bool jump,
        bool crouch,
        bool dash,
        bool grapple,
        bool boost,
        bool quick_reset,
        bool slowmo_toggle,
        bool bookmark_save,
        int   w_pulses,
        int   digital_move_presses,
        bool  jump_before_crouch,
        float wish_fwd = 0.0f,
        float wish_rgt = 0.0f) {
        if (jump && crouch && jump_before_crouch) {
            // Same render frame with verified jump_event_ns < crouch_event_ns:
            // emit Jump on this substep and defer Crouch to the very next substep (N+1).
            jump_pressed = true;
            if (!crouch_pressed) {
                deferred_crouch_next_tick = true;
            }
        } else if (!jump && crouch && jump_pressed && !crouch_pressed) {
            // High render FPS (> physics Hz): Jump latched on an earlier 0-substep frame,
            // Crouch arrived on a later frame before the substep ran -> preserve 1-tick order.
            deferred_crouch_next_tick = true;
        } else {
            // Simultaneous, crouch-first, or single-button press: emit authentically as-is.
            jump_pressed   = jump_pressed   || jump;
            crouch_pressed = crouch_pressed || crouch;
        }

        dash_pressed          = dash_pressed          || dash;
        grapple_pressed       = grapple_pressed       || grapple;
        boost_pressed         = boost_pressed         || boost;
        quick_reset_pressed   = quick_reset_pressed   || quick_reset;
        slowmo_toggle_pressed = slowmo_toggle_pressed || slowmo_toggle;
        bookmark_save_pressed = bookmark_save_pressed || bookmark_save;

        if (w_pulses > 0) {
            tap_strafe_w_pulses = std::min(kMaxQueuedPulses, tap_strafe_w_pulses + w_pulses);
        }
        if (digital_move_presses > 0) {
            digital_move_press_count = std::min(kMaxQueuedPulses, digital_move_press_count + digital_move_presses);
            if (std::fabs(wish_fwd) > 1e-4f || std::fabs(wish_rgt) > 1e-4f) {
                latched_wish_fwd = wish_fwd;
                latched_wish_rgt = wish_rgt;
            }
        }
    }

    LatchedSubstepEdges consume_substep() {
        LatchedSubstepEdges out{};
        out.jump_pressed          = jump_pressed;
        out.crouch_pressed        = crouch_pressed;
        out.dash_pressed          = dash_pressed;
        out.grapple_pressed       = grapple_pressed;
        out.boost_pressed         = boost_pressed;
        out.quick_reset_pressed   = quick_reset_pressed;
        out.slowmo_toggle_pressed = slowmo_toggle_pressed;
        out.bookmark_save_pressed = bookmark_save_pressed;

        if (tap_strafe_w_pulses > 0) {
            out.tap_strafe_w_pulse = true;
            tap_strafe_w_pulses--;
        }
        if (digital_move_press_count > 0) {
            out.digital_move_press = true;
            out.digital_wish_fwd   = latched_wish_fwd;
            out.digital_wish_rgt   = latched_wish_rgt;
            digital_move_press_count--;
            if (digital_move_press_count == 0) {
                latched_wish_fwd = 0.0f;
                latched_wish_rgt = 0.0f;
            }
        }

        jump_pressed              = false;
        crouch_pressed            = deferred_crouch_next_tick;
        deferred_crouch_next_tick = false;
        dash_pressed              = false;
        grapple_pressed           = false;
        boost_pressed             = false;
        quick_reset_pressed       = false;
        slowmo_toggle_pressed     = false;
        bookmark_save_pressed     = false;
        return out;
    }

    void clear() {
        jump_pressed              = false;
        crouch_pressed            = false;
        dash_pressed              = false;
        grapple_pressed           = false;
        boost_pressed             = false;
        quick_reset_pressed       = false;
        slowmo_toggle_pressed     = false;
        bookmark_save_pressed     = false;
        tap_strafe_w_pulses       = 0;
        digital_move_press_count  = 0;
        latched_wish_fwd          = 0.0f;
        latched_wish_rgt          = 0.0f;
        deferred_crouch_next_tick = false;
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
