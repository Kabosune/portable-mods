#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"

#include "imgui_touch.h"
#include "sandbox_app.h"
#include "shader_preamble.h"
#include "lesson_ui.h"
#include "titanfall_ui.h"
#include "ui_hud.h"

#include <SDL3/SDL.h>
#if defined(__ANDROID__)
#  include <SDL3/SDL_main.h>
#endif
#if defined(__EMSCRIPTEN__)
#  include <emscripten/emscripten.h>
#  include <emscripten/html5.h>
#endif
#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_opengl3.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>

struct CliOptions {
    int         width         = 1280;
    int         height        = 720;
    int         smoke_frames  = 0;
    bool        free_mouse    = false;      // --free-mouse / SANDBOX_FREE_MOUSE=1 / any smoke run (desktop): hidden
                                            // window, real mouse never captured, input from messages to the window
    std::string screenshot_path;
    std::string mode          = "fps";      // fps | fpv
    std::string fpv_view      = "fpv";      // fpv | chase | los
    std::string teleport      = "hub";      // hub | movement | aim | fpv | trainer | duel | apex_playground | apex_course
    bool        rope_bot      = false;      // --rope-bot PRESET: rope-swing mode that swings by itself
    std::string rope_preset;
    bool        gear_bot      = false;      // --gear-bot PRESET: Maneuver Gear that flies by itself
    std::string gear_preset;
    std::string preset;                     // vq3 | cpma | hl | apex | deadlock | custom
    float       parkour_at = -1.0f;         // --parkour-at <m>: stand this far along the first stretch (captures)
    std::string lesson;                     // --lesson <name>: open that movement lesson
    bool        lesson_list = false;        // --lesson without a name: open the list
    int         lesson_page = 1;            // --lesson-page <N>: at its Nth page (captures)
    std::string parkour_seed;               // --parkour-seed <text>: with --mode parkour, run this seed at once
    std::string parkour_style;              // --parkour-style mixed|walls|climb: with --mode parkour, choose this course style
    std::string ui_tab;                     // sandbox | move | weighty | freeaim | fpv | trainer | pogo | apex
    std::string fpv_data_dir;
    bool        ui_open       = false;
    bool        assist_overlay = false;
    bool        debug_ellipse = false;
    int         ascii_mode    = 0;     // --ascii-mode [edges]: 1 = ASCII mode, 2 = + edge strokes
    bool        fullscreen    = false;      // --fullscreen: force fullscreen for this run
    bool        windowed      = false;      // --windowed: force a window for this run (not saved)
    bool        gyro_advanced = false;      // --ui-gyro-advanced: expand gyro Advanced + Diagnostics
    int         player_gyro   = -1;         // --player-set-gyro off|always|aiming: change Gyro Mode at frame 30
    int         player_flick  = -1;         // --player-set-flick 0|1: change Flick Stick at frame 30
                                            // (both act like a player's menu change, so they are remembered)
    bool        touch_ui      = false;
    bool        demo_stick    = false;
    bool        flick_stick   = false;      // --flick-stick: enable Flick Stick for this run
    std::vector<std::string> tune;          // --tune tune_gun_r201_clip=40: a line of the settings file, for this run
    std::string ui_scroll_to;               // --ui-scroll-to gyro|flick|mouse|range|drills: scroll panel to that section
    float       demo_stick_x  = 0.0f;
    float       demo_stick_y  = 0.0f;
    // Aiming Range strafe dummy & drills
    std::string dummy;                      // on | off
    std::string dummy_pattern;              // static | strafe | walk
    int         dummy_dist    = 0;          // 10 | 25 | 50 (single row)
    std::string dummy_rows;                 // e.g. "10,25,50"
    int         dummy_per_row = 0;          // 1..3
    std::string grenade;                    // frag | arc | firestar | ...: gn_type.key
    std::string weapon;                     // auto | battle | sniper
    std::string skill;                      // --skill grapple|stim
    bool        ads_hold      = false;      // hold ADS (scripted captures)
    int         force_original_aim = -1;    // free-aim Force Original Aim: -1 keep (default ON), 0 / 1 force
    int         dummy_seed    = -1;
    std::string range_bot;                  // head | body | drill | discs (scripted aim + fire for captures)
    int         range_bot_shots = -1;       // --range-bot-shots N: stop the scripted bot after N shots
    std::string disc_launchers;             // --disc-launchers near|far|both
    bool        no_gamepad = false;         // --no-gamepad: ignore connected controllers (clean captures)
    float       disc_size = 0.0f;           // --disc-size <radius m>
    std::string drill;                      // grid | track | ladder (auto-start)
    std::string drill_difficulty;           // easy | standard | hard
    float       drill_duration = 0.0f;
    int         drill_seed    = -1;
    std::string ui_focus;                   // range | drills
    // Phase 3: Advanced Aim Trainer CLI flags
    std::string adv_scenario;               // static | dynamic | precise | reactive | speed | evasive | vertical | movement | brush
    std::string adv_difficulty;             // easy | standard | hard
    float       adv_duration  = 0.0f;
    float       adv_countdown = -1.0f;
    int         adv_seed      = -1;
    bool        adv_adaptive  = false;
    bool        adv_bot       = false;
    bool        show_report   = false;
    bool        show_trends   = false;
    bool        seed_demo_history = false;
    // Phase 4: 1v1 Duel Arena CLI flags
    bool        duel_start        = false;
    std::string duel_difficulty;            // easy | medium | hard | pro
    int         duel_rounds       = 0;
    bool        armour_target = false;      // the armoured targets of the Aiming Range are on
    std::string duel_bot_weapon;            // auto | battle | sniper | shotgun
    float       duel_countdown    = -1.0f;
    int         duel_seed         = -1;
    bool        duel_player_bot   = false;
    bool        duel_show_summary = false;
};

// --skill and ?skill=stim: the skill, with the movement it belongs to. A place with a movement of its own comes after this and wins
static void apply_link_skill(sb::SandboxApp& app, const CliOptions& cli) {
    sb::PilotSkill skill{};
    if (!sb::pilot_skill_from_key(cli.skill.c_str(), skill)) return;
    app.set_pilot_skill(skill);
    if (!app.pilot_preset_active()) app.set_qm_preset(app.pilot_preset());
}

static CliOptions parse_cli(int argc, char** argv) {
    CliOptions o{};
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return (i + 1 < argc) ? argv[++i] : ""; };
        if (a == "--width")              o.width = std::max(320, std::atoi(next().c_str()));
        else if (a == "--height")        o.height = std::max(240, std::atoi(next().c_str()));
        else if (a == "--smoke-frames")  o.smoke_frames = std::max(0, std::atoi(next().c_str()));
        else if (a == "--free-mouse")    o.free_mouse = true;
        else if (a == "--screenshot")    o.screenshot_path = next();
        else if (a == "--mode")          o.mode = next();
        else if (a == "--rope-bot")      { o.mode = "rope"; o.rope_bot = true; o.rope_preset = next(); }
        else if (a == "--gear-bot")      { if (o.mode.rfind("gear", 0) != 0) o.mode = "gear"; o.gear_bot = true; o.gear_preset = next(); }
        else if (a == "--fpv-view")      o.fpv_view = next();
        else if (a == "--teleport")      o.teleport = next();
        else if (a == "--preset")        o.preset = next();
        else if (a == "--ui-tab")        o.ui_tab = next();
        else if (a == "--lesson")        { o.lesson_list = true; if (i + 1 < argc && argv[i + 1][0] != '-') o.lesson = next(); }
        else if (a == "--lesson-page")   o.lesson_page = std::atoi(next().c_str());
        else if (a == "--parkour-seed")  o.parkour_seed = next();
        else if (a == "--parkour-style") o.parkour_style = next();
        else if (a == "--parkour-at")    o.parkour_at = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--fpv-data-dir")  o.fpv_data_dir = next();
        else if (a == "--ui-open")       o.ui_open = true;
        else if (a == "--debug-ellipse") o.debug_ellipse = true;
        else if (a == "--assist-overlay") o.assist_overlay = true;
        else if (a == "--ascii-mode") {
            o.ascii_mode = 1;
            if (i + 1 < argc && std::string(argv[i + 1]) == "edges") { o.ascii_mode = 2; ++i; }
        }
        else if (a == "--fullscreen")    o.fullscreen = true;
        else if (a == "--windowed")      o.windowed = true;
        else if (a == "--ui-gyro-advanced") o.gyro_advanced = true;
        else if (a == "--player-set-gyro") {
            const std::string v = next();
            o.player_gyro = (v == "always") ? WA_GYRO_ALWAYS : (v == "aiming") ? WA_GYRO_AIMING : WA_GYRO_OFF;
        }
        else if (a == "--player-set-flick") o.player_flick = (next() == "1") ? 1 : 0;
        else if (a == "--touch-ui")      o.touch_ui = true;
        else if (a == "--flick-stick")   o.flick_stick = true;
        else if (a == "--tune")          o.tune.push_back(next());
        else if (a == "--ui-scroll-to")  o.ui_scroll_to = next();
        else if (a == "--dummy")         o.dummy = next();
        else if (a == "--dummy-pattern") o.dummy_pattern = next();
        else if (a == "--dummy-dist")    o.dummy_dist = std::atoi(next().c_str());
        else if (a == "--dummy-seed")    o.dummy_seed = std::max(0, std::atoi(next().c_str()));
        else if (a == "--dummy-rows")    o.dummy_rows = next();
        else if (a == "--dummy-per-row") o.dummy_per_row = std::atoi(next().c_str());
        else if (a == "--weapon")        o.weapon = next();
        else if (a == "--grenade")       o.grenade = next();
        else if (a == "--armour-target") o.armour_target = true;
        else if (a == "--skill")         o.skill = next();
        else if (a == "--ads-hold")      o.ads_hold = true;
        else if (a == "--force-original-aim") o.force_original_aim = 1;
        else if (a == "--no-force-original-aim") o.force_original_aim = 0; // free-aim live (default is ON)
        else if (a == "--range-bot")     o.range_bot = next();
        else if (a == "--range-bot-shots") o.range_bot_shots = std::atoi(next().c_str());
        else if (a == "--disc-launchers") o.disc_launchers = next();
        else if (a == "--no-gamepad")    o.no_gamepad = true;
        else if (a == "--disc-size")     o.disc_size = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--drill")         o.drill = next();
        else if (a == "--drill-difficulty") o.drill_difficulty = next();
        else if (a == "--drill-duration") o.drill_duration = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--drill-seed")    o.drill_seed = std::max(0, std::atoi(next().c_str()));
        else if (a == "--ui-focus")      o.ui_focus = next();
        else if (a == "--adv-scenario")  o.adv_scenario = next();
        else if (a == "--adv-difficulty") o.adv_difficulty = next();
        else if (a == "--adv-duration")  o.adv_duration = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--adv-countdown") o.adv_countdown = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--adv-seed")      o.adv_seed = std::max(0, std::atoi(next().c_str()));
        else if (a == "--adv-adaptive")  o.adv_adaptive = true;
        else if (a == "--adv-bot")       o.adv_bot = true;
        else if (a == "--show-report")   o.show_report = true;
        else if (a == "--show-trends")   o.show_trends = true;
        else if (a == "--seed-demo-history") o.seed_demo_history = true;
        else if (a == "--duel-start")        o.duel_start = true;
        else if (a == "--duel-difficulty")   o.duel_difficulty = next();
        else if (a == "--duel-rounds")       o.duel_rounds = std::atoi(next().c_str());
        else if (a == "--duel-bot-weapon")   o.duel_bot_weapon = next();
        else if (a == "--duel-countdown")    o.duel_countdown = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--duel-seed")         o.duel_seed = std::max(0, std::atoi(next().c_str()));
        else if (a == "--duel-player-bot")   o.duel_player_bot = true;
        else if (a == "--duel-show-summary") o.duel_show_summary = true;
        else if (a == "--demo-stick") {
            const std::string val = next();
            float sx = 0.0f, sy = 0.0f;
            if (std::sscanf(val.c_str(), "%f,%f", &sx, &sy) == 2) {
                o.demo_stick   = true;
                o.demo_stick_x = std::clamp(sx, -1.0f, 1.0f);
                o.demo_stick_y = std::clamp(sy, -1.0f, 1.0f);
            }
        }
    }
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
    o.free_mouse = false; // the web build has its own switch in shell.html (?free-mouse)
#else
    const char* env = SDL_getenv("SANDBOX_FREE_MOUSE");
    if (o.smoke_frames > 0 || (env && *env && std::strcmp(env, "0") != 0)) o.free_mouse = true;
#endif
    return o;
}

static int parse_ui_tab_index(const std::string& name) {
    if (name == "sandbox") return 0;
    if (name == "move" || name == "quake") return 1;
    if (name == "weighty" || name == "weighty-aim") return 2;
    if (name == "freeaim" || name == "free-aim") return 3;
#if SB_WITH_FPV
    if (name == "fpv" || name == "drone") return 4;
#endif
    if (name == "trainer" || name == "adv" || name == "advanced") return 5;
#if SB_WITH_POGO
    if (name == "pogo" || name == "pogo-action") return 6;
#endif
    if (name == "apex" || name == "grapple" || name == "apex-grapple") return 7;
    if (name == "parkour") return 9;
    if (name == "lessons") return sb::kLessonTab;
    if (name == "web" || name == "web-swing") return 11;
    if (name == "rope" || name == "rope-swing") return 8;
    if (name == "gear" || name == "maneuver-gear") return 10;
    if (name == "wallride" || name == "wall-ride") return 12;
    if (name.rfind("titanfall", 0) == 0) return sb::kTitanfallTab; // titanfall, or titanfall-<page>
    return -1;
}

static sb::AdvScenarioId parse_adv_scenario(const std::string& name) {
    if (name == "dynamic")  return sb::AdvScenarioId::DynamicClicking;
    if (name == "precise")  return sb::AdvScenarioId::PreciseTracking;
    if (name == "reactive") return sb::AdvScenarioId::ReactiveTracking;
    if (name == "speed")    return sb::AdvScenarioId::SpeedSwitching;
    if (name == "evasive")  return sb::AdvScenarioId::EvasiveSwitching;
    if (name == "vertical") return sb::AdvScenarioId::VerticalFlicks;
    if (name == "movement") return sb::AdvScenarioId::MovementAiming;
    if (name == "brush")    return sb::AdvScenarioId::BrushStroke;
    return sb::AdvScenarioId::StaticClicking;
}

