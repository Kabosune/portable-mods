#include "parkour_ui.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sb {

namespace {

constexpr ImU32 kInk    = IM_COL32(248, 251, 255, 255);
constexpr ImU32 kSoft   = IM_COL32(222, 232, 244, 215);
constexpr ImU32 kGold   = IM_COL32(255, 214, 112, 255);
constexpr ImU32 kCharge = IM_COL32(110, 226, 255, 245);

struct Pen {
    ImDrawList* dl;
    float       unit; // normal text size (px)

    ImVec2 size(const char* text, float k) const { return ImGui::GetFont()->CalcTextSizeA(unit * k, FLT_MAX, 0.0f, text); }
    float centered(const char* text, float cx, float y, float k, ImU32 col) const {
        const ImVec2 ts = size(text, k);
        const float  x  = cx - ts.x * 0.5f;
        const ImU32  shade = IM_COL32(4, 10, 20, (col >> IM_COL32_A_SHIFT) * 170 / 255);
        const float  off = std::max(1.0f, unit * k * 0.05f);
        dl->AddText(ImGui::GetFont(), unit * k, ImVec2(x + off, y + off), shade, text);
        dl->AddText(ImGui::GetFont(), unit * k, ImVec2(x, y), col, text);
        return y + ts.y;
    }
};

void format_time(char* buf, size_t n, float sec) {
    const int minutes = static_cast<int>(sec) / 60;
    if (minutes > 0) std::snprintf(buf, n, "%d:%05.2f", minutes, sec - 60.0f * static_cast<float>(minutes));
    else             std::snprintf(buf, n, "%.2f s", sec);
}

// Climbs count height, everything else the way along the course
const char* unit(const ParkourOptions& o) { return o.style == PKG_STYLE_CLIMB ? "m up" : "m"; }

void format_best(char* buf, size_t n, const ParkourOptions& o, float best) {
    if (best <= 0.0f) std::snprintf(buf, n, "none yet");
    else if (o.course)  format_time(buf, n, best);
    else              std::snprintf(buf, n, "%.0f %s", best, unit(o));
}

// A dot to aim with, and one arc per grapple use around it: bright = ready, filling = coming back.
void draw_aim(const SandboxApp& app, ImDrawList* dl, float cx, float cy, float s) {
    if (!app.grapple_active()) return;
    dl->AddCircleFilled(ImVec2(cx, cy), 2.8f * s, IM_COL32(4, 10, 20, 150), 16);
    dl->AddCircleFilled(ImVec2(cx, cy), 1.8f * s, kInk, 16);
    const gr_params_t& gp = app.active_gr_params();
    const int   uses = std::clamp(gr_max_charges(&gp), 1, 4);
    const float have = gp.cooldown_scale <= 0.001f ? static_cast<float>(uses)
                                                   : app.gr_state.power / std::max(0.01f, gp.power_cost);
    const float r = 15.0f * s, gap = 0.34f;
    const float span = 2.0f * kPi / static_cast<float>(uses) - gap;
    for (int i = 0; i < uses; ++i) {
        // First use on the left, filling clockwise from the bottom
        const float a0   = kPi * 0.5f + gap * 0.5f + static_cast<float>(i) * (span + gap);
        const float fill = std::clamp(have - static_cast<float>(i), 0.0f, 1.0f);
        const bool  ready = fill >= 0.999f;
        dl->PathArcTo(ImVec2(cx, cy), r, a0, a0 + span, 20);
        dl->PathStroke(IM_COL32(4, 10, 20, 110), 0, 4.0f * s);
        if (fill <= 0.01f) continue;
        dl->PathArcTo(ImVec2(cx, cy), r, a0, a0 + span * fill, 20);
        dl->PathStroke(ready ? kCharge : IM_COL32(236, 242, 250, 135), 0, (ready ? 2.4f : 1.6f) * s);
    }
    // The hook would catch what is under the dot
    if (app.gr_state.phase == GR_IDLE && app.gr_state.preview_in_range && have >= 1.0f) {
        dl->AddCircle(ImVec2(cx, cy), 5.5f * s, kCharge, 20, 1.6f * s);
    }
}

const char* style_name(const ParkourOptions& o) { return pkg_style_name(static_cast<PkgCourseStyle>(o.style)); }

const char* board_name(int board) {
    board %= kParkourBoardsPerStyle;
    return board == kParkourBoardFree ? "Grapple-free" : board == kParkourBoardCustom ? "Custom grapple" : "Grapple";
}

void draw_result(const SandboxApp& app, const Pen& pen, float w, float h) {
    const ParkourMode& pk = app.parkour;
    const float cx = w * 0.5f;
    const float a  = std::clamp(pk.phase_sec / 0.15f, 0.0f, 1.0f);
    pen.dl->AddRectFilled(ImVec2(0, 0), ImVec2(w, h), IM_COL32(6, 12, 24, static_cast<int>(150 * a)));

    const bool gate = pk.phase == ParkourPhase::Finished;
    char big[48], line[160], best[32], time[32];
    format_time(time, sizeof(time), pk.time_sec);
    if (gate) std::snprintf(big, sizeof(big), "%s", time);
    else      std::snprintf(big, sizeof(big), "%.0f %s", pk.distance, unit(pk.run));

    float y = std::max(h * 0.20f, app.touch_controls_enabled ? app.touch.top_pills_bottom_y() + 8.0f : 0.0f);
    y = pen.centered(gate ? "FINISHED" : "INTO THE VOID", cx, y, 1.3f, gate ? IM_COL32(130, 245, 165, 255) : kSoft) + pen.unit * 0.3f;
    y = pen.centered(big, cx, y, 4.0f, pk.new_best || (pk.new_course_best && pk.course_best_before > 0.0f) ? kGold : kInk) + pen.unit * 0.4f;
    // Endless: the furthest on this board. Course: this exact course first, then the best over all seeds
    const char* const tier = pkg_difficulty_name(static_cast<PkgDifficulty>(pk.run.difficulty));
    if (pk.run.course) {
        if (gate && pk.new_course_best && pk.course_best_before > 0.0f) {
            format_time(best, sizeof(best), pk.course_best_before);
            std::snprintf(line, sizeof(line), "New best on this course, was %s", best);
        } else if (pk.course_best_before > 0.0f) {
            format_time(best, sizeof(best), pk.course_best_before);
            std::snprintf(line, sizeof(line), "Best on this course %s", best);
        } else {
            std::snprintf(line, sizeof(line), gate ? "First time on this course" : "No time on this course yet");
        }
        y = pen.centered(line, cx, y, 1.3f, gate && pk.new_course_best ? kGold : kSoft) + pen.unit * 0.2f;
        if (pk.current_best() > 0.0f) {
            format_time(best, sizeof(best), pk.current_best());
            std::snprintf(line, sizeof(line), pk.new_best ? "Fastest %s course so far" : "Fastest %s course %s", tier, best);
            y = pen.centered(line, cx, y, 1.0f, pk.new_best ? kGold : kSoft);
        }
    } else if (pk.new_best) {
        if (pk.best_before > 0.0f) {
            format_best(best, sizeof(best), pk.run, pk.best_before);
            std::snprintf(line, sizeof(line), "New best, was %s", best);
        } else {
            std::snprintf(line, sizeof(line), "First best");
        }
        y = pen.centered(line, cx, y, 1.3f, kGold);
    } else {
        format_best(best, sizeof(best), pk.run, pk.current_best());
        std::snprintf(line, sizeof(line), "Best %s", best);
        y = pen.centered(line, cx, y, 1.3f, kSoft);
    }
    y += pen.unit * 0.7f;
    if (gate) std::snprintf(line, sizeof(line), "Top speed %.1f m/s", pk.top_speed);
    else if (pk.run.course) std::snprintf(line, sizeof(line), "of %.0f %s     Time %s     Top speed %.1f m/s", pk.finish_distance(), unit(pk.run), time, pk.top_speed);
    else      std::snprintf(line, sizeof(line), "Time %s     Top speed %.1f m/s", time, pk.top_speed);
    y = pen.centered(line, cx, y, 1.15f, kInk) + pen.unit * 0.35f;
    std::snprintf(line, sizeof(line), "%s     %s %s     %s     Seed %s", style_name(pk.run), pkg_difficulty_name(static_cast<PkgDifficulty>(pk.run.difficulty)),
                  pk.run.course ? "Course" : "Endless", board_name(pk.run.board()), pk.seed_text.c_str());
    y = pen.centered(line, cx, y, 1.0f, kSoft) + pen.unit * 1.2f;

    if (app.touch_controls_enabled) return; // two big buttons do it there
    const char* rst_prompt = app.input.bindings.is_esdf()
        ? "T  same course          N  new course          Esc  menu"
        : "R  same course          N  new course          Esc  menu";
    y = pen.centered(rst_prompt, cx, y, 1.15f, kInk) + pen.unit * 0.4f;
    if (app.input.has_gamepad()) pen.centered("A  same course          Y  new course          Start  menu", cx, y, 1.15f, kSoft);
}

// One row of the menu: a label and a set of buttons, one of them chosen. Works the same for mouse, touch and controller.
bool choice_row(const char* label, float label_w, const char* const* names, int count, int& value, float keep_free = 0.0f) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine(label_w);
    const float gap = ImGui::GetStyle().ItemSpacing.x * 0.6f;
    const float bw  = (ImGui::GetContentRegionAvail().x - keep_free - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
    bool changed = false;
    ImGui::PushID(label);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1.0f, ImGui::GetStyle().FramePadding.y)); // narrow phones
    for (int i = 0; i < count; ++i) {
        if (i > 0) ImGui::SameLine(0.0f, gap);
        const bool on = value == i;
        ImGui::PushStyleColor(ImGuiCol_Button, on ? ImVec4(0.92f, 0.42f, 0.12f, 1.0f) : ImVec4(0.17f, 0.23f, 0.32f, 1.0f));
        if (ImGui::Button(names[i], ImVec2(bw, 0.0f)) && !on) {
            value   = i;
            changed = true;
        }
        ImGui::PopStyleColor();
    }
    ImGui::PopStyleVar();
    ImGui::PopID();
    return changed;
}

