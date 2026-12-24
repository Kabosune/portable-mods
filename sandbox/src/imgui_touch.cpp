#include "imgui_touch.h"

#include "imgui_internal.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <vector>

namespace sb {

void apply_sandbox_imgui_style(bool touch_mode, float style_scale, bool font_loaded_at_scale) {
    const float scale = std::clamp(std::isfinite(style_scale) ? style_scale : 1.0f, 0.75f, 3.0f);
    const TouchUiStyleSpec spec = make_touch_ui_style_spec(touch_mode);

    ImGuiStyle style{};
    ImGui::StyleColorsDark(&style);
    style.WindowRounding    = spec.window_rounding;
    style.FrameRounding     = spec.frame_rounding;
    style.GrabRounding      = spec.grab_rounding;
    style.TabRounding       = spec.tab_rounding;
    style.WindowBorderSize  = 1.0f;
    style.WindowPadding     = ImVec2(spec.window_padding_x, spec.window_padding_y);
    style.FramePadding      = ImVec2(spec.frame_padding_x, spec.frame_padding_y);
    style.ItemSpacing       = ImVec2(spec.item_spacing_x, spec.item_spacing_y);
    style.ItemInnerSpacing  = ImVec2(spec.item_inner_spacing_x, spec.item_inner_spacing_y);
    style.TouchExtraPadding = ImVec2(spec.touch_extra_padding_x, spec.touch_extra_padding_y);
    style.GrabMinSize       = spec.grab_min_size;
    style.ScrollbarSize     = spec.scrollbar_size;
    style.ScrollbarRounding = spec.scrollbar_rounding;
    style.ScrollbarPadding  = spec.scrollbar_padding;

    style.Colors[ImGuiCol_WindowBg]         = ImVec4(0.08f, 0.10f, 0.14f, 0.94f);
    style.Colors[ImGuiCol_Header]           = ImVec4(0.18f, 0.34f, 0.52f, 0.82f);
    style.Colors[ImGuiCol_Button]           = ImVec4(0.20f, 0.38f, 0.58f, 0.85f);
    style.Colors[ImGuiCol_SliderGrab]       = touch_mode ? ImVec4(0.34f, 0.72f, 0.98f, 0.96f)
                                                         : ImVec4(0.24f, 0.52f, 0.88f, 1.00f);
    style.Colors[ImGuiCol_SliderGrabActive] = ImVec4(0.46f, 0.84f, 1.00f, 1.00f);
    style.Colors[ImGuiCol_ScrollbarBg]      = ImVec4(0.05f, 0.07f, 0.10f, 0.72f);
    style.Colors[ImGuiCol_ScrollbarGrab]    = ImVec4(0.32f, 0.44f, 0.58f, 0.82f);

    if (touch_mode && std::fabs(scale - 1.0f) > 0.01f) {
        style.ScaleAllSizes(scale);
    }

    ImGui::GetStyle() = style;

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigWindowsMoveFromTitleBarOnly = spec.windows_move_from_titlebar_only;
    if (touch_mode) {
        io.FontGlobalScale = font_loaded_at_scale ? 1.0f : scale;
    } else {
        io.FontGlobalScale = 1.0f;
    }
}

void ImGuiTouchController::clear_touch_hover_after_release() {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
}

void ImGuiTouchController::query_touch_target(
    float    x,
    float    y,
    float    ui_scale,
    bool&    out_can_scroll_y,
    bool&    out_immediate_drag,
    ImGuiID& out_scroll_win_id) const {
    out_can_scroll_y   = false;
    out_immediate_drag = false;
    out_scroll_win_id  = 0;

    ImGuiContext* g = GImGui;
    if (!g) return;

    const ImVec2 pt(x, y);
    const float  s = std::max(1.0f, ui_scale);

    // If a popup (combo dropdown, color picker, context menu) is open, check if
    // the touch landed inside any open popup. Taps outside must pass straight
    // through immediately so Dear ImGui dismisses the popup cleanly.
    ImGuiWindow* topmost_popup = nullptr;
    if (g->OpenPopupStack.Size > 0) {
        for (int i = g->OpenPopupStack.Size - 1; i >= 0; --i) {
            ImGuiWindow* pw = g->OpenPopupStack[i].Window;
            if (pw && pw->WasActive && !pw->Hidden) {
                topmost_popup = pw;
                break;
            }
        }
        if (topmost_popup) {
            bool inside_any_popup = false;
            for (int i = g->OpenPopupStack.Size - 1; i >= 0; --i) {
                ImGuiWindow* pw = g->OpenPopupStack[i].Window;
                if (pw && pw->WasActive && !pw->Hidden && pw->Rect().Contains(pt)) {
                    inside_any_popup = true;
                    break;
                }
            }
            if (!inside_any_popup) {
                out_immediate_drag = true;
                return;
            }
        }
    }

    // Walk windows front-to-back in display order to find the topmost interactive window under pt.
    ImGuiWindow* hit_win = nullptr;
    for (int i = g->Windows.Size - 1; i >= 0; --i) {
        ImGuiWindow* w = g->Windows[i];
        if (!w || !w->WasActive || w->Hidden) continue;
        if ((w->Flags & ImGuiWindowFlags_NoInputs) != 0) continue;
        if ((w->Flags & ImGuiWindowFlags_Tooltip) != 0) continue;
        if (w->Rect().Contains(pt)) {
            hit_win = w;
            break;
        }
    }

    if (!hit_win) {
        out_immediate_drag = true;
        return;
    }

    // Direct grab on vertical/horizontal scrollbar, title bar, or resize grip -> immediate drag
    if (hit_win->ScrollbarY) {
        ImRect sb_y = ImGui::GetWindowScrollbarRect(hit_win, ImGuiAxis_Y);
        sb_y.Expand(ImVec2(4.0f * s, 2.0f * s));
        if (sb_y.Contains(pt)) {
            out_immediate_drag = true;
            return;
        }
    }
    if (hit_win->ScrollbarX) {
        ImRect sb_x = ImGui::GetWindowScrollbarRect(hit_win, ImGuiAxis_X);
        sb_x.Expand(ImVec2(2.0f * s, 4.0f * s));
        if (sb_x.Contains(pt)) {
            out_immediate_drag = true;
            return;
        }
    }
    if ((hit_win->Flags & ImGuiWindowFlags_NoTitleBar) == 0 && hit_win->TitleBarRect().Contains(pt)) {
        out_immediate_drag = true;
        return;
    }
    if ((hit_win->Flags & ImGuiWindowFlags_NoResize) == 0) {
        const float grip = 26.0f * s;
        const ImVec2 br  = hit_win->Rect().Max;
        if (pt.x >= br.x - grip && pt.y >= br.y - grip) {
            out_immediate_drag = true;
            return;
        }
    }

    // Find the nearest scrollable window (the hit window itself, or its parent if inside a non-scrollable child).
    ImGuiWindow* scroll_win = hit_win;
    while (scroll_win) {
        if ((scroll_win->Flags & ImGuiWindowFlags_NoScrollbar) == 0 &&
            (scroll_win->Flags & ImGuiWindowFlags_NoScrollWithMouse) == 0 &&
            scroll_win->ScrollMax.y > 0.5f) {
            out_can_scroll_y  = true;
            out_scroll_win_id = scroll_win->ID;
            return;
        }
        if ((scroll_win->Flags & ImGuiWindowFlags_ChildWindow) != 0) {
            scroll_win = scroll_win->ParentWindow;
        } else {
            break;
        }
    }
}

void ImGuiTouchController::apply_scroll_delta(float delta_y) {
    if (std::fabs(delta_y) < 1e-4f || scroll_window_id_ == 0) return;
    ImGuiWindow* win = ImGui::FindWindowByID(scroll_window_id_);
    if (!win || !win->WasActive || win->Hidden || win->ScrollMax.y <= 0.5f) {
        machine_.stop_coasting();
        return;
    }
    const float base_scroll = (win->ScrollTarget.y < FLT_MAX) ? win->ScrollTarget.y : win->Scroll.y;
    const float target      = std::clamp(base_scroll + delta_y, 0.0f, win->ScrollMax.y);
    ImGui::SetScrollY(win, target);
    if (machine_.is_coasting() && ((delta_y < 0.0f && target <= 0.01f) || (delta_y > 0.0f && target >= win->ScrollMax.y - 0.01f))) {
        machine_.stop_coasting();
    }
}

void ImGuiTouchController::apply_actions(const TouchGestureActions& act) {
    ImGuiIO& io = ImGui::GetIO();
    if (act.move_pos1) {
        io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
        io.AddMousePosEvent(act.pos1_x, act.pos1_y);
    }
    if (act.mouse_down) {
        io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
        io.AddMouseButtonEvent(0, true);
    }
    if (act.move_pos2) {
        io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
        io.AddMousePosEvent(act.pos2_x, act.pos2_y);
    }
    if (act.mouse_up) {
        io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
        io.AddMouseButtonEvent(0, false);
    }
    if (act.clear_hover) {
        clear_touch_hover_after_release();
    }
    if (std::fabs(act.scroll_delta_y) > 1e-4f) {
        apply_scroll_delta(act.scroll_delta_y);
    }
}

bool ImGuiTouchController::handle_finger_event(const SDL_Event& e, int win_w, int win_h, float ui_scale) {
    if (win_w <= 0 || win_h <= 0) return false;
    const int64_t fid = static_cast<int64_t>(e.tfinger.fingerID);
    const float   x   = e.tfinger.x * static_cast<float>(win_w);
    const float   y   = e.tfinger.y * static_cast<float>(win_h);

    if (e.type == SDL_EVENT_FINGER_DOWN) {
        if (machine_.has_active_finger()) {
            // Suppress stray second finger while primary UI finger is active
            return true;
        }
        bool    can_scroll     = false;
        bool    immediate_drag = false;
        ImGuiID target_win_id  = 0;
        query_touch_target(x, y, ui_scale, can_scroll, immediate_drag, target_win_id);
        if (can_scroll) {
            scroll_window_id_ = target_win_id;
        }
        const TouchGestureActions act = machine_.on_down(fid, x, y, can_scroll, immediate_drag, ui_scale);
        apply_actions(act);
        recently_handled_frames_ = 3;
        return true;
    }

    if (e.type == SDL_EVENT_FINGER_MOTION) {
        if (!machine_.has_active_finger()) return false;
        if (machine_.active_finger_id() == fid) {
            const TouchGestureActions act = machine_.on_motion(fid, x, y);
            apply_actions(act);
            recently_handled_frames_ = 3;
        }
        return true;
    }

    if (e.type == SDL_EVENT_FINGER_UP) {
        if (!machine_.has_active_finger()) return false;
        if (machine_.active_finger_id() == fid) {
            const TouchGestureActions act = machine_.on_up(fid, x, y);
            apply_actions(act);
            recently_handled_frames_ = 3;
        }
        return true;
    }

    if (e.type == SDL_EVENT_FINGER_CANCELED) {
        if (!machine_.has_active_finger()) return false;
        if (machine_.active_finger_id() == fid) {
            const TouchGestureActions act = machine_.on_cancel(fid);
            apply_actions(act);
            recently_handled_frames_ = 3;
        }
        return true;
    }

    return false;
}

void ImGuiTouchController::tick(float dt_sec) {
    if (recently_handled_frames_ > 0 && !machine_.has_active_finger()) {
        recently_handled_frames_--;
    }
    const TouchGestureActions act = machine_.tick(dt_sec);
    apply_actions(act);
}

void ImGuiTouchController::cancel() {
    const TouchGestureActions act = machine_.reset();
    apply_actions(act);
    scroll_window_id_        = 0;
    recently_handled_frames_ = 0;
}

// ---------------------------------------------------------------------------
// Wrapping multi-row tab strip & touch layout helpers
// ---------------------------------------------------------------------------

int draw_wrapping_tab_bar(
    const char*      str_id,
    const UiTabItem* tabs,
    int              tab_count,
    int              active_tab_id,
    bool             touch_mode,
    float            ui_scale) {
    if (!tabs || tab_count <= 0) return active_tab_id;

    const float            s    = touch_mode ? std::max(1.0f, ui_scale) : 1.0f;
    const TouchUiStyleSpec spec = make_touch_ui_style_spec(touch_mode);

    const float pad_x   = spec.tab_pad_x * s;
    const float pad_y   = spec.tab_pad_y * s;
    const float gap_x   = spec.tab_gap_x * s;
    const float gap_y   = spec.tab_gap_y * s;
    const float text_h  = ImGui::GetTextLineHeight();
    const float pill_h  = std::max(spec.min_tab_height * s, text_h + pad_y * 2.0f);
    const float min_w   = spec.min_tab_width * s;
    const float avail_w = std::max(40.0f, ImGui::GetContentRegionAvail().x);

    std::vector<float> nat_w;
    nat_w.reserve(static_cast<size_t>(tab_count));
    for (int i = 0; i < tab_count; ++i) {
        const ImVec2 ts = ImGui::CalcTextSize(tabs[i].label, nullptr, true);
        nat_w.push_back(std::max(min_w, ts.x + pad_x * 2.0f));
    }

    const WrappingTabLayout layout = compute_wrapping_tab_layout(nat_w.data(), tab_count, avail_w, gap_x);

    int next_active = active_tab_id;
    ImGui::PushID(str_id);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, spec.tab_rounding * s);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap_x, gap_y));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);

    const ImVec4 active_bg   = ImVec4(0.18f, 0.48f, 0.78f, 1.00f);
    const ImVec4 active_hov  = ImVec4(0.24f, 0.56f, 0.86f, 1.00f);
    const ImVec4 active_act  = ImVec4(0.15f, 0.42f, 0.70f, 1.00f);
    const ImVec4 active_brd  = ImVec4(0.46f, 0.84f, 1.00f, 0.95f);

    const ImVec4 idle_bg     = ImVec4(0.13f, 0.19f, 0.28f, 0.88f);
    const ImVec4 idle_hov    = ImVec4(0.20f, 0.30f, 0.44f, 0.96f);
    const ImVec4 idle_act    = ImVec4(0.16f, 0.38f, 0.62f, 1.00f);
    const ImVec4 idle_brd    = ImVec4(0.32f, 0.44f, 0.60f, 0.45f);

    ImDrawList* dl = ImGui::GetWindowDrawList();

    for (int i = 0; i < tab_count; ++i) {
        const auto& pl = layout.items[static_cast<size_t>(i)];
        if (i > 0 && pl.row == layout.items[static_cast<size_t>(i - 1)].row) {
            ImGui::SameLine(0.0f, gap_x);
        }

        const bool selected = (tabs[i].id == active_tab_id);
        ImGui::PushStyleColor(ImGuiCol_Button,        selected ? active_bg  : idle_bg);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, selected ? active_hov : idle_hov);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  selected ? active_act : idle_act);
        ImGui::PushStyleColor(ImGuiCol_Border,        selected ? active_brd : idle_brd);
        ImGui::PushStyleColor(ImGuiCol_Text,          selected ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f)
                                                               : ImVec4(0.84f, 0.90f, 0.97f, 0.94f));

        char btn_id[96];
        std::snprintf(btn_id, sizeof(btn_id), "%s##tab_%d", tabs[i].label, tabs[i].id);
        if (ImGui::Button(btn_id, ImVec2(pl.width, pill_h))) {
            next_active = tabs[i].id;
        }

        if (selected) {
            const ImVec2 rmin = ImGui::GetItemRectMin();
            const ImVec2 rmax = ImGui::GetItemRectMax();
            const float  bar_h = std::max(2.5f, 3.0f * s);
            const float  inset = std::min(6.0f * s, pl.width * 0.16f);
            dl->AddRectFilled(
                ImVec2(rmin.x + inset, rmax.y - bar_h),
                ImVec2(rmax.x - inset, rmax.y),
                IM_COL32(115, 226, 255, 255),
                bar_h * 0.5f);
        }

        ImGui::PopStyleColor(5);
    }

    ImGui::PopStyleVar(3);
    ImGui::PopID();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    return next_active;
}

void touch_same_line_or_wrap(float next_item_width) {
    const ImGuiStyle& style   = ImGui::GetStyle();
    const float       last_x2 = ImGui::GetItemRectMax().x;
    const float       max_x   = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    if (last_x2 + style.ItemSpacing.x + next_item_width <= max_x + 0.5f) {
        ImGui::SameLine();
    }
}

bool touch_small_button(const char* label, bool touch_mode) {
    return touch_mode ? ImGui::Button(label) : ImGui::SmallButton(label);
}

} // namespace sb