static bool load_android_imgui_font(float mobile_scale) {
    bool loaded_ttf = false;
#if defined(__ANDROID__)
    ImGuiIO& io = ImGui::GetIO();
    static const char* kAndroidFonts[] = {
        "/system/fonts/Roboto-Regular.ttf",
        "/system/fonts/DroidSans.ttf",
    };
    for (const char* path : kAndroidFonts) {
        if (FILE* f = std::fopen(path, "rb")) {
            std::fclose(f);
            if (io.Fonts->AddFontFromFileTTF(path, 16.0f * mobile_scale) != nullptr) {
                loaded_ttf = true;
                break;
            }
        }
    }
#else
    (void)mobile_scale;
#endif
    return loaded_ttf;
}

struct LifecycleWatchCtx {
    sb::SandboxApp*    app               = nullptr;
    std::mutex*        mtx               = nullptr;
    std::atomic<bool>* in_background     = nullptr;
    std::atomic<bool>* terminating       = nullptr;
    std::atomic<bool>* reset_clock_flag  = nullptr;
};

static bool SDLCALL android_lifecycle_event_watch(void* userdata, SDL_Event* e) {
    auto* ctx = static_cast<LifecycleWatchCtx*>(userdata);
    if (!ctx || !ctx->app || !e) return true;

    switch (e->type) {
    case SDL_EVENT_WILL_ENTER_BACKGROUND: {
        std::lock_guard<std::mutex> lock(*ctx->mtx);
        ctx->app->on_enter_background();
#if defined(__ANDROID__)
        ctx->app->save_settings();
#endif
        break;
    }
    case SDL_EVENT_DID_ENTER_BACKGROUND: {
        ctx->in_background->store(true, std::memory_order_release);
        std::lock_guard<std::mutex> lock(*ctx->mtx);
        ctx->app->on_enter_background();
        break;
    }
    case SDL_EVENT_WILL_ENTER_FOREGROUND: {
        std::lock_guard<std::mutex> lock(*ctx->mtx);
        ctx->app->touch.clear_all();
        break;
    }
    case SDL_EVENT_DID_ENTER_FOREGROUND: {
        {
            std::lock_guard<std::mutex> lock(*ctx->mtx);
            ctx->app->on_enter_foreground();
        }
        ctx->reset_clock_flag->store(true, std::memory_order_release);
        ctx->in_background->store(false, std::memory_order_release);
        break;
    }
    case SDL_EVENT_TERMINATING: {
#if defined(__EMSCRIPTEN__)
        // SDL3 sends TERMINATING from the page's beforeunload, which the player can cancel ("Stay on
        // page" after an accidental Ctrl+W). Latching app_terminating here froze the simulation for
        // the rest of the session. Web settings auto-save on menu close / slider release; flush any
        // pending change here (best effort). The shell clears held input through sb_web_reset_input()
        // from its own beforeunload handler.
        {
            std::lock_guard<std::mutex> lock(*ctx->mtx);
            ctx->app->flush_settings_autosave();
        }
        break;
#endif
        std::lock_guard<std::mutex> lock(*ctx->mtx);
        ctx->app->on_enter_background();
#if defined(__ANDROID__)
        ctx->app->save_settings();
#endif
        ctx->terminating->store(true, std::memory_order_release);
        break;
    }
    default:
        break;
    }
    return true;
}

struct MainLoopState {
    CliOptions        cli{};
    SDL_Window*       window = nullptr;
    SDL_GLContext     gl_ctx = nullptr;
    sb::SandboxApp    app{};

    bool              applied_fullscreen    = false;
    bool              cli_overrides_applied = false;
    bool              imgui_gp_active       = false;
    SDL_Gamepad*      imgui_gp_bound        = nullptr;
    bool              text_input_active     = false;

    Uint64            prev_ticks            = 0;
    double            tick_freq             = 1.0;
    bool              running               = true;
    std::mutex        lifecycle_mtx;
    std::atomic<bool> app_in_background{false};
    std::atomic<bool> app_terminating{false};
    std::atomic<bool> reset_clock_flag{false};
    LifecycleWatchCtx watch_ctx{};

    sb::TouchMouseGate       touch_mouse_gate{};
    bool                     touch_adapter_claimed_active = false;
    int64_t                  touch_adapter_claimed_fid    = 0;
    sb::ImGuiTouchController imgui_touch{};
    bool                     imgui_style_initialized      = false;
    bool                     imgui_style_is_touch         = false;
    bool                     imgui_font_loaded_at_scale   = false;
    float                    imgui_style_scale            = 1.0f;
    float                    android_font_scale           = 1.0f;
    int                      rendered_frames              = 0;
    bool                     gl_error_seen                = false;

    void sync_imgui_touch_style(float cur_ui_scale) {
        const bool want_touch = app.touch_ui_active();
#if defined(__ANDROID__)
        (void)cur_ui_scale;
        const float target_scale = android_font_scale;
#elif defined(__EMSCRIPTEN__)
        (void)cur_ui_scale;
        // Emscripten window dimensions are CSS pixels: 1.0 scale keeps text readable on phones.
        const float target_scale = 1.0f;
#else
        const float target_scale = want_touch ? std::clamp(cur_ui_scale * 1.10f, 1.05f, 1.75f) : 1.0f;
#endif
        if (!imgui_style_initialized || want_touch != imgui_style_is_touch ||
            std::fabs(target_scale - imgui_style_scale) > 0.02f) {
            sb::apply_sandbox_imgui_style(want_touch, target_scale, imgui_font_loaded_at_scale);
            imgui_style_initialized = true;
            imgui_style_is_touch    = want_touch;
            imgui_style_scale       = target_scale;
            app.ui_layout_scale     = want_touch ? target_scale : 1.0f;
        }
    }

#if defined(__EMSCRIPTEN__)
    bool              web_started             = false;
    bool              web_page_hidden         = false;
    bool              web_window_focused      = true;
    bool              web_pointer_locked      = false;
    bool              web_swallow_relock_click = false;
    bool              web_touch_style_applied = false;
    bool              web_settings_loaded     = false;
    bool              web_last_ui_open        = false;
    bool              web_last_touch_enabled  = false;

    bool query_web_pointer_locked() const {
        return EM_ASM_INT({
            return (typeof document !== 'undefined' &&
                    typeof Module !== 'undefined' &&
                    Module.canvas &&
                    document.pointerLockElement === Module.canvas) ? 1 : 0;
        }) != 0;
    }

    void request_web_pointer_lock() {
        EM_ASM({
            try {
                // shell.html's version asks for raw (unadjustedMovement) input where supported.
                if (typeof window.sbRequestCanvasPointerLock === 'function') {
                    window.sbRequestCanvasPointerLock();
                    return;
                }
                var c = (typeof Module !== 'undefined' && Module.canvas)
                    ? Module.canvas
                    : document.getElementById('canvas');
                if (!c || document.pointerLockElement === c || !c.requestPointerLock) return;
                try { c.focus({ preventScroll: true }); } catch (e) { try { c.focus(); } catch (_) {} }
                var p = c.requestPointerLock();
                if (p && typeof p.catch === 'function') {
                    p.catch(function () {});
                }
            } catch (e) {}
        });
    }

    void exit_web_pointer_lock() {
        EM_ASM({
            try {
                if (document.pointerLockElement && document.exitPointerLock) {
                    var p = document.exitPointerLock();
                    if (p && typeof p.catch === 'function') {
                        p.catch(function () {});
                    }
                }
            } catch (e) {}
        });
    }
#endif

    bool is_any_ui_open() const {
        return app.ui_open || app.adv_report_open || app.adv_trends_open ||
               app.duel_summary_open || app.weapon_list_open || app.touch_editor.active;
    }

    bool is_relative_mouse_active() const {
        const bool any_ui = is_any_ui_open();
#if defined(__ANDROID__)
        (void)any_ui;
        return false;
#elif defined(__EMSCRIPTEN__)
        return web_started && !web_page_hidden && web_pointer_locked &&
               !any_ui && !app.fpv_mode && !app.touch_controls_enabled;
#else
        return window && (cli.free_mouse || SDL_GetWindowRelativeMouseMode(window)) &&
               !any_ui && !app.fpv.overlay_wants_input() && !app.fpv_mode && !app.touch_controls_enabled;
#endif
    }

    void sync_imgui_mouse_flags(bool relative_active) {
        ImGuiIO& io = ImGui::GetIO();
        if (relative_active) {
            io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
        } else {
            io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
            SDL_ShowCursor();
        }
    }

    void sync_mouse_capture(bool allow_web_request = false) {
#if defined(__ANDROID__)
        (void)allow_web_request;
        SDL_SetWindowRelativeMouseMode(window, false);
        sync_imgui_mouse_flags(false);
#elif defined(__EMSCRIPTEN__)
        // Never leave SDL3's SDL_WINDOW_MOUSE_RELATIVE_MODE flag set on Emscripten: when pointer
        // lock exits (Alt+Tab / Esc / blur), SDL_PrivateSendMouseMotion() silently drops all
        // non-relative mouse motion whenever SDL_WINDOW_MOUSE_RELATIVE_MODE is still set, breaking
        // ImGui UI interaction, and SDL_SetWindowRelativeMouseMode(true) early-returns as a no-op.
        // SDL3's Emscripten pointerlockchange handler already emits relative xrel/yrel motion
        // whenever document.pointerLockElement === canvas.
        if (SDL_GetWindowRelativeMouseMode(window)) {
            SDL_SetWindowRelativeMouseMode(window, false);
        }
        web_pointer_locked = query_web_pointer_locked();
        const bool any_ui = is_any_ui_open();
        const bool want_capture = web_started && !web_page_hidden && !any_ui &&
                                  !app.fpv_mode && !app.touch_controls_enabled;
        if (!want_capture) {
            if (web_pointer_locked) {
                exit_web_pointer_lock();
                web_pointer_locked = query_web_pointer_locked();
            }
        } else if (allow_web_request && !web_pointer_locked) {
            request_web_pointer_lock();
            web_pointer_locked = query_web_pointer_locked();
        }
        sync_imgui_mouse_flags(want_capture && web_pointer_locked);
#else
        (void)allow_web_request;
        const SDL_WindowFlags wf = SDL_GetWindowFlags(window);
        const bool win_focused = (wf & SDL_WINDOW_INPUT_FOCUS) != 0 && (wf & SDL_WINDOW_MINIMIZED) == 0;
        const bool any_ui = is_any_ui_open();
        const bool want_capture = !any_ui && !app.fpv.overlay_wants_input() && !app.fpv_mode &&
                                  !app.touch_controls_enabled;
        if (cli.free_mouse) { // act captured, leave the real mouse alone
            sync_imgui_mouse_flags(want_capture);
            return;
        }
        const bool capture = win_focused && want_capture;
        SDL_SetWindowRelativeMouseMode(window, capture);
        sync_imgui_mouse_flags(capture && SDL_GetWindowRelativeMouseMode(window));
#endif
    }

    // True when nothing handles fingers directly, so ImGui (or the FPV overlay) needs SDL's simulated
    // mouse for the next touch: Touch Layout Editor, FPV overlay, desktop touchscreen outside menus.
    bool wants_touch_mouse() const {
        if (app.touch_editor.active || app.fpv.overlay_wants_input()) return true;
#if defined(__EMSCRIPTEN__)
        return false; // Any touch turns touch controls on
#else
        return !app.touch_controls_enabled && !is_any_ui_open();
#endif
    }

    // Focus loss / page hidden: the lift may never arrive, so end any ImGui press now.
    void cancel_menu_touch() {
        imgui_touch.cancel();
        if (touch_mouse_gate.forwarding()) {
            sb::ImGuiTouchController::clear_touch_hover_after_release();
            ImGui::GetIO().AddMouseButtonEvent(0, false);
        }
    }

    // Tab / Esc / Back: close the topmost popup or toggle the Tuning Panel; re-capture the mouse when all closed
    void toggle_menu(bool allow_web_request) {
        if (app.touch_editor.active) {
            app.exit_touch_layout_editor(false);
        } else if (app.fpv.overlay_is_open()) {
            app.fpv.set_overlay_open(false);
        } else if (!app.ui_open && (app.adv_report_open || app.adv_trends_open || app.duel_summary_open || app.weapon_list_open)) {
            app.adv_report_open = false;
            app.adv_trends_open = false;
            app.duel_summary_open = false;
            app.weapon_list_open = false;
        } else {
            app.ui_open = !app.ui_open;
            if (app.ui_open) app.fpv.release_all_keys();
        }
        const bool closed_all = !is_any_ui_open();
        if (closed_all) {
            app.controller_ui_focus = false;
        }
        sync_mouse_capture(closed_all && allow_web_request);
        sync_imgui_gamepad();
    }

    void sync_imgui_gamepad() {
        ImGuiIO& io = ImGui::GetIO();
        const bool any_ui = app.ui_open || app.adv_report_open || app.adv_trends_open || app.duel_summary_open || app.weapon_list_open || app.touch_editor.active;
        if (!any_ui && app.controller_ui_focus) {
            app.controller_ui_focus = false;
        }
        SDL_Gamepad* gp = app.input.gamepad_handle();
        const bool want_nav = any_ui && app.controller_ui_focus && !app.fpv.overlay_wants_input() && (gp != nullptr);
        if (want_nav) {
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        } else {
            io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
        }
        if (want_nav != imgui_gp_active || (want_nav && gp != imgui_gp_bound)) {
            if (want_nav) {
                ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, &gp, 1);
                imgui_gp_bound = gp;
            } else {
                ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, nullptr, 0);
                imgui_gp_bound = nullptr;
            }
            imgui_gp_active = want_nav;
        }
    }

    void sync_fullscreen() {
#if defined(__ANDROID__)
        return;
#elif defined(__EMSCRIPTEN__)
        if (!cli_overrides_applied) {
            // Browsers forbid fullscreen requests outside user gestures; never auto-fullscreen on load.
            app.fullscreen = applied_fullscreen;
            return;
        }
        if (app.fullscreen != applied_fullscreen) {
            if (SDL_SetWindowFullscreen(window, app.fullscreen)) {
                applied_fullscreen = app.fullscreen;
            } else {
                SDL_Log("[sandbox] Web fullscreen toggle failed: %s", SDL_GetError());
                app.fullscreen = applied_fullscreen;
            }
        }
#else
        if (cli.free_mouse) return; // also every smoke run
        if (app.fullscreen != applied_fullscreen) {
            if (SDL_SetWindowFullscreen(window, app.fullscreen)) {
                applied_fullscreen = app.fullscreen;
                // Persist a player toggle (F11 / Alt+Enter / checkbox); the launch-time sync of
                // the ini value or a --windowed / --fullscreen override is never written back.
                if (applied_fullscreen != app.fullscreen_persisted && cli_overrides_applied) {
                    app.persist_fullscreen_choice();
                }
            } else {
                SDL_Log("[sandbox] SDL_SetWindowFullscreen failed: %s", SDL_GetError());
                app.fullscreen = applied_fullscreen;
            }
            sync_mouse_capture();
        }
#endif
    }