// Six digits that step up with a tap, click or controller button, for players without a keyboard.
// Without a keyboard they fit beside the choice, which saves small screens a row.
float seed_digit_width() { return ImGui::GetFrameHeight() * 1.15f; }
void seed_editor(ParkourOptions& o, float label_w, bool own_row, bool keyboard) {
    char digits[7] = "000000";
    const bool numeric = o.seed_text.size() <= 6 &&
                         std::all_of(o.seed_text.begin(), o.seed_text.end(), [](char c) { return c >= '0' && c <= '9'; });
    if (numeric) std::memcpy(digits + 6 - o.seed_text.size(), o.seed_text.data(), o.seed_text.size());
    if (own_row) {
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
        ImGui::SameLine(label_w);
    } else {
        ImGui::SameLine(0.0f, 10.0f);
    }
    const float bw = seed_digit_width();
    ImGui::PushID("digits");
    for (int i = 0; i < 6; ++i) {
        if (i > 0) ImGui::SameLine(0.0f, 4.0f);
        char lbl[8];
        std::snprintf(lbl, sizeof(lbl), "%c##%d", digits[i], i);
        if (ImGui::Button(lbl, ImVec2(bw, 0.0f))) {
            digits[i]   = digits[i] == '9' ? '0' : static_cast<char>(digits[i] + 1);
            o.seed_text = digits;
        }
    }
    ImGui::PopID();
    if (!keyboard) return;
    ImGui::SameLine();
    char buf[25];
    std::snprintf(buf, sizeof(buf), "%s", o.seed_text.c_str());
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputTextWithHint("##seed", "number or word", buf, sizeof(buf), ImGuiInputTextFlags_AutoSelectAll)) o.seed_text = buf;
}

} // namespace

