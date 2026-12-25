#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace sb {

// ---------------------------------------------------------------------------
// Pure-C++ Dear ImGui touch ergonomics logic (header-only, zero ImGui/SDL deps
// so sandbox_sim and headless sandbox_smoke_tests can unit-test it directly).
// ---------------------------------------------------------------------------

struct TouchUiStyleSpec {
    float window_padding_x               = 8.0f;
    float window_padding_y               = 8.0f;
    float frame_padding_x                = 4.0f;
    float frame_padding_y                = 3.0f;
    float item_spacing_x                 = 8.0f;
    float item_spacing_y                 = 4.0f;
    float item_inner_spacing_x           = 4.0f;
    float item_inner_spacing_y           = 4.0f;
    float touch_extra_padding_x          = 0.0f;
    float touch_extra_padding_y          = 0.0f;
    float grab_min_size                  = 12.0f;
    float grab_rounding                  = 3.0f;
    float scrollbar_size                 = 14.0f;
    float scrollbar_rounding             = 9.0f;
    float scrollbar_padding              = 2.0f;
    float frame_rounding                 = 4.0f;
    float window_rounding                = 6.0f;
    float tab_rounding                   = 4.0f;
    float tab_pad_x                      = 10.0f;
    float tab_pad_y                      = 5.0f;
    float tab_gap_x                      = 6.0f;
    float tab_gap_y                      = 5.0f;
    float min_tab_height                 = 0.0f;
    float min_tab_width                  = 0.0f;
    bool  windows_move_from_titlebar_only = false;
};

inline TouchUiStyleSpec make_touch_ui_style_spec(bool touch_mode) {
    TouchUiStyleSpec s{};
    if (!touch_mode) {
        return s;
    }
    // Generous touch targets & breathing room while keeping horizontal TouchExtraPadding
    // strictly smaller than WindowPadding.x so right-edge widgets never collide with the scrollbar.
    s.window_padding_x                = 14.0f;
    s.window_padding_y                = 12.0f;
    s.frame_padding_x                 = 11.0f;
    s.frame_padding_y                 = 9.0f;
    s.item_spacing_x                  = 10.0f;
    s.item_spacing_y                  = 10.0f;
    s.item_inner_spacing_x            = 8.0f;
    s.item_inner_spacing_y            = 6.0f;
    s.touch_extra_padding_x           = 4.0f;
    s.touch_extra_padding_y           = 5.0f;
    s.grab_min_size                   = 26.0f;
    s.grab_rounding                   = 6.0f;
    s.scrollbar_size                  = 22.0f;
    s.scrollbar_rounding              = 10.0f;
    s.scrollbar_padding               = 2.0f;
    s.frame_rounding                  = 6.0f;
    s.window_rounding                 = 8.0f;
    s.tab_rounding                    = 8.0f;
    s.tab_pad_x                       = 13.0f;
    s.tab_pad_y                       = 9.0f;
    s.tab_gap_x                       = 8.0f;
    s.tab_gap_y                       = 8.0f;
    s.min_tab_height                  = 38.0f;
    s.min_tab_width                   = 58.0f;
    s.windows_move_from_titlebar_only = true;
    return s;
}

// ---------------------------------------------------------------------------
// Multi-row wrapping tab strip layout solver (zero horizontal overflow / < >)
// ---------------------------------------------------------------------------

struct WrappingTabPlacement {
    int   row   = 0;
    float x     = 0.0f;
    float width = 0.0f;
};

struct WrappingTabLayout {
    std::vector<WrappingTabPlacement> items;
    int                               row_count = 0;
};

inline WrappingTabLayout compute_wrapping_tab_layout(
    const float* natural_widths,
    int          count,
    float        avail_width,
    float        gap_x) {
    WrappingTabLayout out{};
    if (!natural_widths || count <= 0) {
        return out;
    }
    const float usable_w = std::max(1.0f, avail_width);
    const float gap      = std::max(0.0f, gap_x);

    out.items.reserve(static_cast<size_t>(count));
    int   row   = 0;
    float cur_x = 0.0f;

    for (int i = 0; i < count; ++i) {
        const float w = std::min(std::max(1.0f, natural_widths[i]), usable_w);
        if (cur_x > 0.0f && (cur_x + gap + w) > (usable_w + 0.5f)) {
            row++;
            cur_x = 0.0f;
        }
        const float x = (cur_x > 0.0f) ? (cur_x + gap) : 0.0f;
        out.items.push_back(WrappingTabPlacement{row, x, w});
        cur_x = x + w;
    }
    out.row_count = row + 1;
    return out;
}