#if defined(__EMSCRIPTEN__)
    void enable_web_touch_mode(bool enable) {
        if (enable) {
            app.touch_controls_enabled = true;
            app.mobile_ui_mode         = true;
            app.hud_expanded           = false;
            if (!web_settings_loaded) {
                // Default Phone Gyro ON for mobile browsers (synced with Gyro Mode = Always On
                // and the 1-tap HUD Gyro pill) without clobbering a saved user preference in IDBFS.
                app.phone_gyro_enabled = true;
                app.mark_player_prefs_persisted();
            }
            if (!web_touch_style_applied) {
                sync_imgui_touch_style(1.0f);
                web_touch_style_applied = true;
            }
            if (web_pointer_locked || SDL_GetWindowRelativeMouseMode(window)) {
                exit_web_pointer_lock();
                SDL_SetWindowRelativeMouseMode(window, false);
                web_pointer_locked = false;
            }
            sync_imgui_mouse_flags(false);
        } else {
            app.touch_controls_enabled = false;
            app.mobile_ui_mode         = false;
            app.imgui_touch_detected   = false;
            web_touch_style_applied    = false;
            sync_imgui_touch_style(1.0f);
        }
    }

    // Release every held key / button. Browsers drop keyup events while focus is elsewhere (beforeunload
    // prompt, Alt+Tab, pointer-lock exit), so anything held then would otherwise stay down in SDL.
    float web_safe[4] = {}; // Notch and rounded-corner insets in CSS pixels: left, top, right, bottom

    void reset_web_input() {
        SDL_ResetKeyboard();
        app.input.clear_transient_state();
        app.edge_latch.clear();
        app.fpv.release_all_keys();
    }

    void notify_web_ui_state() {
        const bool any_ui = app.ui_open || app.adv_report_open || app.adv_trends_open || app.duel_summary_open || app.weapon_list_open || app.touch_editor.active;
        if (any_ui != web_last_ui_open || app.touch_controls_enabled != web_last_touch_enabled) {
            web_last_ui_open       = any_ui;
            web_last_touch_enabled = app.touch_controls_enabled;
            EM_ASM({
                if (window.onSandboxUiState) {
                    window.onSandboxUiState($0 !== 0, $1 !== 0);
                }
            }, any_ui ? 1 : 0, app.touch_controls_enabled ? 1 : 0);
        }
    }
#endif

    void step_one_frame() {
        if (app_in_background.load(std::memory_order_acquire)) {
#if !defined(__EMSCRIPTEN__)
            SDL_Event bg_ev;
            if (SDL_WaitEventTimeout(&bg_ev, 50)) {
                if (bg_ev.type == SDL_EVENT_QUIT || bg_ev.type == SDL_EVENT_TERMINATING) {
#if defined(__ANDROID__)
                    std::lock_guard<std::mutex> lock(lifecycle_mtx);
                    app.save_settings();
#endif
                    running = false;
                }
            }
#endif
            return;
        }

        if (reset_clock_flag.exchange(false, std::memory_order_acq_rel)) {
            prev_ticks = SDL_GetPerformanceCounter();
        }
        const Uint64 now = SDL_GetPerformanceCounter();
        float dt = static_cast<float>(static_cast<double>(now - prev_ticks) / tick_freq);
        prev_ticks = now;
        if (cli.smoke_frames > 0) {
            dt = 1.0f / 60.0f;
        }
        dt = std::clamp(dt, 0.0001f, 0.1f);

        int cur_win_w = 0, cur_win_h = 0;
        SDL_GetWindowSize(window, &cur_win_w, &cur_win_h);
        const float cur_disp_scale = std::max(1.0f, SDL_GetWindowDisplayScale(window));
        const float cur_px_dens    = std::max(1.0f, SDL_GetWindowPixelDensity(window));
        const float cur_ui_scale   = cur_disp_scale / cur_px_dens;
        const SDL_DisplayID disp_id = SDL_GetDisplayForWindow(window);

        {
            std::lock_guard<std::mutex> lock(lifecycle_mtx);
            app.touch.set_viewport(static_cast<float>(cur_win_w), static_cast<float>(cur_win_h));
            app.touch.set_display_scale(std::max(1.0f, cur_ui_scale));
            app.touch.set_ui_open(app.ui_open || app.adv_report_open || app.adv_trends_open || app.duel_summary_open || app.weapon_list_open);
            app.touch.set_layout_edit_mode(app.touch_editor.active);
            app.touch.set_overlay_open(app.fpv.overlay_is_open());
#if defined(__EMSCRIPTEN__)
            // SDL does not know the insets in a browser; the page reads them from CSS
            if (cur_win_w > 0 && cur_win_h > 0) {
                const float fw = static_cast<float>(cur_win_w), fh = static_cast<float>(cur_win_h);
                app.touch.set_safe_area(web_safe[0] / fw, web_safe[2] / fw, web_safe[1] / fh, web_safe[3] / fh);
            }
#else
            // Display cutout / rounded-corner safe area -> tc_settings_t safe_* fractions
            SDL_Rect safe{};
            if (cur_win_w > 0 && cur_win_h > 0 && SDL_GetWindowSafeArea(window, &safe) && safe.w > 0 && safe.h > 0) {
                const float fw = static_cast<float>(cur_win_w);
                const float fh = static_cast<float>(cur_win_h);
                app.touch.set_safe_area(static_cast<float>(safe.x) / fw,
                                        static_cast<float>(cur_win_w - safe.x - safe.w) / fw,
                                        static_cast<float>(safe.y) / fh,
                                        static_cast<float>(cur_win_h - safe.y - safe.h) / fh);
            }
#endif
            app.input.set_display_orientation(
                SDL_GetNaturalDisplayOrientation(disp_id),
                SDL_GetCurrentDisplayOrientation(disp_id));
            app.input.begin_frame();
        }

        // Keep pointer-lock / relative-mouse / ImGui NoMouse flags synced before polling events
        sync_mouse_capture(false);

        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            // Lifecycle events are handled synchronously via android_lifecycle_event_watch
            if (e.type == SDL_EVENT_WILL_ENTER_BACKGROUND ||
                e.type == SDL_EVENT_DID_ENTER_BACKGROUND ||
                e.type == SDL_EVENT_WILL_ENTER_FOREGROUND ||
                e.type == SDL_EVENT_DID_ENTER_FOREGROUND) {
                continue;
            }
            if (e.type == SDL_EVENT_TERMINATING) {
                running = false;
                break;
            }

#if defined(__EMSCRIPTEN__)
            // Auto-enable touch controls on first touch finger on web (phones, tablets, touch laptops)
            if (e.type == SDL_EVENT_FINGER_DOWN) {
                app.resume_audio_on_gesture();
                if (!app.touch_controls_enabled) {
                    enable_web_touch_mode(true);
                }
            }
#elif !defined(__ANDROID__)
            // On desktop touchscreens, tapping an open menu switches Dear ImGui into touch-friendly
            // mode without forcing gameplay virtual touch controls on; clicking with a real mouse returns.
            if (e.type == SDL_EVENT_FINGER_DOWN && is_any_ui_open()) {
                app.imgui_touch_detected = true;
            } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.which != SDL_TOUCH_MOUSEID) {
                if (!app.mobile_ui_mode && !app.touch_controls_enabled) {
                    app.imgui_touch_detected = false;
                }
            }
#endif

            // Route multi-touch finger events:
            // - Touch Layout Edit Mode: track pinch-to-resize and let ImGui handle inspector bar.
            // - Touch controls enabled: TouchInputAdapter owns gameplay controls and top utility pills
            //   (Menu/Close, Reset, Mode) when UI is open.
            // - Any open ImGui menu (desktop touch, web, Android): fingers not claimed by top pills
            //   drive ImGuiTouchController (axis-locked finger-drag scroll, kinetic coasting, clean tap).
            if (e.type == SDL_EVENT_FINGER_DOWN || e.type == SDL_EVENT_FINGER_MOTION ||
                e.type == SDL_EVENT_FINGER_UP   || e.type == SDL_EVENT_FINGER_CANCELED) {
                const int64_t fid = static_cast<int64_t>(e.tfinger.fingerID);
                const bool any_imgui_now = is_any_ui_open();
                const bool fpv_overlay_now = app.fpv.overlay_wants_input();
                const float touch_ui_scale = std::max(1.0f, app.ui_layout_scale);

                if (app.touch_editor.active) {
                    std::lock_guard<std::mutex> lock(lifecycle_mtx);
                    imgui_touch.cancel();
                    app.handle_touch_editor_finger_event(e.type, fid, e.tfinger.x, e.tfinger.y, cur_win_w, cur_win_h);
                    touch_adapter_claimed_active = false;
                } else if (app.touch_controls_enabled) {
                    std::lock_guard<std::mutex> lock(lifecycle_mtx);
                    const bool overlay_or_ui = any_imgui_now || fpv_overlay_now;
                    if (e.type == SDL_EVENT_FINGER_DOWN) {
                        const bool claimed = app.touch.on_finger_down(fid, e.tfinger.x, e.tfinger.y);
                        if (claimed) {
                            touch_adapter_claimed_active = true;
                            touch_adapter_claimed_fid    = fid;
                            continue;
                        }
                        if (any_imgui_now && !fpv_overlay_now) {
                            imgui_touch.handle_finger_event(e, cur_win_w, cur_win_h, touch_ui_scale);
                            continue;
                        }
                    } else if (touch_adapter_claimed_active && fid == touch_adapter_claimed_fid) {
                        if (e.type == SDL_EVENT_FINGER_MOTION) {
                            app.touch.on_finger_motion(fid, e.tfinger.x, e.tfinger.y, e.tfinger.dx, e.tfinger.dy);
                        } else if (e.type == SDL_EVENT_FINGER_UP) {
                            app.touch.on_finger_up(fid, e.tfinger.x, e.tfinger.y);
                            touch_adapter_claimed_active = false;
                        } else if (e.type == SDL_EVENT_FINGER_CANCELED) {
                            app.touch.on_finger_cancel(fid);
                            touch_adapter_claimed_active = false;
                        }
                        continue;
                    } else if (any_imgui_now && !fpv_overlay_now &&
                               imgui_touch.handle_finger_event(e, cur_win_w, cur_win_h, touch_ui_scale)) {
                        continue;
                    } else if (e.type == SDL_EVENT_FINGER_MOTION) {
                        app.touch.on_finger_motion(fid, e.tfinger.x, e.tfinger.y, e.tfinger.dx, e.tfinger.dy);
                        if (!overlay_or_ui) continue;
                    } else if (e.type == SDL_EVENT_FINGER_UP) {
                        app.touch.on_finger_up(fid, e.tfinger.x, e.tfinger.y);
                        if (!overlay_or_ui) continue;
                    } else if (e.type == SDL_EVENT_FINGER_CANCELED) {
                        app.touch.on_finger_cancel(fid);
                        if (!overlay_or_ui) continue;
                    }
                } else if (any_imgui_now && !fpv_overlay_now) {
                    if (imgui_touch.handle_finger_event(e, cur_win_w, cur_win_h, touch_ui_scale)) {
                        continue;
                    }
                }
            }

            // Drop SDL's simulated mouse for fingers that TouchInputAdapter or ImGuiTouchController
            // handle. The press arrives before its FINGER_DOWN, so go by who owns new touches now.
            if (e.type == SDL_EVENT_MOUSE_MOTION && e.motion.which == SDL_TOUCH_MOUSEID) {
                if (!touch_mouse_gate.on_motion(wants_touch_mouse())) continue;
            } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.which == SDL_TOUCH_MOUSEID) {
                if (!touch_mouse_gate.on_press(wants_touch_mouse())) continue;
            } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.which == SDL_TOUCH_MOUSEID) {
                if (!touch_mouse_gate.on_release()) continue;
            }

            const bool is_gamepad_event =
                e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION ||
                e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                e.type == SDL_EVENT_GAMEPAD_BUTTON_UP ||
                e.type == SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN ||
                e.type == SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION ||
                e.type == SDL_EVENT_GAMEPAD_TOUCHPAD_UP ||
                e.type == SDL_EVENT_GAMEPAD_SENSOR_UPDATE ||
                e.type == SDL_EVENT_JOYSTICK_AXIS_MOTION ||
                e.type == SDL_EVENT_JOYSTICK_HAT_MOTION ||
                e.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN ||
                e.type == SDL_EVENT_JOYSTICK_BUTTON_UP;

            // Always forward release & window events to Dear ImGui so keys/buttons never stick across panel toggles.
            // Also forward mouse events whenever relative mouse aiming is not active so ImGui always tracks cursor
            // position cleanly across Alt+Tab and focus transitions.
            // Forward gamepad events to ImGui ONLY while Select/View controller-UI focus is active (never fighting gameplay).
            const bool is_release_or_win =
                e.type == SDL_EVENT_KEY_UP ||
                e.type == SDL_EVENT_MOUSE_BUTTON_UP ||
                (e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST);
            const bool is_mouse_event =
                e.type == SDL_EVENT_MOUSE_MOTION ||
                e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                e.type == SDL_EVENT_MOUSE_BUTTON_UP ||
                e.type == SDL_EVENT_MOUSE_WHEEL;
            const bool any_imgui_open = is_any_ui_open();
            const bool rel_active_now = is_relative_mouse_active();
            const bool is_back_button_ev =
                (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) &&
                e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK;
            const bool allow_gp_to_imgui = any_imgui_open && app.controller_ui_focus && !app.fpv.overlay_wants_input() && !is_back_button_ev;
            if ((any_imgui_open || is_release_or_win || (!rel_active_now && is_mouse_event)) &&
                (!is_gamepad_event || allow_gp_to_imgui)) {
                ImGui_ImplSDL3_ProcessEvent(&e);
                if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.which == SDL_TOUCH_MOUSEID) {
                    sb::ImGuiTouchController::clear_touch_hover_after_release();
                }
            }

#if defined(__EMSCRIPTEN__)
            // Clicking canvas while gameplay is active and pointer is unlocked re-locks Pointer Lock
            // cleanly without firing a stray shot (also swallow the click if DOM mousedown just locked).
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.which != SDL_TOUCH_MOUSEID) {
                app.resume_audio_on_gesture();
                if (web_swallow_relock_click) {
                    web_swallow_relock_click = false;
                    app.input.clear_transient_state();
                    continue;
                }
                web_pointer_locked = query_web_pointer_locked();
                if (web_started && !any_imgui_open && !app.fpv_mode && !app.touch_controls_enabled && !web_pointer_locked) {
                    // Swallow the capture click. The lock itself is requested by shell.html's canvas mousedown
                    // handler: Firefox only grants requestPointerLock() synchronously inside the DOM gesture,
                    // and this SDL event is processed a frame later.
                    sync_mouse_capture(false);
                    continue;
                }
            }