void draw_parkour_hud(const SandboxApp& app, int win_w, int win_h) {
    const ParkourMode& pk = app.parkour;
    const float w = static_cast<float>(win_w), h = static_cast<float>(win_h), cx = w * 0.5f;
    const Pen pen{app.ui_open ? ImGui::GetBackgroundDrawList() : ImGui::GetForegroundDrawList(), ImGui::GetFontSize()};
    if (pk.phase == ParkourPhase::Menu) return;
    if (pk.has_result()) {
        draw_result(app, pen, w, h);
        return;
    }
    if (!app.show_hud) return;

    char buf[128], best[32];
    float y = app.touch_controls_enabled ? app.touch.top_pills_bottom_y() + 4.0f : 14.0f;
    const float record = pk.run.course ? pk.course_best_before : pk.current_best(); // on a course: this very course
    if (pk.run.course) {
        format_time(buf, sizeof(buf), pk.time_sec);
        y = pen.centered(buf, cx, y, 2.2f, kInk);
        std::snprintf(buf, sizeof(buf), "%.0f / %.0f %s", pk.distance, pk.finish_distance(), unit(pk.run));
        y = pen.centered(buf, cx, y, 1.1f, kSoft);
    } else {
        const bool ahead = record > 0.0f && pk.distance > record;
        std::snprintf(buf, sizeof(buf), "%.0f %s", pk.distance, unit(pk.run));
        y = pen.centered(buf, cx, y, 2.2f, ahead ? kGold : kInk);
    }
    if (record > 0.0f) {
        format_best(best, sizeof(best), pk.run, record);
        std::snprintf(buf, sizeof(buf), "best %s", best);
        y = pen.centered(buf, cx, y, 1.0f, IM_COL32(222, 232, 244, 165));
    }
    if (pk.phase == ParkourPhase::Ready) {
        std::snprintf(buf, sizeof(buf), "%s     %s %s     %s     Seed %s", style_name(pk.run), pkg_difficulty_name(static_cast<PkgDifficulty>(pk.run.difficulty)),
                      pk.run.course ? "Course" : "Endless", board_name(pk.run.board()), pk.seed_text.c_str());
        y = pen.centered(buf, cx, h * 0.30f, 1.1f, kSoft);
        pen.centered("Go when you are ready", cx, y + 4.0f, 1.4f, kInk);
    }
    const float safe_b = app.touch_controls_enabled ? app.touch.ctx().settings.safe_bottom * h : 0.0f;
    std::snprintf(buf, sizeof(buf), "%.1f m/s", pk.speed);
    pen.centered(buf, cx, h - safe_b - pen.unit * 2.6f, 1.6f, kSoft);
    draw_aim(app, pen.dl, cx, h * 0.5f, std::max(1.0f, app.ui_layout_scale));
}

