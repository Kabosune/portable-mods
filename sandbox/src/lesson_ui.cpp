#include "lesson_ui.h"

#include "parkour_ui.h"
#include "titanfall_ui.h"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace sb {

namespace {

constexpr ImU32 kInk  = IM_COL32(248, 251, 255, 255);
constexpr ImU32 kSoft = IM_COL32(205, 217, 232, 235);
constexpr ImU32 kGood = IM_COL32(120, 226, 255, 255);
constexpr ImU32 kBad  = IM_COL32(255, 160, 74, 255);
constexpr ImU32 kKey[kLessonKeys] = {IM_COL32(255, 214, 92, 255), IM_COL32(150, 236, 140, 255), IM_COL32(236, 160, 255, 255), IM_COL32(130, 190, 255, 255)};
constexpr const char* kAction[kLessonKeys] = {"Jump", "Crouch", "Grapple", "Forward"};

// The buttons of a lesson
struct KeySet {
    int n = 0, id[kLessonKeys] = {};
    explicit KeySet(const MovementLesson& l) {
        for (int i = 0; i < kLessonKeys; ++i)
            if (l.keys & (1u << i)) id[n++] = i;
    }
};

struct Pen {
    ImDrawList* dl;
    float       unit = ImGui::GetFontSize();
    ImVec2 size(const char* t, float k = 1.0f, float wrap = 0.0f) const { return ImGui::GetFont()->CalcTextSizeA(unit * k, FLT_MAX, wrap, t); }
    void text(float x, float y, ImU32 col, const char* t, float k = 1.0f, float wrap = 0.0f) const {
        dl->AddText(ImGui::GetFont(), unit * k, ImVec2(x, y), col, t, nullptr, wrap);
    }
    void centered(float cx, float y, ImU32 col, const char* t, float k = 1.0f) const { text(cx - size(t, k).x * 0.5f, y, col, t, k); }
};

const char* pad_name(int button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH:          return "A / Cross";
    case SDL_GAMEPAD_BUTTON_EAST:           return "B / Circle";
    case SDL_GAMEPAD_BUTTON_WEST:           return "X / Square";
    case SDL_GAMEPAD_BUTTON_NORTH:          return "Y / Triangle";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK:     return "L3";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK:    return "R3";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:  return "LB / L1";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "RB / R1";
    case SDL_GAMEPAD_BUTTON_DPAD_UP:        return "D-pad Up";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:      return "D-pad Down";
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:      return "D-pad Left";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:     return "D-pad Right";
    default:                                return "?";
    }
}

bool crouch_toggles(const SandboxApp& app, int device) {
    const ControlBindings& b = app.input.bindings;
    return device == 2 ? app.touch.crouch_toggle() : device == 1 ? b.pad_crouch_toggle : b.crouch_toggle;
}

// ---- Button prompts: a box per button. Pressed = filled, thicker, and it says so

float prompts_height(const Pen& p) { return p.unit * 2.9f; }

void draw_prompts(const SandboxApp& app, const Pen& p, float x, float y, float w, const bool held[kLessonKeys]) {
    const KeySet keys(app.lesson.lesson());
    const float gap = p.unit * 0.5f, bw = std::min(p.unit * 16.0f, (w - gap * static_cast<float>(keys.n - 1)) / static_cast<float>(keys.n)), bh = prompts_height(p) - p.unit * 0.2f;
    for (int n = 0; n < keys.n; ++n) {
        const int  i = keys.id[n];
        const bool down = held[i];
        const ImVec2 a(x + (bw + gap) * static_cast<float>(n), y), b(a.x + bw, y + bh);
        const float round = p.unit * 0.35f;
        p.dl->AddRectFilled(a, b, down ? kKey[i] : IM_COL32(16, 24, 38, 215), round);
        p.dl->AddRect(a, b, down ? kInk : kKey[i], round, 0, down ? 3.0f : 1.5f);
        const std::string key = lesson_key_label(app, static_cast<LessonKey>(i), app.lesson.device);
        float k = 1.45f;
        k *= std::min(1.0f, (bw - p.unit * 0.6f) / std::max(1.0f, p.size(key.c_str(), k).x));
        const ImU32 ink = down ? IM_COL32(12, 16, 24, 255) : kInk;
        const float cx = (a.x + b.x) * 0.5f;
        p.centered(cx, y + p.unit * 0.18f, ink, key.c_str(), k);
        char under[48];
        std::snprintf(under, sizeof(under), "%s%s", app.lesson.device == 2 ? "touch button" : kAction[i], down ? ": pressed" : "");
        p.centered(cx, y + p.unit * 1.65f, down ? ink : kSoft, under, 0.9f);
    }
}