#else
            // Clicking back into an unfocused/unlocked desktop gameplay canvas re-acquires relative mouse cleanly.
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.which != SDL_TOUCH_MOUSEID) {
                if (!cli.free_mouse && !any_imgui_open && !app.fpv.overlay_wants_input() &&
                    !app.fpv_mode && !app.touch_controls_enabled && !SDL_GetWindowRelativeMouseMode(window)) {
                    sync_mouse_capture(true);
                }
            }
#endif

            if (e.type == SDL_EVENT_QUIT) {
#if defined(__ANDROID__)
                std::lock_guard<std::mutex> lock(lifecycle_mtx);
                app.save_settings();
#endif
                running = false;
                break;
            }

            if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || e.type == SDL_EVENT_WINDOW_MINIMIZED) {
                cancel_menu_touch();
                touch_adapter_claimed_active = false;
                app.input.clear_transient_state();
                app.fpv.release_all_keys();
                SDL_SetWindowRelativeMouseMode(window, false);
                sync_imgui_mouse_flags(false);
#if defined(__EMSCRIPTEN__)
                web_window_focused = false;
                web_pointer_locked = query_web_pointer_locked();
                notify_web_ui_state();
#endif
            } else if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED || e.type == SDL_EVENT_WINDOW_RESTORED) {
                app.input.clear_transient_state();
#if defined(__EMSCRIPTEN__)
                web_window_focused = true;
                web_pointer_locked = query_web_pointer_locked();
#endif
                sync_mouse_capture(false);
            }

            if (e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN) {
                applied_fullscreen = true;
                app.fullscreen     = true;
            } else if (e.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) {
                applied_fullscreen = false;
                app.fullscreen     = false;
            }
#if defined(__EMSCRIPTEN__)
            if (e.type == SDL_EVENT_WINDOW_HIDDEN) {
                web_page_hidden = true;
                sync_mouse_capture(false);
            } else if (e.type == SDL_EVENT_WINDOW_SHOWN) {
                web_page_hidden = false;
                sync_mouse_capture(false);
            }
#endif

            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
#if defined(__EMSCRIPTEN__)
                app.resume_audio_on_gesture();
                if (!web_started) continue;
#endif
                // Interactive keyboard rebinding in the Tuning Panel (Bindings section)
                if (app.ui_open && app.rebind_action_id >= 0) {
                    if (e.key.key != SDLK_ESCAPE) {
                        const int sc = static_cast<int>(e.key.scancode);
                        auto& b = app.input.bindings;
                        switch (app.rebind_action_id) {
                        case 0: b.jump          = sc; break;
                        case 1: b.crouch        = sc; break;
                        case 2: b.crouch_alt    = sc; break;
                        case 3: b.sprint        = sc; break;
                        case 4: b.grapple       = sc; break;
                        case 5: b.grapple_alt   = sc; break;
                        case 6: b.ledge_boost   = sc; break;
                        case 7: b.quick_reset   = sc; break;
                        case 8: b.slowmo_toggle = sc; break;
                        case 9: b.bookmark_save = sc; break;
                        default: break;
                        }
                    }
                    app.rebind_action_id = -1;
                    continue;
                }

                const SDL_Keycode key = e.key.key;

                // F11 or Alt+Enter toggles borderless desktop fullscreen cleanly (works in any UI/mode state)
                const bool alt_enter = ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && (e.key.mod & SDL_KMOD_ALT) != 0);
                if (key == SDLK_F11 || alt_enter) {
                    app.fullscreen = !app.fullscreen;
                    sync_fullscreen();
                    continue;
                }

                if (app.web.active && !e.key.repeat && (key == SDLK_F8 || key == SDLK_F9)) {
                    if (key == SDLK_F8) app.web.switchEquip = true;
                    else app.web.switchCamera = true;
                    continue;
                }
#if SB_WITH_FPV
                // F8 toggles libfpv's built-in overlay; close Tuning Panel so overlay input is never trapped
                if (key == SDLK_F8) {
                    const bool open_now = !app.fpv.overlay_is_open();
                    app.fpv.set_overlay_open(open_now);
                    if (open_now) app.ui_open = false;
                    sync_mouse_capture();
                    continue;
                }
#endif

                // Tab (without Alt), Esc, or Android Back button toggles our Tuning Panel (or exits Touch Layout Editor / popups first)
                if ((key == SDLK_TAB && (e.key.mod & SDL_KMOD_ALT) == 0) || key == SDLK_ESCAPE || key == SDLK_AC_BACK) {
                    // Web: Tab arrives via _sb_web_toggle_menu from shell.html (inside the DOM gesture). Esc lands here
                    // a frame later; the lock request then only succeeds with recent user activation, otherwise
                    // pointerlockerror shows the "Click to capture mouse" hint.
                    toggle_menu(true);
                    continue;
                }

                if (!app.ui_open && !app.adv_report_open && !app.adv_trends_open && !app.duel_summary_open && !app.weapon_list_open && !app.touch_editor.active && !app.fpv.overlay_wants_input()) {
                    const int sc = static_cast<int>(e.key.scancode);
                    const auto& kb = app.input.bindings;
                    const sb::GearKeys gear_key = sb::gear_keys(kb.keyboard_layout);
                    if (key == SDLK_F1) {
                        app.show_hud = !app.show_hud;
                        continue;
                    }
                    // Grenades first: where they work, G throws, whatever else the player put on it; Z (ESDF A) changes them
                    if (app.nade_key(sc, (e.key.mod & SDL_KMOD_SHIFT) != 0)) continue;
                    if (key == SDLK_H) {
                        app.hud_expanded = !app.hud_expanded;
                        continue;
                    }
#if SB_WITH_FPV
                    const bool f_is_move = (sc == kb.move_forward || sc == kb.move_back ||
                                            sc == kb.move_left || sc == kb.move_right);
                    const bool f_is_grapple = !app.fpv_mode && app.skill_button_active() &&
                        (sc == kb.grapple || sc == kb.grapple_alt);
                    const bool fpv_key = kb.is_esdf() ? (key == SDLK_U)
                                                      : (key == SDLK_F && !f_is_grapple && !f_is_move && !app.gear.active);
                    if (fpv_key) {
                        app.toggle_fpv_mode();
                        sync_mouse_capture();
                        continue;
                    }
#endif
#if SB_WITH_POGO
                    if (key == SDLK_P) {
                        app.toggle_pogo_mode();
                        sync_mouse_capture();
                        continue;
                    }
#endif
                    if (!app.pogo.active && key == SDLK_K) {
                        if (app.parkour.active) app.leave_parkour();
                        else app.enter_parkour();
                        sync_mouse_capture();
                        continue;
                    }
                    if (app.parkour.active && !e.key.repeat && key == SDLK_N) {
                        app.parkour_restart(true);
                        continue;
                    }
#if SB_WITH_POGO
                    if (app.pogo.active && (key==SDLK_N || key==SDLK_M)) {
                        app.pogo.start_spar(key==SDLK_N ? 1 : 3);
                        continue;
                    }
#endif
                    if (key == SDLK_I) {
                        app.toggle_web_mode();
                        sync_mouse_capture();
                        continue;
                    }
                    if (app.web.active && key == SDLK_V) {
                        app.web.switchCamera = true;
                        continue;
                    }
                    if (key == SDLK_O) {
                        app.toggle_rope_mode();
                        sync_mouse_capture();
                        continue;
                    }
                    if (key == SDLK_L) {
                        app.toggle_wall_ride_mode();
                        sync_mouse_capture();
                        continue;
                    }
                    if (app.wallride.active && key >= SDLK_1 && key < SDLK_1 + sb::kWallRideStations) {
                        app.wall_ride_go_to(static_cast<int>(key - SDLK_1));
                        continue;
                    }
                    if (key == SDLK_M) {
                        app.toggle_gear_mode();
                        sync_mouse_capture();
                        continue;
                    }
                    if (app.gear.active && sc == gear_key.auto_hooks) {
                        app.gear.toggle_auto();
                        continue;
                    }
                    if (app.gear.active && sc == gear_key.view) {
                        app.gear.first_person = !app.gear.first_person;
                        continue;
                    }
                    if (app.rope.active && key == SDLK_V) {
                        app.rope.first_person = !app.rope.first_person;
                        continue;
                    }
#if SB_WITH_POGO
                    if (app.pogo.active && key == SDLK_K) {
                        app.pogo.start_spar();
                        continue;
                    }
                    if (app.pogo.active && key == SDLK_J) {
                        app.pogo.start_tower(false,true);
                        continue;
                    }
                    if (app.pogo.active && (key == SDLK_V || key == SDLK_B)) {
                        if (key == SDLK_V && app.pogo.tower.active) app.pogo.enter(app.physics,app.cam_yaw_rad);
                        else app.pogo.start_tower(key == SDLK_B);
                        continue;
                    }
                    if (sc == kb.quick_reset && app.pogo.tower.active) {
                        if (app.pogo.spar.active) app.pogo.start_spar(app.pogo.spar.room);
                        else if (app.pogo.tower.finished()) app.pogo.start_tower(app.pogo.tower.timed,app.pogo.tower.hard);
                        else app.pogo.retry();
                        continue;
                    }
#endif
                    // mods/pilot-guns: R reloads (X does too, also where R restarts a course); Backspace resets the player instead
                    if (app.pilot_gun_out() && (key == SDLK_X || (sc == kb.quick_reset && !app.is_in_apex_context()))) {
                        app.pilot.reload_asked = true;
                        continue;
                    }
                    if (app.pilot_gun_out() && key == SDLK_BACKSPACE) {
                        app.reset_player();
                        continue;
                    }
                    if (sc == kb.quick_reset && (app.fpv_mode || app.pogo.active || app.swinging() || app.gear.active || app.wallride.active || !app.is_in_apex_context())) {
#if SB_WITH_FPV
                        if (app.fpv_mode) app.fpv.reset_drone();
                        else app.reset_player();
#else
                        app.reset_player();
#endif
                        continue;
                    }
                    if ((key == SDLK_1 || key == SDLK_2 || key == SDLK_3 || key == SDLK_4) && !app.fpv_mode && !app.pogo.active && !app.swinging() && !app.course_active() && !app.gear.active && !app.wallride.active) {
                        app.pick_weapon(static_cast<sb::WeaponId>(key - SDLK_1)); // 1-4 = Auto / Battle / Sniper / Shotgun
                        continue;
                    }
                    if (((key >= SDLK_5 && key <= SDLK_9) || key == SDLK_0) && !app.fpv_mode && !app.pogo.active && !app.swinging() && !app.course_active() && !app.gear.active && !app.wallride.active) {
                        const int gun_class = key == SDLK_0 ? PG_CLASS_SNIPER : static_cast<int>(key - SDLK_5);
                        app.pick_weapon(sb::next_pilot_weapon(app.current_weapon, gun_class)); // 5 SMGs, 6 pistols, 7 rifles, 8 machine guns, 9 shotguns, 0 snipers
                        continue;
                    }
                    if (key == SDLK_MINUS && !app.fpv_mode && !app.pogo.active && !app.swinging() && !app.course_active() && !app.gear.active && !app.wallride.active) {
                        app.pick_weapon(sb::next_pilot_weapon(app.current_weapon, PG_CLASS_LAUNCHER));
                        continue;
                    }
                    if (app.drill_key(sc)) continue; // starts / restarts the selected Aiming Range drill
#if SB_WITH_FPV
                    if (key == SDLK_V && app.fpv_mode) {
                        const int next_v = (static_cast<int>(app.fpv_cam_view) + 1) % 3;
                        app.fpv_cam_view = static_cast<sb::FpvCamView>(next_v);
                        app.fpv.set_active_mode(true, app.fpv_cam_view);
                        continue;
                    }
#endif
                }
            }

            // Always invoke handle_sdl_event so KEY_UP releases always clear libfpv held-key state
            app.fpv.handle_sdl_event(e, app.fpv_mode, !app.ui_open);

#if defined(__EMSCRIPTEN__)
            const bool capture_now = web_started && !web_page_hidden && !is_any_ui_open() &&
                                     (web_pointer_locked || app.touch_controls_enabled);
#else
            const SDL_WindowFlags cur_wf = SDL_GetWindowFlags(window);
            const bool cur_win_focused = (cur_wf & SDL_WINDOW_INPUT_FOCUS) != 0 && (cur_wf & SDL_WINDOW_MINIMIZED) == 0;
            const bool capture_now = (cur_win_focused || cli.free_mouse) && !is_any_ui_open() && !app.fpv.overlay_wants_input();
#endif
            app.input.process_event(e, capture_now, any_imgui_open);
        }
#if defined(__EMSCRIPTEN__)
        web_swallow_relock_click = false;
#endif

        if (!running || app_in_background.load(std::memory_order_acquire) || app_terminating.load(std::memory_order_acquire)) {
            return;
        }

#if defined(__EMSCRIPTEN__)
        // On mobile browsers, entering fullscreen or locking orientation on documentElement can
        // transiently fire window blur and clear SDL_WINDOW_INPUT_FOCUS without a follow-up focus
        // event, which would freeze touch gameplay until a second fullscreen/flip action. While the
        // page is visible and touch play (or pointer lock / window focus) is active, keep gameplay input live.
        const bool sdl_focused = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;
        const bool focused = web_started && !web_page_hidden &&
                             (sdl_focused || web_window_focused || app.touch_controls_enabled || web_pointer_locked);
#else
        const bool focused = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0 || cli.smoke_frames > 0 || cli.free_mouse;