// ---------------------------------------------------------------------------
// Single-finger Touch Gesture Disambiguator & Kinetic Scroller for Dear ImGui
//
// Prevents vertical scroll swipes from snapping/hijacking horizontal sliders,
// prevents horizontal slider scrubs from scrolling the window, prevents stuck
// hover/tooltips after touch release, and adds smooth kinetic scroll coasting.
// ---------------------------------------------------------------------------

enum class TouchGesturePhase : int {
    Idle = 0,
    Pending,        // Finger down in scrollable window; awaiting slop / hold / release
    VerticalScroll, // Locked to 1:1 vertical scrolling (no mouse button sent to ImGui)
    WidgetDrag,     // Locked to direct ImGui widget interaction (slider/scrollbar/titlebar)
};

struct TouchGestureActions {
    bool  move_pos1      = false;
    float pos1_x         = 0.0f;
    float pos1_y         = 0.0f;

    bool  mouse_down     = false;

    bool  move_pos2      = false;
    float pos2_x         = 0.0f;
    float pos2_y         = 0.0f;

    bool  mouse_up       = false;
    bool  clear_hover    = false;

    float scroll_delta_y = 0.0f; // Positive scrolls down (increases window->Scroll.y)
};

// ---------------------------------------------------------------------------
// TouchMouseGate: decides whether SDL's simulated mouse for a finger reaches ImGui.
// SDL queues the simulated press BEFORE the matching SDL_EVENT_FINGER_DOWN (and the
// release before SDL_EVENT_FINGER_UP), so the choice cannot wait for the finger event.
// It is made once per press and kept until the lift: a press that was passed on always
// gets its release, and a press that was swallowed never leaves a stray one.
// ---------------------------------------------------------------------------
class TouchMouseGate {
public:
    // Each returns true when the event should be passed on. `wanted` = no finger handler
    // (touch controls, ImGuiTouchController) owns new touches right now.
    bool on_press(bool wanted) {
        held_    = true;
        forward_ = wanted;
        return forward_;
    }
    bool on_motion(bool wanted) const { return held_ ? forward_ : wanted; }
    bool on_release() {
        const bool pass = forwarding();
        held_           = false;
        forward_        = false;
        return pass;
    }
    bool forwarding() const { return held_ && forward_; }

private:
    bool held_    = false;
    bool forward_ = false;
};

class TouchScrollGestureMachine {
public:
    static constexpr float kSlopDp              = 10.0f;
    static constexpr float kVerticalAxisBias    = 1.15f; // |dy| >= |dx| * 1.15 -> vertical scroll
    static constexpr float kHoldCommitSec       = 0.18f; // Stationary press commits to widget drag
    static constexpr float kKineticFriction     = 5.5f;  // Exponential deceleration (1/s)
    static constexpr float kMinCoastSpeedDp     = 24.0f; // Stop threshold (dp/s)
    static constexpr float kMaxCoastSpeedDp     = 3600.0f;
    static constexpr float kArrestSpeedDp       = 240.0f; // Fast coast: tap stops scroll without clicking
    static constexpr float kPauseKillSec        = 0.055f;

    TouchGesturePhase phase() const { return phase_; }
    bool              has_active_finger() const { return has_finger_; }
    int64_t           active_finger_id() const { return finger_id_; }
    bool              is_coasting() const { return coasting_; }
    float             scroll_velocity_y() const { return vel_y_; }

    void stop_coasting() {
        vel_y_    = 0.0f;
        coasting_ = false;
    }