// Only a fresh press turns you, and not every device has one
const char* tap_note(const SandboxApp& app) {
    if (app.lesson.lesson().keys != LE_FORWARD_KEY || app.lesson.device == 0) return nullptr;
    if (app.lesson.device == 2) return "On touch, let go of the move stick and push it forward again for every tap. That is hard at full speed.";
    return app.controller_lurch ? "Controller Lurch is on: flick the left stick forward for every tap."
                                : "A controller stick can't tap. Use a keyboard, or turn on Controller Lurch (Quake Move tab) and flick the stick.";
}

// ---- Timeline: the touch, the window after it, and when each button went down

float timeline_height(const Pen& p) { return p.unit * 4.0f; }

void draw_timeline(const Pen& p, const MovementLesson& l, const LessonRun& run, int zero, float now_sec, float x, float y, float w) {
    const float mid = y + p.unit * 1.95f, r = p.unit * 0.32f;
    const float from = l.line_ms[0], span = l.line_ms[1] - from;
    const auto at = [&](float ms) { return x + r + (w - 2.0f * r) * std::clamp((ms - from) / span, 0.0f, 1.0f); };
    const bool  next_tick = l.window_ms[1] <= 0.0f;
    const float tick = run.ms(1), win[2] = {next_tick ? 0.5f * tick : l.window_ms[0], next_tick ? 1.5f * tick : l.window_ms[1]};
    p.dl->AddRectFilled(ImVec2(at(win[0]), mid - p.unit * 0.55f), ImVec2(at(win[1]), mid + p.unit * 0.55f), IM_COL32(90, 220, 150, 130), 2.0f);
    p.dl->AddLine(ImVec2(x, mid), ImVec2(x + w, mid), kSoft, 2.0f);
    p.dl->AddLine(ImVec2(at(0.0f), mid - p.unit * 0.8f), ImVec2(at(0.0f), mid + p.unit * 0.8f), kInk, 3.0f);
    char text[64];
    std::snprintf(text, sizeof(text), next_tick ? "1 step: %.1f ms" : win[0] < 0.0f ? "+-%.0f ms" : "%.0f ms", next_tick ? tick : win[1]);
    p.text(at(win[1]) + p.unit * 0.25f, mid - p.unit * 1.0f, IM_COL32(150, 240, 185, 255), text, 0.8f);
    const auto name = [&] { // over the marks: an early press can be right there
        const ImVec2 size = p.size(l.origin_name, 0.9f);
        const ImVec2 a(std::max(x, at(0.0f) - size.x - p.unit * 0.3f), mid - p.unit * 1.05f);
        p.dl->AddRectFilled(a, ImVec2(a.x + size.x, a.y + size.y), IM_COL32(16, 24, 38, 235));
        p.text(a.x, a.y, kInk, l.origin_name, 0.9f);
    };
    if (zero < 0) return name();
    const int now = std::min(run.last(), static_cast<int>(now_sec * static_cast<float>(run.hz)));
    const KeySet keys(l);
    for (int n = 0; n < keys.n; ++n) {
        const int  i = keys.id[n];
        const bool above = n == 0;
        const uint32_t key = 1u << i;
        // The first press on the line, or the last one before it. The take-off at the start is no part of it
        int press = -1;
        for (int t = run.find(key, i == static_cast<int>(LessonKey::Forward) ? 1 : run.hz / 10); t >= 0 && t <= now; t = run.find(key, t + 1)) {
            if (run.ms(zero - t) > 500.0f) continue; // it was for something else
            press = t;
            if (run.ms(t - zero) >= from) break;
        }
        const bool let_go = i == static_cast<int>(LessonKey::Forward) && n > 0; // beside another button: when it went up counts
        if (let_go) {
            press = -1;
            for (int t = 1; t <= now; ++t)
                if (run.ticks[static_cast<size_t>(t - 1)].down[i] && !run.ticks[static_cast<size_t>(t)].down[i]) press = t;
        }
        if (press < 0) continue;
        int taps = 1;
        if (!let_go && i == static_cast<int>(LessonKey::Forward)) // every tap counts
            for (int t = run.find(key, press + 1); t >= 0 && t <= now && run.ms(t - zero) < l.line_ms[1]; t = run.find(key, t + 1), ++taps) {
                const ImVec2 dot(at(run.ms(t - zero)), y + p.unit * 0.42f);
                p.dl->AddLine(ImVec2(dot.x, dot.y + r), ImVec2(dot.x, mid), kKey[i], 2.0f);
                p.dl->AddCircleFilled(dot, r, kKey[i], 20);
            }
        const float ms = run.ms(press - zero), px = at(ms);
        const float row = above ? y + p.unit * 0.42f : mid + p.unit * 1.25f;
        p.dl->AddLine(ImVec2(px, above ? row + r : row - r), ImVec2(px, mid), kKey[i], 2.0f);
        if (above) p.dl->AddCircleFilled(ImVec2(px, row), r, kKey[i], 20);
        else        p.dl->AddRectFilled(ImVec2(px - r, row - r), ImVec2(px + r, row + r), kKey[i]);
        if (!let_go && i == static_cast<int>(LessonKey::Forward)) {
            std::snprintf(text, sizeof(text), "%s: %d %s, first %+.0f ms", kAction[i], taps, taps == 1 ? "tap" : "taps", ms);
            p.text(at(0.0f), mid + p.unit * 0.75f, kInk, text, 0.9f);
            continue;
        }
        std::snprintf(text, sizeof(text), "%s %+.0f ms", let_go ? "Forward let go" : kAction[i], ms);
        const float tw = p.size(text, 0.9f).x;
        const float tx = px + r * 1.6f + tw > x + w ? px - r * 1.6f - tw : px + r * 1.6f;
        p.text(tx, row - p.unit * 0.45f, kInk, text, 0.9f);
    }
    name();
    const float t = 1000.0f * now_sec - run.ms(zero);
    if (t > from && t < l.line_ms[1]) p.dl->AddLine(ImVec2(at(t), mid - p.unit * 0.5f), ImVec2(at(t), mid + p.unit * 0.5f), IM_COL32(255, 255, 255, 150), 1.5f);
}

