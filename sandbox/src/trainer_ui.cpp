#include "trainer_ui.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace sb {

namespace {

static inline float safe_f(float v, float fallback = 0.0f) {
    return std::isfinite(v) ? v : fallback;
}

static inline ImU32 rgba_u32(int r, int g, int b, float a) {
    return IM_COL32(r, g, b, static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255.0f + 0.5f));
}

static bool project_world_dir_to_screen(const CameraBasis& basis, Vec3 dir_unit, float fovy_deg,
                                        float win_w, float win_h, ImVec2& out_px) {
    const float cz = dot(dir_unit, basis.forward);
    if (cz <= 0.08f) return false;
    const float aspect = win_w / std::max(1.0f, win_h);
    const float tan_y  = std::tan(0.5f * std::clamp(fovy_deg, 10.0f, 150.0f) * kDegToRad);
    const float tan_x  = std::max(1e-4f, tan_y * aspect);
    const float ndc_x  = (dot(dir_unit, basis.right) / cz) / tan_x;
    const float ndc_y  = (dot(dir_unit, basis.up)    / cz) / tan_y;
    if (!std::isfinite(ndc_x) || !std::isfinite(ndc_y)) return false;
    out_px.x = (0.5f + 0.5f * ndc_x) * win_w;
    out_px.y = (0.5f - 0.5f * ndc_y) * win_h;
    return true;
}

// ---------------------------------------------------------------------------
// Custom ImGui Chart 1: 6-Axis Skill-Profile Radar (triangle-fan for non-convex accuracy)
// ---------------------------------------------------------------------------
static void draw_skill_radar_chart(const aa_session_summary_t& sess, const aa_run_summary_t& latest, ImVec2 size) {
    static const char* kAxisLabels[AA_RADAR_SKILL_COUNT] = {
        "Static", "Dynamic", "Precise", "Reactive", "Speed Sw", "Evasive Sw"
    };

    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p0, p1, IM_COL32(15, 19, 27, 245), 6.0f);
    dl->AddRect(p0, p1, IM_COL32(76, 98, 128, 210), 6.0f);

    const float lh = ImGui::GetTextLineHeight();
    dl->AddText(ImVec2(p0.x + 10.0f, p0.y + 6.0f), IM_COL32(226, 238, 252, 255), "6-Axis Skill Profile");

    const float pad_top = lh + 18.0f;
    const float pad_bot = lh + 12.0f;
    const float pad_x   = 78.0f;
    const float avail_w = std::max(40.0f, size.x - 2.0f * pad_x);
    const float avail_h = std::max(40.0f, size.y - pad_top - pad_bot);
    const float radius  = std::max(28.0f, 0.5f * std::min(avail_w, avail_h));
    const ImVec2 center(p0.x + size.x * 0.5f, p0.y + pad_top + avail_h * 0.5f);

    auto axis_pt = [&](int idx, float norm_0_1) -> ImVec2 {
        const float ang = -0.5f * kPi + static_cast<float>(idx) * (2.0f * kPi / static_cast<float>(AA_RADAR_SKILL_COUNT));
        return ImVec2(center.x + std::cos(ang) * radius * norm_0_1,
                      center.y + std::sin(ang) * radius * norm_0_1);
    };

    // Concentric rings at 25 / 50 / 75 / 100
    for (int ring = 1; ring <= 4; ++ring) {
        const float frac = static_cast<float>(ring) * 0.25f;
        ImVec2 pts[AA_RADAR_SKILL_COUNT];
        for (int i = 0; i < AA_RADAR_SKILL_COUNT; ++i) pts[i] = axis_pt(i, frac);
        const ImU32 rc = (ring == 4) ? IM_COL32(110, 134, 166, 150) : IM_COL32(110, 134, 166, 55);
        dl->AddPolyline(pts, AA_RADAR_SKILL_COUNT, rc, ImDrawFlags_Closed, ring == 4 ? 1.3f : 1.0f);
    }

    // Radial spokes
    for (int i = 0; i < AA_RADAR_SKILL_COUNT; ++i) {
        dl->AddLine(center, axis_pt(i, 1.0f), IM_COL32(130, 152, 180, 65), 1.0f);
    }

    // Skill values (fall back to latest run's rating for its own axis if session count is 0)
    float vals[AA_RADAR_SKILL_COUNT] = {};
    for (int i = 0; i < AA_RADAR_SKILL_COUNT; ++i) {
        float v = safe_f(sess.skill_profile[i]);
        if (sess.skill_run_counts[i] == 0 && latest.valid && static_cast<int>(latest.skill) == i) {
            v = safe_f(latest.metrics.skill_rating);
        }
        vals[i] = std::clamp(v, 0.0f, 100.0f);
    }

    ImVec2 poly[AA_RADAR_SKILL_COUNT];
    for (int i = 0; i < AA_RADAR_SKILL_COUNT; ++i) {
        poly[i] = axis_pt(i, std::max(0.06f, vals[i] / 100.0f));
    }

    // Triangle fan handles any non-convex star-shaped radar polygon accurately
    const ImU32 fill_col = IM_COL32(48, 214, 240, 72);
    for (int i = 0; i < AA_RADAR_SKILL_COUNT; ++i) {
        dl->AddTriangleFilled(center, poly[i], poly[(i + 1) % AA_RADAR_SKILL_COUNT], fill_col);
    }
    dl->AddPolyline(poly, AA_RADAR_SKILL_COUNT, IM_COL32(72, 232, 255, 245), ImDrawFlags_Closed, 2.2f);
    for (int i = 0; i < AA_RADAR_SKILL_COUNT; ++i) {
        const bool is_latest = latest.valid && static_cast<int>(latest.skill) == i;
        dl->AddCircleFilled(poly[i], is_latest ? 4.8f : 3.6f,
                            is_latest ? IM_COL32(255, 216, 86, 255) : IM_COL32(110, 244, 255, 255));
    }

    // Axis labels with horizontal/vertical alignment so they stay comfortably inside the box
    for (int i = 0; i < AA_RADAR_SKILL_COUNT; ++i) {
        char lbl[32];
        if (sess.skill_run_counts[i] > 0 || (latest.valid && static_cast<int>(latest.skill) == i)) {
            std::snprintf(lbl, sizeof(lbl), "%s %.0f", kAxisLabels[i], vals[i]);
        } else {
            std::snprintf(lbl, sizeof(lbl), "%s --", kAxisLabels[i]);
        }
        const ImVec2 ts = ImGui::CalcTextSize(lbl);
        const float ang = -0.5f * kPi + static_cast<float>(i) * (2.0f * kPi / static_cast<float>(AA_RADAR_SKILL_COUNT));
        const float ca  = std::cos(ang);
        const float sa  = std::sin(ang);
        const ImVec2 tip(center.x + ca * (radius + 8.0f), center.y + sa * (radius + 8.0f));

        float tx = tip.x;
        float ty = tip.y - ts.y * 0.5f;
        if (std::fabs(ca) < 0.2f) {
            tx = tip.x - ts.x * 0.5f;
            ty = (sa < 0.0f) ? (tip.y - ts.y - 2.0f) : (tip.y + 2.0f);
        } else if (ca < 0.0f) {
            tx = tip.x - ts.x - 3.0f;
        } else {
            tx = tip.x + 3.0f;
        }
        tx = std::clamp(tx, p0.x + 6.0f, p1.x - ts.x - 6.0f);
        ty = std::clamp(ty, p0.y + lh + 6.0f, p1.y - ts.y - 4.0f);
        const ImU32 col = (latest.valid && static_cast<int>(latest.skill) == i)
            ? IM_COL32(255, 224, 120, 255) : IM_COL32(198, 214, 232, 235);
        dl->AddText(ImVec2(tx, ty), col, lbl);
    }

    ImGui::Dummy(size);
}

// ---------------------------------------------------------------------------
// Custom ImGui Chart 2: 8-Direction Overshoot / Undershoot / Error Polar Heatmap
// ---------------------------------------------------------------------------
static void draw_octant_heatmap_chart(const aa_run_metrics_t& m, ImVec2 size) {
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p0, p1, IM_COL32(15, 19, 27, 245), 6.0f);
    dl->AddRect(p0, p1, IM_COL32(76, 98, 128, 210), 6.0f);

    const float lh = ImGui::GetTextLineHeight();
    dl->AddText(ImVec2(p0.x + 10.0f, p0.y + 6.0f), IM_COL32(226, 238, 252, 255), "8-Direction Flick Bias (Octants)");

    const float pad_top = lh + 26.0f;
    const float pad_bot = lh + 32.0f;
    const float pad_x   = 82.0f;
    const float avail_w = std::max(40.0f, size.x - 2.0f * pad_x);
    const float avail_h = std::max(40.0f, size.y - pad_top - pad_bot);
    const float radius  = std::max(26.0f, 0.5f * std::min(avail_w, avail_h));
    const ImVec2 center(p0.x + size.x * 0.5f, p0.y + pad_top + avail_h * 0.5f);

    int total_oct = 0;
    float max_err = 1.5f;
    for (int o = 0; o < AA_MAX_OCTANTS; ++o) {
        total_oct += m.octant_count[o];
        max_err = std::max(max_err, safe_f(m.octant_mean_err_deg[o]));
    }

    // Background rings
    dl->AddCircle(center, radius * 0.35f, IM_COL32(110, 130, 160, 48), 32, 1.0f);
    dl->AddCircle(center, radius * 0.70f, IM_COL32(110, 130, 160, 62), 32, 1.0f);
    dl->AddCircle(center, radius,         IM_COL32(120, 144, 178, 135), 40, 1.3f);

    constexpr int kArcSteps = 8;
    const float half_step = kPi / 8.0f;
    for (int o = 0; o < AA_MAX_OCTANTS; ++o) {
        // aim_analytics octants: 0=E, 1=NE, 2=N, 3=NW, 4=W, 5=SW, 6=S, 7=SE (+CCW; screen Y is down -> negate angle)
        const float mid_ang = -static_cast<float>(o) * (kPi * 0.25f);
        const float a0 = mid_ang - half_step + 0.03f;
        const float a1 = mid_ang + half_step - 0.03f;

        const int cnt = m.octant_count[o];
        const float ov_rate = cnt > 0 ? static_cast<float>(m.octant_overshoot[o])  / static_cast<float>(cnt) : 0.0f;
        const float un_rate = cnt > 0 ? static_cast<float>(m.octant_undershoot[o]) / static_cast<float>(cnt) : 0.0f;
        const float err_deg = safe_f(m.octant_mean_err_deg[o]);

        float wedge_r = radius * 0.26f;
        ImU32 fill_c  = IM_COL32(54, 66, 84, 95);
        ImU32 edge_c  = IM_COL32(95, 114, 140, 130);
        if (cnt > 0) {
            const float mag = std::clamp(std::max(std::max(ov_rate, un_rate), err_deg / std::max(0.5f, max_err)), 0.22f, 1.0f);
            wedge_r = radius * (0.28f + 0.70f * mag);
            if (ov_rate >= un_rate && ov_rate >= 0.25f) {
                const float t = std::clamp(ov_rate, 0.25f, 1.0f);
                fill_c = rgba_u32(246, static_cast<int>(150 - 80 * t), 68, 0.45f + 0.40f * t);
                edge_c = IM_COL32(255, 118, 84, 240);
            } else if (un_rate > ov_rate && un_rate >= 0.25f) {
                const float t = std::clamp(un_rate, 0.25f, 1.0f);
                fill_c = rgba_u32(66, static_cast<int>(158 + 30 * t), 248, 0.45f + 0.40f * t);
                edge_c = IM_COL32(102, 198, 255, 240);
            } else {
                fill_c = IM_COL32(52, 204, 146, 155);
                edge_c = IM_COL32(94, 242, 184, 230);
            }
        }

        // Draw polar wedge as triangle fan
        ImVec2 arc[kArcSteps + 1];
        for (int s = 0; s <= kArcSteps; ++s) {
            const float a = a0 + (a1 - a0) * (static_cast<float>(s) / static_cast<float>(kArcSteps));
            arc[s] = ImVec2(center.x + std::cos(a) * wedge_r, center.y + std::sin(a) * wedge_r);
        }
        for (int s = 0; s < kArcSteps; ++s) {
            dl->AddTriangleFilled(center, arc[s], arc[s + 1], fill_c);
        }
        dl->AddLine(center, arc[0], edge_c, 1.1f);
        dl->AddLine(center, arc[kArcSteps], edge_c, 1.1f);
        dl->AddPolyline(arc, kArcSteps + 1, edge_c, ImDrawFlags_None, 1.5f);

        // Direction label outside outer circle with directional alignment so labels never touch wedges or legend
        const char* oname = aa_octant_name(o);
        const ImVec2 ts = ImGui::CalcTextSize(oname);
        const float ca = std::cos(mid_ang);
        const float sa = std::sin(mid_ang);
        const ImVec2 tip(center.x + ca * (radius + 7.0f), center.y + sa * (radius + 7.0f));
        float lx = tip.x;
        float ly = tip.y - ts.y * 0.5f;
        if (std::fabs(ca) < 0.25f) {
            lx = tip.x - ts.x * 0.5f;
            ly = (sa < 0.0f) ? (tip.y - ts.y - 1.0f) : (tip.y + 1.0f);
        } else if (ca < 0.0f) {
            lx = tip.x - ts.x - 2.0f;
        } else {
            lx = tip.x + 2.0f;
        }
        dl->AddText(ImVec2(std::clamp(lx, p0.x + 6.0f, p1.x - ts.x - 6.0f),
                           std::clamp(ly, p0.y + lh + 6.0f, p1.y - lh - 10.0f)),
                    IM_COL32(198, 214, 232, 230), oname);
    }

    if (total_oct == 0) {
        const char* msg = "No flick octant samples yet";
        const ImVec2 ts = ImGui::CalcTextSize(msg);
        dl->AddText(ImVec2(center.x - ts.x * 0.5f, center.y - ts.y * 0.5f), IM_COL32(160, 178, 200, 210), msg);
    }

    // Bottom legend
    const float ly = p1.y - lh - 4.0f;
    float lx = p0.x + 10.0f;
    auto legend_item = [&](ImU32 col, const char* txt) {
        dl->AddRectFilled(ImVec2(lx, ly + 3.0f), ImVec2(lx + 9.0f, ly + 12.0f), col, 2.0f);
        lx += 13.0f;
        dl->AddText(ImVec2(lx, ly), IM_COL32(182, 198, 218, 225), txt);
        lx += ImGui::CalcTextSize(txt).x + 12.0f;
    };
    legend_item(IM_COL32(246, 98, 72, 235),  "Overshoot");
    legend_item(IM_COL32(78, 178, 250, 235), "Undershoot");
    legend_item(IM_COL32(62, 218, 156, 235), "Clean");

    ImGui::Dummy(size);
}

