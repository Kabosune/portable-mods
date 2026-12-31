#include "touch_input_adapter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sb {

namespace {

constexpr float kRad2Deg = 57.29577951308232f;
constexpr float kLookYRatio = 0.8f; // Matches tc's default 2.0 / 2.5 vertical:horizontal ratio

void set_label(tc_button_cfg_t& b, const char* text) {
    std::snprintf(b.label, sizeof(b.label), "%s", text ? text : "");
}

void add_circle(tc_layout_t& l, tc_action_t action, float x, float y, float r, const char* label) {
    tc_button_cfg_t b{};
    tc_button_cfg_defaults(&b);
    b.action   = action;
    b.shape    = TC_SHAPE_CIRCLE;
    b.behavior = TC_BEHAVIOR_MOMENTARY;
    b.pos[0]   = x;
    b.pos[1]   = y;
    b.radius   = r;
    set_label(b, label);
    tc_layout_add_button(&l, &b);
}

void add_rrect(tc_layout_t& l, tc_action_t action, float x, float y, float half_w, float half_h, const char* label) {
    tc_button_cfg_t b{};
    tc_button_cfg_defaults(&b);
    b.action   = action;
    b.shape    = TC_SHAPE_RRECT;
    b.behavior = TC_BEHAVIOR_MOMENTARY;
    b.pos[0]   = x;
    b.pos[1]   = y;
    b.radius   = half_h;
    b.half_w   = half_w;
    b.corner   = half_h * 0.5f;
    set_label(b, label);
    tc_layout_add_button(&l, &b);
}

} // namespace

const char* touch_control_slot_name(TouchControlSlot slot) {
    switch (slot) {
    case TouchControlSlot::MoveStick:  return "Move Stick";
    case TouchControlSlot::RightStick: return "Right Stick";
    case TouchControlSlot::Fire:       return "Fire";
    case TouchControlSlot::FireLeft:   return "Left Fire";
    case TouchControlSlot::Ads:        return "ADS";
    case TouchControlSlot::Jump:       return "Jump";
    case TouchControlSlot::Crouch:     return "Crouch";
    case TouchControlSlot::Dash:       return "Dash";
    case TouchControlSlot::Weapon:     return "Weapon";
    case TouchControlSlot::Gyro:       return "Gyro Pill";
    case TouchControlSlot::Menu:       return "Menu Pill";
    case TouchControlSlot::Reset:      return "Reset Pill";
    case TouchControlSlot::Hud:        return "HUD Pill";
    case TouchControlSlot::Mode:       return "Mode Pill";
    case TouchControlSlot::Reload:     return "Reload";
    case TouchControlSlot::Grapple:    return "Grapple";
    case TouchControlSlot::Swing:      return "Swing";
    case TouchControlSlot::SwingJump:  return "Swing Jump";
    case TouchControlSlot::SwingJumpLeft: return "Left Swing Jump";
    case TouchControlSlot::View:       return "View Pill";
    case TouchControlSlot::HookLeft:   return "Left Hook";
    case TouchControlSlot::HookRight:  return "Right Hook";
    case TouchControlSlot::Gas:        return "Gas";
    case TouchControlSlot::GearJump:   return "Jump (Gear)";
    case TouchControlSlot::HookBoth:   return "Both Hooks";
    case TouchControlSlot::GearAuto:   return "Auto Hooks Pill";
    case TouchControlSlot::GearSlash:  return "Slash";
    case TouchControlSlot::WallJump:   return "Jump / Ride (Wall)";
    case TouchControlSlot::WallDrop:   return "Drop (Wall)";
    case TouchControlSlot::WallHop:    return "Hop (Wall)";
    case TouchControlSlot::Throw:      return "Throw Grenade";
    case TouchControlSlot::SetOff:     return "Set Off Satchels";
    default:                           return "Control";
    }
}

const char* touch_control_slot_key(TouchControlSlot slot) {
    switch (slot) {
    case TouchControlSlot::MoveStick:  return "move_stick";
    case TouchControlSlot::RightStick: return "right_stick";
    case TouchControlSlot::Fire:       return "fire";
    case TouchControlSlot::FireLeft:   return "fire_left";
    case TouchControlSlot::Ads:        return "ads";
    case TouchControlSlot::Jump:       return "jump";
    case TouchControlSlot::Crouch:     return "crouch";
    case TouchControlSlot::Dash:       return "dash";
    case TouchControlSlot::Weapon:     return "weapon";
    case TouchControlSlot::Gyro:       return "gyro";
    case TouchControlSlot::Menu:       return "menu";
    case TouchControlSlot::Reset:      return "reset";
    case TouchControlSlot::Hud:        return "hud";
    case TouchControlSlot::Mode:       return "mode";
    case TouchControlSlot::Reload:     return "reload";
    case TouchControlSlot::Grapple:    return "grapple";
    case TouchControlSlot::Swing:      return "swing";
    case TouchControlSlot::SwingJump:  return "swing_jump";
    case TouchControlSlot::SwingJumpLeft: return "swing_jump_left";
    case TouchControlSlot::View:       return "view";
    case TouchControlSlot::HookLeft:   return "hook_left";
    case TouchControlSlot::HookRight:  return "hook_right";
    case TouchControlSlot::Gas:        return "gas";
    case TouchControlSlot::GearJump:   return "gear_jump";
    case TouchControlSlot::HookBoth:   return "hook_both";
    case TouchControlSlot::GearAuto:   return "gear_auto";
    case TouchControlSlot::GearSlash:  return "gear_slash";
    case TouchControlSlot::WallJump:   return "wall_jump";
    case TouchControlSlot::WallDrop:   return "wall_drop";
    case TouchControlSlot::WallHop:    return "wall_hop";
    case TouchControlSlot::Throw:      return "throw";
    case TouchControlSlot::SetOff:     return "set_off";
    default:                           return "";
    }
}

bool touch_control_slot_from_key(const char* key, TouchControlSlot& out_slot) {
    if (!key || !key[0]) return false;
    for (int i = 0; i < kTouchControlSlotCount; ++i) {
        const auto s = static_cast<TouchControlSlot>(i);
        if (std::strcmp(key, touch_control_slot_key(s)) == 0) {
            out_slot = s;
            return true;
        }
    }
    return false;
}

void TouchControlOverride::clamp_for(TouchControlSlot slot) {
    nx = std::clamp(std::isfinite(nx) ? nx : 0.5f, 0.0f, 1.0f);
    ny = std::clamp(std::isfinite(ny) ? ny : 0.5f, 0.0f, 1.0f);
    if (slot == TouchControlSlot::Menu) {
        scale   = std::clamp(std::isfinite(scale) ? scale : 1.0f, kTouchMenuMinScale, kTouchMenuMaxScale);
        opacity = std::clamp(std::isfinite(opacity) ? opacity : 1.0f, kTouchMenuMinOpacity, TC_OVERRIDE_OPACITY_MAX);
    } else {
        scale   = std::clamp(std::isfinite(scale) ? scale : 1.0f, TC_OVERRIDE_SCALE_MIN, TC_OVERRIDE_SCALE_MAX);
        opacity = std::clamp(std::isfinite(opacity) ? opacity : 1.0f, TC_OVERRIDE_OPACITY_MIN, TC_OVERRIDE_OPACITY_MAX);
    }
}

void TouchLayoutOverrides::reset_slot(TouchControlSlot slot) {
    const int idx = static_cast<int>(slot);
    if (idx >= 0 && idx < kTouchControlSlotCount) {
        slots[idx] = TouchControlOverride{};
    }
}

void TouchLayoutOverrides::reset_all() {
    for (auto& s : slots) {
        s = TouchControlOverride{};
    }
}

bool TouchLayoutOverrides::any_customized() const {
    for (const auto& s : slots) {
        if (s.customized) return true;
    }
    return false;
}

void TouchLookAccel::clamp() {
    auto c = [](float v, float lo, float hi, float def) { return std::clamp(std::isfinite(v) ? v : def, lo, hi); };
    threshold     = c(threshold, 0.0f, 6.0f, TC_LOOK_ACCEL_THRESHOLD);
    amount        = c(amount, 0.01f, 1.0f, TC_LOOK_ACCEL_RECOMMENDED);
    exponent      = c(exponent, 0.5f, 3.0f, TC_LOOK_ACCEL_EXPONENT);
    max_mult      = c(max_mult, 1.0f, 5.0f, TC_LOOK_ACCEL_MAX);
    vertical      = c(vertical, 0.0f, 1.0f, TC_LOOK_ACCEL_Y_SCALE);
    edge_rate_deg = c(edge_rate_deg, 30.0f, 540.0f, 180.0f);
}

