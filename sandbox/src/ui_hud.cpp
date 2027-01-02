#include "ui_hud.h"

#include "titanfall_ui.h"

#include "imgui.h"
#include "imgui_touch.h"
#include "parkour_ui.h"
#include "lesson_ui.h"
#include "trainer_ui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sb {

static constexpr float kMpsToUps = 33.68f; // Quake 3 conversion (9.5 m/s ~= 320 UPS)
static constexpr float kMpsToHu  = 39.3701f; // Source / Apex conversion (1.0 m = 39.3701 hu)

static void draw_keyboard_layout_picker(SandboxApp& app, const char* id_suffix) {
    const bool esdf = app.input.bindings.is_esdf();
    int layout_idx = esdf ? 1 : 0;
    const char* layouts[] = {"WASD (Ctrl / C crouch)", "ESDF (Z as Ctrl / C crouch)"};
    char combo_lbl[64];
    std::snprintf(combo_lbl, sizeof(combo_lbl), "Keyboard Layout##%s", id_suffix);
    if (ImGui::Combo(combo_lbl, &layout_idx, layouts, 2)) {
        app.set_keyboard_layout(layout_idx == 1 ? KeyboardLayout::Esdf : KeyboardLayout::Wasd, true);
    }
    ImGui::PushTextWrapPos(0.0f);
    if (app.input.bindings.is_esdf()) {
        ImGui::TextDisabled("ESDF active: E/S/D/F move, Z acts as Ctrl (crouch/slide/lock), C also crouches, "
                            "%s/%s grapple, %s reset, %s slow-mo/lock, %s drill/bookmark, %s grenade, "
#if SB_WITH_POGO
                            "Pogo W dive / R dash, "
#endif
                            "Maneuver Gear W/R hooks, G both, B auto.",
                            key_short_label(app.input.bindings.grapple), key_short_label(app.input.bindings.grapple_alt),
                            key_short_label(app.input.bindings.quick_reset), key_short_label(app.input.bindings.slowmo_toggle),
                            key_short_label(app.input.bindings.bookmark_save), key_short_label(ControlBindings::kThrowKey));
    } else {
        ImGui::TextDisabled("Browser tip: ESDF + Z as Ctrl avoids Ctrl+W closing the browser tab.");
    }
    ImGui::PopTextWrapPos();
}

static ImU32 timing_grade_color(SandboxApp::TimingGradeKind g, float alpha = 1.0f) {
    const int a = static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
    switch (g) {
    case SandboxApp::TimingGradeKind::Perfect: return IM_COL32(95, 255, 145, a);
    case SandboxApp::TimingGradeKind::Good:    return IM_COL32(82, 232, 255, a);
    case SandboxApp::TimingGradeKind::Early:   return IM_COL32(255, 198, 72, a);
    case SandboxApp::TimingGradeKind::Late:    return IM_COL32(255, 108, 92, a);
    case SandboxApp::TimingGradeKind::Warn:    return IM_COL32(255, 152, 64, a);
    case SandboxApp::TimingGradeKind::Neutral:
    default:                                   return IM_COL32(198, 224, 250, a);
    }
}

static void draw_grapple_visuals_switch(SandboxApp& app) {
    ImGui::SameLine();
    ImGui::Checkbox("Grapple Aim Visuals", &app.show_grapple_visuals);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("The ring turns green when something is in range. The rope and hook always show.");
    if (!app.show_grapple_visuals) return;
    ImGui::SliderFloat("Grapple Ring Thickness", &app.grapple_ring_thickness, kGrappleRingMin, kGrappleRingMaxThickness, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kRingThicknessHelp);
    ImGui::SliderFloat("Grapple Ring Size", &app.grapple_ring_size, kGrappleRingMin, kGrappleRingMaxSize, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kRingSizeHelp);
}

static void draw_scenery_only_switch(SandboxApp& app) {
    ImGui::Checkbox("Grapple Scenery Only", &app.grapple_scenery_only);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kSceneryOnlyHelp);
    if (app.grapple_scenery_only != SandboxSettings{}.grapple_scenery_only) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.35f, 1.0f), "changed");
    }
}

static constexpr const char* kEstimateHelp = "Made from public knowledge and tuned by feel, not checked against the game's own code.";

// The Grapple switch, shared by every settings page that shows it
static void draw_grapple_switch(SandboxApp& app) {
    if (app.stim_chosen()) {
        ImGui::TextUnformatted("Skill: Stim, chosen in the Titanfall 2 tab");
        return;
    }
    if (app.grapple_in_preset()) {
        ImGui::Checkbox("Grapple", &app.grapple_enabled);
        return;
    }
    bool on = app.grapple_active();
    if (ImGui::Checkbox("Pathfinder Grapple (estimate)", &on)) {
        app.grapple_extra = on;
        if (on) app.grapple_enabled = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kEstimateHelp);
}

static void draw_grapple_reticle_hud(const SandboxApp& app, ImDrawList* dl, float rx, float ry) {
    if (!app.grapple_active() || !app.show_grapple_visuals) return;
    const gr_state_t& gs = app.gr_state;
    const gr_params_t& gp = app.active_gr_params();
    const ImVec2 c(rx, ry);

    const bool on_cd   = (gp.cooldown_scale > 0.0f && gs.phase == GR_IDLE && gs.cooldown_remaining_sec > 0.01f);
    const bool attached = gr_is_attached(&gs) != 0;

    ImU32 ring_col = IM_COL32(150, 162, 178, 60);
    float ring_r   = 15.0f;
    float ring_th  = 1.8f;

    if (gs.phase == GR_SHOOTING) {
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(app.sim_time_sec) * 28.0f);
        ring_col = IM_COL32(240, 248, 255, static_cast<int>(92 + 35 * pulse));
        ring_r   = 15.0f + 2.5f * pulse;
        ring_th  = 2.4f;
    } else if (gs.phase == GR_ATTACHED_DELAY || gs.phase == GR_PULLING) {
        ring_col = IM_COL32(70, 182, 255, 121);
        ring_r   = 16.5f;
        ring_th  = 2.6f;
    } else if (gs.phase == GR_SWINGING) {
        ring_col = IM_COL32(64, 245, 255, 124);
        ring_r   = 17.5f;
        ring_th  = 2.8f;
    } else if (gs.phase == GR_RETRACTING) {
        ring_col = IM_COL32(160, 210, 232, 82);
        ring_r   = 14.5f;
        ring_th  = 1.8f;
    } else if (on_cd) {
        ring_col = IM_COL32(255, 178, 62, 107);
        ring_r   = 15.5f;
        ring_th  = 2.0f;
    } else if (gs.preview_in_range) {
        ring_col = IM_COL32(76, 248, 142, 116);
        ring_r   = 15.5f;
        ring_th  = 2.2f;
    }

    // 1 = half as thick as the ring once was. A line cannot be drawn thinner than a pixel: below the default it fades instead
    const float thick = 0.5f * app.grapple_ring_thickness, fade = std::min(1.0f, app.grapple_ring_thickness);
    const auto  faded = [&](ImU32 col) {
        return (col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(static_cast<float>(col >> IM_COL32_A_SHIFT) * fade + 0.5f) << IM_COL32_A_SHIFT);
    };
    ring_r *= app.grapple_ring_size;
    dl->AddCircle(c, ring_r + 0.8f * thick, faded(IM_COL32(0, 0, 0, 55)), 40, (ring_th + 1.4f) * thick);
    dl->AddCircle(c, ring_r, faded(ring_col), 40, ring_th * thick);

    // Distance preview when idle & in range
    if (gs.phase == GR_IDLE && !on_cd && gs.preview_in_range) {
        char dist_txt[24];
        std::snprintf(dist_txt, sizeof(dist_txt), "%.1fm", gs.preview_dist_m);
        dl->AddText(ImVec2(rx + ring_r + 7.0f, ry - 7.0f), IM_COL32(0, 0, 0, 190), dist_txt);
        dl->AddText(ImVec2(rx + ring_r + 6.0f, ry - 8.0f), IM_COL32(95, 255, 155, 240), dist_txt);
    } else if (on_cd) {
        char cd_txt[24];
        std::snprintf(cd_txt, sizeof(cd_txt), "CD %.1fs", gs.cooldown_remaining_sec);
        const ImVec2 ts = ImGui::CalcTextSize(cd_txt);
        dl->AddText(ImVec2(rx - ts.x * 0.5f + 1.0f, ry + ring_r + 6.0f), IM_COL32(0, 0, 0, 190), cd_txt);
        dl->AddText(ImVec2(rx - ts.x * 0.5f, ry + ring_r + 5.0f), IM_COL32(255, 196, 86, 245), cd_txt);
    }

    // One dot per use, filled while it is ready; none when uses are unlimited
    const int max_charges = gr_max_charges(&gp);
    if (max_charges > 1 && !on_cd && gp.cooldown_scale > 0.0f) {
        const int left = gr_charges(&gp, &gs);
        for (int i = 0; i < max_charges; ++i) {
            const ImVec2 dot(rx + (static_cast<float>(i) - 0.5f * static_cast<float>(max_charges - 1)) * 10.0f, ry + ring_r + 9.0f);
            dl->AddCircleFilled(dot, 4.2f, IM_COL32(0, 0, 0, 75), 16);
            if (i < left) dl->AddCircleFilled(dot, 3.0f, IM_COL32(110, 226, 255, 122), 16);
            else dl->AddCircle(dot, 2.6f, IM_COL32(170, 186, 204, 105), 16, 1.2f);
        }
    }

    // Look-angle arc while attached (0..break_angle_deg) with 45-80 deg slingshot sweet spot & 80-90 deg break zone
    if (attached && gp.solver == GR_SOLVER_ROPE && gp.break_angle_deg > 10.0f) {
        const float arc_r = 28.0f;
        const float max_ang = std::min(180.0f, gp.break_angle_deg);
        const float a_start = -kPi * 0.85f;
        const float a_span  = kPi * 0.70f;
        auto ang_to_rad = [&](float deg) -> float {
            return a_start + a_span * std::clamp(deg / max_ang, 0.0f, 1.0f);
        };
        // Track
        dl->PathArcTo(c, arc_r, a_start, a_start + a_span, 32);
        dl->PathStroke(IM_COL32(14, 18, 26, 175), ImDrawFlags_None, 4.2f);
        // 45..80 deg slingshot sweet spot
        if (max_ang > 45.0f) {
            const float s0 = ang_to_rad(45.0f);
            const float s1 = ang_to_rad(std::min(80.0f, max_ang));
            if (s1 > s0 + 0.01f) {
                dl->PathArcTo(c, arc_r, s0, s1, 20);
                dl->PathStroke(IM_COL32(68, 240, 255, 130), ImDrawFlags_None, 4.2f);
            }
        }
        // 80..break_angle danger break zone
        if (max_ang > 80.0f) {
            const float b0 = ang_to_rad(80.0f);
            const float b1 = ang_to_rad(max_ang);
            if (b1 > b0 + 0.01f) {
                dl->PathArcTo(c, arc_r, b0, b1, 14);
                dl->PathStroke(IM_COL32(255, 78, 52, 175), ImDrawFlags_None, 4.2f);
            }
        }
        // Live look-angle fill
        const float cur_a = ang_to_rad(gs.look_angle_deg);
        const bool danger = (gs.look_angle_deg >= max_ang - 10.0f);
        const bool sweet  = (!danger && gs.look_angle_deg >= 45.0f);
        const ImU32 fill_c = danger ? IM_COL32(255, 76, 48, 255)
                           : sweet  ? IM_COL32(72, 248, 255, 255)
                                    : IM_COL32(145, 212, 255, 240);
        if (cur_a > a_start + 0.005f) {
            dl->PathArcTo(c, arc_r, a_start, cur_a, 28);
            dl->PathStroke(fill_c, ImDrawFlags_None, 2.6f);
        }
        char ang_txt[32];
        std::snprintf(ang_txt, sizeof(ang_txt), "%.0f deg", gs.look_angle_deg);
        const ImVec2 ts = ImGui::CalcTextSize(ang_txt);
        dl->AddText(ImVec2(rx - ts.x * 0.5f + 1.0f, ry - arc_r - ts.y - 3.0f), IM_COL32(0, 0, 0, 195), ang_txt);
        dl->AddText(ImVec2(rx - ts.x * 0.5f, ry - arc_r - ts.y - 4.0f), fill_c, ang_txt);
    }
}

// Around the crosshair: time left while Stim works, then a dim ring that fills up until it is ready
static void draw_stim_ring(const SandboxApp& app, ImDrawList* dl, float rx, float ry) {
    const bool active = qm_stim_active(&app.stim) != 0;
    if (!active && app.stim.recharge_left <= 0.0f) return;
    const float full = std::max(0.01f, app.stim_cfg.duration_sec + app.stim_cfg.speed_extra_sec);
    const float part = std::clamp(active ? app.stim.speed_left / full : qm_stim_charge(&app.stim_cfg, &app.stim), 0.0f, 1.0f);
    if (part <= 0.0f) return;
    dl->PathArcTo(ImVec2(rx, ry), 17.0f, -0.5f * kPi, -0.5f * kPi + 2.0f * kPi * part, 40);
    dl->PathStroke(active ? IM_COL32(120, 240, 180, 220) : IM_COL32(190, 205, 215, 90), 0, active ? 2.6f : 1.6f);
}

// A soft tint at the edges, stronger the faster you go. It comes in quickly, never flashes, and fades with the effect
static void draw_stim_view(const SandboxApp& app, ImDrawList* dl, float w, float h) {
    const float left = qm_stim_view(&app.stim_cfg, &app.stim);
    if (left <= 0.0f || app.stim_cfg.view_strength <= 0.0f) return;
    const float in    = std::clamp((app.stim_cfg.duration_sec - app.stim.effect_left) / 0.25f, 0.0f, 1.0f);
    const float speed = std::clamp(app.qm_state.horiz_speed / 9.1f, 0.0f, 1.0f);
    const float a     = 0.24f * std::clamp(app.stim_cfg.view_strength, 0.0f, 1.0f) * left * in * (0.35f + 0.65f * speed);
    const ImU32 outer = IM_COL32(110, 235, 175, static_cast<int>(255.0f * a)), inner = IM_COL32(110, 235, 175, 0);
    const float band  = 0.16f * std::min(w, h);
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(w, band), outer, outer, inner, inner);
    dl->AddRectFilledMultiColor(ImVec2(0, h - band), ImVec2(w, h), inner, inner, outer, outer);
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(band, h), outer, inner, inner, outer);
    dl->AddRectFilledMultiColor(ImVec2(w - band, 0), ImVec2(w, h), inner, outer, outer, inner);
}

static const char* movement_hud_state(const SandboxApp& app, ImU32& state_col) {
    const char* state_str = "AIR";
    state_col = IM_COL32(115, 205, 255, 255);
    if (app.grapple_active() && gr_is_attached(&app.gr_state)) {
        if (app.gr_state.phase == GR_ATTACHED_DELAY) {
            state_str = "GRAPPLE DELAY";
            state_col = IM_COL32(255, 212, 92, 255);
        } else if (app.gr_state.phase == GR_PULLING) {
            state_str = "GRAPPLE PULL";
            state_col = IM_COL32(82, 186, 255, 255);
        } else {
            state_str = "GRAPPLE SWING";
            state_col = IM_COL32(72, 248, 255, 255);
        }
    } else if (app.apex_traversal.is_mantling()) {
        state_str = "MANTLE";
        state_col = IM_COL32(255, 218, 86, 255);
    } else if (app.apex_traversal.is_climbing()) {
        state_str = "CLIMB";
        state_col = IM_COL32(138, 214, 255, 255);
    } else if (app.qm_state.wall_running) {
        state_str = app.qm_state.wall_weak ? "WALL RUN (WEAK)" : "WALL RUN";
        state_col = IM_COL32(255, 180, 84, 255);
    } else if (app.qm_state.sliding) {
        state_str = "SLIDE";
        state_col = IM_COL32(95, 248, 152, 255);
    } else if (app.player_char.on_ground) {
        state_str = "GROUND";
        state_col = IM_COL32(215, 232, 248, 255);
    }
    return state_str;
}

// Touch version of the pilot and Apex card: the full card would sit on the move stick, and the speed is already shown
// bottom-center. (x, y) is the top-left corner, or the top-right one when align_right is set.
static void draw_movement_touch_card(const SandboxApp& app, ImDrawList* dl, float x, float y, bool align_right, float max_w, float s) {
    ImU32 state_col = 0;
    const char* state_str = movement_hud_state(app, state_col);
    const bool pilot = app.pilot_preset_active();
    char slide[24] = "ready";
    if (!app.qm_params.slide_no_cooldown && app.qm_state.slide_cooldown > 0.0f) std::snprintf(slide, sizeof(slide), "%.1fs", app.qm_state.slide_cooldown);
    char line[96];
    if (pilot) {
        const bool dj_ready = app.qm_state.air_jumps_used < app.qm_params.air_jump_count;
        std::snprintf(line, sizeof(line), "Double jump %s | Slide %s", dj_ready ? "ready" : "used", slide);
    } else {
        char grapple[24] = "ready";
        if (!app.grapple_active()) std::snprintf(grapple, sizeof(grapple), "off");
        else if (app.active_gr_params().cooldown_scale > 0.0f && app.gr_state.cooldown_remaining_sec > 0.0f) std::snprintf(grapple, sizeof(grapple), "%.1fs", app.gr_state.cooldown_remaining_sec);
        else if (app.gr_state.phase != GR_IDLE) std::snprintf(grapple, sizeof(grapple), "in use");
        std::snprintf(line, sizeof(line), "Grapple %s | Slide %s", grapple, slide);
    }
    ImFont* font = ImGui::GetFont();
    const float pad = 8.0f * s;
    float fs = std::max(10.5f, ImGui::GetFontSize() * 0.74f);
    // Sized for the longest text so the card does not change width while moving
    const float want_w = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, pilot ? "Double jump ready | Slide ready" : "Grapple in use | Slide ready").x;
    const float text_w = std::min(want_w, std::max(60.0f, max_w - 2.0f * pad));
    fs = std::max(9.0f, fs * text_w / std::max(1.0f, want_w));
    const float line_h = fs * 1.2f;
    const float bar_h  = 4.0f * s;
    const float box_w  = text_w + 2.0f * pad;
    const ImVec2 p0(align_right ? x - box_w : x, y);
    const ImVec2 p1(p0.x + box_w, y + 2.0f * line_h + bar_h + 3.0f * 4.0f * s);
    dl->AddRectFilled(p0, p1, IM_COL32(12, 16, 24, 188), 6.0f);
    dl->AddRect(p0, p1, IM_COL32(88, 134, 178, 160), 6.0f);
    dl->PushClipRect(p0, p1, true);
    float cy = p0.y + 4.0f * s;
    dl->AddText(font, fs, ImVec2(p0.x + pad, cy), state_col, state_str);
    cy += line_h;
    dl->AddText(font, fs, ImVec2(p0.x + pad, cy), IM_COL32(255, 214, 150, 235), line);
    cy += line_h + 3.0f * s;
    dl->AddRectFilled(ImVec2(p0.x + pad, cy), ImVec2(p1.x - pad, cy + bar_h), IM_COL32(28, 34, 46, 230), 2.0f);
    float bar = 0.0f;
    ImU32 bar_col = 0;
    if (app.qm_state.wall_running) {
        bar = 1.0f - app.qm_state.wall_run_sec / std::max(0.05f, app.qm_params.wall_run_time_limit);
        bar_col = app.qm_state.wall_run_sec > app.qm_params.wall_run_slip_start ? IM_COL32(255, 96, 82, 245) : IM_COL32(255, 180, 84, 240);
    } else if (!pilot && app.apex_traversal.is_mantling()) {
        // Same colors as the full card: green while a superglide or ledge boost can start
        bar = app.apex_traversal.mantle_progress_01();
        bar_col = app.apex_traversal.in_superglide_window() ? IM_COL32(100, 255, 140, 250) : IM_COL32(255, 212, 82, 230);
    } else if (!pilot && app.apex_traversal.can_mantle_jump()) {
        bar = app.apex_traversal.mantle_jump_remaining_sec() / std::max(0.05f, app.apex_traversal_cfg.mantle_jump_window_sec);
        bar_col = IM_COL32(215, 130, 255, 240);
    } else if (!pilot) {
        // Lurch (tap-strafe) time left, brighter during the full-strength part
        const float window = std::max(1e-4f, app.qm_params.tap_strafe_window_sec);
        bar = app.qm_state.tap_strafe_timer / window;
        bar_col = bar >= 1.0f - app.qm_params.tap_strafe_full_sec / window ? IM_COL32(72, 238, 255, 245) : IM_COL32(92, 172, 255, 215);
    }
    bar = std::clamp(bar, 0.0f, 1.0f);
    if (bar > 0.0f) {
        dl->AddRectFilled(ImVec2(p0.x + pad, cy), ImVec2(p0.x + pad + text_w * bar, cy + bar_h), bar_col, 2.0f);
    }
    dl->PopClipRect();
}

static void draw_apex_movement_hud(
    const SandboxApp& app,
    ImDrawList* dl,
    float w,
    float h,
    float speedo_top_y,
    float top_banner_y,
    float safe_l,
    float safe_r,
    float safe_t,
    float safe_b) {
    if (!app.show_apex_hud && !app.apex_practice_mode && !app.apex_course.active) return;

    const float lh = ImGui::GetTextLineHeight();
    const float sc = std::clamp(app.qm_speed_scale, 0.25f, 3.0f);
    const float spd_mps = app.qm_state.horiz_speed * sc;
    const float spd_hu  = spd_mps * kMpsToHu;
    const float vz_mps  = app.qm_state.vel[2];
    const float pk_mps  = app.qm_state.peak_speed * sc;

    // 1. Real-Time Apex Telemetry Card (bottom-left, clean & non-intrusive)
    float telemetry_right_x = safe_l;
    float telemetry_top_y   = h - safe_b;
    const bool touch_card = app.movement_touch_card(); // drawn by draw_movement_touch_card
    if (app.show_apex_hud && !touch_card) {
        ImU32 state_col = 0;
        const char* state_str = movement_hud_state(app, state_col);

        const float card_w = 278.0f;
        const bool show_gr_line = app.skill_button_active();
        const bool pilot = app.pilot_preset_active();
        const float card_h = 18.0f + lh * (3.0f + (show_gr_line ? 1.0f : 0.0f) + (pilot ? 1.0f : 0.0f)) + 38.0f;
        const ImVec2 p0(safe_l + 14.0f, h - safe_b - card_h - 14.0f);
        const ImVec2 p1(p0.x + card_w, p0.y + card_h);
        telemetry_right_x = p1.x;
        telemetry_top_y   = p0.y;

        dl->AddRectFilled(p0, p1, IM_COL32(12, 16, 24, 205), 8.0f);
        dl->AddRect(p0, p1, IM_COL32(88, 134, 178, 175), 8.0f);

        float cy = p0.y + 8.0f;
        const float x0 = p0.x + 10.0f;
        const float x1 = p1.x - 10.0f;

        // Header: APEX HUD + State pill
        dl->AddText(ImVec2(x0, cy), IM_COL32(162, 192, 220, 230), app.pilot_preset_active() ? "PILOT" : "APEX TELEMETRY");
        const ImVec2 st_sz = ImGui::CalcTextSize(state_str);
        const ImVec2 sp0(x1 - st_sz.x - 12.0f, cy - 2.0f);
        const ImVec2 sp1(x1, cy + lh + 2.0f);
        dl->AddRectFilled(sp0, sp1, IM_COL32(26, 36, 52, 230), 4.0f);
        dl->AddRect(sp0, sp1, state_col, 4.0f, 0, 1.2f);
        dl->AddText(ImVec2(sp0.x + 6.0f, cy), state_col, state_str);
        cy += lh + 5.0f;

        // Speed & vertical / accel
        char l1[96], l2[96];
        std::snprintf(l1, sizeof(l1), "%5.2f m/s (%4.0f hu/s)  Pk %.1f", spd_mps, spd_hu, pk_mps);
        std::snprintf(l2, sizeof(l2), "Vz %+5.2f m/s  |  Acc %+5.1f m/s^2", vz_mps, app.horiz_accel_mps2);
        dl->AddText(ImVec2(x0, cy), IM_COL32(244, 250, 255, 255), l1);
        cy += lh + 2.0f;
        dl->AddText(ImVec2(x0, cy), IM_COL32(178, 206, 232, 240), l2);
        cy += lh + 5.0f;

        // Lurch Window Bar (with 0.20s full-strength plateau tick)
        const float bar_w = x1 - x0;
        const float lurch_win = std::max(1e-4f, app.qm_params.tap_strafe_window_sec);
        const float lurch_frac = std::clamp(app.qm_state.tap_strafe_timer / lurch_win, 0.0f, 1.0f);
        const float plateau_frac = std::clamp(1.0f - (app.qm_params.tap_strafe_full_sec / lurch_win), 0.0f, 1.0f);
        dl->AddText(ImVec2(x0, cy), IM_COL32(150, 185, 214, 220), "Lurch");
        const ImVec2 lb0(x0 + 48.0f, cy + 3.0f);
        const ImVec2 lb1(x1, cy + 11.0f);
        dl->AddRectFilled(lb0, lb1, IM_COL32(28, 34, 46, 230), 3.0f);
        if (lurch_frac > 0.0f) {
            const bool in_plateau = (lurch_frac >= plateau_frac);
            dl->AddRectFilled(lb0, ImVec2(lb0.x + (lb1.x - lb0.x) * lurch_frac, lb1.y),
                              in_plateau ? IM_COL32(72, 238, 255, 245) : IM_COL32(92, 172, 255, 215), 3.0f);
        }
        // Tick mark for full-strength plateau boundary
        const float tick_x = lb0.x + (lb1.x - lb0.x) * plateau_frac;
        dl->AddLine(ImVec2(tick_x, lb0.y - 1.5f), ImVec2(tick_x, lb1.y + 1.5f), IM_COL32(255, 230, 110, 230), 1.6f);
        cy += 15.0f;

        // Mantle Progress Bar (final window_sec Superglide/Boost zone highlighted in gold/green)
        const float m_prog = app.apex_traversal.is_mantling() ? app.apex_traversal.mantle_progress_01() : 0.0f;
        const float pull_s = std::max(1e-4f, app.apex_traversal.is_mantling() ? app.apex_traversal.pull_sec()
                                                                             : app.apex_traversal_cfg.qt.pull_sec);
        const float win_start = std::clamp(1.0f - (app.apex_traversal_cfg.qt.window_sec / pull_s), 0.0f, 1.0f);
        dl->AddText(ImVec2(x0, cy), IM_COL32(150, 185, 214, 220), pilot ? "Wall" : "Mantle");
        const ImVec2 mb0(x0 + 48.0f, cy + 3.0f);
        const ImVec2 mb1(x1, cy + 11.0f);
        dl->AddRectFilled(mb0, mb1, IM_COL32(28, 34, 46, 230), 3.0f);
        // Highlight Superglide / Ledge Boost eligible tail zone
        const float zone_x0 = mb0.x + (mb1.x - mb0.x) * win_start;
        if (!pilot) dl->AddRectFilled(ImVec2(zone_x0, mb0.y), mb1, IM_COL32(255, 208, 66, 95), 2.0f);
        if (pilot) {
            // Time left on the wall, turning red once grip starts to go
            if (app.qm_state.wall_running) {
                const float left = std::clamp(1.0f - app.qm_state.wall_run_sec / std::max(0.05f, app.qm_params.wall_run_time_limit), 0.0f, 1.0f);
                const bool slipping = app.qm_state.wall_run_sec > app.qm_params.wall_run_slip_start;
                dl->AddRectFilled(mb0, ImVec2(mb0.x + (mb1.x - mb0.x) * left, mb1.y),
                                  slipping ? IM_COL32(255, 96, 82, 245) : IM_COL32(255, 180, 84, 240), 3.0f);
            }
        } else if (m_prog > 0.0f) {
            const bool in_sg = app.apex_traversal.in_superglide_window();
            dl->AddRectFilled(mb0, ImVec2(mb0.x + (mb1.x - mb0.x) * m_prog, mb1.y),
                              in_sg ? IM_COL32(100, 255, 140, 250) : IM_COL32(255, 212, 82, 230), 3.0f);
        } else if (app.apex_traversal.can_mantle_jump()) {
            const float mj_frac = std::clamp(app.apex_traversal.mantle_jump_remaining_sec() /
                                             std::max(0.05f, app.apex_traversal_cfg.mantle_jump_window_sec), 0.0f, 1.0f);
            dl->AddRectFilled(mb0, ImVec2(mb0.x + (mb1.x - mb0.x) * mj_frac, mb1.y), IM_COL32(215, 130, 255, 240), 3.0f);
        }
        cy += 16.0f;

        if (pilot) {
            char pl[96];
            const bool dj_ready = app.qm_state.air_jumps_used < app.qm_params.air_jump_count;
            if (!app.qm_params.slide_no_cooldown && app.qm_state.slide_cooldown > 0.0f) {
                std::snprintf(pl, sizeof(pl), "Double jump %s | Slide boost %.1fs", dj_ready ? "ready" : "used",
                              app.qm_state.slide_cooldown);
            } else {
                std::snprintf(pl, sizeof(pl), "Double jump %s | Slide boost ready", dj_ready ? "ready" : "used");
            }
            dl->AddText(ImVec2(x0, cy), IM_COL32(255, 214, 150, 235), pl);
            cy += lh;
        }

        // Grapple compact telemetry line
        if (show_gr_line) {
            char gl[96];
            const gr_params_t& gp = app.active_gr_params();
            if (app.stim_chosen()) {
                if (qm_stim_active(&app.stim)) std::snprintf(gl, sizeof(gl), "Stim: %.1fs left", app.stim.speed_left);
                else if (app.stim.recharge_left > 0.0f) std::snprintf(gl, sizeof(gl), "Stim: ready in %.0fs", std::ceil(app.stim.recharge_left));
                else std::snprintf(gl, sizeof(gl), "Stim: ready");
            } else if (gp.cooldown_scale <= 0.0f) {
                if (pilot) std::snprintf(gl, sizeof(gl), "Grapple: unlimited uses");
                else std::snprintf(gl, sizeof(gl), "Grapple: 2D %.1fm | no cooldown | %s", app.gr_state.travel_2d_m,
                                   gr_detach_reason_name(app.gr_state.last_detach_reason));
            } else if (pilot) {
                const int left = gr_charges(&gp, &app.gr_state), full = gr_max_charges(&gp);
                if (left < full) {
                    const float next = (gp.power_cost * static_cast<float>(left + 1) - app.gr_state.power) /
                                           std::max(0.01f, gp.power_regen) * gp.cooldown_scale +
                                       std::max(0.0f, gp.power_regen_delay_sec - app.gr_state.since_pull_sec);
                    std::snprintf(gl, sizeof(gl), "Grapple %d/%d | next in %.0fs", left, full, std::ceil(next));
                } else {
                    std::snprintf(gl, sizeof(gl), "Grapple %d/%d", left, full);
                }
            } else {
                std::snprintf(gl, sizeof(gl), "Grapple: 2D %.1fm | EqCD %.1fs | %s",
                              app.gr_state.travel_2d_m,
                              app.gr_state.apex_cd_equiv_sec,
                              gr_detach_reason_name(app.gr_state.last_detach_reason));
            }
            dl->PushClipRect(p0, p1, true);
            dl->AddText(ImVec2(x0, cy), IM_COL32(142, 224, 245, 230), gl);
            dl->PopClipRect();
        }
        (void)bar_w;
    }

    // 2. Technique Chain Pills (centered above bottom speedometer)
    float chain_top_y = speedo_top_y - 10.0f;
    if ((app.show_apex_hud || app.apex_practice_mode) && !app.technique_toasts.empty()) {
        float total_w = 0.0f;
        const float pad_x = 9.0f;
        const float gap_x = 6.0f;
        std::vector<std::string> texts;
        std::vector<float> widths;
        texts.reserve(app.technique_toasts.size());
        widths.reserve(app.technique_toasts.size());
        for (const auto& tt : app.technique_toasts) {
            std::string s = tt.detail.empty() ? tt.label : (tt.label + " " + tt.detail);
            const float tw = ImGui::CalcTextSize(s.c_str()).x + pad_x * 2.0f;
            total_w += tw;
            texts.push_back(std::move(s));
            widths.push_back(tw);
        }
        total_w += gap_x * static_cast<float>(std::max<size_t>(0, texts.size() - 1));
        float px = std::max(safe_l + 14.0f, (w - total_w) * 0.5f);
        const float pill_h = lh + 8.0f;
        float py = speedo_top_y - pill_h - 10.0f;
        if (app.show_apex_hud && !touch_card && px < telemetry_right_x + 10.0f && (py + pill_h) > (telemetry_top_y - 4.0f)) {
            py = std::min(py, telemetry_top_y - pill_h - 8.0f);
        }
        chain_top_y = py;
        for (size_t i = 0; i < texts.size(); ++i) {
            const auto& tt = app.technique_toasts[i];
            const float fade = std::clamp(tt.time_left / 0.5f, 0.0f, 1.0f);
            const uint32_t c = tt.color_rgba;
            const int r = static_cast<int>((c >> 16) & 0xFFu);
            const int g = static_cast<int>((c >> 8)  & 0xFFu);
            const int b = static_cast<int>( c        & 0xFFu);
            const ImVec2 a0(px, py);
            const ImVec2 a1(px + widths[i], py + pill_h);
            dl->AddRectFilled(a0, a1, IM_COL32(14, 20, 30, static_cast<int>(210 * fade)), 11.0f);
            dl->AddRect(a0, a1, IM_COL32(r, g, b, static_cast<int>(230 * fade)), 11.0f, 0, 1.4f);
            dl->AddText(ImVec2(px + pad_x, py + 4.0f), IM_COL32(r, g, b, static_cast<int>(255 * fade)), texts[i].c_str());
            px += widths[i] + gap_x;
        }
    }

    // 3. Timing Feedback Toast (centered above technique pills)
    if ((app.show_apex_hud || app.apex_practice_mode) && app.timing_toast.time_left > 0.0f && !app.timing_toast.text.empty()) {
        const float fade = std::clamp(app.timing_toast.time_left / 0.55f, 0.0f, 1.0f);
        const ImVec2 ts = ImGui::CalcTextSize(app.timing_toast.text.c_str());
        const float tw = ts.x + 22.0f;
        const float th = ts.y + 10.0f;
        const ImVec2 tp((w - tw) * 0.5f, chain_top_y - th - 8.0f);
        const ImU32 col = timing_grade_color(app.timing_toast.grade, fade);
        dl->AddRectFilled(tp, ImVec2(tp.x + tw, tp.y + th), IM_COL32(14, 18, 28, static_cast<int>(215 * fade)), 6.0f);
        dl->AddRect(tp, ImVec2(tp.x + tw, tp.y + th), col, 6.0f, 0, 1.5f);
        dl->AddText(ImVec2(tp.x + 11.0f, tp.y + 5.0f), col, app.timing_toast.text.c_str());
    }

    // 4. Apex Course HUD (top-center)
    const bool show_course = app.apex_course.active || app.apex_course.finished ||
                             app.last_teleport == TeleportId::ApexCourseStart;
    if (show_course && app.apex_course.total_checkpoints > 0) {
        char c1[128], c2[160];
        if (app.apex_course.finished) {
            std::snprintf(c1, sizeof(c1), "APEX COURSE COMPLETE  |  %.2f s", app.apex_course.run_time_sec);
        } else if (app.apex_course.active) {
            std::snprintf(c1, sizeof(c1), "COURSE %d/%d: %s  |  %.2f s",
                          app.apex_course.current_checkpoint,
                          app.apex_course.total_checkpoints,
                          app.apex_course.current_stage_name(),
                          app.apex_course.run_time_sec);
        } else {
            std::snprintf(c1, sizeof(c1), "APEX COURSE READY  |  Pass Start Gate");
        }
        const bool  stim_run = app.apex_course.stim_run; // these runs have a best time of their own
        const float best = stim_run ? app.apex_course.best_stim_sec : app.apex_course.best_time_sec;
        if (best > 0.0f) {
            std::snprintf(c2, sizeof(c2), "%s: %.2f s  |  Peak: %.1f m/s  |  Air: %.1fs / Gnd: %.1fs",
                          stim_run ? "PB with Stim" : "PB", best, app.apex_course.peak_run_speed_mps,
                          app.apex_course.air_time_sec, app.apex_course.ground_time_sec);
        } else {
            std::snprintf(c2, sizeof(c2), "%s: --  |  Peak: %.1f m/s  |  Air: %.1fs / Gnd: %.1fs", stim_run ? "PB with Stim" : "PB",
                          app.apex_course.peak_run_speed_mps,
                          app.apex_course.air_time_sec, app.apex_course.ground_time_sec);
        }
        const float cw = std::max(ImGui::CalcTextSize(c1).x, ImGui::CalcTextSize(c2).x) + 28.0f;
        const float ch = lh * 2.0f + 18.0f;
        const ImVec2 cp0((w - cw) * 0.5f, top_banner_y);
        const ImVec2 cp1(cp0.x + cw, cp0.y + ch);
        const ImU32 border = app.apex_course.finished ? IM_COL32(92, 255, 148, 220) : IM_COL32(82, 222, 255, 200);
        dl->AddRectFilled(cp0, cp1, IM_COL32(12, 18, 28, 212), 8.0f);
        dl->AddRect(cp0, cp1, border, 8.0f, 0, 1.4f);
        dl->AddText(ImVec2((w - ImGui::CalcTextSize(c1).x) * 0.5f, cp0.y + 6.0f), border, c1);
        dl->AddText(ImVec2((w - ImGui::CalcTextSize(c2).x) * 0.5f, cp0.y + 10.0f + lh), IM_COL32(210, 226, 242, 240), c2);
    }

    // 5. Practice Mode Overlay (Input History, Timing Log, Slow-Mo / Hotkey Bar)
    if (app.apex_practice_mode) {
        // 5a. Top-center Practice Status Bar (below Course HUD if shown)
        {
            const auto& kb = app.input.bindings;
            const char* k_rst = action_key_label(app, kb.quick_reset);
            const char* k_bmk = action_key_label(app, kb.bookmark_save);
            const char* k_slo = action_key_label(app, kb.slowmo_toggle);
            char bar[160];
            if (app.slowmo_active) {
                std::snprintf(bar, sizeof(bar), "SLOW-MO %.2fx  |  %s: Reset%s  |  %s: Bookmark  |  %s: Slow-Mo",
                              app.slowmo_scale, k_rst, app.apex_course.has_bookmark() ? " (BMK)" : "", k_bmk, k_slo);
            } else {
                std::snprintf(bar, sizeof(bar), "PRACTICE MODE  |  %s: Reset%s  |  %s: Bookmark  |  %s: Slow-Mo (%.2fx)",
                              k_rst, app.apex_course.has_bookmark() ? " (BMK)" : "", k_bmk, k_slo, app.slowmo_scale);
            }
            const ImVec2 ts = ImGui::CalcTextSize(bar);
            const float bw = ts.x + 22.0f;
            const float bh = ts.y + 10.0f;
            const float by = top_banner_y + (show_course ? (lh * 2.0f + 24.0f) : 0.0f);
            const ImVec2 bp0((w - bw) * 0.5f, by);
            const ImVec2 bp1(bp0.x + bw, bp0.y + bh);
            const ImU32 brd = app.slowmo_active ? IM_COL32(82, 242, 255, 235) : IM_COL32(140, 175, 210, 175);
            dl->AddRectFilled(bp0, bp1, app.slowmo_active ? IM_COL32(14, 34, 48, 220) : IM_COL32(14, 18, 26, 195), 6.0f);
            dl->AddRect(bp0, bp1, brd, 6.0f, 0, 1.3f);
            dl->AddText(ImVec2(bp0.x + 11.0f, bp0.y + 5.0f),
                        app.slowmo_active ? IM_COL32(120, 248, 255, 255) : IM_COL32(215, 230, 244, 240), bar);
        }

        // 5b. Input History Panel (left side, mid-height, last 16 events)
        {
            const auto& hist = app.input.history();
            const int show_n = std::min(16, hist.size());
            const float panel_w = 152.0f;
            const float panel_h = 26.0f + static_cast<float>(std::max(1, show_n)) * (lh + 2.0f);
            const ImVec2 hp0(safe_l + 14.0f, std::max(safe_t + 84.0f, h * 0.30f));
            const ImVec2 hp1(hp0.x + panel_w, hp0.y + panel_h);
            dl->AddRectFilled(hp0, hp1, IM_COL32(12, 16, 24, 190), 6.0f);
            dl->AddRect(hp0, hp1, IM_COL32(84, 124, 166, 155), 6.0f);
            dl->AddText(ImVec2(hp0.x + 8.0f, hp0.y + 5.0f), IM_COL32(148, 210, 255, 235), "INPUT HISTORY");
            if (show_n == 0) {
                dl->AddText(ImVec2(hp0.x + 8.0f, hp0.y + 22.0f), IM_COL32(140, 156, 174, 190), "(waiting...)");
            } else {
                for (int i = 0; i < show_n; ++i) {
                    const InputHistoryEntry& e = hist.at_recent(i);
                    char row[48];
                    if (e.delta_ms > 0.05f && e.delta_ms < 9999.0f) {
                        std::snprintf(row, sizeof(row), "%-4s  +%5.0f ms", e.tag, e.delta_ms);
                    } else {
                        std::snprintf(row, sizeof(row), "%-4s", e.tag);
                    }
                    const float y = hp0.y + 22.0f + static_cast<float>(i) * (lh + 2.0f);
                    const ImU32 col = (i == 0) ? IM_COL32(115, 248, 195, 255) : IM_COL32(204, 220, 236, 225);
                    dl->AddText(ImVec2(hp0.x + 8.0f, y), col, row);
                }
            }
        }

        // 5c. Timing Feedback Log (right side, mid-height, last 5 entries)
        {
            const int log_n = static_cast<int>(app.timing_log.size());
            const float panel_w = 248.0f;
            const float panel_h = 26.0f + static_cast<float>(std::max(1, log_n)) * (lh + 3.0f);
            const ImVec2 lp0(w - safe_r - panel_w - 14.0f, std::max(safe_t + 84.0f, h * 0.30f));
            const ImVec2 lp1(lp0.x + panel_w, lp0.y + panel_h);
            dl->AddRectFilled(lp0, lp1, IM_COL32(12, 16, 24, 190), 6.0f);
            dl->AddRect(lp0, lp1, IM_COL32(84, 124, 166, 155), 6.0f);
            dl->AddText(ImVec2(lp0.x + 8.0f, lp0.y + 5.0f), IM_COL32(255, 214, 110, 235), "TIMING LOG");
            if (log_n == 0) {
                dl->AddText(ImVec2(lp0.x + 8.0f, lp0.y + 22.0f), IM_COL32(140, 156, 174, 190), "Superglide / Grapple / Bhop");
            } else {
                dl->PushClipRect(lp0, lp1, true);
                for (int i = 0; i < log_n; ++i) {
                    const auto& e = app.timing_log[static_cast<size_t>(log_n - 1 - i)];
                    const float y = lp0.y + 22.0f + static_cast<float>(i) * (lh + 3.0f);
                    dl->AddText(ImVec2(lp0.x + 8.0f, y), timing_grade_color(e.grade, i == 0 ? 1.0f : 0.80f), e.label.c_str());
                }
                dl->PopClipRect();
            }
        }
    }
}

static void draw_curve_graph_widget(const wa_stick_cfg_t& cfg, float live_mag, ImVec2 size) {
    wa_curve_graph_t g{};
    wa_build_curve_graph(&cfg, live_mag, 65, &g);

    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    auto to_pt = [&](float nx, float ny) -> ImVec2 {
        return ImVec2(p0.x + nx * size.x, p1.y - ny * size.y);
    };

    // Background & border
    dl->AddRectFilled(p0, p1, IM_COL32(18, 22, 28, 240), 4.0f);
    dl->AddRect(p0, p1, IM_COL32(95, 110, 130, 220), 4.0f);

    // Inner & outer deadzone bands (non-Classic)
    if (g.inner_deadzone_x > 0.001f) {
        dl->AddRectFilled(p0, ImVec2(p0.x + g.inner_deadzone_x * size.x, p1.y), IM_COL32(210, 70, 70, 52));
    }
    if (g.outer_deadzone_x < 0.999f) {
        dl->AddRectFilled(ImVec2(p0.x + g.outer_deadzone_x * size.x, p0.y), p1, IM_COL32(70, 145, 235, 56));
    }

    // 25 / 50 / 75% grid lines
    for (int i = 0; i < 3; ++i) {
        const float t = g.grid_ticks[i];
        dl->AddLine(to_pt(t, 0.0f), to_pt(t, 1.0f), IM_COL32(255, 255, 255, 28));
        dl->AddLine(to_pt(0.0f, t), to_pt(1.0f, t), IM_COL32(255, 255, 255, 28));
    }

    // Linear reference
    if (g.sample_count >= 2) {
        for (int i = 0; i + 1 < g.sample_count; i += 2) {
            const float x0 = static_cast<float>(i) / static_cast<float>(g.sample_count - 1);
            const float x1 = static_cast<float>(i + 1) / static_cast<float>(g.sample_count - 1);
            dl->AddLine(to_pt(x0, g.linear_norm[i]), to_pt(x1, g.linear_norm[i + 1]), IM_COL32(140, 155, 170, 120), 1.2f);
        }

        // Active response curve
        for (int i = 0; i + 1 < g.sample_count; ++i) {
            const float x0 = static_cast<float>(i) / static_cast<float>(g.sample_count - 1);
            const float x1 = static_cast<float>(i + 1) / static_cast<float>(g.sample_count - 1);
            dl->AddLine(to_pt(x0, g.curve_norm[i]), to_pt(x1, g.curve_norm[i + 1]), IM_COL32(76, 224, 168, 255), 2.4f);
        }
    }

    // Anti-deadzone step at the inner deadzone (output jumps from 0 to anti_deadzone_y)
    if (g.anti_deadzone_y > 0.001f) {
        dl->AddLine(to_pt(g.inner_deadzone_x, 0.0f), to_pt(g.inner_deadzone_x, g.anti_deadzone_y),
                    IM_COL32(76, 224, 168, 255), 2.4f);
    }

    // Custom Bezier control handles
    if (g.has_custom_handles) {
        const ImVec2 a0 = to_pt(g.anchor0[0],  g.anchor0[1]);
        const ImVec2 c1 = to_pt(g.control1[0], g.control1[1]);
        const ImVec2 c2 = to_pt(g.control2[0], g.control2[1]);
        const ImVec2 a1 = to_pt(g.anchor1[0],  g.anchor1[1]);
        dl->AddLine(a0, c1, IM_COL32(255, 195, 80, 180), 1.4f);
        dl->AddLine(a1, c2, IM_COL32(255, 195, 80, 180), 1.4f);
        dl->AddCircleFilled(c1, 4.5f, IM_COL32(255, 195, 80, 255));
        dl->AddCircleFilled(c2, 4.5f, IM_COL32(255, 195, 80, 255));
    }

    // Live stick deflection marker
    if (g.has_live_marker) {
        const ImVec2 lm = to_pt(g.live_x, g.live_y);
        dl->AddCircleFilled(lm, 4.8f, IM_COL32(255, 95, 95, 255));
        dl->AddCircle(lm, 6.8f, IM_COL32(255, 255, 255, 220), 12, 1.5f);
    }

    char ylbl[48];
    std::snprintf(ylbl, sizeof(ylbl), "Response (y_max %.2fx)", g.y_max);
    dl->AddText(ImVec2(p0.x + 6.0f, p0.y + 4.0f), IM_COL32(200, 212, 226, 215), ylbl);
    ImGui::Dummy(size);
}

// Plain-language slope readout + warnings from wa_curve_graph_t (non-Classic curves)
static const char* curve_start_word(float s) {
    if (s < WA_SLOPE_DEAD_START) return "Dead start";
    if (s < 0.6f)  return "Gentle start";
    if (s < 0.95f) return "Soft start";
    if (s <= 1.05f) return "Even start";
    return "Quick start";
}

static const char* curve_edge_word(float s) {
    if (s > WA_SLOPE_STEEP_EDGE) return "very steep edge";
    if (s > 1.5f)  return "quick edge";
    if (s > 1.05f) return "firm edge";
    if (s >= 0.95f) return "even edge";
    return "soft edge";
}

static void format_slope(char* buf, size_t n, float s) {
    if (s >= WA_SLOPE_INFINITE) std::snprintf(buf, n, "vertical");
    else                        std::snprintf(buf, n, "%.2fx", s);
}

static void draw_curve_slope_readout(const wa_stick_cfg_t& cfg) {
    if (cfg.curve == WA_CURVE_CLASSIC) return;
    wa_curve_graph_t g{};
    wa_build_curve_graph(&cfg, 0.0f, 2, &g);
    char a[24], b[24];
    format_slope(a, sizeof(a), g.start_slope);
    format_slope(b, sizeof(b), g.end_slope);
    ImGui::TextDisabled("%s (%s) -> %s (%s), peak %.2fx",
                        curve_start_word(g.start_slope), a, curve_edge_word(g.end_slope), b, g.peak_slope);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Slope of the curve vs linear (1.00x = 1:1) at the start of travel, at full\n"
                          "deflection, and its steepest point. Ignores sensitivity and deadzones.");
    }
    const ImVec4 warn(1.0f, 0.72f, 0.30f, 1.0f);
    if (g.warn_dead_start) ImGui::TextColored(warn, "The first part of travel will feel dead");
    if (g.warn_steep_edge) ImGui::TextColored(warn, "Very steep at the edge: small shakes become big turns");
}

static void draw_stick_visualizer_widget(
    const wa_stick_cfg_t& cfg,
    const float raw_xy[2],
    const float out_xy[2],
    float side_px) {
    const ImVec2 size(side_px, side_px);
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p0, p1, IM_COL32(18, 22, 28, 240), 4.0f);
    dl->AddRect(p0, p1, IM_COL32(95, 110, 130, 220), 4.0f);

    const ImVec2 center(p0.x + size.x * 0.5f, p0.y + size.y * 0.5f + 4.0f);
    const float radius = size.x * 0.40f;

    auto stick_to_pt = [&](float x, float y) -> ImVec2 {
        return ImVec2(center.x + x * radius, center.y - y * radius);
    };

    // Axes
    dl->AddLine(ImVec2(center.x - radius, center.y), ImVec2(center.x + radius, center.y), IM_COL32(255, 255, 255, 36));
    dl->AddLine(ImVec2(center.x, center.y - radius), ImVec2(center.x, center.y + radius), IM_COL32(255, 255, 255, 36));

    // Outer unit circle (1.0)
    dl->AddCircle(center, radius, IM_COL32(145, 160, 180, 175), 48, 1.3f);

    // Outer & inner deadzone rings (active for non-Classic curves)
    const bool classic = (cfg.curve == WA_CURVE_CLASSIC);
    const float dz_in  = classic ? 0.0f : std::clamp(cfg.inner_deadzone, 0.0f, 0.40f);
    const float dz_out = classic ? 1.0f : std::clamp(cfg.outer_deadzone, std::min(1.0f, dz_in + 0.05f), 1.0f);

    if (dz_out < 0.999f) {
        dl->AddCircle(center, radius * dz_out, IM_COL32(82, 168, 255, 220), 48, 1.5f);
    }
    if (dz_in > 0.001f) {
        const float r_in = std::max(2.0f, radius * dz_in);
        dl->AddCircleFilled(center, r_in, IM_COL32(225, 78, 78, 72), 32);
        dl->AddCircle(center, r_in, IM_COL32(235, 92, 92, 220), 32, 1.4f);
    }

    // Live raw stick vector & dot (coral-orange)
    const float rx = std::clamp(raw_xy[0], -1.0f, 1.0f);
    const float ry = std::clamp(raw_xy[1], -1.0f, 1.0f);
    const ImVec2 raw_pt = stick_to_pt(rx, ry);
    if (std::hypot(rx, ry) > 0.005f) {
        dl->AddLine(center, raw_pt, IM_COL32(255, 118, 92, 185), 1.6f);
    }
    dl->AddCircleFilled(raw_pt, 4.2f, IM_COL32(255, 108, 84, 255));

    // Post-weighty-aim scaled output vector & dot (mint green, normalized by y_max and radially clamped)
    const float y_max = std::max(1.0f, cfg.sensitivity);
    float ox = out_xy[0] / y_max;
    float oy = out_xy[1] / y_max;
    const float omag = std::hypot(ox, oy);
    if (omag > 1.0f) {
        ox /= omag;
        oy /= omag;
    }
    const ImVec2 out_pt = stick_to_pt(ox, oy);
    if (omag > 0.005f) {
        dl->AddLine(center, out_pt, IM_COL32(76, 232, 168, 235), 2.2f);
    }
    dl->AddCircleFilled(out_pt, 4.6f, IM_COL32(76, 232, 168, 255));
    dl->AddCircle(out_pt, 6.2f, IM_COL32(255, 255, 255, 185), 16, 1.2f);

    // Compact title & deadzone labels
    char hdr[48];
    std::snprintf(hdr, sizeof(hdr), "Stick DZ %.2f/%.2f", dz_in, dz_out);
    dl->AddText(ImVec2(p0.x + 6.0f, p0.y + 4.0f), IM_COL32(200, 212, 226, 215), hdr);

    char ftr[48];
    std::snprintf(ftr, sizeof(ftr), "R:%.2f,%.2f O:%.2f,%.2f", raw_xy[0], raw_xy[1], out_xy[0], out_xy[1]);
    dl->AddText(ImVec2(p0.x + 5.0f, p1.y - 16.0f), IM_COL32(165, 188, 210, 220), ftr);
    ImGui::Dummy(size);
}

static void draw_reticle_shape(ImDrawList* dl, float rx, float ry, const ReticleConfig& rc) {
    const float alpha_f = std::clamp(rc.opacity, 0.10f, 1.0f);
    const int   a_fill  = static_cast<int>(alpha_f * 255.0f + 0.5f);
    const int   a_out   = static_cast<int>(std::min(1.0f, alpha_f * 0.96f) * 255.0f + 0.5f);
    const ImU32 col = IM_COL32(
        static_cast<int>(std::clamp(rc.color[0], 0.0f, 1.0f) * 255.0f + 0.5f),
        static_cast<int>(std::clamp(rc.color[1], 0.0f, 1.0f) * 255.0f + 0.5f),
        static_cast<int>(std::clamp(rc.color[2], 0.0f, 1.0f) * 255.0f + 0.5f),
        a_fill);
    const ImU32 out_col = IM_COL32(0, 0, 0, a_out);

    const float arm  = std::clamp(rc.arm_size, 2.0f, 32.0f);
    const float gap  = std::clamp(rc.gap, 0.0f, 100.0f);
    const float ht   = std::clamp(rc.thickness, 1.0f, 6.0f) * 0.5f;
    const float ot   = rc.outline ? std::clamp(rc.outline_thickness, 0.5f, 4.0f) : 0.0f;
    const float dotr = std::clamp(rc.dot_size, 0.0f, 8.0f);

    const bool has_arms   = (rc.style == ReticleStyle::CrosshairDot || rc.style == ReticleStyle::Crosshair);
    const bool has_circle = (rc.style == ReticleStyle::CircleDot);
    const bool has_dot    = (rc.style == ReticleStyle::CrosshairDot || rc.style == ReticleStyle::Dot || rc.style == ReticleStyle::CircleDot) && dotr > 0.1f;

    auto arm_rect = [&](int idx, float pad, ImU32 c) {
        if (idx == 0) dl->AddRectFilled(ImVec2(rx - gap - arm - pad, ry - ht - pad), ImVec2(rx - gap + pad, ry + ht + pad), c);
        if (idx == 1) dl->AddRectFilled(ImVec2(rx + gap - pad, ry - ht - pad), ImVec2(rx + gap + arm + pad, ry + ht + pad), c);
        if (idx == 2) dl->AddRectFilled(ImVec2(rx - ht - pad, ry - gap - arm - pad), ImVec2(rx + ht + pad, ry - gap + pad), c);
        if (idx == 3) dl->AddRectFilled(ImVec2(rx - ht - pad, ry + gap - pad), ImVec2(rx + ht + pad, ry + gap + arm + pad), c);
    };

    // Pass 1: Solid dark outlines underneath so strokes stay crisp on bright & dark surfaces
    if (rc.outline && ot > 0.0f) {
        if (has_arms) {
            for (int i = 0; i < 4; ++i) arm_rect(i, ot, out_col);
        }
        if (has_circle) {
            const float rad = std::max(3.0f, arm + gap * 0.5f);
            dl->AddCircle(ImVec2(rx, ry), rad, out_col, 40, ht * 2.0f + ot * 2.0f);
        }
        if (has_dot) {
            dl->AddCircleFilled(ImVec2(rx, ry), dotr + ot, out_col, 24);
        }
    }

    // Pass 2: Bright high-contrast colored fill on top
    if (has_arms) {
        for (int i = 0; i < 4; ++i) arm_rect(i, 0.0f, col);
    }
    if (has_circle) {
        const float rad = std::max(3.0f, arm + gap * 0.5f);
        dl->AddCircle(ImVec2(rx, ry), rad, col, 40, ht * 2.0f);
    }
    if (has_dot) {
        dl->AddCircleFilled(ImVec2(rx, ry), dotr, col, 24);
    }
}

static void draw_reticle_preview_swatch(const ReticleConfig& rc) {
    const ImVec2 size(118.0f, 52.0f);
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    const float  mid_x = p0.x + size.x * 0.5f;
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Split bright / dark background to inspect contrast on both surfaces simultaneously
    dl->AddRectFilled(p0, ImVec2(mid_x, p1.y), IM_COL32(215, 224, 234, 255), 3.0f, ImDrawFlags_RoundCornersLeft);
    dl->AddRectFilled(ImVec2(mid_x, p0.y), p1, IM_COL32(24, 28, 36, 255), 3.0f, ImDrawFlags_RoundCornersRight);
    dl->AddRect(p0, p1, IM_COL32(95, 110, 130, 220), 3.0f);
    dl->PushClipRect(p0, p1, true);
    draw_reticle_shape(dl, mid_x, p0.y + size.y * 0.5f, rc);
    dl->PopClipRect();
    ImGui::Dummy(size);
}

// First play: gyro aim is on and a gyro was found, but no calibration has settled yet and the
// player has not answered the prompt (persisted as wa_gyro_calib_prompted).
static bool gyro_calibration_prompt_wanted(const SandboxApp& app) {
    return !app.gyro_calib_prompted && !app.fpv_mode &&
           app.gyro_aim_active() &&
           wa_gyro_status(&app.wa_player.gyro_state) == WA_GYRO_STATUS_UNCALIBRATED;
}

static void draw_scope_overlay(ImDrawList* dl, float w, float h, float cx, float cy, float alpha) {
    const int A = static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f);
    const ImU32 black = IM_COL32(0, 0, 0, A);
    const ImU32 ink = IM_COL32(6, 8, 10, A);
    const float r = 0.46f * std::min(w, h);
    const float big = (w + h) * 2.0f;
    const ImVec2 c(cx, cy);
    // Everything outside the lens is black (thick ring), then a soft dark rim
    dl->AddCircle(c, r + big * 0.5f, black, 160, big);
    dl->AddCircle(c, r + 4.0f, IM_COL32(0, 0, 0, A * 3 / 4), 160, 10.0f);
    dl->AddCircle(c, r - 2.0f, IM_COL32(0, 0, 0, A / 3), 160, 4.0f);
    // Duplex reticle: thick outer posts, fine centre cross, small stadia dots, red centre dot
    const float inner = r * 0.38f;
    dl->AddLine(ImVec2(cx - r, cy), ImVec2(cx - inner, cy), ink, 5.0f);
    dl->AddLine(ImVec2(cx + inner, cy), ImVec2(cx + r, cy), ink, 5.0f);
    dl->AddLine(ImVec2(cx, cy + inner), ImVec2(cx, cy + r), ink, 5.0f);
    dl->AddLine(ImVec2(cx, cy - r), ImVec2(cx, cy - inner), ink, 5.0f);
    dl->AddLine(ImVec2(cx - inner, cy), ImVec2(cx + inner, cy), ink, 1.4f);
    dl->AddLine(ImVec2(cx, cy - inner), ImVec2(cx, cy + inner), ink, 1.4f);
    for (int i = 1; i <= 4; ++i) {
        const float d = inner * 0.22f * static_cast<float>(i);
        dl->AddCircleFilled(ImVec2(cx + d, cy), 2.0f, ink, 8);
        dl->AddCircleFilled(ImVec2(cx - d, cy), 2.0f, ink, 8);
        dl->AddCircleFilled(ImVec2(cx, cy + d), 2.0f, ink, 8);
    }
    dl->AddCircleFilled(c, 2.2f, IM_COL32(255, 40, 30, A), 12);
}

// Sniper bolt cycle feedback. Hip / partial ADS: a thin amber arc fills clockwise around the reticle
// over the fire interval. Full scope (viewmodel hidden): the same arc around the scope centre, and the
// red centre dot is dimmed until the bolt locks. When it locks (next shot allowed) a quick green ring
// pops outward with four ticks, the centre dot flares and, scoped, the lens rim glints.
// mods/pilot-guns weapon: hip cone around the crosshair, rounds left, reload progress
static void draw_pilot_gun_hud(const SandboxApp& app, ImDrawList* dl, float cx, float cy, float w, float h) {
    const pg_gun* g = weapon_gun(app.weapon());
    const pg_state& st = app.pilot_state();
    const float s = std::max(1.0f, ImGui::GetFontSize() / 16.0f);
    const float px_per_tan = 0.5f * h / std::tan(0.5f * std::max(1.0f, app.current_world_fovy) * kDegToRad);

    const bool scoped = app.scope_view_active();
    const ImU32 mark_dark = IM_COL32(0, 0, 0, 150), mark_lit = IM_COL32(255, 255, 255, 210);
    // Cone blast: a ring around everything it hits, aimed or not
    if (g->cone_scale > 0.0f) {
        const float r = px_per_tan * std::tan(pg_cone_half_deg(g, app.pilot.out.spread_deg) * kDegToRad);
        for (int i = 0; i < 4; ++i) {
            const float a = (0.25f + 0.5f * static_cast<float>(i)) * kPi;
            dl->PathArcTo(ImVec2(cx, cy), r, a - 0.5f, a + 0.5f, 16);
            dl->PathStroke(mark_dark, ImDrawFlags_None, 3.5f * s);
            dl->PathArcTo(ImVec2(cx, cy), r, a - 0.5f, a + 0.5f, 16);
            dl->PathStroke(mark_lit, ImDrawFlags_None, 1.6f * s);
        }
    }
    // Fixed pattern: a dot where every bolt goes that you can see
    if (g->bolts > 1) {
        const float k = px_per_tan * (g->pattern_hip + (g->pattern_ads - g->pattern_hip) * st.zoom);
        for (int i = 0; i < std::min(g->bolts, PG_MAX_BOLTS); ++i) {
            if (g->faint_bolts >> i & 1u) continue;
            const ImVec2 p(cx + g->bolt_at[i][0] * k, cy - g->bolt_at[i][1] * k);
            dl->AddCircleFilled(p, 3.0f * s, mark_dark, 12);
            dl->AddCircleFilled(p, 1.9f * s, mark_lit, 12);
        }
    }
    // Charge and speed-up fill an arc on the right, heat one on the left
    auto gauge = [&](bool left, float frac, ImU32 col) {
        const float r = 30.0f * s, from = left ? 0.75f * kPi : 0.25f * kPi, to = left ? 1.25f * kPi : -0.25f * kPi;
        dl->PathArcTo(ImVec2(cx, cy), r, from, to, 24);
        dl->PathStroke(IM_COL32(0, 0, 0, 120), ImDrawFlags_None, 6.0f * s);
        dl->PathArcTo(ImVec2(cx, cy), r, from, from + (to - from) * std::clamp(frac, 0.0f, 1.0f), 24);
        dl->PathStroke(col, ImDrawFlags_None, 3.5f * s);
    };
    if (g->charge_sec > 0.0f && app.pilot.out.charge_frac > 0.0f)
        gauge(false, app.pilot.out.charge_frac, app.pilot.out.charge_frac >= 1.0f ? IM_COL32(120, 255, 170, 255) : IM_COL32(255, 178, 80, 240));
    if (g->fire_rate_max_per_sec > 0.0f && app.pilot.out.speedup_frac > 0.0f) gauge(false, app.pilot.out.speedup_frac, IM_COL32(110, 210, 255, 235));
    if (g->refill_per_sec > 0.0f && app.pilot.out.heat_frac > 0.0f)
        gauge(true, app.pilot.out.heat_frac, app.pilot.out.heat_frac > 0.8f ? IM_COL32(255, 80, 60, 255) : IM_COL32(255, 170, 70, 235));

    // Four ticks on the edge of the cone: about 6 bullets in 7 land inside them
    const float hip = g->cone_scale > 0.0f || scoped ? 0.0f : 1.0f - st.zoom;
    if (hip > 0.02f && (app.pilot.out.spread_deg > 0.0f || g->bolts <= 1)) {
        const float r = std::max(5.0f * s, px_per_tan * std::tan(0.5f * app.pilot.out.spread_deg * kDegToRad));
        const float len = 6.0f * s;
        const ImU32 dark = IM_COL32(0, 0, 0, static_cast<int>(150.0f * hip)), lit = IM_COL32(255, 255, 255, static_cast<int>(225.0f * hip));
        const ImVec2 d[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const ImVec2& v : d) {
            const ImVec2 a(cx + v.x * r, cy + v.y * r), b(cx + v.x * (r + len), cy + v.y * (r + len));
            dl->AddLine(a, b, dark, 3.5f * s);
            dl->AddLine(a, b, lit, 1.6f * s);
        }
    }

    // Rounds: bottom right on desktop; on touch the corner holds buttons, so under the crosshair
    ImFont* font = ImGui::GetFont();
    const bool touch = app.touch_controls_enabled;
    const float fs = ImGui::GetFontSize() * (touch ? 1.1f : 2.0f);
    char rounds[32];
    const bool unlimited = app.ammo_unlimited();
    if (unlimited) std::snprintf(rounds, sizeof(rounds), "Unlimited");
    else if (g->no_magazine && g->spare_ammo > 0) std::snprintf(rounds, sizeof(rounds), "%d", st.spare);
    else if (g->no_magazine) std::snprintf(rounds, sizeof(rounds), "Endless");
    else if (g->spare_ammo > 0) std::snprintf(rounds, sizeof(rounds), "%d / %d  +%d", st.ammo, g->clip_size, st.spare);
    else                   std::snprintf(rounds, sizeof(rounds), "%d / %d", st.ammo, g->clip_size);
    const ImVec2 rs = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, rounds);
    const ImVec2 ns = ImGui::CalcTextSize(g->name);
    const float box_w = std::max({rs.x, ns.x, 110.0f * s});
    const float x1 = touch ? w * 0.5f + 0.5f * box_w : w - 28.0f * s;
    const float y1 = touch ? h * 0.66f : h - 34.0f * s;
    auto text = [&](float size, float width, float y, ImU32 col, const char* t) {
        const ImVec2 p(x1 - (touch ? 0.5f * (box_w + width) : width), y);
        dl->AddText(font, size, ImVec2(p.x + 1.5f, p.y + 1.5f), IM_COL32(0, 0, 0, 190), t);
        dl->AddText(font, size, p, col, t);
    };
    const bool low = unlimited ? false : g->no_magazine ? g->spare_ammo > 0 && st.spare * 4 <= g->spare_ammo : st.ammo * 4 <= g->clip_size;
    text(fs, rs.x, y1 - rs.y, low ? IM_COL32(255, 120, 90, 255) : IM_COL32(245, 250, 255, 255), rounds);
    if (!touch) text(ImGui::GetFontSize(), ns.x, y1 - rs.y - ns.y - 2.0f * s, IM_COL32(175, 205, 232, 240), g->name);
    if (app.pilot.out.reload_frac >= 0.0f) {
        const ImVec2 a(x1 - box_w, y1 + 5.0f * s), b(x1, y1 + 10.0f * s);
        dl->AddRectFilled(a, b, IM_COL32(20, 26, 34, 200), 2.0f);
        dl->AddRectFilled(a, ImVec2(a.x + box_w * app.pilot.out.reload_frac, b.y), IM_COL32(255, 214, 120, 255), 2.0f);
        const char* tag = g->refill_per_sec > 0.0f ? "OVERHEATED" : "RELOADING";
        const ImVec2 ts = ImGui::CalcTextSize(tag);
        dl->AddText(ImVec2(cx - 0.5f * ts.x + 1.0f, cy + 71.0f * s), IM_COL32(0, 0, 0, 180), tag);
        dl->AddText(ImVec2(cx - 0.5f * ts.x, cy + 70.0f * s), IM_COL32(255, 214, 120, 235), tag);
    }
}

static bool aim_point_px(const SandboxApp& app, Vec3 p, float w, float h, ImVec2& out, float& px_per_m);

// Grenade in hand: which, how many, when the next one is there; and how far it is cooked
static void draw_grenade_hud(const SandboxApp& app, ImDrawList* dl, float cx, float cy, float w, float h) {
    if (!app.nades_usable()) return;
    const NadeRig& n = app.nades;
    const gn_type& g = n.data[n.kind];
    const float s = std::max(1.0f, ImGui::GetFontSize() / 16.0f), lh = ImGui::GetTextLineHeight();
    const bool touch = app.touch_controls_enabled;
    const int have = gn_hand_count(&n.hand, n.kind), out = n.satchels();
    char text[96];
    if (app.ammo_unlimited()) std::snprintf(text, sizeof(text), "%s  Unlimited", g.name);
    else std::snprintf(text, sizeof(text), "%s  %d / %d", g.name, have, g.carried);
    if (!touch) {
        const size_t used = std::strlen(text);
        std::snprintf(text + used, sizeof(text) - used, "   [%s]", app.input.has_gamepad() && app.assist.last_used == ASST_STICK ? "Y" : key_short_label(ControlBindings::kThrowKey));
    }
    const ImVec2 ts = ImGui::CalcTextSize(text);
    // Above the rounds on desktop; on touch under them, small
    const float x1 = touch ? 0.5f * (w + ts.x) : w - 28.0f * s;
    const float y0 = touch ? h * 0.66f + 14.0f * s : h - 34.0f * s - 3.0f * lh - 20.0f * s;
    const ImU32 ink = n.empty_note > 0.0f || (have == 0 && !app.ammo_unlimited()) ? IM_COL32(255, 130, 100, 245) : n.changed_note > 0.0f ? IM_COL32(255, 214, 120, 255) : IM_COL32(205, 224, 240, 235);
    dl->AddText(ImVec2(x1 - ts.x + 1.5f, y0 + 1.5f), IM_COL32(0, 0, 0, 190), text);
    dl->AddText(ImVec2(x1 - ts.x, y0), ink, text);
    if (!app.ammo_unlimited() && have < g.carried) {
        const float part = std::clamp(n.hand.have[n.kind] - static_cast<float>(have), 0.0f, 1.0f), bw = std::max(70.0f * s, 0.6f * ts.x);
        const ImVec2 a(x1 - bw, y0 + lh + 2.0f * s), b(x1, y0 + lh + 5.0f * s);
        dl->AddRectFilled(a, b, IM_COL32(20, 26, 34, 200), 2.0f);
        dl->AddRectFilled(a, ImVec2(a.x + bw * part, b.y), IM_COL32(120, 205, 255, 235), 2.0f);
    }
    auto centre = [&](float y, ImU32 col, const char* t) {
        const ImVec2 size = ImGui::CalcTextSize(t);
        dl->AddText(ImVec2(cx - 0.5f * size.x + 1.0f, y + 1.0f), IM_COL32(0, 0, 0, 180), t);
        dl->AddText(ImVec2(cx - 0.5f * size.x, y), col, t);
    };
    if (n.busy() && g.cooks && n.cook > 0.0f) {
        const float r = 38.0f * s;
        const ImU32 col = n.cook > 0.75f ? IM_COL32(255, 90, 60, 255) : IM_COL32(255, 200, 90, 240);
        dl->PathArcTo(ImVec2(cx, cy), r, 0.0f, 2.0f * kPi, 40);
        dl->PathStroke(IM_COL32(0, 0, 0, 110), ImDrawFlags_Closed, 6.0f * s);
        dl->PathArcTo(ImVec2(cx, cy), r, -0.5f * kPi, -0.5f * kPi + 2.0f * kPi * (1.0f - n.cook), 40);
        dl->PathStroke(col, ImDrawFlags_None, 3.5f * s);
    }
    if (n.empty_note > 0.0f) {
        std::snprintf(text, sizeof(text), "No %s left, wait for the bar", g.name);
        centre(cy + 88.0f * s, IM_COL32(255, 150, 120, 235), text);
    } else if (out > 0) {
        if (touch) std::snprintf(text, sizeof(text), out == 1 ? "%d Satchel out: tap Set off" : "%d Satchels out: tap Set off", out);
        else if (n.kind == GN_SATCHEL) std::snprintf(text, sizeof(text), out == 1 ? "%d Satchel out: hold the throw button to set it off" : "%d Satchels out: hold the throw button to set them off", out);
        else std::snprintf(text, sizeof(text), "%d Satchel%s out: go back to the Satchel to set off", out, out == 1 ? "" : "s");
        centre(cy + 88.0f * s, IM_COL32(255, 210, 130, 225), text);
    }
}

// Archer: a ring that closes on an armoured target while it locks
static void draw_archer_hud(const SandboxApp& app, ImDrawList* dl, float cx, float cy, float w, float h) {
    const float s = std::max(1.0f, ImGui::GetFontSize() / 16.0f);
    const sl_state& st = app.archer.st;
    bool any = false;
    for (int n = 0; n < st.count; ++n) {
        const sl_lock& l = st.lock[n];
        const ArmourTarget* t = app.blasts.armour.standing(l.id);
        ImVec2 c;
        float k = 0.0f;
        if (!t || !aim_point_px(app, t->middle(), w, h, c, k)) continue;
        any = true;
        const float part = std::clamp(l.progress / static_cast<float>(std::max(1, l.need)), 0.0f, 1.0f);
        const bool full = part >= 0.999f;
        const ImU32 col = full ? IM_COL32(255, 70, 60, 255) : IM_COL32(255, 190, 90, 240);
        const float r = std::max(12.0f * s, 1.6f * k) * (1.6f - 0.6f * part);
        for (int i = 0; i < 4; ++i) {
            const float a = (0.25f + 0.5f * static_cast<float>(i)) * kPi;
            dl->PathArcTo(c, r, a - 0.75f * part, a + 0.75f * part + 0.02f, 16);
            dl->PathStroke(col, ImDrawFlags_None, 3.0f * s);
        }
        if (full) {
            const ImVec2 ts = ImGui::CalcTextSize("LOCKED");
            dl->AddText(ImVec2(c.x - 0.5f * ts.x, c.y + r + 6.0f * s), col, "LOCKED");
        }
    }
    if (!any && app.pilot.aiming) {
        const char* t = app.blasts.armour.on ? "NO TARGET" : "NO TARGET - switch on the Armoured Targets in Titanfall 2 > Explosions";
        const ImVec2 ts = ImGui::CalcTextSize(t);
        dl->AddText(ImVec2(cx - 0.5f * ts.x + 1.0f, cy + 53.0f * s), IM_COL32(0, 0, 0, 180), t);
        dl->AddText(ImVec2(cx - 0.5f * ts.x, cy + 52.0f * s), IM_COL32(255, 190, 120, 230), t);
    }
}

// The group of the weapon just picked: which ones are in it, and which groups lie beside it
static void draw_weapon_strip(const SandboxApp& app, ImDrawList* dl, float w, float h) {
    const float a = std::clamp(app.weapon_strip_timer / 0.35f, 0.0f, 1.0f);
    if (a <= 0.0f) return;
    const float s = std::max(1.0f, ImGui::GetFontSize() / 16.0f), pad = 9.0f * s, lh = ImGui::GetTextLineHeight();
    const int group = weapon_group(app.current_weapon);
    std::vector<WeaponId> list;
    float width = 0.0f;
    for (int i = 0; i < kWeaponCount; ++i) {
        const WeaponId id = static_cast<WeaponId>(i);
        if (weapon_group(id) != group) continue;
        list.push_back(id);
        width += ImGui::CalcTextSize(weapon_short_name(id)).x + 2.0f * pad;
    }
    auto alpha = [&](int v) { return static_cast<int>(static_cast<float>(v) * a); };
    char title[96];
    std::snprintf(title, sizeof(title), "%s  <  %s  >  %s", weapon_group_name((group + kWeaponGroups - 1) % kWeaponGroups), weapon_group_name(group),
                  weapon_group_name((group + 1) % kWeaponGroups));
    const ImVec2 ts = ImGui::CalcTextSize(title);
    const float y = h * 0.17f, half = 0.5f * std::max(width, ts.x + 2.0f * pad);
    dl->AddRectFilled(ImVec2(0.5f * w - half - pad, y - 5.0f * s), ImVec2(0.5f * w + half + pad, y + 2.0f * lh + 14.0f * s), IM_COL32(10, 15, 22, alpha(205)), 7.0f * s);
    dl->AddText(ImVec2(0.5f * (w - ts.x), y), IM_COL32(150, 180, 208, alpha(235)), title);
    float x = 0.5f * (w - width);
    const float y1 = y + lh + 6.0f * s;
    for (const WeaponId id : list) {
        const char* name = weapon_short_name(id);
        const float tw = ImGui::CalcTextSize(name).x + 2.0f * pad;
        const bool now = id == app.current_weapon;
        if (now) dl->AddRectFilled(ImVec2(x, y1 - 2.0f * s), ImVec2(x + tw, y1 + lh + 3.0f * s), IM_COL32(245, 190, 84, alpha(235)), 4.0f * s);
        dl->AddText(ImVec2(x + pad, y1), now ? IM_COL32(20, 22, 26, alpha(255)) : IM_COL32(236, 243, 250, alpha(245)), name);
        x += tw;
    }
}

// Screen position of a world point and pixels per unit of tangent there; false behind the camera
static bool aim_point_px(const SandboxApp& app, Vec3 p, float w, float h, ImVec2& out, float& px_per_m) {
    const CameraBasis b = app.view_basis();
    const Vec3 d = p - app.eye_position();
    const float z = dot(d, b.forward);
    if (z < 0.1f) return false;
    const float k = 0.5f * h / std::tan(0.5f * std::max(1.0f, app.current_world_fovy) * kDegToRad) / z;
    out = ImVec2(0.5f * w + dot(d, b.right) * k, 0.5f * h - dot(d, b.up) * k);
    px_per_m = k;
    return true;
}

// Aim assist overlay: around each target the slowdown area (inner) and the follow area (outer); the current target is lit
static void draw_aim_assist_overlay(const SandboxApp& app, ImDrawList* dl, float w, float h) {
    const asst_cfg& cfg = app.assist.cfg;
    for (const AimTarget& t : app.assist.targets) {
        ImVec2 c;
        float k = 0.0f;
        if (!t.center_clear || !aim_point_px(app, t.center(), w, h, c, k)) continue;
        const bool held = app.assist.out.target == t.id;
        const float radius = t.radius();
        const float outer = (held && app.assist.out.outer_radius > 0.0f ? app.assist.out.outer_radius : radius) * k;
        const float inner = radius * cfg.inner_scale * k, up = radius * cfg.inner_offset * k;
        const ImU32 area = held ? IM_COL32(90, 220, 255, 230) : IM_COL32(200, 210, 220, 90);
        const ImU32 core = held && app.assist.out.region == ASST_INNER ? IM_COL32(255, 200, 80, 240) : area;
        dl->AddCircle(c, outer, area, 64, 1.5f);
        // The slowdown area is a circle swept a little up and down
        dl->PathArcTo(ImVec2(c.x, c.y - up), inner, kPi, 2.0f * kPi, 24);
        dl->PathArcTo(ImVec2(c.x, c.y + up), inner, 0.0f, kPi, 24);
        dl->PathStroke(core, ImDrawFlags_Closed, 1.5f);
    }
    char text[160];
    std::snprintf(text, sizeof(text), "Aim assist, %s: %s | speed x%.2f | turn %+.2f %+.2f", app.assist.out.device < 0 ? "no device yet" : asst_device_name(app.assist.out.device), !app.assist.out.active ? "off for this device" : (app.assist.out.target >= 0 ? "on target" : "no target"),
                  app.assist.out.slow, app.assist.out.turn_deg[0], app.assist.out.turn_deg[1]);
    const ImVec2 ts = ImGui::CalcTextSize(text);
    dl->AddText(ImVec2(0.5f * (w - ts.x) + 1.0f, h * 0.80f + 1.0f), IM_COL32(0, 0, 0, 190), text);
    dl->AddText(ImVec2(0.5f * (w - ts.x), h * 0.80f), IM_COL32(150, 230, 255, 240), text);
}

// Smart Pistol: corners of the search area around the crosshair; on each target a bracket and one box per lock it takes
static void draw_smart_lock_hud(const SandboxApp& app, ImDrawList* dl, float cx, float cy, float w, float h) {
    const float s = std::max(1.0f, ImGui::GetFontSize() / 16.0f);
    const float px_per_tan = 0.5f * h / std::tan(0.5f * std::max(1.0f, app.current_world_fovy) * kDegToRad);
    const float r = px_per_tan * std::tan(sl_keep_angle_deg(&app.smart.cfg) * kDegToRad);
    for (int i = 0; i < 4; ++i) {
        const float a = (0.25f + 0.5f * static_cast<float>(i)) * kPi;
        dl->PathArcTo(ImVec2(cx, cy), r, a - 0.30f, a + 0.30f, 20);
        dl->PathStroke(IM_COL32(255, 150, 70, 170), ImDrawFlags_None, 2.0f * s);
    }
    for (int i = 0; i < app.smart.st.count; ++i) {
        const sl_lock& l = app.smart.st.lock[i];
        for (const AimTarget& t : app.smart.targets) {
            ImVec2 c;
            float k = 0.0f;
            if (t.id != l.id || !aim_point_px(app, t.chest, w, h, c, k)) continue;
            const bool full = l.progress >= static_cast<float>(l.need) - 1e-3f;
            const ImU32 col = full ? IM_COL32(255, 70, 60, 255) : (l.seen ? IM_COL32(255, 190, 90, 240) : IM_COL32(200, 200, 200, 140));
            const float half = std::max(9.0f * s, 0.35f * k), leg = 0.45f * half;
            for (float x : {-1.0f, 1.0f})
                for (float y : {-1.0f, 1.0f}) {
                    const ImVec2 p(c.x + x * half, c.y + y * half);
                    dl->AddLine(p, ImVec2(p.x - x * leg, p.y), col, 2.0f * s);
                    dl->AddLine(p, ImVec2(p.x, p.y - y * leg), col, 2.0f * s);
                }
            const float bw = 7.0f * s, gap = 3.0f * s, x0 = c.x - 0.5f * (static_cast<float>(l.need) * (bw + gap) - gap), y0 = c.y + half + 5.0f * s;
            for (int n = 0; n < l.need; ++n) {
                const ImVec2 a(x0 + static_cast<float>(n) * (bw + gap), y0), b(a.x + bw, a.y + bw);
                const float part = std::clamp(l.progress - static_cast<float>(n), 0.0f, 1.0f);
                dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 140));
                dl->AddRectFilled(ImVec2(a.x, b.y - bw * part), b, part >= 0.999f ? IM_COL32(255, 70, 60, 255) : IM_COL32(255, 190, 90, 220));
                dl->AddRect(a, b, col);
            }
        }
    }
}

static void draw_bolt_cycle_indicator(ImDrawList* dl, float cx, float cy, float w, float h, bool scoped,
                                      const BoltCycleTracker& b) {
    const float cue = b.ready_cue();
    if (!b.cycling && cue <= 0.0f) return;
    const ImVec2 c(cx, cy);
    const float lens_r = 0.46f * std::min(w, h);
    const float r = scoped ? std::max(22.0f, lens_r * 0.11f) : 17.0f;
    const float th = scoped ? 2.6f : 2.0f;
    if (b.cycling) {
        const float p = std::clamp(b.progress, 0.0f, 1.0f);
        // Dark track (reads on bright or orange backgrounds) + amber fill clockwise from 12 o'clock
        dl->AddCircle(c, r, IM_COL32(0, 0, 0, scoped ? 90 : 70), 48, th + 1.5f);
        const float a0 = -0.5f * kPi;
        dl->PathArcTo(c, r, a0, a0 + 2.0f * kPi * p, 48);
        dl->PathStroke(IM_COL32(255, 190, 70, scoped ? 230 : 200), ImDrawFlags_None, th);
        if (scoped) dl->AddCircleFilled(c, 3.0f, IM_COL32(0, 0, 0, 160), 12); // dim the red dot while cycling
    }
    if (cue > 0.0f) {
        const float k = cue;          // 1 -> 0 over kBoltReadyCueS
        const float grow = 1.0f - k;
        const int a = static_cast<int>(255.0f * std::sqrt(k));
        const ImU32 green = IM_COL32(120, 255, 150, a);
        const float rr = r + grow * (scoped ? 16.0f : 10.0f);
        dl->AddCircle(c, rr + 1.0f, IM_COL32(0, 0, 0, a / 2), 48, th + 2.5f * k);
        dl->AddCircle(c, rr, green, 48, th + 1.5f * k);
        for (int i = 0; i < 4; ++i) {
            const float ang = 0.5f * kPi * static_cast<float>(i);
            const ImVec2 d(std::cos(ang), std::sin(ang));
            const float t0 = rr + 3.0f, t1 = rr + 3.0f + (scoped ? 9.0f : 6.0f) * k;
            dl->AddLine(ImVec2(cx + d.x * t0, cy + d.y * t0), ImVec2(cx + d.x * t1, cy + d.y * t1), green, 2.0f);
        }
        if (scoped) {
            dl->AddCircleFilled(c, 2.2f + 2.0f * k, IM_COL32(255, 70, 50, 255), 12);
            dl->AddCircle(c, lens_r - 4.0f, IM_COL32(150, 255, 170, static_cast<int>(110.0f * k)), 160, 4.0f);
        }
    }
}

#if SB_WITH_POGO
// Pogo Action HUD: status banner, controls and a live readout of the core state.
static void draw_pogo_hud(const SandboxApp& app, ImDrawList* dl, int win_w, int win_h) {
    const PogoMode& pg = app.pogo;
    const pa_state_t& st = pg.state;
    const float lh = ImGui::GetTextLineHeight();
    const float hs = std::sqrt(st.vel[0] * st.vel[0] + st.vel[2] * st.vel[2]);

    if (pg.tower.active) {
        const auto& t = pg.tower;
        float y = app.touch_controls_enabled ? app.touch.top_pills_bottom_y()+6 : 14;
        float x = win_w*.5f, w = std::min(x-4, 235.f);
        dl->AddRectFilled({x-w,y},{x+w,y+3*lh+24},IM_COL32(14,12,36,225),10);
        auto line = [&](const char* msg, float offset, ImU32 color) {
            dl->AddText({x-ImGui::CalcTextSize(msg).x*.5f,y+6+offset},color,msg);
        };
        char buf[128];
        if (pg.spar.active) {
            const auto& s=pg.spar;
            const char* names[]={"PRISM","CINDER LOCK","TIDE MILL","BELLKEEPER I","BELLKEEPER II"};
            const char* moves[]={"T / LB lock   |   Air RMB / Y to pogo","LANE   /   Dodge sideways","RUSH",
                                 "RING   /   Jump then downstrike","PULSE","OPEN   /   Slash now!",
                                 "TOLL   /   Dash out of the circle","IMPACT"};
            std::snprintf(buf,sizeof(buf),"HP %d/5    %s  %d/%d    Focus %d/6",s.life,names[s.fierce()?4:s.room],s.shell,s.capacity,s.charge);
            line(buf,0,s.grace>0 ? IM_COL32(255,106,79,255) : IM_COL32_WHITE);
            const char* hint=moves[s.phase];
            if (s.workshop() && pg.feet.y<1) hint=s.room==1 ?
                (pg.shortcut ? "Gold lift left to keeper  /  Jump ahead" : "Run to lip, then hold Space + W") :
                "Cross via the jade ferry  /  Jump the ring";
            if (!s.shell) hint=s.workshop() ? "Checkpoint ahead  /  Enter the jade gate" :
                s.room==3 ? "VICTORY   /   Gilded crest earned" : "VICTORY";
            line(!s.life ? "DEFEAT" : hint,lh+4,
                 s.phase==Spar::Recover ? IM_COL32(86,246,214,255) : IM_COL32(255,188,98,255));
            if (s.over()) line("Rematch   R / Down / Again",2*lh+8,IM_COL32_WHITE);
            else {
                std::snprintf(buf,sizeof(buf),"%.1fs   /   %s",std::max(0.f,s.left),
                    s.focus>0 ? "Healing... stay still" : s.flash>0 ? "Contact!" :
                    s.grace>0 ? "Shielded" : "3 hits + hold Q / LT still to heal");
                line(buf,2*lh+8,IM_COL32_WHITE);
            }
            return;
        }
        std::snprintf(buf,sizeof(buf),"%s   /   %02d m   /   Beacon %d of 3",
                      t.finished() ? "SUMMIT" : "POGO TOWER",std::max(0,int(pg.feet.z)),t.gate);
        if (t.hard) {
            const char* names[]={"Needle","Drift","Breach","Switchback","CROWN WON"};
            std::snprintf(buf,sizeof(buf),"CROWN   /   %s   /   %d m",names[t.gate],int(pg.feet.z));
        }
        line(buf,0,IM_COL32(255,214,137,255));
        dl->AddRectFilled({x-w+10,y+lh+8},{x+w-10,y+lh+11},IM_COL32(66,58,95,255));
        dl->AddRectFilled({x-w+10,y+lh+8},{x-w+10+(2*w-20)*std::clamp(t.hard ? (pg.feet.z-48)/96 : pg.feet.z/48.f,0.f,1.f),y+lh+11},
                          IM_COL32(82,239,211,255));
        if (t.timed) std::snprintf(buf,sizeof(buf),"%.2fs   Best %.2fs   Chain %d / %d",t.elapsed,t.best,t.streak,t.longest);
        else std::snprintf(buf,sizeof(buf),"Free climb    /    Chain %d    /    Longest %d",t.streak,t.longest);
        if (t.hard) std::snprintf(buf,sizeof(buf),"Arches %d/4    Hits %d/6    %.2fs",t.gate,t.strikes,t.elapsed);
        line(buf,lh+8,IM_COL32_WHITE);
        const bool esdf = app.input.bindings.is_esdf();
        const char* hint = app.touch_controls_enabled ? "Jump + tap Attack  /  Pink shortcut" :
            (esdf ? "Space / A + tap RMB / Y    T / Down retry" : "Space / A + tap RMB / Y    R / Down retry");
        if (t.streak==3 && t.burst.x*(t.gate==1 ? -1 : 1)<0)
            hint = "Dash toward the arch!";
        if (pg.last_event_timer>0 && t.started && t.streak!=3) hint = pg.last_event.c_str();
        if (t.finished()) hint = "J / LB+Left / Crown to climb higher";
        if (t.hard) {
            hint = "Jump + tap Attack   /   Follow gold";
            if (t.strikes==3 && !t.ferry) hint="Land on the moving jade tile";
            if (t.strikes==6) hint=t.gate>=2 && !t.dashed ? (esdf ? "Dash to arch!   R / RB / Dash" : "Dash to arch!   E / RB / Dash") : "Land under the arch";
            if (t.finished()) hint=esdf ? "All 24 lit!   T / Down / Retry" : "All 24 lit!   R / Down / Retry";
        }
        line(hint,2*lh+10,IM_COL32(133,241,221,255));
        return;
    }
    if (app.touch_controls_enabled) {
        char status[128];
        std::snprintf(status, sizeof(status), "Pogo  %s  |  %d bounces  %d hits%s",
                      pa_preset_name(pg.preset), pg.pogo_total, pg.hit_total, st.locked ? "  LOCK" : "");
        const float x = (win_w - ImGui::CalcTextSize(status).x) * 0.5f;
        const float y = app.touch.top_pills_bottom_y() + 4.0f;
        dl->AddText(ImVec2(x, y), IM_COL32_WHITE, status);
        if (app.hud_expanded) {
            std::snprintf(status, sizeof(status), "%.1f m/s   Vy %.1f   Swings %d", hs, st.vel[1], pg.swings);
            dl->AddText(ImVec2(x, y + lh), IM_COL32_WHITE, status);
        }
        return;
    }

    const bool esdf = app.input.bindings.is_esdf();
    char line1[200], line2[220], line3[200];
    std::snprintf(line1, sizeof(line1), "POGO %s %.0f FPS | V/Left Tower | B/Right Race | J/LB+Left Crown | K Spar | N Foundry | M Keeper | P FPS",
                  pa_preset_name(pg.preset), app.fps_smoothed);
    std::snprintf(line2, sizeof(line2), "%s",
                  esdf ? "ESDF move | Space jump | Shift sprint | R dash | W dive | RMB attack/pogo | LMB slash | Y/Z lock"
                       : "WASD move | Space jump | Shift sprint | E dash | Q dive | RMB attack/pogo | LMB slash | T/Ctrl lock");
    std::snprintf(line3, sizeof(line3),
                  "Pad: D-up mode | A jump | RT sprint | RB dash | LT dive | Y attack/pogo | X slash | LB lock");
    const int lines = app.hud_expanded ? 3 : 1;
    float box_w = ImGui::CalcTextSize(line1).x;
    if (lines > 1) box_w = std::max({box_w, ImGui::CalcTextSize(line2).x, ImGui::CalcTextSize(line3).x});
    box_w = std::min(static_cast<float>(win_w) - 28.0f, box_w + 24.0f);
    const ImVec2 p0(14.0f, 14.0f);
    const ImVec2 p1(p0.x + box_w, p0.y + lh * static_cast<float>(lines) + 8.0f + 4.0f * static_cast<float>(lines));
    dl->AddRectFilled(p0, p1, IM_COL32(14, 18, 24, 195), 6.0f);
    dl->AddRect(p0, p1, IM_COL32(90, 120, 155, 165), 6.0f);
    dl->PushClipRect(p0, p1, true);
    dl->AddText(ImVec2(p0.x + 12.0f, p0.y + 6.0f), IM_COL32(238, 244, 252, 255), line1);
    if (lines > 1) {
        dl->AddText(ImVec2(p0.x + 12.0f, p0.y + 10.0f + lh), IM_COL32(170, 190, 212, 235), line2);
        dl->AddText(ImVec2(p0.x + 12.0f, p0.y + 14.0f + lh * 2.0f), IM_COL32(170, 190, 212, 235), line3);
    }
    dl->PopClipRect();

    // Readout (bottom-left)
    char r[8][96];
    int n = 0;
    std::snprintf(r[n++], sizeof(r[0]), "Speed %5.1f m/s   Vy %6.1f m/s", hs, st.vel[1]);
    std::snprintf(r[n++], sizeof(r[0]), "%s%s%s%s", pg.on_floor ? "GROUND" : "AIR",
                  st.dashing ? "  DASH" : "", st.pogo_boosting ? "  POGO-RISE" : "", st.dive_locked ? "  dive-lock" : "");
    std::snprintf(r[n++], sizeof(r[0]), "Pogos %d   Hits %d   Peak %.1f m", pg.pogo_total, pg.hit_total, pg.peak_height);
    std::snprintf(r[n++], sizeof(r[0]), "Slash recovery %.2f s",pg.recovery);
    std::snprintf(r[n++], sizeof(r[0]), "Burst cd %.2f   Stall cd %.2f", std::max(0.0f, st.sprint_burst_timer),
                  std::max(0.0f, st.sprint_stall_timer));
    std::snprintf(r[n++], sizeof(r[0]), "Time scale %.2f   Hit-stops %d", pg.time_scale, pg.hitstop_total);
    std::snprintf(r[n++], sizeof(r[0]), "Cam yaw %.0f  pitch %.0f  FOV %.1f%s", st.cam_yaw_deg, st.cam_pitch_deg,
                  st.cam_fov_deg, st.locked ? "  LOCKED" : "");
    float rw = 0.0f;
    for (int i = 0; i < n; ++i) rw = std::max(rw, ImGui::CalcTextSize(r[i]).x);
    const ImVec2 q0(14.0f, static_cast<float>(win_h) - 14.0f - (lh + 3.0f) * static_cast<float>(n) - 12.0f);
    const ImVec2 q1(q0.x + rw + 24.0f, static_cast<float>(win_h) - 14.0f);
    dl->AddRectFilled(q0, q1, IM_COL32(14, 18, 24, 175), 6.0f);
    for (int i = 0; i < n; ++i) {
        dl->AddText(ImVec2(q0.x + 12.0f, q0.y + 6.0f + (lh + 3.0f) * static_cast<float>(i)), IM_COL32(226, 236, 248, 245), r[i]);
    }

    // Event toast (center)
    if (pg.last_event_timer > 0.0f && !pg.last_event.empty()) {
        const float a = std::clamp(pg.last_event_timer / 0.4f, 0.0f, 1.0f);
        const ImVec2 ts = ImGui::CalcTextSize(pg.last_event.c_str());
        const ImVec2 c(static_cast<float>(win_w) * 0.5f - ts.x * 0.5f, static_cast<float>(win_h) * 0.30f);
        dl->AddText(ImVec2(c.x + 1.0f, c.y + 1.0f), IM_COL32(0, 0, 0, static_cast<int>(200 * a)), pg.last_event.c_str());
        dl->AddText(c, IM_COL32(255, 236, 160, static_cast<int>(255 * a)), pg.last_event.c_str());
    }
}
#endif

// Every Maneuver Gear key with its name in the active layout
struct GearHelpText { std::string keys, pad, slash, slash_key, pad_slash; };

static GearHelpText gear_help_text(const SandboxApp& app) {
    const ControlBindings& kb = app.input.bindings;
    const GearKeys gk = gear_keys(kb.keyboard_layout);
    const auto name = [](int scancode) { return std::string(key_short_label(scancode)); };
    const std::string gap = "  |  ", move = kb.is_esdf() ? "ESDF steer" : "WASD steer", crouch = name(kb.crouch) + " / " + name(kb.crouch_alt);
    const std::string rest = name(gk.view) + " view" + gap + name(kb.quick_reset) + " restart" + gap + "M exit";
    GearHelpText t;
    if (app.gear.auto_hooks) {
        t.keys = move + gap + "Space jump, also off a cable" + gap + "Shift gas" + gap + "Look up or down for height" + gap + crouch + " let go, dive, slide" + gap +
                 name(gk.auto_hooks) + " auto off" + gap + rest;
        t.pad  = std::string("Pad: A jump  |  ") + (app.gear.classic ? "LB or X gas  |  B let go, dive" : "B or LB gas  |  R3 let go, dive") + "  |  D-pad Right auto off  |  D-pad Up exit";
    } else {
        t.keys = "LMB / " + name(gk.left) + " left hook" + gap + "RMB / " + name(gk.right) + " right hook" + gap + name(gk.both) + " or middle mouse both" + gap +
                 "Space reel, jump" + gap + "Shift gas" + gap + move + gap + crouch + " let cable out, dive, slide" + gap + name(gk.auto_hooks) + " auto" + gap + rest;
        t.pad  = std::string("Pad: LT / RT hooks  |  Y both  |  RB or A reel  |  ") + (app.gear.classic ? "LB or X gas  |  B let cable out" : "B or LB gas  |  R3 let cable out") + "  |  D-pad Right auto  |  D-pad Up exit";
    }
    if (!app.gear.classic) {
        const gm_params_t& moves = app.gear.moves;
        std::string more;
        if (moves.tap_on && !app.gear.auto_hooks) more = app.gear.params.hook_mode == MG_HOOKS_HOLD ? "Tap a hook: boost up" : "Tap a hook twice quickly: boost up";
        if (moves.rush_on) more += (more.empty() ? "" : gap) + (moves.rush_hold ? "Land fast and tap or hold jump: keep your speed" : "Land fast and jump again: keep your speed");
        if (moves.edge_on && !app.gear.auto_hooks) more += (more.empty() ? "" : gap) + "Let go at a wall: over its top";
        if (moves.kick_on) more += (more.empty() ? "" : gap) + "Jump near a wall: kick off it";
        if (app.gear.traffic.on && !app.gear.auto_hooks) more += (more.empty() ? "" : gap) + "Hook a vehicle: towed, jump to leave";
        if (app.gear.dummies.chase && !app.gear.auto_hooks) more += gap + "Towed by a car no cart sees you, nor for a moment after";
        if (app.gear.dummies.carts && !app.gear.auto_hooks) more += (more.empty() ? "" : gap) + "Hook a cart: it takes your cable along";
        if (app.gear.dummies.walkers && !app.gear.auto_hooks) more += (more.empty() ? "" : gap) + "Hook its legs or its body: they take your cable along";
        if (app.gear.dummies.machine_aim && app.gear.dummies.on && !app.gear.auto_hooks) more += (more.empty() ? "" : gap) + "Look at a machine from behind or beside it and hook: past its plate";
        if (!more.empty()) {
            t.keys = more + gap + t.keys;
            t.pad  = more + gap + t.pad;
        }
    }
    t.pad_slash = app.gear.classic ? "D-pad Left or L3 slash" : "X slash";
#if defined(__EMSCRIPTEN__) // A browser goes back and forward with the side buttons
    t.slash_key = name(gk.slash) + " slash";
#else
    t.slash_key = name(gk.slash) + " or a mouse side button slash";
#endif
    t.slash = t.slash_key + gap + "Pad: " + t.pad_slash + gap + (app.gear.dummies.chase ? "Yellow light: the cart has seen you, flees and turns its shield to you. Get behind a car, jump off beside the cart and slash its plate" : app.gear.dummies.walkers ? "Slash a glowing knee: it kneels. Then the glowing plate on its back. Yellow light: it turns to you. Green: go" : app.gear.dummies.carts ? "Yellow light: the shield turns to you. Green: go for the glowing plate on its back" : "Fly past the glowing plate on each back. The faster, the harder");
    return t;
}

// The flow score: the combo and the points, the time left, and the last move. Nothing at all between runs.
static void draw_gear_flow(const GearMode& gear, ImDrawList* dl, const HudBox& box, float lh) {
    const gf_state_t& f = gear.flow;
    const bool ended = f.combo <= 0.0f;
    if (box.x1 <= box.x0 || (ended && gear.flow_end_age >= 3.0f)) return;
    const auto alpha = [](float a) { return static_cast<int>(255.0f * std::clamp(a, 0.0f, 1.0f)); };
    const float show = ended ? (3.0f - gear.flow_end_age) / 0.5f : 1.0f, cx = 0.5f * (box.x0 + box.x1);
    dl->AddRectFilled(ImVec2(box.x0, box.y0), ImVec2(box.x1, box.y1), IM_COL32(14, 18, 24, alpha(0.36f * std::min(1.0f, show))), 5.0f);
    auto text = [&](const char* t, float x, float y, ImU32 col, int a) {
        dl->AddText(ImVec2(x + 1.0f, y + 1.0f), IM_COL32(0, 0, 0, a * 3 / 4), t);
        dl->AddText(ImVec2(x, y), (col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a) << IM_COL32_A_SHIFT), t);
    };
    auto middle = [&](const char* t, float y, ImU32 col, int a) { text(t, cx - 0.5f * ImGui::CalcTextSize(t).x, y, col, a); };
    const ImU32 white = IM_COL32(236, 242, 250, 255), gold = IM_COL32(255, 226, 120, 255), mint = IM_COL32(150, 255, 214, 255), amber = IM_COL32(255, 178, 80, 255), red = IM_COL32(255, 116, 96, 255);
    const bool  small = box.y1 - box.y0 < 2.0f * lh; // One line: the last move takes turns with the points
    const float y1 = box.y0 + 3.0f, bar = y1 + lh + 2.0f, y2 = bar + 6.0f;
    char buf[64];
    if (ended) {
        std::snprintf(buf, sizeof(buf), "Flow  %d", f.last_score);
        middle(buf, y1, white, alpha(show));
        if (small) return;
        const int best = gear.flow_record();
        std::snprintf(buf, sizeof(buf), f.last_score >= best ? "Your best" : "Best  %d", best);
        middle(buf, y2, f.last_score >= best ? gold : white, alpha(0.8f * show));
        return;
    }
    const bool out = f.left <= 0.0f, slow = f.drain > 1.3f;
    std::snprintf(buf, sizeof(buf), "x%d", gf_combo(&f));
    text(buf, box.x0 + 7.0f, y1, out ? red : gear.flow_level_age < 0.4f ? IM_COL32_WHITE : mint, 255);
    if (small && f.age < 1.0f) std::snprintf(buf, sizeof(buf), "%s", gf_move_name(f.move));
    else std::snprintf(buf, sizeof(buf), "%d", f.score);
    text(buf, box.x1 - 7.0f - ImGui::CalcTextSize(buf).x, y1, gear.flow_record() == f.score ? gold : white, 255);
    const float x0 = box.x0 + 7.0f, x1 = box.x1 - 7.0f, share = std::clamp(f.left / GF_TIME, 0.0f, 1.0f);
    dl->AddRectFilled(ImVec2(x0, bar), ImVec2(x1, bar + 3.0f), out ? IM_COL32(150, 50, 42, 220) : IM_COL32(60, 68, 80, 200), 1.5f);
    if (share > 0.01f) dl->AddRectFilled(ImVec2(x0, bar), ImVec2(x0 + (x1 - x0) * share, bar + 3.0f), slow ? amber : mint, 1.5f);
    if (small) return;
    if (gear.flow_best_age < 1.8f) {
        middle("New best", y2, gold, alpha((1.8f - gear.flow_best_age) / 0.4f));
    } else if (f.age < 1.6f) { // A worn move is dim
        std::snprintf(buf, sizeof(buf), "%s  +%d", gf_move_name(f.move), f.points);
        middle(buf, y2, white, alpha(std::min(1.0f, (1.6f - f.age) / 0.4f) * (f.fresh < 0.35f ? 0.55f : 1.0f)));
    }
}

// Maneuver Gear HUD: what each hook does, gas, speed.
static void draw_gear_hud(const SandboxApp& app, ImDrawList* dl, int win_w, int win_h) {
    const GearMode& gear = app.gear;
    const mg_state_t& st = gear.state;
    const float lh = ImGui::GetTextLineHeight();
    const float cx = static_cast<float>(win_w) * 0.5f, cy = static_cast<float>(win_h) * 0.5f;
    const float s  = std::max(1.0f, app.ui_layout_scale);
    char buf[160];
    auto centered = [&](const char* text, float y, ImU32 col) {
        const float x = cx - ImGui::CalcTextSize(text).x * 0.5f;
        dl->AddText(ImVec2(x + 1.0f, y + 1.0f), IM_COL32(0, 0, 0, 190), text);
        dl->AddText(ImVec2(x, y), col, text);
    };
    float y = app.touch_controls_enabled ? app.touch.top_pills_bottom_y() + 6.0f : 14.0f;
    const float top = y;
    float plates = y;
    std::snprintf(buf, sizeof(buf), "%s  %s", gear.classic ? "MANEUVER GEAR CLASSIC" : "MANEUVER GEAR", mg_preset_name(gear.preset));
    if (!gear.auto_hooks) {
        centered(buf, y, IM_COL32(255, 214, 137, 255));
    } else { // Always shown while it is on, right of the title
        const char* tag = "AUTO HOOKS ON";
        const ImVec2 size = ImGui::CalcTextSize(tag);
        const float  title = ImGui::CalcTextSize(buf).x, x = cx + (title + 14.0f - size.x) * 0.5f;
        dl->AddText(ImVec2(x - 14.0f - title, y), IM_COL32(255, 214, 137, 255), buf);
        dl->AddRectFilled(ImVec2(x - 6.0f, y - 2.0f), ImVec2(x + size.x + 6.0f, y + size.y + 2.0f), IM_COL32(28, 120, 92, 235), 4.0f);
        dl->AddText(ImVec2(x, y), IM_COL32_WHITE, tag);
    }
    if (gear.course) {
        const pc_run_t& run = gear.run;
        const int n = run.at == PC_SPOTS - 1
                          ? std::snprintf(buf, sizeof(buf), "Finished  %.1f s   falls %d", run.time, run.falls)
                          : std::snprintf(buf, sizeof(buf), "%d/%d  Next: %s   %.1f s   falls %d", run.at + 1, PC_SPOTS - 1, pc_spots[run.at + 1].name, run.time, run.falls);
        const float best = gear.course_best[gear.run_auto || gear.auto_hooks];
        if (best > 0.0f) std::snprintf(buf + n, sizeof(buf) - static_cast<size_t>(n), gear.auto_hooks || gear.run_auto ? "   best with auto %.1f s" : "   best %.1f s", best); // The rest of buf is large enough
        y += lh + 4.0f;
        centered(buf, y, IM_COL32(255, 236, 160, 255));
    }
    const GearDummies& dum = gear.dummies;
    if (dum.on) { // How many are left, the clock, and the way to the nearest
        const pd_run_t& run = dum.run;
        const int n = run.done ? std::snprintf(buf, sizeof(buf), dum.walkers ? "All walkers down   %.1f s" : dum.carts ? "All carts down   %.1f s" : "All dummies down   %.1f s", run.time)
                               : std::snprintf(buf, sizeof(buf), dum.walkers ? "Walkers  %d of %d left   %.1f s" : dum.carts ? "Carts  %d of %d left   %.1f s" : "Dummies  %d of %d left   %.1f s", run.left, dum.count(), run.time);
        const float best = dum.best_time();
        if (best > 0.0f) std::snprintf(buf + n, sizeof(buf) - static_cast<size_t>(n), gear.auto_hooks ? "   best with auto %.1f s" : dum.aimed() ? "   best with machine aim %.1f s" : "   best %.1f s", best);
        y += lh + 4.0f;
        centered(buf, y, IM_COL32(255, 236, 160, 255));
        y += lh + 8.0f;
        for (int i = 0; i < dum.count(); ++i) { // One plate for each: full, partly broken, down
            const ImVec2 c(cx + (static_cast<float>(i) - 0.5f * static_cast<float>(dum.count() - 1)) * 18.0f * s, y + 3.0f * s);
            const float health = dum.health(i);
            dl->AddCircleFilled(c, 6.0f * s, IM_COL32(14, 18, 24, 190));
            if (health > 0.0f) dl->AddCircleFilled(c, (1.5f + 3.5f * health) * s, IM_COL32(255, 82, 150, 255));
            dl->AddCircle(c, 6.0f * s, health > 0.0f ? IM_COL32(255, 150, 195, 255) : IM_COL32(120, 126, 134, 200), 0, 1.4f * s);
        }
        y += 4.0f;
        plates = y;
        const int near_one = dum.nearest(gear.feet);
        if (near_one >= 0) {
            const sb::Vec3 to = dum.weak_spot(near_one) - gear.feet;
            const float away = length(to), turn = std::remainder(std::atan2(-to.x, to.y) - app.cam_yaw_rad, 2.0f * sb::kPi);
            const float a = -turn - 0.5f * sb::kPi, r = 46.0f * s; // On a ring around the crosshair: up is ahead
            if (std::fabs(turn) > 0.25f) {
                const ImVec2 d(std::cos(a), std::sin(a)), tip(cx + d.x * (r + 9.0f * s), cy + d.y * (r + 9.0f * s));
                dl->AddTriangleFilled(tip, ImVec2(cx + d.x * r - d.y * 6.0f * s, cy + d.y * r + d.x * 6.0f * s), ImVec2(cx + d.x * r + d.y * 6.0f * s, cy + d.y * r - d.x * 6.0f * s), IM_COL32(255, 82, 150, 235));
            }
            static const char* const kMood[] = {"", "  it sees you", "  turning to you", "  open", "  dazed", "  on its knees", ""}; // gw_mood_t. gc_mood_t begins alike, and one that is down is never the nearest
            const int mood = dum.walkers ? static_cast<int>(dum.walker[near_one].mood) : dum.carts ? static_cast<int>(dum.cart[near_one].mood) : 0;
            std::snprintf(buf, sizeof(buf), "%.0f m%s", away, dum.chase && mood == GC_ROLL && dum.cover > 0.0f ? "  unseen" : dum.chase && mood == GC_GUARD ? "  fleeing" : kMood[mood]);
            centered(buf, y + 10.0f * s, mood == GC_ROLL ? IM_COL32(255, 150, 195, 255) : mood <= GC_GUARD ? IM_COL32(255, 214, 70, 255) : IM_COL32(130, 255, 160, 255));
            y += 10.0f * s;
        }
    }
    if (gear.flow_shown()) { // Measured with the longest texts, so that it does not jump about
        const auto   wide = [](const char* t) { return ImGui::CalcTextSize(t).x; };
        const float  half = 0.5f * wide(dum.on ? "Carts  6 of 6 left   999.9 s   best with machine aim 999.9 s" : "MANEUVER GEAR  Pendulum   AUTO HOOKS ON  "), end = (dum.on ? plates + 10.0f * s : y) + lh, thin = 0.5f * wide("999 m  turning to you") + 6.0f;
        const float  low = app.touch_controls_enabled ? app.touch.ctx().settings.safe_bottom * static_cast<float>(win_h) : 0.0f;
        const HudBox lines{cx - half, top, cx + half, dum.on ? top + 2.0f * lh + 4.0f : end}, narrow = dum.on ? HudBox{cx - thin, lines.y1, cx + thin, end} : HudBox{};
        const auto&  safe = app.touch.ctx().settings;
        const float  edge = 8.0f + (app.touch_controls_enabled ? std::max(safe.safe_left, safe.safe_right) * static_cast<float>(win_w) : 0.0f);
        bool below = false;
        const auto   buttons = app.touch_controls_enabled ? app.touch.control_boxes() : std::vector<HudBox>{};
        HudBox spot;
        const float full = 2.0f * lh + 14.0f, small = lh + 9.0f;
        bool on_notes = false;
        for (int i = 0; i < 3 && spot.x1 <= spot.x0; ++i) { // On a very small screen one line has to do, or one that makes room for the notes
            on_notes = i == 2;
            spot = flow_spot(static_cast<float>(win_w), static_cast<float>(win_h), wide("Edge launch  +9999") + 14.0f, i ? small : full, s, lh, lines, narrow,
                                                       static_cast<float>(win_h) - low - 44.0f - 2.0f * lh, edge, buttons, &below, on_notes);
        }
        if (!on_notes || gear.note_timer <= 0.0f) draw_gear_flow(gear, dl, spot, lh);
        if (below) y = spot.y1 - lh; // The help goes on under it
    }
    // Help lines wrap to the window
    std::vector<std::pair<std::string, ImU32>> help;
    auto add_help = [&](const std::string& text, ImU32 col) {
        const auto measure = [](std::string_view t) { return ImGui::CalcTextSize(t.data(), t.data() + t.size()).x; };
        for (std::string& line : wrap_hints(text, 0.94f * static_cast<float>(win_w), measure)) help.emplace_back(std::move(line), col);
    };
    const ImU32 plain = IM_COL32(226, 236, 248, 235);
    if (app.touch_controls_enabled) {
        if (dum.on && dum.run.slashes < 3) add_help(dum.chase ? "Hook a car: behind it no cart sees you. Tap Jump beside a cart, then Slash." : dum.walkers ? "Slash a glowing knee and it kneels. Then slash the glowing plate on its back." : dum.carts ? "Yellow light: it turns to you. Green: fly past the glowing plate and tap Slash." : "Fly past a glowing plate and tap Slash. The faster, the harder.", plain);
        if (gear.caught < 4)
            add_help(gear.auto_hooks ? "Steer and tap Jump: the hooks do the rest. Look up to climb, hold Gas to boost."
                     : gear.touch_easy ? "Tap a hook to hold on, tap again to let go. Drag to look, hold Gas to boost."
                                     : "Hold a hook, hold Jump to reel, hold Gas to boost.", plain);
        if (!gear.classic && gear.top_speed_seen < 60.0f && gear.best_chain < 3) {
            if (gear.moves.tap_on && !gear.auto_hooks) add_help(gear.touch_easy ? "Double-tap a hook for a boost up." : "Tap a hook for a boost up.", plain);
            if (gear.moves.rush_on) add_help("Land fast and tap Jump: you keep your speed.", plain);
            if (gear.moves.kick_on) add_help("When Jump says Kick, tap it to kick off the wall.", plain);
            if (gear.traffic.on && !gear.auto_hooks) add_help("Hook a car to be towed. Tap Jump to leave.", plain);
        }
    } else if (app.hud_expanded) {
        const GearHelpText t = gear_help_text(app);
        const ImU32 pad_col = IM_COL32(170, 190, 212, 225), slash_col = IM_COL32(255, 176, 208, 235);
        add_help(t.keys, plain);
        add_help(t.pad, pad_col);
        if (dum.on) add_help(t.slash, slash_col);
        if (static_cast<float>(help.size()) * (lh + 2.0f) > 0.25f * static_cast<float>(win_h)) { // A small window: only what the player holds
            help.clear();
            const bool pad = app.input.has_gamepad();
            add_help(pad ? t.pad : t.keys, pad ? pad_col : plain);
            if (dum.on) add_help(pad ? t.pad_slash : t.slash_key, slash_col);
        }
    }
    y += lh + 4.0f;
    for (const auto& [text, col] : help) {
        centered(text.c_str(), y, col);
        y += lh + 2.0f;
    }

    // One bracket per hook around the crosshair: dim = nothing in reach, outline = can hook, thick = hooked
    for (int k = 0; k < 2; ++k) {
        const mg_hook_t& h = st.hook[k];
        const float mid = k ? 0.0f : sb::kPi, r = 17.0f * s;
        const ImU32 col = k ? IM_COL32(255, 158, 51, 255) : IM_COL32(64, 217, 255, 255);
        const bool out = h.phase != MG_HOOK_READY, aims = h.aim_valid || (!gear.classic && gear.rush.aim_vehicle);
        dl->PathArcTo(ImVec2(cx, cy), r, mid - 0.75f, mid + 0.75f, 14);
        dl->PathStroke(out || aims ? col : IM_COL32(150, 156, 164, 110), 0, (h.phase == MG_HOOK_ATTACHED ? 5.0f : (out || aims ? 2.2f : 1.4f)) * s);
        if (!out && !aims) { // A small cross: out of reach
            const ImVec2 c(cx + (k ? r + 9.0f * s : -r - 9.0f * s), cy);
            const float d = 2.6f * s;
            dl->AddLine(ImVec2(c.x - d, c.y - d), ImVec2(c.x + d, c.y + d), IM_COL32(190, 196, 204, 150), 1.4f * s);
            dl->AddLine(ImVec2(c.x - d, c.y + d), ImVec2(c.x + d, c.y - d), IM_COL32(190, 196, 204, 150), 1.4f * s);
        }
    }
    dl->AddCircleFilled(ImVec2(cx, cy), 1.8f * s, IM_COL32(255, 255, 255, 190));

    if (gear.kick_ready()) { // A wall to kick off: two arrows the way it goes, on a ring around the crosshair (up is ahead), and the word
        const float turn = std::atan2(-gear.rush.kick_normal[0], gear.rush.kick_normal[1]) - app.cam_yaw_rad, a = -turn - 0.5f * sb::kPi;
        const ImVec2 d(std::cos(a), std::sin(a));
        const ImU32 col = IM_COL32(255, 226, 92, 255), dark = IM_COL32(0, 0, 0, 190);
        for (const bool shade : {true, false}) for (int i = 0; i < 2; ++i) {
            const float r = (34.0f + 9.0f * static_cast<float>(i)) * s, b = r - 7.0f * s, wide = 10.0f * s;
            const ImVec2 p[3] = {{cx + d.x * b - d.y * wide, cy + d.y * b + d.x * wide}, {cx + d.x * r, cy + d.y * r}, {cx + d.x * b + d.y * wide, cy + d.y * b - d.x * wide}};
            dl->AddPolyline(p, 3, shade ? dark : col, 0, (shade ? 6.0f : 3.5f) * s);
        }
        const bool out = st.hook[0].phase != MG_HOOK_READY || st.hook[1].phase != MG_HOOK_READY;
        centered(out && !gear.auto_hooks ? "TAP JUMP: KICK" : "JUMP: KICK", cy + 56.0f * s, col);
    }

    // Gas above speed
    const float w = std::min(260.0f * s, static_cast<float>(win_w) * 0.4f);
    const float safe_b = app.touch_controls_enabled ? app.touch.ctx().settings.safe_bottom * static_cast<float>(win_h) : 0.0f;
    const float by = static_cast<float>(win_h) - safe_b - 34.0f;
    auto bar = [&](float top, float share, ImU32 col) {
        share = std::clamp(share, 0.0f, 1.0f);
        dl->AddRectFilled(ImVec2(cx - w * 0.5f, top), ImVec2(cx + w * 0.5f, top + 6.0f), IM_COL32(14, 18, 24, 190), 3.0f);
        if (share > 0.01f) dl->AddRectFilled(ImVec2(cx - w * 0.5f, top), ImVec2(cx - w * 0.5f + w * share, top + 6.0f), col, 3.0f);
    };
    const float gas = st.gas / std::max(0.1f, gear.params.gas_tank);
    bar(by, st.speed / std::max(1.0f, 1.25f * gear.params.top_speed), IM_COL32(86, 246, 214, 235));
    bar(by + 10.0f, gas, gas < 0.2f ? IM_COL32(255, 96, 80, 235) : (st.gas_on ? IM_COL32(255, 255, 255, 245) : IM_COL32(196, 208, 226, 225)));
    const float ready = mg_burst_ready(&gear.params, &st);
    const bool waits = gear.params.burst_wait > 0.5f; // Gas that comes in bursts: a strip under the bar fills up, then lights
    if (waits) {
        const float top = by + 18.0f, h = ready >= 1.0f ? 5.0f : 3.0f;
        dl->AddRectFilled(ImVec2(cx - w * 0.5f, top), ImVec2(cx + w * 0.5f, top + h), IM_COL32(14, 18, 24, 190), 2.0f);
        if (ready > 0.01f) dl->AddRectFilled(ImVec2(cx - w * 0.5f, top), ImVec2(cx - w * 0.5f + w * ready, top + h), ready >= 1.0f ? IM_COL32(255, 214, 92, 255) : IM_COL32(176, 138, 70, 220), 2.0f);
    }
    if (!gear.classic && gear.moves.tap_on && !gear.auto_hooks) { // The tap boost: a thin green strip, bright when it is ready
        const float tap = gm_tap_ready(&gear.moves, &gear.params, &gear.rush), top = by + (waits ? 26.0f : 18.0f);
        dl->AddRectFilled(ImVec2(cx - w * 0.5f, top), ImVec2(cx + w * 0.5f, top + 3.0f), IM_COL32(14, 18, 24, 190), 1.5f);
        if (tap > 0.01f) dl->AddRectFilled(ImVec2(cx - w * 0.5f, top), ImVec2(cx - w * 0.5f + w * tap, top + 3.0f), tap >= 1.0f ? IM_COL32(150, 255, 150, 245) : IM_COL32(84, 140, 92, 210), 1.5f);
    }
    if (!gear.classic && gear.rush.chain > 0) {
        char rush[32];
        std::snprintf(rush, sizeof(rush), "RUSH x%d", gear.rush.chain);
        centered(rush, by - 2.0f * lh - 10.0f, IM_COL32(150, 255, 214, 255));
    }
    std::snprintf(buf, sizeof(buf), gear.params.gas_unlimited ? "%.0f m/s   %s   best %.0f" : "%.0f m/s   %s   best %.0f   gas %.0f%%",
                  st.speed, mg_phase_name(st.phase), gear.top_speed_seen, 100.0f * std::clamp(gas, 0.0f, 1.0f));
    if (waits) {
        const size_t used = std::strlen(buf);
        std::snprintf(buf + used, sizeof(buf) - used, ready >= 1.0f ? "   burst ready" : "   burst %.0f%%", 100.0f * ready);
        if (ImGui::CalcTextSize(buf).x > 0.94f * static_cast<float>(win_w)) buf[used] = 0; // A narrow phone: the strip tells it
    }
    centered(buf, by - lh - 6.0f, IM_COL32_WHITE);
    if (gear.note_timer > 0.0f) {
        const int a = static_cast<int>(255.0f * std::clamp(gear.note_timer / 0.4f, 0.0f, 1.0f));
        centered(gear.note.c_str(), static_cast<float>(win_h) * 0.30f, IM_COL32(255, 236, 160, a));
    }
}

static void draw_help_marker(const char* text);

static void draw_gear_settings(GearMode& gear, mg_setting_group_t group) {
    int n = 0;
    const mg_setting_t* all = mg_settings(&n);
    for (int i = 0; i < n; ++i) {
        const mg_setting_t& s = all[i];
        if (s.group != group) continue;
        float v = mg_setting_get(&gear.params, &s);
        bool changed = false;
        char label[96];
        std::snprintf(label, sizeof(label), "%s##gear_%s", s.label, s.key);
        if (s.kind == MG_SETTING_FLOAT) {
            char fmt[32];
            std::snprintf(fmt, sizeof(fmt), "%s %s", s.max_value <= 1.0f ? "%.2f" : "%.1f", s.unit);
            changed = ImGui::SliderFloat(label, &v, s.min_value, s.max_value, fmt, ImGuiSliderFlags_AlwaysClamp);
        } else if (s.kind == MG_SETTING_TOGGLE) {
            bool on = v > 0.5f;
            changed = ImGui::Checkbox(label, &on);
            v = on ? 1.0f : 0.0f;
        } else {
            int pick = static_cast<int>(v);
            std::string items(s.choices);
            std::replace(items.begin(), items.end(), '|', '\0');
            items.push_back('\0');
            changed = ImGui::Combo(label, &pick, items.c_str());
            v = static_cast<float>(pick);
        }
        ImGui::SameLine();
        draw_help_marker(s.help);
        if (changed) {
            mg_setting_set(&gear.params, &s, v);
            gear.preset = MG_PRESET_CUSTOM;
        }
    }
}

static void draw_gear_moves(gm_params_t& params, gm_group_t group) {
    int n = 0;
    const gm_setting_t* all = gm_settings(&n);
    for (int i = 0; i < n; ++i) {
        const gm_setting_t& s = all[i];
        if (s.group != group) continue;
        float v = gm_setting_get(&params, &s);
        char label[96];
        std::snprintf(label, sizeof(label), "%s##moves_%s", s.label, s.key);
        if (s.toggle) {
            bool on = v > 0.5f;
            if (ImGui::Checkbox(label, &on)) gm_setting_set(&params, &s, on ? 1.0f : 0.0f);
        } else {
            char fmt[32];
            std::snprintf(fmt, sizeof(fmt), "%%.2f %s", s.unit);
            if (ImGui::SliderFloat(label, &v, s.min_value, s.max_value, fmt, ImGuiSliderFlags_AlwaysClamp)) gm_setting_set(&params, &s, v);
        }
        ImGui::SameLine();
        draw_help_marker(s.help);
    }
}

// Wall Ride HUD: controls, section signs, speed, wall state and what still blocks the next wall.
static void draw_wall_ride_hud(const SandboxApp& app, ImDrawList* dl, int win_w, int win_h) {
    const WallRideMode& ride = app.wallride;
    const float lh = ImGui::GetTextLineHeight();
    const float w  = static_cast<float>(win_w), h = static_cast<float>(win_h), cx = w * 0.5f;
    char buf[240];
    auto centered = [&](const char* text, float x, float y, ImU32 col) {
        x -= ImGui::CalcTextSize(text).x * 0.5f;
        dl->AddText(ImVec2(x + 1.0f, y + 1.0f), IM_COL32(0, 0, 0, 190), text);
        dl->AddText(ImVec2(x, y), col, text);
    };
    // Names over the sections
    const CameraBasis cam = camera_basis_rolled(camera_basis_from_yaw_pitch(app.cam_yaw_rad, app.cam_pitch_rad), ride.lean);
    const Vec3  eye   = ride.feet + Vec3{0.0f, 0.0f, PhysicsWorld::kStandEyeHeight};
    const float scale = h * 0.5f / std::tan(app.base_world_fovy_deg * 0.5f * kDegToRad);
    for (int i = 0; i < kWallRideStations; ++i) {
        const Vec3  to   = wall_ride_station(i).sign - eye;
        const float deep = dot(to, cam.forward);
        if (deep < 1.0f || deep > 90.0f) continue;
        centered(wall_ride_station(i).name, cx + dot(to, cam.right) / deep * scale, h * 0.5f - dot(to, cam.up) / deep * scale,
                 i == ride.station ? IM_COL32(255, 214, 137, 255) : IM_COL32(226, 236, 248, 150));
    }

    const WallRideStation& here = wall_ride_station(ride.station);
    const float y = app.touch_controls_enabled ? app.touch.top_pills_bottom_y() + 6.0f : 14.0f;
    std::snprintf(buf, sizeof(buf), "WALL RIDE  %s", here.name);
    centered(buf, cx, y, IM_COL32(255, 214, 137, 255));
    centered(here.hint, cx, y + lh + 4.0f, IM_COL32(226, 236, 248, 235));
    if (app.hud_expanded && !app.touch_controls_enabled) {
        const auto& kb = app.input.bindings;
        std::snprintf(buf, sizeof(buf), "%s move  |  Hold Space ride, let go to jump off  |  LMB jump off  |  %s drop  |  %s restart  |  1-%d section  |  L exit",
                      kb.is_esdf() ? "ESDF" : "WASD", key_short_label(kb.crouch), key_short_label(kb.quick_reset), kWallRideStations);
        centered(buf, cx, y + 2.0f * lh + 6.0f, IM_COL32(170, 190, 212, 225));
        centered("Pad: hold A ride, let go to jump off  |  RT jump off  |  B drop  |  D-pad Left / Right section  |  D-pad Up exit", cx, y + 3.0f * lh + 8.0f, IM_COL32(170, 190, 212, 225));
    }

    // Speed against the boost limit, with a mark at plain wall speed
    const float bar    = std::min(260.0f, w * 0.4f);
    const float safe_b = app.touch_controls_enabled ? app.touch.ctx().settings.safe_bottom * h : 0.0f;
    const float by     = h - safe_b - 34.0f, left = cx - bar * 0.5f;
    const float full   = std::max({1.0f, ride.config.boost_limit, ride.config.ride_speed}) * 1.2f;
    dl->AddRectFilled(ImVec2(left, by), ImVec2(left + bar, by + 6.0f), IM_COL32(14, 18, 24, 190), 3.0f);
    dl->AddRectFilled(ImVec2(left, by), ImVec2(left + bar * std::clamp(ride.speed() / full, 0.0f, 1.0f), by + 6.0f),
                      ride.riding() ? IM_COL32(86, 246, 214, 235) : IM_COL32(170, 190, 212, 235), 3.0f);
    const float mark = left + bar * ride.config.ride_speed / full;
    dl->AddLine(ImVec2(mark, by - 3.0f), ImVec2(mark, by + 9.0f), IM_COL32_WHITE, 2.0f);
    std::snprintf(buf, sizeof(buf), "%.1f m/s   %s   chain %d   best %.1f", ride.speed(), ride.state_name(), ride.chain, ride.top_speed);
    centered(buf, cx, by - lh - 6.0f, IM_COL32_WHITE);
    const float same = ride.same_wall_left();
    if (!ride.on_floor && !ride.riding() && (ride.state.lock > 0.0f || same > 0.0f)) {
        std::snprintf(buf, sizeof(buf), "Reattach %.2f s   Same wall %.1f m", ride.state.lock, same);
        centered(buf, cx, by - 2.0f * lh - 10.0f, IM_COL32(255, 190, 130, 255));
    }
    dl->AddCircle(ImVec2(cx, h * 0.5f), 3.0f, IM_COL32(255, 255, 255, 150));
}

static void draw_wall_ride_tab(SandboxApp& app) {
    WallRideMode& ride = app.wallride;
    if (ImGui::Button(ride.active ? "Return to FPS Mode (L)" : "Enter Wall Ride Mode (L)")) {
        app.toggle_wall_ride_mode();
        if (app.touch_controls_enabled) app.ui_open = false; // Straight into the game
    }
    if (ride.active) {
        ImGui::SameLine();
        char restart[48];
        std::snprintf(restart, sizeof(restart), "Restart (%s)##wallride", key_short_label(app.input.bindings.quick_reset));
        if (ImGui::Button(restart)) app.reset_player();
    }
    ImGui::TextWrapped("Jump beside a wall and hold Jump to ride it. Let go to jump off, or press LMB / RT / Hop. Crouch drops without a jump. Speed carries from wall to wall.");
    if (ImGui::BeginCombo("Section##wallride", wall_ride_station(ride.station).name)) {
        for (int i = 0; i < kWallRideStations; ++i) {
            if (ImGui::Selectable(wall_ride_station(i).name, ride.station == i)) app.wall_ride_go_to(i);
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("Reset to defaults##wallride")) ride.reset_settings();
    ImGui::SameLine();
    draw_help_marker("The defaults aim for Lucio in Overwatch (estimate): made from published numbers and tuned by feel, not checked against the game's own code. Which values are published and which are estimates is in mods/wall-ride/PORTING.md.");

    char label[96], fmt[32];
    int n = 0;
    const WRSetting* all = wr_settings(&n);
    ImGui::SeparatorText("Wall ride");
    for (int i = 0; i < n; ++i) {
        const WRSetting& s = all[i];
        float v = wr_setting_get(&ride.config, &s);
        bool changed = false;
        std::snprintf(label, sizeof(label), "%s##wallride_%s", s.label, s.key);
        if (s.toggle) {
            bool on = v > 0.5f;
            changed = ImGui::Checkbox(label, &on);
            v = on ? 1.0f : 0.0f;
        } else {
            std::snprintf(fmt, sizeof(fmt), "%%.2f %s", s.unit);
            changed = ImGui::SliderFloat(label, &v, s.min_value, s.max_value, fmt, ImGuiSliderFlags_AlwaysClamp);
        }
        ImGui::SameLine();
        draw_help_marker(s.help);
        if (changed) wr_setting_set(&ride.config, &s, v);
    }
    ImGui::SeparatorText("Running and flying in this mode");
    for (const WallRideHostSetting& s : wall_ride_host_settings()) {
        std::snprintf(label, sizeof(label), "%s##wallride_host_%s", s.label, s.key);
        std::snprintf(fmt, sizeof(fmt), "%%.2f %s", s.unit);
        ImGui::SliderFloat(label, &(ride.host.*s.value), s.min_value, s.max_value, fmt, ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine();
        draw_help_marker(s.help);
    }
}

// Rope Swing HUD: controls, speed and short release notes.
static void draw_rope_hud(const SandboxApp& app, ImDrawList* dl, int win_w, int win_h) {
    const RopeMode& rope = app.rope;
    const rs_state_t& st = rope.state;
    const float lh = ImGui::GetTextLineHeight();
    const float cx = static_cast<float>(win_w) * 0.5f;
    char buf[160];
    auto centered = [&](const char* text, float y, ImU32 col) {
        const float x = cx - ImGui::CalcTextSize(text).x * 0.5f;
        dl->AddText(ImVec2(x + 1.0f, y + 1.0f), IM_COL32(0, 0, 0, 190), text);
        dl->AddText(ImVec2(x, y), col, text);
    };
    float y = app.touch_controls_enabled ? app.touch.top_pills_bottom_y() + 6.0f : 14.0f;
    std::snprintf(buf, sizeof(buf), "ROPE SWING  %s", rs_preset_name(rope.preset));
    centered(buf, y, IM_COL32(255, 214, 137, 255));
    if (app.touch_controls_enabled && rope.swings == 0) {
        centered("Hold Swing while you fall, let go as you climb", y + lh + 4.0f, IM_COL32(226, 236, 248, 235));
    }
    if (app.hud_expanded && !app.touch_controls_enabled) {
        const auto& kb = app.input.bindings;
        char rope_keys[220];
        std::snprintf(rope_keys, sizeof(rope_keys),
                      "Hold LMB / RMB / %s to swing, let go on the way up  |  %s steer  |  Space jump, also off the line or a wall  |  V view  |  %s restart  |  O exit",
                      key_short_label(kb.grapple), kb.is_esdf() ? "ESDF" : "WASD", key_short_label(kb.quick_reset));
        centered(rope_keys, y + lh + 4.0f, IM_COL32(226, 236, 248, 235));
        centered("Pad: hold RT / LT / LB to swing  |  A jump, also off the line or a wall  |  D-pad Up exit", y + 2.0f * lh + 6.0f, IM_COL32(170, 190, 212, 225));
    }
    // Speed bar: full at the top speed setting
    const float w = std::min(260.0f, static_cast<float>(win_w) * 0.4f);
    const float safe_b = app.touch_controls_enabled ? app.touch.ctx().settings.safe_bottom * static_cast<float>(win_h) : 0.0f;
    const float by = static_cast<float>(win_h) - safe_b - 34.0f;
    const float share = std::clamp(st.speed / std::max(1.0f, rope.params.top_speed), 0.0f, 1.25f) / 1.25f;
    dl->AddRectFilled(ImVec2(cx - w * 0.5f, by), ImVec2(cx + w * 0.5f, by + 6.0f), IM_COL32(14, 18, 24, 190), 3.0f);
    dl->AddRectFilled(ImVec2(cx - w * 0.5f, by), ImVec2(cx - w * 0.5f + w * share, by + 6.0f), IM_COL32(86, 246, 214, 235), 3.0f);
    std::snprintf(buf, sizeof(buf), "%.0f m/s   %s   best %.0f", st.speed, rs_phase_name(st.phase), rope.top_speed_seen);
    centered(buf, by - lh - 6.0f, IM_COL32_WHITE);
    if (rope.note_timer > 0.0f) {
        const int a = static_cast<int>(255.0f * std::clamp(rope.note_timer / 0.4f, 0.0f, 1.0f));
        centered(rope.note.c_str(), static_cast<float>(win_h) * 0.30f, IM_COL32(255, 236, 160, a));
    }
    dl->AddCircle(ImVec2(cx, static_cast<float>(win_h) * 0.5f), 3.0f, IM_COL32(255, 255, 255, 150));
}

// One menu row per entry in the module's settings table.
static void draw_rope_settings(RopeMode& rope, rs_setting_group_t group) {
    int n = 0;
    const rs_setting_t* all = rs_settings(&n);
    for (int i = 0; i < n; ++i) {
        const rs_setting_t& s = all[i];
        if (s.group != group) continue;
        float v = rs_setting_get(&rope.params, &s);
        bool changed = false;
        char label[96];
        std::snprintf(label, sizeof(label), "%s##rope_%s", s.label, s.key);
        if (s.kind == RS_SETTING_FLOAT) {
            char fmt[32];
            std::snprintf(fmt, sizeof(fmt), "%s %s", s.max_value <= 1.0f ? "%.2f" : "%.1f", s.unit);
            changed = ImGui::SliderFloat(label, &v, s.min_value, s.max_value, fmt, ImGuiSliderFlags_AlwaysClamp);
        } else if (s.kind == RS_SETTING_TOGGLE) {
            bool on = v > 0.5f;
            changed = ImGui::Checkbox(label, &on);
            v = on ? 1.0f : 0.0f;
        } else {
            int pick = static_cast<int>(v);
            std::string items(s.choices);
            std::replace(items.begin(), items.end(), '|', '\0');
            items.push_back('\0');
            changed = ImGui::Combo(label, &pick, items.c_str());
            v = static_cast<float>(pick);
        }
        ImGui::SameLine();
        draw_help_marker(s.help);
        if (changed) {
            rs_setting_set(&rope.params, &s, v);
            rope.preset = RS_PRESET_CUSTOM;
        }
    }
}

static void draw_always_visible_hud(const SandboxApp& app, int win_w, int win_h) {
    if (app.parkour.active && !app.fpv_mode) {
        draw_parkour_hud(app, win_w, win_h);
        return;
    }
    if (app.lesson.active && !app.fpv_mode) {
        draw_lesson_hud(app, win_w, win_h);
        if (app.lesson.trying() && app.lesson.lesson().grapple && !app.ui_open)
            draw_grapple_reticle_hud(app, ImGui::GetBackgroundDrawList(), static_cast<float>(win_w) * 0.5f, static_cast<float>(win_h) * 0.5f);
        return;
    }
    if (!app.show_hud) return;

    // Draw HUD behind ImGui windows while the Tuning Panel or Trainer Analytics popups are open so reticle/speedometer never obscure controls
    const bool any_ui_modal = app.ui_open || app.adv_report_open || app.adv_trends_open || app.duel_summary_open || app.weapon_list_open;
    ImDrawList* dl = any_ui_modal ? ImGui::GetBackgroundDrawList() : ImGui::GetForegroundDrawList();
#if SB_WITH_POGO
    if (app.pogo.active && !app.fpv_mode) {
        draw_pogo_hud(app, dl, win_w, win_h);
        return;
    }
#endif
    if (app.web.active && !app.fpv_mode) {
        const auto& f = app.web.flight;
        const float y = app.touch_controls_enabled ? app.touch.top_pills_bottom_y() + 6.f : 14.f;
        char line[128];
        std::snprintf(line,sizeof line,"WEB SWING   %.1f m/s   %s   %.1f s",length(f.velocity),
                      !app.web.enabled ? "Off (F8)" : app.web.tow ? "Towing" : f.attached ? "Attached" : f.remaining > 0 ? "Cooling" : app.web.target.hit ? "Ready" : "Aim at a wall", f.remaining);
        const ImVec2 pos{(win_w - ImGui::CalcTextSize(line).x)*.5f,y};
        dl->AddText({pos.x+1,pos.y+1},IM_COL32_BLACK,line);
        dl->AddText(pos,IM_COL32_WHITE,line);
        for (const auto& m:app.web.marks) {
            const auto white=IM_COL32(255,255,255,int(m.alpha*255));
            if (m.rect) dl->AddRectFilled({m.x,m.y},{m.x+m.u,m.y+m.v},white,m.width);
            else dl->AddLine({m.x,m.y},{m.u,m.v},white,m.width);
        }
        if (!app.web.error.empty()) dl->AddText({20,y+28},IM_COL32(255,100,100,255),app.web.error.c_str());
        return;
    }
    if (app.wallride.active && !app.fpv_mode) {
        draw_wall_ride_hud(app, dl, win_w, win_h);
        return;
    }
    if (app.rope.active && !app.fpv_mode) {
        draw_rope_hud(app, dl, win_w, win_h);
        return;
    }
    if (app.gear.active && !app.fpv_mode) {
        draw_gear_hud(app, dl, win_w, win_h);
        return;
    }
    const float w = static_cast<float>(win_w);
    const float h = static_cast<float>(win_h);
    const float aspect = w / std::max(1.0f, h);
    ImFont* font = ImGui::GetFont();
    const float base_fs = ImGui::GetFontSize();
    const float lh = ImGui::GetTextLineHeight();
    const float s  = std::max(1.0f, app.ui_layout_scale);
    const float safe_l = app.touch_controls_enabled ? app.touch.ctx().settings.safe_left * w : 0.0f;
    const float safe_r = app.touch_controls_enabled ? app.touch.ctx().settings.safe_right * w : 0.0f;
    const float safe_t = app.touch_controls_enabled ? app.touch.ctx().settings.safe_top * h : 0.0f;
    const float safe_b = app.touch_controls_enabled ? app.touch.ctx().settings.safe_bottom * h : 0.0f;

    // Touch HUD placement: Two-Thumb has a wide-open top corner on the move-stick side, keeping
    // the entire center sightline clear even when expanded. Claw / FPV place expanded cards high
    // under the top pills so they stay clear of upper-corner Fire/Jump/Arm/FltMode controls.
    const bool touch_corner_hud = app.touch_controls_enabled && !app.fpv_mode &&
                                  app.touch.active_preset() == TC_PRESET_FPS_TWO_THUMB;
    const bool corner_on_right  = app.touch_controls_enabled && app.touch.left_handed();
    const float corner_margin   = 10.0f * s;
    float corner_x0 = safe_l + corner_margin;
    float corner_max_w = std::max(180.0f, w * 0.30f);
    if (touch_corner_hud) {
        if (!corner_on_right) {
            corner_x0 = safe_l + corner_margin;
            const float pills_l = app.touch.top_pills_left_x();
            if (pills_l > corner_x0 + 120.0f) {
                corner_max_w = std::min(w * 0.34f, pills_l - corner_x0 - 8.0f * s);
            }
        } else {
            const float pills_r = app.touch.top_pills_right_x();
            const float right_edge = w - safe_r - corner_margin;
            if (right_edge > pills_r + 120.0f) {
                corner_max_w = std::min(w * 0.34f, right_edge - pills_r - 8.0f * s);
            }
        }
    }

    auto fit_font_size = [&](const char* text, float want_fs, float max_text_w) -> float {
        const ImVec2 ts = font->CalcTextSizeA(want_fs, FLT_MAX, 0.0f, text);
        if (ts.x > max_text_w && ts.x > 1.0f) {
            return std::max(10.0f, want_fs * (max_text_w / ts.x));
        }
        return want_fs;
    };

    // 1. Top status banner (collapsible: hidden by default on touch; compact 1-line chip on desktop when collapsed)
    float center_top_bottom = app.touch_controls_enabled ? app.touch.top_pills_bottom_y() : 0.0f;
    float corner_bottom     = safe_t + corner_margin;
    if (app.touch_controls_enabled) {
        if (app.hud_expanded) {
            char status_line[192];
            if (!app.fpv_mode) {
                std::snprintf(status_line, sizeof(status_line), "%s | %s | %s | %.0f FPS",
                              qm_preset_label(app.qm_preset),
                              app.fa_force_original_aim ? "Original" : fa_preset_name(app.fa_bank.cfg.preset),
                              weapon_short_name(app.current_weapon),
                              app.fps_smoothed);
            }
#if SB_WITH_FPV
            else {
                const char* cam_str = (app.fpv_cam_view == FpvCamView::Fpv) ? "FPV"
                                    : (app.fpv_cam_view == FpvCamView::Chase) ? "Chase" : "LOS";
                std::snprintf(status_line, sizeof(status_line), "FPV (%s) | %s | %.0f FPS",
                              cam_str,
                              (app.fpv.frame().flags & FPV_DRONE_ARMED) ? "ARMED" : "DISARMED",
                              app.fps_smoothed);
            }
#endif
            const float pad_x = 9.0f * s;
            const float pad_y = 5.0f * s;
            const float max_bw = touch_corner_hud ? corner_max_w : std::max(220.0f, w * 0.44f);
            const float fs = fit_font_size(status_line, std::max(11.0f, base_fs * 0.78f), std::max(40.0f, max_bw - 2.0f * pad_x));
            const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, status_line);
            const float box_w = std::min(max_bw, ts.x + 2.0f * pad_x);
            const float box_h = ts.y + 2.0f * pad_y;
            ImVec2 p0{};
            if (touch_corner_hud) {
                const float x = corner_on_right ? (w - safe_r - corner_margin - box_w) : corner_x0;
                p0 = ImVec2(x, safe_t + corner_margin);
            } else {
                p0 = ImVec2((w - box_w) * 0.5f, center_top_bottom + 6.0f * s);
            }
            const ImVec2 p1(p0.x + box_w, p0.y + box_h);
            dl->AddRectFilled(p0, p1, IM_COL32(14, 18, 24, 188), 6.0f);
            dl->AddRect(p0, p1, IM_COL32(90, 120, 155, 155), 6.0f);
            dl->AddText(font, fs, ImVec2(p0.x + pad_x, p0.y + pad_y), IM_COL32(238, 244, 252, 255), status_line);
            if (touch_corner_hud) corner_bottom = p1.y;
            else                  center_top_bottom = p1.y;
        }
    } else if (!app.hud_expanded) {
        // Desktop collapsed mode: unobtrusive 1-line corner chip
        char chip[160];
        if (!app.fpv_mode) {
            std::snprintf(chip, sizeof(chip), "[%d] %s  |  %.0f FPS  |  H: HUD+",
                          static_cast<int>(app.current_weapon) + 1,
                          weapon_short_name(app.current_weapon),
                          app.fps_smoothed);
        }
#if SB_WITH_FPV
        else {
            const char* cam_str = (app.fpv_cam_view == FpvCamView::Fpv) ? "FPV"
                                : (app.fpv_cam_view == FpvCamView::Chase) ? "Chase" : "LOS";
            std::snprintf(chip, sizeof(chip), "FPV (%s)  |  %s  |  %.0f FPS  |  H: HUD+",
                          cam_str,
                          (app.fpv.frame().flags & FPV_DRONE_ARMED) ? "ARMED" : "DISARMED",
                          app.fps_smoothed);
        }
#endif
        const ImVec2 ts = ImGui::CalcTextSize(chip);
        const ImVec2 p0(14.0f, 14.0f);
        const ImVec2 p1(p0.x + ts.x + 20.0f, p0.y + ts.y + 12.0f);
        dl->AddRectFilled(p0, p1, IM_COL32(14, 18, 24, 175), 6.0f);
        dl->AddRect(p0, p1, IM_COL32(90, 120, 155, 145), 6.0f);
        dl->AddText(ImVec2(p0.x + 10.0f, p0.y + 6.0f), IM_COL32(226, 236, 248, 245), chip);
    } else {
        // Desktop expanded mode: top-left 2-line status banner
        char line1[192];
        if (!app.fpv_mode) {
            std::snprintf(line1, sizeof(line1), "MODE: FPS  |  Move: %s  |  Aim: %s  |  [%d] %s %s %.0f RPM  |  %.0f FPS",
                          qm_preset_label(app.qm_preset),
                          app.fa_force_original_aim ? "Off (original)" : fa_preset_name(app.fa_bank.cfg.preset),
                          static_cast<int>(app.current_weapon) + 1,
                          weapon_name(app.current_weapon),
                          app.weapon().auto_fire ? "AUTO" : (app.pilot_gun_out() && weapon_gun(app.weapon())->fire_mode == PG_FIRE_BURST) ? "BURST" : "SEMI",
                          app.weapon().rpm,
                          app.fps_smoothed);
        }
#if SB_WITH_FPV
        else {
            const char* cam_str = (app.fpv_cam_view == FpvCamView::Fpv) ? "FPV"
                                : (app.fpv_cam_view == FpvCamView::Chase) ? "Chase" : "LOS";
            std::snprintf(line1, sizeof(line1), "MODE: FPV DRONE (%s)  |  %s  |  %.0f FPS",
                          cam_str,
                          (app.fpv.frame().flags & FPV_DRONE_ARMED) ? "ARMED" : "DISARMED",
                          app.fps_smoothed);
        }
#endif
        const auto& kb = app.input.bindings;
        const char* k_grp  = action_key_label(app, kb.grapple);
        const char* k_grp2 = action_key_label(app, kb.grapple_alt);
        const char* k_bmk  = action_key_label(app, kb.bookmark_save);
        const char* k_slo  = action_key_label(app, kb.slowmo_toggle);
        const char* k_rst  = action_key_label(app, kb.quick_reset);
        char reset_hint[64]; // R reloads while a mods/pilot-guns weapon is out
        std::snprintf(reset_hint, sizeof(reset_hint), app.pilot_gun_out() ? "%s: Reload  |  Bksp: Reset" : "%s: Reset", k_rst);
        char line2[220];
        if (app.ui_open || app.adv_report_open || app.adv_trends_open || app.duel_summary_open || app.weapon_list_open) {
            const char* ctrl_mode = app.controller_ui_focus
                ? "Select/View: Controller -> UI"
                : (app.controller_bypasses_menu ? "Select/View: Controller -> Game" : "Select/View: UI Focus");
            std::snprintf(line2, sizeof(line2),
                          "UI UNLOCKED  |  %s  |  Tab/Esc/Start: Resume  |  F11: Full",
                          ctrl_mode);
        }
#if SB_WITH_FPV
        else if (app.fpv_mode) {
            std::snprintf(line2, sizeof(line2),
                          "Enter: Arm | W/S: Hover | A/D: Yaw | Arrows: Pitch/Roll | %s: Reset | V: Cam | %s: FPS | H: Compact",
                          k_rst, kb.is_esdf() ? "U" : "F");
        } else if (app.is_in_apex_context()) {
            std::snprintf(line2, sizeof(line2),
                          "Tab/Esc/Start: Menu  |  %s: %s  |  %s: Bookmark  |  %s: Slow-Mo  |  %s: Reset  |  H: Compact  |  F1: HUD",
                          k_grp, app.skill_button_name(), k_bmk, k_slo, k_rst);
        } else if (app.skill_button_active()) {
            std::snprintf(line2, sizeof(line2),
                          "Tab/Esc/Start: Menu  |  1-9, 0, -/D-pad: Weapon  |  %s/%s: %s  |  %s: Drill  |  %s  |  H: Compact  |  F1: HUD",
                          k_grp, k_grp2, app.skill_button_name(), k_bmk, reset_hint);
        } else {
            std::snprintf(line2, sizeof(line2),
                          "Tab/Esc/Start: Menu  |  1-9, 0, -/D-pad: Weapon  |  %s: Drill  |  %s: FPV  |  %s  |  H: Compact  |  F1: HUD",
                          k_bmk, kb.is_esdf() ? "U" : "F", reset_hint);
        }
#else
        else if (app.is_in_apex_context()) {
            std::snprintf(line2, sizeof(line2),
                          "Tab/Esc/Start: Menu  |  %s: %s  |  %s: Bookmark  |  %s: Slow-Mo  |  %s: Reset  |  H: Compact  |  F1: HUD",
                          k_grp, app.skill_button_name(), k_bmk, k_slo, k_rst);
        } else if (app.skill_button_active()) {
            std::snprintf(line2, sizeof(line2),
                          "Tab/Esc/Start: Menu  |  1-9, 0, -/D-pad: Weapon  |  %s/%s: %s  |  %s: Drill  |  %s  |  H: Compact  |  F1: HUD",
                          k_grp, k_grp2, app.skill_button_name(), k_bmk, reset_hint);
        } else {
            std::snprintf(line2, sizeof(line2),
                          "Tab/Esc/Start: Menu  |  1-9, 0, -/D-pad: Weapon  |  %s: Drill  |  %s  |  H: Compact  |  F1: HUD",
                          k_bmk, reset_hint);
        }
#endif
        const float box_w = std::min(w - 28.0f, std::max(ImGui::CalcTextSize(line1).x, ImGui::CalcTextSize(line2).x) + 24.0f);
        const ImVec2 p0(14.0f, 14.0f);
        const ImVec2 p1(p0.x + box_w, p0.y + lh * 2.0f + 22.0f);
        dl->AddRectFilled(p0, p1, IM_COL32(14, 18, 24, 195), 6.0f);
        dl->AddRect(p0, p1, IM_COL32(90, 120, 155, 165), 6.0f);
        dl->PushClipRect(p0, p1, true);
        dl->AddText(ImVec2(p0.x + 12.0f, p0.y + 8.0f), IM_COL32(238, 244, 252, 255), line1);
        dl->AddText(ImVec2(p0.x + 12.0f, p0.y + 12.0f + lh), IM_COL32(170, 190, 212, 235), line2);
        dl->PopClipRect();
    }

    if (!app.fpv_mode) {
        // 1b. Aiming Range stats badge (collapsible via HUD pill / H key; placed in open corner away from crosshair)
        const DummyStats ds = app.dummies.aggregate_stats();
        const bool show_dummy_stats = app.dummies.cfg.enabled && !app.drill.active() &&
                                      (ds.total_hits() > 0 || app.last_teleport == TeleportId::AimingRange);
        const bool show_range_badge = app.hud_expanded && !app.drill.active() &&
                                      !app.adv_trainer.active() && !app.duel.active() &&
                                      (app.aim_stats.shots_fired > 0 || app.last_teleport == TeleportId::AimingRange);
        if (show_range_badge) {
            char st[5][128];
            int n = 0;
            std::snprintf(st[n++], sizeof(st[0]), "AIM RANGE | Acc %5.1f%% | %s", app.aim_stats.accuracy_pct(),
                          weapon_short_name(app.current_weapon));
            if (app.aim_stats.pellets_fired > app.aim_stats.shots_fired) {
                std::snprintf(st[n++], sizeof(st[0]), "Hits %d/%d | Pellets %d/%d (%.0f%%) | Strk %d",
                              app.aim_stats.target_hits,
                              app.aim_stats.shots_fired,
                              app.aim_stats.pellets_hit,
                              app.aim_stats.pellets_fired,
                              app.aim_stats.pellet_hit_pct(),
                              app.aim_stats.current_streak);
            } else {
                std::snprintf(st[n++], sizeof(st[0]), "Hits %d/%d | Streak %d (Best %d)",
                              app.aim_stats.target_hits,
                              app.aim_stats.shots_fired,
                              app.aim_stats.current_streak,
                              app.aim_stats.best_streak);
            }
            const DiscStats& dst = app.discs.stats;
            if (app.discs_active() && dst.launched > 0) {
                std::snprintf(st[n++], sizeof(st[0]), "Discs %d/%d (%.0f%%) | Hits %d | Best %d",
                              dst.breaks, dst.breaks + dst.misses, dst.break_pct(), dst.hits, dst.best_streak);
            }
            if (show_dummy_stats) {
                std::snprintf(st[n++], sizeof(st[0]), "Dummy H:%d U:%d L:%d | HS %.0f%%",
                              ds.zone_hits[0], ds.zone_hits[1], ds.zone_hits[2], ds.headshot_pct());
                if (app.dummies.cfg.hp_enabled) {
                    const int li = app.last_hit_dummy;
                    const float hp = (li >= 0 && li < static_cast<int>(app.dummies.dummies.size()))
                        ? app.dummies.dummies[static_cast<size_t>(li)].hp() : app.dummies.cfg.max_hp;
                    std::snprintf(st[n++], sizeof(st[0]), "Kills %d | TTK %.0fms (Best %.0f) | HP %.0f",
                                  ds.kills, app.last_dummy_ttk_s * 1000.0f, ds.best_ttk_s * 1000.0f, hp);
                }
            }
            const float pad_x = app.touch_controls_enabled ? 9.0f * s : 12.0f;
            const float pad_y = app.touch_controls_enabled ? 6.0f * s : 8.0f;
            const float row_gap = app.touch_controls_enabled ? 2.5f * s : 4.0f;
            const float max_bw = touch_corner_hud ? corner_max_w
                               : (app.touch_controls_enabled ? std::max(220.0f, w * 0.44f) : std::max(260.0f, w * 0.42f));
            float fs = app.touch_controls_enabled ? std::max(10.5f, base_fs * 0.74f) : base_fs;
            for (int i = 0; i < n; ++i) {
                fs = std::min(fs, fit_font_size(st[i], fs, std::max(40.0f, max_bw - 2.0f * pad_x)));
            }
            float tw = 0.0f;
            float line_h = fs * 1.15f;
            for (int i = 0; i < n; ++i) {
                const ImVec2 sz = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, st[i]);
                tw = std::max(tw, sz.x);
                line_h = std::max(line_h, sz.y);
            }
            const float sw = std::min(max_bw, tw + 2.0f * pad_x);
            const float sh = line_h * static_cast<float>(n) + row_gap * static_cast<float>(n - 1) + 2.0f * pad_y;
            ImVec2 sp0{};
            if (touch_corner_hud) {
                const float x = corner_on_right ? (w - safe_r - corner_margin - sw) : corner_x0;
                sp0 = ImVec2(x, corner_bottom + 6.0f * s);
            } else if (app.touch_controls_enabled) {
                sp0 = ImVec2((w - sw) * 0.5f, center_top_bottom + 6.0f * s);
            } else {
                sp0 = ImVec2(w - sw - 14.0f, 14.0f);
            }
            const ImVec2 sp1(sp0.x + sw, sp0.y + sh);
            dl->AddRectFilled(sp0, sp1, IM_COL32(14, 18, 24, 188), 6.0f);
            dl->AddRect(sp0, sp1, IM_COL32(130, 165, 110, 165), 6.0f);
            for (int i = 0; i < n; ++i) {
                const ImU32 col = (i == 0) ? IM_COL32(230, 252, 212, 255)
                                : (i == 1) ? IM_COL32(182, 214, 192, 235)
                                           : IM_COL32(255, 206, 150, 240);
                dl->AddText(font, fs, ImVec2(sp0.x + pad_x, sp0.y + pad_y + static_cast<float>(i) * (line_h + row_gap)), col, st[i]);
            }
            if (touch_corner_hud)            corner_bottom = sp1.y;
            else if (app.touch_controls_enabled) center_top_bottom = sp1.y;
        }

        // 1c. Drill HUD: countdown / time left / live metrics (top-center; directly under top pills on touch)
        if (app.drill.active()) {
            const DrillMetrics& m = app.drill.metrics();
            char d1[128];
            char d2[160];
            if (app.drill.phase() == DrillPhase::Countdown) {
                std::snprintf(d1, sizeof(d1), "%s (%s)  starts in %.1f s",
                              drill_type_name(app.drill.config().type),
                              drill_difficulty_name(app.drill.config().difficulty),
                              app.drill.countdown_left());
            } else {
                std::snprintf(d1, sizeof(d1), "%s (%s)  %4.1f s left",
                              drill_type_name(app.drill.config().type),
                              drill_difficulty_name(app.drill.config().difficulty),
                              app.drill.time_left());
            }
            if (app.drill.config().type == DrillType::SmoothTrack) {
                std::snprintf(d2, sizeof(d2), "On target %5.1f%%  |  Hits %d / %d  |  Score %d",
                              m.on_target_pct(), m.hits, m.shots, drill_score(app.drill.config().type, m));
            } else {
                std::snprintf(d2, sizeof(d2), "Kills %d  |  Acc %5.1f%%  |  TTT %.0f ms  |  Score %d",
                              m.kills, m.accuracy_pct(), m.mean_ttt_ms(), drill_score(app.drill.config().type, m));
            }
            const float bw = std::min(w - 28.0f, std::max(ImGui::CalcTextSize(d1).x, ImGui::CalcTextSize(d2).x) + 28.0f);
            const float y0 = app.touch_controls_enabled
                ? (center_top_bottom + 8.0f * s)
                : (app.hud_expanded ? 76.0f : 14.0f);
            const ImVec2 p0((w - bw) * 0.5f, y0);
            const ImVec2 p1(p0.x + bw, y0 + lh * 2.0f + 22.0f);
            dl->AddRectFilled(p0, p1, IM_COL32(20, 14, 30, 215), 6.0f);
            dl->AddRect(p0, p1, IM_COL32(200, 140, 255, 200), 6.0f, 0, 1.5f);
            dl->AddText(ImVec2(p0.x + 14.0f, p0.y + 8.0f), IM_COL32(240, 226, 255, 255), d1);
            dl->AddText(ImVec2(p0.x + 14.0f, p0.y + 12.0f + lh), IM_COL32(214, 196, 240, 240), d2);
            // Draining time bar
            const float frac = app.drill.phase() == DrillPhase::Running
                ? std::clamp(app.drill.time_left() / std::max(1.0f, app.drill.config().duration_s), 0.0f, 1.0f) : 1.0f;
            dl->AddRectFilled(ImVec2(p0.x + 6.0f, p1.y - 5.0f), ImVec2(p0.x + 6.0f + (bw - 12.0f) * frac, p1.y - 2.0f),
                              IM_COL32(200, 140, 255, 230), 1.5f);
        }

        // 2. free-aim Debug Ellipse (optional)
        if (app.fa_debug_ellipse) {
            fa_debug_info_t dbg{};
            fa_get_debug_info(&app.fa_state, &dbg);

            // When paused in menu without controller bypass, derive zone live from fa_bank.cfg
            const bool live_stepping = !app.ui_open || app.controller_bypasses_menu;
            const float live_fov_scale = fa_fov_scale(app.current_world_fovy, app.base_world_fovy_deg);
            const float zx = std::max(0.1f, (live_stepping && dbg.active) ? dbg.zone_x : (app.fa_bank.cfg.zone_x * live_fov_scale));
            const float zy = std::max(0.1f, (live_stepping && dbg.active) ? dbg.zone_y : (app.fa_bank.cfg.zone_y * live_fov_scale));
            constexpr int kSegs = 64;
            ImVec2 pts[kSegs];
            for (int i = 0; i < kSegs; ++i) {
                const float a = (static_cast<float>(i) / static_cast<float>(kSegs)) * 2.0f * kPi;
                const float ang[2] = {std::cos(a) * zx, std::sin(a) * zy};
                float ndc[2] = {0, 0};
                fa_project_reticle_ndc(ang, app.current_world_fovy, aspect, ndc);
                pts[i] = ImVec2((ndc[0] * 0.5f + 0.5f) * w, (0.5f - ndc[1] * 0.5f) * h);
            }
            dl->AddPolyline(pts, kSegs, IM_COL32(80, 200, 255, 190), ImDrawFlags_Closed, 1.5f);

            auto proj_pt = [&](const float deg[2]) -> ImVec2 {
                float ndc[2] = {0, 0};
                fa_project_reticle_ndc(deg, app.current_world_fovy, aspect, ndc);
                return ImVec2((ndc[0] * 0.5f + 0.5f) * w, (0.5f - ndc[1] * 0.5f) * h);
            };
            const ImVec2 target_px  = proj_pt(dbg.target);
            const ImVec2 display_px = proj_pt(dbg.display);
            const float  tot[2]     = {dbg.target[0] + dbg.over[0], dbg.target[1] + dbg.over[1]};
            const ImVec2 over_px    = proj_pt(tot);

            dl->AddLine(target_px, over_px, IM_COL32(255, 155, 50, 220), 2.0f);
            dl->AddCircleFilled(target_px, 4.0f, IM_COL32(80, 220, 255, 255));
            dl->AddCircle(display_px, 6.0f, IM_COL32(90, 255, 140, 255), 16, 1.5f);

            char dtxt[256];
            std::snprintf(dtxt, sizeof(dtxt),
                          "FA Debug | zone=(%.1f, %.1f) deg | lead=%.2f catchup=%.2f (v=%.1f,%.1f) | src=%s%s",
                          zx, zy, dbg.lead_rate, dbg.catchup_rate,
                          dbg.catchup_vel[0], dbg.catchup_vel[1],
                          fa_input_source_name(dbg.last_input),
                          dbg.edge_turn_active ? " [EDGE-TURN]" : "");
            const float dw = ImGui::CalcTextSize(dtxt).x + 20.0f;
            dl->AddRectFilled(ImVec2(14.0f, 74.0f), ImVec2(14.0f + dw, 98.0f), IM_COL32(14, 18, 24, 180), 4.0f);
            dl->AddText(ImVec2(24.0f, 79.0f), IM_COL32(130, 230, 255, 255), dtxt);
        }

        // 3. free-aim Sub-Pixel Unlocked Reticle (projected with WORLD FOV, never viewmodel FOV)
        float ndc[2] = {0.0f, 0.0f};
        fa_project_reticle_ndc(app.aim_reticle_deg().data(), app.current_world_fovy, aspect, ndc);
        float rx = (ndc[0] * 0.5f + 0.5f) * w;
        float ry = (0.5f - ndc[1] * 0.5f) * h;
        if (!app.fa_bank.cfg.reticle.smooth_reticle) {
            rx = std::floor(rx) + 0.5f;
            ry = std::floor(ry) + 0.5f;
        }

        // Sniper scope: black vignette + duplex crosshair once fully scoped (viewmodel is hidden then)
        const bool scoped = app.scope_view_active();
        if (scoped) {
            const float a = std::clamp((app.ads_amount - 0.85f) / 0.12f, 0.0f, 1.0f);
            draw_scope_overlay(dl, w, h, rx, ry, a);
        } else if (app.fa_out.show_reticle) {
            draw_reticle_shape(dl, rx, ry, app.reticle);
        }
        if (app.weapon().has_cycle_feedback() && app.reticle.shot_ready_indicator) {
            draw_bolt_cycle_indicator(dl, rx, ry, w, h, scoped, app.bolt);
        }
        if (app.pilot_gun_out()) draw_pilot_gun_hud(app, dl, rx, ry, w, h);
        if (app.smart_pistol_out()) draw_smart_lock_hud(app, dl, rx, ry, w, h);
        if (app.pilot_gun_out() && app.weapon().gun == PG_ARCHER) draw_archer_hud(app, dl, rx, ry, w, h);
        draw_grenade_hud(app, dl, rx, ry, w, h);
        // Shocked: a calm blue veil, and a short warm one from a blast close by. Never more than a quarter
        if (const float blue = 0.25f * app.blasts.effects * app.blasts.player_shock.strength() * app.blasts.player_shock.shock.screen; blue > 0.004f)
            dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(w, h), IM_COL32(110, 170, 255, static_cast<int>(255.0f * std::min(0.25f, blue))));
        if (const float warm = 0.16f * app.blasts.effects * app.blasts.flash; warm > 0.004f)
            dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(w, h), IM_COL32(255, 214, 160, static_cast<int>(255.0f * std::min(0.16f, warm))));
        draw_weapon_strip(app, dl, w, h);
        if (app.assist.overlay) draw_aim_assist_overlay(app, dl, w, h);
        if (!scoped && app.grapple_active()) {
            draw_grapple_reticle_hud(app, dl, rx, ry);
        }
        if (app.stim_chosen()) {
            draw_stim_view(app, dl, w, h);
            if (!scoped) draw_stim_ring(app, dl, rx, ry);
        }

        // Hit marker X flash at reticle position
        if (app.hit_marker_timer > 0.0f && app.hit_marker_was_target) {
            // Headshots: larger, thicker gold X + "HEADSHOT" tag; body hits: classic red X
            const bool hs = app.hit_marker_headshot;
            const float t = std::clamp(app.hit_marker_timer / (hs ? 0.32f : 0.22f), 0.0f, 1.0f);
            const int a = static_cast<int>(t * 255.0f);
            const ImU32 hc = hs ? IM_COL32(255, 210, 60, a) : IM_COL32(255, 90, 75, a);
            const float d0 = hs ? 6.0f : 5.0f;
            const float d1 = hs ? 18.0f : 13.0f;
            const float th = hs ? 3.2f : 2.2f;
            dl->AddLine(ImVec2(rx - d1, ry - d1), ImVec2(rx - d0, ry - d0), hc, th);
            dl->AddLine(ImVec2(rx + d0, ry - d0), ImVec2(rx + d1, ry - d1), hc, th);
            dl->AddLine(ImVec2(rx - d1, ry + d1), ImVec2(rx - d0, ry + d0), hc, th);
            dl->AddLine(ImVec2(rx + d0, ry + d0), ImVec2(rx + d1, ry + d1), hc, th);
            if (hs) {
                const char* tag = "HEADSHOT";
                const ImVec2 ts = ImGui::CalcTextSize(tag);
                dl->AddText(ImVec2(rx - ts.x * 0.5f + 1.0f, ry + d1 + 7.0f), IM_COL32(0, 0, 0, a), tag);
                dl->AddText(ImVec2(rx - ts.x * 0.5f, ry + d1 + 6.0f), hc, tag);
            }
        }

        // 4. Bottom-center Quake Speedometer (font-scaled for high-DPI; compact when touch HUD is collapsed)
        float speedo_top_y = h - safe_b - 14.0f * s;
        if (!scoped) {
            const bool compact_speedo = app.touch_controls_enabled && !app.hud_expanded;
            const float spd_mps = app.qm_state.horiz_speed * app.qm_speed_scale;
            const float spd_ups = spd_mps * kMpsToUps;
            const float pk_mps  = app.qm_state.peak_speed * app.qm_speed_scale;
            const float slope_deg = std::acos(std::clamp(app.player_char.slope_normal.z, -1.0f, 1.0f)) * kRadToDeg;

            char spd_line[128];
            if (compact_speedo) {
                std::snprintf(spd_line, sizeof(spd_line), "%4.1f m/s (%4.0f UPS) | Pk %.1f", spd_mps, spd_ups, pk_mps);
            } else {
                std::snprintf(spd_line, sizeof(spd_line), "%5.2f m/s (%4.0f UPS) | Peak %.1f", spd_mps, spd_ups, pk_mps);
            }
            char state_line[128] = "";
            if (!compact_speedo) {
                std::snprintf(state_line, sizeof(state_line), "State: %-6s | %s | Slope %4.1f deg",
                              qm_mode_name(app.qm_state.mode),
                              app.player_char.on_ground ? "GROUND" : "AIR",
                              slope_deg);
            }

            const float pad_x = app.touch_controls_enabled ? 9.0f * s : 12.0f;
            const float pad_y = app.touch_controls_enabled ? 5.0f * s : 8.0f;
            const float gap_y = app.touch_controls_enabled ? 3.0f * s : 4.0f;
            // On touch, stay strictly inside the open gap between the left move stick and Dash button
            const float max_box_w = app.touch_controls_enabled ? std::max(210.0f, w * 0.275f) : std::max(320.0f, w * 0.40f);
            const float want_fs = app.touch_controls_enabled ? std::max(10.5f, base_fs * (compact_speedo ? 0.72f : 0.70f)) : base_fs;
            float fs = fit_font_size(spd_line, want_fs, std::max(60.0f, max_box_w - 2.0f * pad_x));
            if (!compact_speedo) {
                fs = std::min(fs, fit_font_size(state_line, fs, std::max(60.0f, max_box_w - 2.0f * pad_x)));
            }
            const ImVec2 sz1 = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, spd_line);
            const ImVec2 sz2 = compact_speedo ? ImVec2(0.0f, 0.0f) : font->CalcTextSizeA(fs, FLT_MAX, 0.0f, state_line);
            const float line_h = std::max(sz1.y, sz2.y);

            const bool show_pips = app.qm_params.dash_enabled && app.qm_params.dash_max_stamina > 0;
            const float bar_h = compact_speedo ? std::max(5.0f, 4.5f * s) : std::max(7.0f, 6.0f * s);
            const float pip_h = std::max(4.0f, 3.5f * s);

            const float min_box_w = app.touch_controls_enabled ? 170.0f : 310.0f;
            const float box_w = std::clamp(std::max(sz1.x, sz2.x) + 2.0f * pad_x, min_box_w, max_box_w);
            float box_h = pad_y + line_h + gap_y + bar_h + pad_y;
            if (!compact_speedo) box_h += line_h + gap_y;
            if (show_pips)       box_h += pip_h + gap_y;

            const float bottom_pad = safe_b + (app.touch_controls_enabled ? 8.0f * s : 16.0f);
            const ImVec2 p0(w * 0.5f - box_w * 0.5f, h - box_h - bottom_pad);
            const ImVec2 p1(p0.x + box_w, p0.y + box_h);
            speedo_top_y = p0.y;

            dl->AddRectFilled(p0, p1, IM_COL32(14, 18, 24, compact_speedo ? 182 : 202), 8.0f);
            dl->AddRect(p0, p1, IM_COL32(90, 125, 165, 175), 8.0f);

            float cur_y = p0.y + pad_y;
            dl->AddText(font, fs, ImVec2(p0.x + pad_x, cur_y), IM_COL32(245, 250, 255, 255), spd_line);
            cur_y += line_h + gap_y;

            if (!compact_speedo) {
                dl->AddText(font, fs, ImVec2(p0.x + pad_x, cur_y), IM_COL32(175, 205, 232, 240), state_line);
                cur_y += line_h + gap_y;
            }

            // Color-coded horizontal speed bar (0..22 m/s)
            const ImVec2 bar0(p0.x + pad_x, cur_y);
            const ImVec2 bar1(p1.x - pad_x, cur_y + bar_h);
            dl->AddRectFilled(bar0, bar1, IM_COL32(34, 42, 52, 230), 3.0f);
            const float frac = std::clamp(spd_mps / 22.0f, 0.0f, 1.0f);
            const ImU32 bar_col = (spd_mps < 9.5f)  ? IM_COL32(72, 196, 255, 240)
                                : (spd_mps < 14.5f) ? IM_COL32(84, 235, 136, 240)
                                                    : IM_COL32(255, 152, 56, 245);
            dl->AddRectFilled(bar0, ImVec2(bar0.x + (bar1.x - bar0.x) * frac, bar1.y), bar_col, 3.0f);
            cur_y += bar_h + gap_y;

            // Dash stamina pips when dash is enabled
            if (show_pips) {
                const int pips = std::min(app.qm_params.dash_max_stamina, 5);
                const float pip_w = std::max(12.0f, 12.0f * s);
                const float pip_step = pip_w + 3.0f * s;
                for (int i = 0; i < pips; ++i) {
                    const float fill = std::clamp(app.qm_state.stamina - static_cast<float>(i), 0.0f, 1.0f);
                    const ImVec2 sp0(p1.x - pad_x - static_cast<float>(pips - i) * pip_step + 3.0f * s, cur_y);
                    const ImVec2 sp1(sp0.x + pip_w, sp0.y + pip_h);
                    dl->AddRectFilled(sp0, sp1, IM_COL32(42, 48, 58, 220), 2.0f);
                    dl->AddRectFilled(sp0, ImVec2(sp0.x + pip_w * fill, sp1.y), IM_COL32(190, 120, 255, 255), 2.0f);
                }
            }
        }

        // Reserve a single line above the speedometer, below the other toasts.
        if (!scoped && app.movement_feedback_active() && app.move_result.remaining > 0.0f) {
            const auto& result = app.move_result;
            const float width = std::min(w - safe_l - safe_r - 24.0f * s,
                                         app.touch_controls_enabled ? std::max(210.0f, w * 0.275f) : w * 0.48f);
            const float fs = fit_font_size(result.text, base_fs, std::max(60.0f, width - 20.0f * s));
            const ImVec2 size = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, result.text);
            const float top = speedo_top_y - size.y - 14.0f * s;
            if (top > h * 0.5f + 40.0f * s && size.x + 20.0f * s <= width) {
                const float fade = std::min(1.0f, result.remaining / 0.2f);
                const int alpha = static_cast<int>(255 * fade);
                const float x = (w - size.x) * 0.5f;
                dl->AddRectFilled(ImVec2(x - 10.0f * s, top), ImVec2(x + size.x + 10.0f * s, speedo_top_y - 6.0f * s),
                                  IM_COL32(12, 19, 27, static_cast<int>(222 * fade)), 6.0f * s);
                dl->AddText(font, fs, ImVec2(x, top + 4.0f * s),
                            result.first ? IM_COL32(255, 218, 100, alpha) : IM_COL32(152, 240, 230, alpha), result.text);
                speedo_top_y = top;
            }
        }

        // 5. Last shot / DISC BREAK telemetry toast (stacked strictly ABOVE speedometer, auto-fades, clear of Dash & stick)
        if (!app.last_hit_text.empty() && app.last_hit_timer > 0.0f) {
            const float fade = std::clamp(app.last_hit_timer / 0.6f, 0.0f, 1.0f);
            const float pad_tx = app.touch_controls_enabled ? 8.0f * s : 12.0f;
            const float pad_ty = app.touch_controls_enabled ? 4.0f * s : 5.0f;
            const float max_toast_w = app.touch_controls_enabled
                ? std::max(210.0f, w * 0.275f)
                : std::max(260.0f, w * 0.70f);
            const float want_tfs = app.touch_controls_enabled ? std::max(10.0f, base_fs * 0.72f) : base_fs;
            const float tfs = fit_font_size(app.last_hit_text.c_str(), want_tfs, std::max(60.0f, max_toast_w - 2.0f * pad_tx));
            const ImVec2 ts = font->CalcTextSizeA(tfs, FLT_MAX, 0.0f, app.last_hit_text.c_str());
            const float tw = std::min(max_toast_w, ts.x + 2.0f * pad_tx);
            const float th = ts.y + 2.0f * pad_ty;
            const ImVec2 tp(w * 0.5f - tw * 0.5f, speedo_top_y - th - 8.0f * s);
            const int bg_a  = static_cast<int>(185.0f * fade);
            const int brd_a = static_cast<int>(145.0f * fade);
            const int txt_a = static_cast<int>(255.0f * fade);
            dl->AddRectFilled(tp, ImVec2(tp.x + tw, tp.y + th), IM_COL32(16, 20, 26, bg_a), 5.0f);
            dl->AddRect(tp, ImVec2(tp.x + tw, tp.y + th), IM_COL32(255, 210, 95, brd_a), 5.0f);
            dl->AddText(font, tfs, ImVec2(tp.x + (tw - ts.x) * 0.5f, tp.y + pad_ty), IM_COL32(255, 224, 120, txt_a), app.last_hit_text.c_str());
            if (app.movement_feedback_active() && app.move_result.remaining > 0.0f) speedo_top_y = tp.y;
        }

        // 6. Optional Real-Time Apex Movement HUD, Course HUD & Practice Mode Overlays
        if (!scoped) {
            const float apex_top_y = app.touch_controls_enabled
                ? (center_top_bottom + 8.0f * s)
                : (app.hud_expanded ? 76.0f : (safe_t + 14.0f));
            if (app.show_apex_hud && app.movement_touch_card()) {
                if (touch_corner_hud) {
                    draw_movement_touch_card(app, dl, corner_on_right ? w - safe_r - corner_margin : corner_x0,
                                          corner_bottom + (app.hud_expanded ? 6.0f * s : 0.0f), corner_on_right, corner_max_w, s);
                } else if (!app.drill.active() && !app.adv_trainer.active() && !app.duel.active()) {
                    // Claw has buttons in both top corners; the modes above use the top center themselves
                    const float card_w = std::max(220.0f, w * 0.26f);
                    draw_movement_touch_card(app, dl, (w - card_w) * 0.5f, center_top_bottom + 6.0f * s, false, card_w, s);
                }
            }
            draw_apex_movement_hud(app, dl, w, h, speedo_top_y, apex_top_y, safe_l, safe_r, safe_t, safe_b);
        }
    }

    // Gyro Toggle-mode ON/OFF notice: pops up on each flip, holds, then fades (touch shows it on the gyro pill)
    if (!app.ui_open && !app.fpv_mode && app.gyro_toggle_toast_timer > 0.0f &&
        !(app.touch_controls_enabled && app.touch.gyro_pill_visible())) {
        const bool   on   = app.gyro_toggle_toast_prev == 1;
        const char*  gmsg = on ? "GYRO ON (Toggle)" : "GYRO OFF (Toggle)";
        const float  fade = toggle_toast_alpha(app.gyro_toggle_toast_timer);
        const ImVec2 ts   = ImGui::CalcTextSize(gmsg);
        const ImVec2 p0((w - ts.x) * 0.5f - 10.0f, safe_t + 14.0f * s);
        const ImVec2 p1(p0.x + ts.x + 20.0f, p0.y + ts.y + 10.0f);
        dl->AddRectFilled(p0, p1, on ? IM_COL32(14, 32, 24, static_cast<int>(210 * fade))
                                     : IM_COL32(36, 24, 14, static_cast<int>(210 * fade)), 6.0f);
        dl->AddRect(p0, p1, on ? IM_COL32(110, 240, 175, static_cast<int>(220 * fade))
                               : IM_COL32(255, 180, 72, static_cast<int>(220 * fade)), 6.0f, 0, 1.4f);
        dl->AddText(ImVec2(p0.x + 10.0f, p0.y + 5.0f),
                    on ? IM_COL32(150, 250, 195, static_cast<int>(255 * fade))
                       : IM_COL32(255, 205, 110, static_cast<int>(255 * fade)), gmsg);
    }

    // L1 Force Original Aim toggle toast (top centre, below the gyro prompt row, fades out)
    if (!app.ui_open && !app.fpv_mode && app.fa_toggle_toast_timer > 0.0f) {
        char tmsg[96];
        if (app.fa_force_original_aim) {
            std::snprintf(tmsg, sizeof(tmsg), "FORCE ORIGINAL AIM: ON  (free-aim off)");
        } else {
            std::snprintf(tmsg, sizeof(tmsg), "FORCE ORIGINAL AIM: OFF  (free-aim %s)", fa_preset_name(app.fa_bank.cfg.preset));
        }
        const float  fade = toggle_toast_alpha(app.fa_toggle_toast_timer);
        const ImVec2 ts   = ImGui::CalcTextSize(tmsg);
        const ImVec2 p0((w - ts.x) * 0.5f - 12.0f, safe_t + 52.0f * s);
        const ImVec2 p1(p0.x + ts.x + 24.0f, p0.y + ts.y + 12.0f);
        const ImU32  edge = app.fa_force_original_aim ? IM_COL32(150, 200, 255, static_cast<int>(230 * fade))
                                                      : IM_COL32(120, 255, 150, static_cast<int>(230 * fade));
        dl->AddRectFilled(p0, p1, IM_COL32(14, 20, 30, static_cast<int>(215 * fade)), 6.0f);
        dl->AddRect(p0, p1, edge, 6.0f, 0, 1.4f);
        dl->AddText(ImVec2(p0.x + 12.0f, p0.y + 6.0f), edge, tmsg);
    }

    if (!app.ui_open && gyro_calibration_prompt_wanted(app)) {
        const char* msg = app.wa_player.gyro_cfg.auto_calibrate
            ? "Gyro not calibrated yet: set the device down for ~1 s, or open MENU > Calibrate Now"
            : "Gyro not calibrated: open MENU > Calibrate Now and hold the device still for ~1 s";
        const ImVec2 ts = ImGui::CalcTextSize(msg);
        const ImVec2 p0((w - ts.x) * 0.5f - 10.0f, h * 0.22f);
        const ImVec2 p1(p0.x + ts.x + 20.0f, p0.y + ts.y + 12.0f);
        dl->AddRectFilled(p0, p1, IM_COL32(40, 30, 10, 220), 4.0f);
        dl->AddText(ImVec2(p0.x + 10.0f, p0.y + 6.0f), IM_COL32(255, 205, 90, 255), msg);
    }
}

static ImU32 touch_col(int r, int g, int b, float a) {
    return IM_COL32(r, g, b, static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255.0f + 0.5f));
}

// Renders mods/touch-controls tc_build_draw_list() items at their exact pixel geometry.
static void draw_touch_overlay(const SandboxApp& app) {
    if (!app.touch_controls_enabled) return;

    tc_draw_list_t list{};
    app.touch.build_draw_list(&list); // Already gated: pills only while the Tuning Panel / libfpv overlay is open
    if (list.count <= 0) return;

    ImDrawList* dl   = ImGui::GetForegroundDrawList();
    ImFont* font     = ImGui::GetFont();
    const float base_font = ImGui::GetFontSize();

    auto draw_label = [&](const tc_draw_item_t& it, float a, float label_k = 1.0f) {
        if (it.label[0] == '\0') return;
        float fs = std::min(base_font, std::max(10.0f, it.pry * 0.62f));
        ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, it.label);
        const float max_w = it.prx * 1.75f;
        if (ts.x > max_w && ts.x > 0.0f) {
            fs *= max_w / ts.x;
            ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, it.label);
        }
        const ImVec2 pos(it.px - ts.x * 0.5f, it.py - ts.y * 0.5f);
        dl->AddText(font, fs, ImVec2(pos.x + 1.0f, pos.y + 1.0f), touch_col(0, 0, 0, 0.75f * label_k), it.label);
        dl->AddText(font, fs, pos, touch_col(250, 252, 255, std::clamp(a + 0.45f, 0.9f, 1.0f) * label_k), it.label);
    };

    // Gyro pill in Toggle mode: full brightness when it flips, then fades back to a dim (still tappable) rest
    const bool  gyro_pill_fades = !app.pogo.active && app.wa_player.gyro_cfg.button_mode == WA_GYRO_BUTTON_TOGGLE;
    const float gyro_pill_k     = std::max(0.4f, toggle_toast_alpha(app.gyro_toggle_toast_timer));

    for (int i = 0; i < list.count; ++i) {
        const tc_draw_item_t& it = list.items[i];
        float a       = std::clamp(it.alpha, 0.0f, 1.0f);
        float label_k = 1.0f;
        if (gyro_pill_fades && it.kind == TC_DRAW_BUTTON && it.action == TC_ACTION_GYRO_TOGGLE && !it.active) {
            a *= gyro_pill_k;
            label_k = gyro_pill_k;
        }
        const ImVec2 c(it.px, it.py);
        const float r = std::max(1.0f, it.prx);

        switch (it.kind) {
        case TC_DRAW_STICK_BASE:
            dl->AddCircleFilled(c, r, touch_col(14, 20, 28, (it.active ? 0.50f : 0.32f) * a), 48);
            dl->AddCircle(c, r, it.active ? touch_col(110, 205, 255, a) : touch_col(190, 215, 240, 0.75f * a), 48,
                          std::max(2.0f, r * 0.025f));
            break;
        case TC_DRAW_STICK_RING:
            dl->AddCircle(c, r, it.active ? touch_col(255, 196, 92, 0.95f * a) : touch_col(190, 215, 240, 0.30f * a),
                          48, std::max(1.5f, r * 0.015f));
            break;
        case TC_DRAW_STICK_KNOB:
            dl->AddCircleFilled(c, r, it.active ? touch_col(110, 215, 255, 0.90f * a) : touch_col(220, 234, 248, 0.60f * a), 32);
            dl->AddCircle(c, r, touch_col(255, 255, 255, 0.85f * a), 32, std::max(1.5f, r * 0.05f));
            break;
        case TC_DRAW_TOUCH:
            dl->AddCircle(c, r, touch_col(255, 255, 255, 0.55f * a), 32, 2.0f);
            dl->AddCircleFilled(c, r * 0.25f, touch_col(255, 255, 255, 0.35f * a), 16);
            break;
        case TC_DRAW_BUTTON: {
            const bool kick   = it.action == TC_ACTION_JUMP && app.gear.kick_ready(); // A wall to kick off: lit like an armed button
            const bool armed  = it.armed != 0 || kick;
            const bool accent = it.action == TC_ACTION_FIRE || it.action == TC_ACTION_ARM || it.action == TC_ACTION_MENU;
            const bool weapon_btn = it.action == TC_ACTION_WEAPON_NEXT || it.action == TC_ACTION_WEAPON_PREV;
            const bool hud_on_btn = it.action == TC_ACTION_HUD_TOGGLE && app.hud_expanded;
            const bool gyro_btn   = it.action == TC_ACTION_GYRO_TOGGLE;
            const bool gyro_on    = gyro_btn && app.touch.gyro_pill_active();
            const ImU32 fill = armed
                ? touch_col(255, 168, 42, 0.94f * a)
                : (it.active
                    ? (accent ? touch_col(245, 120, 56, 0.92f * a) : touch_col(95, 195, 255, 0.88f * a))
                    : (accent ? touch_col(196, 76, 44, 0.80f * a)
                              : (gyro_btn ? (gyro_on ? touch_col(32, 92, 68, 0.86f * a) : touch_col(42, 30, 24, 0.82f * a))
                                          : (weapon_btn ? touch_col(32, 44, 58, 0.82f * a)
                                                        : (hud_on_btn ? touch_col(28, 66, 84, 0.82f * a)
                                                                      : touch_col(20, 28, 40, 0.78f * a))))));
            const ImU32 border = armed
                ? touch_col(255, 246, 196, 1.0f)
                : (it.active ? touch_col(255, 255, 255, a)
                             : (accent ? touch_col(255, 170, 118, 0.92f * a)
                                       : (gyro_btn ? (gyro_on ? touch_col(110, 240, 175, 0.92f * a)
                                                              : touch_col(255, 175, 92, 0.86f * a))
                                                   : (weapon_btn ? touch_col(245, 200, 108, 0.90f * a)
                                                                 : (hud_on_btn ? touch_col(108, 220, 255, 0.90f * a)
                                                                               : touch_col(160, 195, 232, 0.80f * a))))));
            if (it.shape == TC_SHAPE_RRECT) {
                const ImVec2 p0(it.px - it.prx, it.py - it.pry);
                const ImVec2 p1(it.px + it.prx, it.py + it.pry);
                const float rounding = std::min(it.pcorner, std::min(it.prx, it.pry));
                dl->AddRectFilled(p0, p1, fill, rounding);
                dl->AddRect(p0, p1, border, rounding, 0, armed ? 2.8f : 2.0f);
                if (armed) {
                    const float pad = 4.5f;
                    dl->AddRect(ImVec2(p0.x - pad, p0.y - pad), ImVec2(p1.x + pad, p1.y + pad),
                                touch_col(255, 218, 86, 0.95f), rounding + pad * 0.5f, 0, 2.6f);
                }
            } else {
                dl->AddCircleFilled(c, r, fill, 40);
                dl->AddCircle(c, r, border, 40, std::max(armed ? 2.8f : 2.0f, r * 0.035f));
                if (armed) {
                    // Release-to-Fire armed indicator ring
                    const float ring_r = r + std::max(4.5f, r * 0.12f);
                    dl->AddCircle(c, ring_r, touch_col(255, 218, 86, 0.95f), 44, std::max(2.6f, r * 0.055f));
                    dl->AddCircle(c, ring_r + 3.0f, touch_col(255, 180, 56, 0.40f), 44, 2.0f);
                }
            }
            draw_label(it, a, label_k);
            break;
        }
        default:
            break;
        }
    }
}

// Interactive CODM/PUBGM-style Touch Layout Editor:
// - Soft dark scrim over the paused live 3D arena + subtle alignment grid
// - Tap/click any control to select, drag anywhere inside safe bounds
// - Compact floating Inspector Bar that auto-flips top <-> bottom to avoid blocking the selected control
// - Supports both touch (including two-finger pinch-to-resize) and desktop mouse
static void draw_touch_layout_editor(SandboxApp& app, int win_w, int win_h) {
    auto& ed = app.touch_editor;
    const float w = static_cast<float>(std::max(1, win_w));
    const float h = static_cast<float>(std::max(1, win_h));
    const float s = std::max(1.0f, app.ui_layout_scale);

    const float safe_l = app.touch.ctx().settings.safe_left * w;
    const float safe_r = app.touch.ctx().settings.safe_right * w;
    const float safe_t = app.touch.ctx().settings.safe_top * h;
    const float safe_b = app.touch.ctx().settings.safe_bottom * h;

    ImDrawList* dl   = ImGui::GetBackgroundDrawList();
    ImFont*     font = ImGui::GetFont();
    const float base_font = ImGui::GetFontSize();

    // 1. Soft translucent scrim over the live 3D arena + subtle alignment grid
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(w, h), IM_COL32(8, 12, 18, 102));
    const ImU32 grid_col   = IM_COL32(150, 195, 240, 28);
    const ImU32 center_col = IM_COL32(150, 195, 240, 48);
    dl->AddLine(ImVec2(w * 0.5f, 0.0f), ImVec2(w * 0.5f, h), center_col, 1.0f);
    dl->AddLine(ImVec2(0.0f, h * 0.5f), ImVec2(w, h * 0.5f), center_col, 1.0f);
    dl->AddLine(ImVec2(w / 3.0f, 0.0f), ImVec2(w / 3.0f, h), grid_col, 1.0f);
    dl->AddLine(ImVec2(w * 2.0f / 3.0f, 0.0f), ImVec2(w * 2.0f / 3.0f, h), grid_col, 1.0f);
    dl->AddLine(ImVec2(0.0f, h / 3.0f), ImVec2(w, h / 3.0f), grid_col, 1.0f);
    dl->AddLine(ImVec2(0.0f, h * 2.0f / 3.0f), ImVec2(w, h * 2.0f / 3.0f), grid_col, 1.0f);
    if (safe_l > 1.0f || safe_r > 1.0f || safe_t > 1.0f || safe_b > 1.0f) {
        dl->AddRect(ImVec2(safe_l, safe_t), ImVec2(w - safe_r, h - safe_b), IM_COL32(255, 205, 110, 56), 0.0f, 0, 1.2f);
    }

    // 2. Render all customizable touch controls with clear selection halo & handles
    tc_draw_list_t list{};
    app.touch.build_draw_list(&list);

    auto draw_edit_label = [&](const tc_draw_item_t& it, float a) {
        if (it.label[0] == '\0') return;
        float fs = std::min(base_font, std::max(10.0f, it.pry * 0.60f));
        ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, it.label);
        const float max_w = it.prx * 1.78f;
        if (ts.x > max_w && ts.x > 0.0f) {
            fs *= max_w / ts.x;
            ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, it.label);
        }
        const ImVec2 pos(it.px - ts.x * 0.5f, it.py - ts.y * 0.5f);
        dl->AddText(font, fs, ImVec2(pos.x + 1.0f, pos.y + 1.0f), touch_col(0, 0, 0, 0.80f), it.label);
        dl->AddText(font, fs, pos, touch_col(252, 254, 255, std::clamp(a + 0.45f, 0.85f, 1.0f)), it.label);
    };

    const TouchLayoutOverrides& ovs = app.touch.layout_overrides();
    for (int i = 0; i < list.count; ++i) {
        const tc_draw_item_t& it = list.items[i];
        const TouchControlSlot slot = app.touch.draw_item_slot(it);
        const bool is_sel  = (slot != TouchControlSlot::Count && slot == ed.selected);
        const bool is_auto = (slot != TouchControlSlot::Count && app.touch.slot_is_auto_hidden(slot));
        const bool is_cust = (slot != TouchControlSlot::Count && ovs.slots[static_cast<int>(slot)].customized);
        const float a      = std::clamp(it.alpha, 0.15f, 1.0f);
        const ImVec2 c(it.px, it.py);
        const float r = std::max(1.0f, it.prx);

        if (it.kind == TC_DRAW_STICK_BASE) {
            dl->AddCircleFilled(c, r, touch_col(18, 28, 42, 0.50f * a), 48);
            dl->AddCircle(c, r, is_sel ? IM_COL32(84, 228, 255, 255) : touch_col(190, 215, 240, 0.85f * a), 48,
                          is_sel ? 3.0f : 2.0f);
            if (is_sel) {
                dl->AddCircle(c, r + 6.0f, IM_COL32(84, 228, 255, 110), 48, 3.0f);
                const float tk = 6.0f;
                dl->AddCircleFilled(ImVec2(c.x - r, c.y), tk * 0.55f, IM_COL32(84, 228, 255, 255), 12);
                dl->AddCircleFilled(ImVec2(c.x + r, c.y), tk * 0.55f, IM_COL32(84, 228, 255, 255), 12);
                dl->AddCircleFilled(ImVec2(c.x, c.y - r), tk * 0.55f, IM_COL32(84, 228, 255, 255), 12);
                dl->AddCircleFilled(ImVec2(c.x, c.y + r), tk * 0.55f, IM_COL32(84, 228, 255, 255), 12);
            }
            // Subtle Move Stick label near upper base arc
            const char* slbl = (it.index == 0) ? "Move Stick" : "Right Stick";
            const float fs = std::max(10.0f, base_font * 0.82f);
            const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, slbl);
            dl->AddText(font, fs, ImVec2(c.x - ts.x * 0.5f, c.y - r * 0.62f - ts.y * 0.5f),
                        is_sel ? IM_COL32(160, 244, 255, 255) : IM_COL32(225, 238, 250, 220), slbl);
        } else if (it.kind == TC_DRAW_STICK_RING) {
            dl->AddCircle(c, r, touch_col(190, 215, 240, 0.25f * a), 48, 1.2f);
        } else if (it.kind == TC_DRAW_STICK_KNOB) {
            dl->AddCircleFilled(c, r, touch_col(195, 224, 248, 0.62f * a), 32);
            dl->AddCircle(c, r, touch_col(255, 255, 255, 0.80f * a), 32, 1.5f);
        } else if (it.kind == TC_DRAW_BUTTON) {
            const bool accent = it.action == TC_ACTION_FIRE || it.action == TC_ACTION_ARM || it.action == TC_ACTION_MENU;
            const ImU32 fill = is_auto
                ? touch_col(44, 42, 66, 0.78f * a)
                : (accent ? touch_col(196, 76, 44, 0.82f * a) : touch_col(24, 34, 48, 0.82f * a));
            const ImU32 border = is_sel
                ? IM_COL32(84, 228, 255, 255)
                : (is_auto ? touch_col(192, 165, 255, 0.90f * a)
                           : (accent ? touch_col(255, 175, 120, 0.92f * a) : touch_col(170, 205, 240, 0.85f * a)));
            if (it.shape == TC_SHAPE_RRECT) {
                const ImVec2 p0(it.px - it.prx, it.py - it.pry);
                const ImVec2 p1(it.px + it.prx, it.py + it.pry);
                const float rounding = std::min(it.pcorner, std::min(it.prx, it.pry));
                dl->AddRectFilled(p0, p1, fill, rounding);
                dl->AddRect(p0, p1, border, rounding, 0, is_sel ? 3.0f : 2.0f);
                if (is_sel) {
                    dl->AddRect(ImVec2(p0.x - 5.0f, p0.y - 5.0f), ImVec2(p1.x + 5.0f, p1.y + 5.0f),
                                IM_COL32(84, 228, 255, 120), rounding + 3.0f, 0, 2.5f);
                }
            } else {
                dl->AddCircleFilled(c, r, fill, 40);
                dl->AddCircle(c, r, border, 40, is_sel ? 3.0f : 2.0f);
                if (is_sel) {
                    dl->AddCircle(c, r + 5.5f, IM_COL32(84, 228, 255, 120), 40, 2.8f);
                    const float tk = 3.2f;
                    dl->AddCircleFilled(ImVec2(c.x - r, c.y), tk, IM_COL32(84, 228, 255, 255), 12);
                    dl->AddCircleFilled(ImVec2(c.x + r, c.y), tk, IM_COL32(84, 228, 255, 255), 12);
                    dl->AddCircleFilled(ImVec2(c.x, c.y - r), tk, IM_COL32(84, 228, 255, 255), 12);
                    dl->AddCircleFilled(ImVec2(c.x, c.y + r), tk, IM_COL32(84, 228, 255, 255), 12);
                }
            }
            if (is_cust && !is_sel) {
                dl->AddCircleFilled(ImVec2(it.px + it.prx * 0.72f, it.py - it.pry * 0.72f), 3.2f,
                                    IM_COL32(110, 240, 175, 225), 12);
            }
            draw_edit_label(it, a);
        }

        // Selected badge right above (or below) the selected control
        if (is_sel && (it.kind == TC_DRAW_BUTTON || it.kind == TC_DRAW_STICK_BASE)) {
            const auto& cov = ovs.slots[static_cast<int>(slot)];
            const float cur_sc = cov.customized ? cov.scale : 1.0f;
            const float cur_op = cov.customized ? cov.opacity : 1.0f;
            char badge[64];
            std::snprintf(badge, sizeof(badge), "%s  %.2fx  %.0f%%",
                          touch_control_slot_name(slot), cur_sc, cur_op * 100.0f);
            const float bfs = std::max(10.5f, base_font * 0.80f);
            const ImVec2 bts = font->CalcTextSizeA(bfs, FLT_MAX, 0.0f, badge);
            const float bpad_x = 7.0f;
            const float bpad_y = 3.0f;
            const float bw = bts.x + 2.0f * bpad_x;
            const float bh = bts.y + 2.0f * bpad_y;
            float bx = std::clamp(it.px - bw * 0.5f, safe_l + 6.0f, w - safe_r - bw - 6.0f);
            float by = it.py - it.pry - bh - 10.0f;
            if (by < safe_t + 6.0f) {
                by = it.py + it.pry + 10.0f;
            }
            dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), IM_COL32(12, 22, 34, 232), 5.0f);
            dl->AddRect(ImVec2(bx, by), ImVec2(bx + bw, by + bh), IM_COL32(84, 228, 255, 230), 5.0f, 0, 1.3f);
            dl->AddText(font, bfs, ImVec2(bx + bpad_x, by + bpad_y), IM_COL32(232, 248, 255, 255), badge);
        }
    }

    // 3. Auto-flip floating Inspector Bar (top-center <-> bottom-center) with hysteresis
    if (ed.selected != TouchControlSlot::Count) {
        float scx = 0.5f, scy = 0.5f;
        if (app.touch.slot_screen_center(ed.selected, scx, scy)) {
            if (!ed.inspector_bottom && scy < 0.36f) {
                ed.inspector_bottom = true;
            } else if (ed.inspector_bottom && scy > 0.64f) {
                ed.inspector_bottom = false;
            }
        }
    }

    const float bar_y     = ed.inspector_bottom ? (h - safe_b - 12.0f * s) : (safe_t + 12.0f * s);
    const float bar_piv_y = ed.inspector_bottom ? 1.0f : 0.0f;
    const float max_bar_w = std::max(280.0f, w - safe_l - safe_r - 20.0f);
    ImGui::SetNextWindowPos(ImVec2(w * 0.5f, bar_y), ImGuiCond_Always, ImVec2(0.5f, bar_piv_y));
    ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(340.0f * s, max_bar_w), 0.0f), ImVec2(max_bar_w, h * 0.45f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 8.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.06f, 0.09f, 0.14f, 0.94f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.32f, 0.78f, 0.96f, 0.75f));

    const ImGuiWindowFlags bar_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                       ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize |
                                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
    bool exit_save   = false;
    bool exit_cancel = false;
    if (ImGui::Begin("##TouchLayoutInspector", nullptr, bar_flags)) {
        const ImVec2 wp = ImGui::GetWindowPos();
        const ImVec2 ws = ImGui::GetWindowSize();
        ed.inspector_rect[0] = wp.x;
        ed.inspector_rect[1] = wp.y;
        ed.inspector_rect[2] = wp.x + ws.x;
        ed.inspector_rect[3] = wp.y + ws.y;

        // Row 1: Title + Global Actions
        if (ed.selected != TouchControlSlot::Count) {
            ImGui::TextColored(ImVec4(0.45f, 0.92f, 1.00f, 1.0f), "%s", touch_control_slot_name(ed.selected));
            if (app.touch.slot_is_auto_hidden(ed.selected)) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.76f, 0.66f, 1.00f, 1.0f), "(auto)");
            } else if (ed.selected == TouchControlSlot::Menu) {
                ImGui::SameLine();
                ImGui::TextDisabled("(kept on-screen)");
            }
        } else {
            ImGui::TextColored(ImVec4(0.88f, 0.94f, 1.00f, 1.0f), "Touch Layout Editor");
            ImGui::SameLine();
            ImGui::TextDisabled("Tap & drag any control");
        }

        ImGui::SameLine(0.0f, 14.0f);
        ImGui::BeginDisabled(!app.touch.layout_overrides().any_customized());
        if (ImGui::Button("Reset All")) {
            app.touch.reset_all_control_overrides();
        }
        ImGui::EndDisabled();

        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            exit_cancel = true;
        }
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.56f, 0.36f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.68f, 0.44f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.12f, 0.48f, 0.30f, 1.00f));
        if (ImGui::Button("Save & Exit")) {
            exit_save = true;
        }
        ImGui::PopStyleColor(3);

        // Row 2: Selected control inspector (Size - / slider / +, Opacity slider, Reset)
        if (ed.selected != TouchControlSlot::Count) {
            const int sidx = static_cast<int>(ed.selected);
            TouchControlOverride cur = app.touch.layout_overrides().slots[sidx];
            if (!cur.customized) {
                cur = TouchControlOverride{};
                cur.customized = false;
            }
            const bool is_menu  = (ed.selected == TouchControlSlot::Menu);
            const float min_sc  = is_menu ? kTouchMenuMinScale : TC_OVERRIDE_SCALE_MIN;
            const float max_sc  = is_menu ? kTouchMenuMaxScale : TC_OVERRIDE_SCALE_MAX;
            const float min_op  = is_menu ? kTouchMenuMinOpacity : TC_OVERRIDE_OPACITY_MIN;
            const float max_op  = TC_OVERRIDE_OPACITY_MAX;
            const float sl_w    = std::clamp(max_bar_w * 0.22f, 88.0f, 140.0f);

            ImGui::Separator();

            bool changed = false;
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Size");
            ImGui::SameLine(0.0f, 6.0f);
            if (ImGui::Button("-##tc_sz")) {
                cur.scale = std::clamp(cur.scale - 0.05f, min_sc, max_sc);
                changed   = true;
            }
            ImGui::SameLine(0.0f, 4.0f);
            ImGui::SetNextItemWidth(sl_w);
            if (ImGui::SliderFloat("##tc_sz_sl", &cur.scale, min_sc, max_sc, "%.2fx", ImGuiSliderFlags_AlwaysClamp)) {
                changed = true;
            }
            ImGui::SameLine(0.0f, 4.0f);
            if (ImGui::Button("+##tc_sz")) {
                cur.scale = std::clamp(cur.scale + 0.05f, min_sc, max_sc);
                changed   = true;
            }

            ImGui::SameLine(0.0f, 12.0f);
            ImGui::TextUnformatted("Opacity");
            ImGui::SameLine(0.0f, 6.0f);
            float op_pct = cur.opacity * 100.0f;
            ImGui::SetNextItemWidth(sl_w * 0.85f);
            if (ImGui::SliderFloat("##tc_op_sl", &op_pct, min_op * 100.0f, max_op * 100.0f, "%.0f%%",
                                   ImGuiSliderFlags_AlwaysClamp)) {
                cur.opacity = op_pct * 0.01f;
                changed     = true;
            }

            ImGui::SameLine(0.0f, 10.0f);
            ImGui::BeginDisabled(!cur.customized);
            if (ImGui::Button("Reset##tc_one")) {
                app.touch.reset_control_override(ed.selected);
                changed = false;
            }
            ImGui::EndDisabled();

            if (changed) {
                app.touch.set_control_override(ed.selected, cur);
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);

    if (exit_save) {
        app.exit_touch_layout_editor(true);
        return;
    }
    if (exit_cancel) {
        app.exit_touch_layout_editor(false);
        return;
    }

    // 4. Single-pointer selection & direct dragging (works with both mouse AND touch)
    const ImGuiIO& io = ImGui::GetIO();
    const bool pointer_in_bar =
        io.MousePos.x >= ed.inspector_rect[0] && io.MousePos.x <= ed.inspector_rect[2] &&
        io.MousePos.y >= ed.inspector_rect[1] && io.MousePos.y <= ed.inspector_rect[3];
    const bool ui_owns_mouse = pointer_in_bar || ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) ||
                               ImGui::IsAnyItemActive();

    if (!ed.pinching) {
        if (io.MouseClicked[0] && !ui_owns_mouse) {
            const float nx = std::clamp(io.MousePos.x / w, 0.0f, 1.0f);
            const float ny = std::clamp(io.MousePos.y / h, 0.0f, 1.0f);
            TouchControlSlot hit = TouchControlSlot::Count;
            if (app.touch.hit_test_slot(nx, ny, hit)) {
                ed.selected = hit;
                ed.dragging = true;
                float cx = nx, cy = ny;
                if (app.touch.slot_screen_center(hit, cx, cy)) {
                    ed.drag_off_nx = cx - nx;
                    ed.drag_off_ny = cy - ny;
                } else {
                    ed.drag_off_nx = 0.0f;
                    ed.drag_off_ny = 0.0f;
                }
            } else {
                ed.selected = TouchControlSlot::Count;
                ed.dragging = false;
            }
        }
        if (ed.dragging && io.MouseDown[0] && ed.selected != TouchControlSlot::Count) {
            const float tx = std::clamp(io.MousePos.x / w + ed.drag_off_nx, 0.0f, 1.0f);
            const float ty = std::clamp(io.MousePos.y / h + ed.drag_off_ny, 0.0f, 1.0f);
            float base_pos[2] = {tx, ty};
            tc_screen_to_override_pos(&app.touch.ctx(), tx, ty, base_pos);
            const int sidx = static_cast<int>(ed.selected);
            TouchControlOverride ov = app.touch.layout_overrides().slots[sidx];
            if (!ov.customized) {
                ov = TouchControlOverride{};
            }
            ov.customized = true;
            ov.has_pos    = true;
            ov.nx         = base_pos[0];
            ov.ny         = base_pos[1];
            app.touch.set_control_override(ed.selected, ov);
        }
        if (io.MouseReleased[0] || !io.MouseDown[0]) {
            ed.dragging = false;
        }
    }
}

static const char* gyro_space_hint(wa_gyro_space_t space) {
    switch (space) {
    case WA_GYRO_SPACE_PLAYER:
        return "Gravity-aligned: auto-blends turning (yaw) and steering (roll) for any hold angle.";
    case WA_GYRO_SPACE_LOCAL:
        return "Turn left/right (laser-pointer style); ignores roll and gravity.";
    case WA_GYRO_SPACE_LOCAL_ROLL:
        return "Tilt left/right (steering-wheel style); ignores yaw and gravity.";
    case WA_GYRO_SPACE_LOCAL_BOTH:
        return "Both turning (yaw) and tilting (roll) aim left/right; ignores gravity.";
    case WA_GYRO_SPACE_WORLD:
        return "Yaw is rotation about world up (gravity), pitch about the horizon, however the device is held.";
    default:
        return "";
    }
}

// Advanced per-source-axis inversion (applied before the Gyro Space mapping)
// Touch look acceleration + edge-turn (mods/touch-controls tc_look_cfg_t, via TouchInputAdapter)
static void draw_touch_look_accel(SandboxApp& app) {
    if (app.ui_scroll_to == "touch") ImGui::SetScrollHereY(0.0f);
    TouchLookAccel la = app.touch.look_accel();
    bool changed = ImGui::Checkbox("Touch Look Acceleration", &la.enabled);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Fast swipes turn further; slow, precise drags stay exactly 1:1.\n"
                          "Gain = 1 + Amount x (speed - Threshold)^Exponent, capped at Max.\n"
                          "Speed is in screen-heights per second, so it feels the same on any phone.");
    }
    if (la.enabled) {
        ImGui::Indent();
        changed |= ImGui::SliderFloat("Accel Threshold", &la.threshold, 0.0f, 6.0f, "%.2f screens/s");
        changed |= ImGui::SliderFloat("Accel Amount", &la.amount, 0.01f, 1.0f, "%.2f");
        changed |= ImGui::SliderFloat("Accel Exponent", &la.exponent, 0.5f, 3.0f, "%.2f");
        changed |= ImGui::SliderFloat("Accel Max", &la.max_mult, 1.0f, 5.0f, "%.2fx");
        changed |= ImGui::SliderFloat("Accel Vertical", &la.vertical, 0.0f, 1.0f, "%.2f");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Share of the extra gain applied to pitch (0 = vertical stays 1:1).");
        if (ImGui::Button("Reset Accel Defaults")) {
            const bool edge = la.edge_turn;
            const float rate = la.edge_rate_deg;
            la = TouchLookAccel{};
            la.edge_turn = edge;
            la.edge_rate_deg = rate;
            changed = true;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("now %.2fx @ %.1f screens/s", app.touch.last_look_gain(), app.touch.last_look_speed());
        ImGui::Unindent();
    }
    changed |= ImGui::Checkbox("Edge Turn", &la.edge_turn);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Hold the look finger at the left / right edge of the look zone\n"
                          "to keep turning (arms once the finger has left the edge zone).");
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!la.edge_turn);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.6f);
    changed |= ImGui::SliderFloat("Edge Rate", &la.edge_rate_deg, 30.0f, 540.0f, "%.0f deg/s");
    ImGui::EndDisabled();
    if (changed) app.touch.set_look_accel(la);
}

// Controller trackpad aim (mods/trackpad-aim): DualSense / DS4 touchpad, Steam Deck trackpads
static void draw_trackpad_settings(SandboxApp& app) {
    if (app.ui_scroll_to == "trackpad") {
        ImGui::SetNextItemOpen(true, ImGuiCond_Once);
        ImGui::SetScrollHereY(0.0f);
    }
    if (!ImGui::CollapsingHeader("Controller Trackpad Aim (mods/trackpad-aim)")) return;
    tpa_ctx_t& ctx = app.input.trackpad();
    tpa_cfg_t& tc  = ctx.cfg;
    bool on = tc.enabled != 0;
    if (ImGui::Checkbox("Trackpad Aim", &on)) {
        tc.enabled = on ? 1 : 0;
        tpa_reset(&ctx);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Swipe a controller touchpad to aim like a mouse (DualSense / DualShock 4 touchpad,\n"
                          "Steam Deck right pad). Pads Steam Input maps to the mouse use the Mouse settings.");
    }
    ImGui::SameLine();
    if (ctx.num_pads > 0) {
        ImGui::TextDisabled("%d touchpad%s", ctx.num_pads, ctx.num_pads == 1 ? "" : "s");
    } else {
        ImGui::TextDisabled("no touchpad reported");
    }
    if (!on) return;
    ImGui::Indent();
    ImGui::SliderFloat("Trackpad Sens X", &tc.sens_x, 20.0f, 600.0f, "%.0f deg/pad");
    ImGui::SliderFloat("Trackpad Sens Y", &tc.sens_y, 20.0f, 600.0f, "%.0f deg/pad");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Degrees turned per pad-height of swipe (slow swipes, before acceleration).");
    ImGui::Checkbox("Trackpad Acceleration", &app.trackpad_accel_on);
    if (app.trackpad_accel_on) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.5f);
        ImGui::SliderFloat("##tpaccel", &app.trackpad_accel_amount, 0.005f, 0.5f, "amount %.3f", ImGuiSliderFlags_Logarithmic);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Same curve as touch look: swipes slower than %.0f pad-heights/s stay 1:1,\n"
                              "faster flicks turn further (capped at %.1fx).", TPA_ACCEL_THRESHOLD, TPA_ACCEL_MAX);
        }
    }
    bool inertia = tc.inertia != 0;
    if (ImGui::Checkbox("Trackball Inertia", &inertia)) tc.inertia = inertia ? 1 : 0;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Flick and let go: the view keeps rolling and slows with friction.\nTouch the pad to stop it.");
    if (inertia) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.5f);
        ImGui::SliderFloat("##tpfriction", &tc.friction, 0.5f, 10.0f, "friction %.1f/s");
    }
    const char* area_names[] = {"Whole pad", "Right half"};
    int area = static_cast<int>(tc.single_pad_area);
    if (ImGui::Combo("Aim Area (DualSense / DS4)", &area, area_names, TPA_AREA_COUNT)) {
        tc.single_pad_area = static_cast<tpa_area_t>(area);
        tpa_reset(&ctx);
    }
    const char* pad_names[] = {"Right pad", "Left pad"};
    int pad = static_cast<int>(tc.multi_pad);
    if (ImGui::Combo("Aim Pad (Steam Deck)", &pad, pad_names, TPA_PAD_COUNT)) {
        tc.multi_pad = static_cast<tpa_pad_pick_t>(pad);
        tpa_reset(&ctx);
    }
    ImGui::TextDisabled("now %.2fx @ %.1f pads/s%s", ctx.out.gain, ctx.out.speed, ctx.out.rolling ? "  (rolling)" : "");
    ImGui::Unindent();
}

static void draw_gyro_axis_invert_toggles(wa_gyro_cfg_t& gc) {
    ImGui::TextUnformatted("Invert Source Axis:");
    ImGui::SameLine();
    bool inv_y = gc.invert_yaw != 0;
    if (ImGui::Checkbox("Yaw##gyro_inv", &inv_y)) gc.invert_yaw = inv_y ? 1 : 0;
    ImGui::SameLine();
    bool inv_r = gc.invert_roll != 0;
    if (ImGui::Checkbox("Roll##gyro_inv", &inv_r)) gc.invert_roll = inv_r ? 1 : 0;
}

// Main-panel output inversion
static void draw_gyro_invert_toggles(wa_gyro_cfg_t& gc) {
    bool inv_x = gc.invert_x != 0;
    if (ImGui::Checkbox("Invert X##gyro", &inv_x)) gc.invert_x = inv_x ? 1 : 0;
    ImGui::SameLine();
    bool inv_y = gc.invert_y != 0;
    if (ImGui::Checkbox("Invert Y##gyro", &inv_y)) gc.invert_y = inv_y ? 1 : 0;
}

static void draw_gyro_vertical_slider(wa_gyro_cfg_t& gc) {
    float pct = gc.vertical * 100.0f;
    if (ImGui::SliderFloat("Vertical %##gyro", &pct, 0.0f, 200.0f, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) {
        gc.vertical = pct / 100.0f;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Pitch sensitivity as a share of horizontal (default 75%%)");
}

static void draw_help_marker(const char* text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text);
}

static void draw_gyro_space_selector(wa_gyro_cfg_t& gc, const char* label, bool has_accel) {
    // Listed Local -> Player -> World (enum values stay stable for saved settings)
    static const wa_gyro_space_t kOrder[] = {
        WA_GYRO_SPACE_LOCAL, WA_GYRO_SPACE_LOCAL_ROLL, WA_GYRO_SPACE_LOCAL_BOTH,
        WA_GYRO_SPACE_PLAYER, WA_GYRO_SPACE_WORLD,
    };
    if (ImGui::BeginCombo(label, wa_gyro_space_name(gc.space))) {
        for (const auto gs : kOrder) {
            if (ImGui::Selectable(wa_gyro_space_name(gs), gc.space == gs)) gc.space = gs;
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", gyro_space_hint(gs));
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", gyro_space_hint(gc.space));
    draw_help_marker(gyro_space_hint(gc.space));
    if (!has_accel && (gc.space == WA_GYRO_SPACE_WORLD || gc.space == WA_GYRO_SPACE_PLAYER)) {
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.25f, 1.0f), "No accelerometer: using local yaw.");
    }
}

static void draw_gyro_button_selector(SandboxApp& app) {
    auto& gc = app.wa_player.gyro_cfg;
    auto& gs = app.wa_player.gyro_state;
    if (ImGui::BeginCombo("Gyro Button Mode", wa_gyro_button_mode_name(gc.button_mode))) {
        for (int i = 0; i < WA_GYRO_BUTTON_COUNT; ++i) {
            const auto bm = static_cast<wa_gyro_button_mode_t>(i);
            if (ImGui::Selectable(wa_gyro_button_mode_name(bm), gc.button_mode == bm)) {
                if (bm == WA_GYRO_BUTTON_TOGGLE && gc.button_mode != WA_GYRO_BUTTON_TOGGLE) {
                    wa_gyro_set_toggle(&gs, 1); // Start cleanly ON when entering Toggle mode
                }
                gc.button_mode = bm;
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Always On: button ignored.\n"
                          "Off While Held / On While Held: hold-to-pause or hold-to-enable.\n"
                          "Toggle: press the gyro button (or Touch Gyro pill) to toggle gyro ON/OFF.");
    }
    if (gc.button_mode != WA_GYRO_BUTTON_ALWAYS_ON) {
        if (gc.button_mode == WA_GYRO_BUTTON_TOGGLE) {
            const bool on = wa_gyro_toggle_active(&gs) != 0;
            ImGui::TextColored(on ? ImVec4(0.42f, 0.95f, 0.62f, 1.0f) : ImVec4(1.0f, 0.72f, 0.30f, 1.0f),
                               "Gyro Toggle State: %s", on ? "ON" : "OFF");
            ImGui::SameLine();
            if (ImGui::SmallButton("Toggle Now##gyro_btn")) {
                wa_gyro_set_toggle(&gs, on ? 0 : 1);
            }
        }
        if (ImGui::BeginCombo("Gyro Button", gyro_button_name(app.wa_gyro_button))) {
            for (int i = 0; i < static_cast<int>(GyroButton::Count); ++i) {
                if (ImGui::Selectable(gyro_button_name(i), app.wa_gyro_button == i)) app.wa_gyro_button = i;
            }
            ImGui::EndCombo();
        }
        if (!app.input.has_gamepad()) {
            if (app.touch_controls_enabled) {
                ImGui::TextDisabled("Touch Gyro pill (top-right) drives this mode when gyro aim is active.");
            } else {
                ImGui::TextDisabled("No gamepad: the Gyro Button reads as released.");
            }
        }
    }
}

// Flick Stick (JibbSmart / GyroWiki): right stick flicks to its direction and turns while held;
// gyro keeps fine aim and pitch. Sub-settings only appear while it is ticked.
static void draw_flick_settings(SandboxApp& app) {
    auto& fc = app.wa_player.flick_cfg;
    if (app.ui_scroll_to == "flick") ImGui::SetScrollHereY(0.0f);
    ImGui::SeparatorText("Flick Stick (Right Stick)");

    bool flick_on = fc.enabled != 0;
    if (ImGui::Checkbox("Flick Stick", &flick_on)) {
        fc.enabled = flick_on ? 1 : 0;
        wa_flick_state_init(&app.wa_player.flick_state);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Push the right stick to the edge: the camera turns to face that direction\n"
                          "(right = 90 deg, down = 180 deg). Rotate the held stick to keep turning.\n"
                          "Stick pitch is ignored - aim up/down and fine-tune with gyro. Default Off.");
    }
    if (!fc.enabled) return;

    const auto& fs = app.wa_player.flick_state;
    ImGui::SameLine();
    ImGui::TextDisabled("%s", app.wa_force_original_aim ? "(bypassed: Force Original Aim)"
                              : wa_flick_is_flicking(&fs) ? "Flicking"
                              : fs.engaged ? "Turning" : "Idle");

    ImGui::SliderFloat("Flick Threshold", &fc.threshold, 0.5f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Stick deflection that starts a flick (default 0.90).\n"
                          "Releases %.2f below it so edge jitter cannot re-flick.", WA_FLICK_RELEASE_MARGIN);
    }
    ImGui::SliderFloat("Flick Time", &fc.flick_time, 0.0f, 0.5f, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Time for a flick to land, ease-out (default 0.10 s; 0 = instant)");
    ImGui::SliderFloat("Turn Smoothing", &fc.turn_smooth, 0.0f, 0.5f, "%.2f rad", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Soft-tiered smoothing of small stick rotations (rad per 60 Hz frame):\n"
                          "fully smoothed below half, direct above. 0 = off (default 0.10)");
    }
    if (ImGui::BeginCombo("Flick Snap", wa_flick_snap_name(fc.snap))) {
        for (int i = 0; i < WA_FLICK_SNAP_COUNT; ++i) {
            const auto sn = static_cast<wa_flick_snap_t>(i);
            if (ImGui::Selectable(wa_flick_snap_name(sn), fc.snap == sn)) fc.snap = sn;
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Round the flick angle to 90 deg (4-Way) or 45 deg (8-Way); turning stays free");
    if (ImGui::Button("Reset Flick Tuning")) wa_reset_flick(&fc);
    if (app.wa_player.gyro_cfg.pause_with_stick) {
        ImGui::TextDisabled("Pause While Using Look Stick: gyro pauses only during the flick itself.");
    }
}

// Gyro Aim section shared by the Sandbox and Weighty Aim tabs: everyday controls on the main
// panel, rarely-touched tuning, live readouts and Reset under a collapsed Advanced node.
static void draw_gyro_settings(SandboxApp& app) {
    auto& gc = app.wa_player.gyro_cfg;
    auto& gs = app.wa_player.gyro_state;

    if (gyro_calibration_prompt_wanted(app)) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.35f, 1.0f));
        ImGui::TextWrapped("First time using gyro: calibrate it so the camera doesn't drift. "
                           "Set the device/controller down (or hold it very still) and press Calibrate Now.");
        ImGui::PopStyleColor();
        if (ImGui::Button("Calibrate Now##gyro_prompt")) {
            wa_gyro_start_calibration(&gs);
            app.gyro_calib_prompted = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Not Now##gyro_prompt")) app.gyro_calib_prompted = true;
        ImGui::Separator();
    }

    if (ImGui::BeginCombo("Gyro Mode", wa_gyro_mode_name(gc.mode))) {
        for (int i = 0; i < WA_GYRO_COUNT; ++i) {
            const auto gm = static_cast<wa_gyro_mode_t>(i);
            if (ImGui::Selectable(wa_gyro_mode_name(gm), gc.mode == gm)) gc.mode = gm;
        }
        ImGui::EndCombo();
    }
    // One short status line only when it explains why gyro does nothing (or confirms Calibrate Now)
    const wa_gyro_status_t status = wa_gyro_status(&gs);
    if (status == WA_GYRO_STATUS_NOT_FOUND) {
        ImGui::TextDisabled("No gyro found on this controller.");
    } else if (status == WA_GYRO_STATUS_CALIBRATING) {
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.35f, 1.0f), "Calibrating... keep the controller still");
    }
    if (gc.mode != WA_GYRO_OFF && !app.input.has_controller_gyro() && app.input.has_device_gyro()) {
        // Only the phone's own gyro is present: it needs its own opt-in (touch play is unchanged by default)
        ImGui::Checkbox("Phone Gyro Aim##gyro_section", &app.phone_gyro_enabled);
        if (!app.phone_gyro_enabled) {
            ImGui::SameLine();
            ImGui::TextDisabled("(off: phone gyro not used)");
        }
    }

    ImGui::SliderFloat("Gyro Sensitivity", &gc.sensitivity, 0.0f, 10.0f, "%.2f");
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Natural units: 1.0 = turning 1 real degree turns the camera 1 degree.\n"
                          "Ctrl+click to type values up to 20.");
    }
    gc.sensitivity = std::clamp(gc.sensitivity, 0.0f, 20.0f);
    draw_gyro_vertical_slider(gc);

    if (ImGui::BeginCombo("Gyro Acceleration", wa_gyro_accel_preset_name(gc.accel_preset))) {
        for (int i = 0; i < WA_GYRO_ACCEL_COUNT; ++i) {
            const auto ap = static_cast<wa_gyro_accel_preset_t>(i);
            if (ImGui::Selectable(wa_gyro_accel_preset_name(ap), gc.accel_preset == ap)) wa_gyro_set_accel_preset(&gc, ap);
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Faster turns get more sensitivity. Low/Standard/High reach 1.5x/2x/3x at 75 deg/s.\n"
                          "Custom values live under Advanced.");
    }

    draw_gyro_space_selector(gc, "Gyro Space", app.input.has_accel());
    draw_gyro_button_selector(app);
    draw_gyro_invert_toggles(gc);

    if (ImGui::Button("Calibrate Now (Hold Still ~1s)")) {
        wa_gyro_start_calibration(&gs);
        app.gyro_calib_prompted = true;
    }

    if (app.ui_gyro_advanced_open) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    if (ImGui::TreeNodeEx("Advanced##gyro_adv", 0)) { // collapsed by default
        bool auto_cal = gc.auto_calibrate != 0;
        if (ImGui::Checkbox("Auto-Calibrate When Still", &auto_cal)) gc.auto_calibrate = auto_cal ? 1 : 0;
        bool pause_stick = gc.pause_with_stick != 0;
        if (ImGui::Checkbox("Pause While Using Look Stick", &pause_stick)) gc.pause_with_stick = pause_stick ? 1 : 0;
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Ignore gyro while the right stick is deflected.\n"
                              "With Flick Stick on, gyro pauses only while a flick is playing.");
        }

        ImGui::SliderFloat("Smoothing Threshold", &gc.smoothing, 0.0f, 30.0f, "%.1f deg/s", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Soft-tiered smoothing: fully smoothed below half this speed, blended up to it,\n"
                              "untouched above. 0 = off (default 3)");
        }
        ImGui::SliderFloat("Tightening", &gc.tightening, 0.0f, 30.0f, "%.1f deg/s", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Below this speed, input is scaled down to steady small movements (default 2.5)");

        // Raw JibbSmart acceleration values; editing any switches the preset to Custom
        ImGui::SeparatorText("Acceleration (raw)");
        float slow = gc.sensitivity, fast = gc.sensitivity_fast, start = gc.accel_start, full = gc.accel_threshold;
        if (gc.accel_preset != WA_GYRO_ACCEL_NONE && gc.accel_preset != WA_GYRO_ACCEL_CUSTOM) {
            wa_gyro_accel_curve(&gc, &slow, &fast, &start, &full);
        }
        bool changed = false;
        changed |= ImGui::SliderFloat("Slow Sensitivity", &slow, 0.0f, 10.0f, "%.2f");
        changed |= ImGui::SliderFloat("Fast Sensitivity", &fast, 0.0f, 20.0f, "%.2f");
        changed |= ImGui::SliderFloat("Accel Start At", &start, 0.0f, 495.0f, "%.0f deg/s", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::SliderFloat("Accel Full At", &full, WA_GYRO_ACCEL_MIN_SPAN, 500.0f, "%.0f deg/s", ImGuiSliderFlags_AlwaysClamp);
        if (changed) {
            wa_gyro_set_accel_preset(&gc, WA_GYRO_ACCEL_CUSTOM);
            gc.sensitivity      = std::clamp(slow, 0.0f, 20.0f);
            gc.sensitivity_fast = fast;
            gc.accel_start      = start;
            gc.accel_threshold  = full;
            wa_gyro_sanitize_accel(&gc); // keeps Start At < Full At
        }
        ImGui::TextDisabled(gc.accel_preset == WA_GYRO_ACCEL_CUSTOM ? "Preset: Custom"
                                                                    : "Editing these switches the preset to Custom");

        ImGui::SeparatorText("Space & Axes");
        ImGui::SliderFloat("Player Relax Factor", &gc.player_relax, 1.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Player space only: how much leaning counts as turning.\n1.41 ~= 45 deg buffer (default), 1.0 = strict world yaw");
        }
        draw_gyro_axis_invert_toggles(gc);

        if (app.ui_gyro_advanced_open) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
        if (ImGui::TreeNodeEx("Diagnostics##gyro_diag", 0)) { // collapsed by default
            ImGui::TextWrapped("Status: %s", wa_gyro_status_text(&gs));
            const auto& sen = app.input.last_sensor();
            ImGui::Text("Gyro (deg/s):  P=%+6.1f  Y=%+6.1f  R=%+6.1f",
                        sen.gyro_deg_s[0], sen.gyro_deg_s[1], sen.gyro_deg_s[2]);
            ImGui::Text("Accel (m/s^2): X=%+5.2f  Y=%+5.2f  Z=%+5.2f",
                        sen.accel[0], sen.accel[1], sen.accel[2]);
            ImGui::Text("Sensors (%s): Gyro=%s | Accel=%s",
                        app.input.sensor_source_name(),
                        app.input.has_gyro() ? "ON" : "N/A",
                        app.input.has_accel() ? "ON" : "N/A");
            ImGui::TreePop();
        }

        ImGui::Spacing();
        if (ImGui::Button("Reset Gyro Tuning")) {
            reset_sandbox_gyro_tuning(gc);
            app.wa_gyro_button = 0;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Restore every gyro tuning default (keeps Gyro Mode)");
        ImGui::TreePop();
    }

    draw_flick_settings(app);
}

static void draw_dummy_zone_table(const DummyStats& ds) {
    if (ImGui::BeginTable("dummy_zones", 3, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableSetupColumn("Zone");
        ImGui::TableSetupColumn("Hits");
        ImGui::TableSetupColumn("Share");
        ImGui::TableHeadersRow();
        const int total = ds.total_hits();
        for (int z = 0; z < static_cast<int>(DummyZone::Count); ++z) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(dummy_zone_name(static_cast<DummyZone>(z)));
            ImGui::TableNextColumn();
            ImGui::Text("%d", ds.zone_hits[z]);
            ImGui::TableNextColumn();
            ImGui::Text("%.0f%%", total > 0 ? 100.0f * static_cast<float>(ds.zone_hits[z]) / static_cast<float>(total) : 0.0f);
        }
        ImGui::EndTable();
    }
}

static void draw_weapon_section(SandboxApp& app) {
    ImGui::SeparatorText("Weapon");
    if (ImGui::BeginCombo("Weapon (1-9, 0, -, D-pad)", weapon_name(app.current_weapon), ImGuiComboFlags_HeightLargest)) {
        for (int group = 0; group < kWeaponGroups; ++group) {
            ImGui::SeparatorText(weapon_group_name(group));
            for (int i = 0; i < kWeaponCount; ++i) {
                const WeaponId id = static_cast<WeaponId>(i);
                if (weapon_group(id) == group && ImGui::Selectable(weapon_name(id), id == app.current_weapon)) app.select_weapon(id);
            }
        }
        ImGui::EndCombo();
    }
    WeaponStats& w = app.weapons[static_cast<int>(app.current_weapon)];
    if (w.gun >= 0) {
        const pg_gun* g = weapon_gun(w);
        ImGui::PushTextWrapPos(0.0f);
        if (g->no_magazine) ImGui::TextDisabled("%.0f damage close up, no magazine, no reload. All its values are in the Titanfall 2 tab.", g->damage_near);
        else ImGui::TextDisabled("%.0f damage close up%s, %d rounds, %.2f s reload. All its values are in the Titanfall 2 tab.", g->damage_near, g->bolts > 1 ? " per bolt" : "",
                                 g->clip_size, g->refill_per_sec > 0.0f ? g->reload_empty_sec : g->reload_sec);
        ImGui::PopTextWrapPos();
        draw_titanfall_link(app, "Tune This Gun", TitanfallPage::Guns);
    } else {
        const float hp = app.dummies.cfg.max_hp;
        if (w.pellet_count > 1) {
            ImGui::TextDisabled("%d pellets x %.2f dmg (%.0f%% at >=%.0fm) | close STK: head %d | body %d",
                                w.pellet_count, w.damage, w.falloff_min_mult * 100.0f, w.falloff_end_m,
                                shots_to_kill(hp, w.damage, app.dummies.cfg.head_mult, w.pellet_count),
                                shots_to_kill(hp, w.damage, app.dummies.cfg.upper_mult, w.pellet_count));
            ImGui::SliderFloat("Damage (per pellet)", &w.damage, 1.0f, 50.0f, "%.2f");
        } else {
            ImGui::TextDisabled("Shots to kill (%.0f HP): head %d | body %d | limbs %d", hp,
                                shots_to_kill(hp, w.damage, app.dummies.cfg.head_mult),
                                shots_to_kill(hp, w.damage, app.dummies.cfg.upper_mult),
                                shots_to_kill(hp, w.damage, app.dummies.cfg.limb_mult));
            ImGui::SliderFloat("Damage (body)", &w.damage, 1.0f, 150.0f, "%.0f");
        }
        const char* fire_modes[] = {"Continuous (Full-Auto)", "Semi-Auto"};
        int fm_idx = w.auto_fire ? 0 : 1;
        if (ImGui::Combo("Fire Mode", &fm_idx, fire_modes, 2)) w.auto_fire = (fm_idx == 0);
        char rpm_fmt[48];
        std::snprintf(rpm_fmt, sizeof(rpm_fmt), "%%.0f RPM (%.1f/s)", std::clamp(w.rpm, 60.0f, 1500.0f) / 60.0f);
        ImGui::SliderFloat(w.auto_fire ? "Fire Rate (RPM)" : "Fire Rate Cap (RPM)", &w.rpm, 60.0f, 1500.0f, rpm_fmt);
        if (w.follow_fa_ads) {
            ImGui::TextDisabled("ADS zoom %.2fx / %.2f s follow the Free-Aim tab (ADS section)",
                                app.weapon_ads_zoom(), app.weapon_ads_time());
        } else {
            ImGui::SliderFloat("ADS Magnification", &w.ads_zoom, 1.0f, 8.0f, "%.2fx");
            ImGui::SliderFloat("ADS Time", &w.ads_time, 0.05f, 0.8f, "%.2f s");
        }
    }
    ImGui::TextDisabled("Zoom sens: auto focal-length (0%% MD, %.2fx now / %.2fx at full %.2fx zoom)",
                        app.zoom_sens_scale(), 1.0f / std::max(1.0f, app.weapon_ads_zoom()), app.weapon_ads_zoom());
    ImGui::BeginDisabled(w.gun >= 0); // those guns always have their own
    ImGui::Checkbox("Hip-Fire Spread", &app.hip_fire_spread);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("OFF by default: single-shot weapons (Sniper, Battle Rifle, Auto Rifle) have 0.0 deg\n"
                          "hip-fire spread so shots land dead-center on the reticle even when not fully ADS.\n"
                          "Pump Shotgun always keeps its multi-pellet cone.");
    }
    bool unlimited = app.unlimited_ammo;
    if (ImGui::Checkbox("Unlimited Ammo", &unlimited)) app.set_unlimited_ammo(unlimited);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("OFF by default. No gun, launcher or grenade runs out, reloads or overheats.\n"
                          "Drills, the trainer and the duel keep their limits, so best scores stay fair.");
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Weapon Recoil", &app.weapon_recoil_enabled)) {
        if (!app.weapon_recoil_enabled) {
            app.recoil_debt_deg = 0.0f;
            app.recoil_kick     = 0.0f;
            app.recoil_vel      = 0.0f;
            app.recoil_roll_deg = 0.0f;
        }
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("ON by default: firing kicks the camera and weapon viewmodel back.\n"
                          "Turn OFF to suppress firing recoil kickback for all guns.");
    }
    if (w.gun < 0 && (w.hip_spread_deg > 0.0f || w.recoil_pitch_deg > 0.0f)) {
        const float eff_hip = (w.pellet_count > 1 || app.hip_fire_spread) ? w.hip_spread_deg : 0.0f;
        const EffectiveWeaponRecoil eff_rec = effective_weapon_recoil(w, app.weapon_recoil_enabled, 0.0f);
        ImGui::TextDisabled("Hip spread %.1f deg -> %.1f ADS | recoil %.1f deg up, +/-%.2f side%s",
                            eff_hip, w.ads_spread_deg, eff_rec.pitch_deg, eff_rec.yaw_deg,
                            app.weapon_recoil_enabled ? "" : " (off)");
    }

    if (ImGui::TreeNodeEx("ADS Weapon Position", ImGuiTreeNodeFlags_DefaultOpen)) {
        float off_x_cm = app.ads_vm_offset[0] * 100.0f;
        float off_y_cm = app.ads_vm_offset[1] * 100.0f;
        float off_z_cm = app.ads_vm_offset[2] * 100.0f;
        if (ImGui::SliderFloat("ADS Right / Left", &off_x_cm,
                               kAdsVmOffsetMinX * 100.0f, kAdsVmOffsetMaxX * 100.0f, "%+.1f cm",
                               ImGuiSliderFlags_AlwaysClamp)) {
            app.ads_vm_offset[0] = off_x_cm * 0.01f;
        }
        if (ImGui::SliderFloat("ADS Up / Down", &off_y_cm,
                               kAdsVmOffsetMinY * 100.0f, kAdsVmOffsetMaxY * 100.0f, "%+.1f cm",
                               ImGuiSliderFlags_AlwaysClamp)) {
            app.ads_vm_offset[1] = off_y_cm * 0.01f;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Vertical offset from the iron-sight line while aiming down sights.\n"
                              "Default %.1f cm keeps the weapon low for a clear sight picture; 0.0 cm puts iron sights on the crosshair.",
                              kDefaultAdsVmOffsetY * 100.0f);
        }
        if (ImGui::SliderFloat("ADS Forward / Back", &off_z_cm,
                               kAdsVmOffsetMinZ * 100.0f, kAdsVmOffsetMaxZ * 100.0f, "%+.1f cm",
                               ImGuiSliderFlags_AlwaysClamp)) {
            app.ads_vm_offset[2] = off_z_cm * 0.01f;
        }
        if (ImGui::SmallButton("Reset ADS Position")) {
            app.ads_vm_offset[0] = kDefaultAdsVmOffsetX;
            app.ads_vm_offset[1] = kDefaultAdsVmOffsetY;
            app.ads_vm_offset[2] = kDefaultAdsVmOffsetZ;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Iron Sights (0 cm)")) {
            app.ads_vm_offset[0] = 0.0f;
            app.ads_vm_offset[1] = 0.0f;
            app.ads_vm_offset[2] = 0.0f;
        }
        ImGui::TreePop();
    }

    if (w.gun < 0) {
        if (ImGui::SmallButton("Reset Weapon Stats")) {
            w = weapon_defaults(app.current_weapon);
            app.select_weapon(app.current_weapon);
        }
        ImGui::SameLine();
    }
    if (ImGui::SmallButton("Mouse settings")) app.ui_scroll_mouse_once = true;
}

static void draw_mouse_section(SandboxApp& app) {
    if (app.ui_scroll_to == "mouse" || app.ui_scroll_mouse_once) {
        ImGui::SetNextItemOpen(true);
        ImGui::SetScrollHereY(0.0f);
        app.ui_scroll_mouse_once = false;
    }
    if (!ImGui::CollapsingHeader("Mouse", ImGuiTreeNodeFlags_DefaultOpen)) return;
    float& sens = app.mouse_sens_deg_per_px;
    ImGui::SliderFloat("Sensitivity (deg/count)", &sens, kMouseSensMin, 0.40f, "%.4f", ImGuiSliderFlags_Logarithmic);
    sens = std::clamp(sens, kMouseSensMin, kMouseSensMax);
    ImGui::InputFloat("Mouse DPI", &app.mouse_dpi, 50.0f, 400.0f, "%.0f");
    app.mouse_dpi = std::clamp(app.mouse_dpi, 50.0f, 32000.0f);
    ImGui::Text("= %.1f cm / 360  (%.1f in)", mouse_cm_per_360(sens, app.mouse_dpi),
                mouse_cm_per_360(sens, app.mouse_dpi) / 2.54f);
    float cs2 = mouse_game_sens(sens, kCs2YawDegPerCount);
    if (ImGui::InputFloat("CS2 / Source sens", &cs2, 0.05f, 0.25f, "%.3f")) {
        sens = std::clamp(mouse_deg_from_game_sens(cs2, kCs2YawDegPerCount), kMouseSensMin, kMouseSensMax);
    }
    float val = mouse_game_sens(sens, kValorantYawDegPerCount);
    if (ImGui::InputFloat("Valorant sens", &val, 0.01f, 0.1f, "%.3f")) {
        sens = std::clamp(mouse_deg_from_game_sens(val, kValorantYawDegPerCount), kMouseSensMin, kMouseSensMax);
    }
    ImGui::TextDisabled("Zoom sensitivity: automatic focal-length matching (tan ratio, no slider needed)");
    ImGui::Checkbox("Invert Y (mouse)", &app.mouse_invert_y);
}

// Toggle or Hold, for one crouch button
static void crouch_choice(const char* id, bool& toggle, bool own_line) {
    ImGui::PushID(id);
    const ImGuiStyle& style = ImGui::GetStyle();
    ImGui::SetNextItemWidth(ImGui::CalcTextSize("Toggle").x + 2.0f * style.FramePadding.x + ImGui::GetFrameHeight() + 4.0f);
    int pick = toggle ? 0 : 1;
    if (ImGui::Combo(own_line ? "to crouch, with this button" : "##choice", &pick, "Toggle\0Hold\0")) toggle = pick == 0;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle: press to crouch or slide, press again or jump to stand up.\nHold: crouched while the button is down.");
    ImGui::PopID();
}

// Shown in Sandbox > Controller and in Apex & Grapple > Bindings
static void draw_pad_bindings(ControlBindings& b) {
    static const struct { int btn; const char* name; } kPadBtns[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH,          "South (A / Cross)"},
        {SDL_GAMEPAD_BUTTON_EAST,           "East (B / Circle)"},
        {SDL_GAMEPAD_BUTTON_WEST,           "West (X / Square)"},
        {SDL_GAMEPAD_BUTTON_NORTH,          "North (Y / Triangle)"},
        {SDL_GAMEPAD_BUTTON_LEFT_STICK,     "Left Stick (L3)"},
        {SDL_GAMEPAD_BUTTON_RIGHT_STICK,    "Right Stick (R3)"},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,  "Left Shoulder (LB / L1)"},
        {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "Right Shoulder (RB / R1)"},
        {SDL_GAMEPAD_BUTTON_DPAD_UP,        "D-Pad Up"},
        {SDL_GAMEPAD_BUTTON_DPAD_DOWN,      "D-Pad Down"},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT,      "D-Pad Left"},
        {SDL_GAMEPAD_BUTTON_DPAD_RIGHT,     "D-Pad Right"},
    };
    auto pad_combo = [&](const char* lbl, int& field) {
        const char* preview = "Custom";
        for (const auto& pb : kPadBtns) {
            if (pb.btn == field) { preview = pb.name; break; }
        }
        if (ImGui::BeginCombo(lbl, preview)) {
            for (const auto& pb : kPadBtns) {
                if (ImGui::Selectable(pb.name, pb.btn == field)) field = pb.btn;
            }
            ImGui::EndCombo();
        }
    };
    pad_combo("Pad Jump",        b.pad_jump);
    pad_combo("Pad Crouch",      b.pad_crouch);
    crouch_choice("pad_crouch", b.pad_crouch_toggle, true);
    pad_combo("Pad Crouch (2nd button)", b.pad_crouch_alt); // R3 by default
    crouch_choice("pad_crouch_alt", b.pad_crouch_alt_toggle, true);
    pad_combo("Pad Sprint",      b.pad_sprint);
    pad_combo("Pad Grapple",     b.pad_grapple);
    pad_combo("Pad Ledge Boost", b.pad_ledge_boost);
    pad_combo("Pad Quick Reset", b.pad_quick_reset);
    pad_combo("Pad Slow-Mo",     b.pad_slowmo);
}

static void draw_controller_section(SandboxApp& app) {
    if (!ImGui::CollapsingHeader("Controller & Button Mapping", ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::Text("Active: %s", app.input.has_gamepad() ? app.input.gamepad_name().c_str() : "none");
    ImGui::Checkbox("Swap sticks (left stick looks, right stick moves)", &app.input.swap_sticks);
    ImGui::TextDisabled("Use if the browser / Steam Input reports the sticks the wrong way round.");
    ImGui::PushTextWrapPos(0.0f);
    if (app.steam_desktop_suspected) {
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f),
                           "Steam Input looks set to Desktop. Switch this browser to a Gamepad layout in Steam.");
    } else {
        ImGui::TextDisabled("Steam Controller / Deck stick turning the camera? Steam Input is on the Desktop "
                            "layout: switch this browser to a Gamepad layout in Steam.");
    }
    ImGui::TextDisabled("Crouch / slide is on two buttons unless changed here: hold B / Circle, or press R3 to crouch and again (or jump) to stand up. Maneuver Gear always uses R3 for it, and B / Circle for gas.");
    ImGui::PopTextWrapPos();
    draw_pad_bindings(app.input.bindings);
    if (ImGui::Button("Reset Controller Buttons")) {
        const ControlBindings def{};
        ControlBindings& b = app.input.bindings;
        b.pad_jump        = def.pad_jump;
        b.pad_crouch      = def.pad_crouch;
        b.pad_crouch_alt  = def.pad_crouch_alt;
        b.pad_crouch_toggle     = def.pad_crouch_toggle;
        b.pad_crouch_alt_toggle = def.pad_crouch_alt_toggle;
        b.pad_sprint      = def.pad_sprint;
        b.pad_grapple     = def.pad_grapple;
        b.pad_ledge_boost = def.pad_ledge_boost;
        b.pad_quick_reset = def.pad_quick_reset;
        b.pad_slowmo      = def.pad_slowmo;
    }
    if (ImGui::TreeNode("Controller diagnostics")) {
        ImGui::TextDisabled("What the browser / OS sends for each pad. Move a stick or press a button to see it.");
        const std::string report = app.input.controller_report();
        if (ImGui::Button("Copy report")) {
            SDL_SetClipboardText(report.c_str());
            SDL_Log("[input] Controller report:\n%s", report.c_str());
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(also printed to the browser console)");
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(report.c_str());
        ImGui::PopTextWrapPos();
        ImGui::TreePop();
    }
}

static void draw_range_dummy_section(SandboxApp& app) {
    if (app.ui_scroll_to == "range") {
        ImGui::SetNextItemOpen(true);
        ImGui::SetScrollHereY(0.0f);
    }
    if (!ImGui::CollapsingHeader("Aiming Range: Strafe Dummies", ImGuiTreeNodeFlags_DefaultOpen)) return;
    DummySquad& sq = app.dummies;
    StrafeDummyConfig& c = sq.cfg;
    bool layout_dirty = false;
    bool cfg_dirty = false;
    cfg_dirty |= ImGui::Checkbox("Dummies Enabled", &c.enabled);
    ImGui::SameLine();
    layout_dirty |= ImGui::Checkbox("Clear Lane", &app.range_clear_lane);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Hide the moving box targets in front of / level with the farthest dummy row.\n"
                          "The dummy rows themselves have no static targets: each dummy gets a full-width lane\n"
                          "and the old static plates are now clay discs flying high above the rows.");
    }
    ImGui::TextUnformatted("Rows:");
    for (int r = 0; r < kDummyRows; ++r) {
        ImGui::SameLine();
        bool on = (sq.row_mask & (1 << r)) != 0;
        char lbl[16];
        std::snprintf(lbl, sizeof(lbl), "%d m", kDummyDistancePresets[r]);
        if (ImGui::Checkbox(lbl, &on)) {
            sq.row_mask = on ? (sq.row_mask | (1 << r)) : (sq.row_mask & ~(1 << r));
            layout_dirty = true;
        }
    }
    layout_dirty |= ImGui::SliderInt("Dummies per Row", &sq.per_row, 1, kDummyMaxPerRow);

    const char* patterns[] = {
        dummy_pattern_name(DummyPattern::Static),
        dummy_pattern_name(DummyPattern::StrafeADAD),
        dummy_pattern_name(DummyPattern::RandomWalk),
    };
    int pat = static_cast<int>(c.pattern);
    if (ImGui::Combo("Movement Pattern", &pat, patterns, 3)) {
        c.pattern = static_cast<DummyPattern>(pat);
        cfg_dirty = true;
    }
    cfg_dirty |= ImGui::SliderFloat("Max Speed", &c.max_speed_mps, 0.5f, 9.0f, "%.2f m/s");
    cfg_dirty |= ImGui::SliderFloat("Accel / Decel", &c.accel_mps2, 5.0f, 80.0f, "%.0f m/s^2");
    cfg_dirty |= ImGui::SliderFloat("Reaction Jitter", &c.jitter, 0.0f, 1.0f, "%.2f");
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Spreads strafe timing and adds random counter-strafe stops & fake-outs.");
    }
    cfg_dirty |= ImGui::SliderFloat("Strafe Min", &c.strafe_min_s, 0.10f, 1.5f, "%.2f s");
    cfg_dirty |= ImGui::SliderFloat("Strafe Max", &c.strafe_max_s, c.strafe_min_s, 2.5f, "%.2f s");
    cfg_dirty |= ImGui::SliderFloat("Respawn Delay", &c.respawn_s, 0.0f, 5.0f, "%.1f s");
    cfg_dirty |= ImGui::Checkbox("Crouch Spam", &c.crouch);
    ImGui::SameLine();
    cfg_dirty |= ImGui::Checkbox("Jump Strafe", &c.jump);
    ImGui::SameLine();
    cfg_dirty |= ImGui::Checkbox("HP + Respawn", &c.hp_enabled);
    if (c.hp_enabled && ImGui::TreeNode("Damage Model")) {
        cfg_dirty |= ImGui::SliderFloat("Max HP", &c.max_hp, 10.0f, 300.0f, "%.0f");
        ImGui::TextDisabled("Damage per round is per weapon (Weapon section)");
        cfg_dirty |= ImGui::SliderFloat("Head x", &c.head_mult, 1.0f, 6.0f, "%.2f");
        cfg_dirty |= ImGui::SliderFloat("Upper Body x", &c.upper_mult, 0.25f, 3.0f, "%.2f");
        cfg_dirty |= ImGui::SliderFloat("Lower/Limbs x", &c.limb_mult, 0.25f, 3.0f, "%.2f");
        ImGui::TreePop();
    }
    int seed = static_cast<int>(c.seed);
    if (ImGui::InputInt("Dummy Seed", &seed)) {
        c.seed = static_cast<uint32_t>(std::max(0, seed));
        layout_dirty = true;
    }
    if (ImGui::Button("Reset Dummies")) layout_dirty = true;
    ImGui::SameLine();
    if (ImGui::Button("Go to Range")) app.teleport(TeleportId::AimingRange);
    ImGui::SameLine();
    if (ImGui::Button("Mouse settings##range")) app.ui_scroll_mouse_once = true;
    if (layout_dirty) app.reset_dummy();
    else if (cfg_dirty) {
        sq.sync_config();
        app.update_range_lane_visibility();
    }

    const DummyStats ds = sq.aggregate_stats();
    ImGui::Text("%d dummies | %d hits | HS %.0f%% | %d kills | TTK %.0f ms (best %.0f)",
                static_cast<int>(sq.dummies.size()), ds.total_hits(), ds.headshot_pct(), ds.kills,
                app.last_dummy_ttk_s * 1000.0f, ds.best_ttk_s * 1000.0f);
    draw_dummy_zone_table(ds);
    ImGui::TextDisabled("By weapon: Auto %d/%d | Battle %d/%d | Sniper %d/%d | Shotgun %d/%d",
                        ds.weapon_hits[0], ds.weapon_kills[0], ds.weapon_hits[1], ds.weapon_kills[1],
                        ds.weapon_hits[2], ds.weapon_kills[2], ds.weapon_hits[3], ds.weapon_kills[3]);
}

static void draw_range_disc_section(SandboxApp& app) {
    if (app.ui_scroll_to == "discs") {
        ImGui::SetNextItemOpen(true);
        ImGui::SetScrollHereY(0.0f);
    }
    if (!ImGui::CollapsingHeader("Aiming Range: Clay Discs", ImGuiTreeNodeFlags_DefaultOpen)) return;
    DiscConfig& c = app.discs.cfg;
    ImGui::Checkbox("Discs Enabled", &c.enabled);

    // Disc size first and prominent: hitbox, visuals and shatter all scale with it
    char size_fmt[64];
    std::snprintf(size_fmt, sizeof(size_fmt), "%%.2f m radius (%.0f cm across)", c.radius * 200.0f);
    ImGui::SliderFloat("Disc size", &c.radius, kDiscMinRadius, kDiscMaxRadius, size_fmt);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Disc radius: the hitbox, the disc you see and its shatter debris all scale with it.");
    static const DiscLaunchers kLauncherOrder[] = {
        DiscLaunchers::All, DiscLaunchers::Near, DiscLaunchers::Mid, DiscLaunchers::Far,
    };
    if (ImGui::BeginCombo("Launchers", disc_launchers_name(c.launchers))) {
        for (const auto dl : kLauncherOrder) {
            if (ImGui::Selectable(disc_launchers_name(dl), c.launchers == dl)) {
                c.launchers = dl;
                app.reset_discs();
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Close / Near (3): side walls between 10 m and 25 m rows + roaming centre launcher.\n"
                          "Mid (2): opposing side-wall launchers between the 25 m and 50 m rows.\n"
                          "Far (3): left / centre / right high on the backstop behind the 50 m row.\n"
                          "All (8): runs Close, Mid and Far sets together with alternating opposing wall pairs.");
    }
    ImGui::SliderFloat("Disc HP", &c.max_hp, kDiscMinHp, kDiscMaxHp, "%.0f HP");
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Each hit deals the weapon's body damage (same as on a dummy); the disc shatters when its HP runs out.\n"
                          "Default 75: sniper 1 shot, battle rifle 3, auto rifle 5. 1 = any hit breaks it.\n"
                          "Applies to the next disc launched.");
    }
    c.max_hp = std::clamp(c.max_hp, kDiscMinHp, kDiscMaxHp);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("Discs retire below %.2f m inside the range (standing dummies ~1.78 m) and fly freely past range walls to ground outside.",
                       DiscThrower::retire_z(c.radius));
    ImGui::PopStyleColor();
    ImGui::SliderFloat("Launch Speed", &c.launch_speed, kDiscMinLaunchSpeed, kDiscMaxLaunchSpeed, "%.1f m/s");
    ImGui::SliderFloat("Launch Angle", &c.launch_angle_deg, 15.0f, 80.0f, "%.0f deg");
    ImGui::SliderFloat("Gravity", &c.gravity, kDiscMinGravity, kDiscMaxGravity, "%.2f m/s^2");
    ImGui::SliderFloat("Launch Interval (each)", &c.launch_interval_s, 0.5f, 10.0f, "%.1f s");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Base interval per launcher. Opposing wall pairs alternate in staggered opposite phase (~half interval apart).");
    ImGui::SliderFloat("Interval Jitter", &c.interval_jitter_s, 0.0f, 5.0f, "+/- %.1f s");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Organic timing variation per throw (opposing wall pairs keep a smooth alternating rhythm while centre launchers vary freely).");
    ImGui::Checkbox("Continuous Launch (Overlap Discs)", &c.continuous_launch);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("OFF (default): each launcher waits until its current disc breaks or lands before throwing again.\n"
                          "ON: launchers keep firing on their cadence even while previous discs are still airborne (capped at %d active discs).",
                          kMaxActiveDiscs);
    }
    const int max_cap_slider = c.continuous_launch ? kMaxActiveDiscs : kDiscMaxInFlight;
    if (!c.continuous_launch && c.max_in_flight > kDiscMaxInFlight) {
        c.max_in_flight = kDiscMaxInFlight;
    }
    char cap_fmt[48];
    if (c.max_in_flight <= 0) std::snprintf(cap_fmt, sizeof(cap_fmt), "Auto (%d)", app.discs.effective_max_in_flight());
    else                      std::snprintf(cap_fmt, sizeof(cap_fmt), "%%d");
    ImGui::SliderInt("Max discs in flight", &c.max_in_flight, 0, max_cap_slider, cap_fmt);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Cap on discs airborne at once. Auto (0) = one per active launcher (or %d with Continuous Launch).\n"
                          "At the hard cap (%d), Continuous Launch recycles the oldest disc so launchers stay smooth.",
                          kMaxActiveDiscs, kMaxActiveDiscs);
    }
    ImGui::SliderFloat("Relaunch Delay", &c.relaunch_delay_s, 0.0f, 5.0f, "%.1f s");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("At the in-flight cap: pause after a disc breaks or falls out of play before the next throw.");
    ImGui::Text("In the air: %d / %d", static_cast<int>(app.discs.discs().size()), app.discs.effective_max_in_flight());
    if (ImGui::TreeNode("Randomness")) {
        ImGui::SliderFloat("Angle Spread", &c.angle_spread_deg, 0.0f, 20.0f, "+/- %.1f deg");
        ImGui::SliderFloat("Speed Spread", &c.speed_spread, 0.0f, 5.0f, "+/- %.1f m/s");
        ImGui::SliderFloat("Heading Spread", &c.heading_spread_deg, 0.0f, 25.0f, "+/- %.1f deg");
        ImGui::TreePop();
    }
    const Vec3 p0 = DiscThrower::launcher_pos(0);
    const Vec3 v0 = DiscThrower::launch_velocity(0, c.launch_speed, c.launch_angle_deg, 0.0f);
    ImGui::TextDisabled("Nominal arc: apex %.1f m, ~%.1f s in the air", DiscThrower::apex_z(p0, v0, c.gravity),
                        (v0.z + std::sqrt(std::max(0.0f, v0.z * v0.z + 2.0f * c.gravity * (p0.z - kDiscMinPlayZ)))) /
                            std::max(0.1f, c.gravity));
    if (ImGui::Button("Reset Discs")) app.reset_discs();
    ImGui::SameLine();
    if (ImGui::Button("Defaults##discs")) {
        const bool en = c.enabled;
        c = DiscConfig{};
        c.enabled = en;
        app.reset_discs();
    }
    const DiscStats& st = app.discs.stats;
    ImGui::Text("Thrown %d | Hits %d | Broken %d | Missed %d | Break %.0f%% | Streak %d (best %d)", st.launched, st.hits,
                st.breaks, st.misses, st.break_pct(), st.streak, st.best_streak);
    ImGui::TextDisabled("Hits = damaging shots on discs; Missed = discs that fell out of play unbroken");
    if (st.breaks > 0) ImGui::TextDisabled("Last break: %.1f m, %.2f s after launch", st.last_break_dist_m, st.last_break_air_s);
}

static void draw_drill_section(SandboxApp& app) {
    if (app.ui_scroll_to == "drills") {
        ImGui::SetNextItemOpen(true);
        ImGui::SetScrollHereY(0.0f);
    }
    if (!ImGui::CollapsingHeader("Aim Drills", ImGuiTreeNodeFlags_DefaultOpen)) return;
    DrillConfig& c = app.drill_cfg;
    const char* types[] = {
        drill_type_name(DrillType::StaticGrid),
        drill_type_name(DrillType::SmoothTrack),
        drill_type_name(DrillType::VerticalLadder),
    };
    const char* diffs[] = {
        drill_difficulty_name(DrillDifficulty::Easy),
        drill_difficulty_name(DrillDifficulty::Standard),
        drill_difficulty_name(DrillDifficulty::Hard),
    };
    int ti = static_cast<int>(c.type);
    if (ImGui::Combo("Drill", &ti, types, 3)) c.type = static_cast<DrillType>(ti);
    int di = static_cast<int>(c.difficulty);
    if (ImGui::Combo("Difficulty", &di, diffs, 3)) c.difficulty = static_cast<DrillDifficulty>(di);
    const DrillPreset p = drill_preset(c.type, c.difficulty);
    if (c.type == DrillType::SmoothTrack) {
        ImGui::TextDisabled("Target %.1f deg | path amplitude %.0f deg | peak %.0f deg/s", p.target_deg, p.spacing_deg, p.track_speed_deg_s);
    } else {
        ImGui::TextDisabled("Target %.1f deg | spacing %.0f deg (angular, FOV-independent)", p.target_deg, p.spacing_deg);
    }
    ImGui::SliderFloat("Duration", &c.duration_s, 5.0f, 120.0f, "%.0f s");
    if (c.type == DrillType::StaticGrid) ImGui::SliderInt("Targets Alive", &c.grid_alive, 1, 5);
    int seed = static_cast<int>(c.seed);
    if (ImGui::InputInt("Drill Seed", &seed)) c.seed = static_cast<uint32_t>(std::max(0, seed));

    const std::string drill_btn = drill_button_label(app);
    if (app.drill.active()) {
        if (ImGui::Button(drill_btn.c_str())) app.start_drill();
        ImGui::SameLine();
        if (ImGui::Button("Stop Drill")) app.stop_drill();
    } else {
        if (ImGui::Button(drill_btn.c_str())) app.start_drill();
    }
    const int best = app.drill_best[static_cast<int>(c.type)][static_cast<int>(c.difficulty)];
    if (best >= 0) ImGui::Text("Personal best: %d", best);
    else ImGui::TextDisabled("Personal best: none yet");
    if (!app.drill_status.empty()) ImGui::TextDisabled("%s", app.drill_status.c_str());
    ImGui::TextDisabled("Runs append to aim_drills.csv with an input-settings snapshot.");
}

// End-of-run summary (shown whenever a finished drill is pending; buttons need the panel unlocked)
static void draw_drill_summary_window(SandboxApp& app, int win_w, int win_h) {
    if (!app.drill_summary_open || app.drill.phase() != DrillPhase::Finished) return;
    const DrillSummary& s = app.drill.summary();
    if (!s.valid) return;
    const DrillMetrics& m = s.metrics;
    const float sc = std::max(1.0f, app.ui_layout_scale);
    const float ww = std::min(static_cast<float>(win_w) - 24.0f, 430.0f * sc);
    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(win_w) * 0.5f, static_cast<float>(win_h) * 0.42f),
                            ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ww, 0.0f), ImGuiCond_Appearing);
    ImGui::SetNextWindowBgAlpha(0.94f);
    bool open = true;
    if (!ImGui::Begin("Drill Summary", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                                                  ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    ImGui::TextColored(ImVec4(0.85f, 0.70f, 1.0f, 1.0f), "%s  -  %s", drill_type_name(s.type), drill_difficulty_name(s.difficulty));
    ImGui::TextDisabled("seed %u | %.0f s | target %.1f deg | spacing %.0f deg", s.seed, s.duration_s, s.preset.target_deg, s.preset.spacing_deg);
    ImGui::Separator();
    ImGui::Text("Score: %d", s.score);
    ImGui::SameLine();
    if (s.new_best) {
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.25f, 1.0f), s.previous_best >= 0 ? "  NEW PERSONAL BEST (was %d)" : "  FIRST RUN - PERSONAL BEST", s.previous_best);
    } else {
        ImGui::TextDisabled("  PB %d", s.previous_best);
    }
    if (ImGui::BeginTable("drill_summary", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
        auto row = [](const char* k, const char* fmt, auto... v) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(k);
            ImGui::TableNextColumn();
            ImGui::Text(fmt, v...);
        };
        row("Hits / Shots", "%d / %d", m.hits, m.shots);
        row("Accuracy", "%.1f %%", m.accuracy_pct());
        if (s.type == DrillType::SmoothTrack) {
            row("On-target", "%.1f %%", m.on_target_pct());
        } else {
            row("Kills", "%d", m.kills);
            row("Time-to-target (avg)", "%.0f ms", m.mean_ttt_ms());
            row("Time-to-kill (avg)", "%.0f ms", m.mean_ttk_ms());
            row("Overshoot  H / V", "%d / %d", m.overshoot_h, m.overshoot_v);
            row("Undershoot H / V", "%d / %d", m.undershoot_h, m.undershoot_v);
        }
        ImGui::EndTable();
    }
    if (!app.drill_status.empty()) ImGui::TextDisabled("%s", app.drill_status.c_str());
    const char* drill_key = action_key_label(app, app.input.bindings.bookmark_save);
    char restart_btn[64];
    std::snprintf(restart_btn, sizeof(restart_btn), "Restart (%s / Back)###drill_restart", drill_key);
    if (ImGui::Button(restart_btn)) app.start_drill();
    ImGui::SameLine();
    if (ImGui::Button("Close")) open = false;
    if (!app.ui_open) ImGui::TextDisabled("Open the menu (Tab / Start / MENU) to click; %s or Back restarts.", drill_key);
    ImGui::End();
    if (!open) {
        app.drill.dismiss();
        app.drill_summary_open = false;
    }
}

void draw_sandbox_ui(SandboxApp& app, int win_w, int win_h) {
    if (app.touch_editor.active) {
        draw_touch_layout_editor(app, win_w, win_h);
        return;
    }

    draw_always_visible_hud(app, win_w, win_h);
    draw_touch_overlay(app);
    draw_drill_summary_window(app, win_w, win_h);
    draw_trainer_overlays_and_windows(app, win_w, win_h);
    draw_weapon_list(app, win_w, win_h);

    if (!app.ui_open) {
        app.ask_reset_everything = false;
        return;
    }
    if (app.lesson.active) {
        draw_lesson_panel(app, win_w, win_h);
        return;
    }
    if (app.parkour.active && !app.parkour.tuning) {
        draw_parkour_menu(app, win_w, win_h);
        return;
    }

    const float s = std::max(1.0f, app.ui_layout_scale);
    const bool touch_ui = app.touch_ui_active();
    const bool compact_mobile = touch_ui || win_w < static_cast<int>(760.0f * s);
    float panel_w = 492.0f;
    if (compact_mobile) {
        const float top_y  = app.touch_controls_enabled ? (app.touch.top_pills_bottom_y() + 12.0f * s) : (76.0f * s);
        const float max_pw = std::max(260.0f, static_cast<float>(win_w) - 24.0f * s);
        panel_w = std::min(max_pw, std::clamp(static_cast<float>(win_w) * 0.90f, 320.0f * s, 680.0f * s));
        const float ph = std::max(200.0f, static_cast<float>(win_h) - top_y - 14.0f * s);
        ImGui::SetNextWindowPos(ImVec2((static_cast<float>(win_w) - panel_w) * 0.5f, top_y), ImGuiCond_Appearing);
        ImGui::SetNextWindowSize(ImVec2(panel_w, ph), ImGuiCond_Appearing);
    } else {
        ImGui::SetNextWindowPos(ImVec2(16.0f, 106.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(panel_w, std::min(620.0f, static_cast<float>(win_h) - 122.0f)), ImGuiCond_FirstUseEver);
    }

    if (!ImGui::Begin("Portable Mods Testing Sandbox - Tuning Panel", &app.ui_open)) {
        ImGui::End();
        return;
    }

    // Clear status badge showing where controller inputs are routed (Select/View switches UI <-> Game)
    {
        const ImVec4 badge_col = app.controller_ui_focus
            ? ImVec4(0.38f, 0.88f, 1.00f, 1.0f)
            : (app.controller_bypasses_menu ? ImVec4(0.42f, 0.94f, 0.58f, 1.0f) : ImVec4(0.76f, 0.82f, 0.90f, 1.0f));
        const char* badge_txt = app.controller_ui_focus
            ? "Select/View: Controller -> UI  (D-pad/Stick navigates menus; press Select/View for Game)"
            : (app.controller_bypasses_menu
                   ? "Select/View: Controller -> Game  (live-test while panel open; press Select/View for UI)"
                   : "Select/View: Controller paused in UI  (press Select/View to navigate UI)");
        ImGui::PushStyleColor(ImGuiCol_Text, badge_col);
        ImGui::TextWrapped("%s", badge_txt);
        ImGui::PopStyleColor();
        draw_reset_everything(app);
        ImGui::Separator();
    }

    static bool show_lessons = false; // the list is a long way below its button on a phone
    if (app.parkour.active) {
        if (ImGui::Button("Back to the Parkour menu", ImVec2(-1.0f, 0.0f))) app.parkour.tuning = false;
        ImGui::TextWrapped("Parkour always uses Titanfall 2 movement and its own grapple setting. Your movement settings come back unchanged when you leave.");
        ImGui::Separator();
    } else if (app.touch_controls_enabled) {
        if (ImGui::Button(app.web.active ? "Leave Web Swing" : "Play Web Swing", ImVec2(-1,0))) {
            app.toggle_web_mode();
            app.ui_open = false;
        }
        if (ImGui::Button("Web Swing settings", ImVec2(-1,0))) {
            app.active_ui_tab=11;
            ImGui::SetScrollHereY(0);
        }
        // The mode tabs are a long scroll away on a phone
        if (ImGui::Button("Play Parkour", ImVec2(-1.0f, 0.0f))) app.enter_parkour();
        if (ImGui::Button("Movement Lessons", ImVec2(-1.0f, 0.0f))) {
            app.active_ui_tab = kLessonTab;
            show_lessons = true;
        }
        if (ImGui::Button(app.rope.active ? "Leave Rope Swing" : "Play Rope Swing", ImVec2(-1.0f, 0.0f))) {
            app.toggle_rope_mode();
            app.ui_open = false;
        }
        if (ImGui::Button(app.wallride.active ? "Leave Wall Ride" : "Play Wall Ride", ImVec2(-1.0f, 0.0f))) {
            app.toggle_wall_ride_mode();
            app.ui_open = false;
        }
        if (ImGui::Button(app.gear.active ? "Leave Maneuver Gear" : "Play Maneuver Gear", ImVec2(-1.0f, 0.0f))) {
            app.toggle_gear_mode();
            app.ui_open = false;
        }
        ImGui::Separator();
    }

    ImGui::PushItemWidth(compact_mobile ? -std::min(190.0f * s, panel_w * 0.36f) : -185.0f);

    static constexpr UiTabItem kSandboxTabs[] = {
        {0,  "Sandbox"},
        {kTitanfallTab, "Titanfall 2"},
        {kLessonTab, "Lessons"},
        {1,  "Quake Move"},
        {2,  "Weighty Aim"},
        {3,  "Free-Aim"},
#if SB_WITH_FPV
        {4,  "FPV Drone"},
#endif
        {5,  "Trainer"},
        {9,  "Parkour"},
#if SB_WITH_POGO
        {6,  "Pogo Action"},
#endif
        {8,  "Rope Swing"},
        {10, "Maneuver Gear"},
        {12, "Wall Ride"},
        {7,  "Apex & Grapple"},
        {11, "Web Swing"},
    };
    static constexpr int kSandboxTabCount = static_cast<int>(sizeof(kSandboxTabs) / sizeof(kSandboxTabs[0]));

    auto is_valid_tab = [&](int id) -> bool {
        for (int i = 0; i < kSandboxTabCount; ++i) {
            if (kSandboxTabs[i].id == id) return true;
        }
        return false;
    };
    if (app.requested_ui_tab >= 0 && is_valid_tab(app.requested_ui_tab)) {
        app.active_ui_tab = app.requested_ui_tab;
    }
    if (!is_valid_tab(app.active_ui_tab)) {
        app.active_ui_tab = kSandboxTabs[0].id;
    }

    // Wrapping multi-row tab strip: full labels with zero truncation and no < > arrows colliding with the scrollbar.
    app.active_ui_tab = draw_wrapping_tab_bar("SandboxTabs", kSandboxTabs, kSandboxTabCount, app.active_ui_tab, touch_ui, s);

    auto auto_btn_w = [&](const char* label, float desktop_w) -> float {
        const float min_txt_w = ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f + 4.0f;
        return touch_ui ? std::max(min_txt_w, desktop_w * s) : std::max(min_txt_w, desktop_w);
    };

    {
        // ===================================================================
        // TAB 1: Dedicated Sandbox Options Tab
        // ===================================================================
        if (app.active_ui_tab == 0) {
            // --- Weapon ---
            draw_weapon_section(app);
            draw_mouse_section(app);
            ImGui::SeparatorText("Gun Audio");

            float gvol = app.weapon_audio.volume();
            if (ImGui::SliderFloat("Gun Audio Volume", &gvol, 0.0f, 1.5f, "%.2f")) {
                app.weapon_audio.set_volume(gvol);
            }
            bool gmuted = app.weapon_audio.muted();
            if (ImGui::Checkbox("Mute Gun Audio", &gmuted)) {
                app.weapon_audio.set_muted(gmuted);
            }
            ImGui::SameLine();
            bool hit_snd = app.weapon_audio.hit_confirm_enabled();
            if (ImGui::Checkbox("Hit-Confirm Sound", &hit_snd)) {
                app.weapon_audio.set_hit_confirm_enabled(hit_snd);
            }

            ImGui::SeparatorText("Movement Sounds");
            float move_vol = app.movement.audio.volume();
            if (ImGui::SliderFloat("Movement Volume", &move_vol, 0.0f, 1.5f, "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
                app.movement.audio.set_volume(move_vol);
            }
            bool move_muted = app.movement.audio.muted();
            if (ImGui::Checkbox("Mute Movement Sounds", &move_muted)) app.set_movement_muted(move_muted);

            // --- Reticle Settings ---
            if (ImGui::CollapsingHeader("Reticle Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
                auto& rc = app.reticle;
                draw_reticle_preview_swatch(rc);
                ImGui::SameLine();
                ImGui::BeginGroup();
                ImGui::TextDisabled("High-Contrast Presets:");
                const ImVec2 swatch_btn_sz = touch_ui ? ImVec2(32.0f * s, 30.0f * s) : ImVec2(24.0f, 22.0f);
                auto color_preset_btn = [&](const char* id, const char* tip, float r, float g, float b, bool first) {
                    if (!first) touch_same_line_or_wrap(swatch_btn_sz.x);
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(r, g, b, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(std::min(1.0f, r + 0.12f), std::min(1.0f, g + 0.12f), std::min(1.0f, b + 0.12f), 1.0f));
                    if (ImGui::Button(id, swatch_btn_sz)) {
                        rc.color[0] = r; rc.color[1] = g; rc.color[2] = b;
                    }
                    ImGui::PopStyleColor(2);
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
                };
                color_preset_btn("##rc_green",  "Neon Green",    0.16f, 1.00f, 0.37f, true);
                color_preset_btn("##rc_cyan",   "Bright Cyan",   0.08f, 0.96f, 1.00f, false);
                color_preset_btn("##rc_yellow", "Bright Yellow", 1.00f, 0.94f, 0.12f, false);
                color_preset_btn("##rc_pink",   "Hot Pink",      1.00f, 0.18f, 0.72f, false);
                color_preset_btn("##rc_red",    "Bright Red",    1.00f, 0.20f, 0.18f, false);
                color_preset_btn("##rc_white",  "Crisp White",   1.00f, 1.00f, 1.00f, false);
                if (touch_small_button("Reset Reticle", touch_ui)) {
                    rc = ReticleConfig{};
                }
                ImGui::EndGroup();

                const char* styles[] = {"Crosshair + Dot", "Crosshair", "Dot", "Circle + Dot"};
                int st_idx = static_cast<int>(rc.style);
                if (ImGui::Combo("Reticle Style", &st_idx, styles, 4)) {
                    rc.style = static_cast<ReticleStyle>(st_idx);
                }
                ImGui::ColorEdit3("Reticle Color", rc.color);
                ImGui::SliderFloat("Reticle Opacity", &rc.opacity, 0.10f, 1.00f, "%.2f");
                ImGui::SliderFloat("Arm / Circle Size", &rc.arm_size, 2.0f, 32.0f, "%.1f px");
                ImGui::SliderFloat("Center Gap", &rc.gap, 0.0f, 100.0f, "%.1f px");
                ImGui::SliderFloat("Stroke Thickness", &rc.thickness, 1.0f, 6.0f, "%.1f px");
                ImGui::SliderFloat("Center Dot Size", &rc.dot_size, 0.0f, 8.0f, "%.1f px");
                ImGui::Checkbox("Dark Outline", &rc.outline);
                if (rc.outline) {
                    ImGui::SliderFloat("Outline Thickness", &rc.outline_thickness, 0.5f, 4.0f, "%.1f px");
                }
                ImGui::Checkbox("Shot Ready Indicator (Shotgun / Sniper)", &rc.shot_ready_indicator);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Show the cycle progress ring and fire-ready flash around the reticle\n"
                                      "while cycling the Pump Shotgun or Sniper Rifle.");
                }
            }

            // --- Display ---
            ImGui::SeparatorText("Display");
            ImGui::Checkbox("Fullscreen (F11 / Alt+Enter)", &app.fullscreen);
            ImGui::SliderFloat("World Vertical FOV", &app.base_world_fovy_deg, 50.0f, 110.0f, "%.1f deg");
            ImGui::SliderFloat("Viewmodel FOV", &app.viewmodel_fovy_deg, 35.0f, 90.0f, "%.1f deg");
            ImGui::TextDisabled("Mouse sensitivity, DPI & Invert Y: see Mouse (top of this tab)");
            ImGui::Checkbox("Always-Visible HUD (F1)", &app.show_hud);
            ImGui::SameLine();
            ImGui::Checkbox("Expanded HUD Info (H)", &app.hud_expanded);
            ImGui::Checkbox("ADS Toggle Mode (RMB / L2)", &app.ads_toggle_mode);

            // --- Controls ---
            ImGui::SeparatorText("Controls & Gyro / Touch");
            draw_keyboard_layout_picker(app, "sandbox");
            ImGui::Checkbox("Controller Bypasses Menu", &app.controller_bypasses_menu);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("While Tuning Panel is open, gamepad sticks, triggers, buttons & gyro\n"
                                  "continue controlling FPS/FPV live while mouse & keyboard drive UI.");
            }
            draw_controller_section(app);
            ImGui::Checkbox("Touch Controls Overlay", &app.touch_controls_enabled);
#if defined(__ANDROID__)
            const bool show_touch_section = true;
#else
            const bool show_touch_section = app.touch_controls_enabled;
#endif
            if (show_touch_section && ImGui::CollapsingHeader("Touch Controls (mods/touch-controls)", ImGuiTreeNodeFlags_DefaultOpen)) {
                // Prominent entry point for the interactive Touch Layout Editor (zero combat HUD clutter)
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.46f, 0.68f, 0.94f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.56f, 0.80f, 1.00f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.11f, 0.38f, 0.58f, 1.00f));
                const char* edit_btn_lbl = app.touch.layout_overrides().any_customized()
                    ? "Customize Touch Layout  (Custom)"
                    : "Customize Touch Layout";
                if (ImGui::Button(edit_btn_lbl, ImVec2(-1.0f, 0.0f))) {
                    app.enter_touch_layout_editor();
                }
                ImGui::PopStyleColor(3);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Drag, resize, and set opacity for individual touch controls.\n"
                                      "Pauses gameplay cleanly and saves automatically on exit.");
                }
                ImGui::Spacing();

                int preset = static_cast<int>(app.touch.fps_preset());
                const char* preset_names[] = {
                    touch_fps_preset_name(TouchFpsPreset::TwoThumb),
                    touch_fps_preset_name(TouchFpsPreset::Claw),
                };
                if (ImGui::Combo("FPS Touch Preset", &preset, preset_names, 2)) {
                    app.touch.set_fps_preset(static_cast<TouchFpsPreset>(preset));
                }
#if SB_WITH_FPV
                ImGui::TextDisabled("FPV Drone mode always uses Mode-2 dual gimbals (active: %s)",
                                    tc_preset_name(app.touch.active_preset()));
#endif

                const char* ads_modes[] = {"Toggle (Tap ADS)", "Hold (Drag-to-Aim)"};
                int ads_idx = app.touch.ads_toggle() ? 0 : 1;
                if (ImGui::Combo("Touch ADS Mode", &ads_idx, ads_modes, 2)) {
                    app.touch.set_ads_toggle(ads_idx == 0);
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Toggle (default): tap ADS to enter/exit (auto-exits on weapon swap/reset).\n"
                                      "Hold: hold ADS to aim down sights while dragging your thumb to track.");
                }

                const char* crouch_modes[] = {"Toggle", "Hold"};
                int crouch_idx = app.touch.crouch_toggle() ? 0 : 1;
                if (ImGui::Combo("Crouch##touch", &crouch_idx, crouch_modes, 2)) {
                    app.touch.set_crouch_toggle(crouch_idx == 0);
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Toggle (default): tap to crouch or slide, tap again (or jump) to stand up.\n"
                                      "Hold: crouched only while your finger is on the button.");
                }

                bool rel_fire = app.touch.release_to_fire();
                if (ImGui::Checkbox("Release to Fire (Shotgun / Sniper)", &rel_fire)) {
                    app.touch.set_release_to_fire(rel_fire);
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Hold Fire with Shotgun or Sniper to arm & drag-aim, then release to shoot.\n"
                                      "Switch weapons or open Menu while holding to cancel without firing.");
                }

                bool fire_drag = app.touch.fire_drag_aim();
                if (ImGui::Checkbox("Fire Drag-to-Aim", &fire_drag)) {
                    app.touch.set_fire_drag_aim(fire_drag);
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Dragging your thumb while holding the primary Fire button smoothly aims.");
                }
                ImGui::SameLine();
                bool ads_fire = app.touch.one_tap_ads_fire();
                if (ImGui::Checkbox("1-Tap ADS + Fire", &ads_fire)) {
                    app.touch.set_one_tap_ads_fire(ads_fire);
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Holding primary Fire automatically enters ADS while firing (CODM/Apex style).");
                }

                bool flt_stick = app.touch.floating_stick();
                if (ImGui::Checkbox("Floating Move Stick", &flt_stick)) {
                    app.touch.set_floating_stick(flt_stick);
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Touching anywhere in the left move zone anchors the joystick where your thumb lands.");
                }

                if (app.touch.fps_preset() == TouchFpsPreset::TwoThumb) {
                    bool lfire = app.touch.left_fire_button();
                    if (ImGui::Checkbox("Left Hipfire Button", &lfire)) {
                        app.touch.set_left_fire_button(lfire);
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("Adds a stationary non-drag Fire button on the upper-left (Two-Thumb).");
                    }
                }

                float tsens = app.touch.look_sensitivity();
                if (ImGui::SliderFloat("Touch Look Sens", &tsens, TouchInputAdapter::kMinLookSensDeg,
                                       TouchInputAdapter::kMaxLookSensDeg, "%.0f deg/swipe")) {
                    app.touch.set_look_sensitivity(tsens);
                }
                draw_touch_look_accel(app);
                float tscale = app.touch.controls_scale();
                if (ImGui::SliderFloat("Touch Controls Scale", &tscale, 0.7f, 1.5f, "%.2fx")) {
                    app.touch.set_controls_scale(tscale);
                }
                float topa = app.touch.opacity();
                if (ImGui::SliderFloat("Touch Controls Opacity", &topa, 0.25f, 1.0f, "%.2f")) {
                    app.touch.set_opacity(topa);
                }
                bool lefty = app.touch.left_handed();
                if (ImGui::Checkbox("Left-Handed Mirror", &lefty)) {
                    app.touch.set_left_handed(lefty);
                }
                // Separate opt-in for the phone's own gyro (off by default): the controller gyro default
                // (Gyro Mode Always On) never switches phone gyro on by itself.
                bool phone_gyro = app.phone_gyro_enabled && app.wa_player.gyro_cfg.mode != WA_GYRO_OFF;
                if (ImGui::Checkbox("Phone Gyro Aim", &phone_gyro)) {
                    app.phone_gyro_enabled = phone_gyro;
                    if (phone_gyro && app.wa_player.gyro_cfg.mode == WA_GYRO_OFF) app.wa_player.gyro_cfg.mode = WA_GYRO_ALWAYS;
                }
            }

            // Gyro Aim (mode + settings, synced directly with Weighty Aim GyroWiki pipeline)
            if (app.ui_scroll_to == "gyro") ImGui::SetScrollHereY(0.0f);
            ImGui::SeparatorText("Gyro Aim");
            draw_gyro_settings(app);
            ImGui::Text("Gamepad: %s", app.input.has_gamepad() ? app.input.gamepad_name().c_str() : "None connected");
            ImGui::TextDisabled("Tip: Press Start / tap MENU anytime to toggle Tuning Panel");

            // --- Gym & Reset ---
            ImGui::SeparatorText("Gym & Reset");
            if (ImGui::Button("Hub Spawn", ImVec2(auto_btn_w("Hub Spawn", 106.0f), 0))) app.teleport(TeleportId::HubSpawn);
            touch_same_line_or_wrap(auto_btn_w("Movement Wing", 114.0f));
            if (ImGui::Button("Movement Wing", ImVec2(auto_btn_w("Movement Wing", 114.0f), 0))) app.teleport(TeleportId::MovementWing);
            touch_same_line_or_wrap(auto_btn_w("Aiming Range", 108.0f));
            if (ImGui::Button("Aiming Range", ImVec2(auto_btn_w("Aiming Range", 108.0f), 0))) app.teleport(TeleportId::AimingRange);
#if SB_WITH_FPV
            touch_same_line_or_wrap(auto_btn_w("FPV Yard", 92.0f));
            if (ImGui::Button("FPV Yard", ImVec2(auto_btn_w("FPV Yard", 92.0f), 0))) app.teleport(TeleportId::FpvYard);
#endif
            if (ImGui::Button("Advanced Trainer", ImVec2(auto_btn_w("Advanced Trainer", 142.0f), 0))) app.teleport(TeleportId::AdvancedTrainer);
            touch_same_line_or_wrap(auto_btn_w("1v1 Duel Arena", 126.0f));
            if (ImGui::Button("1v1 Duel Arena", ImVec2(auto_btn_w("1v1 Duel Arena", 126.0f), 0))) app.teleport(TeleportId::DuelArena);

            // Prominent one-click Apex Legends Playground & Course entry buttons
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.50f, 0.64f, 0.94f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.60f, 0.76f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.11f, 0.42f, 0.54f, 1.00f));
            if (ImGui::Button("Apex Playground", ImVec2(auto_btn_w("Apex Playground", 142.0f), 0))) app.enter_apex_playground(false);
            touch_same_line_or_wrap(auto_btn_w("Apex Course", 126.0f));
            if (ImGui::Button("Apex Course", ImVec2(auto_btn_w("Apex Course", 126.0f), 0))) app.enter_apex_playground(true);
            ImGui::PopStyleColor(3);
            draw_titanfall_link(app, "Titanfall 2: Courses & Settings", TitanfallPage::Courses);

            if (ImGui::Button("Reset Player (R)"))          app.reset_player();
#if SB_WITH_FPV
            touch_same_line_or_wrap(auto_btn_w("Reset Drone Position (R in FPV)", 160.0f));
            if (ImGui::Button("Reset Drone Position (R in FPV)")) app.fpv.reset_drone();
            const char* fpv_sw_lbl = app.fpv_mode ? "Switch to FPS Mode (F)" : app.skill_button_active() ? "Switch to FPV Drone" : "Switch to FPV Drone (F)";
            if (ImGui::Button(fpv_sw_lbl)) {
                app.toggle_fpv_mode();
            }
#endif
            touch_same_line_or_wrap(auto_btn_w("Reset Aiming Stats", 130.0f));
            if (ImGui::Button("Reset Aiming Stats")) app.reset_aim_stats();

            ImGui::Text("Aim Stats: %d/%d hits (%.1f%%) | Streak: %d (Best %d)",
                        app.aim_stats.target_hits,
                        app.aim_stats.shots_fired,
                        app.aim_stats.accuracy_pct(),
                        app.aim_stats.current_streak,
                        app.aim_stats.best_streak);
            ImGui::TextDisabled("Player Pos: (%.2f, %.2f, %.2f) m",
                                app.player_char.feet_pos.x, app.player_char.feet_pos.y, app.player_char.feet_pos.z);

            draw_range_dummy_section(app);
            draw_range_disc_section(app);
            draw_drill_section(app);

            ImGui::SeparatorText("Local Settings (sandbox_settings.ini)");
            if (ImGui::Button("Save Settings")) app.save_settings();
            touch_same_line_or_wrap(auto_btn_w("Load Settings", 100.0f));
            if (ImGui::Button("Load Settings")) app.load_settings(true);
            if (!app.settings_status.empty()) {
                ImGui::TextDisabled("%s", app.settings_status.c_str());
            }

            // Easter egg: deliberately tiny and last in the list
            ImGui::Spacing();
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f, 1.0f));
            ImGui::Checkbox("ASCII mode :3", &app.ascii_mode);
            if (app.ascii_mode) {
                ImGui::SameLine();
                ImGui::Checkbox("edges", &app.ascii_edges);
            }
            ImGui::PopStyleVar();
        }

        if (app.active_ui_tab == kTitanfallTab) draw_titanfall_tab(app);
        if (app.active_ui_tab == kLessonTab) {
            if (std::exchange(show_lessons, false)) ImGui::SetScrollHereY(0.0f);
            draw_lesson_list(app);
        }

        // ===================================================================
        // TAB 2: quake-movement
        // ===================================================================
        if (app.active_ui_tab == 1) {
            if (app.apex_preset_active() || app.pilot_preset_active()) draw_port_attempt_notice(app, app.apex_preset_active());
            // The original port attempts are an option of their game, not presets of their own
            static constexpr qm_preset_id_t kPresetOrder[] = {
                QM_PRESET_TITANFALL2, QM_PRESET_APEX_LEGENDS, QM_PRESET_QUAKE_VQ3, QM_PRESET_QUAKE_CPMA,
                QM_PRESET_HALF_LIFE,  QM_PRESET_DEADLOCK,     QM_PRESET_CUSTOM,
            };
            const qm_preset_id_t shown = app.apex_preset_active() ? QM_PRESET_APEX_LEGENDS
                : app.pilot_preset_active() ? QM_PRESET_TITANFALL2 : app.qm_preset;
            const bool preset_open = ImGui::BeginCombo("Preset", qm_preset_label(shown));
            if (!preset_open && qm_preset_is_estimate(shown) && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kEstimateHelp);
            if (preset_open) {
                for (const qm_preset_id_t id : kPresetOrder) {
                    const bool sel = (shown == id);
                    if (ImGui::Selectable(qm_preset_label(id), sel)) {
                        app.set_qm_preset(id == QM_PRESET_APEX_LEGENDS ? app.apex_preset() : id == QM_PRESET_TITANFALL2 ? app.pilot_preset() : id);
                    }
                    if (qm_preset_is_estimate(id) && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kEstimateHelp);
                    if (sel) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            if (app.pilot_preset_active()) {
                ImGui::TextWrapped("Titanfall 2's own numbers, wall runs, grapple and camera have a tab of their own.");
                draw_titanfall_link(app, "Titanfall 2 Movement Settings", TitanfallPage::Movement);
            } else if (ImGui::Button("Grapple Settings")) {
                app.linked_ui_tab = 7;
            }

            ImGui::SliderFloat("Player Height", &app.player_height_m, PlayerBody::kMinHeight, PlayerBody::kMaxHeight, "%.2f m",
                               ImGuiSliderFlags_AlwaysClamp);
            const PlayerBody body = PlayerBody::of_height(app.player_height_m);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("Eyes at %.2f m, crouched %.2f m tall. "
#if SB_WITH_POGO
                                "Pogo, the "
#else
                                "The "
#endif
                                "swing and gear modes, Parkour and Wall Ride keep their own body.", body.eye, body.crouch);
            ImGui::PopTextWrapPos();

            draw_slide_boost(app);

            // Physics tick rate selector (60 / 120 / 240 Hz)
            const char* ticks[] = {"60 Hz", "120 Hz", "240 Hz"};
            int tick_idx = (app.physics_tick_hz == 60) ? 0 : (app.physics_tick_hz == 240) ? 2 : 1;
            if (ImGui::Combo("Physics Tick Rate", &tick_idx, ticks, 3)) {
                app.physics_tick_hz = (tick_idx == 0) ? 60 : (tick_idx == 2) ? 240 : 120;
            }
            ImGui::SliderFloat("Adapter Speed Scale", &app.qm_speed_scale, 0.5f, 2.0f, "%.2fx");
            if (ImGui::Button("Reset Peak Speed")) app.qm_state.peak_speed = 0.0f;

            ImGui::Separator();
            ImGui::Checkbox("Controller Lurch", &app.controller_lurch);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled(app.qm_params.tap_strafe_enabled ? "Flick or snap the move stick just after a jump to lurch, like a fresh key press."
                                                                 : "This preset has no lurch.");
            ImGui::PopTextWrapPos();
            if (app.apex_preset_active()) lesson_button(app, "tap-strafe");
            if (!app.pilot_preset_active()) {
                const TunePage page{TunePart::Movement, app.qm_preset};
                ImGui::TextDisabled("Every preset keeps its own changes. They are saved.");
                draw_movement_tunes(app, app.qm_preset);
                ImGui::Spacing();
                const bool any_way_def = SandboxSettings{}.slide_any_direction;
                const int  changes = app.tuning.changed_count(page) + (app.qm_preset == QM_PRESET_APEX_LEGENDS && app.slide_any_direction != any_way_def);
                char reset[64];
                std::snprintf(reset, sizeof(reset), "Reset This Preset (%d changed)###qm_reset", changes);
                ImGui::BeginDisabled(changes == 0);
                if (ImGui::Button(reset)) {
                    app.reset_tune(page);
                    if (app.qm_preset == QM_PRESET_APEX_LEGENDS) app.slide_any_direction = any_way_def;
                }
                ImGui::EndDisabled();
                if (app.qm_params.wall_run_enabled) draw_titanfall_link(app, "Wall Run Camera & Look Around", TitanfallPage::Movement);
            }
        }

        // ===================================================================
        // TAB 3: weighty-aim
        // ===================================================================
        if (app.active_ui_tab == 2) {
            auto& sc = app.wa_player.stick_cfg;

            ImGui::Checkbox("Force Original Aim (1:1 Bypass)", &app.wa_force_original_aim);
            if (app.wa_player.flick_cfg.enabled && !app.wa_force_original_aim) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.75f, 0.25f, 1.0f));
                ImGui::TextWrapped("Flick Stick is on: the right stick flicks/turns (see Gyro Aim); curve & Look Acceleration are idle.");
                ImGui::PopStyleColor();
            }

            static const wa_curve_t kCurveOrder[] = {
                WA_CURVE_CLASSIC, WA_CURVE_LINEAR, WA_CURVE_BALANCED, WA_CURVE_STEADY,
                WA_CURVE_GLIDE_PRECISE, WA_CURVE_GLIDE, WA_CURVE_GLIDE_BALANCED, WA_CURVE_GLIDE_RESPONSIVE,
                WA_CURVE_CUSTOM1, WA_CURVE_CUSTOM2, WA_CURVE_CUSTOM3,
            };
            static_assert(sizeof(kCurveOrder) / sizeof(kCurveOrder[0]) == WA_CURVE_COUNT,
                          "Look Curve menu must list every wa_curve_t");
            if (ImGui::BeginCombo("Look Curve", wa_curve_name(sc.curve))) {
                for (const auto c : kCurveOrder) {
                    if (ImGui::Selectable(wa_curve_name(c), sc.curve == c)) {
                        wa_select_curve(&sc, c);
                    }
                }
                ImGui::EndCombo();
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Classic: native game response.\n"
                                  "Linear: 1:1 deflection.\n"
                                  "Balanced: ease-in with a steep edge, cubic Bezier (0.16, 0.00, 1.00, 0.84).\n"
                                  "Steady: n^1.5 power curve.\n"
                                  "Glide Precise: slow start, quick edge (0.40, 0.16, 0.70, 0.40).\n"
                                  "Glide: gentle start, quick edge (0.30, 0.12, 0.70, 0.45).\n"
                                  "Glide Balanced: smoother mid-range (0.22, 0.08, 0.81, 0.60).\n"
                                  "Glide Responsive: livelier start, mild edge (0.25, 0.15, 0.70, 0.60).\n"
                                  "Custom 1-3: user Bezier slots.");
            }

            // Live 1:1 square Bezier response curve graph + Live 2D circular stick & deadzone visualizer
            {
                const float avail_w = ImGui::GetContentRegionAvail().x;
                const float gap_w   = ImGui::GetStyle().ItemSpacing.x;
                const float side    = std::clamp((avail_w - gap_w) * 0.5f, 140.0f, 220.0f * s);
                draw_curve_graph_widget(sc, app.last_look_stick_mag, ImVec2(side, side));
                ImGui::SameLine();
                draw_stick_visualizer_widget(sc, app.last_raw_stick, app.last_wa_stick_out, side);
            }

            // Live real-time stick output % vs Linear readout (plus compact 50% stick reference)
            {
                const bool classic = (sc.curve == WA_CURVE_CLASSIC);
                const float dz_in  = classic ? 0.0f : std::clamp(sc.inner_deadzone, 0.0f, 0.40f);
                const float dz_out = classic ? 1.0f : std::clamp(sc.outer_deadzone, std::min(1.0f, dz_in + 0.05f), 1.0f);
                const float sens   = std::clamp(sc.sensitivity, 0.25f, 2.50f);
                const float raw_mag = std::clamp(app.last_look_stick_mag, 0.0f, 1.0f);
                const float norm_stick = (dz_out > dz_in + 1e-5f)
                    ? std::clamp((raw_mag - dz_in) / (dz_out - dz_in), 0.0f, 1.0f)
                    : 0.0f;
                const float out_val    = wa_curve_output(&sc, raw_mag);
                const float curve_unit = (sens > 1e-5f) ? (out_val / sens) : 0.0f;
                const float eff_deg_s  = out_val * app.full_stick_deg_per_sec;

                if (norm_stick > 0.005f) {
                    const float pct_of_lin = (curve_unit / norm_stick) * 100.0f;
                    ImGui::TextColored(ImVec4(0.42f, 0.94f, 0.68f, 1.0f),
                                       "Live: %.0f%% stick -> %.0f%% out (%.0f%% of linear) | %.0f deg/s",
                                       norm_stick * 100.0f, curve_unit * 100.0f, pct_of_lin, eff_deg_s);
                } else if (raw_mag > 0.005f) {
                    ImGui::TextColored(ImVec4(0.96f, 0.76f, 0.36f, 1.0f),
                                       "Live: %.0f%% raw -> 0%% out (inside deadzone) | 0 deg/s",
                                       raw_mag * 100.0f);
                } else {
                    ImGui::TextColored(ImVec4(0.76f, 0.84f, 0.92f, 1.0f),
                                       "Live: 0%% stick -> 0%% out (0%% of linear) | 0 deg/s");
                }

                // Compact 50% normalized stick anchor reference
                const float raw_50  = dz_in + 0.50f * (dz_out - dz_in);
                const float unit_50 = (sens > 1e-5f) ? (wa_curve_output(&sc, raw_50) / sens) : 0.0f;
                ImGui::TextDisabled("50%% stick ref: %.0f%% out (%.0f%% of linear)",
                                    unit_50 * 100.0f, (unit_50 / 0.50f) * 100.0f);
                draw_curve_slope_readout(sc);
            }

            ImGui::SliderFloat("Sensitivity",          &sc.sensitivity, 0.25f, 2.50f, "%.2fx");
            ImGui::SliderFloat("Vertical Sensitivity", &sc.vertical_sens, 0.25f, 2.00f, "%.2fx");
            if (app.ui_scroll_to == "ads") ImGui::SetScrollHereY(0.3f);
            float ads_pct = sc.ads_sensitivity * 100.0f;
            if (ImGui::SliderFloat("ADS Sensitivity (controller)", &ads_pct, 10.0f, 200.0f, "%.0f%%")) {
                sc.ads_sensitivity = std::clamp(ads_pct * 0.01f, 0.10f, 2.00f);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Right-stick look multiplier while aiming down sights / scoped (default 75%%).\n"
                                  "Blends with the ADS transition and stacks on top of the automatic focal-length\n"
                                  "zoom sensitivity. Mouse, gyro, touch and Flick Stick are not affected.");
            }
            ImGui::TextDisabled("Now: x%.2f (ADS %.0f%%)", wa_stick_ads_multiplier(&sc, app.ads_amount), app.ads_amount * 100.0f);
            ImGui::SliderFloat("Inner Deadzone",       &sc.inner_deadzone, 0.0f, 0.40f, "%.2f");
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Inner radial deadzone threshold (sandbox default: 0.03).");
            }
            ImGui::SliderFloat("Outer Deadzone",       &sc.outer_deadzone, 0.10f, 1.00f, "%.2f");
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Outer saturation radius where output reaches 100%% (sandbox default: 0.98 = 2%% outer margin).");
            }
            if (sc.outer_deadzone < sc.inner_deadzone + 0.05f) {
                sc.outer_deadzone = std::min(1.0f, sc.inner_deadzone + 0.05f);
            }
            ImGui::SliderFloat("Anti-Deadzone",        &sc.anti_deadzone, 0.0f, 0.40f, "%.2f");
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Output starts at this value just past the inner deadzone and the curve is\n"
                                  "scaled into [anti-deadzone, 1], cancelling a game's own hidden deadzone.\n"
                                  "0 = off (default). Not applied to Classic.");
            }
            ImGui::SliderFloat("Full Stick Speed (deg/s)", &app.full_stick_deg_per_sec, 60.0f, 450.0f, "%.0f");

            bool bez_changed = false;
            bez_changed |= ImGui::SliderFloat("Bezier X1", &sc.bezier[0], 0.0f, 1.0f, "%.2f");
            bez_changed |= ImGui::SliderFloat("Bezier Y1", &sc.bezier[1], 0.0f, 1.0f, "%.2f");
            bez_changed |= ImGui::SliderFloat("Bezier X2", &sc.bezier[2], 0.0f, 1.0f, "%.2f");
            bez_changed |= ImGui::SliderFloat("Bezier Y2", &sc.bezier[3], 0.0f, 1.0f, "%.2f");
            if (bez_changed) wa_curve_points_changed(&sc);

            if (ImGui::Button("Reset Defaults (0.03 / 0.98)")) {
                reset_sandbox_wa_stick_response(sc);
            }

            if (app.ui_scroll_to == "lookaccel") {
                ImGui::SetNextItemOpen(true, ImGuiCond_Once);
                ImGui::SetScrollHereY(0.0f);
            }
            if (ImGui::CollapsingHeader("Look Acceleration")) {
                if (ImGui::BeginCombo("Mode##look_accel", wa_boost_mode_name(sc.boost_mode))) {
                    for (int i = 0; i < WA_BOOST_COUNT; ++i) {
                        const auto m = static_cast<wa_boost_mode_t>(i);
                        if (ImGui::Selectable(wa_boost_mode_name(m), sc.boost_mode == m)) sc.boost_mode = m;
                    }
                    ImGui::EndCombo();
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Extra turn speed when the look stick is pushed past the Stick Threshold.\n"
                                      "Off: disabled. Instant: full speed immediately. Ramped: waits Delay, then ramps up smoothly.");
                }
                ImGui::SliderFloat("Acceleration Speed",     &sc.boost_amount, 1.0f, 4.0f, "%.2fx");
                ImGui::SliderFloat("Stick Threshold",        &sc.boost_threshold, 0.3f, 1.0f, "%.2f");
                ImGui::SliderFloat("Acceleration Delay (s)", &sc.boost_delay, 0.0f, 0.5f, "%.2f");
                ImGui::SliderFloat("Ramp-Up Time (s)",       &sc.boost_time, 0.0f, 1.0f, "%.2f");
                ImGui::SliderFloat("Vertical Acceleration",  &sc.boost_vertical, 0.0f, 1.0f, "%.2f");
                if (ImGui::Button("Reset Look Acceleration")) wa_reset_boost(&sc);
            }

            if (app.ui_scroll_to == "gyro") ImGui::SetScrollHereY(0.0f);
            if (ImGui::CollapsingHeader("Gyro Aim (GyroWiki)", ImGuiTreeNodeFlags_DefaultOpen)) {
                draw_gyro_settings(app);
            }

            // Controller Trackpad Aim: last item in Weighty Aim, collapsed by default
            draw_trackpad_settings(app);
        }

        // ===================================================================
        // TAB 4: free-aim
        // ===================================================================
        if (app.active_ui_tab == 3) {
            auto& fc = app.fa_bank.cfg;
            ImGui::Checkbox("Force Original Aim (Free-Aim Off)", &app.fa_force_original_aim);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("On by default: aiming is the original/standard aim and free-aim is bypassed\n"
                                  "(settings below are kept). Press L1 / LB in play to toggle it.");
            }
            ImGui::SameLine();
            ImGui::TextDisabled("(L1 toggles)");

            if (ImGui::BeginCombo("Preset", fa_preset_name(fc.preset))) {
                for (int i = 0; i < FA_PRESET_COUNT; ++i) {
                    const auto pr = static_cast<fa_preset_t>(i);
                    if (ImGui::Selectable(fa_preset_name(pr), fc.preset == pr)) {
                        fa_profile_apply_preset(&app.fa_bank, pr);
                    }
                }
                ImGui::EndCombo();
            }

            bool chg = false;
            chg |= ImGui::SliderFloat("Zone Width (deg)",   &fc.zone_x, 0.0f, 35.0f, "%.1f");
            chg |= ImGui::SliderFloat("Zone Height (deg)",  &fc.zone_y, 0.0f, 25.0f, "%.1f");
            chg |= ImGui::SliderFloat("Camera Share",       &fc.camera_share, 0.0f, 1.0f, "%.2f");
            chg |= ImGui::SliderFloat("Camera Lead",        &fc.camera_lead, 0.0f, 6.0f, "%.2f");
            chg |= ImGui::SliderFloat("Catch-Up Speed",     &fc.recenter_speed, 0.0f, 6.0f, "%.2f");
            chg |= ImGui::SliderFloat("Catch-Up Delay (s)", &fc.recenter_delay, 0.0f, 2.0f, "%.2f");
            chg |= ImGui::SliderFloat("Catch-Up Smooth (s)",&fc.recenter_smooth, 0.02f, 1.5f, "%.2f");
            chg |= ImGui::SliderFloat("Gun Response (Hz)",  &fc.gun_response, 1.0f, 30.0f, "%.1f");
            chg |= ImGui::SliderFloat("Gun Damping",        &fc.gun_damping, 0.1f, 2.0f, "%.2f");
            chg |= ImGui::SliderFloat("Turn Drag",          &fc.turn_drag, 0.0f, 1.0f, "%.2f");
            chg |= ImGui::SliderFloat("Reticle Speed",      &fc.reticle_speed, 0.25f, 3.0f, "%.2f");
            chg |= ImGui::SliderFloat("Edge Smoothing (s)", &fc.edge_smoothing, 0.0f, 0.5f, "%.2f");

            if (ImGui::CollapsingHeader("ADS, Sway & Edge Auto-Turn")) {
                chg |= ImGui::SliderFloat("ADS Magnification", &fc.ads_zoom, 1.0f, 3.0f, "%.2fx");
                chg |= ImGui::SliderFloat("ADS Time (s)",      &fc.ads_time, 0.05f, 0.6f, "%.2f");
                chg |= ImGui::SliderFloat("ADS Zone Scale",    &fc.ads_zone, 0.0f, 2.0f, "%.2f");
                ImGui::TextDisabled("Zoom sensitivity is automatic (0%% focal-length via mods/zoom-sens)");
                chg |= ImGui::SliderFloat("Camera Sway",       &fc.camera_sway, 0.0f, 2.0f, "%.2f");
                chg |= ImGui::SliderFloat("Walk Sway",         &fc.walk_sway, 0.0f, 2.0f, "%.2f");
                chg |= ImGui::SliderFloat("Edge Auto-Turn",    &fc.edge_turn_speed, 0.0f, 240.0f, "%.0f deg/s");
            }
            if (ImGui::CollapsingHeader("Reticle & Diagnostics", ImGuiTreeNodeFlags_DefaultOpen)) {
                bool sh_hip = fc.reticle.show_hip != 0;
                bool sh_ads = fc.reticle.show_ads != 0;
                bool smooth = fc.reticle.smooth_reticle != 0;
                if (ImGui::Checkbox("Show Reticle (Hip)", &sh_hip)) { fc.reticle.show_hip = sh_hip ? 1 : 0; chg = true; }
                if (ImGui::Checkbox("Show Reticle (ADS)", &sh_ads)) { fc.reticle.show_ads = sh_ads ? 1 : 0; chg = true; }
                if (ImGui::Checkbox("Smooth Sub-Pixel Reticle", &smooth)) { fc.reticle.smooth_reticle = smooth ? 1 : 0; chg = true; }
                ImGui::TextDisabled("Reticle style, size, color & opacity: Sandbox > Reticle Settings");

                ImGui::Checkbox("Draw Debug Ellipse (fa_get_debug_info)", &app.fa_debug_ellipse);
                ImGui::Checkbox("Scripted Look Pattern (4.8s cycle)", &app.fa_scripted_look);
                bool log_csv = app.fa_csv_logging;
                if (ImGui::Checkbox("Record CSV Telemetry (telemetry_free_aim.csv)", &log_csv)) {
                    app.toggle_csv_logging(log_csv);
                }
            }
            if (chg) fa_profile_settings_changed(&app.fa_bank);
        }

#if SB_WITH_FPV
        // ===================================================================
        // TAB 5: fpv-drone (libfpv)
        // ===================================================================
        if (app.active_ui_tab == 4) {
            if (!app.fpv.is_ready()) {
                ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "libfpv failed to initialize.");
            } else {
                if (ImGui::Button(app.fpv_mode ? "Return to FPS Mode (F)" : app.skill_button_active() ? "Enter FPV Drone Mode" : "Enter FPV Drone Mode (F)")) {
                    app.toggle_fpv_mode();
                }
                touch_same_line_or_wrap(auto_btn_w("Reset Drone Position (R)", 160.0f));
                if (ImGui::Button("Reset Drone Position (R)")) app.fpv.reset_drone();

                ImGui::SeparatorText("Launch Pads");
                if (ImGui::Button("FPV Yard Pad", ImVec2(auto_btn_w("FPV Yard Pad", 105.0f), 0))) app.set_fpv_launch_pad(0);
                touch_same_line_or_wrap(auto_btn_w("Hub Plaza", 95.0f));
                if (ImGui::Button("Hub Plaza", ImVec2(auto_btn_w("Hub Plaza", 95.0f), 0))) app.set_fpv_launch_pad(1);
                touch_same_line_or_wrap(auto_btn_w("Movement Wing", 114.0f));
                if (ImGui::Button("Movement Wing", ImVec2(auto_btn_w("Movement Wing", 114.0f), 0))) app.set_fpv_launch_pad(2);
                touch_same_line_or_wrap(auto_btn_w("Aiming Range", 104.0f));
                if (ImGui::Button("Aiming Range", ImVec2(auto_btn_w("Aiming Range", 104.0f), 0))) app.set_fpv_launch_pad(3);
                if (ImGui::Button("Set Drone Spawn Here (In Front of Player)")) {
                    app.set_drone_spawn_at_player();
                }
                const Vec3 sp = app.fpv.spawn_pos();
                ImGui::SameLine();
                ImGui::TextDisabled("(%.1f, %.1f, %.2f)", sp.x, sp.y, sp.z);

                ImGui::Separator();
                const char* views[] = {"FPV Goggles", "Chase Cam", "Line of Sight"};
                int v_idx = static_cast<int>(app.fpv_cam_view);
                if (ImGui::Combo("Camera View (V)", &v_idx, views, 3)) {
                    app.fpv_cam_view = static_cast<FpvCamView>(v_idx);
                    app.fpv.set_active_mode(app.fpv_mode, app.fpv_cam_view);
                }

                // Quad preset picker
                const auto& presets = app.fpv.preset_names();
                if (!presets.empty()) {
                    const int cur = app.fpv.current_preset_index();
                    if (ImGui::BeginCombo("Quad Preset", presets[cur].c_str())) {
                        for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
                            if (ImGui::Selectable(presets[i].c_str(), i == cur)) {
                                app.fpv.select_preset(i);
                            }
                        }
                        ImGui::EndCombo();
                    }
                }

                ImGui::Separator();
                const bool armed_now = (app.fpv.frame().flags & FPV_DRONE_ARMED) != 0;
                if (ImGui::Button(armed_now ? "Disarm Drone (Enter / South)" : "Arm Drone (Enter / South)")) {
                    app.fpv.trigger_arm_toggle(app.input.has_gamepad() || app.touch_controls_enabled);
                }
                ImGui::SameLine();
                ImGui::Checkbox("Angle Mode (Gamepad)", &app.fpv.ui_angle_mode);
                ImGui::Checkbox("Gamepad Mode-2 RC Input", &app.fpv.use_gamepad_rc);
                ImGui::Checkbox("Non-Centering Throttle Gimbal", &app.fpv.gp_rc.non_centering_throttle);
                ImGui::TextDisabled("KB Flight: Enter=Arm, W/S=Hover, A/D=Yaw, Arrows=Pitch/Roll, R=Reset, T=Turtle, B=Beeper");

                ImGui::SliderFloat("Extra Camera Tilt", &app.fpv.camera_tilt_offset_deg, -25.0f, 35.0f, "%+.0f deg");

                float rscale = app.fpv.rates_scale;
                if (ImGui::SliderFloat("RC Rates Scale", &rscale, 0.4f, 1.8f, "%.2fx")) {
                    app.fpv.rates_scale = rscale;
                }
                if (ImGui::Button("Apply Rates (Session)")) app.fpv.apply_rates_scale(app.fpv.rates_scale, false);
                ImGui::SameLine();
                if (ImGui::Button("Save to EEPROM")) app.fpv.apply_rates_scale(app.fpv.rates_scale, true);
                if (!app.fpv.last_cli_status.empty()) {
                    ImGui::TextDisabled("%s", app.fpv.last_cli_status.c_str());
                }

                ImGui::Separator();
                ImGui::Checkbox("Show Betaflight OSD", &app.fpv.show_osd);
                ImGui::TextDisabled("OSD style, lens & video feed settings: press F8 > OSD / Camera");

                float vol = app.fpv.audio_volume;
                if (ImGui::SliderFloat("Motor Audio Volume", &vol, 0.0f, 1.5f, "%.2f")) app.fpv.set_audio_volume(vol);
                float bvol = app.fpv.beep_volume;
                if (ImGui::SliderFloat("Beeper Volume", &bvol, 0.0f, 1.5f, "%.2f")) app.fpv.set_beep_volume(bvol);
                bool muted = app.fpv.audio_muted;
                if (ImGui::Checkbox("Mute Drone Audio", &muted)) app.fpv.set_muted(muted);

                if (ImGui::Button("Open libfpv Settings Overlay (F8)")) {
                    const bool open_now = !app.fpv.overlay_is_open();
                    app.fpv.set_overlay_open(open_now);
                    if (open_now) app.ui_open = false;
                }

                ImGui::Separator();
                const fpv_frame& fr = app.fpv.frame();
                ImGui::Text("Status: %s | Ground: %s",
                            (fr.flags & FPV_DRONE_ARMED) ? "ARMED" : "DISARMED",
                            (fr.flags & FPV_DRONE_ON_GROUND) ? "YES" : "AIR");
                if (fr.arming_disable_text[0] != '\0') {
                    ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.25f, 1.0f), "Arming check: %s", fr.arming_disable_text);
                }
                ImGui::Text("Speed: %.1f km/h | Alt: %.2f m | Batt: %.2f V",
                            fr.speed_kmh, fr.altitude, fr.battery.voltage);
                ImGui::Text("Motors RPM: M1=%.0f  M2=%.0f  M3=%.0f  M4=%.0f",
                            fr.motors[0].rpm, fr.motors[1].rpm, fr.motors[2].rpm, fr.motors[3].rpm);
            }
        }
#endif // SB_WITH_FPV

        // ===================================================================
        // TAB 6: Advanced Aim Trainer (Phase 3)
        // ===================================================================
        if (app.active_ui_tab == 5) {
            draw_trainer_tab(app);
        }

        if (app.active_ui_tab == 9) {
            if (app.parkour.active) {
                if (ImGui::Button("Leave Parkour (K)")) app.leave_parkour();
            } else if (ImGui::Button("Play Parkour (K)")) {
                app.enter_parkour();
            }
            ImGui::TextWrapped("Endless or timed courses for Titanfall 2 movement, new every run. Wall run, slide, double jump and mantle; "
                               "fall into the void and the run is over. Difficulty, seed and grapple are in the Parkour menu.");
        }

        // ===================================================================
#if SB_WITH_POGO
        // TAB 7: pogo-action (third-person pogo-bounce platformer core)
        // ===================================================================
        if (app.active_ui_tab == 6) {
            PogoMode& pg = app.pogo;
            if (ImGui::Button(pg.active ? "Return to FPS Mode (P)" : "Enter Pogo Action Mode (P)")) {
                app.toggle_pogo_mode();
            }
            if (pg.active && !pg.tower.active) {
                ImGui::SameLine();
                if (ImGui::Button("Respawn Targets")) pg.spawn_posts(app.physics);
            }
            ImGui::SeparatorText("Travel / fresh start");
            if (ImGui::Button("Range start")) {
                if (!pg.active) app.toggle_pogo_mode();
                pg.enter(app.physics,app.cam_yaw_rad);
            }
            if (ImGui::Button("Bellfoundry  N")) {
                if (!pg.active) app.toggle_pogo_mode();
                pg.start_spar(1);
            }
            ImGui::SameLine();
            if (ImGui::Button("Tide Mill")) {
                if (!pg.active) app.toggle_pogo_mode();
                pg.start_spar(2);
            }
            if (ImGui::Button("Bellkeeper  M")) {
                if (!pg.active) app.toggle_pogo_mode();
                pg.start_spar(3);
            }
            ImGui::TextWrapped("LMB / X slash. Air RMB / Y pogo. E / RB evade. Stand still and hold Q / LT to heal. Break bronze guards, then enter the green arch.");
            if (ImGui::Button("Free climb")) {
                if (!pg.active) app.toggle_pogo_mode();
                pg.start_tower(false);
            }
            ImGui::SameLine();
            if (ImGui::Button("Time trial")) {
                if (!pg.active) app.toggle_pogo_mode();
                pg.start_tower(true);
            }
            if (pg.tower.active) {
                ImGui::SameLine();
                ImGui::TextDisabled("R to retry");
            }
            if (ImGui::Button("Crown (hard)  J / LB + Left")) {
                if (!pg.active) app.toggle_pogo_mode();
                pg.start_tower(false,true);
            }
            if (ImGui::Button("Prism spar  K / LB + Right")) {
                if (!pg.active) app.toggle_pogo_mode();
                pg.start_spar();
            }
            ImGui::TextWrapped("Hold Jump and tap Attack on descent. Follow gold or dash after the third pink bounce. Land at arches to save.");
            ImGui::Checkbox("Bounce camera impulse",&pg.tower.impulse);
            if (ImGui::CollapsingHeader("Tower tuning & sharing")) {
                auto& p = pg.params;
                ImGui::SliderFloat("Gravity",&p.gravity,5,60,"%.1f m/s^2",ImGuiSliderFlags_AlwaysClamp);
                auto height = [&](float v) { return pg.bounce_height(v); };
                float rise = height(p.pogo_velocity);
                if (ImGui::SliderFloat("Bounce height",&rise,height(8),height(40),"%.2f m",ImGuiSliderFlags_AlwaysClamp)) {
                    float lo=8, hi=40;
                    for (int i=0; i<15; ++i) {
                        float mid = (lo+hi)*.5f;
                        if (height(mid)<rise) lo=mid;
                        else hi=mid;
                    }
                    p.pogo_velocity = hi;
                }
                float scale = p.dash_duration*(p.quirk_dash_double_move ? 2.f : 1.f);
                float distance = p.dash_speed*scale;
                if (ImGui::SliderFloat("Dash distance (approx)",&distance,scale*5,scale*50,"%.1f m",ImGuiSliderFlags_AlwaysClamp))
                    p.dash_speed = distance/scale;
                ImGui::SliderFloat("Air control",&p.air_control,0,2,"%.2f",ImGuiSliderFlags_AlwaysClamp);
                if (ImGui::Button("Reset tuning")) pg.set_preset(pg.preset);
                static char code[96]{};
                static bool invalid = false;
                ImGui::SameLine();
                if (ImGui::Button("Export")) { pg.export_tune(code); invalid = false; }
                ImGui::SameLine();
                if (ImGui::Button("Apply")) invalid = !pg.load_tune(code);
                ImGui::InputText("PT1 code",code,sizeof(code),ImGuiInputTextFlags_AutoSelectAll);
                if (invalid) ImGui::TextUnformatted("Invalid tower code");
                ImGui::TextWrapped("Export shares the preset plus these four values. Apply resets other tweaks.");
            }
            ImGui::TextWrapped("Third-person pogo-bounce action platformer feel. Attack (RMB / Y) in the air to pogo off "
                               "targets. Tap once per bounce. Red posts take 3 hits, amber lanterns climb upward.");

            int p_idx = static_cast<int>(pg.preset);
            if (ImGui::BeginCombo("Preset##pogo", pa_preset_name(pg.preset))) {
                for (int i = 0; i < PA_PRESET_COUNT; ++i) {
                    const auto id = static_cast<pa_preset_id_t>(i);
                    if (ImGui::Selectable(pa_preset_name(id), p_idx == i)) pg.set_preset(id);
                    if (p_idx == i) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            draw_help_marker("Prototype: the tuned feel with every quirk kept. Fixed: quirks corrected, dash speed 38.5 m/s to keep the dash distance, exit capped at 15.5 m/s.");

            if (ImGui::CollapsingHeader("Prototype Quirks", ImGuiTreeNodeFlags_DefaultOpen)) {
                static const char* kQuirks[PogoMode::kQuirkCount][2] = {
                    {"Dash moves twice (~2x distance)", "Dash ticks run move-and-slide twice: ~6 m instead of ~3 m at 21 m/s. The Fixed preset turns this off and dashes at 38.5 m/s instead."},
                    {"Short hit-stop (duration x 0.05)", "Hit-stop waits duration*0.05 real seconds (~one frame) and the first expiry restores time."},
                    {"Pogo on any hit (walls, floor)", "Any airborne hitbox contact pogos. Off: only damageable or pogo-flagged bodies."},
                    {"Damageable hit pogos twice", "Pogo fires before and after damage (two hit-stops, one bounce)."},
                    {"Blocked combo press sets dive lock", "Pressing combo during its cooldown still locks the dive until released."},
                    {"Pitched camera skews diagonals", "Move direction uses the pitched camera basis: diagonals lean toward strafe when looking up/down."},
                    {"Stick look per frame", "Stick look is 2.5 deg per rendered frame (frame-rate dependent). Off: 150 deg/s."},
                    {"No-stick dash braked by friction", "A dash with no move input loses speed to ground friction (120) every tick: ~3.3 m. Off: full distance."},
                };
                for (int i = 0; i < PogoMode::kQuirkCount; ++i) {
                    if (i==3 || i==4) continue; // Legacy double bounce and combo are disabled.
                    int* f = pg.quirk_field(i);
                    bool on = *f != 0;
                    if (ImGui::Checkbox(kQuirks[i][0], &on)) {
                        *f = on ? 1 : 0;
                        if (i == 6) pg.params.stick_look_deg = on ? 2.5f : 150.0f;
                    }
                    ImGui::SameLine();
                    draw_help_marker(kQuirks[i][1]);
                }
            }
            if (ImGui::CollapsingHeader("Movement & Jump")) {
                auto& p = pg.params;
                ImGui::SliderFloat("Run Speed (m/s)##pogo", &p.max_speed, 2.0f, 15.0f);
                ImGui::SliderFloat("Acceleration##pogo", &p.acceleration, 5.0f, 80.0f);
                ImGui::SliderFloat("Air Control##pogo", &p.air_control, 0.0f, 2.0f);
                ImGui::SliderFloat("Sprint Multiplier##pogo", &p.sprint_multiplier, 1.0f, 4.0f);
                ImGui::SliderFloat("Sprint Burst (m/s)##pogo", &p.sprint_boost, 0.0f, 20.0f);
                ImGui::SliderFloat("Gravity##pogo", &p.gravity, 5.0f, 60.0f);
                ImGui::SliderFloat("Jump Velocity##pogo", &p.jump_velocity, 5.0f, 40.0f);
                ImGui::SliderFloat("Jump Hold (s)##pogo", &p.jump_hold_time, 0.0f, 1.0f);
                ImGui::SliderFloat("Coyote Time (s)##pogo", &p.coyote_time, 0.0f, 0.5f);
            }
            if (ImGui::CollapsingHeader("Dash, Dive & Pogo")) {
                auto& p = pg.params;
                ImGui::SliderFloat("Dash Speed##pogo", &p.dash_speed, 5.0f, 50.0f);
                ImGui::SliderFloat("Dash Duration (s)##pogo", &p.dash_duration, 0.05f, 0.5f);
                ImGui::SliderFloat("Dash Exit Speed (0 = off)##pogo", &p.dash_exit_speed, 0.0f, 40.0f, "%.1f m/s");
                ImGui::SameLine();
                draw_help_marker("Caps horizontal speed when a dash ends, keeping its direction. Fixed uses 15.5 m/s, the Prototype dash's own exit speed.");
                ImGui::SliderFloat("Dive Down Speed##pogo", &p.dive_down_speed, 5.0f, 50.0f);
                ImGui::SliderFloat("Pogo Velocity##pogo", &p.pogo_velocity, 5.0f, 40.0f);
                ImGui::SliderFloat("Pogo Hold (s)##pogo", &p.pogo_hold_time, 0.0f, 0.5f);
                ImGui::SliderFloat("Hit-Stop Scale##pogo", &p.hitstop_time_scale, 0.0f, 1.0f);
                ImGui::Checkbox("Show attack slash##pogo", &pg.show_slash);
            }
            if (ImGui::CollapsingHeader("Camera & Lock-On")) {
                auto& p = pg.params;
                ImGui::SliderFloat("Mouse (deg/px)##pogo", &p.mouse_deg_per_px, 0.01f, 0.3f);
                ImGui::SliderFloat("Auto-Turn Max##pogo", &p.turn_max, 0.0f, 6.0f);
                ImGui::SliderFloat("Auto-Turn Delay (s)##pogo", &p.turn_delay, 0.0f, 1.0f);
                ImGui::SliderFloat("Auto-Pitch (deg/s)##pogo", &p.auto_pitch_speed, 0.0f, 90.0f);
                ImGui::SliderFloat("Base FOV##pogo", &p.base_fov_deg, 50.0f, 110.0f);
                ImGui::SliderFloat("Sprint FOV##pogo", &p.sprint_fov_deg, 50.0f, 120.0f);
                ImGui::SliderFloat("Arm Length (m)##pogo", &p.cam_distance, 2.0f, 12.0f);
                ImGui::SliderFloat("Lock Range (m)##pogo", &p.lock_range, 5.0f, 60.0f);
                bool tog = p.lock_toggle != 0;
                if (ImGui::Checkbox("Lock-On Toggle (off = hold)##pogo", &tog)) p.lock_toggle = tog ? 1 : 0;
            }
            ImGui::TextDisabled("Physics tick: %d Hz (prototype rate)   Pogos %d   Hits %d", pg.tick_hz, pg.pogo_total,
                                pg.hit_total);
        }

#endif
        if (app.active_ui_tab == 12) draw_wall_ride_tab(app);

        // ===================================================================
        if (app.active_ui_tab == 11) {
            auto& web = app.web;
            if (ImGui::Button(web.active ? "Leave Web Swing (I)" : "Play Web Swing (I)")) {
                app.toggle_web_mode();
                if (app.touch_controls_enabled) app.ui_open = false;
            }
            ImGui::TextWrapped("Aim high on a building. Hold Fire (RT or Swing) to cast, steer with movement and release on the rise. Tap for lift. V or F9 toggles the dynamic camera. F8 equips or stows the shooters. Aim at the moving orange van to tow.");
            ImGui::Checkbox("Dynamic swing camera", &web.camera);
            ImGui::Checkbox("Avenue traffic", &web.vehicle);
            if (web.active && ImGui::Button("Start behind the van")) {
                web.vehicle=true;
                web.reset(app.physics,{3,-1280,.05f});
                app.cam_yaw_rad=0;
                app.cam_pitch_rad=-.06f;
                app.ui_open=false;
            }
            ImGui::Checkbox("Alternate skid set", &web.female);
            if (web.active && ImGui::Button(web.enabled ? "Stow shooters" : "Equip shooters")) web.switchEquip=true;
            if (web.active) {
                char web_rst[48];
                std::snprintf(web_rst, sizeof(web_rst), "Restart (%s)##web_rst", key_short_label(app.input.bindings.quick_reset));
                if (ImGui::Button(web_rst)) app.reset_player();
            }
            if (ImGui::Button("Reset to source defaults")) web.reset_settings();
            ImGui::TextWrapped("Use Save Settings to keep changes.");
            if (ImGui::CollapsingHeader("Web Swing credits and licenses"))
                ImGui::TextWrapped("%s", WebMode::notices());
            const char* group = nullptr;
            bool open = false;
            for (const auto& c : webs::controls) {
                if (!group || std::string(group) != c.group) {
                    group = c.group;
                    open = ImGui::CollapsingHeader(group);
                }
                if (!open) continue;
                ImGui::SliderFloat(c.label, &(web.settings.*c.field), c.low, c.high, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::TextWrapped("%s", c.help);
            }
        }

        // Rope Swing (mods/rope-swing)
        // ===================================================================
        if (app.active_ui_tab == 8) {
            RopeMode& rope = app.rope;
            if (ImGui::Button(rope.active ? "Return to FPS Mode (O)" : "Enter Rope Swing Mode (O)")) {
                app.toggle_rope_mode();
                if (app.touch_controls_enabled) app.ui_open = false; // Straight into the game
            }
            if (rope.active) {
                ImGui::SameLine();
                char rst_btn[48];
                std::snprintf(rst_btn, sizeof(rst_btn), "Restart (%s)##rope_rst", key_short_label(app.input.bindings.quick_reset));
                if (ImGui::Button(rst_btn)) app.reset_player();
            }
            ImGui::TextWrapped("Hold LMB, RMB or %s (RT, LT or LB) to swing from a building ahead. Fall into the swing, let go on the way up. Jump works on the line and against walls too.",
                               key_short_label(app.input.bindings.grapple));
            if (ImGui::BeginCombo("Preset##rope", rs_preset_name(rope.preset))) {
                for (int i = 0; i < RS_PRESET_COUNT; ++i) {
                    const auto id = static_cast<rs_preset_id_t>(i);
                    if (ImGui::Selectable(rs_preset_name(id), rope.preset == id)) rope.set_preset(id);
                }
                ImGui::EndCombo();
            }
            ImGui::TextDisabled("%s", rs_preset_help(rope.preset));
            if (ImGui::Button("Reset to Relaxed##rope")) rope.set_preset(RS_PRESET_RELAXED);
            ImGui::SeparatorText("Main");
            draw_rope_settings(rope, RS_GROUP_MAIN);
            if (ImGui::CollapsingHeader("Advanced: line and anchors")) draw_rope_settings(rope, RS_GROUP_LINE);
            if (ImGui::CollapsingHeader("Advanced: air, ground and camera")) draw_rope_settings(rope, RS_GROUP_BODY);
            ImGui::SeparatorText("Character and effects");
            int rope_style = 2 - static_cast<int>(rope.body.style);
            if (ImGui::Combo("Animation##rope", &rope_style, "Full\0Calm\0Off\0")) rope.body.style = static_cast<ra_style_t>(2 - rope_style);
            ImGui::SameLine();
            draw_help_marker("Full: flips and big poses. Calm: quiet poses, no flips. Off: a simple figure. The swing itself is the same with all three.");
            ImGui::Checkbox("Show the line##rope", &rope.fx.show_line);
            ImGui::Checkbox("Dust from impacts and sliding##rope", &rope.fx.show_dust);
            ImGui::Checkbox("Show where the line will catch##rope", &rope.show_marker);
            ImGui::SliderFloat("Camera reactions##rope", &rope.fx.camera_strength, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();
            draw_help_marker("Small camera nudges when you catch, jump, land or hit a wall. 0 is off.");
            ImGui::SliderFloat("Wind lines##rope", &rope.fx.wind_lines, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();
            draw_help_marker("Thin streaks near top speed. 0 is off.");
            float rope_volume = rope.fx.sound.volume();
            if (ImGui::SliderFloat("Swing sounds##rope", &rope_volume, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp)) rope.fx.sound.set_volume(rope_volume);
            ImGui::SameLine();
            draw_help_marker("Volume of the line, wind, jump, wall and landing sounds. 0 is off.");
            ImGui::Checkbox("First person view (V)##rope", &rope.first_person);
        }

        // ===================================================================
        // Maneuver Gear (mods/maneuver-gear). While the archived Classic is running, this tab shows its settings instead
        // ===================================================================
        if (app.active_ui_tab == 10) {
            GearMode& gear = app.gear;
            if (!gear.active) gear.set_classic(false);
            const bool classic = gear.classic;
            if (classic) ImGui::TextWrapped("Maneuver Gear Classic. These are its own settings, not those of Maneuver Gear.");
            if (ImGui::Button(gear.active ? "Return to FPS Mode (M)" : "Enter Maneuver Gear Mode (M)")) {
                app.toggle_gear_mode();
                if (app.touch_controls_enabled) app.ui_open = false; // Straight into the game
            }
            if (gear.active) {
                ImGui::SameLine();
                char restart[48];
                std::snprintf(restart, sizeof(restart), "Restart (%s)##gear", key_short_label(app.input.bindings.quick_reset));
                if (ImGui::Button(restart)) app.reset_player();
            }
            if (ImGui::Button(gear.course ? "Go to the town##gear" : "Go to the obstacle course##gear")) {
                app.open_gear(!gear.course, classic);
                app.ui_open = false;
            }
            ImGui::SameLine();
            draw_help_marker("A small course for tight flying: eight platforms in order, with a clock. After a fall you go on from the last one you stood on. The Nimble preset is made for it.");
            if (ImGui::Button(gear.active && gear.dummies.on && !gear.dummies.carts && !gear.dummies.walkers ? "Stop the training dummies##gear" : "Start the training dummies##gear")) {
                app.train_gear(!(gear.active && gear.dummies.on && !gear.dummies.carts && !gear.dummies.walkers), classic);
                app.ui_open = false;
            }
            ImGui::SameLine();
            draw_help_marker(classic ? "Seven wooden training machines in the town. Each has a glowing plate on its back: fly past it and slash with X, a mouse side button, D-pad Left, L3 or the Slash button on a touch screen. The faster you fly, the harder you hit, and one fast hit is enough. Hooks hold on them. The clock runs until all are down; restart to put them up again. Your best time is kept for each preset."
                                     : "Seven wooden training machines in the town. Each has a glowing plate on its back: fly past it and slash with X (on the keyboard and on the controller, there also called Square), a mouse side button or the Slash button on a touch screen. The faster you fly, the harder you hit, and one fast hit is enough. Hooks hold on them. The clock runs until all are down; restart to put them up again. Your best time is kept for each preset.");
            if (!classic) {
                const bool rolling = gear.active && gear.dummies.carts && !gear.dummies.chase;
                if (ImGui::Button(rolling ? "Stop the moving carts##gear" : "Start the moving carts##gear")) {
                    app.train_gear(!rolling, false, true);
                    app.ui_open = false;
                }
                ImGui::SameLine();
                draw_help_marker("Six training drums on carts that roll through the streets, slow and large ones first. They never attack. One that sees you flares its lantern yellow, then turns its shield to you, more slowly than you can fly round it. When the light is green it rests: go for the glowing plate on its back. A blow on the shield rattles it for a moment. Hooks hold on the drums and go along with them. Your best time is kept for each preset, apart from the standing dummies.");
                const bool chasing = gear.active && gear.dummies.chase;
                if (ImGui::Button(chasing ? "Stop the chase by car##gear" : "Start the chase by car##gear")) {
                    app.train_gear(!chasing, false, false, false, true);
                    app.ui_open = false;
                }
                ImGui::SameLine();
                draw_help_marker("Six low carts in the slow lane, and faster cars beside them. A cart that sees you in the air flares yellow, then flees with its shield turned to you, until it tires and its light goes green. Hook a car and be towed: behind a car no cart sees you, nor for a moment after. Jump off beside a cart, lean over to it and slash the glowing plate; one clean hit is enough. Flying works too, but is harder. Automatic hooks do not hook cars. Your best time is kept for each preset, apart from the other rounds.");
                const bool stomping = gear.active && gear.dummies.walkers;
                if (ImGui::Button(stomping ? "Stop the tall walkers##gear" : "Start the tall walkers##gear")) {
                    app.train_gear(!stomping, false, false, true);
                    app.ui_open = false;
                }
                ImGui::SameLine();
                draw_help_marker("Eight big three-legged training machines that stomp through the streets, the easiest first. They never attack, and their legs only push you aside. Slash one of the glowing knees, or the plate on the back, and it goes down on its knees; the plate once more fells it. One that sees you stops, flares yellow and shows with arrows which way it will turn, then turns its shield to you, more slowly than you can fly round it. Green light: it does not turn. Hooks hold on legs and body and go along. Your best time is kept for each preset, apart from the other rounds.");
            }
            if (gear.dummies.on) {
                ImGui::Checkbox("Hit pause##gear", &gear.dummies.hit_pause);
                ImGui::SameLine();
                draw_help_marker("Time almost stops for a blink when you hit a glowing plate.");
            }
            const GearKeys gk = gear_keys(app.input.bindings.keyboard_layout);
            char auto_label[64];
            std::snprintf(auto_label, sizeof(auto_label), "Automatic hooks (%s, D-pad Right)###gear_auto", key_short_label(gk.auto_hooks));
            ImGui::TextWrapped("Left and right mouse (LT and RT) fire a hook to each side, %s or middle mouse (Y) fires both. Hold Space (RB) to reel in, Shift (%s) for gas. A cable holds until you let go of its button: let go at the right moment to fly on with the speed you have, and press again for the next hook.", key_short_label(gk.both), classic ? "LB" : "B / Circle or LB");
            if (!classic) {
                ImGui::TextWrapped("Tap a hook and let go at once for a boost upward%s, and forward while you move toward where you look. Land fast and tap or hold jump to carry your speed along the floor, or hook out of the skid. Let go in front of a wall to fly over its top. Press jump close to a wall to kick off it; with a hook out tap it, because holding it reels. Hook a vehicle to be towed behind it.",
                                   gear.touch_easy ? " (on a touch screen: tap it twice)" : "");
                ImGui::SeparatorText("Flow score##flow");
                ImGui::Checkbox("Show the flow score##flow", &gear.flow_on);
                ImGui::SameLine();
                draw_help_marker("Points for flying well, in the town and with the training machines, not on the course. Hooks, releases, tap boosts, rush jumps, wall kicks, edge launches, tows and slashes build a combo. A move you repeat is soon worth little, and faster is worth more. The bar is the time left; it runs out faster when you are slow, and then the combo falls step by step until a fresh move saves it. It never changes the flight.");
                for (int rounds = 0; rounds < 3; ++rounds)
                    ImGui::TextDisabled("%s, %s: best %d, with automatic hooks %d", mg_preset_name(gear.preset), rounds == 2 ? "chase by car" : rounds ? "training machines" : "free flight", gear.flow_best[rounds][0][gear.preset], gear.flow_best[rounds][1][gear.preset]);
                ImGui::SeparatorText("Tap boost##moves");
                draw_gear_moves(gear.moves, GM_GROUP_TAP);
                ImGui::SeparatorText("Rush##moves");
                draw_gear_moves(gear.moves, GM_GROUP_RUSH);
                ImGui::SeparatorText("Letting go##moves");
                draw_gear_moves(gear.moves, GM_GROUP_RELEASE);
                ImGui::SeparatorText("Kicking off walls##moves");
                draw_gear_moves(gear.moves, GM_GROUP_KICK);
                ImGui::SeparatorText("Training machines##moves");
                draw_gear_moves(gear.moves, GM_GROUP_SEEK);
                ImGui::SeparatorText("Vehicles##moves");
                draw_gear_moves(gear.moves, GM_GROUP_TOW);
                ImGui::SeparatorText("Camera##moves");
                draw_gear_moves(gear.moves, GM_GROUP_CAMERA);
                if (ImGui::Button("Reset these moves##moves")) gm_params_defaults(&gear.moves);
                ImGui::SeparatorText("Hooks and flight##moves");
            }
            ImGui::Checkbox(auto_label, &gear.auto_hooks);
            ImGui::SameLine();
            draw_help_marker("The hooks fire, reel and let go by themselves, with any preset. You steer, jump and use gas. Jump while moving to start; let go of the stick to stop.");
            if (gear.auto_hooks) {
                ImGui::SliderFloat("Camera steers height##gear", &gear.auto_look, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SameLine();
                draw_help_marker("Look up to climb and down to come lower. Small looks change nothing. 0 is off.");
            }
            ImGui::Checkbox("Cables pass through buildings##gear", &gear.cables_pass);
            ImGui::SameLine();
            draw_help_marker("Nothing between you and your hook ends the cable. Your body still hits walls, and a hook still needs a spot you can see. Off: a building in between ends the cable after a moment. Works with every preset.");
            ImGui::Checkbox("Hooks let go by themselves##gear", &gear.hooks_let_go);
            ImGui::SameLine();
            draw_help_marker("Off: a cable stays until you let go, so the release is yours to time. Reel past the hook and it swings you round. On: a cable you are reeling lets go once you are past its hook. Automatic hooks always let go for you. Works with every preset.");
            ImGui::SliderFloat("Hook steers momentum##gear", &gear.hook_steer, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();
            draw_help_marker("Each hook that catches bends your flight toward where you look and steer. It turns your speed and never adds any. Works with every preset. 0 is off.");
            ImGui::SliderFloat("Air control##gear", &gear.air_control, 0.0f, MG_CONTROL_MAX, "%.1fx", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();
            draw_help_marker("How strongly you steer in free flight, with no hook attached. 1.0x is the preset as it is, 0 is none. Turns you, never makes you faster. Works with every preset.");
            ImGui::SliderFloat("Air control while hooked##gear", &gear.cable_control, 0.0f, MG_CONTROL_MAX, "%.1fx", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();
            draw_help_marker("How strongly you steer while a cable holds you. 1.0x is the preset as it is, 0 is none. The hook still pulls you in. Works with every preset.");
            ImGui::SliderFloat("Hook breaks your fall##gear", &gear.fall_brake, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();
            draw_help_marker("Each hook that catches takes away this share of your falling speed: 0.5 halves it, 1 stops the fall. Speed ahead and upward stays. Not while you hold crouch to dive, and it needs 1.5 s to be back at full strength. Works with every preset. 0 is off.");
            ImGui::SliderFloat("Cable bounce##gear", &gear.cable_bounce, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();
            draw_help_marker("How springy the cables are. They stretch when they take your weight and lift you back: 0.5 is easy to feel, 1 is like a bungee. It gives back what it took and adds nothing. Works with every preset. 0 is off.");
            if (ImGui::BeginCombo("Preset##gear", mg_preset_name(gear.preset))) {
                for (const mg_preset_id_t id : {MG_PRESET_FLOW, MG_PRESET_PULSE, MG_PRESET_PENDULUM, MG_PRESET_NIMBLE, MG_PRESET_GLIDE, MG_PRESET_HEAVY, MG_PRESET_STORM, MG_PRESET_CUSTOM}) {
                    if (ImGui::Selectable(mg_preset_name(id), gear.preset == id)) gear.set_preset(id);
                }
                ImGui::EndCombo();
            }
            ImGui::TextDisabled("%s", mg_preset_help(gear.preset));
            if (ImGui::Button("Reset to Flow##gear")) gear.set_preset(MG_PRESET_FLOW);
            if (!classic) {
                if (ImGui::Button("Copy my Classic settings##gear")) gear.copy_from_classic();
                ImGui::SameLine();
                draw_help_marker("Takes over the preset, sliders and switches you saved for the earlier Maneuver Gear, which is now Maneuver Gear Classic. The moves above stay as they are, and so do your best times.");
            }
            ImGui::SeparatorText("Main##gear");
            draw_gear_settings(gear, MG_GROUP_MAIN);
            if (ImGui::CollapsingHeader("Advanced: cables and hooks##gear")) draw_gear_settings(gear, MG_GROUP_CABLE);
            if (ImGui::CollapsingHeader("Advanced: air, ground and camera##gear")) draw_gear_settings(gear, MG_GROUP_BODY);
            ImGui::SeparatorText("Character and effects##gear");
            int gear_style = 2 - static_cast<int>(gear.style);
            if (ImGui::Combo("Animation##gear", &gear_style, "Full\0Calm\0Off\0")) gear.style = static_cast<ga_style_t>(2 - gear_style);
            ImGui::SameLine();
            draw_help_marker("Full: flips and big poses. Calm: no flips. Off: a simple figure. The flight is the same with all three.");
            ImGui::Checkbox("Gas trail and dust##gear", &gear.fx.show_smoke);
            ImGui::Checkbox("Marks on the cables##gear", &gear.fx.cable_marks);
            ImGui::SameLine();
            draw_help_marker("Bands and coloured rings that are fixed to each cable. They run into the gear at your hip while it reels in, and come out while it lets cable out.");
            ImGui::SliderFloat("Camera reactions##gear", &gear.fx.camera_strength, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat("Wind lines##gear", &gear.fx.wind_lines, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            float gear_volume = gear.fx.sound.volume();
            if (ImGui::SliderFloat("Gear sounds##gear", &gear_volume, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp)) gear.fx.sound.set_volume(gear_volume);
            ImGui::Checkbox("Cue for a well-timed release##gear", &gear.release_cue);
            ImGui::SameLine();
            draw_help_marker("Two soft notes and a small flash at your hip when you let the last cable go just as it stops helping: from there you fly further than from a bit earlier or later. It changes nothing about the flight. Not with automatic hooks.");
            ImGui::Checkbox("Show where each hook would land##gear", &gear.show_markers);
            ImGui::Checkbox("First person view (V)##gear", &gear.first_person);
            ImGui::Checkbox("Easy touch controls##gear", &gear.touch_easy);
            ImGui::SameLine();
            draw_help_marker("On a touch screen a tap keeps a hook out until the next tap, and cables reel by themselves.");
        }

        // ===================================================================
        // TAB 8: Apex & Grapple (Traversal, Pathfinder Grapple, Practice & Bindings)
        // ===================================================================
        if (app.active_ui_tab == 7) {
            draw_port_attempt_notice(app, true);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.50f, 0.64f, 0.94f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.60f, 0.76f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.11f, 0.42f, 0.54f, 1.00f));
            if (ImGui::Button("Enter Apex Playground", ImVec2(auto_btn_w("Enter Apex Playground", 175.0f), 0))) app.enter_apex_playground(false);
            touch_same_line_or_wrap(auto_btn_w("Start 7-Stage Course", 175.0f));
            if (ImGui::Button("Start 7-Stage Course", ImVec2(auto_btn_w("Start 7-Stage Course", 175.0f), 0))) app.enter_apex_playground(true);
            ImGui::PopStyleColor(3);

            // Quick Zone Teleports inside the Apex Playground
            if (ImGui::TreeNode("Apex Playground Zones")) {
                auto tp_zone = [&](const TeleportPoint& tp) { app.enter_apex_zone(tp); };
                const auto& ap = app.gym.apex_playground;
                auto zone_btn = [&](const char* lbl, const TeleportPoint& tp, bool first) {
                    if (!first) touch_same_line_or_wrap(auto_btn_w(lbl, 86.0f));
                    if (touch_small_button(lbl, touch_ui)) tp_zone(tp);
                };
                zone_btn("Z1 Climb",         ap.zone1_climb_spawn,        true);
                zone_btn("Z2 Superglide",    ap.zone2_superglide_spawn,   false);
                zone_btn("Z2 Mantle Jump",   ap.zone2_mantle_jump_spawn,  false);
                zone_btn("Z3 Slide/Strafe",  ap.zone3_slide_strafe_spawn, false);
                zone_btn("Z4a Grapple Jump", ap.zone4a_grapple_jump_spawn,false);
                zone_btn("Z4b Slingshot",    ap.zone4b_slingshot_spawn,   false);
                zone_btn("Z4c Beams",        ap.zone4c_pendulum_spawn,    false);
                zone_btn("Z4d Tower",        ap.zone4d_tower_spawn,       false);
                ImGui::TreePop();
            }

            draw_slide_boost(app); // for the Apex and the grapple part below alike

            // --- Practice & Assist ---
            if (ImGui::CollapsingHeader("Practice & Assist", ImGuiTreeNodeFlags_DefaultOpen)) {
                if (!app.pilot_preset_active()) { // the Titanfall 2 tab has the Pilot HUD
                    ImGui::Checkbox("Apex Movement HUD", &app.show_apex_hud);
                    touch_same_line_or_wrap(200.0f * s);
                }
                ImGui::Checkbox("Practice Mode (History/Log/Hotkeys)", &app.apex_practice_mode);

                char slo_lbl[48];
                std::snprintf(slo_lbl, sizeof(slo_lbl), "Slow-Mo Active (%s)##apex_slo", action_key_label(app, app.input.bindings.slowmo_toggle));
                ImGui::Checkbox(slo_lbl, &app.slowmo_active);
                auto slow_btn = [&](const char* lbl, float sc_val) {
                    touch_same_line_or_wrap(auto_btn_w(lbl, 46.0f));
                    const bool cur = std::fabs(app.slowmo_scale - sc_val) < 0.01f;
                    if (cur) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.56f, 0.72f, 0.95f));
                    if (touch_small_button(lbl, touch_ui)) app.slowmo_scale = sc_val;
                    if (cur) ImGui::PopStyleColor();
                };
                slow_btn("0.25x", 0.25f);
                slow_btn("0.50x", 0.50f);
                slow_btn("0.75x", 0.75f);
                slow_btn("1.00x", 1.00f);

                ImGui::SliderFloat("Superglide Timing Assist", &app.apex_traversal_cfg.superglide_assist_ms,
                                   0.0f, 80.0f, "%.0f ms (0 = Authentic 1-Tick)");
                lesson_button(app, "superglide");
                float gj_ms = app.gr_params.grapple_jump_assist_sec * 1000.0f;
                if (ImGui::SliderFloat("Grapple Jump Assist", &gj_ms, 0.0f, 120.0f, "%.0f ms")) {
                    app.gr_params.grapple_jump_assist_sec = gj_ms * 0.001f;
                }
                bool abhop = app.qm_params.auto_bhop != 0;
                if (!app.pilot_preset_active() && ImGui::Checkbox("Auto-Bhop##apex_prac", &abhop))
                    app.set_tune({TunePart::Movement, app.qm_preset}, QMT_AUTO_BHOP, abhop ? 1.0f : 0.0f);

                char bmk_lbl[48], rst_lbl[48];
                std::snprintf(bmk_lbl, sizeof(bmk_lbl), "Save Bookmark (%s)##apex_bmk", action_key_label(app, app.input.bindings.bookmark_save));
                std::snprintf(rst_lbl, sizeof(rst_lbl), "Quick Reset (%s)##apex_rst", action_key_label(app, app.input.bindings.quick_reset));
                if (ImGui::Button(bmk_lbl)) {
                    app.apex_course.set_bookmark(app.player_char.feet_pos, app.cam_yaw_rad, app.cam_pitch_rad);
                    app.push_timing_feedback("Practice Bookmark Saved", 0.0f, SandboxApp::TimingGradeKind::Good);
                }
                touch_same_line_or_wrap(auto_btn_w("Clear Bookmark", 110.0f));
                ImGui::BeginDisabled(!app.apex_course.has_bookmark());
                if (ImGui::Button("Clear Bookmark")) app.apex_course.clear_bookmark();
                ImGui::EndDisabled();
                touch_same_line_or_wrap(auto_btn_w("Quick Reset (R)", 110.0f));
                if (ImGui::Button(rst_lbl)) app.perform_apex_quick_reset();

                if (app.apex_course.best_time_sec > 0.0f) {
                    ImGui::Text("Course PB: %.2f s", app.apex_course.best_time_sec);
                    ImGui::SameLine();
                    if (touch_small_button("Reset PB", touch_ui)) {
                        app.apex_course.best_time_sec = 0.0f;
                        app.apex_course.best_split_times_sec.clear();
                    }
                }
                if (app.apex_course.best_stim_sec > 0.0f) {
                    ImGui::Text("Course PB with Stim: %.2f s", app.apex_course.best_stim_sec);
                    ImGui::SameLine();
                    if (touch_small_button("Reset PB##stim", touch_ui)) app.apex_course.best_stim_sec = 0.0f;
                }
            }

            // --- Pathfinder Grapple ---
            const bool grapple_open = ImGui::CollapsingHeader("Pathfinder Grapple (estimate)###Pathfinder Grapple", ImGuiTreeNodeFlags_DefaultOpen);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kEstimateHelp);
            if (grapple_open) {
                if (app.pilot_preset_active()) {
                    ImGui::TextWrapped("Titanfall 2 has its own grapple. The values below are for Apex and the other movements.");
                    draw_titanfall_link(app, "Titanfall 2 Grapple", TitanfallPage::Movement);
                } else {
                    draw_grapple_switch(app);
                    draw_grapple_visuals_switch(app);
                }
                draw_scenery_only_switch(app);
                if (ImGui::BeginCombo("Grapple Preset", gr_preset_name(app.gr_preset))) {
                    for (int i = 0; i <= GR_PRESET_CUSTOM; ++i) {
                        const auto pid = static_cast<gr_preset_id_t>(i);
                        if (ImGui::Selectable(gr_preset_name(pid), app.gr_preset == pid)) {
                            app.set_gr_preset(pid);
                        }
                    }
                    ImGui::EndCombo();
                }

                auto& gp = app.gr_params;
                bool gr_edited = false;
                bool inst_cd = (gp.cooldown_scale <= 0.001f);
                if (ImGui::Checkbox("Instant Cooldown (Practice)", &inst_cd)) {
                    gp.cooldown_scale = inst_cd ? 0.0f : 1.0f;
                    app.gr_state.cooldown_remaining_sec = 0.0f;
                    gr_edited = true;
                }
                ImGui::SameLine();
                bool inst_att = gp.instant_attach != 0;
                if (ImGui::Checkbox("Instant Attach (Hitscan)", &inst_att)) {
                    gp.instant_attach = inst_att ? 1 : 0;
                    gr_edited = true;
                }
                bool hold_gr = gp.hold_to_grapple != 0;
                if (ImGui::Checkbox("Hold to Grapple (off = Toggle)", &hold_gr)) {
                    gp.hold_to_grapple = hold_gr ? 1 : 0;
                    gr_edited = true;
                }
                ImGui::SameLine();
                bool det_lurch = gp.grapple_detach_grants_lurch != 0;
                if (ImGui::Checkbox("Lurch on Raw Detach", &det_lurch)) {
                    gp.grapple_detach_grants_lurch = det_lurch ? 1 : 0;
                    gr_edited = true;
                }
                ImGui::Checkbox("3D Grapple Debug Vectors", &app.show_grapple_debug_vectors);

                gr_edited |= ImGui::SliderFloat("Max Range (m)",      &gp.max_length_m, 6.0f, 60.0f, "%.1f m");
                gr_edited |= ImGui::SliderFloat("Pull Delay (s)",     &gp.pull_delay_sec, 0.0f, 0.50f, "%.2f s");
                gr_edited |= ImGui::SliderFloat("Pull Accel",         &gp.pull_accel, 5.0f, 80.0f, "%.1f m/s^2");
                gr_edited |= ImGui::SliderFloat("Swing Pull Scale",   &gp.swing_pull_scale, 0.1f, 1.5f, "%.2f");
                gr_edited |= ImGui::SliderFloat("Steer Accel",        &gp.steer_accel, 0.0f, 60.0f, "%.1f m/s^2");
                gr_edited |= ImGui::SliderFloat("Break Angle (deg)",  &gp.break_angle_deg, 45.0f, 180.0f, "%.0f deg");
                gr_edited |= ImGui::SliderFloat("Cooldown Scale",     &gp.cooldown_scale, 0.0f, 2.0f,
                                                gp.cooldown_scale > 0.0f ? "%.2fx" : "no cooldown");
                ImGui::TextDisabled("0 = no cooldown (default), 1 = the real game's cooldown");
                if (gr_edited && app.gr_preset != GR_PRESET_CUSTOM) {
                    app.gr_preset = GR_PRESET_CUSTOM;
                }
                if (ImGui::Button("Reset Grapple Defaults")) {
                    const gr_preset_id_t base = (app.gr_preset == GR_PRESET_CUSTOM) ? GR_PRESET_APEX_PLAYGROUND : app.gr_preset;
                    app.set_gr_preset(base);
                    app.grapple_scenery_only = SandboxSettings{}.grapple_scenery_only;
                }
                ImGui::TextDisabled("Phase: %s | Rope: %.1fm | Angle: %.0f deg | 2D: %.1fm | Real game CD: %.1fs",
                                    gr_phase_name(app.gr_state.phase), app.gr_state.live_rope_len_m,
                                    app.gr_state.look_angle_deg, app.gr_state.travel_2d_m, app.gr_state.apex_cd_equiv_sec);
            }

            // --- Apex Traversal ---
            if (ImGui::CollapsingHeader("Apex Traversal (Climb / Mantle / Superglide)", ImGuiTreeNodeFlags_DefaultOpen)) {
                auto& tc = app.apex_traversal_cfg;
                ImGui::Checkbox("Traversal Enabled", &tc.enabled);
                ImGui::SameLine();
                ImGui::Checkbox("Auto-Mantle on Forward", &tc.auto_mantle_on_forward);
                if (app.ui_scroll_to == "traversal") ImGui::SetScrollHereY(0.0f);
                if (app.qm_preset == QM_PRESET_APEX_LEGENDS) {
                    int bounce = app.apex_easy_bounce ? 1 : 0;
                    if (ImGui::Combo("Wall Bounce", &bounce, "Like the game (default)\0Easy\0")) app.apex_easy_bounce = bounce == 1;
                    ImGui::TextDisabled(app.apex_easy_bounce ? "Jump next to any wall. It always pushes you off fully."
                                                             : "Jump while climbing a wall. Let go of forward for the full push.");
                    lesson_button(app, "wall-bounce");
                    if (ImGui::Checkbox("Game Climb, Mantle & Superglide", &app.apex_game_climb)) tc.game_climb = app.apex_game_climb;
                }
                ImGui::BeginDisabled(tc.game_climb);
                ImGui::SliderFloat("Max Rise (m)",            &tc.qt.max_rise, 0.5f, 6.0f, "%.2f m");
                ImGui::SliderFloat("Climb Speed (m/s)",       &tc.qt.climb_speed, 1.0f, 12.0f, "%.1f m/s");
                ImGui::SliderFloat("Mantle Pull (s)",         &tc.qt.pull_sec, 0.05f, 1.0f, "%.2f s");
                ImGui::SliderFloat("SG / Boost Window (s)",   &tc.qt.window_sec, 0.02f, 0.50f, "%.2f s");
                ImGui::SliderFloat("Superglide Speed (m/s)",  &tc.qt.glide_speed, 4.0f, 28.0f, "%.1f m/s");
                ImGui::SliderFloat("Mantle Jump Horiz (m/s)", &tc.mantle_jump_horiz_speed, 4.0f, 25.0f, "%.1f m/s");
                ImGui::SliderFloat("Mantle Jump Up (m/s)",    &tc.mantle_jump_up_speed, 2.0f, 18.0f, "%.1f m/s");
                ImGui::EndDisabled();
                ImGui::SliderFloat("Ledge Boost Speed (m/s)", &tc.qt.boost_speed, 4.0f, 25.0f, "%.1f m/s");
                ImGui::SliderFloat(tc.game_climb ? "Ledge Boost Up (m/s)###launch_z" : "Launch Z (m/s)###launch_z",
                                   &tc.qt.launch_z, 0.0f, 12.0f, "%.1f m/s");
                if (ImGui::Button("Reset Traversal Defaults")) {
                    const bool en = tc.enabled;
                    tc = ApexTraversalConfig{};
                    tc.enabled = en;
                    app.apex_game_climb = true;
                    tc.game_climb = (app.qm_preset == QM_PRESET_APEX_LEGENDS);
                }
                if (ImGui::TreeNodeEx("Advanced###apex_advanced", ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) {
                    int values = app.apex_original_values ? 1 : 0;
                    if (ImGui::Combo("Movement Values", &values, "Like the game (default)\0Original port attempt\0")) {
                        app.apex_original_values = (values == 1);
                        if (app.apex_preset_active()) app.set_qm_preset(app.apex_preset());
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::BeginTooltip();
                        ImGui::PushTextWrapPos(24.0f * ImGui::GetFontSize());
                        ImGui::TextUnformatted(kPortAttemptHelp);
                        ImGui::PopTextWrapPos();
                        ImGui::EndTooltip();
                    }
                }
            }

            // --- Bindings (Keyboard, Mouse Wheel, Controller) ---
            if (ImGui::CollapsingHeader("Bindings (Keyboard / Wheel / Controller)")) {
                auto& b = app.input.bindings;
                draw_keyboard_layout_picker(app, "bindings");
                ImGui::TextDisabled("Movement keys: %s / %s / %s / %s  |  Click any action below to rebind (Esc cancels).",
                                    key_short_label(b.move_forward), key_short_label(b.move_left),
                                    key_short_label(b.move_back), key_short_label(b.move_right));
                struct BindRow { const char* label; int id; int* scancode; };
                BindRow kb_rows[] = {
                    {"Jump",          0, &b.jump},
                    {"Crouch",        1, &b.crouch},
                    {"Crouch Alt",    2, &b.crouch_alt},
                    {"Sprint",        3, &b.sprint},
                    {"Grapple / Stim", 4, &b.grapple},
                    {"Grapple / Stim Alt", 5, &b.grapple_alt},
                    {"Ledge Boost",   6, &b.ledge_boost},
                    {"Quick Reset",   7, &b.quick_reset},
                    {"Slow-Mo",       8, &b.slowmo_toggle},
                    {"Drill / Save Bookmark", 9, &b.bookmark_save},
                };
                for (const auto& r : kb_rows) {
                    const bool listening = (app.rebind_action_id == r.id);
                    const char* kname = SDL_GetScancodeName(static_cast<SDL_Scancode>(*r.scancode));
                    char btn_lbl[64];
                    if (listening) {
                        std::snprintf(btn_lbl, sizeof(btn_lbl), "Press key...##bind_%d", r.id);
                    } else {
                        std::snprintf(btn_lbl, sizeof(btn_lbl), "%s##bind_%d", (kname && kname[0]) ? kname : "Unbound", r.id);
                    }
                    if (listening) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.48f, 0.12f, 0.95f));
                    if (ImGui::Button(btn_lbl, ImVec2(140.0f, 0.0f))) {
                        app.rebind_action_id = listening ? -1 : r.id;
                    }
                    if (listening) ImGui::PopStyleColor();
                    ImGui::SameLine();
                    ImGui::TextUnformatted(r.label);
                    if (r.id == 1 || r.id == 2) {
                        ImGui::SameLine();
                        crouch_choice(r.label, r.id == 1 ? b.crouch_toggle : b.crouch_alt_toggle, false);
                    }
                }

                ImGui::TextDisabled("%s: throw a grenade", key_short_label(ControlBindings::kThrowKey));
                if (const char* clash = b.action_on(ControlBindings::kThrowKey)) {
                    ImGui::PushTextWrapPos(0.0f);
                    ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.25f, 1.0f), "%s is also %s. Where grenades work, it throws and %s has no key; everywhere else it is %s.",
                                       key_short_label(ControlBindings::kThrowKey), clash, clash, clash);
                    ImGui::PopTextWrapPos();
                }

                ImGui::SeparatorText("Mouse Wheel & Side Buttons");
                const bool esdf = b.is_esdf();
                const char* wheel_names[] = {
                    wheel_action_name(WheelAction::None, esdf),
                    wheel_action_name(WheelAction::ForwardTapStrafe, esdf),
                    wheel_action_name(WheelAction::Jump, esdf),
                    wheel_action_name(WheelAction::Grapple, esdf),
                };
                int wu = static_cast<int>(b.wheel_up);
                if (ImGui::Combo("Mouse Wheel Up", &wu, wheel_names, static_cast<int>(WheelAction::Count))) {
                    b.wheel_up = static_cast<WheelAction>(wu);
                }
                int wd = static_cast<int>(b.wheel_down);
                if (ImGui::Combo("Mouse Wheel Down", &wd, wheel_names, static_cast<int>(WheelAction::Count))) {
                    b.wheel_down = static_cast<WheelAction>(wd);
                }
                ImGui::Checkbox("Mouse4 Grapple", &b.mouse4_grapple);
                ImGui::SameLine();
                ImGui::Checkbox("Auto-Sprint (Apex & Titanfall 2)", &b.auto_sprint_apex);

                ImGui::SeparatorText("Controller Buttons (also in Sandbox > Controller)");
                draw_pad_bindings(b);

                ImGui::Spacing();
                if (ImGui::Button("Reset Bindings to Defaults")) {
                    const KeyboardLayout cur = app.input.bindings.keyboard_layout;
                    app.input.reset_bindings();
                    app.set_keyboard_layout(cur, false);
                    app.rebind_action_id = -1;
                }
            }
        }
    }

    app.requested_ui_tab = app.linked_ui_tab;
    app.linked_ui_tab    = -1;
    ImGui::PopItemWidth();
    ImGui::End();
}

} // namespace sb
