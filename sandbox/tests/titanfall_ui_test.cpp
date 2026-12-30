// Headless test of the Titanfall 2 settings tab: drawing any page changes nothing, links open the right page, and thousands of
// random clicks and drags leave settings that are in range and survive saving.

#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "titanfall_ui.h"

#include "imgui.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace sb;

int g_pass = 0, g_fail = 0;
void check(bool ok, const char* what, int n = 0) {
    ok ? ++g_pass : ++g_fail;
    if (!ok) std::fprintf(stderr, "[FAIL] %s (%d)\n", what, n);
}

std::string saved(const SandboxApp& a) {
    return serialize_sandbox_settings_ini(a.capture_settings());
}

constexpr int kSlideBoostOnly = 1000, kResetOnly = 1001;

void frame(SandboxApp& a, float width, ImVec2 mouse, bool down, int other = -1) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(width, 2400.0f);
    io.DeltaTime = 1.0f / 60.0f;
    io.AddMousePosEvent(mouse.x, mouse.y);
    io.AddMouseButtonEvent(0, down);
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(width, 2400.0f));
    ImGui::Begin("tab", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
    if (other == kSlideBoostOnly) draw_slide_boost(a); // as the Quake Move and the Apex & Grapple tab do
    else if (other == kResetOnly) draw_reset_everything(a); // as the top of the menu does
    else if (other >= 0) draw_movement_tunes(a, static_cast<qm_preset_id_t>(other)); // as the Quake Move tab does
    else            draw_titanfall_tab(a);
    ImGui::End();
    ImGui::Render();
}

} // namespace