void draw_parkour_menu(SandboxApp& app, int win_w, int win_h) {
    ParkourMode& pk = app.parkour;
    ParkourOptions& o = pk.options;
    const float s = std::max(1.0f, app.ui_layout_scale);
    const float w = static_cast<float>(win_w), h = static_cast<float>(win_h);
    const float top = app.touch_controls_enabled ? app.touch.top_pills_bottom_y() + 6.0f : 12.0f;
    const float ww  = std::min(w - 16.0f, 620.0f * s);
    ImGui::SetNextWindowPos(ImVec2(w * 0.5f, app.touch_controls_enabled ? top : h * 0.5f), ImGuiCond_Always,
                            ImVec2(0.5f, app.touch_controls_enabled ? 0.0f : 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(ww, 0.0f), ImVec2(ww, std::max(120.0f, h - top - 8.0f)));
    if (ImGui::IsWindowAppearing()) ImGui::SetNextWindowFocus();
    ImGui::Begin("Parkour##menu", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetWindowFocus();
        if (app.controller_ui_focus) ImGui::SetNavCursorVisible(true); // or the first D-pad press only shows it
    }

    const bool paused  = pk.phase != ParkourPhase::Menu;
    const bool changed = paused && !o.same_run_settings(pk.run);
    const float label_w = ImGui::CalcTextSize("Difficulty").x + 26.0f * s;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float full = ImGui::GetContentRegionAvail().x;
    const ImVec4 go(0.12f, 0.58f, 0.34f, 1.0f);

    if (paused) ImGui::Text("Paused at %.0f %s     Seed %s", pk.distance, unit(pk.run), pk.seed_text.c_str());
    else        ImGui::TextUnformatted("PARKOUR     Fall into the void and the run is over.");

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f * s, 8.0f * s));
    ImGui::PushStyleColor(ImGuiCol_Button, go);
    const bool main_pressed = ImGui::Button(paused ? "Resume" : "Play", ImVec2(paused ? (full - 2.0f * gap) * 0.4f : -1.0f, 0.0f));
    ImGui::SetItemDefaultFocus();
    ImGui::PopStyleColor();
    if (main_pressed) app.parkour_play();
    if (paused) {
        ImGui::SameLine();
        if (ImGui::Button("Same course", ImVec2((full - 2.0f * gap) * 0.3f, 0.0f))) {
            app.parkour_restart(false);
            app.parkour_play();
        }
        ImGui::SameLine();
        if (ImGui::Button("New course", ImVec2(-1.0f, 0.0f))) {
            pk.phase = ParkourPhase::Menu; // a run from the menu: a typed seed counts again
            app.parkour_play();
        }
    }
    ImGui::PopStyleVar();
    ImGui::Separator();

    bool edited = false;
    const char* styles[PKG_STYLE_COUNT];
    for (int i = 0; i < PKG_STYLE_COUNT; ++i) styles[i] = pkg_style_name(static_cast<PkgCourseStyle>(i));
    edited |= choice_row("Style", label_w, styles, PKG_STYLE_COUNT, o.style);

    const char* const types[] = {"With grapple", "Grapple-free"};
    int type = o.grapple_free ? 1 : 0;
    edited |= choice_row("Grapple", label_w, types, 2, type);
    o.grapple_free = type == 1;
    if (!kParkourGrappleSpotsReady && !o.grapple_free) {
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
        ImGui::SameLine(label_w);
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.92f, 1.0f), "Grapple spots are coming soon.");
    }

    const char* const diffs[] = {pkg_difficulty_name(PKG_VERY_EASY), pkg_difficulty_name(PKG_EASY), pkg_difficulty_name(PKG_MEDIUM),
                                 pkg_difficulty_name(PKG_HARD)};
    edited |= choice_row("Difficulty", label_w, diffs, 4, o.difficulty);

    const char* const modes[] = {"Endless", "With a finish"};
    int mode = o.course ? 1 : 0;
    edited |= choice_row("Mode", label_w, modes, 2, mode);
    o.course = mode == 1;

    const char* const seeds[] = {"Random", "Fixed"};
    int seed = o.fixed_seed ? 1 : 0;
    const bool beside = o.fixed_seed && app.touch_controls_enabled && ww > 500.0f;
    if (choice_row("Seed", label_w, seeds, 2, seed, beside ? 6.0f * (seed_digit_width() + 4.0f) + 10.0f : 0.0f)) {
        edited = true;
        if (seed == 1 && paused) o.seed_text = pk.seed_text; // most often: keep the course just played
    }
    o.fixed_seed = seed == 1;
    if (o.fixed_seed && (beside || !app.touch_controls_enabled || ww <= 500.0f)) { // the frame it is chosen, the row has no room yet
        const std::string before = o.seed_text;
        seed_editor(o, label_w, !beside, !app.touch_controls_enabled);
        edited |= before != o.seed_text;
    }

    const char* const grapples[] = {parkour_grapple_name(ParkourGrapple::Half), parkour_grapple_name(ParkourGrapple::Original),
                                    parkour_grapple_name(ParkourGrapple::Unlimited), parkour_grapple_name(ParkourGrapple::Custom)};
    if (!o.grapple_free) {
        int grapple = static_cast<int>(o.grapple);
        edited |= choice_row("Cooldown", label_w, grapples, static_cast<int>(ParkourGrapple::Count), grapple);
        o.grapple = static_cast<ParkourGrapple>(grapple);
    }
    if (!o.grapple_free && o.grapple == ParkourGrapple::Custom) {
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
        ImGui::SameLine(label_w);
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::SliderFloat("##recharge", &o.grapple_recharge, 0.0f, 2.0f,
                           o.grapple_recharge > 0.0f ? "Recharge Time %.2fx" : "Unlimited uses", ImGuiSliderFlags_AlwaysClamp);
        edited |= ImGui::IsItemDeactivatedAfterEdit();
    }

    char best[32];
    format_best(best, sizeof(best), o, o.course ? pk.best_time[o.difficulty][o.board()] : pk.best_distance[o.difficulty][o.board()]);
    const char* note = o.grapple_free                           ? "Legs only."
                       : o.grapple_board() == kParkourBoardCustom ? "Faster than half has its own bests."
                       : o.grapple == ParkourGrapple::Half      ? "Two uses, back in half the original time."
                                                                : "Recharge Time 1 is the original.";
    if (o.course) {
        // The course that Play or Same course would start again, when it is known
        const float here = paused || o.fixed_seed ? pk.course_time(o, o.fixed_seed ? o.seed_text : pk.seed_text) : 0.0f;
        if (here > 0.0f) {
            char mine[32];
            format_time(mine, sizeof(mine), here);
            ImGui::Text("This course: %s", mine);
            ImGui::SameLine();
        }
    }
    ImGui::Text("Best%s: %s", o.grapple_board() == kParkourBoardCustom ? " (custom grapple)" : "", best);
    ImGui::SameLine();
    ImGui::TextDisabled("%s", changed ? "Changes count from the next run." : note);

    ImGui::Separator();
    if (ImGui::Button("Settings", ImVec2((full - gap) * 0.5f, 0.0f))) pk.tuning = true;
    ImGui::SameLine();
    if (ImGui::Button("Leave Parkour", ImVec2(-1.0f, 0.0f))) {
        app.leave_parkour();
        app.ui_open = false;
    }
    if (edited) pk.save();
    ImGui::End();
}

} // namespace sb
