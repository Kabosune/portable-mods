#include "input_manager.h"
#include "math_types.h"
#include "web_pad_layout.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

namespace sb {

static_assert(ControlBindings{}.move_forward    == SDL_SCANCODE_W,      "ControlBindings::move_forward mismatch");
static_assert(ControlBindings{}.move_back       == SDL_SCANCODE_S,      "ControlBindings::move_back mismatch");
static_assert(ControlBindings{}.move_left       == SDL_SCANCODE_A,      "ControlBindings::move_left mismatch");
static_assert(ControlBindings{}.move_right      == SDL_SCANCODE_D,      "ControlBindings::move_right mismatch");
static_assert(ControlBindings{}.jump            == SDL_SCANCODE_SPACE,  "ControlBindings::jump mismatch");
static_assert(ControlBindings{}.crouch          == SDL_SCANCODE_LCTRL,  "ControlBindings::crouch mismatch");
static_assert(ControlBindings{}.crouch_alt      == SDL_SCANCODE_C,      "ControlBindings::crouch_alt mismatch");
static_assert(ControlBindings{}.sprint          == SDL_SCANCODE_LSHIFT, "ControlBindings::sprint mismatch");
static_assert(ControlBindings{}.grapple         == SDL_SCANCODE_Q,      "ControlBindings::grapple mismatch");
static_assert(ControlBindings{}.grapple_alt     == SDL_SCANCODE_F,      "ControlBindings::grapple_alt mismatch");
static_assert(ControlBindings{}.ledge_boost     == SDL_SCANCODE_V,      "ControlBindings::ledge_boost mismatch");
static_assert(ControlBindings{}.quick_reset     == SDL_SCANCODE_R,      "ControlBindings::quick_reset mismatch");
static_assert(ControlBindings{}.slowmo_toggle   == SDL_SCANCODE_T,      "ControlBindings::slowmo_toggle mismatch");
static_assert(ControlBindings{}.bookmark_save   == SDL_SCANCODE_J,      "ControlBindings::bookmark_save mismatch");
static_assert(SDL_SCANCODE_E == 8 && SDL_SCANCODE_Z == 29 && SDL_SCANCODE_Y == 28 && SDL_SCANCODE_B == 5 &&
              ControlBindings::kThrowKey == SDL_SCANCODE_G && SDL_SCANCODE_A == 4,
              "Layout and throw key scancode constants mismatch");
static_assert(ControlBindings{}.pad_jump        == SDL_GAMEPAD_BUTTON_SOUTH,          "ControlBindings::pad_jump mismatch");
static_assert(ControlBindings{}.pad_crouch      == SDL_GAMEPAD_BUTTON_EAST,           "ControlBindings::pad_crouch mismatch");
static_assert(ControlBindings{}.pad_crouch_alt  == SDL_GAMEPAD_BUTTON_RIGHT_STICK,    "ControlBindings::pad_crouch_alt mismatch");
static_assert(ControlBindings{}.pad_sprint      == SDL_GAMEPAD_BUTTON_LEFT_STICK,     "ControlBindings::pad_sprint mismatch");
static_assert(ControlBindings{}.pad_grapple     == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,  "ControlBindings::pad_grapple mismatch");
static_assert(ControlBindings{}.pad_ledge_boost == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "ControlBindings::pad_ledge_boost mismatch");
static_assert(ControlBindings{}.pad_quick_reset == SDL_GAMEPAD_BUTTON_DPAD_UP,        "ControlBindings::pad_quick_reset mismatch");
static_assert(ControlBindings{}.pad_slowmo      == SDL_GAMEPAD_BUTTON_DPAD_DOWN,      "ControlBindings::pad_slowmo mismatch");

static bool webhid_button_is_set(uint32_t mask, SDL_GamepadButton b) {
    switch (b) {
    case SDL_GAMEPAD_BUTTON_SOUTH:          return (mask & kWebHidBtnSouth) != 0;
    case SDL_GAMEPAD_BUTTON_EAST:           return (mask & kWebHidBtnEast) != 0;
    case SDL_GAMEPAD_BUTTON_WEST:           return (mask & kWebHidBtnWest) != 0;
    case SDL_GAMEPAD_BUTTON_NORTH:          return (mask & kWebHidBtnNorth) != 0;
    case SDL_GAMEPAD_BUTTON_BACK:           return (mask & kWebHidBtnBack) != 0;
    case SDL_GAMEPAD_BUTTON_GUIDE:          return (mask & kWebHidBtnGuide) != 0;
    case SDL_GAMEPAD_BUTTON_START:          return (mask & kWebHidBtnStart) != 0;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK:     return (mask & kWebHidBtnLeftStick) != 0;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK:    return (mask & kWebHidBtnRightStick) != 0;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:  return (mask & kWebHidBtnLeftShoulder) != 0;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return (mask & kWebHidBtnRightShoulder) != 0;
    case SDL_GAMEPAD_BUTTON_DPAD_UP:        return (mask & kWebHidBtnDpadUp) != 0;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:      return (mask & kWebHidBtnDpadDown) != 0;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:      return (mask & kWebHidBtnDpadLeft) != 0;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:     return (mask & kWebHidBtnDpadRight) != 0;
    case SDL_GAMEPAD_BUTTON_TOUCHPAD:       return (mask & kWebHidBtnTouchpad) != 0;
    default:                                return false;
    }
}

static bool webhid_button_idx_is_set(uint32_t mask, int btn_idx) {
    if (btn_idx < 0 || btn_idx >= SDL_GAMEPAD_BUTTON_COUNT) return false;
    return webhid_button_is_set(mask, static_cast<SDL_GamepadButton>(btn_idx));
}

InputManager::~InputManager() {
    shutdown();
}

void InputManager::init() {
    scan_existing_gamepads();
#if defined(__ANDROID__)
    open_device_sensors();
#endif
}

void InputManager::shutdown() {
    close_device_sensors();
    close_gamepad();
    for (int i = 0; i < kMaxStandbyPads; ++i) {
        if (standby_[i]) SDL_CloseGamepad(standby_[i]);
        standby_[i]    = nullptr;
        standby_id_[i] = 0;
    }
}

void InputManager::open_device_sensors() {
    int count = 0;
    SDL_SensorID* ids = SDL_GetSensors(&count);
    if (!ids) return;

    for (int i = 0; i < count; ++i) {
        const SDL_SensorType type = SDL_GetSensorTypeForID(ids[i]);
        if (type == SDL_SENSOR_GYRO && !dev_gyro_) {
            dev_gyro_ = SDL_OpenSensor(ids[i]);
            if (dev_gyro_) {
                dev_gyro_id_  = ids[i];
                has_dev_gyro_ = true;
                SDL_Log("[input] Device gyro opened: %s", SDL_GetSensorName(dev_gyro_) ? SDL_GetSensorName(dev_gyro_) : "Gyro");
            }
        } else if (type == SDL_SENSOR_ACCEL && !dev_accel_) {
            dev_accel_ = SDL_OpenSensor(ids[i]);
            if (dev_accel_) {
                dev_accel_id_  = ids[i];
                has_dev_accel_ = true;
                SDL_Log("[input] Device accel opened: %s", SDL_GetSensorName(dev_accel_) ? SDL_GetSensorName(dev_accel_) : "Accel");
            }
        }
    }
    SDL_free(ids);

    if (!has_gyro_ && has_dev_gyro_) {
        sensor_.available = 1;
    }
}

void InputManager::close_device_sensors() {
    if (dev_gyro_) {
        SDL_CloseSensor(dev_gyro_);
        dev_gyro_     = nullptr;
        dev_gyro_id_  = 0;
        has_dev_gyro_ = false;
    }
    if (dev_accel_) {
        SDL_CloseSensor(dev_accel_);
        dev_accel_     = nullptr;
        dev_accel_id_  = 0;
        has_dev_accel_ = false;
    }
    if (!has_gyro_ && !has_webhid_gyro_) {
        sensor_.available = 0;
    }
}

void InputManager::push_web_device_motion(float gx_rad_s, float gy_rad_s, float gz_rad_s,
                                          float ax, float ay, float az, int screen_angle_deg) {
    if (!std::isfinite(gx_rad_s) || !std::isfinite(gy_rad_s) || !std::isfinite(gz_rad_s)) return;
    has_dev_gyro_ = true;
    const bool accel_valid = std::isfinite(ax) && std::isfinite(ay) && std::isfinite(az) &&
                             (ax != 0.0f || ay != 0.0f || az != 0.0f);
    if (accel_valid) {
        has_dev_accel_ = true;
    }

    // Controller gyro (SDL gamepad or WebHID) takes priority over phone/tablet gyro
    if (has_gyro_ || has_webhid_gyro_) return;

    const SensorDisplayOrientation cur = orientation_from_screen_angle(screen_angle_deg);
    const float raw_g[3] = {gx_rad_s, gy_rad_s, gz_rad_s};
    float remapped_g[3] = {0.0f, 0.0f, 0.0f};
    remap_sensor_for_display_orientation(raw_g, SensorDisplayOrientation::Portrait, cur, remapped_g);
    sensor_.available     = 1;
    sensor_.gyro_deg_s[0] = remapped_g[0] * kRadToDeg;
    sensor_.gyro_deg_s[1] = remapped_g[1] * kRadToDeg;
    sensor_.gyro_deg_s[2] = remapped_g[2] * kRadToDeg;

    if (accel_valid) {
        const float raw_a[3] = {ax, ay, az};
        float remapped_a[3] = {0.0f, 0.0f, 0.0f};
        remap_sensor_for_display_orientation(raw_a, SensorDisplayOrientation::Portrait, cur, remapped_a);
        sensor_.accel[0] = remapped_a[0];
        sensor_.accel[1] = remapped_a[1];
        sensor_.accel[2] = remapped_a[2];
    }
}

void InputManager::push_webhid_imu(float gx_rad_s, float gy_rad_s, float gz_rad_s,
                                   float ax, float ay, float az) {
    if (!std::isfinite(gx_rad_s) || !std::isfinite(gy_rad_s) || !std::isfinite(gz_rad_s)) return;
    has_webhid_gyro_ = true;
    if (std::isfinite(ax) && std::isfinite(ay) && std::isfinite(az)) {
        has_webhid_accel_ = true;
    }
    if (has_gyro_) return; // Native SDL gamepad sensor takes priority if present

    sensor_.available     = 1;
    sensor_.gyro_deg_s[0] = gx_rad_s * kRadToDeg;
    sensor_.gyro_deg_s[1] = gy_rad_s * kRadToDeg;
    sensor_.gyro_deg_s[2] = gz_rad_s * kRadToDeg;
    if (has_webhid_accel_) {
        sensor_.accel[0] = ax;
        sensor_.accel[1] = ay;
        sensor_.accel[2] = az;
    }
}

void InputManager::push_webhid_gamepad(float lx, float ly, float rx, float ry,
                                       float lt, float rt, uint32_t buttons_mask) {
    auto safe_axis = [](float v) { return std::isfinite(v) ? std::clamp(v, -1.0f, 1.0f) : 0.0f; };
    auto safe_trig = [](float v) { return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f; };
    const uint32_t newly_pressed = buttons_mask & ~prev_webhid_buttons_;
    if (newly_pressed != 0) {
        const uint64_t ts    = SDL_GetTicksNS();
        const double   t_sec = static_cast<double>(ts) * 1e-9;
        if (webhid_button_idx_is_set(newly_pressed, bindings.pad_jump)) {
            if (jump_event_ns_accum_ == 0) jump_event_ns_accum_ = ts ? ts : 1;
            history_.push(t_sec, "JMP");
        }
        crouch_tapped_[CrouchButtons::Pad]    |= webhid_button_idx_is_set(newly_pressed, bindings.pad_crouch);
        crouch_tapped_[CrouchButtons::PadAlt] |= webhid_button_idx_is_set(newly_pressed, bindings.pad_crouch_alt);
        if (webhid_button_idx_is_set(newly_pressed, bindings.pad_crouch) ||
            webhid_button_idx_is_set(newly_pressed, bindings.pad_crouch_alt)) {
            if (crouch_event_ns_accum_ == 0) crouch_event_ns_accum_ = ts ? ts : 1;
            history_.push(t_sec, "CRH");
        }
        if (webhid_button_idx_is_set(newly_pressed, bindings.pad_grapple))     history_.push(t_sec, "GRP");
        if (webhid_button_idx_is_set(newly_pressed, bindings.pad_ledge_boost)) history_.push(t_sec, "BST");
        if (webhid_button_idx_is_set(newly_pressed, bindings.pad_quick_reset)) history_.push(t_sec, "RST");
        if (webhid_button_idx_is_set(newly_pressed, bindings.pad_slowmo))      history_.push(t_sec, "SLO");
    }
    prev_webhid_buttons_ = buttons_mask;

    has_webhid_gamepad_ = true;
    webhid_gp_.lx       = safe_axis(lx);
    webhid_gp_.ly       = safe_axis(ly);
    webhid_gp_.rx       = safe_axis(rx);
    webhid_gp_.ry       = safe_axis(ry);
    webhid_gp_.lt       = safe_trig(lt);
    webhid_gp_.rt       = safe_trig(rt);
    webhid_gp_.buttons  = buttons_mask;
}

void InputManager::push_webhid_touchpad(int touchpad, int finger, int phase, float x, float y) {
    if (touchpad < 0 || finger < 0) return;
    const tpa_phase_t ph = (phase == 0) ? TPA_DOWN : (phase == 2) ? TPA_UP : TPA_MOVE;
    tpa_touch(&trackpad_, touchpad, finger, ph, std::clamp(x, 0.0f, 1.0f), std::clamp(y, 0.0f, 1.0f));
}

void InputManager::set_webhid_connected(bool connected, int num_touchpads) {
    has_webhid_gyro_  = connected;
    has_webhid_accel_ = connected;
    if (connected) {
        sensor_.available = 1;
        if (num_touchpads > 0 && trackpad_.num_pads == 0) {
            tpa_set_device(&trackpad_, num_touchpads, TPA_ASPECT_DUALSHOCK);
        }
    } else {
        has_webhid_gamepad_  = false;
        webhid_gp_           = {};
        prev_webhid_buttons_ = 0;
        if (!has_gyro_ && !has_dev_gyro_) {
            sensor_ = {};
        } else {
            sensor_.available = 1;
        }
        if (!gamepad_ || SDL_GetNumGamepadTouchpads(gamepad_) <= 0) {
            tpa_set_device(&trackpad_, 0, 0.0f);
        }
    }
}

static SensorDisplayOrientation sdl_to_sensor_orientation(
    SDL_DisplayOrientation o, SensorDisplayOrientation fallback) {
    switch (o) {
    case SDL_ORIENTATION_LANDSCAPE:        return SensorDisplayOrientation::Landscape;
    case SDL_ORIENTATION_LANDSCAPE_FLIPPED:return SensorDisplayOrientation::LandscapeFlipped;
    case SDL_ORIENTATION_PORTRAIT:         return SensorDisplayOrientation::Portrait;
    case SDL_ORIENTATION_PORTRAIT_FLIPPED: return SensorDisplayOrientation::PortraitFlipped;
    default:                               return fallback;
    }
}

void InputManager::set_display_orientation(
    SDL_DisplayOrientation natural_orientation, SDL_DisplayOrientation current_orientation) {
    natural_orientation_ = sdl_to_sensor_orientation(natural_orientation, SensorDisplayOrientation::Portrait);
#if defined(__ANDROID__)
    display_orientation_ = sdl_to_sensor_orientation(current_orientation, SensorDisplayOrientation::Landscape);
#else
    display_orientation_ = sdl_to_sensor_orientation(current_orientation, natural_orientation_);
#endif
}

void InputManager::clear_transient_state() {
    mouse_dx_accum_                = 0.0f;
    mouse_dy_accum_                = 0.0f;
    lmb_held_                      = false;
    rmb_held_                      = false;
    rmb_pressed_accum_             = false;
    mouse4_held_                   = false;
    wheel_up_ticks_accum_          = 0;
    wheel_down_ticks_accum_        = 0;
    tap_strafe_w_pulses_accum_     = 0;
    digital_move_press_accum_      = 0;
    key_jump_pressed_accum_        = false;
    wheel_jump_pressed_accum_      = false;
    key_grapple_pressed_accum_     = false;
    wheel_grapple_pressed_accum_   = false;
    mouse4_grapple_pressed_accum_  = false;
    key_boost_pressed_accum_       = false;
    key_reset_pressed_accum_       = false;
    key_slowmo_pressed_accum_      = false;
    key_bookmark_pressed_accum_    = false;
    jump_event_ns_accum_           = 0;
    crouch_event_ns_accum_         = 0;
    prev_webhid_buttons_           = 0;
    prev_jump_                     = false;
    prev_crouch_                   = false;
    crouch_buttons_.reset();
    for (bool& t : crouch_tapped_) t = false;
    prev_dash_                     = false;
    prev_fire_                     = false;
    prev_kbm_ads_                  = false;
    prev_gp_ads_                   = false;
    prev_grapple_                  = false;
    prev_boost_                    = false;
    prev_quick_reset_              = false;
    prev_slowmo_                   = false;
    prev_bookmark_                 = false;
    tpa_reset(&trackpad_);
}

void InputManager::scan_existing_gamepads() {
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    if (!ids) return;
    for (int i = 0; i < count; ++i) {
        try_open_gamepad(ids[i]);
    }
    SDL_free(ids);
}

static inline float normalize_axis(Sint16 raw) {
    // Raw un-deadzoned conversion to [-1, +1] so weighty_aim owns radial deadzones exclusively
    return raw < 0 ? (static_cast<float>(raw) / 32768.0f) : (static_cast<float>(raw) / 32767.0f);
}

// Browser pads reported with Gamepad API mapping != "standard" (common in Firefox/Waterfox) otherwise get
// SDL's generic default mapping (sticks on a0..a3), which misreads raw HID / joydev axis orders. Gecko's
// Linux evdev hid-steam pads are "standard" but carry their triggers on the hat axes (web_pad_layout.c).

#if defined(__EMSCRIPTEN__)
EM_JS_DEPS(sb_input_diag, "$stringToUTF8,$lengthBytesUTF8");

EM_JS(int, sb_web_is_gecko, (), {
    return navigator.userAgent.indexOf('Firefox/') >= 0 ? 1 : 0; // also Waterfox / LibreWolf
});

// One line per browser pad: exactly what navigator.getGamepads() reports (for Controller diagnostics).
EM_JS(int, sb_web_gamepad_report, (char* out, int out_len), {
    let text = '';
    try {
        const pads = navigator.getGamepads ? navigator.getGamepads() : [];
        for (let i = 0; i < pads.length; i++) {
            const p = pads[i];
            if (!p) continue;
            const ax = Array.prototype.map.call(p.axes, function(v, k) { return 'a' + k + '=' + v.toFixed(2); }).join(' ');
            const pressed = [];
            for (let b = 0; b < p.buttons.length; b++) {
                const bt = p.buttons[b];
                if (bt.pressed || bt.value > 0.05) pressed.push('b' + b + (bt.value > 0 && bt.value < 1 ? '=' + bt.value.toFixed(2) : ''));
            }
            text += 'Browser pad ' + i + ': id="' + p.id + '" mapping="' + p.mapping + '" axes=' + p.axes.length +
                    ' buttons=' + p.buttons.length + (p.connected ? '' : ' (disconnected)') + '\n' +
                    '  raw axes: ' + (ax || '-') + '\n  pressed: ' + (pressed.join(' ') || '-') + '\n';
        }
    } catch (e) { text += 'Gamepad API error: ' + e + '\n'; }
    if (!text) text = 'Browser reports no gamepads (press a button on the controller).\n';
    stringToUTF8(text, out, out_len);
    return lengthBytesUTF8(text);
});
#endif

SDL_Gamepad* InputManager::open_gamepad_with_layout_fallback(SDL_JoystickID id) {
    const char* note = "native";
#if defined(__EMSCRIPTEN__)
    note = "default";
    const SDL_GUID guid = SDL_GetJoystickGUIDForID(id);
    if (SDL_Joystick* js = SDL_OpenJoystick(id)) {
        const wpl_pad_t pad = {guid.data[15], SDL_GetJoystickVendor(js), SDL_GetJoystickProduct(js),
                               SDL_GetNumJoystickAxes(js), SDL_GetNumJoystickButtons(js),
                               sb_web_is_gecko() ? WPL_BROWSER_GECKO : WPL_BROWSER_OTHER};
        char mapping[512];
        const wpl_layout_t layout = wpl_build_mapping(&pad, SDL_GetJoystickName(js), mapping, sizeof(mapping));
        if (layout != WPL_LAYOUT_DEFAULT) SDL_SetGamepadMapping(id, mapping);
        note = wpl_layout_name(layout);
        SDL_Log("[input] Browser pad %04x:%04x (%s, %d axes, %d buttons) -> %s layout", pad.vendor, pad.product,
                (guid.data[15] & WPL_GUID_STANDARD_BIT) ? "standard" : "non-standard", pad.num_axes,
                pad.num_buttons, note);
        SDL_Gamepad* gp = SDL_OpenGamepad(id);
        SDL_CloseJoystick(js);
        if (!gp) return nullptr;
        for (int i = 0; i < kMaxLayoutNotes; ++i) {
            if (layout_note_id_[i] == id || i == kMaxLayoutNotes - 1 || !layout_note_id_[i]) {
                layout_note_id_[i] = id;
                layout_note_[i]    = note;
                break;
            }
        }
        return gp;
    }
#endif
    (void)note;
    return SDL_OpenGamepad(id);
}

std::string InputManager::controller_report() const {
    std::string r;
    char line[640];
#if defined(__EMSCRIPTEN__)
    {
        std::string web(4096, '\0');
        const int n = sb_web_gamepad_report(web.data(), static_cast<int>(web.size()));
        web.resize(std::min<size_t>(static_cast<size_t>(std::max(n, 0)), web.size() - 1));
        r += web;
    }
#endif
    if (has_webhid_gamepad_) r += "WebHID pad active (overrides the Gamepad API)\n";
    int count = 0;
    SDL_JoystickID* ids = SDL_GetJoysticks(&count);
    if (count == 0) r += "SDL: no joysticks\n";
    for (int i = 0; i < count && ids; ++i) {
        const SDL_JoystickID id = ids[i];
        char guid_str[40] = {0};
        SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), guid_str, sizeof(guid_str));
        const char* layout = nullptr;
        for (int k = 0; k < kMaxLayoutNotes; ++k) {
            if (layout_note_id_[k] == id) layout = layout_note_[k];
        }
        const char* role = (gamepad_ && id == gamepad_id_) ? "ACTIVE" : (standby_slot(id) >= 0 ? "standby" : "not opened");
        const char* name = SDL_GetJoystickNameForID(id);
        std::snprintf(line, sizeof(line), "SDL pad %u [%s]: %s  %04x:%04x  guid %s  layout: %s\n",
                      static_cast<unsigned>(id), role, name ? name : "?", SDL_GetJoystickVendorForID(id),
                      SDL_GetJoystickProductForID(id), guid_str, layout ? layout : "-");
        r += line;
        if (char* m = SDL_GetGamepadMappingForID(id)) {
            r += "  mapping: ";
            r += m;
            r += "\n";
            SDL_free(m);
        }
        if (SDL_Joystick* js = SDL_GetJoystickFromID(id)) {
            std::string vals = "  SDL raw:";
            const int na = SDL_GetNumJoystickAxes(js);
            for (int a = 0; a < na; ++a) {
                std::snprintf(line, sizeof(line), " a%d=%.2f", a, SDL_GetJoystickAxis(js, a) / 32767.0f);
                vals += line;
            }
            const int nh = SDL_GetNumJoystickHats(js);
            for (int h = 0; h < nh; ++h) {
                std::snprintf(line, sizeof(line), " h%d=%d", h, SDL_GetJoystickHat(js, h));
                vals += line;
            }
            vals += " | down:";
            const int nb = SDL_GetNumJoystickButtons(js);
            for (int b = 0; b < nb; ++b) {
                if (SDL_GetJoystickButton(js, b)) {
                    std::snprintf(line, sizeof(line), " b%d", b);
                    vals += line;
                }
            }
            r += vals + "\n";
        }
        if (SDL_Gamepad* gp = SDL_GetGamepadFromID(id)) {
            std::snprintf(line, sizeof(line), "  mapped: LX %.2f LY %.2f  RX %.2f RY %.2f  LT %.2f RT %.2f\n",
                          normalize_axis(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFTX)),
                          normalize_axis(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFTY)),
                          normalize_axis(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_RIGHTX)),
                          normalize_axis(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_RIGHTY)),
                          normalize_axis(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)),
                          normalize_axis(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)));
            r += line;
        }
    }
    SDL_free(ids);
    std::snprintf(line, sizeof(line), "Swap sticks: %s\n", swap_sticks ? "ON" : "off");
    r += line;
    return r;
}

