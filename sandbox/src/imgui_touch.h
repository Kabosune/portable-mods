#pragma once

#include "imgui.h"
#include "imgui_touch_logic.h"

#include <SDL3/SDL.h>
#include <cstdint>

namespace sb {

// Apply consistent desktop or touch-friendly Dear ImGui styling from clean defaults.
// Safe to call dynamically whenever touch mode or UI scale changes (never double-scales).
void apply_sandbox_imgui_style(bool touch_mode, float style_scale, bool font_loaded_at_scale);

// ---------------------------------------------------------------------------
// ImGuiTouchController — bridges SDL3 finger events to Dear ImGui when a menu
// or popup is open. Provides finger-drag scrolling with kinetic coasting,
// horizontal-vs-vertical gesture disambiguation (sliders vs scroll), and clean
// post-release hover clearing so tooltips/highlights never stick on touch.
// ---------------------------------------------------------------------------
class ImGuiTouchController {
public:
    // Process an SDL_EVENT_FINGER_* event while an ImGui menu is open.
    // Returns true if the controller owns this finger (caller should suppress
    // SDL's synthetic SDL_TOUCH_MOUSEID mouse events to avoid duplicates).
    bool handle_finger_event(const SDL_Event& e, int win_w, int win_h, float ui_scale);

    // Advance hold-commit timer and kinetic scroll coasting once per frame
    // (call before ImGui::NewFrame() or right after NewFrame() while windows exist).
    void tick(float dt_sec);

    // Cancel any active touch gesture cleanly (e.g. menu closed, focus lost, editor entered).
    void cancel();

    // True while suppressing SDL_TOUCH_MOUSEID synthetic events for fingers handled here.
    bool suppresses_touch_mouse() const { return machine_.has_active_finger() || recently_handled_frames_ > 0; }

    // Queue a hover-clear event after an untracked SDL_TOUCH_MOUSEID button-up
    // (e.g. inside Touch Layout Editor's inspector bar).
    static void clear_touch_hover_after_release();

private:
    void query_touch_target(float x, float y, float ui_scale, bool& out_can_scroll_y, bool& out_immediate_drag, ImGuiID& out_scroll_win_id) const;
    void apply_actions(const TouchGestureActions& act);
    void apply_scroll_delta(float delta_y);

    TouchScrollGestureMachine machine_{};
    ImGuiID                   scroll_window_id_        = 0;
    int                       recently_handled_frames_ = 0;
};

// ---------------------------------------------------------------------------
// Touch-friendly Dear ImGui UI widgets
// ---------------------------------------------------------------------------

struct UiTabItem {
    int         id    = 0;
    const char* label = "";
};

// Wrapping multi-row pill/tab bar. Reflows cleanly across rows with full
// readable labels, zero horizontal < > scroll arrows, clear active highlight,
// and full mouse / touch / keyboard / gamepad navigation support.
// Returns the newly active tab id.
int draw_wrapping_tab_bar(
    const char*      str_id,
    const UiTabItem* tabs,
    int              tab_count,
    int              active_tab_id,
    bool             touch_mode,
    float            ui_scale);

// Places the next widget on the same line if it fits inside the current content
// region (respecting scrollbar clearance); otherwise wraps cleanly to the next line.
void touch_same_line_or_wrap(float next_item_width);

// Full-height button in touch mode, compact SmallButton on desktop.
bool touch_small_button(const char* label, bool touch_mode);

} // namespace sb