// Both next to each other, or one above the other where it is narrow
float aids_height(const Pen& p, float w) { return w > p.unit * 28.0f ? timeline_height(p) : prompts_height(p) + timeline_height(p); }

void draw_aids(const SandboxApp& app, const Pen& p, const LessonRun& run, int zero, float now_sec, const bool down[kLessonKeys], float x, float y, float w) {
    if (w > p.unit * 28.0f) {
        const float left = w * 0.42f;
        draw_prompts(app, p, x, y + p.unit * 0.5f, left, down);
        draw_timeline(p, app.lesson.lesson(), run, zero, now_sec, x + left + p.unit, y, w - left - p.unit);
    } else {
        draw_prompts(app, p, x, y, w, down);
        draw_timeline(p, app.lesson.lesson(), run, zero, now_sec, x, y + prompts_height(p), w);
    }
}

void speed_line(const MovementLesson& l, const LessonVerdict& v) {
    ImGui::Text("Speed: %.1f m/s %s, %.1f %s (%+.1f)", v.before, l.before_name, v.after, l.after_name, v.after - v.before);
}

void ghost_name(const SandboxApp& app, const Pen& p, const LessonTick& t, const char* name, ImU32 col, float w, float h, float up) {
    const Vec3 at = t.feet + Vec3{0.0f, 0.0f, 2.0f};
    const float* m = app.lesson.view_proj.m;
    const float cw = m[3] * at.x + m[7] * at.y + m[11] * at.z + m[15];
    if (cw < 0.1f) return;
    const float sx = (0.5f + 0.5f * (m[0] * at.x + m[4] * at.y + m[8] * at.z + m[12]) / cw) * w;
    const float sy = (0.5f - 0.5f * (m[1] * at.x + m[5] * at.y + m[9] * at.z + m[13]) / cw) * h - p.unit * (1.3f + up);
    const ImVec2 ts = p.size(name);
    const ImVec2 a(std::clamp(sx - ts.x * 0.5f, 4.0f, std::max(4.0f, w - ts.x - 4.0f)), std::max(4.0f, sy));
    p.dl->AddRectFilled(ImVec2(a.x - 5.0f, a.y - 2.0f), ImVec2(a.x + ts.x + 5.0f, a.y + ts.y + 2.0f), IM_COL32(8, 14, 24, 190), 4.0f);
    p.text(a.x, a.y, col, name);
}