int InputManager::standby_slot(SDL_JoystickID id) const {
    for (int i = 0; i < kMaxStandbyPads; ++i) {
        if (standby_[i] && standby_id_[i] == id) return i;
    }
    return -1;
}

void InputManager::try_open_gamepad(SDL_JoystickID id) {
    if (gamepads_disabled || id == 0) return;
    if ((gamepad_ && id == gamepad_id_) || standby_slot(id) >= 0) return;
    SDL_Gamepad* gp = open_gamepad_with_layout_fallback(id);
    if (!gp) return;
    if (!gamepad_) {
        activate_gamepad(gp, id);
        return;
    }
    for (int i = 0; i < kMaxStandbyPads; ++i) {
        if (!standby_[i]) {
            standby_[i]    = gp;
            standby_id_[i] = id;
            SDL_Log("[input] Extra gamepad on standby: %s (press a button on it to switch)", SDL_GetGamepadName(gp));
            return;
        }
    }
    SDL_CloseGamepad(gp);
}

void InputManager::promote_standby(int slot) {
    if (slot < 0 || slot >= kMaxStandbyPads || !standby_[slot]) return;
    SDL_Gamepad*         next    = standby_[slot];
    const SDL_JoystickID next_id = standby_id_[slot];
    standby_[slot]    = gamepad_;
    standby_id_[slot] = gamepad_ ? gamepad_id_ : 0;
    release_active_gamepad(false);
    activate_gamepad(next, next_id);
}