const char* touch_fps_preset_name(TouchFpsPreset p) {
    switch (p) {
    case TouchFpsPreset::Claw:     return "Claw (3/4-finger)";
    case TouchFpsPreset::TwoThumb:
    default:                       return "Two-Thumb";
    }
}

TouchInputAdapter::TouchInputAdapter() {
    tc_init(&ctx_, TC_PRESET_FPS_TWO_THUMB);
    tc_set_screen(&ctx_, vp_w_, vp_h_);
    apply_settings();
    refresh_layout(true);
}

tc_preset_t TouchInputAdapter::wanted_preset() const {
    if (fpv_mode_) return TC_PRESET_FPV_MODE_2;
    if (rope_mode_ || gear_mode_ || wall_mode_) return TC_PRESET_CUSTOM;
    return fps_preset_ == TouchFpsPreset::Claw ? TC_PRESET_FPS_CLAW : TC_PRESET_FPS_TWO_THUMB;
}

// Rope Swing. Everything is placed from the corners in short-side units with the real sizes, so the
// buttons keep clear of each other at any size setting, on tablets, in portrait and beside a notch.
void TouchInputAdapter::build_rope_layout(tc_layout_t& l) const {
    const float short_px = std::max(1.0f, std::min(vp_w_, vp_h_));
    const float W = vp_w_ / short_px, H = vp_h_ / short_px;
    const bool  portrait = H > W;
    const float k      = std::max(0.1f, scale_);
    const float need_r = kMinTargetDp * 0.5f * display_scale_ / short_px / k;
    // The layout is mirrored after this, so for left-handed players the insets swap sides here
    const float in_l = (left_handed_ ? safe_[1] : safe_[0]) * W;
    const float in_r = (left_handed_ ? safe_[0] : safe_[1]) * W;
    const float in_b = safe_[3] * H;
    const float edge = 0.04f, gap = 0.05f;
    // Thumbs do not grow with the screen, and upright the stick and Swing must fit side by side
    float fit = std::min(1.0f, 560.0f * display_scale_ / short_px);
    if (portrait) fit = std::min(fit, (W - in_l - in_r - 2.0f * edge - gap) / (0.62f * k));

    const float swing_r = std::max(0.150f * fit, need_r);
    const float jump_r  = std::max(0.090f * fit, need_r);
    const float left_r  = std::max(0.075f * fit, need_r);
    const float stick_r = 0.160f * fit;

    // Swing under the right thumb, Jump below and inward of it
    const float swing_x = W - in_r - edge - swing_r * k;
    const float swing_y = H - in_b - edge - swing_r * k - (portrait ? 0.35f : 0.12f) * fit;
    const float reach   = (swing_r + jump_r) * k + gap;
    const float drop    = std::min(reach * (portrait ? 0.94f : 0.80f), H - in_b - edge - jump_r * k - swing_y);
    const float side    = std::sqrt(std::max(0.0f, reach * reach - drop * drop));
    add_circle(l, TC_ACTION_FIRE, swing_x / W, swing_y / H, swing_r, "Swing");
    add_circle(l, TC_ACTION_JUMP, (swing_x - side) / W, (swing_y + drop) / H, jump_r, "Jump");
    l.buttons[0].drag_look = l.buttons[1].drag_look = 1;

    // The steering thumb gets a Jump too: the other one is busy holding Swing
    tc_stick_cfg_t& s = l.sticks[0];
    tc_stick_cfg_defaults(&s);
    s.enabled   = 1;
    s.region    = portrait ? tc_rect_t{0.0f, 0.5f, 0.5f, 1.0f} : tc_rect_t{0.0f, 0.25f, 0.45f, 1.0f};
    s.radius    = stick_r;
    s.deadzone  = 0.08f;
    const float stick_x = in_l + edge + stick_r * k + (portrait ? 0.0f : 0.10f * fit);
    const float stick_y = H - in_b - edge - stick_r * k - (portrait ? 0.35f : 0.08f) * fit;
    s.center[0] = stick_x / W;
    s.center[1] = stick_y / H;
    const float up = (stick_r + left_r) * k + gap;
    add_circle(l, TC_ACTION_JUMP, (stick_x + (portrait ? 0.0f : up * 0.70f)) / W, (stick_y - up * (portrait ? 1.0f : 0.714f)) / H,
               left_r, "Jump");

    // Anything that is not a control looks around
    l.look.enabled = 1;
    l.look.region  = {0.0f, 0.0f, 1.0f, 1.0f};
    add_mode_pills(l);
}

// Restart, Exit, View and Menu for the modes with a layout of their own.
void TouchInputAdapter::add_mode_pills(tc_layout_t& l) const {
    const float short_px = std::max(1.0f, std::min(vp_w_, vp_h_));
    const float H = vp_h_ / short_px;
    const bool  portrait = vp_h_ > vp_w_;
    const float in_t = safe_[2] * H;
    // Top pills. Portrait spreads them out below the browser's own corner buttons.
    const float pill_y = portrait ? (in_t + 0.21f) / H : 0.052f;
    const struct { tc_action_t action; float wide, tall; const char* label; } pills[] = {
        {TC_ACTION_RESET,       0.340f, 0.14f, "Restart"},
        {TC_ACTION_MODE_SWITCH, 0.447f, 0.38f, "Exit"},
        {kTouchActionFpvCam,    0.553f, 0.62f, "View"},
        {TC_ACTION_MENU,        0.660f, 0.86f, (ui_open_ || overlay_open_) ? "Close" : "Menu"},
    };
    int i = 0;
    for (const auto& p : pills) { // Maneuver Gear has a fifth
        add_rrect(l, p.action, portrait ? (gear_mode_ ? 0.10f + 0.20f * static_cast<float>(i) : p.tall) : p.wide, pill_y, 0.060f, 0.032f, p.label);
        ++i;
    }
    if (gear_mode_) add_rrect(l, kTouchActionGearAuto, portrait ? 0.90f : 0.767f, pill_y, 0.060f, 0.032f, gear_auto_ ? "Auto ON" : "Auto");
}