    TouchGestureActions on_down(
        int64_t finger_id,
        float   x,
        float   y,
        bool    can_scroll_y,
        bool    immediate_widget_drag,
        float   ui_scale) {
        TouchGestureActions act{};
        const float scale = std::clamp(std::isfinite(ui_scale) ? ui_scale : 1.0f, 0.5f, 4.0f);

        // Ignore secondary fingers while tracking a primary UI touch gesture
        if (has_finger_) {
            return act;
        }

        ui_scale_ = scale;
        const bool was_fast_coasting = coasting_ && (std::fabs(vel_y_) > kArrestSpeedDp * scale);
        stop_coasting();

        has_finger_      = true;
        finger_id_       = finger_id;
        start_x_         = x;
        start_y_         = y;
        cur_x_           = x;
        cur_y_           = y;
        hold_sec_        = 0.0f;
        arrested_scroll_ = was_fast_coasting && can_scroll_y && !immediate_widget_drag;
        accum_scroll_dy_ = 0.0f;
        had_scroll_move_ = false;
        has_vel_sample_  = false;
        idle_scroll_sec_ = 0.0f;

        if (immediate_widget_drag || !can_scroll_y) {
            phase_         = TouchGesturePhase::WidgetDrag;
            act.move_pos1  = true;
            act.pos1_x     = x;
            act.pos1_y     = y;
            act.mouse_down = true;
        } else {
            // Defer sending MousePos / MouseDown until disambiguated (avoids slider snap & tooltip flicker)
            phase_ = TouchGesturePhase::Pending;
        }
        return act;
    }

    TouchGestureActions on_motion(int64_t finger_id, float x, float y) {
        TouchGestureActions act{};
        if (!has_finger_ || finger_id != finger_id_) {
            return act;
        }

        const float prev_y = cur_y_;
        cur_x_ = x;
        cur_y_ = y;

        if (phase_ == TouchGesturePhase::Pending) {
            const float dx   = x - start_x_;
            const float dy   = y - start_y_;
            const float dist = std::hypot(dx, dy);
            const float slop = kSlopDp * ui_scale_;
            if (dist >= slop) {
                if (std::fabs(dy) >= std::fabs(dx) * kVerticalAxisBias) {
                    phase_             = TouchGesturePhase::VerticalScroll;
                    arrested_scroll_   = false;
                    const float sdy    = -(y - start_y_);
                    act.scroll_delta_y = sdy;
                    act.clear_hover    = true;
                    accum_scroll_dy_  += sdy;
                    had_scroll_move_   = true;
                    idle_scroll_sec_   = 0.0f;
                } else {
                    phase_          = TouchGesturePhase::WidgetDrag;
                    arrested_scroll_ = false;
                    act.move_pos1   = true;
                    act.pos1_x      = start_x_;
                    act.pos1_y      = start_y_;
                    act.mouse_down  = true;
                    act.move_pos2   = true;
                    act.pos2_x      = x;
                    act.pos2_y      = y;
                }
            }
        } else if (phase_ == TouchGesturePhase::VerticalScroll) {
            const float sdy    = -(y - prev_y);
            act.scroll_delta_y = sdy;
            accum_scroll_dy_  += sdy;
            had_scroll_move_   = true;
            idle_scroll_sec_   = 0.0f;
        } else if (phase_ == TouchGesturePhase::WidgetDrag) {
            act.move_pos1 = true;
            act.pos1_x    = x;
            act.pos1_y    = y;
        }
        return act;
    }

    TouchGestureActions on_up(int64_t finger_id, float x, float y) {
        TouchGestureActions act{};
        if (!has_finger_ || finger_id != finger_id_) {
            return act;
        }

        if (phase_ == TouchGesturePhase::Pending) {
            if (!arrested_scroll_) {
                act.move_pos1   = true;
                act.pos1_x      = start_x_;
                act.pos1_y      = start_y_;
                act.mouse_down  = true;
                act.mouse_up    = true;
                act.clear_hover = true;
            } else {
                act.clear_hover = true;
            }
        } else if (phase_ == TouchGesturePhase::WidgetDrag) {
            act.move_pos1   = true;
            act.pos1_x      = x;
            act.pos1_y      = y;
            act.mouse_up    = true;
            act.clear_hover = true;
        } else if (phase_ == TouchGesturePhase::VerticalScroll) {
            if (had_scroll_move_) {
                const float dt     = std::clamp(last_dt_, 1.0f / 240.0f, 0.1f);
                const float inst_v = accum_scroll_dy_ / dt;
                vel_y_             = has_vel_sample_ ? (0.55f * vel_y_ + 0.45f * inst_v) : inst_v;
                has_vel_sample_    = true;
                accum_scroll_dy_   = 0.0f;
                had_scroll_move_   = false;
            }
            const float max_v = kMaxCoastSpeedDp * ui_scale_;
            vel_y_            = std::clamp(vel_y_, -max_v, max_v);
            coasting_         = std::fabs(vel_y_) >= (kMinCoastSpeedDp * ui_scale_);
            if (!coasting_) {
                vel_y_ = 0.0f;
            }
            act.clear_hover = true;
        }

        has_finger_      = false;
        finger_id_       = 0;
        phase_           = TouchGesturePhase::Idle;
        arrested_scroll_ = false;
        hold_sec_        = 0.0f;
        return act;
    }