void InputManager::activate_gamepad(SDL_Gamepad* gp, SDL_JoystickID id) {
    gamepad_    = gp;
    gamepad_id_ = id;
    const char* name = SDL_GetGamepadName(gp);
    gamepad_name_ = name ? name : "Gamepad";

    has_gyro_  = SDL_GamepadHasSensor(gp, SDL_SENSOR_GYRO);
    has_accel_ = SDL_GamepadHasSensor(gp, SDL_SENSOR_ACCEL);
    if (has_gyro_)  SDL_SetGamepadSensorEnabled(gp, SDL_SENSOR_GYRO, true);
    if (has_accel_) SDL_SetGamepadSensorEnabled(gp, SDL_SENSOR_ACCEL, true);

    if (has_gyro_) {
        sensor_ = {};
        sensor_.available = 1;
    } else if (!has_webhid_gyro_ && !has_dev_gyro_) {
        sensor_ = {};
    }
    last_raw_right_stick_[0] = 0.0f;
    last_raw_right_stick_[1] = 0.0f;

    // Touchpads: one wide pad on PlayStation pads, two square pads on Steam Deck (0 = left, 1 = right).
    // Pads Steam Input maps to the mouse are not reported here (the mouse path handles them).
    // Preserve WebHID touchpad device if the browser Gamepad API reports 0 touchpads.
    const int pads = std::max(0, SDL_GetNumGamepadTouchpads(gp));
    if (pads > 0 || !has_webhid_gyro_) {
        tpa_set_device(&trackpad_, pads, pads == 1 ? TPA_ASPECT_DUALSHOCK : TPA_ASPECT_SQUARE);
    }
    SDL_Log("[input] Gamepad connected: %s (gyro=%s, accel=%s, touchpads=%d)",
            gamepad_name_.c_str(), has_gyro_ ? "yes" : "no", has_accel_ ? "yes" : "no", pads);
}