// Buttons that share the width, in as many rows as the longest name needs
struct ButtonRow {
    int   per_row, n = 0;
    float bw;
    ButtonRow(int buttons, const char* longest) {
        const float full = ImGui::GetContentRegionAvail().x, gap = ImGui::GetStyle().ItemSpacing.x;
        const float least = ImGui::CalcTextSize(longest).x + 8.0f;
        per_row = std::clamp(static_cast<int>((full + gap) / (least + gap)), 1, buttons);
        if (per_row < buttons) per_row = std::min(per_row, (buttons + 1) / 2);
        bw = (full - gap * static_cast<float>(per_row - 1)) / static_cast<float>(per_row);
    }
    bool operator()(const char* label, bool on = true, bool strong = false) {
        if (n++ % per_row != 0) ImGui::SameLine();
        ImGui::BeginDisabled(!on);
        if (strong) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.52f, 0.33f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1.0f, ImGui::GetStyle().FramePadding.y)); // narrow phones
        const bool hit = ImGui::Button(label, ImVec2(bw, 0.0f));
        ImGui::PopStyleVar();
        if (strong) ImGui::PopStyleColor();
        ImGui::EndDisabled();
        return hit;
    }
};

void draw_demo_page(SandboxApp& app, const Pen& p) {
    LessonMode& m = app.lesson;
    const MovementLesson& l = m.lesson();
    const float w = ImGui::GetContentRegionAvail().x;
    ImGui::PushTextWrapPos(0.0f);
    if (m.watching()) {
        ImGui::TextUnformatted(l.intro);
        ImGui::TextUnformatted(l.how);
        ImGui::TextDisabled("%s", l.window_note);
        if (const char* note = tap_note(app)) ImGui::TextUnformatted(note);
    } else if (const int c = m.clip(); c >= 0) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(c == 0 ? kGood : kBad), "%s", l.clips[c].title);
        ImGui::TextUnformatted(l.clips[c].why);
        speed_line(l, m.results[static_cast<size_t>(c)]);
    }
    ImGui::PopTextWrapPos();
    if (m.comparing()) {
        for (const int c : {0, m.rival}) {
            const auto i = static_cast<size_t>(c);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(c == 0 ? kGood : kBad), "%s", l.clips[c].title);
            char leaves[48];
            std::snprintf(leaves, sizeof(leaves), "%.1f m/s %s", m.results[i].after, l.after_name);
            if (ImGui::CalcTextSize(l.clips[c].title).x + ImGui::CalcTextSize(leaves).x < w - 12.0f) ImGui::SameLine();
            ImGui::TextUnformatted(leaves);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            draw_timeline(p, l, m.demos[i], m.results[i].key_tick, m.clip_sec, at.x, at.y, w);
            ImGui::Dummy(ImVec2(w, timeline_height(p)));
        }
        return;
    }
    const size_t shown = static_cast<size_t>(std::max(0, m.clip()));
    const LessonTick t = m.demos[shown].at(m.clip_sec);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    draw_aids(app, p, m.demos[shown], m.results[shown].key_tick, m.clip_sec, t.down, at.x, at.y + p.unit * 0.3f, w);
    ImGui::Dummy(ImVec2(w, aids_height(p, w) + p.unit * 0.2f));
}