    TouchGestureActions on_cancel(int64_t finger_id) {
        TouchGestureActions act{};
        if (!has_finger_ || finger_id != finger_id_) {
            return act;
        }
        return reset();
    }

    TouchGestureActions reset() {
        TouchGestureActions act{};
        if (has_finger_ && phase_ == TouchGesturePhase::WidgetDrag) {
            act.mouse_up    = true;
            act.clear_hover = true;
        } else if (has_finger_) {
            act.clear_hover = true;
        }
        has_finger_      = false;
        finger_id_       = 0;
        phase_           = TouchGesturePhase::Idle;
        arrested_scroll_ = false;
        hold_sec_        = 0.0f;
        accum_scroll_dy_ = 0.0f;
        had_scroll_move_ = false;
        has_vel_sample_  = false;
        idle_scroll_sec_ = 0.0f;
        stop_coasting();
        return act;
    }

    TouchGestureActions tick(float dt_sec) {
        TouchGestureActions act{};
        const float dt = std::clamp(std::isfinite(dt_sec) ? dt_sec : (1.0f / 60.0f), 1e-4f, 0.1f);
        last_dt_       = dt;

        if (phase_ == TouchGesturePhase::Pending) {
            hold_sec_ += dt;
            if (!arrested_scroll_ && hold_sec_ >= kHoldCommitSec) {
                phase_         = TouchGesturePhase::WidgetDrag;
                act.move_pos1  = true;
                act.pos1_x     = cur_x_;
                act.pos1_y     = cur_y_;
                act.mouse_down = true;
            }
        } else if (phase_ == TouchGesturePhase::VerticalScroll) {
            if (had_scroll_move_) {
                const float inst_v = accum_scroll_dy_ / dt;
                vel_y_             = has_vel_sample_ ? (0.55f * vel_y_ + 0.45f * inst_v) : inst_v;
                const float max_v  = kMaxCoastSpeedDp * ui_scale_;
                vel_y_             = std::clamp(vel_y_, -max_v, max_v);
                has_vel_sample_    = true;
                accum_scroll_dy_   = 0.0f;
                had_scroll_move_   = false;
                idle_scroll_sec_   = 0.0f;
            } else {
                idle_scroll_sec_ += dt;
                if (idle_scroll_sec_ > kPauseKillSec) {
                    vel_y_ *= std::exp(-18.0f * dt);
                    if (std::fabs(vel_y_) < kMinCoastSpeedDp * ui_scale_) {
                        vel_y_ = 0.0f;
                    }
                }
            }
        } else if (phase_ == TouchGesturePhase::Idle && coasting_) {
            act.scroll_delta_y = vel_y_ * dt;
            vel_y_ *= std::exp(-kKineticFriction * dt);
            if (std::fabs(vel_y_) < kMinCoastSpeedDp * ui_scale_) {
                stop_coasting();
            }
        }

        return act;
    }

private:
    TouchGesturePhase phase_           = TouchGesturePhase::Idle;
    bool              has_finger_      = false;
    int64_t           finger_id_       = 0;
    float             ui_scale_        = 1.0f;
    float             start_x_         = 0.0f;
    float             start_y_         = 0.0f;
    float             cur_x_           = 0.0f;
    float             cur_y_           = 0.0f;
    float             hold_sec_        = 0.0f;
    bool              arrested_scroll_ = false;
    float             accum_scroll_dy_ = 0.0f;
    bool              had_scroll_move_ = false;
    bool              has_vel_sample_  = false;
    float             idle_scroll_sec_ = 0.0f;
    float             vel_y_           = 0.0f;
    bool              coasting_        = false;
    float             last_dt_         = 1.0f / 60.0f;
};

} // namespace sb