// ---------------------------------------------------------------------------
// Custom ImGui Chart 3: Tracking Error Over Time
// ---------------------------------------------------------------------------
static void draw_tracking_timeline_chart(const aa_run_metrics_t& m, ImVec2 size) {
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p0, p1, IM_COL32(15, 19, 27, 245), 6.0f);
    dl->AddRect(p0, p1, IM_COL32(76, 98, 128, 210), 6.0f);

    const float lh = ImGui::GetTextLineHeight();
    dl->AddText(ImVec2(p0.x + 10.0f, p0.y + 6.0f), IM_COL32(226, 238, 252, 255), "Tracking Error Over Time (deg)");

    char rms_lbl[48];
    std::snprintf(rms_lbl, sizeof(rms_lbl), "RMS %.2f deg", safe_f(m.rms_error_deg));
    const ImVec2 rms_sz = ImGui::CalcTextSize(rms_lbl);
    dl->AddText(ImVec2(p1.x - rms_sz.x - 10.0f, p0.y + 6.0f), IM_COL32(255, 206, 98, 240), rms_lbl);

    const ImVec2 g0(p0.x + 42.0f, p0.y + lh + 14.0f);
    const ImVec2 g1(p1.x - 12.0f, p1.y - lh - 10.0f);
    const float gw = std::max(20.0f, g1.x - g0.x);
    const float gh = std::max(20.0f, g1.y - g0.y);

    dl->AddRectFilled(g0, g1, IM_COL32(11, 14, 20, 230), 3.0f);
    dl->AddRect(g0, g1, IM_COL32(64, 82, 108, 140), 3.0f);

    const int n = std::clamp(m.timeline_count, 0, AA_TIMELINE_BUCKETS);
    if (n < 2) {
        const char* msg = "Not enough timeline samples";
        const ImVec2 ts = ImGui::CalcTextSize(msg);
        dl->AddText(ImVec2(g0.x + (gw - ts.x) * 0.5f, g0.y + (gh - ts.y) * 0.5f),
                    IM_COL32(150, 168, 192, 210), msg);
        ImGui::Dummy(size);
        return;
    }

    float max_y = std::max(1.0f, safe_f(m.rms_error_deg) * 1.4f);
    for (int i = 0; i < n; ++i) {
        max_y = std::max(max_y, safe_f(m.tracking_err_timeline[i]));
    }
    max_y = std::ceil(max_y * 2.0f) * 0.5f;

    // Horizontal gridlines & Y ticks
    for (int k = 0; k <= 2; ++k) {
        const float frac = static_cast<float>(k) * 0.5f;
        const float yy   = g1.y - frac * gh;
        dl->AddLine(ImVec2(g0.x, yy), ImVec2(g1.x, yy), IM_COL32(255, 255, 255, k == 0 ? 45 : 24));
        char ylbl[16];
        std::snprintf(ylbl, sizeof(ylbl), "%.1f", max_y * frac);
        const ImVec2 ysz = ImGui::CalcTextSize(ylbl);
        dl->AddText(ImVec2(g0.x - ysz.x - 5.0f, yy - ysz.y * 0.5f), IM_COL32(155, 174, 198, 220), ylbl);
    }

    // Filled area under curve + polyline
    std::vector<ImVec2> pts(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(n - 1);
        const float v = std::clamp(safe_f(m.tracking_err_timeline[i]) / max_y, 0.0f, 1.0f);
        pts[static_cast<size_t>(i)] = ImVec2(g0.x + u * gw, g1.y - v * gh);
    }
    for (int i = 0; i + 1 < n; ++i) {
        const ImVec2 a = pts[static_cast<size_t>(i)];
        const ImVec2 b = pts[static_cast<size_t>(i + 1)];
        dl->AddQuadFilled(a, b, ImVec2(b.x, g1.y), ImVec2(a.x, g1.y), IM_COL32(64, 196, 248, 48));
    }
    dl->AddPolyline(pts.data(), n, IM_COL32(74, 218, 255, 245), ImDrawFlags_None, 2.0f);

    // Mean RMS reference line
    const float rms_frac = std::clamp(safe_f(m.rms_error_deg) / max_y, 0.0f, 1.0f);
    const float rms_y = g1.y - rms_frac * gh;
    dl->AddLine(ImVec2(g0.x, rms_y), ImVec2(g1.x, rms_y), IM_COL32(255, 196, 74, 190), 1.4f);

    // X-axis start/end labels
    dl->AddText(ImVec2(g0.x, g1.y + 3.0f), IM_COL32(150, 170, 195, 210), "0s");
    char end_lbl[24];
    std::snprintf(end_lbl, sizeof(end_lbl), "%.0fs", std::max(1.0f, safe_f(m.duration_s)));
    const ImVec2 esz = ImGui::CalcTextSize(end_lbl);
    dl->AddText(ImVec2(g1.x - esz.x, g1.y + 3.0f), IM_COL32(150, 170, 195, 210), end_lbl);

    ImGui::Dummy(size);
}

// ---------------------------------------------------------------------------
// Custom ImGui Chart 4: Worst-Engagement Crosshair vs Target Path Replay
// ---------------------------------------------------------------------------
struct ReplayUiState {
    float cur_t   = 0.0f;
    bool  playing = true;
    int   speed_i = 1; // 0=0.25x, 1=0.5x, 2=1.0x
    int   last_pt_count = -1;
    float last_severity = -1.0f;
};
static ReplayUiState g_replay_ui{};