void draw_try_page(SandboxApp& app, float s) {
    LessonMode& m = app.lesson;
    ImGui::PushTextWrapPos(0.0f);
    if (m.finished) {
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kGood), "Lesson finished: %d good ones.", kLessonGoodTries);
        if (m.practice_speed < 1.0f) ImGui::TextUnformatted("Pick a faster practice speed and go on, or leave.");
    } else {
        ImGui::Text("Paused. Good ones: %d of %d.", std::min(m.good_tries, kLessonGoodTries), kLessonGoodTries);
    }
    ImGui::PopTextWrapPos();
    const float label_w = ImGui::CalcTextSize("Practice speed").x + 22.0f * s;
    static const char* const kSpeeds[] = {"25%", "50%", "100%"};
    int speed = 0;
    for (int i = 0; i < 3; ++i)
        if (std::fabs(m.practice_speed - kLessonSpeeds[i]) < std::fabs(m.practice_speed - kLessonSpeeds[speed])) speed = i;
    if (choice_row("Practice speed", label_w, kSpeeds, 3, speed)) m.practice_speed = kLessonSpeeds[speed];
    static const char* const kGhosts[] = {"Follow it", "Race it", "Hide it"};
    choice_row("Ghost", label_w, kGhosts, static_cast<int>(LessonGhost::Count), m.ghost);
}

} // namespace

std::string lesson_key_label(const SandboxApp& app, LessonKey key, int device) {
    const ControlBindings& b = app.input.bindings;
    const int i = static_cast<int>(key);
    if (key == LessonKey::Forward && device != 0) return device == 2 ? "Move stick" : "Left stick";
    if (device == 2) return kAction[i];
    if (device == 1) return pad_name(std::array{b.pad_jump, b.pad_crouch, b.pad_grapple}[static_cast<size_t>(i)]);
    return key_short_label(std::array{b.jump, b.crouch, b.grapple, b.move_forward}[static_cast<size_t>(i)]);
}

void draw_lesson_list(SandboxApp& app) {
    ImGui::TextWrapped("Each lesson shows a move, then the right way and the usual mistakes from your own view, then you try it, slowly at first. "
                       "It uses its own game's movement. Yours comes back when you leave.");
    const Pen p{ImGui::GetWindowDrawList()};
    int open = -1;
    for (const qm_preset_id_t game : {QM_PRESET_TITANFALL2, QM_PRESET_APEX_LEGENDS}) {
        int count = 0, done = 0;
        for (int i = 0; i < movement_lesson_count(); ++i) {
            if (movement_lesson(i).preset != game) continue;
            ++count;
            done += app.lesson.done_bits >> i & 1;
        }
        if (count == 0) continue;
        char head[64];
        std::snprintf(head, sizeof(head), "%s: %d of %d finished", game == QM_PRESET_APEX_LEGENDS ? "Apex Legends" : "Titanfall 2", done, count);
        ImGui::SeparatorText(head);
        for (int i = 0; i < movement_lesson_count(); ++i) {
            const MovementLesson& l = movement_lesson(i);
            if (l.preset != game) continue;
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float  w = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight();
            ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
            if (ImGui::Button(l.name, ImVec2(w, 0.0f))) open = i;
            ImGui::PopStyleVar();
            if (app.lesson.done_bits >> i & 1) { // a tick and the word
                const float x = at.x + w - p.size("Finished").x - p.unit * 0.5f, y = at.y + h * 0.5f, u = p.unit;
                p.text(x, at.y + (h - u) * 0.5f, kGood, "Finished");
                const ImVec2 tick[3] = {ImVec2(x - u * 1.05f, y), ImVec2(x - u * 0.75f, y + u * 0.28f), ImVec2(x - u * 0.3f, y - u * 0.32f)};
                p.dl->AddPolyline(tick, 3, kGood, 0, std::max(2.0f, u * 0.14f));
            }
            ImGui::TextWrapped("%s", l.intro);
            ImGui::Spacing();
        }
    }
    if (open >= 0) app.enter_lesson(open);
}