// Maneuver Gear. The same placing rules as Rope Swing: a hook beside each thumb, gas next to the right one.
void TouchInputAdapter::build_gear_layout(tc_layout_t& l) const {
    const float short_px = std::max(1.0f, std::min(vp_w_, vp_h_));
    const float W = vp_w_ / short_px, H = vp_h_ / short_px;
    const bool  portrait = H > W;
    const float k      = std::max(0.1f, scale_);
    const float need_r = kMinTargetDp * 0.5f * display_scale_ / short_px / k;
    // The layout is mirrored after this, so for left-handed players the insets swap sides here
    const float in_l = (left_handed_ ? safe_[1] : safe_[0]) * W;
    const float in_r = (left_handed_ ? safe_[0] : safe_[1]) * W;
    const float in_b = safe_[3] * H;
    const float edge = 0.04f, gap = 0.04f;
    float fit = std::min(1.0f, 560.0f * display_scale_ / short_px); // Thumbs do not grow with the screen
    if (portrait) fit = std::min(fit, (W - in_l - in_r - 2.0f * edge - gap) / (0.62f * k));

    const float hook_r  = std::max(0.125f * fit, need_r);
    const float gas_r   = std::max(0.105f * fit, need_r);
    const float stick_r = 0.150f * fit;
    // Mirrored with the rest of the layout, the hooks still belong to the side they are on
    const tc_action_t near_stick = left_handed_ ? TC_ACTION_ALT_FIRE : TC_ACTION_FIRE;
    const tc_action_t near_look  = left_handed_ ? TC_ACTION_FIRE : TC_ACTION_ALT_FIRE;
    auto hook_label = [&](tc_action_t a) {
        const int side = a == TC_ACTION_FIRE ? 0 : 1;
        return hook_on_[side] ? "Let go" : (side ? "Hook R" : "Hook L");
    };

    // Right thumb: hook, gas below and inward of it, jump above
    const float hook_x = W - in_r - edge - hook_r * k;
    const float hook_y = H - in_b - edge - hook_r * k - (portrait ? 0.35f : 0.14f) * fit;
    const float reach  = (hook_r + gas_r) * k + gap;
    const float drop   = std::min(reach * (portrait ? 0.94f : 0.70f), H - in_b - edge - gas_r * k - hook_y);
    const float side   = std::sqrt(std::max(0.0f, reach * reach - drop * drop));
    add_circle(l, near_look, hook_x / W, hook_y / H, hook_r, hook_label(near_look));
    add_circle(l, TC_ACTION_SPRINT, (hook_x - side) / W, (hook_y + drop) / H, gas_r, "Gas");
    float jump_r = std::max(0.075f * fit, need_r);
    // Large controls on a small screen: smaller, so that it stays below the pills
    const float pill_r = std::max(0.032f, need_r) * k, pill_low = std::max(0.052f, pill_r) + pill_r + 0.01f;
    if (!portrait) jump_r = std::max(need_r, std::min(jump_r, 0.5f * ((hook_y - hook_r * k - gap) - pill_low) / k));
    const float jump_x = W - in_r - edge - jump_r * k, jump_y = hook_y - (hook_r + jump_r) * k - gap;
    if (gear_auto_) add_circle(l, TC_ACTION_JUMP, hook_x / W, hook_y / H, hook_r, gear_kick_ ? "Kick" : "Jump"); // The hook buttons are gone
    else            add_circle(l, TC_ACTION_JUMP, jump_x / W, jump_y / H, jump_r, gear_kick_ ? "Kick" : "Jump");

    tc_stick_cfg_t& s = l.sticks[0];
    tc_stick_cfg_defaults(&s);
    s.enabled   = 1;
    s.region    = portrait ? tc_rect_t{0.0f, 0.5f, 0.5f, 1.0f} : tc_rect_t{0.0f, 0.25f, 0.45f, 1.0f};
    s.radius    = stick_r;
    s.deadzone  = 0.08f;
    const float stick_x = in_l + edge + stick_r * k + (portrait ? 0.0f : 0.06f * fit);
    const float stick_y = H - in_b - edge - stick_r * k - (portrait ? 0.35f : 0.04f) * fit;
    s.center[0] = stick_x / W;
    s.center[1] = stick_y / H;
    // Up and inward of the stick, further round it when large controls would reach the top pills
    const float up    = (stick_r + hook_r) * k + gap;
    const float pills = 0.052f + (std::max(0.032f, need_r) + hook_r) * k + 0.02f;
    const float rise  = portrait ? up : std::min(up * 0.80f, stick_y - pills);
    const float along = std::sqrt(std::max(0.0f, up * up - rise * rise));
    add_circle(l, near_stick, (stick_x + along) / W, (stick_y - rise) / H, hook_r, hook_label(near_stick));

    // Both hooks at once: up and inward of the right hook, where the same thumb reaches it. Large controls push it further round
    const float want_r = 0.095f * fit;
    float both_x = hook_x, both_y = hook_y - 2.0f * reach, both_r = std::max(want_r, need_r);
    const float top = (portrait ? safe_[2] * H + 0.21f : 0.052f) + std::max(0.032f, need_r) * k + 0.015f;
    // Slash, while training, looks for its place in the same way, clear of Both; with automatic hooks it gets that of Both
    float slash_x = both_x, slash_y = both_y, slash_r = both_r;
    auto place = [&](float wanted, float& to_x, float& to_y, float& to_r, bool beside_both) {
        bool placed = false;
        for (float far = 1.0f; far < (beside_both ? 3.4f : 2.3f) && !placed; far += 0.1f) {
            for (float size = 1.0f; size > 0.55f && !placed; size -= 0.15f) {
                for (float turn = beside_both ? -0.40f : 0.20f; turn < 1.5f && !placed; turn += 0.06f) {
                    const float r = std::max(wanted * size, need_r), d = ((hook_r + r) * k + gap) * far;
                    const float x = hook_x - d * std::cos(turn), y = hook_y - d * std::sin(turn);
                    auto clear = [&](float ox, float oy, float other) { return std::hypot(x - ox, y - oy) > (r + other) * k + 0.6f * gap; };
                    if (y - r * k < top || x - r * k < in_l + edge || y + r * k > H - in_b - edge) continue;
                    if (!clear(jump_x, jump_y, jump_r) || !clear(hook_x - side, hook_y + drop, gas_r)) continue;
                    if (!clear(stick_x + along, stick_y - rise, hook_r) || !clear(stick_x, stick_y, stick_r)) continue;
                    if (beside_both && !clear(both_x, both_y, both_r)) continue;
                    to_x = x;
                    to_y = y;
                    to_r = r;
                    placed = true;
                }
            }
        }
    };
    place(want_r, both_x, both_y, both_r, false);
    if (gear_slash_) place(0.105f * fit, slash_x, slash_y, slash_r, !gear_auto_);
    const bool both_out = hook_on_[0] && hook_on_[1];
    add_circle(l, kTouchActionHookBoth, both_x / W, both_y / H, both_r, both_out ? "Let go" : "Both");
    if (gear_slash_) add_circle(l, kTouchActionSlash, slash_x / W, slash_y / H, slash_r, "Slash");
    for (int i = 0; i < l.num_buttons; ++i) l.buttons[i].drag_look = 1;
    if (gear_auto_) l.buttons[0].enabled = l.buttons[3].enabled = l.buttons[4].enabled = 0;

    // Anything that is not a control looks around
    l.look.enabled = 1;
    l.look.region  = {0.0f, 0.0f, 1.0f, 1.0f};
    add_mode_pills(l);
}

