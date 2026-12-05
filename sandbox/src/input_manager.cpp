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
        has_webhid_gamepad_ = false;
        webhid_gp_          = {};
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
    mouse_dx_accum_    = 0.0f;
    mouse_dy_accum_    = 0.0f;
    lmb_held_          = false;
    rmb_held_          = false;
    rmb_pressed_accum_ = false;
    prev_jump_         = false;
    prev_crouch_       = false;
    prev_dash_         = false;
    prev_fire_         = false;
    prev_kbm_ads_      = false;
    prev_gp_ads_       = false;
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

void InputManager::process_event(const SDL_Event& e, bool mouse_captured) {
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
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        // Only deliberate stick deflection switches pads (triggers may rest at an extreme on raw layouts)
        if (gamepad_ && e.gaxis.which != gamepad_id_ && e.gaxis.axis <= SDL_GAMEPAD_AXIS_RIGHTY &&
            (e.gaxis.value > 24000 || e.gaxis.value < -24000)) {
            promote_standby(standby_slot(e.gaxis.which));
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (mouse_captured && e.motion.which != SDL_TOUCH_MOUSEID) {
            mouse_dx_accum_ += e.motion.xrel * mouse_motion_scale_;
            mouse_dy_accum_ += e.motion.yrel * mouse_motion_scale_;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (mouse_captured && e.button.which != SDL_TOUCH_MOUSEID) {
            if (e.button.button == SDL_BUTTON_LEFT)  lmb_held_ = true;
            if (e.button.button == SDL_BUTTON_RIGHT) {
                if (!rmb_held_) rmb_pressed_accum_ = true;
                rmb_held_ = true;
            }
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.which != SDL_TOUCH_MOUSEID) {
            if (e.button.button == SDL_BUTTON_LEFT)  lmb_held_ = false;
            if (e.button.button == SDL_BUTTON_RIGHT) rmb_held_ = false;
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
    const bool* keys = SDL_GetKeyboardState(nullptr);

    float move_fwd = 0.0f;
    float move_rgt = 0.0f;
    if (allow_kbm && keys) {
        // Arrow keys too: Steam Input's Desktop layout (used when the browser has no Gamepad layout) sends them
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP])    move_fwd += 1.0f;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN])  move_fwd -= 1.0f;
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) move_rgt += 1.0f;
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT])  move_rgt -= 1.0f;
        move_fwd = std::clamp(move_fwd, -1.0f, 1.0f);
        move_rgt = std::clamp(move_rgt, -1.0f, 1.0f);
    }

    bool jump_now   = allow_kbm && keys && keys[SDL_SCANCODE_SPACE];
    // Left Ctrl and C both crouch everywhere. In a browser Ctrl+W is the close-tab shortcut; the shell's
    // "Leave page?" prompt + sb_web_reset_input cover it (C is the safe key there).
    bool crouch_now = allow_kbm && keys && (keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_C]);
    bool dash_now   = allow_kbm && keys && keys[SDL_SCANCODE_LSHIFT];
    bool fire_now   = allow_kbm && lmb_held_;

    const bool raw_kbm_ads     = rmb_held_;
    const bool kbm_ads_now     = allow_kbm && raw_kbm_ads;
    const bool kbm_ads_pressed = allow_kbm && (rmb_pressed_accum_ || (raw_kbm_ads && !prev_kbm_ads_));
    rmb_pressed_accum_ = false;

    bool raw_gp_ads     = false;
    bool gp_ads_now     = false;
    bool gp_ads_pressed = false;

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
                move_rgt = std::clamp(move_rgt + out.left_stick_x, -1.0f, 1.0f);
                move_fwd = std::clamp(move_fwd + out.left_stick_y, -1.0f, 1.0f);
            }

            jump_now   = jump_now   || out.gp_south;
            crouch_now = crouch_now || out.gp_east || ((webhid_gp_.buttons & kWebHidBtnRightStick) != 0);
            dash_now   = dash_now   || ((webhid_gp_.buttons & kWebHidBtnLeftStick) != 0);
            fire_now   = fire_now   || (out.right_trigger > 0.45f);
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
                move_rgt = std::clamp(move_rgt + out.left_stick_x, -1.0f, 1.0f);
                move_fwd = std::clamp(move_fwd + out.left_stick_y, -1.0f, 1.0f);
            }

            jump_now   = jump_now   || out.gp_south;
            crouch_now = crouch_now || out.gp_east || SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_RIGHT_STICK);
            // Dash on L3 only: L1 toggles free-aim Force Original Aim (SandboxApp)
            dash_now   = dash_now   || SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_LEFT_STICK);
            fire_now   = fire_now   || (out.right_trigger > 0.45f);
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

    out.move_forward    = move_fwd;
    out.move_right      = move_rgt;
    out.jump_held       = jump_now;
    out.jump_pressed    = jump_now && !prev_jump_;
    out.crouch_held     = crouch_now;
    out.crouch_pressed  = crouch_now && !prev_crouch_;
    out.dash_pressed    = dash_now && !prev_dash_;
    out.fire_held       = fire_now;
    out.fire_pressed    = fire_now && !prev_fire_;
    out.ads_held        = kbm_ads_now || gp_ads_now;
    out.kbm_ads_pressed = kbm_ads_pressed;
    out.gp_ads_pressed  = gp_ads_pressed;
    out.ads_pressed     = kbm_ads_pressed || gp_ads_pressed;

    out.mouse_dx = allow_kbm ? mouse_dx_accum_ : 0.0f;
    out.mouse_dy = allow_kbm ? mouse_dy_accum_ : 0.0f;
    out.sensor   = sensor_;

    // Always track edges even while paused/unlocked to prevent phantom edges on resume
    prev_jump_    = jump_now;
    prev_crouch_  = crouch_now;
    prev_dash_    = dash_now;
    prev_fire_    = fire_now;
    prev_kbm_ads_ = raw_kbm_ads;
    prev_gp_ads_  = raw_gp_ads;

    return out;
}

void InputManager::consume_mouse_delta() {
    mouse_dx_accum_ = 0.0f;
    mouse_dy_accum_ = 0.0f;
}

} // namespace sb