static void draw_worst_replay_widget(const aa_replay_t& rep, ImVec2 plot_size) {
    static const float kSpeeds[3] = {0.25f, 0.50f, 1.00f};
    static const char* kSpeedLabels[3] = {"0.25x", "0.5x", "1.0x"};

    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + plot_size.x, p0.y + plot_size.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p0, p1, IM_COL32(15, 19, 27, 245), 6.0f);
    dl->AddRect(p0, p1, IM_COL32(76, 98, 128, 210), 6.0f);

    const float lh = ImGui::GetTextLineHeight();
    dl->AddText(ImVec2(p0.x + 10.0f, p0.y + 6.0f), IM_COL32(226, 238, 252, 255), "Worst Engagement Replay");

    if (!rep.valid || rep.count < 2) {
        const char* msg = "Complete a run to record engagement path replay";
        const ImVec2 ts = ImGui::CalcTextSize(msg);
        dl->AddText(ImVec2(p0.x + (plot_size.x - ts.x) * 0.5f, p0.y + (plot_size.y - ts.y) * 0.5f),
                    IM_COL32(150, 168, 192, 210), msg);
        ImGui::Dummy(plot_size);
        return;
    }

    const int n = std::clamp(rep.count, 2, AA_MAX_REPLAY_POINTS);
    const float max_t = std::max(0.05f, safe_f(rep.points[n - 1].rel_t, 0.5f));
    if (g_replay_ui.last_pt_count != n || std::fabs(g_replay_ui.last_severity - rep.severity) > 1e-3f) {
        g_replay_ui.last_pt_count = n;
        g_replay_ui.last_severity = rep.severity;
        g_replay_ui.cur_t = max_t * 0.88f; // Show almost the full arc immediately on first open / screenshots
    }
    if (g_replay_ui.playing) {
        const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);
        g_replay_ui.cur_t += dt * kSpeeds[std::clamp(g_replay_ui.speed_i, 0, 2)];
        if (g_replay_ui.cur_t > max_t + 0.15f) g_replay_ui.cur_t = 0.0f;
    }
    const float play_t = std::clamp(g_replay_ui.cur_t, 0.0f, max_t);

    char stat[64];
    std::snprintf(stat, sizeof(stat), "%s | Acq %.0fms | Ov %.1f deg",
                  aa_octant_name(rep.octant), safe_f(rep.acquire_ms), safe_f(rep.overshoot_deg));
    const ImVec2 ssz = ImGui::CalcTextSize(stat);
    dl->AddText(ImVec2(p1.x - ssz.x - 10.0f, p0.y + 6.0f), IM_COL32(255, 196, 118, 235), stat);

    const ImVec2 g0(p0.x + 10.0f, p0.y + lh + 12.0f);
    const ImVec2 g1(p1.x - 10.0f, p1.y - lh - 10.0f);
    const float gw = std::max(24.0f, g1.x - g0.x);
    const float gh = std::max(24.0f, g1.y - g0.y);
    dl->AddRectFilled(g0, g1, IM_COL32(11, 14, 20, 235), 3.0f);
    dl->AddRect(g0, g1, IM_COL32(64, 82, 108, 140), 3.0f);

    // Compute isotropic angular bounds covering both aim & target paths + target radius
    float min_x =  1e9f, max_x = -1e9f;
    float min_y =  1e9f, max_y = -1e9f;
    for (int i = 0; i < n; ++i) {
        const auto& pt = rep.points[i];
        const float r = 0.5f * std::max(0.5f, safe_f(pt.tgt_size_deg, 2.0f));
        min_x = std::min({min_x, safe_f(pt.aim_yaw_deg), safe_f(pt.tgt_yaw_deg) - r});
        max_x = std::max({max_x, safe_f(pt.aim_yaw_deg), safe_f(pt.tgt_yaw_deg) + r});
        min_y = std::min({min_y, safe_f(pt.aim_pitch_deg), safe_f(pt.tgt_pitch_deg) - r});
        max_y = std::max({max_y, safe_f(pt.aim_pitch_deg), safe_f(pt.tgt_pitch_deg) + r});
    }
    const float cx_deg = 0.5f * (min_x + max_x);
    const float cy_deg = 0.5f * (min_y + max_y);
    const float span_x = std::max(4.0f, (max_x - min_x) * 1.24f);
    const float span_y = std::max(3.0f, (max_y - min_y) * 1.24f);
    const float px_per_deg = std::min(gw / span_x, gh / span_y);
    const ImVec2 mid(g0.x + gw * 0.5f, g0.y + gh * 0.5f);

    auto to_px = [&](float yaw_deg, float pitch_deg) -> ImVec2 {
        return ImVec2(mid.x + (yaw_deg - cx_deg) * px_per_deg,
                      mid.y - (pitch_deg - cy_deg) * px_per_deg);
    };

    dl->PushClipRect(g0, g1, true);
    // Subtle cross grid at bounding center
    dl->AddLine(ImVec2(g0.x, mid.y), ImVec2(g1.x, mid.y), IM_COL32(255, 255, 255, 20));
    dl->AddLine(ImVec2(mid.x, g0.y), ImVec2(mid.x, g1.y), IM_COL32(255, 255, 255, 20));

    // Full preview ghost paths
    std::vector<ImVec2> aim_all(static_cast<size_t>(n));
    std::vector<ImVec2> tgt_all(static_cast<size_t>(n));
    int cur_idx = 0;
    for (int i = 0; i < n; ++i) {
        aim_all[static_cast<size_t>(i)] = to_px(safe_f(rep.points[i].aim_yaw_deg), safe_f(rep.points[i].aim_pitch_deg));
        tgt_all[static_cast<size_t>(i)] = to_px(safe_f(rep.points[i].tgt_yaw_deg), safe_f(rep.points[i].tgt_pitch_deg));
        if (rep.points[i].rel_t <= play_t) cur_idx = i;
    }
    dl->AddPolyline(tgt_all.data(), n, IM_COL32(255, 168, 66, 65),  ImDrawFlags_None, 1.5f);
    dl->AddPolyline(aim_all.data(), n, IM_COL32(72, 224, 255, 70),  ImDrawFlags_None, 1.4f);

    // Active paths up to play_t
    if (cur_idx >= 1) {
        dl->AddPolyline(tgt_all.data(), cur_idx + 1, IM_COL32(255, 178, 72, 220), ImDrawFlags_None, 2.0f);
        dl->AddPolyline(aim_all.data(), cur_idx + 1, IM_COL32(78, 232, 255, 245), ImDrawFlags_None, 2.2f);
    }

    // Shot markers up to play_t
    for (int i = 0; i <= cur_idx; ++i) {
        if (!rep.points[i].shot_fired) continue;
        const ImVec2 sp = aim_all[static_cast<size_t>(i)];
        if (rep.points[i].shot_hit) {
            dl->AddCircleFilled(sp, 4.5f, IM_COL32(255, 224, 72, 255));
            dl->AddCircle(sp, 7.0f, IM_COL32(255, 245, 160, 220), 14, 1.5f);
        } else {
            dl->AddLine(ImVec2(sp.x - 5.0f, sp.y - 5.0f), ImVec2(sp.x + 5.0f, sp.y + 5.0f), IM_COL32(255, 84, 84, 250), 2.2f);
            dl->AddLine(ImVec2(sp.x + 5.0f, sp.y - 5.0f), ImVec2(sp.x - 5.0f, sp.y + 5.0f), IM_COL32(255, 84, 84, 250), 2.2f);
        }
    }

    // Current interpolated target circle + crosshair dot
    const auto& cur_pt = rep.points[cur_idx];
    const ImVec2 tgt_p = tgt_all[static_cast<size_t>(cur_idx)];
    const ImVec2 aim_p = aim_all[static_cast<size_t>(cur_idx)];
    const float tgt_r  = std::max(5.0f, 0.5f * safe_f(cur_pt.tgt_size_deg, 2.0f) * px_per_deg);
    dl->AddCircleFilled(tgt_p, tgt_r, IM_COL32(255, 152, 54, 62), 28);
    dl->AddCircle(tgt_p, tgt_r, IM_COL32(255, 184, 78, 240), 28, 1.8f);

    // Crosshair marker
    dl->AddCircleFilled(aim_p, 3.6f, IM_COL32(255, 255, 255, 255));
    dl->AddCircle(aim_p, 6.2f, IM_COL32(72, 236, 255, 240), 16, 1.6f);
    dl->PopClipRect();

    // Legend along bottom
    const float ly = p1.y - lh - 3.0f;
    dl->AddText(ImVec2(p0.x + 10.0f, ly), IM_COL32(102, 232, 255, 230), "Cyan: Aim");
    dl->AddText(ImVec2(p0.x + 86.0f, ly), IM_COL32(255, 184, 86, 230),  "Amber: Target");
    dl->AddText(ImVec2(p0.x + 188.0f, ly), IM_COL32(255, 96, 96, 230),  "X: Miss");
    dl->AddText(ImVec2(p0.x + 246.0f, ly), IM_COL32(255, 226, 92, 230), "O: Hit");

    ImGui::Dummy(plot_size);

    // Compact playback controls right below the plot
    if (ImGui::SmallButton(g_replay_ui.playing ? "Pause##rep" : "Play##rep")) {
        g_replay_ui.playing = !g_replay_ui.playing;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(kSpeedLabels[std::clamp(g_replay_ui.speed_i, 0, 2)])) {
        g_replay_ui.speed_i = (g_replay_ui.speed_i + 1) % 3;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::max(80.0f, plot_size.x - 118.0f));
    float scrub = play_t;
    if (ImGui::SliderFloat("##rep_scrub", &scrub, 0.0f, max_t, "%.2f s")) {
        g_replay_ui.cur_t   = scrub;
        g_replay_ui.playing = false;
    }
}

// ---------------------------------------------------------------------------
// Sparkline card helper for Trends panel
// ---------------------------------------------------------------------------
static void draw_sparkline_card(const char* title, const char* unit, const std::vector<float>& vals,
                                ImU32 line_col, bool lower_is_better, ImVec2 size) {
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(p0, p1, IM_COL32(15, 19, 27, 245), 6.0f);
    dl->AddRect(p0, p1, IM_COL32(72, 92, 120, 200), 6.0f);

    const float lh = ImGui::GetTextLineHeight();
    dl->AddText(ImVec2(p0.x + 10.0f, p0.y + 6.0f), IM_COL32(215, 228, 244, 250), title);

    if (vals.empty()) {
        dl->AddText(ImVec2(p0.x + 10.0f, p0.y + lh + 18.0f), IM_COL32(145, 162, 184, 200), "No samples yet");
        ImGui::Dummy(size);
        return;
    }

    const float latest = safe_f(vals.back());
    char cur_str[48];
    std::snprintf(cur_str, sizeof(cur_str), "%.1f%s", latest, unit);
    const ImVec2 csz = ImGui::CalcTextSize(cur_str);
    dl->AddText(ImVec2(p1.x - csz.x - 10.0f, p0.y + 6.0f), line_col, cur_str);

    const ImVec2 g0(p0.x + 10.0f, p0.y + lh + 12.0f);
    const ImVec2 g1(p1.x - 10.0f, p1.y - lh - 8.0f);
    const float gw = std::max(20.0f, g1.x - g0.x);
    const float gh = std::max(18.0f, g1.y - g0.y);
    dl->AddRectFilled(g0, g1, IM_COL32(10, 13, 19, 225), 3.0f);

    float vmin = vals[0], vmax = vals[0];
    for (float v : vals) {
        const float sv = safe_f(v);
        vmin = std::min(vmin, sv);
        vmax = std::max(vmax, sv);
    }
    const float pad = std::max(1.0f, (vmax - vmin) * 0.18f);
    const float lo  = vmin - pad;
    const float hi  = vmax + pad;
    const float rng = std::max(1e-3f, hi - lo);

    const int n = static_cast<int>(vals.size());
    std::vector<ImVec2> pts(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const float u = (n == 1) ? 0.5f : static_cast<float>(i) / static_cast<float>(n - 1);
        const float v = std::clamp((safe_f(vals[static_cast<size_t>(i)]) - lo) / rng, 0.0f, 1.0f);
        pts[static_cast<size_t>(i)] = ImVec2(g0.x + u * gw, g1.y - v * gh);
    }
    if (n >= 2) {
        dl->AddPolyline(pts.data(), n, line_col, ImDrawFlags_None, 2.0f);
    }
    for (int i = 0; i < n; ++i) {
        dl->AddCircleFilled(pts[static_cast<size_t>(i)], i == n - 1 ? 3.8f : 2.4f, line_col);
    }

    char range_str[64];
    std::snprintf(range_str, sizeof(range_str), "Min %.1f  |  Max %.1f (%d runs)", vmin, vmax, n);
    dl->AddText(ImVec2(p0.x + 10.0f, p1.y - lh - 3.0f), IM_COL32(148, 166, 190, 215), range_str);

    if (n >= 2) {
        const float delta = safe_f(vals.back()) - safe_f(vals.front());
        const bool good = lower_is_better ? (delta <= 0.0f) : (delta >= 0.0f);
        char dstr[32];
        std::snprintf(dstr, sizeof(dstr), "%+.1f%s", delta, unit);
        const ImVec2 dsz = ImGui::CalcTextSize(dstr);
        dl->AddText(ImVec2(p1.x - dsz.x - 10.0f, p1.y - lh - 3.0f),
                    good ? IM_COL32(92, 236, 152, 235) : IM_COL32(252, 122, 98, 235), dstr);
    }

    ImGui::Dummy(size);
}