void draw_lesson_hud(const SandboxApp& app, int win_w, int win_h) {
    const LessonMode& m = app.lesson;
    const float w = static_cast<float>(win_w), h = static_cast<float>(win_h);
    if (m.comparing()) {
        const Pen p{ImGui::GetBackgroundDrawList()};
        const LessonTick good = m.demos[0].at(m.clip_sec), bad = m.demos[static_cast<size_t>(m.rival)].at(m.clip_sec);
        ghost_name(app, p, good, "Correct", kGood, w, h, 1.6f);
        ghost_name(app, p, bad, "Incorrect", kBad, w, h, 0.0f);
        return;
    }
    if (m.clip() >= 0 || (m.trying() && !app.ui_open)) { // where you look is half of most moves
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        for (const float r : {2.5f, 1.5f}) dl->AddCircleFilled(ImVec2(w * 0.5f, h * 0.5f), r * app.ui_layout_scale, r > 2.0f ? IM_COL32(0, 0, 0, 160) : kInk);
    }
    if (!m.trying() || app.ui_open) return;
    const Pen p{ImGui::GetForegroundDrawList()};
    const float pad = p.unit * 0.6f, bw = std::min(app.touch_controls_enabled && w > h ? w * 0.7f : w - 12.0f, p.unit * 44.0f), inner = bw - 2.0f * pad;
    const float x = (w - bw) * 0.5f, top = app.touch_controls_enabled ? app.touch.top_pills_bottom_y() + 6.0f : 8.0f;

    char head[160], under[200] = "";
    ImU32 col = kInk;
    if (m.result.done) {
        const float gain = m.result.after - m.result.before;
        std::snprintf(head, sizeof(head), "%s %s", m.result.good() ? "Good!" : "Not yet.", m.result.text.c_str());
        std::snprintf(under, sizeof(under), "%s%s%.1f m/s %s (%+.1f).", m.result.tip.c_str(), m.result.tip.empty() ? "" : " ", m.result.after, m.lesson().after_name, gain);
        col = m.result.good() ? kGood : kBad;
    } else {
        std::snprintf(head, sizeof(head), "%s", m.lesson().how);
    }
    char state[360];
    const std::string jump = lesson_key_label(app, LessonKey::Jump, m.device);
    const char* const menu = m.device == 2 ? "MENU" : m.device == 1 ? "Start" : "Esc";
    int n = 0;
    if (!m.running) n = std::snprintf(state, sizeof(state), "Press %s to go.   ", jump.c_str());
    n += std::snprintf(state + n, sizeof(state) - static_cast<size_t>(n), "Good: %d of %d   Speed: %.0f%%   %s: pause or leave", std::min(m.good_tries, kLessonGoodTries),
                       kLessonGoodTries, 100.0f * m.practice_speed, menu);
    if (const char* note = tap_note(app)) std::snprintf(state + n, sizeof(state) - static_cast<size_t>(n), "   %s", note);
    else if ((m.lesson().keys & LE_CROUCH_KEY) && crouch_toggles(app, m.device)) std::snprintf(state + n, sizeof(state) - static_cast<size_t>(n), "   Crouch is a toggle: one press is enough.");

    const float h1 = p.size(head, 1.15f, inner).y, h2 = under[0] ? p.size(under, 1.0f, inner).y : 0.0f, h3 = p.size(state, 0.9f, inner).y;
    const float bh = pad * 2.0f + h1 + h2 + h3 + p.unit * 0.5f + aids_height(p, inner);
    p.dl->AddRectFilled(ImVec2(x, top), ImVec2(x + bw, top + bh), IM_COL32(8, 14, 24, 165), p.unit * 0.4f);
    float y = top + pad;
    p.text(x + pad, y, col, head, 1.15f, inner);
    y += h1;
    if (under[0]) p.text(x + pad, y, kInk, under, 1.0f, inner);
    y += h2 + p.unit * 0.1f;
    p.text(x + pad, y, kSoft, state, 0.9f, inner);
    y += h3 + p.unit * 0.4f;
    const bool running = m.running && !m.attempt.ticks.empty();
    draw_aids(app, p, m.attempt, m.result.key_tick, m.attempt.length_sec(), running ? m.attempt.ticks.back().down : m.keys_down, x + pad, y, inner);
}