#endif
        {
            std::lock_guard<std::mutex> lock(lifecycle_mtx);
            if (rendered_frames == 30 && (cli.player_gyro >= 0 || cli.player_flick >= 0)) {
                if (cli.player_gyro >= 0)  app.wa_player.gyro_cfg.mode = static_cast<wa_gyro_mode_t>(cli.player_gyro);
                if (cli.player_flick >= 0) app.wa_player.flick_cfg.enabled = cli.player_flick;
                SDL_Log("[sandbox] Player changed Gyro Mode: %s | Flick Stick: %s",
                        wa_gyro_mode_name(app.wa_player.gyro_cfg.mode), app.wa_player.flick_cfg.enabled ? "On" : "Off");
            }
            app.step_frame(dt, focused);
            // Remember Gyro Mode / Flick Stick on/off immediately (desktop has no save-on-exit;
            // Android also saves everything on pause). Deterministic smoke runs never write.
            if (cli.smoke_frames == 0) app.persist_player_prefs_if_changed();
        }

        // Sync fullscreen, mouse capture & ImGui gamepad nav after step_frame (handles Start/Select toggles)
        sync_fullscreen();
        sync_mouse_capture();
        sync_imgui_gamepad();

        int fb_w = 0, fb_h = 0, win_w = 0, win_h = 0;
        SDL_GetWindowSizeInPixels(window, &fb_w, &fb_h);
        SDL_GetWindowSize(window, &win_w, &win_h);
        app.touch.set_viewport(static_cast<float>(win_w), static_cast<float>(win_h));
        const float disp_scale = SDL_GetWindowDisplayScale(window);
        const float px_dens    = std::max(1.0f, SDL_GetWindowPixelDensity(window));
        const float ui_scale   = disp_scale / px_dens;

        // Render 3D world + viewmodel / FPV video + libfpv OSD/overlay
        app.render(fb_w, fb_h, win_w, win_h, ui_scale, dt);

        // Keep Dear ImGui touch style and gesture controller synced before rendering UI
        sync_imgui_touch_style(ui_scale);
        if (is_any_ui_open() && !app.touch_editor.active && !app.fpv.overlay_wants_input()) {
            imgui_touch.tick(dt);
        } else {
            imgui_touch.cancel();
        }

        // Render Dear ImGui HUD + Tuning Panel on top
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        sb::draw_sandbox_ui(app, win_w, win_h);
        app.tick_settings_autosave(ImGui::IsAnyItemActive());
        ImGui::Render();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, fb_w, fb_h);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
        ImGuiIO& io = ImGui::GetIO();
        const bool want_text = io.WantTextInput || app.fpv.overlay_wants_input();
        if (want_text != text_input_active) {
            if (want_text) SDL_StartTextInput(window);
            else           SDL_StopTextInput(window);
            text_input_active = want_text;
        }
#endif

        // Apply any fullscreen or UI/mode/overlay changes toggled from ImGui immediately on this frame
        sync_fullscreen();
        sync_mouse_capture();
        sync_imgui_gamepad();
#if defined(__EMSCRIPTEN__)
        notify_web_ui_state();
#endif

        for (GLenum err = glGetError(); err != GL_NO_ERROR; err = glGetError()) {
            std::fprintf(stderr, "[sandbox] OpenGL error: 0x%X\n", err);
            gl_error_seen = true;
        }

        rendered_frames++;
        if (cli.smoke_frames > 0 && rendered_frames >= cli.smoke_frames) {
            if (!cli.screenshot_path.empty()) {
                if (sb::Renderer::save_png_screenshot(cli.screenshot_path, fb_w, fb_h)) {
                    SDL_Log("[sandbox] Saved verification screenshot: %s (%dx%d)", cli.screenshot_path.c_str(), fb_w, fb_h);
                } else {
                    std::fprintf(stderr, "[sandbox] Failed to save screenshot: %s\n", cli.screenshot_path.c_str());
                    gl_error_seen = true;
                }
            }
            running = false;
        }

        SDL_GL_SwapWindow(window);
    }
};

#if defined(__EMSCRIPTEN__)
static MainLoopState* g_web_state = nullptr;

static void emscripten_main_loop(void* arg) {
    auto* state = static_cast<MainLoopState*>(arg);
    if (!state) return;
    state->step_one_frame();
}