void TouchInputAdapter::build_layout(tc_layout_t& l) const {
    const tc_preset_t preset = wanted_preset();
    tc_layout_preset(preset, &l);

    // Sandbox-specific extra controls & mobile FPS QoL options
    if (wall_mode_ && !fpv_mode_) {
        // The same three places as Rope Swing; each button does something else
        build_rope_layout(l);
        const struct { tc_action_t action; const char* label; } use[3] = {{TC_ACTION_JUMP, "Jump"}, {TC_ACTION_CROUCH, "Drop"}, {TC_ACTION_FIRE, "Hop"}};
        for (int i = 0; i < 3; ++i) {
            l.buttons[i].action = use[i].action;
            set_label(l.buttons[i], use[i].label);
        }
        for (int i = 3; i < l.num_buttons; ++i) if (l.buttons[i].action == kTouchActionFpvCam) set_label(l.buttons[i], "Next");
    } else if (rope_mode_ && !fpv_mode_) {
        build_rope_layout(l);
    } else if (gear_mode_ && !fpv_mode_) {
        build_gear_layout(l);
    } else if (preset == TC_PRESET_FPS_TWO_THUMB) {
        add_circle(l, kTouchActionDash, 0.675f, 0.86f, 0.065f,
                   (layout_edit_mode_ && !dash_available_) ? "Dash (auto)" : "Dash");
        add_circle(l, kTouchActionGrapple, 0.665f, 0.60f, 0.065f, "Grapple");
        add_circle(l, TC_ACTION_RELOAD, 0.685f, 0.40f, 0.055f, "Reload");
        if (!parkour_mode_) { // its result buttons need the room
            add_circle(l, TC_ACTION_ARM, 0.770f, 0.220f, 0.055f, throw_label_);
            add_circle(l, TC_ACTION_FLIGHT_MODE, 0.655f, 0.220f, 0.055f, "Set off");
        }
        if (left_fire_button_) {
            // Optional stationary left hipfire button clear of center sightline and move stick rest center
            add_circle(l, TC_ACTION_FIRE, 0.09f, 0.34f, 0.072f, "Fire");
        }
    } else if (preset == TC_PRESET_FPS_CLAW) {
        add_circle(l, kTouchActionDash, 0.70f, 0.24f, 0.06f,
                   (layout_edit_mode_ && !dash_available_) ? "Dash (auto)" : "Dash");
        add_circle(l, kTouchActionGrapple, 0.68f, 0.40f, 0.06f, "Grapple");
        add_circle(l, TC_ACTION_RELOAD, 0.795f, 0.40f, 0.055f, "Reload");
        if (!parkour_mode_) { // its result buttons need the room
            add_circle(l, TC_ACTION_ARM, 0.745f, 0.600f, 0.055f, throw_label_);
            add_circle(l, TC_ACTION_FLIGHT_MODE, 0.740f, 0.820f, 0.055f, "Set off");
        }
    } else if (preset == TC_PRESET_FPV_MODE_2) {
        add_rrect(l, kTouchActionFpvCam, 0.92f, 0.20f, 0.07f, 0.035f, "Cam");
    }
    if (!fpv_mode_) {
        l.sticks[0].mode = floating_stick_ ? TC_STICK_FLOATING : TC_STICK_FIXED;
        if (show_gyro_pill_ || layout_edit_mode_) {
            const char* glbl = show_gyro_pill_ ? gyro_pill_label_ : "Gyro (auto)";
            add_rrect(l, TC_ACTION_GYRO_TOGGLE, 0.91f, 0.052f, 0.060f, 0.032f, glbl);
        }
    }
    if (parkour_mode_) { // Always last, so the other buttons keep their place when a run ends
        // Clear of the move thumb, which is usually still down when a run ends; upright they go below the stick
        const float short_px = std::max(1.0f, std::min(vp_w_, vp_h_));
        const bool  upright  = vp_h_ > vp_w_;
        const float half_w   = (upright ? 0.21f : 0.125f) * vp_w_ / short_px / std::max(0.1f, scale_);
        add_rrect(l, TC_ACTION_USE, upright ? 0.27f : 0.52f, upright ? 0.88f : 0.84f, half_w, 0.085f, "New course");
        add_rrect(l, TC_ACTION_JUMP, upright ? 0.73f : 0.80f, upright ? 0.88f : 0.84f, half_w, 0.085f, "Again");
    }
    // Compact HUD expand/collapse toggle pill on the top utility bar
    const bool rope = (rope_mode_ || gear_mode_ || wall_mode_) && !fpv_mode_; // A layout of its own
    if (!rope) add_rrect(l, TC_ACTION_HUD_TOGGLE, 0.553f, 0.052f, 0.060f, 0.032f, hud_expanded_ ? "HUD -" : "HUD +");

    // Look sensitivity: tc output per ss unit of travel -> radians (converted to degrees on output)
    const float sens_rad = look_sens_deg_ / kRad2Deg;
    l.look.sens_x = sens_rad;
    l.look.sens_y = sens_rad * kLookYRatio;

    // Velocity-based look acceleration + optional edge-turn (core math in tc_update)
    l.look.accel           = look_accel_.enabled ? look_accel_.amount : 0.0f;
    l.look.accel_threshold = look_accel_.threshold;
    l.look.accel_exponent  = look_accel_.exponent;
    l.look.accel_max       = look_accel_.max_mult;
    l.look.accel_y_scale   = look_accel_.vertical;
    l.look.edge_turn       = look_accel_.edge_turn ? 1 : 0;
    l.look.edge_rate       = look_accel_.edge_rate_deg / kRad2Deg;

    // Minimum touch target (48dp) in ss units *before* tc applies settings.scale
    const float short_px = std::max(1.0f, std::min(vp_w_, vp_h_));
    const float need_r   = (kMinTargetDp * 0.5f * display_scale_) / short_px / std::max(0.1f, scale_);
    const float sx       = std::max(vp_w_, vp_h_) / short_px; // ss units per normalized x (landscape)
    const bool  rel_fire = release_to_fire_active();

    for (int i = 0; i < l.num_buttons && i < TC_MAX_BUTTONS; ++i) {
        tc_button_cfg_t& b = l.buttons[i];

        // Contextual Dash button: hidden and inert when disabled/unavailable in gameplay; visible in Edit Mode
        if (b.action == kTouchActionDash) {
            b.enabled = (pogo_mode_ || dash_available_ || layout_edit_mode_) ? 1 : 0;
        }

        if (b.action == kTouchActionGrapple) {
            b.enabled = ((grapple_available_ && !pogo_mode_) || layout_edit_mode_) ? 1 : 0;
            if (!rope) set_label(b, grapple_label_);
        }

        if (b.action == TC_ACTION_RELOAD && !rope) {
            b.enabled = ((reload_available_ && !pogo_mode_) || layout_edit_mode_) ? 1 : 0;
        }

        // In first person these two are the grenades
        if (!fpv_mode_ && !rope && b.action == TC_ACTION_ARM) {
            b.enabled = ((throw_available_ && !pogo_mode_) || layout_edit_mode_) ? 1 : 0;
            b.drag_look = 1; // aim while it cooks
        }
        if (!fpv_mode_ && !rope && b.action == TC_ACTION_FLIGHT_MODE) {
            b.enabled = ((set_off_available_ && !pogo_mode_) || layout_edit_mode_) ? 1 : 0;
        }

        // Touch ADS mode (owned by mods/touch-controls): Toggle by default; Hold enables drag-to-aim
        if (b.action == TC_ACTION_ALT_FIRE && !rope) {
            b.behavior  = ads_toggle_ ? TC_BEHAVIOR_TOGGLE : TC_BEHAVIOR_MOMENTARY;
            b.drag_look = ads_toggle_ ? 0 : 1;
        }
        // Pogo uses this button for Dive, which is always a hold
        if (b.action == TC_ACTION_CROUCH) {
            b.behavior = (crouch_toggle_ && !pogo_mode_ && !wall_mode_) ? TC_BEHAVIOR_TOGGLE : TC_BEHAVIOR_MOMENTARY;
        }
        // Fire buttons: Release-to-Fire for Shotgun / Sniper when enabled; primary right Fire supports drag-to-aim
        if (b.action == TC_ACTION_FIRE && !rope) {
            b.behavior = rel_fire ? TC_BEHAVIOR_RELEASE : TC_BEHAVIOR_MOMENTARY;
            if (b.pos[0] > 0.5f) {
                b.drag_look        = (fire_drag_aim_ || rel_fire) ? 1 : 0;
                b.secondary_action = one_tap_ads_fire_ ? TC_ACTION_ALT_FIRE : TC_ACTION_NONE;
            }
        }

        if (rope) {
            // Placed and labelled by build_rope_layout or build_gear_layout
        } else if (b.action == TC_ACTION_RESET) {
            b.pos[0] = 0.340f; b.pos[1] = 0.052f; b.half_w = 0.060f; b.radius = 0.032f;
            set_label(b, SB_WITH_POGO && pogo_mode_ ? (crown_ ? "Spar" : "Crown") : "Reset");
        } else if (b.action == TC_ACTION_MODE_SWITCH) {
            b.pos[0] = 0.447f; b.pos[1] = 0.052f; b.half_w = 0.060f; b.radius = 0.032f;
#if SB_WITH_POGO
            set_label(b, fpv_mode_ ? "FPS" : (!pogo_mode_ ? "Pogo" : (fpv_available_ ? "FPV" : "FPS")));
#else
            b.enabled = (fpv_available_ || layout_edit_mode_) ? 1 : 0; // no other mode to switch to
            set_label(b, fpv_mode_ ? "FPS" : "FPV");
#endif
        } else if (b.action == TC_ACTION_HUD_TOGGLE) {
            b.pos[0] = 0.553f; b.pos[1] = 0.052f; b.half_w = 0.060f; b.radius = 0.032f;
            set_label(b, hud_expanded_ ? "HUD -" : "HUD +");
        } else if (b.action == TC_ACTION_MENU) {
            b.pos[0] = 0.660f; b.pos[1] = 0.052f; b.half_w = 0.060f; b.radius = 0.032f;
            set_label(b, (ui_open_ || overlay_open_) ? "Close" : "Menu");
        } else if (b.action == TC_ACTION_WEAPON_NEXT) {
            set_label(b, weapon_label_);
        }

        if (SB_WITH_POGO && pogo_mode_) {
            if (b.action == TC_ACTION_CROUCH) set_label(b, "Dive");
            if (b.action == TC_ACTION_FIRE) {
                set_label(b, "Attack");
                b.secondary_action = TC_ACTION_NONE;
            }
            if (b.action == TC_ACTION_ALT_FIRE) {
                set_label(b, "Combo");
                b.behavior = TC_BEHAVIOR_MOMENTARY;
                b.drag_look = 0;
            }
            if (b.action == TC_ACTION_WEAPON_NEXT) set_label(b, "Lock");
        }

        if (parkour_mode_) {
            const bool result_button = b.shape == TC_SHAPE_RRECT && (b.action == TC_ACTION_JUMP || b.action == TC_ACTION_USE);
            const bool pill = b.action == TC_ACTION_MENU || b.action == TC_ACTION_RESET;
            if (result_button) {
                b.enabled = parkour_result_ ? 1 : 0;
                continue;
            }
            if (b.action == TC_ACTION_RESET) set_label(b, "Restart");
            // The browser's own buttons fill the top left corner
            if (vp_h_ > vp_w_) {
                if (pill) b.pos[1] = safe_[2] + 0.21f * short_px / vp_h_;
            } else if (b.action == TC_ACTION_RESET) {
                b.pos[0] = 0.447f;
            }
            if (b.action == TC_ACTION_FIRE) { // the thumb's own button, and dragging it still aims
                set_label(b, "Grapple");
                b.behavior = TC_BEHAVIOR_MOMENTARY;
                b.secondary_action = TC_ACTION_NONE;
            }
            const bool play = b.action == TC_ACTION_JUMP || b.action == TC_ACTION_CROUCH || b.action == TC_ACTION_GYRO_TOGGLE ||
                              (b.action == TC_ACTION_FIRE && grapple_available_);
            if (!layout_edit_mode_) b.enabled = (pill || (play && !parkour_result_)) ? 1 : 0;
        }

        if (b.shape == TC_SHAPE_CIRCLE) {
            b.radius = std::max(b.radius, need_r);
        } else {
            b.radius = std::max(b.radius, need_r);
            if (is_top_bar_action(b.action) || (rope && (b.action == kTouchActionFpvCam || b.action == kTouchActionGearAuto))) {
                // Compact top pills capped so the 4-pill bar (0.106 spacing) never overlaps even at 48dp floor
                const float cap = std::max(b.radius, 0.047f * sx / std::max(0.1f, scale_));
                b.half_w = std::clamp(std::max(b.half_w, b.radius * 1.25f), b.radius, cap);
            } else {
                // Side pills (Weapon, Arm, Flt Mode, Cam, Gyro) get room for full short labels
                const float cap = std::max(b.radius, 0.075f * sx / std::max(0.1f, scale_));
                b.half_w = std::clamp(std::max(b.half_w, b.radius * 1.55f), b.radius, cap);
            }
            b.corner = b.radius * 0.55f;
        }
    }
}