int main() {
    SandboxApp app;
    app.settings_autosave   = false;
    app.adv_persist_to_disk = false;
    if (!app.init_headless()) return 1;
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    unsigned char* pixels = nullptr;
    int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);

    // Looking around changes nothing, whatever the movement and gun in use
    const ImVec2 away(-100.0f, -100.0f);
    for (const qm_preset_id_t preset : {QM_PRESET_TITANFALL2, QM_PRESET_APEX_LEGENDS, QM_PRESET_QUAKE_VQ3, QM_PRESET_TITANFALL2_CLASSIC}) {
        app.set_qm_preset(preset);
        const WeaponId gun = app.current_weapon;
        const std::string before = saved(app);
        for (int page = 0; page < static_cast<int>(TitanfallPage::Count); ++page)
            for (const bool only : {false, true})
                for (const float width : {320.0f, 480.0f, 900.0f}) {
                    app.titanfall_page = page;
                    app.titanfall_only_changed = only;
                    for (int i = 0; i < 3; ++i) frame(app, width, away, false);
                }
        check(saved(app) == before && app.qm_preset == preset && app.current_weapon == gun, "drawing changes nothing", preset);
    }
    app.titanfall_only_changed = false;
    app.set_qm_preset(QM_PRESET_TITANFALL2);

    // Random clicks and drags on every page, at three widths and with other movements in use
    std::mt19937 rng(20);
    auto pick = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
    int most = 0;
    for (int round = 0; round < 240; ++round) {
        const float width = round % 3 == 0 ? 320.0f : (round % 3 == 1 ? 492.0f : 900.0f);
        const int other = round % 6 == 5 ? round / 6 % QM_PRESET_COUNT : -1;
        app.titanfall_page = round % static_cast<int>(TitanfallPage::Count);
        app.titanfall_only_changed = round % 7 == 6;
        if (round % 11 == 0) app.set_qm_preset(static_cast<qm_preset_id_t>(round / 11 % QM_PRESET_COUNT));
        for (int click = 0; click < 25; ++click) {
            ImVec2 at(pick(0.0f, width), pick(0.0f, click % 2 ? 700.0f : 2400.0f));
            frame(app, width, at, false, other);
            for (int i = 0; i < 4; ++i) {
                frame(app, width, at, true, other);
                at.x += pick(-60.0f, 60.0f);
            }
            frame(app, width, at, false, other);
        }
        InputFrame in{};
        in.move_forward = 1.0f;
        in.fire_held = in.fire_pressed = true;
        for (int i = 0; i < 5; ++i) app.step_frame(in, 1.0f / 60.0f);
        most = std::max(most, app.titanfall_changes());
        const std::string now = saved(app);
        SandboxSettings back{};
        check(deserialize_sandbox_settings_ini(now, back) && serialize_sandbox_settings_ini(back) == now, "saved and loaded again", round);
        check(std::isfinite(app.cam_yaw_rad) && std::isfinite(app.player_char.feet_pos.x) && std::isfinite(app.pilot.out.spread_deg), "still sane", round);
    }
    check(most > 30, "the clicks reached the settings", most);

    // The drill button names the key that is bound
    {
        const auto drill = [&](const char* text) { check(drill_button_label(app) == std::string(text) + "###drill_start", text); };
        app.reset_all_defaults();
        app.teleport(TeleportId::AimingRange);
        drill("Start Drill (J)");
        app.input.bindings.bookmark_save = SDL_SCANCODE_K;
        drill("Start Drill (K)");
        app.start_drill();
        drill("Restart Drill (K)");
        app.input.bindings.bookmark_save = SDL_SCANCODE_G;
        drill("Restart Drill (G)"); // no grenades in a drill
        app.stop_drill();
        drill("Start Drill (no key)"); // here G throws
        check(std::string(action_key_label(app, SDL_SCANCODE_K)) == "K", "other keys keep their name");
    }

    // Slide Boost is one choice, wherever it is picked
    {
        app.reset_all_defaults();
        app.set_qm_preset(QM_PRESET_TITANFALL2);
        check(!app.slide_boost_classic && app.titanfall_changes() == 0, "no cooldown by default", app.titanfall_changes());
        const auto click = [&](ImVec2 at, int other) {
            frame(app, 492.0f, at, false, other);
            frame(app, 492.0f, at, true, other);
            frame(app, 492.0f, at, false, other);
            frame(app, 492.0f, at, false, other);
        };
        const auto popup = [] { return ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup); };
        for (int i = 0; i < 3; ++i) frame(app, 492.0f, away, false, kSlideBoostOnly);
        const float line = ImGui::GetTextLineHeightWithSpacing();
        click(ImVec2(40.0f, 18.0f), kSlideBoostOnly);
        check(popup(), "the shared dropdown opens");
        click(ImVec2(40.0f, 18.0f + 2.4f * line), kSlideBoostOnly);
        check(app.slide_boost_classic, "Classic picked in the shared dropdown");
        app.step_frame(InputFrame{}, 1.0f / 60.0f);
        check(!app.qm_params.slide_no_cooldown && app.titanfall_changes() == 1, "the Titanfall 2 tab and the movement have it at once", app.titanfall_changes());
        // The Titanfall 2 page with only the changes shows just this row; pick No cooldown there
        app.titanfall_page = static_cast<int>(TitanfallPage::Movement);
        app.titanfall_only_changed = true;
        int picked_at = -1;
        for (int y = 20; y < 700 && picked_at < 0; y += 8) {
            app.titanfall_only_changed = true; // the click before may have switched it off
            for (int i = 0; i < 2; ++i) frame(app, 492.0f, away, false);
            click(ImVec2(120.0f, static_cast<float>(y)), -1);
            if (popup()) {
                click(ImVec2(120.0f, static_cast<float>(y) + 1.4f * line), -1);
                if (!app.slide_boost_classic) picked_at = y;
            }
            if (popup()) click(ImVec2(480.0f, 2300.0f), -1);
        }
        app.step_frame(InputFrame{}, 1.0f / 60.0f);
        check(picked_at > 0 && app.qm_params.slide_no_cooldown && app.pilot_preset_active(), "No cooldown picked in the Titanfall 2 tab", picked_at);
        app.titanfall_only_changed = false;
        app.slide_boost_classic = true;
        app.set_qm_preset(QM_PRESET_APEX_LEGENDS);
        check(app.slide_boost_classic, "another movement keeps the choice");
    }

    // What the menu changes is saved by itself, and a new start reads it from the file
    for (const bool close_menu : {true, false}) {
        app.reset_all_defaults();
        app.set_qm_preset(QM_PRESET_TITANFALL2);
        app.fullscreen = app.fullscreen_persisted; // the file keeps the player's own choice of this one
        app.settings_path = "titanfall_ui_test_settings.ini";
        std::remove(app.settings_path.c_str());
        app.reset_settings_autosave();
        app.settings_autosave = app.ui_open = true;
        app.tick_settings_autosave(false);
        app.slide_any_direction = true;
        app.slide_boost_classic = close_menu;
        app.set_unlimited_ammo(true);
        app.set_pilot_skill(PilotSkill::Stim);
        app.blasts.self_push = 2.0f;
        app.select_nade(GN_SATCHEL);
        if (close_menu) app.ui_open = false;
        for (int i = 0; i < 25; ++i) app.tick_settings_autosave(false), SDL_Delay(close_menu ? 0 : 50);
        SandboxApp next;
        next.adv_persist_to_disk = false;
        next.settings_path = app.settings_path;
        check(next.init_headless(), "a new start", close_menu);
        next.load_settings();
        check(next.slide_any_direction, "Slide In Any Direction survives a new start", close_menu);
        check(next.slide_boost_classic == close_menu, "and so does Slide Boost, either way", close_menu);
        check(next.unlimited_ammo && next.stim_chosen() && next.blasts.self_push == 2.0f && next.nades.kind == GN_SATCHEL, "and so do the ammo, skill, push and grenade", close_menu);
        const std::string was = saved(app), now = saved(next);
        std::istringstream one(was), two(now);
        for (std::string x, y; std::getline(one, x) && std::getline(two, y);)
            if (x != y) std::printf("       %s -> %s\n", x.c_str(), y.c_str());
        check(was == now, "and everything else", close_menu);
        next.shutdown();
        app.settings_autosave = app.ui_open = false;
        std::remove(app.settings_path.c_str());
    }
    app.reset_all_defaults();

    // Reset Everything: whatever the settings file can hold goes back, in every tab, and only after the question
    {
        SandboxApp fresh; // a new player
        fresh.settings_autosave = fresh.adv_persist_to_disk = false;
        check(fresh.init_headless(), "a new player");
        fresh.reset_all_defaults();
        const std::string plain = saved(app);
        const auto lines = [](const std::string& ini) {
            std::vector<std::string> out;
            std::istringstream in(ini);
            for (std::string l; std::getline(in, l);) out.push_back(l);
            return out;
        };
        const auto differ = [&](const std::string& a, const std::string& b, bool print) {
            const std::vector<std::string> x = lines(a), y = lines(b);
            int n = x.size() != y.size();
            for (size_t i = 0; i < std::min(x.size(), y.size()); ++i)
                if (x[i] != y[i]) { ++n; if (print) std::printf("       %s -> %s\n", x[i].c_str(), y[i].c_str()); }
            return n;
        };
        int keys = 0, moved = 0;
        std::string untouched;
        for (int way = 0; way < 2; ++way) { // every number a little up, then a little down: a value at one end moves the other way
            std::ostringstream other;
            for (const std::string& l : lines(plain)) {
                const size_t eq = l.find('=');
                char* end = nullptr;
                const double v = eq == std::string::npos ? 0.0 : std::strtod(l.c_str() + eq + 1, &end);
                if (eq == std::string::npos || end == l.c_str() + eq + 1 || *end) { other << l << "\n"; continue; }
                const bool whole = l.find('.', eq) == std::string::npos;
                other << l.substr(0, eq + 1) << (whole ? (way == 0 ? v + 1.0 : (v == 1.0 ? 0.0 : v - 1.0)) : (way == 0 ? v * 1.1 + 0.05 : v * 0.8)) << "\n";
            }
            SandboxSettings s{};
            deserialize_sandbox_settings_ini(other.str(), s);
            app.apply_settings(s, false);
            const std::string changed = saved(app);
            keys = static_cast<int>(lines(plain).size());
            const int n = differ(plain, changed, false);
            moved = std::max(moved, n);
            app.adv_trainer_cfg.seed += 5;
            app.duel_cfg.first_to_rounds += 1;
            app.hud_expanded = !app.hud_expanded;
            const float record = app.apex_course.best_time_sec = 31.5f;
            for (int i = 0; i < 3; ++i) frame(app, 492.0f, away, false, kResetOnly);
            const auto click = [&](float x, float y) {
                for (const bool down : {false, true, false, false}) frame(app, 492.0f, ImVec2(x, y), down, kResetOnly);
            };
            const float text = 2.0f * ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y;
            click(40.0f, 18.0f);
            check(app.ask_reset_everything && saved(app).size() > 0 && differ(changed, saved(app), false) <= 1, "it asks first", way);
            click(200.0f, 18.0f + text); // Cancel
            check(!app.ask_reset_everything && app.duel_cfg.first_to_rounds != DuelConfig{}.first_to_rounds, "Cancel changes nothing", way);
            click(40.0f, 18.0f);
            click(40.0f, 18.0f + text); // Yes
            check(!app.ask_reset_everything && app.duel_cfg.first_to_rounds == DuelConfig{}.first_to_rounds && app.adv_trainer_cfg.seed == AdvTrainerConfig{}.seed, "Yes resets what no file keeps", way);
            check(app.apex_course.best_time_sec == record, "a best time stays", way);
            check(app.blasts.armour.on, "the armoured targets are on again", way);
            SandboxSettings now = app.capture_settings();
            const SandboxSettings def{};
            now.apex_course_best_sec = def.apex_course_best_sec, now.apex_course_best_stim_sec = def.apex_course_best_stim_sec, now.tower_best = def.tower_best;
            std::copy(std::begin(def.gear_course_best), std::end(def.gear_course_best), std::begin(now.gear_course_best));
            std::copy(&def.gear_dummies_best[0][0], &def.gear_dummies_best[0][0] + 2 * MG_PRESET_COUNT, &now.gear_dummies_best[0][0]);
            std::copy(std::begin(def.maneuver.course_best), std::end(def.maneuver.course_best), std::begin(now.maneuver.course_best));
            std::copy(&def.maneuver.dummies_best[0][0], &def.maneuver.dummies_best[0][0] + 2 * MG_PRESET_COUNT, &now.maneuver.dummies_best[0][0]);
            std::copy(&def.maneuver.flow_best[0][0][0], &def.maneuver.flow_best[0][0][0] + 6 * MG_PRESET_COUNT, &now.maneuver.flow_best[0][0][0]);
            check(differ(saved(fresh), serialize_sandbox_settings_ini(now), true) == 0, "every saved setting is back at its default", way);
            app.apex_course.best_time_sec = 0.0f;
        }
        fresh.shutdown();
        std::printf("       Reset Everything: %d of %d lines of the settings file were changed and came back\n", moved, keys);
        check(moved > keys / 2, "most settings were really changed", moved);
    }

    // The tab's reset covers all it shows
    app.reset_titanfall();
    check(app.titanfall_changes() == 0, "reset", app.titanfall_changes());
    for (int id = 0; id < Tuning::count(TunePart::Movement); ++id) check(!app.tuning.changed({TunePart::Movement, QM_PRESET_TITANFALL2}, id), "movement reset", id);

    std::printf("titanfall_ui_test: %d passed, %d failed (most changes at once %d)\n", g_pass, g_fail, most);
    ImGui::DestroyContext();
    return g_fail ? 1 : 0;
}