// ---------------------------------------------------------------------------
// Live Overlay: Fading Crosshair Trail + Minimal Live Metric Strip
// ---------------------------------------------------------------------------
static void draw_trainer_live_overlay(const SandboxApp& app, int win_w, int win_h) {
    if (!app.adv_trainer.active() || app.fpv_mode || !app.show_hud) return;

    const bool any_panel = app.ui_open || app.adv_report_open || app.adv_trends_open;
    ImDrawList* dl = any_panel ? ImGui::GetBackgroundDrawList() : ImGui::GetForegroundDrawList();
    const float w = static_cast<float>(win_w);
    const float h = static_cast<float>(win_h);

    // 1. Fading Crosshair Trail (world-angular projected onto current camera screen plane)
    if (app.adv_trainer.show_crosshair_trail) {
        const auto& trail = app.adv_trainer.crosshair_trail();
        if (trail.size() >= 2) {
            const CameraBasis basis = camera_basis_from_yaw_pitch(app.cam_yaw_rad, app.cam_pitch_rad);
            ImVec2 prev_px{};
            bool have_prev = false;
            for (size_t i = 0; i < trail.size(); ++i) {
                const auto& sp = trail[i];
                const Vec3 dir = app.adv_trainer.dir_from_angles(sp.yaw_deg, sp.pitch_deg);
                ImVec2 px{};
                if (!project_world_dir_to_screen(basis, dir, app.current_world_fovy, w, h, px)) {
                    have_prev = false;
                    continue;
                }
                if (have_prev) {
                    const float fade = std::clamp(1.0f - sp.age_s / 0.55f, 0.0f, 1.0f);
                    const int r = static_cast<int>(54.0f  + 118.0f * (1.0f - fade));
                    const int g = static_cast<int>(232.0f * fade + 92.0f * (1.0f - fade));
                    const int b = 255;
                    const float alpha = 0.85f * fade * fade;
                    const float thick = 1.4f + 2.2f * fade;
                    dl->AddLine(prev_px, px, rgba_u32(r, g, b, alpha), thick);
                }
                prev_px = px;
                have_prev = true;
            }
        }
    }

    // 2. Minimal Live Metric Strip (centered top, clear of top-left HUD & touch pills)
    if (app.adv_trainer.show_live_strip) {
        const auto& cfg = app.adv_trainer.config();
        const auto& m   = app.adv_trainer.live_metrics();
        char l1[192];
        char l2[192];
        char rout[32] = "";
        if (app.adv_trainer.routine_active() && app.adv_trainer.routine_count() > 0) {
            std::snprintf(rout, sizeof(rout), " [Routine %d/%d]",
                          app.adv_trainer.routine_index() + 1, app.adv_trainer.routine_count());
        }

        if (app.adv_trainer.phase() == AdvPhase::Countdown) {
            std::snprintf(l1, sizeof(l1), "TRAINER: %s (%s)%s  |  Starts in %.1f s",
                          adv_scenario_name(cfg.scenario), adv_difficulty_name(cfg.difficulty),
                          rout, app.adv_trainer.countdown_left());
        } else if (cfg.adaptive_difficulty) {
            std::snprintf(l1, sizeof(l1), "TRAINER: %s (Adaptive %.2fx)%s  |  %4.1f s",
                          adv_scenario_name(cfg.scenario), app.adv_trainer.adaptive_diff_level(),
                          rout, app.adv_trainer.time_left());
        } else {
            std::snprintf(l1, sizeof(l1), "TRAINER: %s (%s)%s  |  %4.1f s",
                          adv_scenario_name(cfg.scenario), adv_difficulty_name(cfg.difficulty),
                          rout, app.adv_trainer.time_left());
        }

        const bool is_track = adv_scenario_is_tracking(cfg.scenario);
        if (cfg.scenario == AdvScenarioId::BrushStroke) {
            std::snprintf(l2, sizeof(l2), "On-Target %5.1f%%  |  Streak %.1f s (best %.1f)  |  RMS %.2f deg  |  Score %d",
                          safe_f(m.time_on_target_pct), app.adv_trainer.brush_streak_s(),
                          app.adv_trainer.brush_best_streak_s(), safe_f(m.rms_error_deg),
                          app.adv_trainer.live_score());
        } else if (is_track) {
            std::snprintf(l2, sizeof(l2), "On-Target %5.1f%%  |  RMS %.2f deg  |  Smooth %.0f  |  Score %d",
                          safe_f(m.time_on_target_pct), safe_f(m.rms_error_deg),
                          safe_f(m.smoothness_score), app.adv_trainer.live_score());
        } else if (cfg.scenario == AdvScenarioId::MovementAiming) {
            std::snprintf(l2, sizeof(l2), "Kills %d  |  Acc %5.1f%% (Move %.0f%%)  |  TTK %.0f ms  |  Score %d",
                          m.kills, safe_f(m.accuracy_pct), safe_f(m.acc_moving_pct),
                          safe_f(m.ttk_ms), app.adv_trainer.live_score());
        } else {
            std::snprintf(l2, sizeof(l2), "Kills %d  |  Acc %5.1f%%  |  TTK %.0f ms  |  TP %.1f bps  |  Score %d",
                          m.kills, safe_f(m.accuracy_pct), safe_f(m.ttk_ms),
                          safe_f(m.fitts_throughput_bps), app.adv_trainer.live_score());
        }

        const float sc = std::max(1.0f, app.ui_layout_scale);
        const float lh = ImGui::GetTextLineHeight();
        const float bw = std::min(w - 28.0f, std::max(ImGui::CalcTextSize(l1).x, ImGui::CalcTextSize(l2).x) + 28.0f);
        const bool touch_center_status = app.touch_controls_enabled && app.hud_expanded &&
                                         app.touch.active_preset() != TC_PRESET_FPS_TWO_THUMB;
        const float y0 = app.touch_controls_enabled
            ? (app.touch.top_pills_bottom_y() + (touch_center_status ? (lh + 24.0f * sc) : (8.0f * sc)))
            : (app.hud_expanded ? 76.0f : 14.0f);
        const ImVec2 p0((w - bw) * 0.5f, y0);
        const ImVec2 p1(p0.x + bw, y0 + lh * 2.0f + 24.0f);

        dl->AddRectFilled(p0, p1, IM_COL32(14, 16, 28, 218), 6.0f);
        dl->AddRect(p0, p1, IM_COL32(72, 204, 245, 205), 6.0f, 0, 1.5f);
        dl->PushClipRect(p0, p1, true);
        dl->AddText(ImVec2(p0.x + 14.0f, p0.y + 7.0f), IM_COL32(236, 246, 255, 255), l1);
        dl->AddText(ImVec2(p0.x + 14.0f, p0.y + 11.0f + lh), IM_COL32(148, 224, 252, 240), l2);
        dl->PopClipRect();

        const float frac = app.adv_trainer.phase() == AdvPhase::Running
            ? std::clamp(app.adv_trainer.time_left() / std::max(1.0f, cfg.duration_s), 0.0f, 1.0f) : 1.0f;
        dl->AddRectFilled(ImVec2(p0.x + 6.0f, p1.y - 5.0f),
                          ImVec2(p0.x + 6.0f + (bw - 12.0f) * frac, p1.y - 2.0f),
                          IM_COL32(92, 214, 255, 235), 1.5f);
    }
}