void InputManager::release_active_gamepad(bool close_handle) {
    if (gamepad_) {
        SDL_Log("[input] Gamepad %s: %s", close_handle ? "disconnected" : "on standby", gamepad_name_.c_str());
        if (close_handle) SDL_CloseGamepad(gamepad_);
        gamepad_    = nullptr;
        gamepad_id_ = 0;
        gamepad_name_.clear();
        has_gyro_   = false;
        has_accel_  = false;
        sensor_     = {};
        sensor_.available = (has_webhid_gyro_ || has_dev_gyro_) ? 1 : 0;
        if (!has_webhid_gyro_) {
            tpa_set_device(&trackpad_, 0, 0.0f);
        }
        last_raw_right_stick_[0] = 0.0f;
        last_raw_right_stick_[1] = 0.0f;
    }
}

void InputManager::begin_frame() {
    // Accumulators persist until consumed by simulation step
}

bool InputManager::is_start_held() const {
    if (has_webhid_gamepad_) return (webhid_gp_.buttons & kWebHidBtnStart) != 0;
    if (!gamepad_) return false;
    return SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_START);
}

bool InputManager::is_button_held(SDL_GamepadButton b) const {
    if (has_webhid_gamepad_) return webhid_button_is_set(webhid_gp_.buttons, b);
    if (!gamepad_) return false;
    return SDL_GetGamepadButton(gamepad_, b);
}

bool InputManager::is_back_held() const {
    if (has_webhid_gamepad_) return (webhid_gp_.buttons & kWebHidBtnBack) != 0;
    if (!gamepad_) return false;
    return SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_BACK);
}