TouchControlSlot TouchInputAdapter::button_slot_for_index(int index) const {
    if (index < 0 || index >= ctx_.layout.num_buttons || index >= TC_MAX_BUTTONS) {
        return TouchControlSlot::Count;
    }
    const tc_button_cfg_t& b = ctx_.layout.buttons[index];
    if (wall_mode_ && !fpv_mode_) {
        if (b.action == TC_ACTION_JUMP) return TouchControlSlot::WallJump;
        if (b.action == TC_ACTION_CROUCH) return TouchControlSlot::WallDrop;
        if (b.action == TC_ACTION_FIRE) return TouchControlSlot::WallHop;
        if (b.action == kTouchActionFpvCam) return TouchControlSlot::View;
    }
    if (rope_mode_ && !fpv_mode_) {
        // Own slots, so a customised FPS Fire or Jump does not move these
        if (b.action == TC_ACTION_FIRE) return TouchControlSlot::Swing;
        if (b.action == TC_ACTION_JUMP) return index < 2 ? TouchControlSlot::SwingJump : TouchControlSlot::SwingJumpLeft;
        if (b.action == kTouchActionFpvCam) return TouchControlSlot::View;
    }
    if (gear_mode_ && !fpv_mode_) {
        if (b.action == TC_ACTION_FIRE) return TouchControlSlot::HookLeft;
        if (b.action == TC_ACTION_ALT_FIRE) return TouchControlSlot::HookRight;
        if (b.action == TC_ACTION_SPRINT) return TouchControlSlot::Gas;
        if (b.action == TC_ACTION_JUMP) return TouchControlSlot::GearJump;
        if (b.action == kTouchActionHookBoth) return TouchControlSlot::HookBoth;
        if (b.action == kTouchActionGearAuto) return TouchControlSlot::GearAuto;
        if (b.action == kTouchActionSlash) return TouchControlSlot::GearSlash;
        if (b.action == kTouchActionFpvCam) return TouchControlSlot::View;
    }
    switch (b.action) {
    case TC_ACTION_FIRE:        return (b.pos[0] < 0.5f) ? TouchControlSlot::FireLeft : TouchControlSlot::Fire;
    case TC_ACTION_ALT_FIRE:    return TouchControlSlot::Ads;
    case TC_ACTION_JUMP:        return TouchControlSlot::Jump;
    case TC_ACTION_CROUCH:      return TouchControlSlot::Crouch;
    case kTouchActionDash:      return TouchControlSlot::Dash;
    case kTouchActionGrapple:   return TouchControlSlot::Grapple;
    case TC_ACTION_WEAPON_NEXT: return TouchControlSlot::Weapon;
    case TC_ACTION_GYRO_TOGGLE: return TouchControlSlot::Gyro;
    case TC_ACTION_MENU:        return TouchControlSlot::Menu;
    case TC_ACTION_RESET:       return TouchControlSlot::Reset;
    case TC_ACTION_HUD_TOGGLE:  return TouchControlSlot::Hud;
    case TC_ACTION_MODE_SWITCH: return TouchControlSlot::Mode;
    case TC_ACTION_RELOAD:      return TouchControlSlot::Reload;
    case TC_ACTION_ARM:         return fpv_mode_ ? TouchControlSlot::Count : TouchControlSlot::Throw;
    case TC_ACTION_FLIGHT_MODE: return fpv_mode_ ? TouchControlSlot::Count : TouchControlSlot::SetOff;
    default:                    return TouchControlSlot::Count;
    }
}

void TouchInputAdapter::apply_overrides_to_ctx() {
    tc_layout_overrides_defaults(&ctx_.overrides);
    auto copy_slot = [&](TouchControlSlot slot, tc_control_override_t& dst) {
        const int idx = static_cast<int>(slot);
        if (idx < 0 || idx >= kTouchControlSlotCount) return;
        TouchControlOverride ov = layout_overrides_.slots[idx];
        if (!ov.customized) return;
        ov.clamp_for(slot);
        dst.has_pos = ov.has_pos ? 1 : 0;
        dst.pos[0]  = ov.nx;
        dst.pos[1]  = ov.ny;
        dst.scale   = ov.scale;
        dst.opacity = ov.opacity;
    };

    copy_slot(TouchControlSlot::MoveStick, ctx_.overrides.sticks[0]);
    copy_slot(TouchControlSlot::RightStick, ctx_.overrides.sticks[1]);

    for (int i = 0; i < ctx_.layout.num_buttons && i < TC_MAX_BUTTONS; ++i) {
        const TouchControlSlot slot = button_slot_for_index(i);
        const tc_button_cfg_t& b = ctx_.layout.buttons[i];
        if (parkour_mode_ && b.shape == TC_SHAPE_RRECT && (b.action == TC_ACTION_JUMP || b.action == TC_ACTION_USE)) continue;
        if (slot != TouchControlSlot::Count) {
            copy_slot(slot, ctx_.overrides.buttons[i]);
        }
    }
}

void TouchInputAdapter::refresh_layout(bool hard_reset) {
    tc_layout_t l{};
    build_layout(l);
    if (hard_reset || l.preset != ctx_.layout.preset) {
        tc_set_layout(&ctx_, &l);
    } else {
        ctx_.layout = l;
    }
    apply_overrides_to_ctx();
    tc_rebuild(&ctx_);
}

void TouchInputAdapter::apply_settings() {
    tc_settings_t s{};
    tc_settings_defaults(&s);
    s.scale       = scale_;
    s.opacity     = opacity_;
    s.left_handed = left_handed_ ? 1 : 0;
    s.safe_left   = safe_[0];
    s.safe_right  = safe_[1];
    s.safe_top    = safe_[2];
    s.safe_bottom = safe_[3];
    tc_set_settings(&ctx_, &s);
}

void TouchInputAdapter::set_viewport(float width_px, float height_px) {
    const float w = std::max(1.0f, width_px);
    const float h = std::max(1.0f, height_px);
    if (std::fabs(w - vp_w_) > 0.5f || std::fabs(h - vp_h_) > 0.5f) {
        vp_w_ = w;
        vp_h_ = h;
        tc_set_screen(&ctx_, w, h);
        refresh_layout(false);
    }
}

void TouchInputAdapter::set_display_scale(float scale) {
    const float clamped = std::clamp(std::isfinite(scale) ? scale : 1.0f, 1.0f, 4.0f);
    if (std::fabs(clamped - display_scale_) > 0.01f) {
        display_scale_ = clamped;
        refresh_layout(false);
    }
}