// ---------------------------------------------------------------------------
// Post-Run Report Window
// ---------------------------------------------------------------------------
static void draw_trainer_report_window(SandboxApp& app, int win_w, int win_h) {
    if (!app.adv_report_open) return;

    const float sc = std::max(1.0f, app.ui_layout_scale);
    const bool compact = app.mobile_ui_mode || win_w < static_cast<int>(820.0f * sc);
    const float ww = std::min(static_cast<float>(win_w) - 24.0f, compact ? (680.0f * sc) : 1020.0f);
    const float wh = std::min(static_cast<float>(win_h) - 24.0f, compact ? (640.0f * sc) : 668.0f);

    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(win_w) * 0.5f, static_cast<float>(win_h) * 0.5f),
                            ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ww, wh), ImGuiCond_Appearing);
    ImGui::SetNextWindowBgAlpha(0.96f);

    if (!ImGui::Begin("Advanced Aim Trainer - Post-Run Report", &app.adv_report_open,
                      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        return;
    }

    const aa_run_summary_t& sum = app.adv_trainer.last_summary();
    if (!sum.valid) {
        ImGui::TextWrapped("No completed runs recorded yet. Start a scenario from the Trainer tab or click Seed Demo History to preview all charts.");
        if (ImGui::Button("Seed Demo History")) {
            aa_session_init(&app.adv_trainer.session());
            app.adv_trainer.seed_demo_history();
        }
        ImGui::SameLine();
        if (ImGui::Button("Close")) app.adv_report_open = false;
        ImGui::End();
        return;
    }

    const aa_run_metrics_t& m = sum.metrics;
    aa_session_summary_t sess_sum{};
    aa_session_summarize(&app.adv_trainer.session(), &sess_sum);

    // --- Header Bar ---
    ImGui::TextColored(ImVec4(0.38f, 0.88f, 1.0f, 1.0f), "%s", sum.settings.scenario_name[0] ? sum.settings.scenario_name : aa_skill_name(sum.skill));
    ImGui::SameLine();
    ImGui::TextDisabled("| %s (%.2fx) | Tag: %s | %s / %s",
                        sum.settings.difficulty_name[0] ? sum.settings.difficulty_name : "Standard",
                        safe_f(sum.difficulty_level, 1.0f),
                        sum.settings.tag[0] ? sum.settings.tag : "Default",
                        sum.settings.weapon[0] ? sum.settings.weapon : "-",
                        aa_device_name(sum.dominant_device));

    ImGui::Text("Score: %d", sum.score);
    ImGui::SameLine(0.0f, 18.0f);
    ImGui::TextColored(ImVec4(0.45f, 0.96f, 0.65f, 1.0f), "Skill Rating: %.0f / 100", safe_f(m.skill_rating));
    const int pb = app.adv_trainer.personal_best(adv_scenario_for_summary(sum));
    if (pb >= 0) {
        ImGui::SameLine(0.0f, 18.0f);
        if (sum.score >= pb && sum.score > 0) {
            ImGui::TextColored(ImVec4(1.0f, 0.86f, 0.28f, 1.0f), "PERSONAL BEST!");
        } else {
            ImGui::TextDisabled("PB: %d", pb);
        }
    }

    // Action buttons row
    if (ImGui::Button("Play Again")) app.start_adv_trainer();
    ImGui::SameLine();
    if (app.adv_trainer.has_next_routine_step()) {
        if (ImGui::Button("Next Routine Step")) app.advance_adv_auto_routine();
        ImGui::SameLine();
    }
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.24f, 0.44f, 0.72f, 0.95f));
    if (ImGui::Button("Auto-Routine (Weakest Skills)")) app.start_adv_auto_routine();
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (ImGui::Button("Trends & A/B Compare")) {
        app.adv_trends_open = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Close")) {
        app.adv_report_open = false;
        app.adv_trainer.dismiss();
    }

    ImGui::Separator();

    // --- Plain-Language Key Metrics Summary Table ---
    const float kps = (safe_f(m.duration_s) > 0.1f) ? (static_cast<float>(m.kills) / m.duration_s) : 0.0f;
    const char* lead_word = (std::fabs(safe_f(m.signed_lead_lag_deg)) < 0.08f) ? "centered"
                          : (m.signed_lead_lag_deg < 0.0f) ? "trailing" : "leading";

    if (!compact) {
        if (ImGui::BeginTable("adv_metrics_grid", 4, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame)) {
            auto cell = [](const char* k, const char* fmt, auto... v) {
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", k);
                ImGui::SameLine();
                ImGui::Text(fmt, v...);
            };
            ImGui::TableNextRow();
            cell("Accuracy:",    "%.1f%% (%d/%d)", safe_f(m.accuracy_pct), m.hits, m.shots);
            cell("Kills / KPS:", "%d (%.2f/s)",    m.kills, kps);
            cell("1st-Shot Hit:", "%.1f%%",        safe_f(m.first_shot_hit_pct));
            cell("Throughput:",  "%.2f bps",       safe_f(m.fitts_throughput_bps));

            ImGui::TableNextRow();
            cell("Reaction:",    "%.0f ms",        safe_f(m.reaction_time_ms));
            cell("Acquire:",     "%.0f ms",        safe_f(m.acquisition_time_ms));
            cell("Avg TTK:",     "%.0f ms",        safe_f(m.ttk_ms));
            cell("Smoothness:",  "%.0f / 100",     safe_f(m.smoothness_score));

            ImGui::TableNextRow();
            cell("On-Target:",   "%.1f%%",         safe_f(m.time_on_target_pct));
            cell("RMS Error:",   "%.2f deg",       safe_f(m.rms_error_deg));
            cell("Lead / Lag:",  "%+.2f deg (%s)", safe_f(m.signed_lead_lag_deg), lead_word);
            cell("Over / Under:", "%.0f%% / %.0f%%", safe_f(m.overshoot_pct), safe_f(m.undershoot_pct));
            ImGui::EndTable();
        }
    } else {
        if (ImGui::BeginTable("adv_metrics_mobile", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame)) {
            auto row2 = [](const char* k1, const char* v1, const char* k2, const char* v2) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextDisabled("%s", k1); ImGui::SameLine(); ImGui::TextUnformatted(v1);
                ImGui::TableNextColumn(); ImGui::TextDisabled("%s", k2); ImGui::SameLine(); ImGui::TextUnformatted(v2);
            };
            char b1[48], b2[48], b3[48], b4[48];
            std::snprintf(b1, sizeof(b1), "%.1f%% (%d/%d)", safe_f(m.accuracy_pct), m.hits, m.shots);
            std::snprintf(b2, sizeof(b2), "%d (%.2f/s)", m.kills, kps);
            row2("Acc:", b1, "Kills:", b2);
            std::snprintf(b1, sizeof(b1), "%.0f ms", safe_f(m.reaction_time_ms));
            std::snprintf(b2, sizeof(b2), "%.2f bps", safe_f(m.fitts_throughput_bps));
            row2("Reaction:", b1, "Fitts TP:", b2);
            std::snprintf(b3, sizeof(b3), "%.1f%%", safe_f(m.time_on_target_pct));
            std::snprintf(b4, sizeof(b4), "%.2f deg", safe_f(m.rms_error_deg));
            row2("On-Target:", b3, "RMS Err:", b4);
            std::snprintf(b3, sizeof(b3), "%.0f%% / %.0f%%", safe_f(m.overshoot_pct), safe_f(m.undershoot_pct));
            std::snprintf(b4, sizeof(b4), "%+.2f (%s)", safe_f(m.signed_lead_lag_deg), lead_word);
            row2("Ov/Un:", b3, "Lead/Lag:", b4);
            ImGui::EndTable();
        }
    }

    if (m.shots_moving > 0 || m.shots_standing > 0) {
        ImGui::TextDisabled("Movement Aim: Moving %.1f%% (%d/%d) | Standing %.1f%% (%d/%d) | Avg Speed %.1f m/s",
                            safe_f(m.acc_moving_pct), m.hits_moving, m.shots_moving,
                            safe_f(m.acc_standing_pct), m.hits_standing, m.shots_standing,
                            safe_f(m.mean_shot_speed_mps));
    }
    if (m.shots_early + m.shots_late + m.shots_on_time > 0) {
        ImGui::TextDisabled("Click Timing: Early %d | On-Time %d | Late %d | Bias %+.0f ms",
                            m.shots_early, m.shots_on_time, m.shots_late, safe_f(m.mean_timing_bias_ms));
    }

    ImGui::Spacing();

    // --- 4 Visual Charts (2x2 on desktop, stacked on compact mobile) ---
    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float col_w   = compact ? avail_w : std::max(260.0f, (avail_w - 14.0f) * 0.5f);
    const float top_h   = compact ? 205.0f * sc : 200.0f;
    const float bot_h   = compact ? 175.0f * sc : 162.0f;

    if (!compact) {
        if (ImGui::BeginTable("adv_charts_grid", 2, ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            draw_skill_radar_chart(sess_sum, sum, ImVec2(col_w - 4.0f, top_h));
            ImGui::TableNextColumn();
            draw_octant_heatmap_chart(m, ImVec2(col_w - 4.0f, top_h));

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            draw_tracking_timeline_chart(m, ImVec2(col_w - 4.0f, bot_h + 26.0f));
            ImGui::TableNextColumn();
            draw_worst_replay_widget(app.adv_trainer.last_worst_replay(), ImVec2(col_w - 4.0f, bot_h));
            ImGui::EndTable();
        }
    } else {
        draw_skill_radar_chart(sess_sum, sum, ImVec2(col_w, top_h));
        ImGui::Spacing();
        draw_octant_heatmap_chart(m, ImVec2(col_w, top_h));
        ImGui::Spacing();
        draw_tracking_timeline_chart(m, ImVec2(col_w, bot_h));
        ImGui::Spacing();
        draw_worst_replay_widget(app.adv_trainer.last_worst_replay(), ImVec2(col_w, bot_h));
    }

    ImGui::Spacing();
    ImGui::SeparatorText("Coaching Tips & Recommended Auto-Routine");

    const int tip_cnt = app.adv_trainer.last_tip_count();
    const aa_recommendation_t* tips = app.adv_trainer.last_tips();
    if (tip_cnt > 0) {
        const int cols = (!compact && tip_cnt >= 2) ? 2 : 1;
        if (ImGui::BeginTable("adv_tips_tbl", cols, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame)) {
            for (int i = 0; i < tip_cnt; ++i) {
                if (i % cols == 0) ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(i);
                ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.36f, 1.0f), "%d. %s", i + 1, tips[i].title);
                ImGui::TextWrapped("%s", tips[i].detail);
                char btn_lbl[64];
                const AdvScenarioId sug = adv_scenario_for_skill(tips[i].suggested_skill);
                std::snprintf(btn_lbl, sizeof(btn_lbl), "Practice %s", adv_scenario_name(sug));
                if (ImGui::SmallButton(btn_lbl)) {
                    app.adv_trainer_cfg.scenario = sug;
                    app.start_adv_trainer();
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    } else {
        ImGui::TextDisabled("Play a couple of scenarios to unlock tailored plain-language coaching tips.");
    }

    // One-click Auto-Routine preview bar
    aa_auto_routine_t preview_rout{};
    aa_build_auto_routine(&app.adv_trainer.session(), &preview_rout);
    if (preview_rout.count > 0) {
        std::string queue_str = "Recommended Auto-Routine: ";
        for (int i = 0; i < preview_rout.count; ++i) {
            if (i > 0) queue_str += "  ->  ";
            queue_str += adv_scenario_name(adv_scenario_for_skill(preview_rout.skills[i]));
        }
        ImGui::Spacing();
        ImGui::TextDisabled("%s", queue_str.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Launch Queue Now")) app.start_adv_auto_routine();
    }

    if (!app.adv_trainer.last_io_status.empty()) {
        ImGui::TextDisabled("%s", app.adv_trainer.last_io_status.c_str());
    }

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Trends & Settings A/B Compare Window
// ---------------------------------------------------------------------------
static int g_ab_idx_a = 0;
static int g_ab_idx_b = -1;

static void draw_trainer_trends_window(SandboxApp& app, int win_w, int win_h) {
    if (!app.adv_trends_open) return;

    const float sc = std::max(1.0f, app.ui_layout_scale);
    const bool compact = app.mobile_ui_mode || win_w < static_cast<int>(820.0f * sc);
    const float ww = std::min(static_cast<float>(win_w) - 24.0f, compact ? (680.0f * sc) : 980.0f);
    const float wh = std::min(static_cast<float>(win_h) - 24.0f, compact ? (640.0f * sc) : 650.0f);

    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(win_w) * 0.5f, static_cast<float>(win_h) * 0.5f),
                            ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ww, wh), ImGuiCond_Appearing);
    ImGui::SetNextWindowBgAlpha(0.96f);

    if (!ImGui::Begin("Advanced Aim Trainer - Trends & Settings A/B Compare", &app.adv_trends_open,
                      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        return;
    }

    const aa_session_t& sess = app.adv_trainer.session();
    if (sess.count <= 0) {
        ImGui::TextWrapped("No session history yet. Complete a few runs or click Seed Demo History to view session sparklines, personal bests, and Settings A/B Compare.");
        if (ImGui::Button("Seed Demo History")) {
            aa_session_init(&app.adv_trainer.session());
            app.adv_trainer.seed_demo_history();
        }
        ImGui::SameLine();
        if (ImGui::Button("Close")) app.adv_trends_open = false;
        ImGui::End();
        return;
    }

    aa_session_summary_t ss{};
    aa_session_summarize(&sess, &ss);

    // --- Overview Header ---
    const float slope = safe_f(ss.fatigue_slope_per_run);
    const char* trend_txt = (slope > 0.35f) ? "Warming up / improving"
                          : (slope < -0.35f) ? "Fatiguing (consider a short break)"
                                             : "Steady performance";
    const ImVec4 trend_col = (slope > 0.35f) ? ImVec4(0.40f, 0.94f, 0.58f, 1.0f)
                           : (slope < -0.35f) ? ImVec4(1.0f, 0.52f, 0.42f, 1.0f)
                                              : ImVec4(0.76f, 0.86f, 0.98f, 1.0f);

    ImGui::Text("Total Runs: %d", ss.total_runs);
    ImGui::SameLine(0.0f, 18.0f);
    ImGui::Text("Consistency: %.0f / 100", safe_f(ss.consistency_score));
    ImGui::SameLine(0.0f, 18.0f);
    ImGui::TextColored(trend_col, "Trend: %+.2f pts/run (%s)", slope, trend_txt);
    ImGui::SameLine(0.0f, 18.0f);
    if (ImGui::SmallButton("Post-Run Report")) app.adv_report_open = true;
    ImGui::SameLine();
    if (ImGui::SmallButton("Close")) app.adv_trends_open = false;

    ImGui::Separator();

    // --- Session History Sparklines ---
    std::vector<float> v_rating, v_acc, v_tot, v_rt;
    v_rating.reserve(static_cast<size_t>(sess.count));
    for (int i = 0; i < sess.count; ++i) {
        const auto& r = sess.runs[i];
        if (!r.valid) continue;
        v_rating.push_back(safe_f(r.metrics.skill_rating));
        if (r.metrics.accuracy_pct > 0.0f)       v_acc.push_back(safe_f(r.metrics.accuracy_pct));
        if (r.metrics.time_on_target_pct > 0.0f) v_tot.push_back(safe_f(r.metrics.time_on_target_pct));
        if (r.metrics.reaction_time_ms > 0.0f)   v_rt.push_back(safe_f(r.metrics.reaction_time_ms));
    }

    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float card_w  = compact ? avail_w : std::max(240.0f, (avail_w - 14.0f) * 0.5f);
    const float card_h  = compact ? 105.0f * sc : 96.0f;

    if (!compact) {
        if (ImGui::BeginTable("adv_spark_grid", 2, ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            draw_sparkline_card("Skill Rating", " pts", v_rating, IM_COL32(72, 226, 255, 255), false, ImVec2(card_w - 4.0f, card_h));
            ImGui::TableNextColumn();
            draw_sparkline_card("Clicking / Switching Accuracy", "%", v_acc, IM_COL32(94, 240, 152, 255), false, ImVec2(card_w - 4.0f, card_h));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            draw_sparkline_card("Tracking Time-on-Target", "%", v_tot, IM_COL32(255, 196, 82, 255), false, ImVec2(card_w - 4.0f, card_h));
            ImGui::TableNextColumn();
            draw_sparkline_card("Reaction Time", " ms", v_rt, IM_COL32(204, 146, 255, 255), true, ImVec2(card_w - 4.0f, card_h));
            ImGui::EndTable();
        }
    } else {
        draw_sparkline_card("Skill Rating", " pts", v_rating, IM_COL32(72, 226, 255, 255), false, ImVec2(card_w, card_h));
        draw_sparkline_card("Accuracy", "%", v_acc, IM_COL32(94, 240, 152, 255), false, ImVec2(card_w, card_h));
        draw_sparkline_card("Time-on-Target", "%", v_tot, IM_COL32(255, 196, 82, 255), false, ImVec2(card_w, card_h));
        draw_sparkline_card("Reaction Time", " ms", v_rt, IM_COL32(204, 146, 255, 255), true, ImVec2(card_w, card_h));
    }

    ImGui::Spacing();

    // --- Settings A/B Compare ---
    ImGui::SeparatorText("Settings A/B Compare");
    char tags[32][48] = {};
    const int tag_cnt = aa_list_snapshot_tags(&sess, tags, 32);
    if (tag_cnt >= 2) {
        if (g_ab_idx_a < 0 || g_ab_idx_a >= tag_cnt) g_ab_idx_a = 0;
        if (g_ab_idx_b < 0 || g_ab_idx_b >= tag_cnt || g_ab_idx_b == g_ab_idx_a) {
            g_ab_idx_b = (g_ab_idx_a == tag_cnt - 1) ? 0 : (tag_cnt - 1);
        }

        const float picker_w = compact ? avail_w * 0.44f : 260.0f;
        ImGui::SetNextItemWidth(picker_w);
        if (ImGui::BeginCombo("Settings A", tags[g_ab_idx_a])) {
            for (int i = 0; i < tag_cnt; ++i) {
                if (ImGui::Selectable(tags[i], i == g_ab_idx_a)) g_ab_idx_a = i;
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::SetNextItemWidth(picker_w);
        if (ImGui::BeginCombo("Settings B", tags[g_ab_idx_b])) {
            for (int i = 0; i < tag_cnt; ++i) {
                if (ImGui::Selectable(tags[i], i == g_ab_idx_b)) g_ab_idx_b = i;
            }
            ImGui::EndCombo();
        }

        aa_ab_compare_t ab{};
        aa_compare_snapshots(&sess, tags[g_ab_idx_a], tags[g_ab_idx_b], &ab);
        if (ab.valid && ImGui::BeginTable("adv_ab_tbl", 4, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame)) {
            char hdr_a[72], hdr_b[72];
            std::snprintf(hdr_a, sizeof(hdr_a), "%s (%d runs)", ab.tag_a, ab.runs_a);
            std::snprintf(hdr_b, sizeof(hdr_b), "%s (%d runs)", ab.tag_b, ab.runs_b);
            ImGui::TableSetupColumn("Metric");
            ImGui::TableSetupColumn(hdr_a);
            ImGui::TableSetupColumn(hdr_b);
            ImGui::TableSetupColumn("Delta (B - A)");
            ImGui::TableHeadersRow();

            auto ab_row = [](const char* name, float va, float vb, const char* fmt, const char* dfmt, bool lower_better) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(name);
                ImGui::TableNextColumn(); ImGui::Text(fmt, safe_f(va));
                ImGui::TableNextColumn(); ImGui::Text(fmt, safe_f(vb));
                ImGui::TableNextColumn();
                const float d = safe_f(vb) - safe_f(va);
                const bool neutral = std::fabs(d) < 1e-3f;
                const bool better  = lower_better ? (d < 0.0f) : (d > 0.0f);
                const ImVec4 col = neutral ? ImVec4(0.70f, 0.76f, 0.84f, 1.0f)
                                 : better  ? ImVec4(0.38f, 0.95f, 0.56f, 1.0f)
                                           : ImVec4(0.98f, 0.45f, 0.38f, 1.0f);
                ImGui::TextColored(col, dfmt, d);
            };
            ab_row("Skill Rating",     ab.rating_a,      ab.rating_b,      "%.1f",     "%+.1f pts", false);
            ab_row("Score (avg)",      ab.score_a,       ab.score_b,       "%.0f",     "%+.0f",     false);
            ab_row("Accuracy",         ab.acc_a,         ab.acc_b,         "%.1f%%",   "%+.1f%%",   false);
            ab_row("Fitts Throughput", ab.throughput_a,  ab.throughput_b,  "%.2f bps", "%+.2f bps", false);
            ab_row("Reaction Time",    ab.reaction_ms_a, ab.reaction_ms_b, "%.0f ms",  "%+.0f ms",  true);
            ab_row("On-Target %",      ab.on_target_a,   ab.on_target_b,   "%.1f%%",   "%+.1f%%",   false);
            ab_row("RMS Error",        ab.rms_err_a,     ab.rms_err_b,     "%.2f deg", "%+.2f deg", true);
            ImGui::EndTable();
        }
    } else {
        ImGui::TextDisabled("Record runs under at least 2 different Settings Tags (e.g. \"KBM 28cm\" vs \"KBM 38cm\") to compare A/B.");
    }

    ImGui::Spacing();

    // --- Personal Bests + Per-Device Breakdown side by side on desktop ---
    if (!compact) {
        if (ImGui::BeginTable("adv_bottom_split", 2, ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::SeparatorText("Personal Bests");
            if (ImGui::BeginTable("adv_pb_tbl", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Scenario", ImGuiTableColumnFlags_WidthStretch, 0.68f);
                ImGui::TableSetupColumn("Best",     ImGuiTableColumnFlags_WidthStretch, 0.32f);
                ImGui::TableHeadersRow();
                for (const AdvScenarioId sc_id : kAdvScenarioDisplayOrder) {
                    const int pb = app.adv_trainer.personal_best(sc_id);
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(adv_scenario_name(sc_id));
                    ImGui::TableNextColumn();
                    if (pb >= 0) ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.36f, 1.0f), "%d", pb);
                    else         ImGui::TextDisabled("--");
                }
                {
                    int duel_pb = -1;
                    for (int i = 0; i < sess.count; ++i) {
                        if (sess.runs[i].valid && sess.runs[i].skill == AA_SKILL_DUEL) {
                            duel_pb = std::max(duel_pb, sess.runs[i].score);
                        }
                    }
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted("1v1 Duel Arena");
                    ImGui::TableNextColumn();
                    if (duel_pb >= 0) ImGui::TextColored(ImVec4(1.0f, 0.62f, 0.32f, 1.0f), "%d", duel_pb);
                    else              ImGui::TextDisabled("--");
                }
                ImGui::EndTable();
            }

            ImGui::TableNextColumn();
            ImGui::SeparatorText("Per-Device Breakdown");
            if (ImGui::BeginTable("adv_dev_tbl", 5, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableSetupColumn("Device");
                ImGui::TableSetupColumn("Runs");
                ImGui::TableSetupColumn("Rating");
                ImGui::TableSetupColumn("Acc %");
                ImGui::TableSetupColumn("On-Tgt %");
                ImGui::TableHeadersRow();
                for (int d = 0; d < AA_DEV_COUNT; ++d) {
                    const auto& ds = ss.by_device[d];
                    if (ds.runs <= 0) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(aa_device_name(static_cast<aa_input_device_t>(d)));
                    ImGui::TableNextColumn(); ImGui::Text("%d", ds.runs);
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", safe_f(ds.mean_skill_rating));
                    ImGui::TableNextColumn(); ImGui::Text("%.1f%%", safe_f(ds.mean_accuracy_pct));
                    ImGui::TableNextColumn(); ImGui::Text("%.1f%%", safe_f(ds.mean_on_target_pct));
                }
                ImGui::EndTable();
            }
            ImGui::EndTable();
        }
    } else {
        ImGui::SeparatorText("Personal Bests");
        if (ImGui::BeginTable("adv_pb_tbl_m", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            for (const AdvScenarioId sc_id : kAdvScenarioDisplayOrder) {
                const int pb = app.adv_trainer.personal_best(sc_id);
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(adv_scenario_name(sc_id));
                ImGui::TableNextColumn();
                if (pb >= 0) ImGui::Text("%d", pb); else ImGui::TextDisabled("--");
            }
            ImGui::EndTable();
        }
        ImGui::SeparatorText("Per-Device Breakdown");
        if (ImGui::BeginTable("adv_dev_tbl_m", 4, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableSetupColumn("Device");
            ImGui::TableSetupColumn("Runs");
            ImGui::TableSetupColumn("Rating");
            ImGui::TableSetupColumn("Acc %");
            ImGui::TableHeadersRow();
            for (int d = 0; d < AA_DEV_COUNT; ++d) {
                const auto& ds = ss.by_device[d];
                if (ds.runs <= 0) continue;
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(aa_device_name(static_cast<aa_input_device_t>(d)));
                ImGui::TableNextColumn(); ImGui::Text("%d", ds.runs);
                ImGui::TableNextColumn(); ImGui::Text("%.1f", safe_f(ds.mean_skill_rating));
                ImGui::TableNextColumn(); ImGui::Text("%.1f%%", safe_f(ds.mean_accuracy_pct));
            }
            ImGui::EndTable();
        }
    }

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Phase 4: 1v1 Duel Arena Live HUD, Damage Flash & Directional Damage Indicator
// ---------------------------------------------------------------------------
static void draw_duel_live_overlay(const SandboxApp& app, int win_w, int win_h) {
    if (!app.duel.active() || app.fpv_mode) return;

    const bool any_panel = app.ui_open || app.adv_report_open || app.adv_trends_open || app.duel_summary_open || app.weapon_list_open;
    ImDrawList* dl = any_panel ? ImGui::GetBackgroundDrawList() : ImGui::GetForegroundDrawList();
    const float w = static_cast<float>(win_w);
    const float h = static_cast<float>(win_h);
    const float cx = w * 0.5f;
    const float cy = h * 0.5f;
    const float sc = std::max(1.0f, app.ui_layout_scale);

    // 1. Crimson Screen-Edge Damage Flash (when player takes damage inside an active duel)
    if (app.duel_damage_flash > 0.01f) {
        const float a = std::clamp(app.duel_damage_flash, 0.0f, 1.0f);
        const float band = std::min(w, h) * (0.065f + 0.045f * a);
        const ImU32 c_outer = rgba_u32(235, 24, 24, 0.44f * a);
        const ImU32 c_inner = rgba_u32(235, 24, 24, 0.0f);
        // Top, bottom, left, right gradient bands
        dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(w, band), c_outer, c_outer, c_inner, c_inner);
        dl->AddRectFilledMultiColor(ImVec2(0, h - band), ImVec2(w, h), c_inner, c_inner, c_outer, c_outer);
        dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(band, h), c_outer, c_inner, c_inner, c_outer);
        dl->AddRectFilledMultiColor(ImVec2(w - band, 0), ImVec2(w, h), c_inner, c_outer, c_outer, c_inner);
    }

    // 2. Directional Damage Indicators (pointing toward bot shot direction relative to player yaw)
    if (!app.duel_damage_indicators.empty()) {
        const float cs = std::cos(app.cam_yaw_rad);
        const float sn = std::sin(app.cam_yaw_rad);
        const float fwd_x = -sn, fwd_y = cs;
        const float rgt_x =  cs, rgt_y = sn;
        const float radius = std::min(w, h) * 0.165f;
        const float half_arc = 0.24f; // ~27 deg wedge

        for (const auto& ind : app.duel_damage_indicators) {
            const float fade = std::clamp(ind.time_left / std::max(0.05f, ind.max_time), 0.0f, 1.0f);
            const float dx = ind.source_pos.x - app.player_char.feet_pos.x;
            const float dy = ind.source_pos.y - app.player_char.feet_pos.y;
            const float len = std::hypot(dx, dy);
            if (len < 1e-3f) continue;
            const float rx = dx / len;
            const float ry = dy / len;
            const float lx = rx * rgt_x + ry * rgt_y; // + right on screen
            const float ly = rx * fwd_x + ry * fwd_y; // + up on screen (-Y)
            const float ang = std::atan2(-ly, lx);

            const float r_in  = radius - 7.0f * sc;
            const float r_out = radius + 8.0f * sc;
            const float r_tip = radius + 16.0f * sc;
            const ImVec2 p_l_in (cx + std::cos(ang - half_arc) * r_in,  cy + std::sin(ang - half_arc) * r_in);
            const ImVec2 p_l_out(cx + std::cos(ang - half_arc) * r_out, cy + std::sin(ang - half_arc) * r_out);
            const ImVec2 p_tip  (cx + std::cos(ang) * r_tip,            cy + std::sin(ang) * r_tip);
            const ImVec2 p_mid  (cx + std::cos(ang) * (r_in + 2.0f),    cy + std::sin(ang) * (r_in + 2.0f));
            const ImVec2 p_r_out(cx + std::cos(ang + half_arc) * r_out, cy + std::sin(ang + half_arc) * r_out);
            const ImVec2 p_r_in (cx + std::cos(ang + half_arc) * r_in,  cy + std::sin(ang + half_arc) * r_in);

            const ImU32 fill_c = ind.headshot
                ? rgba_u32(255, 64, 48, 0.90f * fade)
                : rgba_u32(255, 42, 42, 0.80f * fade);
            const ImU32 edge_c = rgba_u32(255, 224, 180, 0.85f * fade);

            dl->AddTriangleFilled(p_l_in, p_l_out, p_tip, fill_c);
            dl->AddTriangleFilled(p_l_in, p_tip,   p_mid, fill_c);
            dl->AddTriangleFilled(p_mid,  p_tip,   p_r_out, fill_c);
            dl->AddTriangleFilled(p_mid,  p_r_out, p_r_in, fill_c);
            dl->AddLine(p_l_out, p_tip, edge_c, 2.0f * sc);
            dl->AddLine(p_tip, p_r_out, edge_c, 2.0f * sc);
        }
    }

    if (!app.show_hud) return;

    // 3. Top-Center 1v1 Duel Scoreboard & Player / Bot HP Bars
    const DuelArena& d = app.duel;
    const auto& cfg = d.config();
    const float lh = ImGui::GetTextLineHeight();
    const float card_w = std::min(w - 28.0f, 440.0f * sc);
    const float card_h = lh * 2.4f + 28.0f * sc;
    const bool touch_center_status = app.touch_controls_enabled && app.hud_expanded &&
                                     app.touch.active_preset() != TC_PRESET_FPS_TWO_THUMB;
    const float y0 = app.touch_controls_enabled
        ? (app.touch.top_pills_bottom_y() + (touch_center_status ? (lh + 22.0f * sc) : (8.0f * sc)))
        : (app.hud_expanded ? 76.0f : 14.0f);
    const ImVec2 p0(cx - card_w * 0.5f, y0);
    const ImVec2 p1(cx + card_w * 0.5f, y0 + card_h);

    dl->AddRectFilled(p0, p1, IM_COL32(12, 15, 24, 224), 7.0f);
    dl->AddRect(p0, p1, IM_COL32(84, 118, 158, 210), 7.0f, 0, 1.5f);

    char hdr_left[48], hdr_mid[64], hdr_right[64];
    std::snprintf(hdr_left,  sizeof(hdr_left),  "YOU  %d", d.player_rounds());
    std::snprintf(hdr_mid,   sizeof(hdr_mid),   "R%d  (FT%d)", d.round_number(), cfg.first_to_rounds);
    std::snprintf(hdr_right, sizeof(hdr_right), "%d  BOT (%s)", d.bot_rounds(), duel_difficulty_name(cfg.difficulty));

    const float pad_x = 14.0f * sc;
    const float row1_y = p0.y + 7.0f * sc;
    dl->AddText(ImVec2(p0.x + pad_x, row1_y), IM_COL32(72, 232, 255, 255), hdr_left);
    const ImVec2 mid_sz = ImGui::CalcTextSize(hdr_mid);
    dl->AddText(ImVec2(cx - mid_sz.x * 0.5f, row1_y), IM_COL32(232, 238, 248, 245), hdr_mid);
    const ImVec2 r_sz = ImGui::CalcTextSize(hdr_right);
    dl->AddText(ImVec2(p1.x - pad_x - r_sz.x, row1_y), IM_COL32(255, 114, 78, 255), hdr_right);

    // Dual HP bars
    const float bar_y0 = row1_y + lh + 7.0f * sc;
    const float bar_h  = std::max(14.0f, lh + 2.0f);
    const float gap_c  = 18.0f * sc;
    const float bar_w  = std::max(60.0f, (card_w - 2.0f * pad_x - gap_c) * 0.5f);

    // Player HP bar (left, fills left-to-right)
    const float p_frac = std::clamp(d.player_hp() / std::max(1.0f, cfg.player_max_hp), 0.0f, 1.0f);
    const ImVec2 pb0(p0.x + pad_x, bar_y0);
    const ImVec2 pb1(pb0.x + bar_w, bar_y0 + bar_h);
    dl->AddRectFilled(pb0, pb1, IM_COL32(22, 28, 38, 235), 3.0f);
    if (p_frac > 0.001f) {
        const ImU32 pcol = (p_frac > 0.35f) ? IM_COL32(46, 214, 152, 240) : IM_COL32(246, 72, 62, 245);
        dl->AddRectFilled(pb0, ImVec2(pb0.x + bar_w * p_frac, pb1.y), pcol, 3.0f);
    }
    dl->AddRect(pb0, pb1, IM_COL32(82, 206, 236, 170), 3.0f);
    char p_hp_txt[32];
    std::snprintf(p_hp_txt, sizeof(p_hp_txt), "HP %.0f", std::ceil(d.player_hp()));
    dl->AddText(ImVec2(pb0.x + 6.0f, bar_y0 + 1.0f), IM_COL32(248, 252, 255, 255), p_hp_txt);

    // Bot HP bar (right, fills right-to-left)
    const float b_frac = std::clamp(d.bot_hp() / std::max(1.0f, cfg.bot_max_hp), 0.0f, 1.0f);
    const ImVec2 bb0(p1.x - pad_x - bar_w, bar_y0);
    const ImVec2 bb1(p1.x - pad_x, bar_y0 + bar_h);
    dl->AddRectFilled(bb0, bb1, IM_COL32(22, 28, 38, 235), 3.0f);
    if (b_frac > 0.001f) {
        dl->AddRectFilled(ImVec2(bb1.x - bar_w * b_frac, bb0.y), bb1, IM_COL32(244, 92, 58, 240), 3.0f);
    }
    dl->AddRect(bb0, bb1, IM_COL32(244, 112, 82, 170), 3.0f);
    char b_hp_txt[40];
    std::snprintf(b_hp_txt, sizeof(b_hp_txt), "BOT %.0f", std::ceil(d.bot_hp()));
    const ImVec2 b_sz = ImGui::CalcTextSize(b_hp_txt);
    dl->AddText(ImVec2(bb1.x - b_sz.x - 6.0f, bar_y0 + 1.0f), IM_COL32(255, 246, 240, 255), b_hp_txt);

    // Phase banner below scoreboard during Countdown or RoundOver
    if (d.phase() == DuelPhase::Countdown || d.phase() == DuelPhase::RoundOver) {
        char banner[96];
        ImU32 bcol = IM_COL32(255, 214, 96, 255);
        if (d.phase() == DuelPhase::Countdown) {
            std::snprintf(banner, sizeof(banner), "ROUND %d  —  FIGHT IN %.1f s", d.round_number(), std::max(0.0f, d.phase_timer()));
        } else {
            std::snprintf(banner, sizeof(banner), "%s  (%d - %d)",
                          d.last_round_player_won() ? "ROUND WON!" : "ROUND LOST!",
                          d.player_rounds(), d.bot_rounds());
            bcol = d.last_round_player_won() ? IM_COL32(82, 242, 146, 255) : IM_COL32(255, 102, 84, 255);
        }
        const ImVec2 bsz = ImGui::CalcTextSize(banner);
        const ImVec2 bp0(cx - bsz.x * 0.5f - 16.0f, p1.y + 8.0f);
        const ImVec2 bp1(cx + bsz.x * 0.5f + 16.0f, bp0.y + lh + 12.0f);
        dl->AddRectFilled(bp0, bp1, IM_COL32(12, 15, 24, 224), 5.0f);
        dl->AddRect(bp0, bp1, bcol, 5.0f, 0, 1.5f);
        dl->AddText(ImVec2(bp0.x + 16.0f, bp0.y + 6.0f), bcol, banner);
    }
}

// ---------------------------------------------------------------------------
// Phase 4: End-of-Match 1v1 Duel Summary Window
// ---------------------------------------------------------------------------
static void draw_duel_summary_window(SandboxApp& app, int win_w, int win_h) {
    if (!app.duel_summary_open) return;

    const float sc = std::max(1.0f, app.ui_layout_scale);
    const bool compact = app.mobile_ui_mode || win_w < static_cast<int>(760.0f * sc);
    const float ww = std::min(static_cast<float>(win_w) - 24.0f, compact ? (620.0f * sc) : 760.0f);
    const float wh = std::min(static_cast<float>(win_h) - 24.0f, compact ? (580.0f * sc) : 560.0f);

    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(win_w) * 0.5f, static_cast<float>(win_h) * 0.5f),
                            ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ww, wh), ImGuiCond_Appearing);
    ImGui::SetNextWindowBgAlpha(0.96f);

    if (!ImGui::Begin("1v1 Duel Arena - Match Summary", &app.duel_summary_open,
                      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        return;
    }

    const aa_run_summary_t& sum = app.duel.last_summary();
    if (!sum.valid) {
        ImGui::TextWrapped("No completed 1v1 Duel match recorded yet. Start a duel from the Trainer tab.");
        if (ImGui::Button("Start 1v1 Duel")) app.start_duel();
        ImGui::SameLine();
        if (ImGui::Button("Close")) app.duel_summary_open = false;
        ImGui::End();
        return;
    }

    const aa_run_metrics_t& m = sum.metrics;
    const bool won = app.duel.player_won_match();
    const ImVec4 title_col = won ? ImVec4(0.36f, 0.96f, 0.58f, 1.0f) : ImVec4(1.0f, 0.44f, 0.36f, 1.0f);
    ImGui::TextColored(title_col, "%s   %d - %d", won ? "VICTORY" : "DEFEAT",
                       app.duel.player_rounds(), app.duel.bot_rounds());
    ImGui::SameLine(0.0f, 16.0f);
    ImGui::TextDisabled("vs %s Bot (%s) | Tag: %s",
                        duel_difficulty_name(app.duel.config().difficulty),
                        weapon_name(app.duel.config().bot_weapon),
                        sum.settings.tag[0] ? sum.settings.tag : "Default");

    ImGui::Text("Match Score: %d", sum.score);
    ImGui::SameLine(0.0f, 18.0f);
    ImGui::TextColored(ImVec4(0.42f, 0.88f, 1.0f, 1.0f), "Duel Rating: %.0f / 100", safe_f(m.skill_rating));
    ImGui::SameLine(0.0f, 18.0f);
    ImGui::TextDisabled("Duration: %.1f s", safe_f(m.duration_s));

    // Action buttons
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.56f, 0.72f, 0.95f));
    if (ImGui::Button("Rematch")) app.start_duel();
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (ImGui::Button("Trends & A/B Compare")) {
        app.adv_trends_open = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Full Analytics Report")) {
        app.adv_report_open = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Close")) {
        app.duel_summary_open = false;
        app.duel.dismiss();
    }

    ImGui::SeparatorText("Duel Performance Metrics");

    const int cols = compact ? 2 : 3;
    if (ImGui::BeginTable("duel_sum_tbl", cols, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame)) {
        auto item = [](const char* k, const char* fmt, auto... v) {
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", k);
            ImGui::SameLine();
            ImGui::Text(fmt, v...);
        };
        ImGui::TableNextRow();
        item("Round Win Rate:", "%.1f%% (%d/%d)", safe_f(m.duel_win_rate_pct), m.duel_rounds_won, m.duel_rounds_played);
        item("Avg Round TTK:",  "%.0f ms", safe_f(m.duel_ttk_ms));
        if (cols == 2) ImGui::TableNextRow();
        item("Time to 1st Dmg:", "%.0f ms", safe_f(m.duel_time_to_first_dmg_ms));

        ImGui::TableNextRow();
        item("Damage Dealt:",   "%.0f", safe_f(m.duel_damage_dealt));
        item("Damage Taken:",   "%.0f", safe_f(m.duel_damage_taken));
        if (cols == 2) ImGui::TableNextRow();
        item("1st-Sight Xhair Err:", "%.2f deg", safe_f(m.duel_crosshair_placement_err_deg));

        ImGui::TableNextRow();
        item("Accuracy:",       "%.1f%% (%d/%d)", safe_f(m.accuracy_pct), m.hits, m.shots);
        item("Headshot %:",     "%.1f%% (U %.0f%% / L %.0f%%)", safe_f(m.headshot_pct), safe_f(m.upper_pct), safe_f(m.limb_pct));
        if (cols == 2) ImGui::TableNextRow();
        item("Moving Acc:",     "%.1f%% (Stand %.1f%%)", safe_f(m.acc_moving_pct), safe_f(m.acc_standing_pct));
        ImGui::EndTable();
    }

    ImGui::TextDisabled("Bot telemetry: %d shots fired | %d hits | %d headshots | Avg player shot speed: %.1f m/s",
                        app.duel.bot_shots_fired(), app.duel.bot_shots_hit(), app.duel.bot_headshots(),
                        safe_f(m.mean_shot_speed_mps));

    ImGui::Spacing();
    ImGui::SeparatorText("Coaching Insights");
    if (app.duel_tip_count > 0) {
        for (int i = 0; i < app.duel_tip_count; ++i) {
            ImGui::PushID(i);
            ImGui::TextColored(ImVec4(1.0f, 0.84f, 0.36f, 1.0f), "%d. %s", i + 1, app.duel_tips[i].title);
            ImGui::TextWrapped("%s", app.duel_tips[i].detail);
            if (app.duel_tips[i].suggested_skill != AA_SKILL_DUEL) {
                const AdvScenarioId sug = adv_scenario_for_skill(app.duel_tips[i].suggested_skill);
                char blbl[64];
                std::snprintf(blbl, sizeof(blbl), "Practice %s", adv_scenario_name(sug));
                if (ImGui::SmallButton(blbl)) {
                    app.duel_summary_open = false;
                    app.adv_trainer_cfg.scenario = sug;
                    app.start_adv_trainer();
                }
            }
            ImGui::PopID();
        }
    } else {
        ImGui::TextDisabled("Solid match! Keep pre-aiming corners at head height and counter-strafing before shots.");
    }

    if (!app.duel_status.empty()) {
        ImGui::Spacing();
        ImGui::TextDisabled("%s", app.duel_status.c_str());
    }

    ImGui::End();
}

} // namespace