void InputManager::process_event(const SDL_Event& e, bool mouse_captured, bool menu_open) {
    const bool active_kbm = mouse_captured && !menu_open;
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        try_open_gamepad(e.gdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        if (gamepad_ && e.gdevice.which == gamepad_id_) {
            close_gamepad();
            for (int i = 0; i < kMaxStandbyPads && !gamepad_; ++i) {
                if (standby_[i]) promote_standby(i); // standby slot ends up empty (active was null)
            }
            scan_existing_gamepads();
        } else if (const int slot = standby_slot(e.gdevice.which); slot >= 0) {
            SDL_CloseGamepad(standby_[slot]);
            standby_[slot]    = nullptr;
            standby_id_[slot] = 0;
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (gamepad_ && e.gbutton.which != gamepad_id_) promote_standby(standby_slot(e.gbutton.which));
        if (!menu_open && gamepad_ && e.gbutton.which == gamepad_id_) {
            const int      btn   = static_cast<int>(e.gbutton.button);
            const uint64_t ts    = e.gbutton.timestamp ? e.gbutton.timestamp : SDL_GetTicksNS();
            const double   t_sec = static_cast<double>(ts) * 1e-9;
            if (btn == bindings.pad_jump) {
                if (jump_event_ns_accum_ == 0) jump_event_ns_accum_ = ts ? ts : 1;
                history_.push(t_sec, "JMP");
            } else if (btn == bindings.pad_crouch || btn == bindings.pad_crouch_alt) {
                crouch_tapped_[btn == bindings.pad_crouch ? CrouchButtons::Pad : CrouchButtons::PadAlt] = true;
                if (crouch_event_ns_accum_ == 0) crouch_event_ns_accum_ = ts ? ts : 1;
                history_.push(t_sec, "CRH");
            } else if (btn == bindings.pad_grapple) {
                history_.push(t_sec, "GRP");
            } else if (btn == bindings.pad_ledge_boost) {
                history_.push(t_sec, "BST");
            } else if (btn == bindings.pad_quick_reset) {
                history_.push(t_sec, "RST");
            } else if (btn == bindings.pad_slowmo) {
                history_.push(t_sec, "SLO");
            }
        }
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        // Only deliberate stick deflection switches pads (triggers may rest at an extreme on raw layouts)
        if (gamepad_ && e.gaxis.which != gamepad_id_ && e.gaxis.axis <= SDL_GAMEPAD_AXIS_RIGHTY &&
            (e.gaxis.value > 24000 || e.gaxis.value < -24000)) {
            promote_standby(standby_slot(e.gaxis.which));
        }
        break;
    case SDL_EVENT_KEY_DOWN:
        if (active_kbm && !e.key.repeat) {
            const int      sc    = static_cast<int>(e.key.scancode);
            const uint64_t ts    = e.key.timestamp ? e.key.timestamp : SDL_GetTicksNS();
            const double   t_sec = static_cast<double>(ts) * 1e-9;
            const bool     esdf  = bindings.is_esdf();
            auto sc_matches = [&](int bound_sc) -> bool {
                if (sc == bound_sc) return true;
                // In ESDF layout, Z acts as Left Ctrl for any gameplay binding set to Left Ctrl.
                if (esdf && bound_sc == SDL_SCANCODE_LCTRL && sc == SDL_SCANCODE_Z) return true;
                return false;
            };

            if (sc_matches(bindings.move_forward) || sc == SDL_SCANCODE_UP) {
                digital_move_press_accum_ = std::min(16, digital_move_press_accum_ + 1);
                history_.push(t_sec, esdf ? "E" : "W");
            } else if (sc_matches(bindings.move_back) || sc == SDL_SCANCODE_DOWN) {
                digital_move_press_accum_ = std::min(16, digital_move_press_accum_ + 1);
                history_.push(t_sec, esdf ? "D" : "S");
            } else if (sc_matches(bindings.move_left) || sc == SDL_SCANCODE_LEFT) {
                digital_move_press_accum_ = std::min(16, digital_move_press_accum_ + 1);
                history_.push(t_sec, esdf ? "S" : "A");
            } else if (sc_matches(bindings.move_right) || sc == SDL_SCANCODE_RIGHT) {
                digital_move_press_accum_ = std::min(16, digital_move_press_accum_ + 1);
                history_.push(t_sec, esdf ? "F" : "D");
            }

            if (sc_matches(bindings.jump)) {
                key_jump_pressed_accum_ = true;
                if (jump_event_ns_accum_ == 0) jump_event_ns_accum_ = ts ? ts : 1;
                history_.push(t_sec, "JMP");
            }
            if (sc_matches(bindings.crouch) || sc_matches(bindings.crouch_alt) ||
                (esdf && sc == SDL_SCANCODE_LCTRL)) {
                crouch_tapped_[sc_matches(bindings.crouch) || !sc_matches(bindings.crouch_alt) ? CrouchButtons::Key : CrouchButtons::KeyAlt] = true;
                if (crouch_event_ns_accum_ == 0) crouch_event_ns_accum_ = ts ? ts : 1;
                history_.push(t_sec, "CRH");
            }
            if (sc_matches(bindings.grapple) || sc_matches(bindings.grapple_alt)) {
                key_grapple_pressed_accum_ = true;
                history_.push(t_sec, "GRP");
            }
            if (sc_matches(bindings.ledge_boost)) {
                key_boost_pressed_accum_ = true;
                history_.push(t_sec, "BST");
            }
            if (sc_matches(bindings.quick_reset)) {
                key_reset_pressed_accum_ = true;
                history_.push(t_sec, "RST");
            }
            if (sc_matches(bindings.slowmo_toggle)) {
                key_slowmo_pressed_accum_ = true;
                history_.push(t_sec, "SLO");
            }
            if (sc_matches(bindings.bookmark_save)) {
                key_bookmark_pressed_accum_ = true;
                history_.push(t_sec, "BMK");
            }
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (active_kbm && e.motion.which != SDL_TOUCH_MOUSEID) {
            mouse_dx_accum_ += e.motion.xrel * mouse_motion_scale_;
            mouse_dy_accum_ += e.motion.yrel * mouse_motion_scale_;
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (active_kbm && e.wheel.which != SDL_TOUCH_MOUSEID) {
            const float    wy    = (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) ? -e.wheel.y : e.wheel.y;
            const uint64_t ts    = e.wheel.timestamp ? e.wheel.timestamp : SDL_GetTicksNS();
            const double   t_sec = static_cast<double>(ts) * 1e-9;

            auto apply_wheel_action = [&](WheelAction action, int ticks) {
                switch (action) {
                case WheelAction::ForwardTapStrafe:
                    tap_strafe_w_pulses_accum_ = std::min(16, tap_strafe_w_pulses_accum_ + ticks);
                    digital_move_press_accum_  = std::min(16, digital_move_press_accum_ + ticks);
                    break;
                case WheelAction::Jump:
                    wheel_jump_pressed_accum_ = true;
                    if (jump_event_ns_accum_ == 0) jump_event_ns_accum_ = ts ? ts : 1;
                    break;
                case WheelAction::Grapple:
                    wheel_grapple_pressed_accum_ = true;
                    break;
                case WheelAction::None:
                default:
                    break;
                }
            };

            if (wy > 0.0f) {
                const int ticks = std::clamp(static_cast<int>(std::lround(wy)), 1, 8);
                wheel_up_ticks_accum_ = std::min(16, wheel_up_ticks_accum_ + ticks);
                history_.push(t_sec, "MWU");
                apply_wheel_action(bindings.wheel_up, ticks);
            } else if (wy < 0.0f) {
                const int ticks = std::clamp(static_cast<int>(std::lround(-wy)), 1, 8);
                wheel_down_ticks_accum_ = std::min(16, wheel_down_ticks_accum_ + ticks);
                history_.push(t_sec, "MWD");
                apply_wheel_action(bindings.wheel_down, ticks);
            }
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (active_kbm && e.button.which != SDL_TOUCH_MOUSEID) {
            if (e.button.button == SDL_BUTTON_LEFT)  lmb_held_ = true;
            if (e.button.button == SDL_BUTTON_RIGHT) {
                if (!rmb_held_) rmb_pressed_accum_ = true;
                rmb_held_ = true;
            }
            if (e.button.button == SDL_BUTTON_X1) {
                if (!mouse4_held_ && bindings.mouse4_grapple) {
                    mouse4_grapple_pressed_accum_ = true;
                    const uint64_t ts = e.button.timestamp ? e.button.timestamp : SDL_GetTicksNS();
                    history_.push(static_cast<double>(ts) * 1e-9, "GRP");
                }
                mouse4_held_ = true;
            }
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.which != SDL_TOUCH_MOUSEID) {
            if (e.button.button == SDL_BUTTON_LEFT)  lmb_held_    = false;
            if (e.button.button == SDL_BUTTON_RIGHT) rmb_held_    = false;
            if (e.button.button == SDL_BUTTON_X1)    mouse4_held_ = false;
        }
        break;
    case SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION:
    case SDL_EVENT_GAMEPAD_TOUCHPAD_UP:
        if (gamepad_ && e.gtouchpad.which == gamepad_id_) {
            const tpa_phase_t phase = e.type == SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN ? TPA_DOWN
                                    : e.type == SDL_EVENT_GAMEPAD_TOUCHPAD_UP   ? TPA_UP
                                                                                : TPA_MOVE;
            tpa_touch(&trackpad_, e.gtouchpad.touchpad, e.gtouchpad.finger, phase, e.gtouchpad.x, e.gtouchpad.y);
        }
        break;
    case SDL_EVENT_SENSOR_UPDATE:
        if (!has_gyro_) {
            if (dev_gyro_ && e.sensor.which == dev_gyro_id_) {
                float remapped[3] = {0.0f, 0.0f, 0.0f};
                remap_sensor_for_display_orientation(e.sensor.data, natural_orientation_, display_orientation_, remapped);
                sensor_.available     = 1;
                sensor_.gyro_deg_s[0] = remapped[0] * kRadToDeg;
                sensor_.gyro_deg_s[1] = remapped[1] * kRadToDeg;
                sensor_.gyro_deg_s[2] = remapped[2] * kRadToDeg;
            } else if (dev_accel_ && e.sensor.which == dev_accel_id_) {
                float remapped[3] = {0.0f, 0.0f, 0.0f};
                remap_sensor_for_display_orientation(e.sensor.data, natural_orientation_, display_orientation_, remapped);
                sensor_.accel[0] = remapped[0];
                sensor_.accel[1] = remapped[1];
                sensor_.accel[2] = remapped[2];
            }
        }
        break;
    case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
        if (gamepad_ && e.gsensor.which == gamepad_id_) {
            if (e.gsensor.sensor == SDL_SENSOR_GYRO) {
                // SDL reports rad/s; weighty_aim expects deg/s
                sensor_.available     = 1;
                sensor_.gyro_deg_s[0] = e.gsensor.data[0] * kRadToDeg;
                sensor_.gyro_deg_s[1] = e.gsensor.data[1] * kRadToDeg;
                sensor_.gyro_deg_s[2] = e.gsensor.data[2] * kRadToDeg;
            } else if (e.gsensor.sensor == SDL_SENSOR_ACCEL) {
                sensor_.accel[0] = e.gsensor.data[0];
                sensor_.accel[1] = e.gsensor.data[1];
                sensor_.accel[2] = e.gsensor.data[2];
            }
        }
        break;
    default:
        break;
    }
}

InputFrame InputManager::sample(bool allow_kbm, bool allow_gamepad) {
    InputFrame out{};
    int num_keys = 0;
    const bool* keys = SDL_GetKeyboardState(&num_keys);

    const bool esdf = bindings.is_esdf();
    if (reserved_key_ > 0) withheld_key_ = reserved_key_;
    else if (!keys || withheld_key_ >= num_keys || !keys[withheld_key_]) withheld_key_ = 0; // until it is let go
    auto key_down = [&](int scancode) -> bool {
        if (!allow_kbm || !keys) return false;
        if (withheld_key_ > 0 && scancode == withheld_key_) return false;
        if (scancode > 0 && scancode < num_keys && keys[scancode]) return true;
        // In ESDF layout, Z acts as Left Ctrl for any gameplay binding set to Left Ctrl.
        if (esdf && scancode == SDL_SCANCODE_LCTRL && SDL_SCANCODE_Z < num_keys && keys[SDL_SCANCODE_Z]) {
            return true;
        }
        return false;
    };

    float digital_fwd = 0.0f;
    float digital_rgt = 0.0f;
    if (allow_kbm && keys) {
        // Arrow keys too: Steam Input's Desktop layout (used when the browser has no Gamepad layout) sends them
        if (key_down(bindings.move_forward) || key_down(SDL_SCANCODE_UP))    digital_fwd += 1.0f;
        if (key_down(bindings.move_back)    || key_down(SDL_SCANCODE_DOWN))  digital_fwd -= 1.0f;
        if (key_down(bindings.move_right)   || key_down(SDL_SCANCODE_RIGHT)) digital_rgt += 1.0f;
        if (key_down(bindings.move_left)    || key_down(SDL_SCANCODE_LEFT))  digital_rgt -= 1.0f;
        digital_fwd = std::clamp(digital_fwd, -1.0f, 1.0f);
        digital_rgt = std::clamp(digital_rgt, -1.0f, 1.0f);
    }
    float move_fwd = digital_fwd;
    float move_rgt = digital_rgt;

    bool jump_now        = key_down(bindings.jump);
    bool sprint_now      = key_down(bindings.sprint);
    bool dash_now        = key_down(bindings.sprint);
    bool grapple_now     = key_down(bindings.grapple) || key_down(bindings.grapple_alt) ||
                           (allow_kbm && bindings.mouse4_grapple && mouse4_held_);
    bool boost_now       = key_down(bindings.ledge_boost);
    bool quick_reset_now = key_down(bindings.quick_reset);
    bool slowmo_now      = key_down(bindings.slowmo_toggle);
    bool bookmark_now    = key_down(bindings.bookmark_save);
    bool fire_now        = allow_kbm && lmb_held_;

    const bool raw_kbm_ads     = rmb_held_;
    const bool kbm_ads_now     = allow_kbm && raw_kbm_ads;
    const bool kbm_ads_pressed = allow_kbm && (rmb_pressed_accum_ || (raw_kbm_ads && !prev_kbm_ads_));
    rmb_pressed_accum_ = false;

    bool raw_gp_ads          = false;
    bool gp_ads_now          = false;
    bool gp_ads_pressed      = false;
    bool analog_stick_moving = false;

    auto sdl_pad_down = [&](int btn_idx) -> bool {
        if (!gamepad_ || btn_idx < 0 || btn_idx >= SDL_GAMEPAD_BUTTON_COUNT) return false;
        return SDL_GetGamepadButton(gamepad_, static_cast<SDL_GamepadButton>(btn_idx));
    };

    if (has_webhid_gamepad_) {
        // Authoritative WebHID gamepad state (avoids Chrome Web Gamepad API lockup in BT report 0x31/0x11
        // and prevents double-applying sticks/buttons if SDL_Gamepad also reports simultaneously).
        const float raw_rx = swap_sticks ? webhid_gp_.lx : webhid_gp_.rx;
        const float raw_ry = swap_sticks ? webhid_gp_.ly : webhid_gp_.ry;
        last_raw_right_stick_[0] = raw_rx;
        last_raw_right_stick_[1] = raw_ry;

        out.gp_start = (webhid_gp_.buttons & kWebHidBtnStart) != 0;

        const float raw_lt = webhid_gp_.lt;
        raw_gp_ads         = (raw_lt > 0.35f);
        gp_ads_now         = allow_gamepad && raw_gp_ads;
        gp_ads_pressed     = allow_gamepad && raw_gp_ads && !prev_gp_ads_;

        if (allow_gamepad) {
            out.left_stick_x  = swap_sticks ? webhid_gp_.rx : webhid_gp_.lx;
            out.left_stick_y  = swap_sticks ? webhid_gp_.ry : webhid_gp_.ly;
            out.look_stick_x  = raw_rx;
            out.look_stick_y  = raw_ry;
            out.left_trigger  = raw_lt;
            out.right_trigger = webhid_gp_.rt;

            out.gp_south = (webhid_gp_.buttons & kWebHidBtnSouth) != 0;
            out.gp_east  = (webhid_gp_.buttons & kWebHidBtnEast) != 0;
            out.gp_west  = (webhid_gp_.buttons & kWebHidBtnWest) != 0;
            out.gp_north = (webhid_gp_.buttons & kWebHidBtnNorth) != 0;
            out.gp_lb    = (webhid_gp_.buttons & kWebHidBtnLeftShoulder) != 0;
            out.gp_rb    = (webhid_gp_.buttons & kWebHidBtnRightShoulder) != 0;

            const float ls_mag = std::hypot(out.left_stick_x, out.left_stick_y);
            if (ls_mag > 0.12f) {
                move_rgt            = std::clamp(move_rgt + out.left_stick_x, -1.0f, 1.0f);
                move_fwd            = std::clamp(move_fwd + out.left_stick_y, -1.0f, 1.0f);
                analog_stick_moving = true;
            }

            jump_now        = jump_now        || webhid_button_idx_is_set(webhid_gp_.buttons, bindings.pad_jump);
            sprint_now      = sprint_now      || webhid_button_idx_is_set(webhid_gp_.buttons, bindings.pad_sprint);
            dash_now        = dash_now        || webhid_button_idx_is_set(webhid_gp_.buttons, bindings.pad_sprint);
            grapple_now     = grapple_now     || webhid_button_idx_is_set(webhid_gp_.buttons, bindings.pad_grapple);
            boost_now       = boost_now       || webhid_button_idx_is_set(webhid_gp_.buttons, bindings.pad_ledge_boost);
            quick_reset_now = quick_reset_now || webhid_button_idx_is_set(webhid_gp_.buttons, bindings.pad_quick_reset);
            slowmo_now      = slowmo_now      || webhid_button_idx_is_set(webhid_gp_.buttons, bindings.pad_slowmo);
            fire_now        = fire_now        || (out.right_trigger > 0.45f);
        }
    } else if (gamepad_) {
        // Always refresh motion sensors & raw right stick for live UI diagnostics / gyro calibration
        if (has_gyro_) {
            float g[3] = {0, 0, 0};
            if (SDL_GetGamepadSensorData(gamepad_, SDL_SENSOR_GYRO, g, 3)) {
                sensor_.available     = 1;
                sensor_.gyro_deg_s[0] = g[0] * kRadToDeg;
                sensor_.gyro_deg_s[1] = g[1] * kRadToDeg;
                sensor_.gyro_deg_s[2] = g[2] * kRadToDeg;
            }
        }
        if (has_accel_) {
            float a[3] = {0, 0, 0};
            if (SDL_GetGamepadSensorData(gamepad_, SDL_SENSOR_ACCEL, a, 3)) {
                sensor_.accel[0] = a[0];
                sensor_.accel[1] = a[1];
                sensor_.accel[2] = a[2];
            }
        }

        // SDL Y axes are +down; flip to +up so stick_y = +1 pitches up / moves forward
        const SDL_GamepadAxis look_x = swap_sticks ? SDL_GAMEPAD_AXIS_LEFTX : SDL_GAMEPAD_AXIS_RIGHTX;
        const SDL_GamepadAxis look_y = swap_sticks ? SDL_GAMEPAD_AXIS_LEFTY : SDL_GAMEPAD_AXIS_RIGHTY;
        const SDL_GamepadAxis move_x = swap_sticks ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX;
        const SDL_GamepadAxis move_y = swap_sticks ? SDL_GAMEPAD_AXIS_RIGHTY : SDL_GAMEPAD_AXIS_LEFTY;
        const float raw_rx =  normalize_axis(SDL_GetGamepadAxis(gamepad_, look_x));
        const float raw_ry = -normalize_axis(SDL_GetGamepadAxis(gamepad_, look_y));
        last_raw_right_stick_[0] = raw_rx;
        last_raw_right_stick_[1] = raw_ry;

        out.gp_start = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_START);

        const float raw_lt = std::clamp(normalize_axis(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)), 0.0f, 1.0f);
        raw_gp_ads         = (raw_lt > 0.35f);
        gp_ads_now         = allow_gamepad && raw_gp_ads;
        gp_ads_pressed     = allow_gamepad && raw_gp_ads && !prev_gp_ads_;

        if (allow_gamepad) {
            out.left_stick_x  =  normalize_axis(SDL_GetGamepadAxis(gamepad_, move_x));
            out.left_stick_y  = -normalize_axis(SDL_GetGamepadAxis(gamepad_, move_y));
            out.look_stick_x  = raw_rx;
            out.look_stick_y  = raw_ry;
            out.left_trigger  = raw_lt;
            out.right_trigger = std::clamp(normalize_axis(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)), 0.0f, 1.0f);

            out.gp_south = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_SOUTH);
            out.gp_east  = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_EAST);
            out.gp_west  = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_WEST);
            out.gp_north = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_NORTH);
            out.gp_lb    = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
            out.gp_rb    = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);

            // Apply tiny movement stick deadzone only for locomotion (never for look stick!)
            const float ls_mag = std::hypot(out.left_stick_x, out.left_stick_y);
            if (ls_mag > 0.12f) {
                move_rgt            = std::clamp(move_rgt + out.left_stick_x, -1.0f, 1.0f);
                move_fwd            = std::clamp(move_fwd + out.left_stick_y, -1.0f, 1.0f);
                analog_stick_moving = true;
            }

            jump_now        = jump_now        || sdl_pad_down(bindings.pad_jump);
            sprint_now      = sprint_now      || sdl_pad_down(bindings.pad_sprint);
            // Dash on L3 only: L1 toggles free-aim Force Original Aim (SandboxApp)
            dash_now        = dash_now        || sdl_pad_down(bindings.pad_sprint);
            grapple_now     = grapple_now     || sdl_pad_down(bindings.pad_grapple);
            boost_now       = boost_now       || sdl_pad_down(bindings.pad_ledge_boost);
            quick_reset_now = quick_reset_now || sdl_pad_down(bindings.pad_quick_reset);
            slowmo_now      = slowmo_now      || sdl_pad_down(bindings.pad_slowmo);
            fire_now        = fire_now        || (out.right_trigger > 0.45f);
        }
    }

    // Fall back to standalone device gyro/accel (e.g. Android phone) when no controller gyro is present
    if (!has_gyro_ && !has_webhid_gyro_ && (dev_gyro_ || dev_accel_)) {
        if (dev_gyro_) {
            float g_raw[3] = {0.0f, 0.0f, 0.0f};
            if (SDL_GetSensorData(dev_gyro_, g_raw, 3)) {
                float remapped[3] = {0.0f, 0.0f, 0.0f};
                remap_sensor_for_display_orientation(g_raw, natural_orientation_, display_orientation_, remapped);
                sensor_.available     = 1;
                sensor_.gyro_deg_s[0] = remapped[0] * kRadToDeg;
                sensor_.gyro_deg_s[1] = remapped[1] * kRadToDeg;
                sensor_.gyro_deg_s[2] = remapped[2] * kRadToDeg;
            }
        }
        if (dev_accel_) {
            float a_raw[3] = {0.0f, 0.0f, 0.0f};
            if (SDL_GetSensorData(dev_accel_, a_raw, 3)) {
                float remapped[3] = {0.0f, 0.0f, 0.0f};
                remap_sensor_for_display_orientation(a_raw, natural_orientation_, display_orientation_, remapped);
                sensor_.accel[0] = remapped[0];
                sensor_.accel[1] = remapped[1];
                sensor_.accel[2] = remapped[2];
            }
        }
    }

    // WASD: Left Ctrl and C crouch. ESDF: Z (acts as Ctrl), C, and Left Ctrl all crouch so Ctrl+W is avoided.
    CrouchButtons::In crouch_in;
    auto raw_key = [&](int sc) { return keys && sc > 0 && sc < num_keys && keys[sc]; };
    crouch_in.down[CrouchButtons::Key]    = raw_key(bindings.crouch) || (esdf && (raw_key(SDL_SCANCODE_LCTRL) || (bindings.crouch == SDL_SCANCODE_LCTRL && raw_key(SDL_SCANCODE_Z))));
    crouch_in.down[CrouchButtons::KeyAlt] = raw_key(bindings.crouch_alt) || (esdf && bindings.crouch_alt == SDL_SCANCODE_LCTRL && raw_key(SDL_SCANCODE_Z));
    auto raw_pad = [&](int b) { return has_webhid_gamepad_ ? webhid_button_idx_is_set(webhid_gp_.buttons, b) : sdl_pad_down(b); };
    crouch_in.down[CrouchButtons::Pad]    = raw_pad(bindings.pad_crouch);
    crouch_in.down[CrouchButtons::PadAlt] = raw_pad(bindings.pad_crouch_alt);
    const bool toggles[CrouchButtons::Count] = {bindings.crouch_toggle, bindings.crouch_alt_toggle, bindings.pad_crouch_toggle, bindings.pad_crouch_alt_toggle};
    for (int i = 0; i < CrouchButtons::Count; ++i) {
        crouch_in.tapped[i]  = crouch_tapped_[i];
        crouch_in.toggle[i]  = toggles[i];
        crouch_in.allowed[i] = i < CrouchButtons::Pad ? allow_kbm : allow_gamepad;
        crouch_tapped_[i]    = false;
    }
    crouch_in.latching = crouch_latching_;
    crouch_in.tap_only = crouch_tap_only_;
    const int64_t crouch_pad = has_webhid_gamepad_ ? -1 : gamepad_ ? static_cast<int64_t>(gamepad_id_) : 0;
    if (crouch_pad != crouch_pad_) { // Another controller, or none any more: stand up, and wait for a new press
        if (crouch_buttons_.owner >= CrouchButtons::Pad) crouch_buttons_.release();
        if (crouch_pad_ != 0) crouch_buttons_.was_down[CrouchButtons::Pad] = crouch_buttons_.was_down[CrouchButtons::PadAlt] = true;
        crouch_pad_ = crouch_pad;
    }
    const CrouchButtons::Out crouch = crouch_buttons_.step(crouch_in);
    const bool crouch_now = crouch.held;
    const bool key_crouch = allow_kbm && (crouch_in.down[CrouchButtons::Key] || crouch_in.down[CrouchButtons::KeyAlt] ||
                                          (crouch_buttons_.latched && crouch_buttons_.owner < CrouchButtons::Pad));

    // Apex auto-sprint supplies sprint_held when moving forward without crouching (for superglides)
    if (bindings.auto_sprint_apex && move_fwd > 0.35f && !crouch_now) {
        sprint_now = true;
    }

    const bool kbm_jump_ev     = allow_kbm && (key_jump_pressed_accum_ || wheel_jump_pressed_accum_);
    const bool kbm_grapple_ev  = allow_kbm && (key_grapple_pressed_accum_ || wheel_grapple_pressed_accum_ ||
                                               mouse4_grapple_pressed_accum_);
    const bool kbm_boost_ev    = allow_kbm && key_boost_pressed_accum_;
    const bool kbm_reset_ev    = allow_kbm && key_reset_pressed_accum_;
    const bool kbm_slowmo_ev   = allow_kbm && key_slowmo_pressed_accum_;
    const bool kbm_bookmark_ev = allow_kbm && key_bookmark_pressed_accum_;

    out.move_forward          = move_fwd;
    out.move_right            = move_rgt;
    out.jump_held             = jump_now;
    out.jump_pressed          = (jump_now && !prev_jump_) || kbm_jump_ev;
    out.crouch_held           = crouch_now;
    out.key_crouch_held       = key_crouch;
    out.crouch_pressed        = (crouch_now && !prev_crouch_) || crouch.pressed;
    out.crouch_toggled_on     = crouch.toggled_on;
    out.dash_pressed          = dash_now && !prev_dash_;
    out.sprint_held           = sprint_now;
    out.grapple_held          = grapple_now;
    out.grapple_pressed       = (grapple_now && !prev_grapple_) || kbm_grapple_ev;
    out.boost_pressed         = (boost_now && !prev_boost_) || kbm_boost_ev;
    out.quick_reset_pressed   = (quick_reset_now && !prev_quick_reset_) || kbm_reset_ev;
    out.slowmo_toggle_pressed = (slowmo_now && !prev_slowmo_) || kbm_slowmo_ev;
    out.bookmark_save_pressed = (bookmark_now && !prev_bookmark_) || kbm_bookmark_ev;
    out.fire_held             = fire_now;
    out.fire_pressed          = fire_now && !prev_fire_;
    out.ads_held              = kbm_ads_now || gp_ads_now;
    out.kbm_ads_pressed       = kbm_ads_pressed;
    out.gp_ads_pressed        = gp_ads_pressed;
    out.ads_pressed           = kbm_ads_pressed || gp_ads_pressed;

    out.wheel_up_ticks                = allow_kbm ? wheel_up_ticks_accum_ : 0;
    out.wheel_down_ticks              = allow_kbm ? wheel_down_ticks_accum_ : 0;
    out.tap_strafe_w_pulses           = allow_kbm ? tap_strafe_w_pulses_accum_ : 0;
    out.digital_move_press_count      = allow_kbm ? digital_move_press_accum_ : 0;
    out.analog_move_active            = analog_stick_moving && (out.digital_move_press_count == 0) &&
                                        (std::fabs(digital_fwd) < 0.1f) && (std::fabs(digital_rgt) < 0.1f);
    out.jump_event_ns                 = (allow_kbm || allow_gamepad) ? jump_event_ns_accum_ : 0;
    out.crouch_event_ns               = (allow_kbm || allow_gamepad) ? crouch_event_ns_accum_ : 0;
    out.jump_before_crouch_this_frame = out.jump_pressed && out.crouch_pressed &&
                                        (out.jump_event_ns > 0) && (out.crouch_event_ns > 0) &&
                                        (out.jump_event_ns < out.crouch_event_ns);

    out.mouse_dx = allow_kbm ? mouse_dx_accum_ : 0.0f;
    out.mouse_dy = allow_kbm ? mouse_dy_accum_ : 0.0f;
    out.sensor   = sensor_;

    // Drain per-frame discrete event accumulators
    wheel_up_ticks_accum_         = 0;
    wheel_down_ticks_accum_       = 0;
    tap_strafe_w_pulses_accum_    = 0;
    digital_move_press_accum_     = 0;
    key_jump_pressed_accum_       = false;
    wheel_jump_pressed_accum_     = false;
    key_grapple_pressed_accum_    = false;
    wheel_grapple_pressed_accum_  = false;
    mouse4_grapple_pressed_accum_ = false;
    key_boost_pressed_accum_      = false;
    key_reset_pressed_accum_      = false;
    key_slowmo_pressed_accum_     = false;
    key_bookmark_pressed_accum_   = false;
    jump_event_ns_accum_          = 0;
    crouch_event_ns_accum_        = 0;

    // Always track edges even while paused/unlocked to prevent phantom edges on resume
    prev_jump_        = jump_now;
    prev_crouch_      = crouch_now;
    prev_dash_        = dash_now;
    prev_fire_        = fire_now;
    prev_kbm_ads_     = raw_kbm_ads;
    prev_gp_ads_      = raw_gp_ads;
    prev_grapple_     = grapple_now;
    prev_boost_       = boost_now;
    prev_quick_reset_ = quick_reset_now;
    prev_slowmo_      = slowmo_now;
    prev_bookmark_    = bookmark_now;

    return out;
}

void InputManager::consume_mouse_delta() {
    mouse_dx_accum_ = 0.0f;
    mouse_dy_accum_ = 0.0f;
}

} // namespace sb