extern "C" {

EMSCRIPTEN_KEEPALIVE void sb_web_push_device_motion(
    float gx, float gy, float gz, float ax, float ay, float az, int screen_angle_deg) {
    if (!g_web_state) return;
    g_web_state->app.input.push_web_device_motion(gx, gy, gz, ax, ay, az, screen_angle_deg);
}

EMSCRIPTEN_KEEPALIVE void sb_web_push_webhid_imu(
    float gx, float gy, float gz, float ax, float ay, float az) {
    if (!g_web_state) return;
    g_web_state->app.input.push_webhid_imu(gx, gy, gz, ax, ay, az);
}

EMSCRIPTEN_KEEPALIVE void sb_web_push_webhid_gamepad(
    float lx, float ly, float rx, float ry, float lt, float rt, uint32_t buttons) {
    if (!g_web_state) return;
    g_web_state->app.input.push_webhid_gamepad(lx, ly, rx, ry, lt, rt, buttons);
}

EMSCRIPTEN_KEEPALIVE void sb_web_push_webhid_touchpad(
    int touchpad, int finger, int phase, float x, float y) {
    if (!g_web_state) return;
    g_web_state->app.input.push_webhid_touchpad(touchpad, finger, phase, x, y);
}

EMSCRIPTEN_KEEPALIVE void sb_web_set_webhid_connected(int connected, int num_touchpads) {
    if (!g_web_state) return;
    g_web_state->app.input.set_webhid_connected(connected != 0, num_touchpads);
}

EMSCRIPTEN_KEEPALIVE void sb_web_on_user_gesture(int request_pointer_lock) {
    if (!g_web_state) return;
    g_web_state->web_started        = true;
    g_web_state->web_page_hidden    = false;
    g_web_state->web_window_focused = true;
    g_web_state->app.resume_audio_on_gesture();
    if (g_web_state->app.touch_controls_enabled) {
        g_web_state->app.touch.clear_all();
        g_web_state->sync_mouse_capture(false);
    } else {
        g_web_state->sync_mouse_capture(request_pointer_lock != 0);
    }
    g_web_state->notify_web_ui_state();
}

EMSCRIPTEN_KEEPALIVE void sb_web_set_canvas_size(int css_w, int css_h) {
    if (!g_web_state || !g_web_state->window) return;
    const int w = std::max(1, css_w);
    const int h = std::max(1, css_h);
    SDL_SetWindowSize(g_web_state->window, w, h);
    // Sync touch viewport & hitboxes immediately even if Emscripten defers/skips SDL_EVENT_WINDOW_RESIZED.
    g_web_state->app.touch.set_viewport(static_cast<float>(w), static_cast<float>(h));
}

EMSCRIPTEN_KEEPALIVE void sb_web_set_safe_area(float left, float top, float right, float bottom) {
    if (!g_web_state) return;
    const float v[4] = {left, top, right, bottom};
    for (int i = 0; i < 4; ++i) g_web_state->web_safe[i] = std::isfinite(v[i]) ? std::max(0.0f, v[i]) : 0.0f;
}

EMSCRIPTEN_KEEPALIVE void sb_web_on_visibility_change(int hidden) {
    if (!g_web_state) return;
    const bool is_hidden = (hidden != 0);
    g_web_state->web_page_hidden = is_hidden;
    g_web_state->reset_web_input();
    if (is_hidden) {
        g_web_state->web_window_focused = false;
        g_web_state->cancel_menu_touch();
        g_web_state->app.on_enter_background();
        g_web_state->sync_mouse_capture(false);
    } else {
        g_web_state->app.on_enter_foreground();
        g_web_state->reset_clock_flag.store(true, std::memory_order_release);
        g_web_state->sync_mouse_capture(false);
    }
    g_web_state->notify_web_ui_state();
}

EMSCRIPTEN_KEEPALIVE void sb_web_on_window_focus_change(int focused) {
    if (!g_web_state) return;
    g_web_state->web_window_focused = (focused != 0);
    g_web_state->reset_web_input();
    if (!focused) { // The lift may never reach the page
        g_web_state->app.touch.clear_all();
        g_web_state->cancel_menu_touch();
    }
    g_web_state->sync_mouse_capture(false);
    g_web_state->notify_web_ui_state();
}

EMSCRIPTEN_KEEPALIVE float sb_web_debug_state(int field) {
    if (!g_web_state) return 0.0f;
    const auto& st = *g_web_state;
    const bool sdl_focused = st.window && ((SDL_GetWindowFlags(st.window) & SDL_WINDOW_INPUT_FOCUS) != 0);
    const bool focused = st.web_started && !st.web_page_hidden &&
                         (sdl_focused || st.web_window_focused || st.app.touch_controls_enabled || st.web_pointer_locked);
    switch (field) {
    case 0:  return st.app.cam_yaw_rad * sb::kRadToDeg;
    case 1:  return st.app.cam_pitch_rad * sb::kRadToDeg;
    case 2:  return st.app.player_char.feet_pos.x;
    case 3:  return st.app.player_char.feet_pos.y;
    case 4:  return st.app.touch.ctx().screen_w;
    case 5:  return st.app.touch.ctx().screen_h;
    case 6:  return focused ? 1.0f : 0.0f;
    case 7:  return st.app.touch_controls_enabled ? 1.0f : 0.0f;
    case 8:  return static_cast<float>(st.app.aim_stats.shots_fired);
    case 9:  return static_cast<float>(st.app.reticle.style);
    case 10: return st.web_pointer_locked ? 1.0f : 0.0f;
    case 11: return st.is_any_ui_open() ? 1.0f : 0.0f;
    case 12: return (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NoMouse) ? 1.0f : 0.0f;
    case 13: return (st.window && SDL_GetWindowRelativeMouseMode(st.window)) ? 1.0f : 0.0f;
    case 14: return ImGui::GetIO().MousePos.x;
    case 15: return ImGui::GetIO().MousePos.y;
    case 16: return st.app.player_char.feet_pos.z;
    case 17: return st.app.input.swap_sticks ? 1.0f : 0.0f;
    case 18: return st.app.mouse_sens_deg_per_px;
    case 19: return st.app.settings_autosave ? 1.0f : 0.0f;
#if SB_WITH_POGO
    case 40: return st.app.pogo.active ? (st.app.pogo.tower.active ? 2.f : 1.f) : 0.f;
    case 41: return st.app.pogo.feet.z;
    case 42: return st.app.pogo.tower.elapsed;
    case 43: return st.app.pogo.tower.streak;
    case 44: return st.app.pogo.tower.active && st.app.pogo.tower.hard;
    case 45: return st.app.pogo.spar.active ? st.app.pogo.spar.life : -1;
    case 46: return st.app.pogo.spar.active ? st.app.pogo.spar.shell : -1;
    case 47: return st.app.pogo.state.locked;
    case 48: return st.app.pogo.use_model ? st.app.pogo.motion.clip : -1;
    case 49: return st.app.pogo.motion.hits;
    case 50: return st.app.pogo.motion.misses;
    case 51: return st.app.pogo.motion.time;
    case 52: return st.app.pogo.spar.room;
    case 53: return st.app.pogo.swings;
    case 54: return st.app.pogo.feet.y;
    case 55: return st.app.pogo.spar.phase;
    case 56: return st.app.pogo.spar.charge;
    case 57: return st.app.pogo.state.cam_yaw_deg;
    case 58: return st.app.pogo.state.cam_pitch_deg;
    case 59: return st.app.pogo.feet.x;
    case 68: return st.app.pogo.on_floor;
#endif
    case 21: return ImGui::GetIO().MouseDown[0] ? 1.0f : 0.0f;
    case 22: return static_cast<float>(st.app.active_ui_tab);
    case 23: return st.app.input.bindings.is_esdf() ? 1.0f : 0.0f;
    case 24: return st.app.player_char.crouching ? 1.0f : 0.0f;
#if SB_WITH_POGO
    case 25: return st.app.pogo.state.dashing ? 1.0f : 0.0f;
#endif
    case 20: return st.app.input.has_gamepad() ? 1.0f : 0.0f;
    case 60: return st.app.qm_state.horiz_speed * st.app.qm_speed_scale;
    case 61: return st.app.qm_state.vel[2];
    case 62: return static_cast<float>(st.app.gr_state.phase);
    case 63: return st.app.apex_traversal.is_active() ? 1.0f : 0.0f;
    case 64: return st.app.show_apex_hud ? 1.0f : 0.0f;
    case 65: return st.app.slowmo_active ? st.app.slowmo_scale : 1.0f;
    case 66: return static_cast<float>(st.app.qm_preset);
    case 67: return st.app.grapple_active() ? 1.0f : 0.0f;
    case 290: return static_cast<float>(st.app.pilot_skill);
    case 291: return qm_stim_speed(&st.app.stim_cfg, &st.app.stim);
    case 292: return st.app.stim.speed_left;
    case 293: return st.app.stim.recharge_left;
    case 294: return st.app.qm_state.wall_running ? 1.0f : 0.0f;
    case 70: return st.app.rope.active ? 1.0f : 0.0f;
    case 71: return static_cast<float>(st.app.rope.state.phase);
    case 72: return st.app.rope.state.speed;
    case 73: return static_cast<float>(st.app.rope.swings);
    case 74: return st.app.rope.top_speed_seen;
    case 75: return st.app.rope.first_person ? 1.0f : 0.0f;
    case 76: return static_cast<float>(st.app.touch.active_finger_count());
    case 77: return st.app.rope.state.vel[2];
    case 80: return st.app.parkour.active ? 1.0f + static_cast<float>(st.app.parkour.phase) : 0.0f;
    case 81: return st.app.parkour.distance;
    case 82: return st.app.parkour.time_sec;
    case 83: return static_cast<float>(st.app.parkour.pieces.size());
    case 200: return st.app.wallride.active ? 1.0f : 0.0f;
    case 201: return st.app.wallride.riding() ? 1.0f : 0.0f;
    case 202: return st.app.wallride.speed();
    case 203: return static_cast<float>(st.app.wallride.attaches);
    case 204: return static_cast<float>(st.app.wallride.jumps);
    case 205: return static_cast<float>(st.app.wallride.turns);
    case 206: return static_cast<float>(st.app.wallride.station);
    case 90: return st.app.gear.active ? 1.0f : 0.0f;
    case 91: return static_cast<float>(st.app.gear.state.phase);
    case 92: return st.app.gear.state.speed;
    case 93: return static_cast<float>(st.app.gear.caught);
    case 94: return st.app.gear.top_speed_seen;
    case 95: return static_cast<float>(st.app.gear.state.hook[0].phase * 10 + st.app.gear.state.hook[1].phase);
    case 96: return st.app.gear.state.gas;
    case 97: return st.app.gear.first_person ? 1.0f : 0.0f;
    case 98: return st.app.gear.auto_hooks ? 1.0f : 0.0f;
    case 99: return st.app.gear.state.pos[2];
    case 100: return st.app.gear.course ? 1.0f : 0.0f;
    case 101: return static_cast<float>(st.app.gear.run.at);
    case 102: return static_cast<float>(st.app.gear.run.falls);
    case 103: return st.app.gear.run.time;
    case 104: return static_cast<float>(st.app.gear.preset);
    case 105: return st.app.gear.state.vel[0];
    case 106: return st.app.gear.state.vel[1];
    case 107: return st.app.gear.state.vel[2];
    case 108: return st.app.gear.state.wall_near > 0.0f ? std::atan2(st.app.gear.state.wall_normal[1], st.app.gear.state.wall_normal[0]) : -10.0f;
    case 109: return st.app.gear.on_floor ? 1.0f : 0.0f;
    case 110: case 111: case 112: return st.app.gear.state.hook[0].anchor[field - 110];
    case 113: case 114: case 115: return st.app.gear.state.hook[1].anchor[field - 113];
    case 116: return static_cast<float>(st.app.active_ui_tab);
    case 117: {
        const ImGuiWindow* panel = ImGui::FindWindowByName("Portable Mods Testing Sandbox - Tuning Panel");
        return panel ? panel->Scroll.y : -1.0f;
    }
    case 118: return st.app.gear.params.hook_spread;
    case 119: return st.app.gear.fall_brake;
    case 120: return st.app.gear.params.gas_tank;
    case 121: case 122: return st.app.gear.fx.cable_sag(field - 121);
    case 123: case 124: return st.app.gear.fx.cable_strain(field - 123);
    case 125: case 126: return st.app.gear.fx.cable_quiver(field - 125);
    case 127: return st.app.gear.fx.cable_marks ? 1.0f : 0.0f;
    case 128: case 129: return st.app.gear.fx.cable_feed(field - 128);
    case 130: return st.app.gear.air_control;
    case 131: return st.app.gear.cable_control;
    case 132: return st.app.gear.hooks_let_go ? 1.0f : 0.0f;
    case 133: return st.app.gear.cable_bounce;
    case 134: return mg_burst_ready(&st.app.gear.params, &st.app.gear.state);
    case 135: case 136: { // m the cable is longer than what is let out
        const mg_state_t& gs = st.app.gear.state;
        const mg_hook_t& h = gs.hook[field - 135];
        return h.phase != MG_HOOK_ATTACHED ? 0.0f : length(sb::Vec3{h.anchor[0] - gs.pos[0], h.anchor[1] - gs.pos[1], h.anchor[2] - gs.pos[2] - MG_BODY_HEIGHT}) - h.length;
    }
    case 137: case 138: return st.app.gear.state.hook[field - 137].length;
    case 140: return st.app.gear.dummies.on ? static_cast<float>(st.app.gear.dummies.run.left) : -1.0f;
    case 141: return static_cast<float>(st.app.gear.dummies.run.slashes);
    case 142: return static_cast<float>(st.app.gear.dummies.hits * 100 + st.app.gear.dummies.bounces);
    case 143: return static_cast<float>(st.app.gear.timed);
    case 144: return st.app.gear.release_cue ? 1.0f : 0.0f;
    case 145: case 146: case 147: { // The weak spot of the nearest dummy that stands
        const int i = st.app.gear.dummies.nearest(st.app.gear.feet);
        if (i < 0) return 0.0f;
        const sb::Vec3 w = st.app.gear.dummies.weak_spot(i);
        return field == 145 ? w.x : field == 146 ? w.y : w.z;
    }
    case 148: return st.app.gear.timed_age;
    case 150: return st.app.web.active ? 1.f : 0.f;
    case 151: return st.app.web.target.hit ? 1.f : 0.f;
    case 152: return st.app.web.flight.attached ? 1.f : 0.f;
    case 153: return length(st.app.web.flight.velocity);
    case 154: return st.app.web.flight.remaining;
    case 155: return st.app.web.fov;
    case 156: return st.app.web.actor.state.ready;
    case 157: return st.app.web.tow;
    case 160: return st.app.gear.classic ? 1.0f : 0.0f;
    case 161: return static_cast<float>(st.app.gear.rush.chain);
    case 162: return static_cast<float>(st.app.gear.best_chain);
    case 163: return gm_tap_ready(&st.app.gear.moves, &st.app.gear.params, &st.app.gear.rush);
    case 164: return st.app.gear.cine.back;
    case 165: return st.app.gear.cine.fov_scale;
    case 166: return static_cast<float>(st.app.gear.rush.towed_by);
    case 167: return static_cast<float>(st.app.gear.rush.aim_vehicle);
    case 168: return st.app.gear.kick_ready() ? 1.0f : 0.0f;
    case 169: return st.app.gear.dummies.carts ? 1.0f : 0.0f;
    case 170: case 171: case 172: { // The nearest cart that stands: its number, its mood and the way its shield looks
        const int i = st.app.gear.dummies.carts ? st.app.gear.dummies.nearest(st.app.gear.feet) : -1;
        if (i < 0) return -1.0f;
        const gc_cart_t& c = st.app.gear.dummies.cart[i];
        return field == 170 ? static_cast<float>(i) : field == 171 ? static_cast<float>(c.mood) : c.yaw;
    }
    case 181: return st.app.gear.dummies.walkers ? 1.0f : 0.0f;
    case 182: case 183: case 184: { // The nearest walker that stands: its number, its mood and how far it is down
        const int i = st.app.gear.dummies.walkers ? st.app.gear.dummies.nearest(st.app.gear.feet) : -1;
        if (i < 0) return -1.0f;
        const gw_walker_t& w = st.app.gear.dummies.walker[i];
        return field == 182 ? static_cast<float>(i) : field == 183 ? static_cast<float>(w.mood) : w.low;
    }
    case 190: return st.app.gear.dummies.on ? static_cast<float>(st.app.gear.dummies.count()) : 0.0f; // Machines of the round, and those that stand
    case 191: return st.app.gear.dummies.on ? static_cast<float>(st.app.gear.dummies.run.left) : 0.0f;
    case 185: return st.app.gear.dummies.chase ? 1.0f : 0.0f;
    case 186: case 187: case 188: { // The chase: the car that comes up behind the nearest cart
        const auto& gear = st.app.gear;
        const int   i = gear.dummies.chase ? gear.dummies.nearest(gear.feet) : -1;
        if (i < 0) return 0.0f;
        const gc_cart_t& c = gear.dummies.cart[i];
        const sb::Vec3   ahead{-std::sin(c.heading), std::cos(c.heading), 0.0f};
        const gm_vehicle_t* best = nullptr;
        float least = 1e9f;
        for (const gm_vehicle_t& v : gear.traffic.list) {
            const sb::Vec3 to = gear.dummies.weak_spot(i) - sb::Vec3{v.pos[0], v.pos[1], v.pos[2]};
            const float gap = dot(to, ahead);
            if (gap < 18.0f || gap >= least || std::fabs(to.x * ahead.y - to.y * ahead.x) > 9.0f) continue;
            least = gap;
            best  = &v;
        }
        return !best ? 0.0f : field == 188 ? best->pos[2] + best->half[2] : best->pos[field - 186];
    }
    case 189: return st.app.gear.dummies.cover;
    case 173: case 174: return static_cast<float>(st.app.gear.rush.vehicle[field - 173]);
    case 175: return st.app.gear.flow_shown() ? 1.0f : 0.0f;
    case 176: return static_cast<float>(st.app.gear.flow.score);
    case 177: return st.app.gear.flow.combo;
    case 178: return st.app.gear.flow.left;
    case 179: return st.app.gear.flow.age < 99.0f ? static_cast<float>(st.app.gear.flow.move) : -1.0f;
    case 180: return static_cast<float>(st.app.gear.flow_record());
    // mods/pilot-guns weapon in hand: weapon index, rounds, shots fired, cone, zoom, reload 0..1 or -1, seconds until ready, range damage dealt
    case 210: return static_cast<float>(st.app.current_weapon);
    case 211: return static_cast<float>(st.app.pilot_state().ammo);
    case 212: return static_cast<float>(st.app.pilot_state().total_shots);
    case 213: return st.app.pilot.out.spread_deg;
    case 214: return st.app.pilot_state().zoom;
    case 215: return st.app.pilot.out.reload_frac;
    case 216: return st.app.pilot_state().swap_sec;
    case 218: { const sb::CameraBasis b = st.app.view_basis(); return std::atan2(b.right.z, b.up.z) * sb::kRadToDeg; } // the whole view's roll
    case 217: return st.app.dummies.aggregate_stats().damage;
    case 219: return static_cast<float>(st.app.titanfall_changes());
    case 220: return static_cast<float>(st.app.pilot.data[PG_R201].clip_size);
    case 221: return static_cast<float>(sl_shots(&st.app.smart.cfg, &st.app.smart.st));
    case 250: return st.app.qm_state.sliding ? 1.0f : 0.0f;
    case 251: return st.app.slide_any_direction ? 1.0f : 0.0f;
    case 252: return st.app.pilot_original_values ? 1.0f : 0.0f;
    case 222: return st.app.qm_state.wall_running ? 1.0f : 0.0f;
    case 223: return st.app.qm_params.wall_run_time_limit;
    case 224: return static_cast<float>(st.app.assist.out.device);
    case 225: return static_cast<float>(st.app.assist.out.target);
    case 226: return st.app.assist.out.slow;
    case 227: { int on = 0; for (int d = 0; d < ASST_DEVICE_COUNT; ++d) on |= st.app.assist.devices.on[d] << d; return static_cast<float>(on); }
    // charge, speed-up, heat, bolts in the air, dummy hits, spare rounds, weapon list open, shots counted
    case 228: return st.app.pilot.out.charge_frac;
    case 229: return st.app.pilot.out.speedup_frac;
    case 230: return st.app.pilot.out.heat_frac;
    case 231: return static_cast<float>(st.app.bolts.flying.size());
    case 232: return static_cast<float>(st.app.dummies.aggregate_stats().total_hits());
    case 233: return static_cast<float>(st.app.pilot_state().spare);
    case 234: return st.app.weapon_list_open ? 1.0f : 0.0f;
    case 235: return static_cast<float>(st.app.aim_stats.shots_fired);
    // Grenades and explosions: kind, in hand, thrown, in the world, blasts dealt; armoured targets: health, degrees right and up
    // from the crosshair (260..262: the second one); Archer lock 0..1; pushing speed upwards; phase of the hand; satchels out
    case 238: return static_cast<float>(st.app.nades.kind);
    case 239: return st.app.nades.hand.have[st.app.nades.kind];
    case 240: return static_cast<float>(st.app.nades.thrown);
    case 241: return static_cast<float>(st.app.nades.live.size());
    case 242: return static_cast<float>(st.app.blasts.blasts_dealt);
    case 243: case 260: return st.app.blasts.armour.on ? st.app.blasts.armour.each[field == 260].hp() : -1.0f;
    case 244: case 245: case 261: case 262: {
        const sb::Vec3 d = st.app.blasts.armour.each[field > 260].middle() - st.app.eye_position();
        const sb::CameraBasis b = st.app.view_basis();
        const float x = sb::dot(d, b.right), y = sb::dot(d, b.up), z = sb::dot(d, b.forward);
        return std::atan2(field == 244 || field == 261 ? x : y, z) * sb::kRadToDeg;
    }
    case 246: return st.app.archer.st.count > 0 ? st.app.archer.st.lock[0].progress / static_cast<float>(std::max(1, st.app.archer.st.lock[0].need)) : 0.0f;
    case 247: return st.app.qm_state.vel[2];
    case 248: return static_cast<float>(st.app.nades.hand.phase);
    case 249: return static_cast<float>(st.app.nades.satchels());
    case 236: case 237: { // degrees to the right and up from the crosshair to the nearest dummy's chest
        const sb::Vec3 eye = st.app.eye_position();
        float near = 1e9f, out = 0.0f;
        for (const auto& d : st.app.dummies.dummies) {
            const sb::Vec3 to = d.zone_aim_point(sb::DummyZone::UpperBody) - eye;
            if (!d.active() || sb::length(to) >= near) continue;
            near = sb::length(to);
            const float right = sb::wrap_deg((st.app.cam_yaw_rad - sb::dir_yaw_rad(to)) * sb::kRadToDeg);
            out = field == 236 ? right : (std::asin(to.z / near) - st.app.cam_pitch_rad) * sb::kRadToDeg;
        }
        return out;
    }
    default: return 0.0f;
    }
}

// Debug / automation hooks (headless browser tests): 0 = mouse sensitivity, 1 = Swap sticks.
// Behaves like a player changing the value in the Tuning Panel.
EMSCRIPTEN_KEEPALIVE void sb_web_debug_set(int field, float value) {
    if (!g_web_state) return;
    auto& app = g_web_state->app;
    if (field == 0) app.mouse_sens_deg_per_px = std::clamp(value, sb::kMouseSensMin, sb::kMouseSensMax);
    if (field == 1) app.input.swap_sticks = value != 0.0f;
    if (field == 2) app.enter_apex_playground(value > 1.5f);
    if (field == 3) app.apex_practice_mode = value != 0.0f;
}

// Same text as Tuning Panel > Sandbox > Controller > Controller diagnostics.
EMSCRIPTEN_KEEPALIVE const char* sb_web_controller_report(void) {
    static std::string report;
    if (!g_web_state) return "";
    report = g_web_state->app.input.controller_report();
    return report.c_str();
}

// Steam Input Desktop-layout hint (detection lives in shell.html). op 0: 1 if the player dismissed it
// before (persisted setting); op 1: detected this session (Controller section shows the fix); op 2: the
// player dismissed it (saved right away so it never nags again).
EMSCRIPTEN_KEEPALIVE int sb_web_steam_desktop_hint(int op) {
    if (!g_web_state) return 0;
    auto& app = g_web_state->app;
    if (op == 1) app.steam_desktop_suspected = true;
    if (op == 2 && !app.steam_desktop_hint_dismissed) {
        app.steam_desktop_hint_dismissed = true;
        app.flush_settings_autosave();
    }
    return app.steam_desktop_hint_dismissed ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void sb_web_set_keyboard_layout(int esdf) {
    if (!g_web_state) return;
    const sb::KeyboardLayout layout = (esdf != 0) ? sb::KeyboardLayout::Esdf : sb::KeyboardLayout::Wasd;
    g_web_state->app.set_keyboard_layout(layout, false);
    if (g_web_state->app.settings_autosave) {
        g_web_state->app.flush_settings_autosave();
    }
}

EMSCRIPTEN_KEEPALIVE void sb_web_on_storage_ready(void) {
    if (!g_web_state) return;
    if (g_web_state->cli.smoke_frames == 0) {
        g_web_state->app.migrate_default_movement();
        g_web_state->app.migrate_grapple_cooldown();
        g_web_state->app.migrate_pilot_gun_roll();
        g_web_state->app.migrate_drill_key();
    }
    const bool loaded = g_web_state->app.reload_persistent_data();
    if (loaded) {
        g_web_state->web_settings_loaded = true;
    } else if (g_web_state->app.touch_controls_enabled) {
        g_web_state->app.phone_gyro_enabled = true;
        g_web_state->app.mark_player_prefs_persisted();
    }
    apply_link_skill(g_web_state->app, g_web_state->cli);
    // A link to a place (?place=pilot, apex, ...) keeps the movement that belongs there, whatever was saved
    const std::string& place = g_web_state->cli.teleport;
    if (place.rfind("pilot", 0) == 0) g_web_state->app.set_qm_preset(g_web_state->app.pilot_preset());
    if (place.rfind("apex", 0) == 0)  g_web_state->app.set_qm_preset(g_web_state->app.apex_preset());
    // and a link to a weapon (?weapon=kraber) keeps that weapon
    if (sb::WeaponId picked{}; sb::weapon_from_key(g_web_state->cli.weapon.c_str(), picked)) g_web_state->app.select_weapon(picked);
    if (const int kind = gn_from_key(g_web_state->cli.grenade.c_str()); kind >= 0) g_web_state->app.nades.on = true, g_web_state->app.select_nade(kind);
    if (g_web_state->cli.armour_target) g_web_state->app.blasts.armour.on = true;
    g_web_state->app.fullscreen = g_web_state->applied_fullscreen;
    // Values as loaded (or defaults on a fresh install) count as saved; changes from here on auto-save.
    g_web_state->app.reset_settings_autosave();
    g_web_state->app.settings_autosave = g_web_state->cli.smoke_frames == 0;
    EM_ASM({
        if (window.onSandboxStorageReady) {
            window.onSandboxStorageReady($0 !== 0);
        }
    }, g_web_state->app.input.bindings.is_esdf() ? 1 : 0);
}

// beforeunload (e.g. Ctrl+W): the keyups for Ctrl / W go to the browser's "Leave page?" prompt.
EMSCRIPTEN_KEEPALIVE void sb_web_reset_input(void) {
    if (!g_web_state) return;
    g_web_state->reset_web_input();
}

// open_menu = 0 when the lock was lost to something other than the player (beforeunload prompt,
// focus change): gameplay stays up with the "Click to capture mouse" hint instead of the Tuning Panel.
EMSCRIPTEN_KEEPALIVE void sb_web_on_pointer_lock_change(int locked, int open_menu) {
    if (!g_web_state) return;
    const bool was_locked = g_web_state->web_pointer_locked;
    g_web_state->web_pointer_locked = (locked != 0);
    if (g_web_state->web_pointer_locked && !was_locked) {
        // Drop any pre-lock absolute cursor jump and swallow the relock click so no stray shot fires.
        SDL_FlushEvent(SDL_EVENT_MOUSE_MOTION);
        g_web_state->app.input.clear_transient_state();
        g_web_state->web_swallow_relock_click = true;
    } else if (!g_web_state->web_pointer_locked) {
        g_web_state->web_swallow_relock_click = false;
        g_web_state->reset_web_input();
        if (open_menu && was_locked && g_web_state->web_started && !g_web_state->app.touch_controls_enabled) {
            if (!g_web_state->is_any_ui_open()) {
                g_web_state->app.ui_open = true;
            }
        }
    }
    g_web_state->sync_mouse_capture(false);
    g_web_state->notify_web_ui_state();
}

EMSCRIPTEN_KEEPALIVE void sb_web_set_mouse_motion_scale(float scale) {
    if (!g_web_state) return;
    g_web_state->app.input.set_mouse_motion_scale(scale);
}

EMSCRIPTEN_KEEPALIVE void sb_web_enable_touch_ui(int enable) {
    if (!g_web_state) return;
    g_web_state->enable_web_touch_mode(enable != 0);
    g_web_state->notify_web_ui_state();
}

EMSCRIPTEN_KEEPALIVE void sb_web_toggle_menu(void) {
    if (!g_web_state) return;
    g_web_state->web_started = true;
    g_web_state->app.resume_audio_on_gesture();
    // Called synchronously from shell.html's Tab keydown, so the pointer-lock request is inside the gesture.
    g_web_state->toggle_menu(true);
    g_web_state->notify_web_ui_state();
}

} // extern "C"
#endif // __EMSCRIPTEN__

int main(int argc, char** argv) {
    auto state = std::make_unique<MainLoopState>();
    state->cli = parse_cli(argc, argv);
    const CliOptions& cli = state->cli;

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
#if defined(__ANDROID__)
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_SENSOR)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    // On its own: a machine or browser without audio still plays, only silently
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("[sandbox] No audio (continuing silently): %s", SDL_GetError());
    }

