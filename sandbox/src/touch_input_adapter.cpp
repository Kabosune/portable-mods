#include "touch_input_adapter.h"

#include <algorithm>
#include <cmath>

namespace sb {

void TouchInputAdapter::set_viewport(float width_px, float height_px) {
    const float w = std::max(1.0f, width_px);
    const float h = std::max(1.0f, height_px);
    if (std::fabs(w - vp_w_) > 0.5f || std::fabs(h - vp_h_) > 0.5f) {
        vp_w_ = w;
        vp_h_ = h;
        layout_dirty_ = true;
    }
}

void TouchInputAdapter::set_display_scale(float scale) {
    const float clamped = std::clamp(scale, 1.0f, 4.0f);
    if (std::fabs(clamped - display_scale_) > 0.01f) {
        display_scale_ = clamped;
        layout_dirty_ = true;
    }
}

float TouchInputAdapter::top_pills_bottom_y() const {
    rebuild_layout();
    float bottom = 0.0f;
    for (const auto& p : cached_layout_.top_pills) {
        bottom = std::max(bottom, p.cy + p.half_h);
    }
    return bottom;
}

void TouchInputAdapter::set_fpv_mode(bool fpv_mode) {
    if (fpv_mode_ != fpv_mode) {
        fpv_mode_ = fpv_mode;
        clear_all();
        layout_dirty_ = true;
    }
}

void TouchInputAdapter::set_ui_open(bool ui_open) {
    if (ui_open_ != ui_open) {
        ui_open_ = ui_open;
        if (ui_open_) {
            clear_all();
        }
        layout_dirty_ = true;
    }
}

void TouchInputAdapter::set_look_sensitivity(float deg_per_screen_width) {
    look_sens_deg_per_screen_ = std::clamp(deg_per_screen_width, 60.0f, 540.0f);
}

void TouchInputAdapter::clear_all() {
    for (auto& f : fingers_) {
        f = {};
    }
    look_dx_deg_accum_ = 0.0f;
    look_dy_deg_accum_ = 0.0f;
    pending_press_.fill(false);
}

int TouchInputAdapter::active_finger_count() const {
    int count = 0;
    for (const auto& f : fingers_) {
        if (f.in_use) count++;
    }
    return count;
}

int TouchInputAdapter::find_finger(int64_t id) const {
    for (int i = 0; i < kMaxFingers; ++i) {
        if (fingers_[i].in_use && fingers_[i].id == id) return i;
    }
    return -1;
}

int TouchInputAdapter::alloc_finger() {
    for (int i = 0; i < kMaxFingers; ++i) {
        if (!fingers_[i].in_use) return i;
    }
    return -1;
}

bool TouchInputAdapter::has_role(FingerRole role) const {
    for (const auto& f : fingers_) {
        if (f.in_use && f.role == role) return true;
    }
    return false;
}

bool TouchInputAdapter::hit_test_button(const TouchButtonVisual& b, float px, float py) const {
    if (b.is_pill) {
        return std::fabs(px - b.cx) <= b.half_w && std::fabs(py - b.cy) <= b.half_h;
    }
    const float dx = px - b.cx;
    const float dy = py - b.cy;
    return (dx * dx + dy * dy) <= (b.radius * b.radius);
}

void TouchInputAdapter::rebuild_layout() const {
    if (!layout_dirty_) return;
    layout_dirty_ = false;

    cached_layout_ = {};
    const float min_dim = std::min(vp_w_, vp_h_);
    const float dp      = std::clamp(display_scale_, 1.0f, 4.0f);
    const float margin  = std::clamp(min_dim * 0.038f, 12.0f * dp, 24.0f * dp);

    // Top-right always-reachable utility pills (density-independent >= 48dp touch height)
    const float pill_h  = std::min(min_dim * 0.145f, std::clamp(min_dim * 0.095f, 48.0f * dp, 56.0f * dp));
    const float pill_w  = std::min(vp_w_ * 0.155f,   std::clamp(min_dim * 0.210f, 76.0f * dp, 112.0f * dp));
    const float pill_sp = std::clamp(min_dim * 0.018f, 8.0f * dp, 14.0f * dp);
    const float pill_y  = margin + pill_h * 0.5f;

    float rx = vp_w_ - margin - pill_w * 0.5f;
    {
        TouchButtonVisual b{};
        b.id      = TouchButtonId::ToggleMenu;
        b.cx      = rx;
        b.cy      = pill_y;
        b.is_pill = true;
        b.half_w  = pill_w * 0.5f;
        b.half_h  = pill_h * 0.5f;
        b.accent  = true;
        b.label   = ui_open_ ? "CLOSE" : "MENU";
        cached_layout_.top_pills.push_back(b);
    }
    rx -= (pill_w + pill_sp);
    {
        TouchButtonVisual b{};
        b.id      = TouchButtonId::ToggleMode;
        b.cx      = rx;
        b.cy      = pill_y;
        b.is_pill = true;
        b.half_w  = pill_w * 0.5f;
        b.half_h  = pill_h * 0.5f;
        b.label   = fpv_mode_ ? "FPS" : "FPV";
        cached_layout_.top_pills.push_back(b);
    }
    rx -= (pill_w + pill_sp);
    {
        TouchButtonVisual b{};
        b.id      = TouchButtonId::Reset;
        b.cx      = rx;
        b.cy      = pill_y;
        b.is_pill = true;
        b.half_w  = pill_w * 0.5f;
        b.half_h  = pill_h * 0.5f;
        b.label   = "RESET";
        cached_layout_.top_pills.push_back(b);
    }

    // Left virtual stick (Move in FPS, Throttle/Yaw in FPV)
    const float stick_r = std::min(min_dim * 0.20f, std::clamp(min_dim * 0.165f, 56.0f * dp, 96.0f * dp));
    cached_layout_.left_stick.visible  = !ui_open_;
    cached_layout_.left_stick.center_x = margin + stick_r * 1.18f;
    cached_layout_.left_stick.center_y = vp_h_ - margin - stick_r * 1.12f;
    cached_layout_.left_stick.knob_x   = cached_layout_.left_stick.center_x;
    cached_layout_.left_stick.knob_y   = cached_layout_.left_stick.center_y;
    cached_layout_.left_stick.radius   = stick_r;
    cached_layout_.left_stick.label    = fpv_mode_ ? "THR / YAW" : "MOVE";

    // Right virtual stick (shown in FPV mode for Mode-2 Roll/Pitch)
    cached_layout_.right_stick.visible  = !ui_open_ && fpv_mode_;
    cached_layout_.right_stick.center_x = vp_w_ - margin - stick_r * 1.18f;
    cached_layout_.right_stick.center_y = vp_h_ - margin - stick_r * 1.12f;
    cached_layout_.right_stick.knob_x   = cached_layout_.right_stick.center_x;
    cached_layout_.right_stick.knob_y   = cached_layout_.right_stick.center_y;
    cached_layout_.right_stick.radius   = stick_r;
    cached_layout_.right_stick.label    = "PIT / ROL";

    if (ui_open_) return;

    // Circular action buttons sized in dp (>= 48dp diameter for secondary, >= 64dp for primary FIRE)
    const float btn_lg = std::min(min_dim * 0.125f, std::clamp(min_dim * 0.105f, 32.0f * dp, 56.0f * dp));
    const float btn_sm = std::min(min_dim * 0.095f, std::clamp(min_dim * 0.082f, 24.0f * dp, 44.0f * dp));

    if (!fpv_mode_) {
        // FPS thumb action cluster (bottom-right ergonomic arc)
        const float fire_cx = vp_w_ - margin - btn_lg * 1.15f;
        const float fire_cy = vp_h_ - margin - btn_lg * 2.25f;

        auto add_btn = [&](TouchButtonId id, float cx, float cy, float r, const char* label, bool accent = false) {
            TouchButtonVisual b{};
            b.id     = id;
            b.cx     = cx;
            b.cy     = cy;
            b.radius = r;
            b.accent = accent;
            b.label  = label;
            cached_layout_.buttons.push_back(b);
        };

        add_btn(TouchButtonId::Fire,   fire_cx,               fire_cy,                 btn_lg, "FIRE", true);
        add_btn(TouchButtonId::Jump,   fire_cx - btn_lg * 2.1f, fire_cy + btn_lg * 1.05f, btn_sm, "JUMP");
        add_btn(TouchButtonId::Crouch, fire_cx - btn_lg * 0.35f, fire_cy + btn_lg * 1.80f, btn_sm, "SLIDE");
        add_btn(TouchButtonId::Ads,    fire_cx - btn_lg * 2.25f, fire_cy - btn_lg * 0.70f, btn_sm, "ADS");
        add_btn(TouchButtonId::Dash,   fire_cx - btn_lg * 0.55f, fire_cy - btn_lg * 1.90f, btn_sm, "DASH");
    } else {
        // FPV quick buttons positioned cleanly above the right gimbal
        const float arm_cx = cached_layout_.right_stick.center_x - stick_r * 0.25f;
        const float arm_cy = cached_layout_.right_stick.center_y - stick_r * 1.68f;

        TouchButtonVisual arm{};
        arm.id     = TouchButtonId::FpvArm;
        arm.cx     = arm_cx;
        arm.cy     = arm_cy;
        arm.radius = btn_sm;
        arm.accent = true;
        arm.label  = "ARM";
        cached_layout_.buttons.push_back(arm);

        TouchButtonVisual cam{};
        cam.id     = TouchButtonId::FpvCam;
        cam.cx     = arm_cx - btn_sm * 2.35f;
        cam.cy     = arm_cy;
        cam.radius = btn_sm;
        cam.label  = "CAM";
        cached_layout_.buttons.push_back(cam);
    }
}

bool TouchInputAdapter::on_finger_down(int64_t finger_id, float nx, float ny) {
    rebuild_layout();

    const float px = std::clamp(nx, 0.0f, 1.0f) * vp_w_;
    const float py = std::clamp(ny, 0.0f, 1.0f) * vp_h_;

    // Always allow tapping the top-right utility pills (Menu/Close, FPS/FPV, Reset)
    for (const auto& pill : cached_layout_.top_pills) {
        if (hit_test_button(pill, px, py)) {
            const int idx = alloc_finger();
            if (idx >= 0) {
                fingers_[idx].in_use    = true;
                fingers_[idx].id        = finger_id;
                fingers_[idx].role      = FingerRole::Button;
                fingers_[idx].button_id = pill.id;
                fingers_[idx].origin_x  = px;
                fingers_[idx].origin_y  = py;
                fingers_[idx].current_x = px;
                fingers_[idx].current_y = py;
            }
            pending_press_[static_cast<size_t>(pill.id)] = true;
            return true;
        }
    }

    // When the Dear ImGui settings panel is open, do not claim gameplay touches
    if (ui_open_) {
        return false;
    }

    const int slot = alloc_finger();
    if (slot < 0) return false;

    // 1. Check action buttons first (so buttons take priority over look drag pad)
    for (const auto& btn : cached_layout_.buttons) {
        if (hit_test_button(btn, px, py)) {
            fingers_[slot].in_use    = true;
            fingers_[slot].id        = finger_id;
            fingers_[slot].role      = FingerRole::Button;
            fingers_[slot].button_id = btn.id;
            fingers_[slot].origin_x  = px;
            fingers_[slot].origin_y  = py;
            fingers_[slot].current_x = px;
            fingers_[slot].current_y = py;
            pending_press_[static_cast<size_t>(btn.id)] = true;
            return true;
        }
    }

    // 2. Left half -> Left virtual stick (floating anchor within bottom-left zone, or centered on home ring)
    if (nx < 0.45f && !has_role(FingerRole::LeftStick)) {
        const auto& ls = cached_layout_.left_stick;
        const float dist = std::hypot(px - ls.center_x, py - ls.center_y);
        fingers_[slot].in_use = true;
        fingers_[slot].id     = finger_id;
        fingers_[slot].role   = FingerRole::LeftStick;
        // If finger starts inside the drawn ring, use the ring center; otherwise float the stick to the thumb!
        if (dist <= ls.radius * 1.15f) {
            fingers_[slot].origin_x = ls.center_x;
            fingers_[slot].origin_y = ls.center_y;
        } else {
            fingers_[slot].origin_x = px;
            fingers_[slot].origin_y = py;
        }
        fingers_[slot].current_x = px;
        fingers_[slot].current_y = py;
        return true;
    }

    // 3. Right half -> Look drag pad (FPS) or Right Mode-2 gimbal stick (FPV)
    if (!has_role(FingerRole::RightLookOrStick)) {
        const auto& rs = cached_layout_.right_stick;
        fingers_[slot].in_use = true;
        fingers_[slot].id     = finger_id;
        fingers_[slot].role   = FingerRole::RightLookOrStick;
        if (fpv_mode_) {
            const float dist = std::hypot(px - rs.center_x, py - rs.center_y);
            if (dist <= rs.radius * 1.15f) {
                fingers_[slot].origin_x = rs.center_x;
                fingers_[slot].origin_y = rs.center_y;
            } else {
                fingers_[slot].origin_x = px;
                fingers_[slot].origin_y = py;
            }
        } else {
            fingers_[slot].origin_x = px;
            fingers_[slot].origin_y = py;
        }
        fingers_[slot].current_x = px;
        fingers_[slot].current_y = py;
        return true;
    }

    return false;
}

void TouchInputAdapter::on_finger_motion(int64_t finger_id, float nx, float ny, float dx_norm, float dy_norm) {
    const int idx = find_finger(finger_id);
    if (idx < 0) return;

    const float px = std::clamp(nx, 0.0f, 1.0f) * vp_w_;
    const float py = std::clamp(ny, 0.0f, 1.0f) * vp_h_;
    const float prev_x = fingers_[idx].current_x;
    const float prev_y = fingers_[idx].current_y;
    fingers_[idx].current_x = px;
    fingers_[idx].current_y = py;

    if (fingers_[idx].role == FingerRole::RightLookOrStick && !fpv_mode_) {
        // Compute delta from normalized motion (fall back to pixel diff if dx/dy_norm are both 0)
        const float dx_px = (std::fabs(dx_norm) > 1e-6f || std::fabs(dy_norm) > 1e-6f)
            ? (dx_norm * vp_w_)
            : (px - prev_x);
        const float dy_px = (std::fabs(dx_norm) > 1e-6f || std::fabs(dy_norm) > 1e-6f)
            ? (dy_norm * vp_h_)
            : (py - prev_y);

        // Scale uniformly by screen width so horizontal & vertical look sensitivity feel 1:1
        const float deg_per_px = look_sens_deg_per_screen_ / std::max(1.0f, vp_w_);
        look_dx_deg_accum_ += dx_px * deg_per_px;
        look_dy_deg_accum_ -= dy_px * deg_per_px; // Screen Y is +down; pitch up is +Y
    }
}

void TouchInputAdapter::on_finger_up(int64_t finger_id) {
    const int idx = find_finger(finger_id);
    if (idx >= 0) {
        fingers_[idx] = {};
    }
}

void TouchInputAdapter::on_finger_cancel(int64_t finger_id) {
    on_finger_up(finger_id);
}

TouchFrameOutput TouchInputAdapter::sample_and_consume() {
    rebuild_layout();
    TouchFrameOutput out{};

    const float stick_r = std::max(1.0f, cached_layout_.left_stick.radius);

    for (const auto& f : fingers_) {
        if (!f.in_use) continue;

        if (f.role == FingerRole::LeftStick) {
            float sx = (f.current_x - f.origin_x) / stick_r;
            float sy = -(f.current_y - f.origin_y) / stick_r; // Up on screen = +Y forward/throttle
            const float mag = std::hypot(sx, sy);
            if (mag > 1.0f) {
                sx /= mag;
                sy /= mag;
            }
            out.move_x = sx;
            out.move_y = sy;
            out.any_gameplay_touch = true;
        } else if (f.role == FingerRole::RightLookOrStick) {
            out.any_gameplay_touch = true;
            if (fpv_mode_) {
                float rx = (f.current_x - f.origin_x) / stick_r;
                float ry = -(f.current_y - f.origin_y) / stick_r;
                const float mag = std::hypot(rx, ry);
                if (mag > 1.0f) {
                    rx /= mag;
                    ry /= mag;
                }
                out.right_stick_x = rx;
                out.right_stick_y = ry;
            }
        } else if (f.role == FingerRole::Button) {
            switch (f.button_id) {
            case TouchButtonId::Fire:   out.fire_held   = true; out.any_gameplay_touch = true; break;
            case TouchButtonId::Ads:    out.ads_held    = true; out.any_gameplay_touch = true; break;
            case TouchButtonId::Jump:   out.jump_held   = true; out.any_gameplay_touch = true; break;
            case TouchButtonId::Crouch: out.crouch_held = true; out.any_gameplay_touch = true; break;
            case TouchButtonId::Dash:   out.dash_held   = true; out.any_gameplay_touch = true; break;
            default: break;
            }
        }
    }

    out.look_dx_deg = look_dx_deg_accum_;
    out.look_dy_deg = look_dy_deg_accum_;
    look_dx_deg_accum_ = 0.0f;
    look_dy_deg_accum_ = 0.0f;

    auto consume_btn = [&](TouchButtonId id) -> bool {
        const size_t i = static_cast<size_t>(id);
        const bool v = pending_press_[i];
        pending_press_[i] = false;
        return v;
    };

    out.fire_pressed        = consume_btn(TouchButtonId::Fire);
    out.ads_pressed         = consume_btn(TouchButtonId::Ads);
    out.jump_pressed        = consume_btn(TouchButtonId::Jump);
    out.crouch_pressed      = consume_btn(TouchButtonId::Crouch);
    out.dash_pressed        = consume_btn(TouchButtonId::Dash);
    out.fpv_arm_pressed     = consume_btn(TouchButtonId::FpvArm);
    out.fpv_cam_pressed     = consume_btn(TouchButtonId::FpvCam);
    out.reset_pressed       = consume_btn(TouchButtonId::Reset);
    out.toggle_mode_pressed = consume_btn(TouchButtonId::ToggleMode);
    out.toggle_menu_pressed = consume_btn(TouchButtonId::ToggleMenu);

    if (out.fire_pressed || out.ads_pressed || out.jump_pressed || out.crouch_pressed ||
        out.dash_pressed || out.fpv_arm_pressed || std::fabs(out.look_dx_deg) > 1e-4f ||
        std::fabs(out.look_dy_deg) > 1e-4f) {
        out.any_gameplay_touch = true;
    }

    return out;
}

TouchOverlayVisuals TouchInputAdapter::visuals() const {
    rebuild_layout();
    TouchOverlayVisuals v = cached_layout_;

    for (const auto& f : fingers_) {
        if (!f.in_use) continue;
        if (f.role == FingerRole::LeftStick) {
            v.left_stick.active   = true;
            v.left_stick.center_x = f.origin_x;
            v.left_stick.center_y = f.origin_y;
            float dx = f.current_x - f.origin_x;
            float dy = f.current_y - f.origin_y;
            const float dist = std::hypot(dx, dy);
            if (dist > v.left_stick.radius) {
                dx = dx / dist * v.left_stick.radius;
                dy = dy / dist * v.left_stick.radius;
            }
            v.left_stick.knob_x = f.origin_x + dx;
            v.left_stick.knob_y = f.origin_y + dy;
        } else if (f.role == FingerRole::RightLookOrStick && fpv_mode_) {
            v.right_stick.active   = true;
            v.right_stick.center_x = f.origin_x;
            v.right_stick.center_y = f.origin_y;
            float dx = f.current_x - f.origin_x;
            float dy = f.current_y - f.origin_y;
            const float dist = std::hypot(dx, dy);
            if (dist > v.right_stick.radius) {
                dx = dx / dist * v.right_stick.radius;
                dy = dy / dist * v.right_stick.radius;
            }
            v.right_stick.knob_x = f.origin_x + dx;
            v.right_stick.knob_y = f.origin_y + dy;
        } else if (f.role == FingerRole::Button) {
            for (auto& b : v.buttons) {
                if (b.id == f.button_id) b.pressed = true;
            }
            for (auto& p : v.top_pills) {
                if (p.id == f.button_id) p.pressed = true;
            }
        }
    }

    return v;
}

} // namespace sb