void TouchInputAdapter::set_safe_area(float l, float r, float t, float b) {
    const float v[4] = {l, r, t, b};
    bool changed = false;
    for (int i = 0; i < 4; ++i) {
        const float c = std::clamp(std::isfinite(v[i]) ? v[i] : 0.0f, 0.0f, 0.25f);
        if (std::fabs(c - safe_[i]) > 1e-4f) {
            safe_[i] = c;
            changed  = true;
        }
    }
    if (changed) {
        apply_settings();
        if (rope_mode_ || gear_mode_ || parkour_mode_ || wall_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::set_pogo_mode(bool active, bool fpv_available, bool crown) {
    if (pogo_mode_ == active && fpv_available_ == fpv_available && crown_==crown) return;
    crown_=crown;
    pogo_mode_ = active;
    fpv_available_ = fpv_available;
    refresh_layout(true);
}

void TouchInputAdapter::set_parkour_mode(bool active, bool result) {
    if (parkour_mode_ == active && parkour_result_ == result) return;
    const bool switched = parkour_mode_ != active;
    parkour_mode_   = active;
    parkour_result_ = result;
    refresh_layout(switched); // The move thumb may stay down through a restart
}

void TouchInputAdapter::set_fpv_mode(bool fpv_mode) {
    if (fpv_mode_ != fpv_mode) {
        fpv_mode_ = fpv_mode;
        refresh_layout(true); // Preset switch: release fingers & reset throttle to idle
    }
}

void TouchInputAdapter::set_rope_mode(bool active) {
    if (rope_mode_ != active) {
        rope_mode_ = active;
        refresh_layout(true);
    }
}

void TouchInputAdapter::set_wall_ride_mode(bool active) {
    if (wall_mode_ != active) {
        wall_mode_ = active;
        refresh_layout(true);
    }
}

void TouchInputAdapter::set_gear_mode(bool active, bool left_on, bool right_on, bool automatic, bool training, bool kick) {
    const bool changed = gear_mode_ != active || (active && gear_slash_ != training);
    if (automatic) left_on = right_on = false; // No buttons to label
    if (!changed && hook_on_[0] == left_on && hook_on_[1] == right_on && gear_auto_ == automatic && gear_kick_ == kick) return;
    gear_auto_  = automatic;
    gear_slash_ = training;
    gear_kick_  = kick;
    gear_mode_  = active;
    hook_on_[0] = left_on;
    hook_on_[1] = right_on;
    if (active || changed) refresh_layout(changed);
}

void TouchInputAdapter::set_ui_open(bool ui_open) {
    if (ui_open_ != ui_open) {
        ui_open_ = ui_open;
        if (ui_open_) tc_reset_all(&ctx_);
        clear_crouch_toggle();
        refresh_layout(false); // Menu <-> Close label
    }
}

void TouchInputAdapter::set_overlay_open(bool overlay_open) {
    if (overlay_open_ != overlay_open) {
        overlay_open_ = overlay_open;
        if (overlay_open_) tc_reset_all(&ctx_);
        refresh_layout(false);
    }
}

void TouchInputAdapter::set_layout_edit_mode(bool edit_mode) {
    if (layout_edit_mode_ != edit_mode) {
        layout_edit_mode_ = edit_mode;
        tc_reset_all(&ctx_);
        refresh_layout(false);
    }
}

void TouchInputAdapter::set_hud_expanded(bool expanded) {
    if (hud_expanded_ != expanded) {
        hud_expanded_ = expanded;
        refresh_layout(false); // Cosmetic rebuild: HUD + <-> HUD - without releasing held fingers
    }
}

void TouchInputAdapter::set_weapon_label(const char* short_name) {
    char next_lbl[TC_LABEL_LEN];
    std::snprintf(next_lbl, sizeof(next_lbl), "Wpn: %s", (short_name && short_name[0]) ? short_name : "Auto");
    if (std::strcmp(weapon_label_, next_lbl) != 0) {
        std::snprintf(weapon_label_, sizeof(weapon_label_), "%s", next_lbl);
        refresh_layout(false); // Cosmetic rebuild: fingers stay down
    }
}

void TouchInputAdapter::set_gyro_pill(bool visible, bool active, const char* label) {
    char next_lbl[TC_LABEL_LEN];
    std::snprintf(next_lbl, sizeof(next_lbl), "%s", (label && label[0]) ? label : "Gyro");
    const bool changed = (show_gyro_pill_ != visible) || (gyro_pill_active_ != active) ||
                         (std::strcmp(gyro_pill_label_, next_lbl) != 0);
    if (changed) {
        show_gyro_pill_   = visible;
        gyro_pill_active_ = active;
        std::snprintf(gyro_pill_label_, sizeof(gyro_pill_label_), "%s", next_lbl);
        if (!fpv_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::set_reload_available(bool available) {
    if (reload_available_ != available) {
        reload_available_ = available;
        refresh_layout(false);
    }
}

void TouchInputAdapter::set_grenades(bool usable, const char* label, bool set_off) {
    char next[TC_LABEL_LEN];
    std::snprintf(next, sizeof(next), "%s", label && label[0] ? label : "Throw");
    if (usable == throw_available_ && set_off == set_off_available_ && std::strcmp(next, throw_label_) == 0) return;
    throw_available_ = usable;
    set_off_available_ = set_off;
    std::snprintf(throw_label_, sizeof(throw_label_), "%s", next);
    if (!fpv_mode_) refresh_layout(false);
}

void TouchInputAdapter::set_dash_available(bool available) {
    if (dash_available_ != available) {
        dash_available_ = available;
        if (!fpv_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::set_grapple_available(bool available) {
    if (grapple_available_ != available) {
        grapple_available_ = available;
        if (!fpv_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::set_grapple_label(const char* text) {
    char next[TC_LABEL_LEN];
    std::snprintf(next, sizeof(next), "%s", text && text[0] ? text : "Grapple");
    if (std::strcmp(grapple_label_, next) == 0) return;
    std::snprintf(grapple_label_, sizeof(grapple_label_), "%s", next);
    if (!fpv_mode_) refresh_layout(false);
}

void TouchInputAdapter::set_release_to_fire(bool enable) {
    if (release_to_fire_ != enable) {
        release_to_fire_ = enable;
        if (!fpv_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::set_release_to_fire_weapon(bool weapon_uses_release) {
    if (release_to_fire_weapon_ != weapon_uses_release) {
        release_to_fire_weapon_ = weapon_uses_release;
        if (!fpv_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::cancel_armed_fire() {
    tc_cancel_action(&ctx_, TC_ACTION_FIRE);
}

void TouchInputAdapter::set_ads_toggle(bool toggle) {
    if (ads_toggle_ != toggle) {
        ads_toggle_ = toggle;
        if (!toggle) tc_action_set_toggle(&ctx_, TC_ACTION_ALT_FIRE, 0);
        if (!fpv_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::clear_ads_toggle() {
    tc_action_set_toggle(&ctx_, TC_ACTION_ALT_FIRE, 0);
}

void TouchInputAdapter::set_crouch_toggle(bool toggle) {
    if (crouch_toggle_ != toggle) {
        crouch_toggle_ = toggle;
        clear_crouch_toggle();
        if (!fpv_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::clear_crouch_toggle() {
    crouch_cleared_ = true;
    tc_action_set_toggle(&ctx_, TC_ACTION_CROUCH, 0);
}

void TouchInputAdapter::set_fire_drag_aim(bool enable) {
    if (fire_drag_aim_ != enable) {
        fire_drag_aim_ = enable;
        if (!fpv_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::set_one_tap_ads_fire(bool enable) {
    if (one_tap_ads_fire_ != enable) {
        one_tap_ads_fire_ = enable;
        if (!fpv_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::set_left_fire_button(bool enable) {
    if (left_fire_button_ != enable) {
        left_fire_button_ = enable;
        if (!fpv_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::set_floating_stick(bool floating) {
    if (floating_stick_ != floating) {
        floating_stick_ = floating;
        if (!fpv_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::set_fps_preset(TouchFpsPreset preset) {
    const int p = std::clamp(static_cast<int>(preset), 0, static_cast<int>(TouchFpsPreset::Count) - 1);
    const TouchFpsPreset np = static_cast<TouchFpsPreset>(p);
    if (np != fps_preset_) {
        fps_preset_ = np;
        if (!fpv_mode_) refresh_layout(true);
    }
}

void TouchInputAdapter::set_look_sensitivity(float deg) {
    const float c = std::clamp(std::isfinite(deg) ? deg : kDefaultLookSensDeg, kMinLookSensDeg, kMaxLookSensDeg);
    if (std::fabs(c - look_sens_deg_) > 1e-3f) {
        look_sens_deg_ = c;
        refresh_layout(false);
    }
}

void TouchInputAdapter::set_look_accel(const TouchLookAccel& accel) {
    TouchLookAccel c = accel;
    c.clamp();
    const TouchLookAccel& o = look_accel_;
    const bool same = c.enabled == o.enabled && c.edge_turn == o.edge_turn && c.threshold == o.threshold &&
                      c.amount == o.amount && c.exponent == o.exponent && c.max_mult == o.max_mult &&
                      c.vertical == o.vertical && c.edge_rate_deg == o.edge_rate_deg;
    if (!same) {
        look_accel_ = c;
        refresh_layout(false); // Cosmetic rebuild: fingers stay down
    }
}

void TouchInputAdapter::set_controls_scale(float scale) {
    const float c = std::clamp(std::isfinite(scale) ? scale : 1.0f, 0.7f, 1.5f);
    if (std::fabs(c - scale_) > 1e-4f) {
        scale_ = c;
        apply_settings();
        refresh_layout(false); // Re-apply the 48dp floor relative to the new scale
    }
}

void TouchInputAdapter::set_opacity(float opacity) {
    const float c = std::clamp(std::isfinite(opacity) ? opacity : 0.75f, 0.25f, 1.0f);
    if (std::fabs(c - opacity_) > 1e-4f) {
        opacity_ = c;
        apply_settings();
    }
}

void TouchInputAdapter::set_left_handed(bool mirror) {
    if (mirror != left_handed_) {
        left_handed_ = mirror;
        apply_settings();
        if (rope_mode_ || gear_mode_ || wall_mode_) refresh_layout(false);
    }
}

void TouchInputAdapter::set_layout_overrides(const TouchLayoutOverrides& overrides) {
    layout_overrides_ = overrides;
    for (int i = 0; i < kTouchControlSlotCount; ++i) {
        layout_overrides_.slots[i].clamp_for(static_cast<TouchControlSlot>(i));
    }
    apply_overrides_to_ctx();
    tc_rebuild(&ctx_);
}

void TouchInputAdapter::set_control_override(TouchControlSlot slot, const TouchControlOverride& ov) {
    const int idx = static_cast<int>(slot);
    if (idx < 0 || idx >= kTouchControlSlotCount) return;
    TouchControlOverride clamped = ov;
    clamped.customized = true;
    clamped.clamp_for(slot);
    layout_overrides_.slots[idx] = clamped;
    apply_overrides_to_ctx();
    tc_rebuild(&ctx_);
}

void TouchInputAdapter::reset_control_override(TouchControlSlot slot) {
    layout_overrides_.reset_slot(slot);
    apply_overrides_to_ctx();
    tc_rebuild(&ctx_);
}

void TouchInputAdapter::reset_all_control_overrides() {
    layout_overrides_.reset_all();
    apply_overrides_to_ctx();
    tc_rebuild(&ctx_);
}

bool TouchInputAdapter::hit_test_slot(float nx, float ny, TouchControlSlot& out_slot) const {
    int is_stick = 0;
    int idx      = -1;
    if (!tc_hit_test_control(&ctx_, nx, ny, &is_stick, &idx)) {
        return false;
    }
    if (is_stick) {
        out_slot = (idx == 0) ? TouchControlSlot::MoveStick : TouchControlSlot::RightStick;
        return true;
    }
    const TouchControlSlot s = button_slot_for_index(idx);
    if (s == TouchControlSlot::Count) return false;
    out_slot = s;
    return true;
}

bool TouchInputAdapter::slot_screen_center(TouchControlSlot slot, float& out_nx, float& out_ny) const {
    if (slot == TouchControlSlot::MoveStick && ctx_.eff.sticks[0].enabled) {
        out_nx = ctx_.eff.sticks[0].center[0];
        out_ny = ctx_.eff.sticks[0].center[1];
        return true;
    }
    if (slot == TouchControlSlot::RightStick && ctx_.eff.sticks[1].enabled) {
        out_nx = ctx_.eff.sticks[1].center[0];
        out_ny = ctx_.eff.sticks[1].center[1];
        return true;
    }
    for (int i = 0; i < ctx_.eff.num_buttons && i < TC_MAX_BUTTONS; ++i) {
        if (ctx_.eff.buttons[i].enabled && button_slot_for_index(i) == slot) {
            out_nx = ctx_.eff.buttons[i].pos[0];
            out_ny = ctx_.eff.buttons[i].pos[1];
            return true;
        }
    }
    return false;
}

bool TouchInputAdapter::slot_is_auto_hidden(TouchControlSlot slot) const {
    if (slot == TouchControlSlot::Dash) return !dash_available_;
    if (slot == TouchControlSlot::Reload) return !reload_available_;
    if (slot == TouchControlSlot::Grapple) return !grapple_available_;
    if (slot == TouchControlSlot::Throw) return !throw_available_;
    if (slot == TouchControlSlot::SetOff) return !set_off_available_;
    if (slot == TouchControlSlot::Gyro) return !show_gyro_pill_;
    return false;
}

TouchControlSlot TouchInputAdapter::draw_item_slot(const tc_draw_item_t& item) const {
    if (item.kind == TC_DRAW_STICK_BASE || item.kind == TC_DRAW_STICK_RING || item.kind == TC_DRAW_STICK_KNOB) {
        if (item.index == 0) return TouchControlSlot::MoveStick;
        if (item.index == 1) return TouchControlSlot::RightStick;
        return TouchControlSlot::Count;
    }
    if (item.kind == TC_DRAW_BUTTON) {
        return button_slot_for_index(item.index);
    }
    return TouchControlSlot::Count;
}

bool TouchInputAdapter::gate_allows_action(tc_action_t a) const {
    if (overlay_open_) return a == TC_ACTION_MENU;
    if (ui_open_) return is_utility_action(a);
    return true;
}

tc_action_t TouchInputAdapter::button_action_at(float nx, float ny) const {
    for (int i = 0; i < ctx_.eff.num_buttons; ++i) {
        if (tc_button_hit(&ctx_, i, nx, ny)) return ctx_.eff.buttons[i].action;
    }
    return TC_ACTION_NONE;
}

bool TouchInputAdapter::on_finger_down(int64_t finger_id, float nx, float ny) {
    if (layout_edit_mode_) return false;
    if (ui_open_ || overlay_open_) {
        // Pills-only gate: every other touch goes untouched to ImGui / libfpv overlay
        const tc_action_t a = button_action_at(nx, ny);
        if (a == TC_ACTION_NONE || !gate_allows_action(a)) return false;
    }
    return tc_touch(&ctx_, TC_TOUCH_DOWN, finger_id, nx, ny) != TC_CLAIM_NONE;
}

void TouchInputAdapter::on_finger_motion(int64_t finger_id, float nx, float ny, float, float) {
    if (layout_edit_mode_) return;
    tc_touch(&ctx_, TC_TOUCH_MOVE, finger_id, nx, ny);
}

void TouchInputAdapter::on_finger_up(int64_t finger_id, float nx, float ny) {
    if (layout_edit_mode_) return;
    tc_touch(&ctx_, TC_TOUCH_UP, finger_id, nx, ny);
}

void TouchInputAdapter::on_finger_up(int64_t finger_id) {
    if (layout_edit_mode_) return;
    // Release in place (no final position available)
    for (const auto& p : ctx_.pointers) {
        if (p.used && p.id == finger_id) {
            tc_touch(&ctx_, TC_TOUCH_UP, finger_id, p.x, p.y);
            return;
        }
    }
}

void TouchInputAdapter::on_finger_cancel(int64_t finger_id) {
    if (layout_edit_mode_) return;
    tc_touch(&ctx_, TC_TOUCH_CANCEL, finger_id, 0.0f, 0.0f);
}

void TouchInputAdapter::clear_all() {
    tc_reset_all(&ctx_);
    clear_crouch_toggle();
}

void TouchInputAdapter::reset_latched() {
    tc_reset_all(&ctx_);
    tc_reset_latched(&ctx_);
}

int TouchInputAdapter::active_finger_count() const {
    int n = 0;
    for (const auto& p : ctx_.pointers) {
        if (p.used) ++n;
    }
    return n;
}

TouchFrameOutput TouchInputAdapter::sample_and_consume(float dt_sec) {
    TouchFrameOutput out{};
    if (layout_edit_mode_) {
        return out;
    }
    const tc_output_t* o = tc_update(&ctx_, dt_sec);
    if (!o) return out;

    out.toggle_menu_pressed = o->just_pressed[TC_ACTION_MENU] != 0;
    out.toggle_mode_pressed = o->just_pressed[TC_ACTION_MODE_SWITCH] != 0;
    out.reset_pressed       = o->just_pressed[TC_ACTION_RESET] != 0;

    // Gameplay is silent while the Tuning Panel / libfpv overlay owns the screen
    if (ui_open_ || overlay_open_) return out;

    out.toggle_hud_pressed = o->just_pressed[TC_ACTION_HUD_TOGGLE] != 0;

    if (!fpv_mode_) {
        out.move_x      = o->stick[0].x;
        out.move_y      = o->stick[0].y;
        out.look_dx_deg = o->look_dx * kRad2Deg;
        out.look_dy_deg = o->look_dy * kRad2Deg;
        out.look_active = o->look_active != 0;
        out.look_edge   = o->look_edge;
        out.look_gain   = o->look_gain;
        out.look_speed  = o->look_speed;
        last_look_gain_  = out.look_gain;
        last_look_speed_ = out.look_speed;

        out.jump_held   = o->held[TC_ACTION_JUMP] != 0;
        out.crouch_held = o->held[TC_ACTION_CROUCH] != 0;
        out.sprint_held = o->held[TC_ACTION_SPRINT] != 0;
        out.fire_held   = o->held[TC_ACTION_FIRE] != 0;
        out.fire_armed  = o->armed[TC_ACTION_FIRE] != 0;
        out.ads_held    = o->held[TC_ACTION_ALT_FIRE] != 0;
        out.gyro_held   = o->held[TC_ACTION_GYRO_TOGGLE] != 0;

        out.jump_pressed        = o->just_pressed[TC_ACTION_JUMP] != 0;
        out.crouch_pressed      = o->just_pressed[TC_ACTION_CROUCH] != 0;
        out.crouch_tapped_off   = crouch_toggle_ && !crouch_cleared_ && o->just_released[TC_ACTION_CROUCH] != 0;
        crouch_cleared_         = false;
        out.dash_pressed        = o->just_pressed[kTouchActionDash] != 0;
        out.grapple_held        = o->held[kTouchActionGrapple] != 0;
        out.grapple_pressed     = o->just_pressed[kTouchActionGrapple] != 0;
        out.fire_pressed        = o->just_pressed[TC_ACTION_FIRE] != 0;
        out.ads_pressed         = o->just_pressed[TC_ACTION_ALT_FIRE] != 0;
        out.gyro_pressed        = o->just_pressed[TC_ACTION_GYRO_TOGGLE] != 0;
        if (pogo_mode_) {
            out.lock_held = o->held[TC_ACTION_WEAPON_NEXT] || o->just_pressed[TC_ACTION_WEAPON_NEXT];
        } else {
            out.weapon_next_pressed = o->just_pressed[TC_ACTION_WEAPON_NEXT] != 0;
            out.reload_pressed      = !gear_mode_ && !rope_mode_ && o->just_pressed[TC_ACTION_RELOAD] != 0;
        }
        out.throw_held          = throw_available_ && o->held[TC_ACTION_ARM] != 0;
        out.throw_pressed       = throw_available_ && o->just_pressed[TC_ACTION_ARM] != 0;
        out.set_off_pressed     = o->just_pressed[TC_ACTION_FLIGHT_MODE] != 0;
        out.weapon_prev_pressed = !gear_mode_ && o->just_pressed[TC_ACTION_WEAPON_PREV] != 0;
        out.slash_held          = gear_mode_ && (o->held[kTouchActionSlash] != 0 || o->just_pressed[kTouchActionSlash] != 0);
        out.view_pressed        = (rope_mode_ || gear_mode_ || wall_mode_) && o->just_pressed[kTouchActionFpvCam] != 0;
        out.hooks_both_held     = gear_mode_ && o->held[kTouchActionHookBoth] != 0;
        out.gear_auto_pressed   = gear_mode_ && o->just_pressed[kTouchActionGearAuto] != 0;
    } else {
        out.fpv_throttle = o->stick[0].y;
        out.fpv_yaw      = o->stick[0].x;
        out.fpv_pitch    = o->stick[1].y;
        out.fpv_roll     = o->stick[1].x;
        out.fpv_sticks_active = o->stick[0].active || o->stick[1].active;

        out.fpv_arm_pressed         = o->just_pressed[TC_ACTION_ARM] != 0;
        out.fpv_flight_mode_pressed = o->just_pressed[TC_ACTION_FLIGHT_MODE] != 0;
        out.fpv_cam_pressed         = o->just_pressed[kTouchActionFpvCam] != 0;
    }

    out.any_gameplay_touch = o->active_pointers > 0 || std::fabs(out.look_dx_deg) > 1e-5f ||
                             std::fabs(out.look_dy_deg) > 1e-5f;
    return out;
}

int TouchInputAdapter::build_draw_list(tc_draw_list_t* out) const {
    if (!out) return 0;
    tc_draw_list_t all{};
    tc_build_draw_list(&ctx_, &all);
    out->count = 0;
    const bool gated = !layout_edit_mode_ && (ui_open_ || overlay_open_);
    for (int i = 0; i < all.count; ++i) {
        const tc_draw_item_t& it = all.items[i];
        if (gated && (it.kind != TC_DRAW_BUTTON || !gate_allows_action(it.action))) continue;
        tc_draw_item_t& added = out->items[out->count++];
        added = it;
        if (it.kind == TC_DRAW_BUTTON && it.action == TC_ACTION_CROUCH && !layout_edit_mode_ &&
            tc_action_get_toggle(&ctx_, TC_ACTION_CROUCH)) {
            std::snprintf(added.label, sizeof(added.label), "Stand"); // crouch is latched: the next tap stands up
        }
    }
    return out->count;
}

std::vector<HudBox> TouchInputAdapter::control_boxes() const {
    tc_draw_list_t all{};
    tc_build_draw_list(&ctx_, &all);
    std::vector<HudBox> out;
    for (int i = 0; i < all.count; ++i) {
        const tc_draw_item_t& it = all.items[i];
        if (it.kind == TC_DRAW_BUTTON || it.kind == TC_DRAW_STICK_BASE) out.push_back({it.px - it.prx, it.py - it.pry, it.px + it.prx, it.py + it.pry});
    }
    return out;
}

float TouchInputAdapter::top_pills_bottom_y() const {
    tc_draw_list_t all{};
    tc_build_draw_list(&ctx_, &all);
    float bottom = 0.0f;
    for (int i = 0; i < all.count; ++i) {
        const tc_draw_item_t& it = all.items[i];
        if (it.kind == TC_DRAW_BUTTON && it.py < vp_h_ * 0.5f &&
            (is_top_bar_action(it.action) || it.action == TC_ACTION_GYRO_TOGGLE ||
             (fpv_mode_ && (it.action == TC_ACTION_ARM || it.action == TC_ACTION_FLIGHT_MODE)) || it.action == kTouchActionFpvCam)) {
            bottom = std::max(bottom, it.py + it.pry);
        }
    }
    return bottom;
}

float TouchInputAdapter::top_pills_left_x() const {
    tc_draw_list_t all{};
    tc_build_draw_list(&ctx_, &all);
    float left = vp_w_;
    for (int i = 0; i < all.count; ++i) {
        const tc_draw_item_t& it = all.items[i];
        if (it.kind == TC_DRAW_BUTTON && is_top_bar_action(it.action)) {
            left = std::min(left, it.px - it.prx);
        }
    }
    return left;
}

float TouchInputAdapter::top_pills_right_x() const {
    tc_draw_list_t all{};
    tc_build_draw_list(&ctx_, &all);
    float right = 0.0f;
    for (int i = 0; i < all.count; ++i) {
        const tc_draw_item_t& it = all.items[i];
        if (it.kind == TC_DRAW_BUTTON && is_top_bar_action(it.action)) {
            right = std::max(right, it.px + it.prx);
        }
    }
    return right;
}

} // namespace sb