void draw_lesson_panel(SandboxApp& app, int win_w, int win_h) {
    LessonMode& m = app.lesson;
    const MovementLesson& l = m.lesson();
    const float s = std::max(1.0f, app.ui_layout_scale);
    const float w = static_cast<float>(win_w), h = static_cast<float>(win_h);
    const float top = app.touch_controls_enabled ? app.touch.top_pills_bottom_y() + 6.0f : 8.0f;
    const float ww = std::min(w - 12.0f, ImGui::GetFontSize() * 48.0f);
    const bool trying = m.trying();
    ImGui::SetNextWindowPos(ImVec2(w * 0.5f, trying ? std::max(top, h * 0.3f) : h - 6.0f), ImGuiCond_Always, ImVec2(0.5f, trying ? 0.0f : 1.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(ww, 0.0f), ImVec2(ww, std::max(120.0f, h - (trying ? std::max(top, h * 0.3f) : top) - 6.0f)));
    ImGui::Begin("Lesson##panel", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetWindowFocus();
        if (app.controller_ui_focus) ImGui::SetNavCursorVisible(true);
    }
    const Pen p{ImGui::GetWindowDrawList()};
    const char* const part = m.watching() ? "Watch" : m.clip() >= 0 ? "Your view" : m.comparing() ? "Side by side" : "Try it";
    char step[24], title[96];
    std::snprintf(step, sizeof(step), "%d / %d", m.page + 1, m.pages());
    std::snprintf(title, sizeof(title), "%s   %s", l.name, part);
    ImGui::TextUnformatted(ImGui::CalcTextSize(title).x + ImGui::CalcTextSize(step).x < ImGui::GetContentRegionAvail().x - 8.0f ? title : part);
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(step).x);
    ImGui::TextDisabled("%s", step);
    ImGui::Separator();

    int  go = -1;
    bool leave = false;
    if (trying) {
        draw_try_page(app, s);
        ButtonRow button(3, "Practise more");
        if (button(m.finished ? "Practise more" : "Continue", true, true)) {
            app.ui_open = false;
            app.controller_ui_focus = false;
        }
        if (ImGui::IsWindowAppearing()) ImGui::SetItemDefaultFocus();
        if (button("Watch again")) go = 0;
        if (button("Leave lesson")) leave = true;
    } else {
        draw_demo_page(app, p);
        const bool compare = m.comparing();
        ButtonRow button(compare ? 7 : 6, "Speed 100%");
        if (button("Back", m.page > 0)) go = m.page - 1;
        if (button("Again")) m.clip_sec = 0.0f;
        if (button("Next", true, true)) go = m.page + 1;
        if (ImGui::IsWindowAppearing()) ImGui::SetItemDefaultFocus();
        if (compare && button("Another")) {
            m.rival    = m.rival % (l.clip_count - 1) + 1;
            m.clip_sec = 0.0f;
        }
        char speed[32];
        std::snprintf(speed, sizeof(speed), "Speed %.0f%%###speed", 100.0f * m.clip_speed);
        if (button(speed)) m.clip_speed = m.clip_speed > 0.9f ? 0.25f : m.clip_speed * 2.0f;
        if (button("Try it")) go = m.pages() - 1;
        if (button("Leave")) leave = true;
    }
    ImGui::End();
    if (go >= 0) app.lesson_go_to(go);
    if (leave) app.leave_lesson();
}

} // namespace sb