// ---------------------------------------------------------------------------
// Public Entry Points
// ---------------------------------------------------------------------------
void draw_trainer_tab(SandboxApp& app) {
    ImGui::SeparatorText("Advanced Aim Trainer (South Studio Wing)");
    if (ImGui::Button("Teleport to Trainer Wing")) {
        app.teleport(TeleportId::AdvancedTrainer);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("South Studio Bay (-Y)");

    // Scenario selector (Brush Stroke first & default; enum IDs stay stable for saved history)
    AdvTrainerConfig& c = app.adv_trainer_cfg;
    const char* scen_names[kAdvScenarioCount];
    int si = 0;
    for (int i = 0; i < kAdvScenarioCount; ++i) {
        const AdvScenarioId id = kAdvScenarioDisplayOrder[i];
        scen_names[i] = adv_scenario_name(id);
        if (id == c.scenario) si = i;
    }
    if (ImGui::Combo("Scenario", &si, scen_names, kAdvScenarioCount)) {
        c.scenario = kAdvScenarioDisplayOrder[std::clamp(si, 0, kAdvScenarioCount - 1)];
    }
    ImGui::TextWrapped("%s", adv_scenario_desc(c.scenario));

    const int pb = app.adv_trainer.personal_best(c.scenario);
    if (pb >= 0) ImGui::TextColored(ImVec4(1.0f, 0.86f, 0.30f, 1.0f), "Personal Best: %d", pb);
    else         ImGui::TextDisabled("Personal Best: none yet");

    if (c.scenario == AdvScenarioId::BrushStroke) {
        ImGui::SeparatorText("Brush Stroke Path");
        ImGui::SliderFloat("Peak Speed", &c.brush_speed_deg_s, BS_SPEED_MIN, BS_SPEED_MAX, "%.0f deg/s");
        ImGui::SliderFloat("Min Speed", &c.brush_min_speed_pct, BS_MIN_SPEED_PCT_MIN, BS_MIN_SPEED_PCT_MAX, "%.0f%% of peak");
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Speed floor: the target breathes between this and the peak, easing toward it in U-turns, but never stops.");
        }
        ImGui::SliderFloat("Sweep Width", &c.brush_yaw_amp_deg, BS_YAW_AMP_MIN, BS_YAW_AMP_MAX, "+/- %.0f deg");
        ImGui::SliderFloat("Wave Height", &c.brush_pitch_amp_deg, BS_PITCH_AMP_MIN, BS_PITCH_AMP_MAX, "+/- %.0f deg");
        ImGui::SliderFloat("Smoothness", &c.brush_smoothness, 0.0f, 1.0f, "%.2f");
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("0 = quicker vertical waves & tighter U-turns, 1 = long gentle waves & wide arcs.");
        }
        ImGui::SliderFloat("Target Size", &c.brush_size_deg, 0.8f, 10.0f, "%.1f deg");
        ImGui::SliderFloat("Distance", &c.distance_m, 4.0f, 18.0f, "%.1f m");
        ImGui::Checkbox("Fading Trail", &c.brush_trail);
        if (app.adv_trainer.active() && app.adv_trainer.config().scenario == AdvScenarioId::BrushStroke) {
            const bs_path_t& bp = app.adv_trainer.brush_path();
            ImGui::TextDisabled("Live: speed %.0f-%.0f deg/s, accel <= %.0f deg/s^2",
                                bp.min_speed, bp.speed_bound, bp.accel_bound);
        } else {
            ImGui::TextDisabled("Path changes apply on Start / Restart. Same seed = same stroke.");
        }
        if (ImGui::SmallButton("Reset Brush Defaults")) {
            const AdvTrainerConfig d{};
            c.brush_speed_deg_s = d.brush_speed_deg_s;
            c.brush_min_speed_pct = d.brush_min_speed_pct;
            c.brush_yaw_amp_deg = d.brush_yaw_amp_deg;
            c.brush_pitch_amp_deg = d.brush_pitch_amp_deg;
            c.brush_smoothness = d.brush_smoothness;
            c.brush_size_deg = d.brush_size_deg;
            c.distance_m = d.distance_m;
            c.brush_trail = d.brush_trail;
        }
    }

    ImGui::SeparatorText("Difficulty & Adaptive Scaling");
    const char* diff_names[3] = {
        adv_difficulty_name(AdvDifficulty::Easy),
        adv_difficulty_name(AdvDifficulty::Standard),
        adv_difficulty_name(AdvDifficulty::Hard),
    };
    int di = static_cast<int>(c.difficulty);
    if (ImGui::Combo("Difficulty Preset", &di, diff_names, 3)) {
        c.difficulty = static_cast<AdvDifficulty>(std::clamp(di, 0, 2));
    }
    ImGui::Checkbox("Adaptive Difficulty (~75% target)", &c.adaptive_difficulty);
    const float mult = app.adv_trainer.active() ? app.adv_trainer.adaptive_diff_level()
                                                : adv_difficulty_scalar(c.difficulty);
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(0.45f, 0.88f, 1.0f, 1.0f), "Mult: %.2fx", mult);

    ImGui::SeparatorText("Run Configuration & A/B Settings Tag");
    ImGui::SliderFloat("Duration", &c.duration_s, 5.0f, 120.0f, "%.0f s");
    int seed = static_cast<int>(c.seed);
    if (ImGui::InputInt("Fixed Seed", &seed)) {
        c.seed = static_cast<uint32_t>(std::max(0, seed));
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Rand")) {
        c.seed = static_cast<uint32_t>((static_cast<uint64_t>(app.sim_time_sec * 10000.0) ^ 0xA531u) & 0xFFFFu);
    }

    ImGui::InputText("Settings Tag (A/B)", app.adv_settings_tag, sizeof(app.adv_settings_tag));
    ImGui::SameLine();
    if (ImGui::SmallButton("Auto")) {
        app.auto_fill_adv_settings_tag();
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Tag runs with your current sensitivity/FOV/device for Settings A/B Compare.");
    }

    ImGui::Spacing();
    if (app.adv_trainer.active()) {
        if (ImGui::Button("Restart Scenario")) app.start_adv_trainer();
        ImGui::SameLine();
        if (ImGui::Button("Stop Run")) app.stop_adv_trainer();
        if (app.adv_trainer.routine_active()) {
            ImGui::TextColored(ImVec4(0.76f, 0.62f, 1.0f, 1.0f), "Auto-Routine active: Step %d / %d",
                               app.adv_trainer.routine_index() + 1, app.adv_trainer.routine_count());
        }
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.56f, 0.72f, 0.95f));
        if (ImGui::Button("Start Scenario")) app.start_adv_trainer();
        ImGui::PopStyleColor();
        ImGui::SameLine();
        if (ImGui::Button("Start Auto-Routine")) app.start_adv_auto_routine();
        if (app.adv_trainer.has_next_routine_step()) {
            ImGui::SameLine();
            if (ImGui::Button("Next Routine Step")) app.advance_adv_auto_routine();
        }
    }

    ImGui::SeparatorText("Live Overlays");
    ImGui::Checkbox("Crosshair Trail Overlay", &app.adv_trainer.show_crosshair_trail);
    ImGui::SameLine();
    ImGui::Checkbox("Live Metric Strip", &app.adv_trainer.show_live_strip);

    ImGui::SeparatorText("Analytics & Reports");
    if (ImGui::Button("Open Post-Run Report")) {
        app.adv_report_open = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Trends & A/B Compare")) {
        app.adv_trends_open = true;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Seed Demo History")) {
        aa_session_init(&app.adv_trainer.session());
        app.adv_trainer.seed_demo_history();
        app.adv_trainer.last_io_status = "Seeded synthetic multi-session demo history";
    }

    ImGui::TextDisabled("Session history: %d run(s) recorded", app.adv_trainer.session().count);
    if (!app.adv_trainer.last_io_status.empty()) {
        ImGui::TextDisabled("%s", app.adv_trainer.last_io_status.c_str());
    }

    // -----------------------------------------------------------------------
    // Phase 4: 1v1 Duel Arena vs Humanlike Bot
    // -----------------------------------------------------------------------
    ImGui::Spacing();
    ImGui::SeparatorText("1v1 Duel Arena vs Humanlike Bot");
    if (ImGui::Button("Teleport to Duel Arena")) {
        app.teleport(TeleportId::DuelArena);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Symmetric South Arena (-Y)");

    DuelConfig& dc = app.duel_cfg;
    const char* duel_diffs[kDuelDifficultyCount] = {
        duel_difficulty_name(DuelDifficulty::Easy),
        duel_difficulty_name(DuelDifficulty::Medium),
        duel_difficulty_name(DuelDifficulty::Hard),
        duel_difficulty_name(DuelDifficulty::Pro),
    };
    int ddi = static_cast<int>(dc.difficulty);
    if (ImGui::Combo("Bot Difficulty", &ddi, duel_diffs, kDuelDifficultyCount)) {
        dc.apply_difficulty_preset(static_cast<DuelDifficulty>(std::clamp(ddi, 0, kDuelDifficultyCount - 1)));
    }

    const char* wep_names[kEditableWeaponCount] = {
        weapon_name(WeaponId::AutoRifle),
        weapon_name(WeaponId::BattleRifle),
        weapon_name(WeaponId::Sniper),
        weapon_name(WeaponId::Shotgun),
    };
    int bwi = static_cast<int>(dc.bot_weapon);
    if (ImGui::Combo("Bot Weapon", &bwi, wep_names, kEditableWeaponCount)) {
        dc.bot_weapon = static_cast<WeaponId>(std::clamp(bwi, 0, kEditableWeaponCount - 1));
    }

    ImGui::SliderInt("First to Rounds", &dc.first_to_rounds, 1, 15);
    ImGui::SliderFloat("Player Max HP", &dc.player_max_hp, 25.0f, 250.0f, "%.0f HP");
    ImGui::SliderFloat("Bot Max HP",    &dc.bot_max_hp,    25.0f, 250.0f, "%.0f HP");

    if (ImGui::TreeNode("Advanced Bot Sliders")) {
        auto& bp = dc.bot_params;
        ImGui::SliderFloat("Reaction Delay",       &bp.reaction_ms,           100.0f, 550.0f, "%.0f ms");
        ImGui::SliderFloat("Aim Error (Noise)",    &bp.aim_error_deg,           0.3f,   7.0f, "%.2f deg");
        ImGui::SliderFloat("Tracking Skill",       &bp.tracking_skill,         0.10f,  0.98f, "%.2f");
        ImGui::SliderFloat("Strafe Aggressiveness",&bp.strafe_aggressiveness,  0.00f,  1.00f, "%.2f");
        ImGui::SliderFloat("Headshot Bias",        &bp.headshot_bias,          0.00f,  0.90f, "%.2f");
        if (ImGui::SmallButton("Reset to Preset")) {
            dc.apply_difficulty_preset(dc.difficulty);
        }
        ImGui::TreePop();
    }

    ImGui::Spacing();
    if (app.duel.active()) {
        if (ImGui::Button("Restart Duel")) app.start_duel();
        ImGui::SameLine();
        if (ImGui::Button("Stop Duel")) app.stop_duel();
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.45f, 0.90f, 1.0f, 1.0f), "Score %d - %d (R%d)",
                           app.duel.player_rounds(), app.duel.bot_rounds(), app.duel.round_number());
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.76f, 0.28f, 0.20f, 0.95f));
        if (ImGui::Button("Start 1v1 Duel")) app.start_duel();
        ImGui::PopStyleColor();
        if (app.duel.last_summary().valid) {
            ImGui::SameLine();
            if (ImGui::Button("Last Duel Summary")) app.duel_summary_open = true;
        }
    }
    if (!app.duel_status.empty()) {
        ImGui::TextDisabled("%s", app.duel_status.c_str());
    }
}

void draw_trainer_overlays_and_windows(SandboxApp& app, int win_w, int win_h) {
    draw_trainer_live_overlay(app, win_w, win_h);
    draw_duel_live_overlay(app, win_w, win_h);
    draw_trainer_report_window(app, win_w, win_h);
    draw_trainer_trends_window(app, win_w, win_h);
    draw_duel_summary_window(app, win_w, win_h);
}

} // namespace sb