#if defined(__ANDROID__) || defined(SB_USE_GLES3)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    SDL_WindowFlags win_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#if defined(__ANDROID__)
    win_flags |= SDL_WINDOW_FULLSCREEN;
#endif
    if (cli.free_mouse) {
        win_flags |= SDL_WINDOW_HIDDEN; // still renders; never pops up or takes focus
        SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "0");
#if defined(_WIN32)
        // Windows answers a mouse move sent to a window the real cursor is not over with WM_MOUSELEAVE, which
        // SDL turns into a jump to the real cursor's position. Drop it so only the sent input counts.
        SDL_SetWindowsMessageHook([](void*, MSG* m) { return m->message != WM_MOUSELEAVE; }, nullptr);
#endif
    }

    int req_w = cli.width;
    int req_h = cli.height;
#if defined(__EMSCRIPTEN__)
    req_w = std::max(320, EM_ASM_INT({ return Math.round(window.innerWidth || 1280); }));
    req_h = std::max(240, EM_ASM_INT({ return Math.round(window.innerHeight || 720); }));
#endif

    SDL_Window* window = SDL_CreateWindow(
        "portable-mods Testing Sandbox",
        req_w, req_h,
        win_flags);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    state->window = window;

    SDL_GLContext gl_ctx = SDL_GL_CreateContext(window);
    if (!gl_ctx) {
        std::fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    state->gl_ctx = gl_ctx;
    SDL_GL_MakeCurrent(window, gl_ctx);
    SDL_GL_SetSwapInterval(cli.smoke_frames > 0 ? 0 : 1);

    if (!sb_gl_load(reinterpret_cast<void* (*)(const char*)>(SDL_GL_GetProcAddress))) {
        std::fprintf(stderr, "Failed to load OpenGL functions\n");
        SDL_GL_DestroyContext(gl_ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    const char* gl_ver = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const char* gl_ren = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    SDL_Log("[sandbox] OpenGL: %s | Renderer: %s", gl_ver ? gl_ver : "?", gl_ren ? gl_ren : "?");

    int init_win_w = req_w, init_win_h = req_h;
    SDL_GetWindowSize(window, &init_win_w, &init_win_h);
    const float init_disp_scale = std::max(1.0f, SDL_GetWindowDisplayScale(window));
    const float init_px_dens    = std::max(1.0f, SDL_GetWindowPixelDensity(window));
    const float init_ui_scale   = init_disp_scale / init_px_dens;
#if defined(__ANDROID__)
    const bool use_mobile_style = true;
    const float mobile_imgui_scale = std::clamp(
        std::max(init_ui_scale, static_cast<float>(init_win_h) / 540.0f), 1.15f, 2.35f);
#elif defined(__EMSCRIPTEN__)
    const bool use_mobile_style = cli.touch_ui;
    const float mobile_imgui_scale = 1.0f;
#else
    const bool use_mobile_style = cli.touch_ui;
    const float mobile_imgui_scale = cli.touch_ui ? std::clamp(init_ui_scale * 1.15f, 1.10f, 1.80f) : 1.0f;
#endif

    // Dear ImGui setup
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    state->android_font_scale         = mobile_imgui_scale;
    state->imgui_font_loaded_at_scale = use_mobile_style ? load_android_imgui_font(mobile_imgui_scale) : false;
    sb::apply_sandbox_imgui_style(use_mobile_style, mobile_imgui_scale, state->imgui_font_loaded_at_scale);
    state->imgui_style_initialized = true;
    state->imgui_style_is_touch    = use_mobile_style;
    state->imgui_style_scale       = mobile_imgui_scale;
    ImGui_ImplSDL3_InitForOpenGL(window, gl_ctx);
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, nullptr, 0);
    ImGui_ImplOpenGL3_Init(sb::imgui_glsl_version_string());

    sb::SandboxApp& app = state->app;
    app.ui_layout_scale = use_mobile_style ? mobile_imgui_scale : 1.0f;
    app.touch.set_display_scale(std::max(1.0f, init_ui_scale));
    std::string fpv_data_dir = cli.fpv_data_dir;
#if defined(__ANDROID__)
    if (char* pref_path = SDL_GetPrefPath("Kabosune", "PortableModsSandbox")) {
        app.data_dir      = pref_path;
        app.settings_path = app.data_dir + "sandbox_settings.ini";
        if (fpv_data_dir.empty()) {
            fpv_data_dir = app.data_dir + "libfpv_data";
        }
        SDL_free(pref_path);
    } else if (const char* internal = SDL_GetAndroidInternalStoragePath(); internal && internal[0] != '\0') {
        app.data_dir      = std::string(internal) + "/";
        app.settings_path = app.data_dir + "sandbox_settings.ini";
        if (fpv_data_dir.empty()) {
            fpv_data_dir = app.data_dir + "libfpv_data";
        }
    }
#elif defined(__EMSCRIPTEN__)
    EM_ASM({
        try {
            if (typeof FS !== 'undefined') {
                try { FS.mkdir('/persist'); } catch (e) {}
                var idbfs = (FS.filesystems && FS.filesystems.IDBFS)
                    ? FS.filesystems.IDBFS
                    : (typeof IDBFS !== 'undefined' ? IDBFS : null);
                if (idbfs) {
                    FS.mount(idbfs, {}, '/persist');
                    window.__sbPersistMounted = true;
                    FS.syncfs(true, function(err) {
                        if (err) {
                            console.warn('[sandbox] IDBFS load error:', err);
                        } else if (Module && Module._sb_web_on_storage_ready) {
                            Module._sb_web_on_storage_ready();
                        }
                    });
                }
            }
        } catch (e) {
            console.warn('[sandbox] Persistent storage unavailable, using memory:', e);
        }
    });
    app.data_dir      = "/persist/";
    app.settings_path = "/persist/sandbox_settings.ini";
#else
    if (const char* base_path = SDL_GetBasePath(); base_path && base_path[0] != '\0') {
        app.data_dir      = base_path;
        app.settings_path = app.data_dir + "sandbox_settings.ini";
    }
#endif
    if (cli.touch_ui) {
        app.touch_controls_enabled = true;
        app.mobile_ui_mode         = true;
        app.hud_expanded           = false;
    }
    app.input.gamepads_disabled = cli.no_gamepad;
    if (!app.init(fpv_data_dir)) {
        std::fprintf(stderr, "[sandbox] SandboxApp::init failed\n");
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        SDL_GL_DestroyContext(gl_ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    app.init_gl();

    // Auto-load local sandbox_settings.ini on interactive launch (skip during deterministic --smoke-frames runs).
    // Interactive desktop launches default to borderless fullscreen (fresh install / missing key);
    // a saved fullscreen=0 keeps players who chose windowed in a window. Smoke runs & web stay windowed.
    if (cli.smoke_frames == 0) {
        app.parkour.load(app.data_dir + "parkour.txt");
#if defined(__EMSCRIPTEN__)
        app.fullscreen = false;
        app.load_settings(false);
#else
        app.fullscreen = sb::SandboxSettings{}.fullscreen;
        if (cli.screenshot_path.empty()) {
            app.migrate_default_movement();
            app.migrate_grapple_cooldown();
            app.migrate_pilot_gun_roll();
            app.migrate_drill_key();
        }
        app.load_settings(true);
#endif
    }
    app.fullscreen_persisted = app.fullscreen;
    for (const std::string& line : cli.tune) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos || !app.tuning.read(line.substr(0, eq), line.substr(eq + 1))) SDL_Log("[sandbox] --tune: unknown value %s", line.c_str());
    }
    if (!cli.tune.empty()) {
        app.apply_tuning();
        app.tuning.apply_movement(app.qm_preset, app.qm_params);
    }

    // Apply CLI launch configuration (overrides loaded settings cleanly)
    if (!cli.preset.empty()) {
        qm_preset_id_t pid = QM_PRESET_QUAKE_VQ3;
        if (cli.preset == "apex" || cli.preset == "apex_legends") {
            app.set_qm_preset(QM_PRESET_APEX_LEGENDS);
        } else if (qm_preset_from_name(cli.preset.c_str(), &pid)) {
            app.set_qm_preset(pid);
        }
    }
    apply_link_skill(app, cli);
    if (cli.teleport == "movement")      app.teleport(sb::TeleportId::MovementWing);
    else if (cli.teleport == "aim")      app.teleport(sb::TeleportId::AimingRange);
#if SB_WITH_FPV
    else if (cli.teleport == "fpv")      app.teleport(sb::TeleportId::FpvYard);
#endif
    else if (cli.teleport == "trainer" || cli.teleport == "adv" || cli.teleport == "advanced")
                                         app.teleport(sb::TeleportId::AdvancedTrainer);
    else if (cli.teleport == "duel" || cli.teleport == "arena")
                                         app.teleport(sb::TeleportId::DuelArena);
    else if (cli.teleport == "apex_playground" || cli.teleport == "apex")
                                         app.enter_apex_playground(false);
    else if (cli.teleport == "pilot" || cli.teleport == "pilot_course")
                                         app.enter_pilot_course(false);
    else if (cli.teleport == "pilot_yard")
                                         app.enter_pilot_course(true);
    else if (cli.teleport == "apex_course" || cli.teleport == "course")
                                         app.enter_apex_playground(true);
    else                                 app.teleport(sb::TeleportId::HubSpawn);

#if SB_WITH_FPV
    if (cli.fpv_view == "chase")         app.fpv_cam_view = sb::FpvCamView::Chase;
    else if (cli.fpv_view == "los")      app.fpv_cam_view = sb::FpvCamView::Los;
    else                                 app.fpv_cam_view = sb::FpvCamView::Fpv;

    if (cli.mode == "fpv" && app.fpv.is_ready()) {
        app.fpv_mode = true;
        app.fpv.set_active_mode(true, app.fpv_cam_view);
    }
#endif
#if SB_WITH_POGO
    if (cli.mode == "pogo" || cli.mode == "tower" || cli.mode == "crown" || cli.mode == "prism")
        app.toggle_pogo_mode();
    if (cli.mode == "crown") app.pogo.start_tower(false,true);
    if (cli.mode == "prism") app.pogo.start_spar();
    if (cli.mode == "tower") app.pogo.start_tower(false);
#endif
    if (cli.mode == "web" || cli.mode == "web-swing") app.toggle_web_mode();
    if (cli.mode == "wallride") app.toggle_wall_ride_mode();
    if (cli.mode == "rope") {
        app.toggle_rope_mode();
        app.rope.autopilot = cli.rope_bot;
        rs_preset_id_t id = app.rope.preset;
        if (rs_preset_from_name(cli.rope_preset.c_str(), &id)) app.rope.set_preset(id);
    }
    if (cli.mode.rfind("gear", 0) == 0) { // gear, gear-course, gear-dummies, gear-carts, gear-chase, gear-walkers, and the first three with gear-classic
        const bool classic = cli.mode.rfind("gear-classic", 0) == 0;
        const std::string place = cli.mode.substr(classic ? 12 : 4);
        app.open_gear(place == "-course", classic);
        app.gear.autopilot = cli.gear_bot;
        mg_preset_id_t id = app.gear.preset;
        if (mg_preset_from_name(cli.gear_preset.c_str(), &id)) app.gear.set_preset(id);
        if (place == "-dummies") app.train_gear(true, classic);
        if (place == "-carts" && !classic) app.train_gear(true, false, true);
        if (place == "-chase" && !classic) app.train_gear(true, false, false, false, true);
        if (place == "-walkers" && !classic) app.train_gear(true, false, false, true);
    }
    app.ui_open          = cli.ui_open;
    if (cli.mode == "parkour") {
        for (int i = 0; i < PKG_STYLE_COUNT; ++i) {
            std::string name = pkg_style_name(static_cast<PkgCourseStyle>(i));
            for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (name == cli.parkour_style) app.parkour.options.style = i;
        }
        app.enter_parkour();
        if (!cli.parkour_seed.empty()) {
            app.parkour.seed_text = cli.parkour_seed;
            app.parkour_restart(false);
            app.parkour_play();
            for (const auto& item : app.parkour.pieces) {
                const PkgPiece& p = item.piece;
                if (cli.parkour_at < 0.0f || p.distance < cli.parkour_at || p.kind == PKG_WALL || p.kind == PKG_ANCHOR) continue;
                app.place_player({p.entry[0], p.entry[1], p.entry[2] + 0.05f}, p.yaw, 0.0f);
                break;
            }
        }
    }
    app.fa_debug_ellipse = cli.debug_ellipse;
    if (cli.ascii_mode > 0) {
        app.ascii_mode  = true;
        app.ascii_edges = cli.ascii_mode > 1;
    }
    app.requested_ui_tab = parse_ui_tab_index(cli.ui_tab);
    if (app.requested_ui_tab == sb::kTitanfallTab) {
        static const char* const pages[] = {"titanfall-guns", "titanfall-lock", "titanfall-assist", "titanfall-move", "titanfall-courses"};
        for (int i = 0; i < 5; ++i) if (cli.ui_tab == pages[i]) app.titanfall_page = i;
        app.titanfall_only_changed = cli.ui_tab == "titanfall-changed";
    }
    if (cli.fullscreen) {
        app.fullscreen = true;
    }
    if (cli.windowed) {
        app.fullscreen = false;
    }
    app.ui_gyro_advanced_open = cli.gyro_advanced;
    // Gyro Mode / Flick Stick as loaded (plus any one-run CLI override such as --flick-stick)
    // count as saved; only a change the player makes from here on is written to the ini.
    app.mark_player_prefs_persisted();
    SDL_Log("[sandbox] Gyro Mode: %s | Flick Stick: %s",
            wa_gyro_mode_name(app.wa_player.gyro_cfg.mode), app.wa_player.flick_cfg.enabled ? "On" : "Off");
    if (cli.flick_stick) app.wa_player.flick_cfg.enabled = 1;
    app.ui_scroll_to = cli.ui_scroll_to;
    if (cli.demo_stick) {
        app.demo_stick_active = true;
        app.demo_stick[0]     = cli.demo_stick_x;
        app.demo_stick[1]     = cli.demo_stick_y;
    }

    // Aiming Range strafe dummy / drill CLI overrides
    if (cli.dummy == "on")  app.dummies.cfg.enabled = true;
    if (cli.dummy == "off") app.dummies.cfg.enabled = false;
    if (cli.dummy_pattern == "static")      app.dummies.cfg.pattern = sb::DummyPattern::Static;
    else if (cli.dummy_pattern == "strafe") app.dummies.cfg.pattern = sb::DummyPattern::StrafeADAD;
    else if (cli.dummy_pattern == "walk")   app.dummies.cfg.pattern = sb::DummyPattern::RandomWalk;
    if (cli.dummy_dist > 0) app.dummies.row_mask = (cli.dummy_dist <= 17) ? 1 : (cli.dummy_dist <= 37 ? 2 : 4);
    if (!cli.dummy_rows.empty()) {
        int mask = 0;
        if (cli.dummy_rows.find("10") != std::string::npos) mask |= 1;
        if (cli.dummy_rows.find("25") != std::string::npos) mask |= 2;
        if (cli.dummy_rows.find("50") != std::string::npos) mask |= 4;
        app.dummies.row_mask = mask;
    }
    if (cli.dummy_per_row > 0) app.dummies.per_row = std::clamp(cli.dummy_per_row, 1, sb::kDummyMaxPerRow);
    if (cli.dummy_seed >= 0) app.dummies.cfg.seed = static_cast<uint32_t>(cli.dummy_seed);
    if (sb::WeaponId picked{}; sb::weapon_from_key(cli.weapon.c_str(), picked)) app.select_weapon(picked);
    if (const int kind = gn_from_key(cli.grenade.c_str()); kind >= 0) app.nades.on = true, app.select_nade(kind);
    if (cli.armour_target) app.blasts.armour.on = true;
    app.force_ads_hold = cli.ads_hold;
    if (cli.assist_overlay) app.assist.overlay = true;
    if (cli.force_original_aim >= 0) app.fa_force_original_aim = cli.force_original_aim != 0;
    if (!cli.dummy.empty() || !cli.dummy_pattern.empty() || cli.dummy_dist > 0 || cli.dummy_seed >= 0 ||
        !cli.dummy_rows.empty() || cli.dummy_per_row > 0) {
        app.reset_dummy();
    }
    if (cli.range_bot == "head")       app.range_bot = sb::SandboxApp::RangeBot::DummyHead;
    else if (cli.range_bot == "body")  app.range_bot = sb::SandboxApp::RangeBot::DummyBody;
    else if (cli.range_bot == "drill") app.range_bot = sb::SandboxApp::RangeBot::Drill;
    else if (cli.range_bot == "discs") app.range_bot = sb::SandboxApp::RangeBot::Discs;
    app.range_bot_shot_limit = cli.range_bot_shots;
    if (cli.disc_launchers == "near")      app.discs.cfg.launchers = sb::DiscLaunchers::Near;
    else if (cli.disc_launchers == "mid")  app.discs.cfg.launchers = sb::DiscLaunchers::Mid;
    else if (cli.disc_launchers == "far")  app.discs.cfg.launchers = sb::DiscLaunchers::Far;
    else if (cli.disc_launchers == "both" || cli.disc_launchers == "all") app.discs.cfg.launchers = sb::DiscLaunchers::All;
    if (cli.disc_size > 0.0f) app.discs.cfg.radius = std::clamp(cli.disc_size, sb::kDiscMinRadius, sb::kDiscMaxRadius);
    if (!cli.disc_launchers.empty() || cli.disc_size > 0.0f) app.reset_discs();
    if (cli.drill_difficulty == "easy")          app.drill_cfg.difficulty = sb::DrillDifficulty::Easy;
    else if (cli.drill_difficulty == "standard") app.drill_cfg.difficulty = sb::DrillDifficulty::Standard;
    else if (cli.drill_difficulty == "hard")     app.drill_cfg.difficulty = sb::DrillDifficulty::Hard;
    if (cli.drill_duration > 0.0f) app.drill_cfg.duration_s = std::clamp(cli.drill_duration, 1.0f, 120.0f);
    if (cli.drill_seed >= 0) app.drill_cfg.seed = static_cast<uint32_t>(cli.drill_seed);
    if (!cli.drill.empty()) {
        if (cli.drill == "track")       app.drill_cfg.type = sb::DrillType::SmoothTrack;
        else if (cli.drill == "ladder") app.drill_cfg.type = sb::DrillType::VerticalLadder;
        else                            app.drill_cfg.type = sb::DrillType::StaticGrid;
        app.start_drill();
    }
    if (!cli.ui_focus.empty()) app.ui_scroll_to = cli.ui_focus; // alias of --ui-scroll-to range|drills|mouse

    // Phase 3: Advanced Aim Trainer CLI overrides
    if (cli.smoke_frames > 0) app.adv_persist_to_disk = false;
    if (cli.seed_demo_history) {
        aa_session_init(&app.adv_trainer.session());
        app.adv_trainer.seed_demo_history();
    }
    if (cli.adv_difficulty == "easy")          app.adv_trainer_cfg.difficulty = sb::AdvDifficulty::Easy;
    else if (cli.adv_difficulty == "standard") app.adv_trainer_cfg.difficulty = sb::AdvDifficulty::Standard;
    else if (cli.adv_difficulty == "hard")     app.adv_trainer_cfg.difficulty = sb::AdvDifficulty::Hard;
    if (cli.adv_duration > 0.0f)  app.adv_trainer_cfg.duration_s  = std::clamp(cli.adv_duration, 3.0f, 180.0f);
    if (cli.adv_countdown >= 0.0f) app.adv_trainer_cfg.countdown_s = std::clamp(cli.adv_countdown, 0.0f, 5.0f);
    if (cli.adv_seed >= 0)        app.adv_trainer_cfg.seed        = static_cast<uint32_t>(cli.adv_seed);
    if (cli.adv_adaptive)         app.adv_trainer_cfg.adaptive_difficulty = true;
    if (cli.adv_bot)              app.adv_bot_enabled = true;
    if (!cli.adv_scenario.empty()) {
        app.adv_trainer_cfg.scenario = parse_adv_scenario(cli.adv_scenario);
        app.start_adv_trainer();
    }
    if (cli.show_report) app.adv_report_open = true;
    if (cli.show_trends) app.adv_trends_open = true;

    // Phase 4: 1v1 Duel Arena CLI overrides
    if (cli.duel_difficulty == "easy")        app.duel_cfg.apply_difficulty_preset(sb::DuelDifficulty::Easy);
    else if (cli.duel_difficulty == "medium") app.duel_cfg.apply_difficulty_preset(sb::DuelDifficulty::Medium);
    else if (cli.duel_difficulty == "hard")   app.duel_cfg.apply_difficulty_preset(sb::DuelDifficulty::Hard);
    else if (cli.duel_difficulty == "pro")    app.duel_cfg.apply_difficulty_preset(sb::DuelDifficulty::Pro);
    if (cli.duel_rounds > 0)                  app.duel_cfg.first_to_rounds = std::clamp(cli.duel_rounds, 1, 15);
    if (cli.duel_countdown >= 0.0f)           app.duel_cfg.round_countdown_s = std::clamp(cli.duel_countdown, 0.0f, 5.0f);
    if (const int lesson = sb::movement_lesson_index(cli.lesson); lesson >= 0) {
        app.enter_lesson(lesson);
        app.lesson_go_to(cli.lesson_page - 1);
    } else if (cli.lesson_list) {
        app.ui_open = true;
        app.requested_ui_tab = sb::kLessonTab;
    }
    if (cli.duel_seed >= 0)                   app.duel_cfg.seed = static_cast<uint32_t>(cli.duel_seed);
    if (cli.duel_bot_weapon == "battle")      app.duel_cfg.bot_weapon = sb::WeaponId::BattleRifle;
    else if (cli.duel_bot_weapon == "sniper") app.duel_cfg.bot_weapon = sb::WeaponId::Sniper;
    else if (cli.duel_bot_weapon == "shotgun")app.duel_cfg.bot_weapon = sb::WeaponId::Shotgun;
    else if (cli.duel_bot_weapon == "auto")   app.duel_cfg.bot_weapon = sb::WeaponId::AutoRifle;
    if (cli.duel_player_bot)                  app.duel_player_bot = true;
    if (cli.duel_start) {
        app.start_duel();
    }
    if (cli.duel_show_summary) {
        if (!app.duel.last_summary().valid) {
            app.duel.seed_demo_summary(app.duel_cfg, app.build_adv_settings_snapshot());
            app.finish_duel_match();
        }
        app.duel_summary_open = true;
    }

    // Settings auto-save (menu close / slider release) only for player launches: scripted runs and
    // other one-run CLI overrides must never be written into the player's ini.
    {
        bool player_launch = cli.smoke_frames == 0 && !cli.free_mouse && cli.screenshot_path.empty();
        for (int i = 1; i < argc && player_launch; ++i) {
            const std::string a = argv[i];
            if (a == "--lesson") { if (i + 1 < argc && argv[i + 1][0] != '-') ++i; } // finished lessons are saved
            else if (a != "--fullscreen" && a != "--windowed") player_launch = false;
        }
        app.reset_settings_autosave();
#if defined(__EMSCRIPTEN__)
        (void)player_launch;
        app.settings_autosave = false; // enabled by sb_web_on_storage_ready once IDBFS has been read
#else
        app.settings_autosave = player_launch;
#endif
    }

    state->applied_fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
    state->sync_fullscreen();
    state->cli_overrides_applied = true;
    state->sync_mouse_capture();
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
    SDL_StartTextInput(window);
    state->text_input_active = true;
#else
    state->text_input_active = false;
#endif

    state->prev_ticks = SDL_GetPerformanceCounter();
    state->tick_freq  = static_cast<double>(SDL_GetPerformanceFrequency());
    state->watch_ctx  = LifecycleWatchCtx{
        &state->app, &state->lifecycle_mtx, &state->app_in_background, &state->app_terminating, &state->reset_clock_flag};
    SDL_AddEventWatch(android_lifecycle_event_watch, &state->watch_ctx);

#if defined(__EMSCRIPTEN__)
    g_web_state = state.release();
    EM_ASM({
        if (window.onSandboxReady) {
            window.onSandboxReady();
        }
    });
    emscripten_set_main_loop_arg(emscripten_main_loop, g_web_state, 0, 1);
    return 0;
#else
    while (state->running && !state->app_terminating.load(std::memory_order_acquire)) {
        state->step_one_frame();
    }

    const bool had_gl_error = state->gl_error_seen;
    SDL_RemoveEventWatch(android_lifecycle_event_watch, &state->watch_ctx);
    if (state->text_input_active) {
        SDL_StopTextInput(window);
    }
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, nullptr, 0);
    state->app.shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(gl_ctx);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return had_gl_error ? 1 : 0;
#endif
}
