// Headless integration test for the parkour mode: the real SandboxApp + Jolt world on generated courses.

#define SB_GL_LOADER_IMPLEMENTATION
#include "parkour_movement.h"
#include "gl_loader.h"
#include "imgui.h"
#include "parkour_ui.h"
#include "sandbox_app.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

using namespace sb;

int g_pass = 0;
int g_fail = 0;

#define CHECK_F(cond, fmt, ...)                                                    \
    do {                                                                           \
        char _buf[512];                                                            \
        std::snprintf(_buf, sizeof(_buf), fmt, __VA_ARGS__);                       \
        if (cond) {                                                                \
            g_pass++;                                                              \
            std::printf("[PASS] %s\n", _buf);                                      \
        } else {                                                                   \
            g_fail++;                                                              \
            std::fprintf(stderr, "[FAIL] %s (%s:%d)\n", _buf, __FILE__, __LINE__); \
        }                                                                          \
    } while (0)
#define CHECK(cond, msg) CHECK_F(cond, "%s", msg)

constexpr float kDt = 1.0f / 120.0f;

InputFrame drive(float fwd, float right = 0.0f, bool jump = false, bool crouch = false) {
    InputFrame in{};
    in.move_forward = fwd;
    in.move_right   = right;
    in.jump_pressed = in.jump_held = jump;
    in.crouch_held  = crouch;
    return in;
}

void run(SandboxApp& a, const InputFrame& in, float sec) {
    for (int i = 0; i < static_cast<int>(sec / kDt + 0.5f); ++i) a.step_frame(in, kDt);
}

Vec3 top_of(const PkgPiece& p) {
    float r[3], f[3], u[3];
    pkg_piece_axes(&p, r, f, u);
    return {p.center[0] + u[0] * p.half[2], p.center[1] + u[1] * p.half[2], p.center[2] + u[2] * p.half[2] + 0.05f};
}

// The starting choice changes with kParkourGrappleSpotsReady; these tests do not
ParkourOptions with_grapple() {
    ParkourOptions o;
    o.grapple_free = false;
    return o;
}

// Into a run with these options, on a set seed, standing on the start
void begin(SandboxApp& a, const ParkourOptions& o, const std::string& seed) {
    a.enter_parkour();
    a.parkour.options   = o;
    a.parkour.seed_text = seed;
    a.parkour_restart(false);
    a.parkour_play();
    run(a, drive(0), 0.2f);
}

void lose(SandboxApp& a) {
    a.step_frame(drive(1), kDt);
    const Vec3 p = a.player_char.feet_pos;
    a.place_player({p.x, p.y, a.parkour.void_height(p) - 1.0f}, 0.0f, 0.0f);
    a.step_frame(drive(0), kDt);
}

// Hops from the newest solid piece to the next newest until `want` says stop
template <typename Want> const PkgPiece* travel(SandboxApp& a, Want want) {
    for (int i = 0; i < 4000; ++i) {
        for (const auto& item : a.parkour.pieces)
            if (want(item.piece)) return &item.piece;
        const PkgPiece* to = nullptr;
        for (const auto& item : a.parkour.pieces)
            if (item.piece.kind != PKG_WALL && item.piece.kind != PKG_ANCHOR && !item.piece.optional) to = &item.piece;
        if (!to) return nullptr;
        a.place_player(top_of(*to), to->yaw, 0.0f);
        a.step_frame(drive(0.2f), kDt);
        if (a.parkour.phase != ParkourPhase::Running) return nullptr;
    }
    return nullptr;
}

void test_loss_and_restart(SandboxApp& a) {
    begin(a, with_grapple(), "11");
    CHECK(a.parkour.phase == ParkourPhase::Ready && a.parkour.time_sec == 0.0f && a.player_char.on_ground, "stands on the start; the clock waits");
    // Straight off the side, on foot
    for (int i = 0; i < 1200 && a.parkour.phase != ParkourPhase::Falling; ++i) a.step_frame(drive(0, 1), kDt);
    CHECK(a.parkour.phase == ParkourPhase::Falling, "walking off into the void loses the run");
    const float t = a.parkour.time_sec;
    CHECK_F(t > 0.3f, "the clock ran (%.2f s)", t);
    run(a, drive(0), 0.5f);
    CHECK(a.parkour.phase == ParkourPhase::Lost, "the result follows a short fall");
    run(a, drive(0), 0.5f);
    CHECK(a.parkour.time_sec == t, "the clock stays stopped on the result");
    a.gr_state.power = 0.0f;
    a.step_frame(drive(0, 0, true), kDt);
    CHECK(a.parkour.phase == ParkourPhase::Ready && a.parkour.seed_text == "11", "one jump press restarts the same course");
    CHECK(gr_charges(&a.active_gr_params(), &a.gr_state) == 2, "the grapple is full again after a restart");
    run(a, drive(0), 0.3f);
    CHECK(a.parkour.phase == ParkourPhase::Ready, "the restart press neither jumps nor starts the clock");
    a.parkour_restart(true);
    CHECK(a.parkour.seed_text != "11", "a new course gets a new seed");
    a.reset_player();
    CHECK(a.parkour.active && a.parkour.phase == ParkourPhase::Ready, "R restarts inside the mode");
    a.leave_parkour();
}

void test_finish_and_bests(SandboxApp& a, const std::string& file) {
    std::filesystem::remove(file);
    ParkourMode& pk = a.parkour;
    pk.load(file);
    ParkourOptions o = with_grapple();
    o.course = true;
    float times[2] = {};
    for (int lap = 0; lap < 2; ++lap) {
        begin(a, o, "5");
        a.step_frame(drive(1), kDt);
        if (lap == 0) run(a, drive(0), 0.5f); // the first lap is slower
        const PkgPiece* gate = travel(a, [](const PkgPiece& p) { return p.kind == PKG_FINISH; });
        CHECK(gate != nullptr, "a course has a finish");
        if (!gate) return;
        a.place_player(top_of(*gate), gate->yaw, 0.0f);
        run(a, drive(0), 0.1f);
        CHECK(pk.phase == ParkourPhase::Finished && pk.new_best, "landing on the finish ends the course with a new best");
        times[lap] = pk.time_sec;
        run(a, drive(0), 1.5f);
        CHECK(pk.time_sec == times[lap] && pk.phase == ParkourPhase::Finished, "the finish time stays");
        a.leave_parkour();
    }
    CHECK(std::fabs(pk.course_time(o, "5") - times[1]) < 1e-4f && pk.course_time(o, "6") == 0.0f, "the course keeps its own time");
    ParkourOptions other = o;
    other.grapple = ParkourGrapple::Original;
    CHECK(pk.course_time(other, "5") == 0.0f, "a slower grapple makes another course");
    other.grapple = ParkourGrapple::Unlimited;
    CHECK(pk.course_time(other, "5") == 0.0f, "a faster grapple does not share its time");
    CHECK_F(times[1] < times[0] && pk.best_time[o.difficulty][0] == times[1], "the faster lap is the best (%.2f, %.2f)", times[0], times[1]);

    // Each board on its own
    auto fall = [&](int difficulty, bool free, ParkourGrapple g, float recharge) {
        ParkourOptions e = with_grapple();
        e.difficulty = difficulty; e.grapple_free = free; e.grapple = g; e.grapple_recharge = recharge;
        begin(a, e, "3");
        a.step_frame(drive(1), kDt);
        travel(a, [&](const PkgPiece& p) { return p.distance > 170.0f + 10.0f * difficulty; });
        lose(a);
        CHECK(pk.phase == ParkourPhase::Falling, "fell");
        a.leave_parkour();
    };
    fall(PKG_EASY, false, ParkourGrapple::Half, 0.5f);
    const float easy = pk.best_distance[PKG_EASY][kParkourBoardGrapple];
    CHECK_F(easy > 10.0f && pk.best_distance[PKG_EASY][kParkourBoardCustom] == 0.0f && pk.best_distance[PKG_EASY][kParkourBoardFree] == 0.0f &&
            pk.best_distance[PKG_HARD][kParkourBoardGrapple] == 0.0f, "an endless best goes to its own board only (%.0f m)", easy);
    fall(PKG_EASY, false, ParkourGrapple::Unlimited, 0.5f);
    CHECK(pk.best_distance[PKG_EASY][kParkourBoardCustom] > 0.0f, "unlimited uses the custom board");
    fall(PKG_EASY, true, ParkourGrapple::Unlimited, 0.5f);
    CHECK(pk.best_distance[PKG_EASY][kParkourBoardFree] > 0.0f, "grapple-free has its own board");
    fall(PKG_HARD, false, ParkourGrapple::Custom, 1.5f);
    CHECK(pk.best_distance[PKG_HARD][kParkourBoardGrapple] > 0.0f && pk.best_distance[PKG_HARD][kParkourBoardCustom] == 0.0f, "slower recharge stays on the normal board");

    ParkourOptions edge = with_grapple();
    edge.grapple = ParkourGrapple::Custom;
    edge.grapple_recharge = 0.5f;
    CHECK(edge.board() == kParkourBoardGrapple, "custom at exactly half is the normal board");
    edge.grapple_recharge = 0.45f;
    CHECK(edge.board() == kParkourBoardCustom, "just faster than half is the custom board");

    pk.options.grapple_free = true;
    pk.options.difficulty = PKG_HARD;
    pk.options.seed_text = "flow";
    pk.save();
    ParkourMode again;
    CHECK(again.load(file) && again.options.grapple_free && again.options.difficulty == PKG_HARD && again.options.seed_text == "flow", "menu choices come back");
    bool same = true;
    for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d)
        for (int b = 0; b < kParkourBoardCount; ++b)
            same = same && std::fabs(again.best_distance[d][b] - pk.best_distance[d][b]) < 0.01f && std::fabs(again.best_time[d][b] - pk.best_time[d][b]) < 0.01f;
    CHECK(same, "bests come back");
    CHECK(std::fabs(again.course_time(o, "5") - times[1]) < 0.001f && again.course_times.size() == pk.course_times.size(), "course times come back");

    // The list stays bounded, and the oldest go
    for (int i = 0; i < 150; ++i) pk.course_times.push_back({ParkourMode::config(o, std::to_string(1000 + i)), 0, 40.0f});
    pk.course_times.erase(pk.course_times.begin(), pk.course_times.end() - kParkourMaxCourseTimes);
    pk.save();
    ParkourMode full;
    full.load(file);
    CHECK(full.course_times.size() == kParkourMaxCourseTimes && full.course_time(o, "1149") == 40.0f, "a full list saves and loads");

    // A file from the draft generator: the choices stay, the bests start afresh
    std::ofstream(file, std::ios::trunc) << "difficulty=2\ncourse=1\ngrapple=3\nbest_distance_2_0=900\nbest_time_2_0=12\n";
    ParkourMode draft;
    draft.load(file);
    CHECK(draft.options.difficulty == PKG_MEDIUM && draft.options.course && draft.options.grapple == ParkourGrapple::Custom &&
          draft.best_distance[2][0] == 0.0f && draft.best_time[2][0] == 0.0f, "bests on draft courses are dropped once, choices are kept");
    draft.best_distance[2][0] = 100.0f;
    draft.save();
    ParkourMode later;
    later.load(file);
    CHECK(later.best_distance[2][0] == 100.0f, "and only once");

    // A file from before Medium and Hard were rebuilt: Very easy and Easy keep every best
    {
        std::ofstream out(file, std::ios::trunc);
        out << "difficulty=3\nboards=3\n";
        for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) {
            for (int b = 0; b < kParkourBoardCount; ++b) out << "best_distance_" << d << "_" << b << "=" << 100 * (d + 1) + b << "\nbest_time_" << d << "_" << b << "=" << 50 + b << "\n";
            out << "course_time=77 " << d << " 0 600.0 8.00 2 " << 40 + d << "\n";
        }
    }
    ParkourMode rebuilt;
    rebuilt.load(file);
    bool kept = rebuilt.options.difficulty == PKG_MEDIUM && rebuilt.course_times.size() == 2, reset = true;
    for (int b = 0; b < kParkourBoardCount; ++b) {
        for (int d = PKG_VERY_EASY; d <= PKG_EASY; ++d)
            kept = kept && rebuilt.best_distance[d][b] == static_cast<float>(100 * (d + 1) + b) && rebuilt.best_time[d][b] == static_cast<float>(50 + b);
        for (int d = PKG_MEDIUM; d <= PKG_HARD; ++d) reset = reset && rebuilt.best_distance[d][b] == 0.0f && rebuilt.best_time[d][b] == 0.0f;
    }
    for (const auto& t : rebuilt.course_times) kept = kept && t.course.difficulty <= PKG_EASY;
    CHECK(kept, "unchanged courses keep their bests");
    CHECK(reset, "Medium and Hard start afresh");
    CHECK(ParkourMode{}.options.difficulty == PKG_MEDIUM, "Medium is the starting difficulty");
    rebuilt.options.difficulty = PKG_EASY;
    rebuilt.best_time[PKG_HARD][kParkourBoardFree] = 61.0f;
    rebuilt.save();
    ParkourMode next;
    next.load(file);
    CHECK(next.best_time[PKG_HARD][kParkourBoardFree] == 61.0f && next.best_distance[PKG_EASY][0] == 200.0f && next.course_times.size() == 2, "and nothing is lost after that");
    CHECK(next.options.difficulty == PKG_EASY, "an old choice moves to Medium once; what is picked after that stays");
    pk.options = with_grapple();
    pk.save_path.clear();
    std::filesystem::remove(file);
}

void test_grapple_numbers() {
    ParkourOptions o = with_grapple();
    gr_params_t gp{};
    gr_params_defaults(GR_PRESET_TITANFALL2, &gp);
    const PkgConfig half = ParkourMode::config(o, "1");
    CHECK_F(std::fabs(half.grapple.recharge_sec - gp.power_cost / gp.power_regen * 0.5f) < 1e-4f && half.grapple.recharge_delay == gp.power_regen_delay_sec &&
            half.grapple.uses == 2 && pkg_layout_recharge(&half) == half.grapple.recharge_sec,
            "the course is planned for the parkour grapple (%.2f s after %.1f s)", half.grapple.recharge_sec, half.grapple.recharge_delay);
    o.grapple = ParkourGrapple::Unlimited;
    const PkgConfig unlimited = ParkourMode::config(o, "1");
    static PkgCourse a, b;
    const bool built = pkg_init(&a, &half) && pkg_init(&b, &unlimited);
    bool same = built && pkg_piece_count(&a) == pkg_piece_count(&b);
    for (int i = 0; same && i < pkg_piece_count(&a); ++i) same = std::memcmp(pkg_piece_at(&a, i), pkg_piece_at(&b, i), sizeof(PkgPiece)) == 0;
    CHECK(unlimited.grapple.recharge_sec == 0.0f && same, "unlimited uses play the default course");
    ParkourOptions fresh;
    CHECK(!fresh.grapple_free, "Grapple is the starting choice");
}

void test_seed_replay(SandboxApp& a) {
    auto snapshot = [&] {
        std::vector<float> v;
        for (const auto& p : a.parkour.pieces) {
            v.insert(v.end(), p.piece.center, p.piece.center + 3);
            v.insert(v.end(), p.piece.half, p.piece.half + 3);
        }
        return v;
    };
    begin(a, with_grapple(), "123456");
    const auto first = snapshot();
    a.parkour_restart(true);
    CHECK(snapshot() != first, "another seed gives another course");
    a.parkour.options.fixed_seed = true;
    a.parkour.options.seed_text  = "123456";
    a.parkour.phase = ParkourPhase::Menu;
    a.parkour_play();
    CHECK(snapshot() == first && a.parkour.seed_text == "123456", "a typed seed replays the course exactly");
    CHECK(parkour_seed_from_text("42") == 42u && parkour_seed_from_text("flow") != parkour_seed_from_text("Flow"), "numbers and words are seeds");
    a.leave_parkour();
    a.parkour.options = with_grapple();
}

void test_pause(SandboxApp& a) {
    begin(a, with_grapple(), "7");
    run(a, drive(0.3f), 0.2f);
    a.step_frame(drive(0, 0, true), kDt);
    const float t = a.parkour.time_sec;
    const Vec3 at = a.player_char.feet_pos;
    a.ui_open = true;
    run(a, drive(1), 2.0f);
    CHECK(a.parkour.time_sec == t && length(a.player_char.feet_pos - at) < 1e-4f, "the menu freezes run and clock, mid-air too");
    a.ui_open = false;
    run(a, drive(0), 0.1f);
    CHECK(a.parkour.time_sec > t && a.parkour.phase == ParkourPhase::Running, "closing it carries on");
    a.leave_parkour();
}

void test_settings(SandboxApp& a) {
    a.set_qm_preset(QM_PRESET_QUAKE_VQ3);
    a.qm_params.gravity *= 1.25f;
    a.grapple_enabled = false;
    a.pilot_gr_params.cooldown_scale = 1.7f;
    const qm_params_t mine = a.qm_params;
    const Vec3 home = a.player_char.feet_pos;
    begin(a, with_grapple(), "9");
    qm_params_t tf{};
    pkg_movement_params(&tf);
    CHECK(a.pilot_preset_active() && std::memcmp(&a.qm_params, &tf, sizeof(tf)) == 0, "parkour plays the Titanfall 2 preset");
    CHECK(a.grapple_active() && a.pilot_gr_params.cooldown_scale == 0.5f, "grapple on at half recharge whatever the sandbox has");
    const SandboxSettings saved = a.capture_settings();
    CHECK(saved.qm_preset == QM_PRESET_QUAKE_VQ3 && !saved.grapple_enabled && saved.pilot_grapple_recharge == 1.7f, "a save during the mode holds the player's own values");
    a.set_qm_preset(QM_PRESET_APEX_LEGENDS);
    a.qm_params.gravity = 1.0f;
    run(a, drive(0), 0.05f);
    CHECK(std::memcmp(&a.qm_params, &tf, sizeof(tf)) == 0, "the preset cannot be bent mid-run");
    CHECK(a.qm_params.wall_coyote_sec == 0.0f && !a.qm_params.slide_no_cooldown && !a.slide_boost_classic && a.physics.player_body().height == 1.8f,
          "no wall jump grace, classic slide boost and the 1.80 m body, whatever the sandbox has");

    a.parkour.options.grapple = ParkourGrapple::Original;
    run(a, drive(0), 0.05f);
    CHECK(a.pilot_gr_params.cooldown_scale == 0.5f, "a new cooldown waits for the next run");
    a.parkour_restart(false);
    CHECK(a.pilot_gr_params.cooldown_scale == 1.0f, "and applies there");
    a.parkour.options.grapple_free = true;
    a.parkour_restart(false);
    CHECK(!a.grapple_active(), "grapple-free turns the grapple off");
    a.parkour.options = with_grapple();
    a.leave_parkour();
    CHECK(a.qm_preset == QM_PRESET_QUAKE_VQ3 && std::memcmp(&a.qm_params, &mine, sizeof(mine)) == 0 && !a.grapple_enabled &&
          a.pilot_gr_params.cooldown_scale == 1.7f, "leaving gives the player's movement back");
    CHECK(length(a.player_char.feet_pos - home) < 0.2f, "and their place in the gym");

    // The browser reads its storage after the mode may have started
    SandboxSettings late = a.capture_settings();
    late.qm_preset = QM_PRESET_APEX_LEGENDS;
    late.pilot_grapple_recharge = 1.3f;
    a.enter_parkour();
    a.apply_settings(late, false);
    CHECK(a.pilot_preset_active(), "a late settings load does not end Titanfall 2");
    a.leave_parkour();
    CHECK(a.qm_preset == QM_PRESET_APEX_LEGENDS && a.pilot_gr_params.cooldown_scale == 1.3f, "and is what the player gets back");
    a.enter_parkour();
    a.teleport(TeleportId::HubSpawn);
    CHECK(!a.parkour.active && a.qm_preset == QM_PRESET_APEX_LEGENDS, "going elsewhere leaves the mode cleanly");
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    a.grapple_enabled = true;
    a.pilot_gr_params.cooldown_scale = 1.0f;
}

// The sandbox grapple starts without a cooldown and old saves move there once; parkour's own choice is another setting
void test_sandbox_cooldown_is_separate(SandboxApp& a) {
    const std::string old_ini = a.settings_path, old_dir = a.data_dir;
    const std::string ini = "parkour_cooldown_test_settings.ini", dir = "parkour_cooldown_test_";
    const std::string file = dir + "parkour.txt", marker = dir + "default_grapple_cooldown.txt";
    std::remove(marker.c_str());

    a.pilot_gr_params = SandboxApp::pilot_grapple_defaults();
    CHECK(a.pilot_gr_params.cooldown_scale == 0.0f, "the sandbox default has no cooldown");
    begin(a, with_grapple(), "9");
    CHECK(a.pilot_gr_params.cooldown_scale == 0.5f && a.active_gr_params().cooldown_scale == 0.5f, "parkour still plays at half the cooldown");
    a.parkour.options.grapple = ParkourGrapple::Original;
    a.parkour_restart(false);
    CHECK(a.pilot_gr_params.cooldown_scale == 1.0f, "and with the player's own parkour choice");
    a.leave_parkour();
    CHECK(a.pilot_gr_params.cooldown_scale == 0.0f, "leaving goes back to no cooldown");

    a.settings_path = ini;
    a.data_dir      = dir;
    SandboxSettings s{};
    s.pilot_grapple_recharge = s.grapple_cooldown_scale = 1.0f;
    save_sandbox_settings_file(ini, s);
    for (const ParkourGrapple choice : {ParkourGrapple::Original, ParkourGrapple::Custom}) {
        std::remove(file.c_str());
        ParkourMode mine;
        mine.load(file); // no file yet: only sets where it saves
        mine.options.grapple          = choice;
        mine.options.grapple_recharge = 1.0f;
        mine.save();
        std::remove(marker.c_str());
        save_sandbox_settings_file(ini, s);
        a.migrate_grapple_cooldown();
        a.load_settings(false);
        ParkourMode after;
        after.load(file);
        CHECK(a.pilot_gr_params.cooldown_scale == 0.0f && a.gr_params.cooldown_scale == 0.0f, "the one-time move takes the sandbox to no cooldown");
        CHECK(after.options.grapple == choice && after.options.grapple_recharge == 1.0f && after.options.recharge() == 1.0f,
              "and leaves a parkour cooldown of 1 alone");
        a.enter_parkour();
        a.parkour.options = after.options;
        a.parkour_restart(false);
        CHECK(a.pilot_gr_params.cooldown_scale == 1.0f, "which the next run plays with");
        a.leave_parkour();
        CHECK(a.pilot_gr_params.cooldown_scale == 0.0f, "and leaving is back at none");
    }
    for (const std::string& f : {ini, file, marker}) std::remove(f.c_str());
    a.settings_path = old_ini;
    a.data_dir      = old_dir;
    a.parkour.options = with_grapple();
}

// The same boxes the course is made of, set up by hand so any generator passes
void test_collision(SandboxApp& a) {
    a.set_qm_preset(QM_PRESET_TITANFALL2);
    const Vec3 r{1, 0, 0}, f{0, 1, 0}, u{0, 0, 1};
    const Vec3 o{0.0f, 0.0f, 300.0f};
    std::vector<uint32_t> ids;
    auto box = [&](Vec3 c, Vec3 half) { ids.push_back(a.physics.add_box(o + c, half, r, f, u)); };
    auto put = [&](Vec3 at, Vec3 vel) {
        a.place_player(o + at, 0.0f, 0.0f);
        a.qm_state.vel[0] = vel.x; a.qm_state.vel[1] = vel.y; a.qm_state.vel[2] = vel.z;
    };

    box({0.95f, 20, 0}, {0.3f, 20, 4});
    a.physics.commit_boxes();
    put({0, 2, 0}, {1.5f, 8, 2});
    float on_wall = 0.0f;
    for (int i = 0; i < 120; ++i) {
        a.step_frame(drive(1, 0.3f), kDt);
        if (a.qm_state.wall_running) on_wall += kDt;
    }
    CHECK_F(on_wall > 0.5f, "wall runs on a course wall (%.2f s)", on_wall);

    box({30, 0, -0.5f}, {3, 40, 0.5f});
    a.physics.commit_boxes();
    put({30, -30, 0.05f}, {0, 0, 0});
    run(a, drive(1), 1.0f);
    const float ran = a.qm_state.horiz_speed;
    run(a, drive(1, 0, false, true), 0.15f);
    CHECK_F(a.player_char.on_ground && a.qm_state.horiz_speed > ran + 0.5f, "slides on a course floor (%.1f to %.1f m/s)", ran, a.qm_state.horiz_speed);

    box({60, 0, -0.5f}, {3, 6, 0.5f});
    box({60, 10, 0.95f}, {3, 4, 1.05f});
    a.physics.commit_boxes();
    put({60, 2, 0.05f}, {0, 0, 0});
    run(a, drive(1), 0.25f);
    bool climbed = false;
    for (int i = 0; i < 240 && !climbed; ++i) {
        a.step_frame(drive(1, 0, i < 12), kDt);
        climbed = a.player_char.on_ground && a.player_char.feet_pos.z > o.z + 1.9f;
    }
    CHECK(climbed, "mantles onto a course ledge");

    // Grapple a piece
    box({90, 0, -0.5f}, {3, 3, 0.5f});
    box({90, 18, 6}, {3, 1, 2});
    a.physics.commit_boxes();
    put({90, 0, 0.05f}, {0, 0, 0});
    a.cam_pitch_rad = std::atan2(4.4f, 17.0f);
    run(a, drive(0), 0.1f);
    InputFrame g = drive(0);
    g.grapple_pressed = g.grapple_held = true;
    a.step_frame(g, kDt);
    g.grapple_pressed = false;
    bool hooked = false;
    for (int i = 0; i < 90; ++i) { a.step_frame(g, kDt); hooked = hooked || a.gr_state.phase == GR_PULLING; }
    CHECK(hooked, "the grapple catches a course piece");
    for (const uint32_t id : ids) a.physics.remove_box(id);
}

void test_touch(SandboxApp& a) {
    a.touch_controls_enabled = true;
    a.touch.set_viewport(1280.0f, 600.0f);
    begin(a, with_grapple(), "21");
    const auto button = [&](tc_action_t action, float shape) -> const tc_button_cfg_t* {
        const auto& l = a.touch.ctx().eff;
        for (int i = 0; i < l.num_buttons; ++i)
            if (l.buttons[i].enabled && l.buttons[i].action == action && (l.buttons[i].shape == TC_SHAPE_RRECT) == (shape > 0.5f)) return &l.buttons[i];
        return nullptr;
    };
    const auto tap = [&](const tc_button_cfg_t* b) {
        if (!b) return;
        a.touch.on_finger_down(1, b->pos[0], b->pos[1]);
        a.step_frame(drive(0), kDt);
        a.touch.on_finger_up(1);
        a.step_frame(drive(0), kDt);
    };
    CHECK(button(TC_ACTION_JUMP, 0) && button(TC_ACTION_CROUCH, 0) && button(TC_ACTION_FIRE, 0) && !button(TC_ACTION_ALT_FIRE, 0) &&
          !button(TC_ACTION_USE, 1), "a run shows jump, slide and grapple, no weapons");
    const tc_button_cfg_t* g = button(TC_ACTION_FIRE, 0);
    const uint32_t target = a.physics.add_box(a.eye_position() + a.view_basis().forward * 14.0f, {3, 1, 3}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1});
    a.physics.commit_boxes();
    bool fired = false;
    if (g) {
        a.touch.on_finger_down(1, g->pos[0], g->pos[1]);
        for (int i = 0; i < 30; ++i) { a.step_frame(drive(0), kDt); fired = fired || a.gr_state.phase != GR_IDLE; }
        a.touch.on_finger_up(1);
    }
    CHECK(fired, "the touch grapple button fires it");
    a.physics.remove_box(target);
    lose(a);
    run(a, drive(0), 1.0f);
    CHECK(a.parkour.phase == ParkourPhase::Lost && !button(TC_ACTION_JUMP, 0) && button(TC_ACTION_JUMP, 1), "the result shows its two buttons");
    tap(button(TC_ACTION_JUMP, 1));
    CHECK(a.parkour.in_run() && a.parkour.seed_text == "21", "Again plays the same course");
    lose(a);
    run(a, drive(0), 1.0f);
    tap(button(TC_ACTION_USE, 1));
    CHECK(a.parkour.phase == ParkourPhase::Ready && a.parkour.seed_text != "21", "New course plays another, and the clock waits");
    a.parkour.options.grapple_free = true;
    a.parkour_restart(false);
    run(a, drive(0), 0.1f);
    CHECK(!button(TC_ACTION_FIRE, 0), "no grapple button on a grapple-free course");
    a.parkour.options = with_grapple();
    a.leave_parkour();
    a.step_frame(drive(0), kDt);
    CHECK(button(TC_ACTION_ALT_FIRE, 0) && !button(TC_ACTION_JUMP, 1), "leaving brings the normal buttons back");
    // Nothing overlaps or leaves the screen, on small and large phones, upright too
    bool clear = true;
    for (const auto& [w, h] : {std::pair{667.0f, 375.0f}, {844.0f, 390.0f}, {932.0f, 430.0f}, {390.0f, 844.0f}, {360.0f, 740.0f}, {1180.0f, 820.0f}}) {
        for (const bool result : {false, true}) {
            TouchInputAdapter t;
            t.set_viewport(w, h);
            t.set_grapple_available(true);
            t.set_parkour_mode(true, result);
            const tc_layout_t& l = t.ctx().eff;
            const float ss = std::min(w, h);
            struct Box { float x0, y0, x1, y1; };
            std::vector<Box> boxes;
            for (int i = 0; i < l.num_buttons; ++i) {
                const tc_button_cfg_t& b = l.buttons[i];
                if (!b.enabled) continue;
                const float bw = (b.shape == TC_SHAPE_CIRCLE ? b.radius : b.half_w) * ss, bh = b.radius * ss;
                const Box box{b.pos[0] * w - bw, b.pos[1] * h - bh, b.pos[0] * w + bw, b.pos[1] * h + bh};
                bool ok = box.x0 >= 0.0f && box.y0 >= -1.0f && box.x1 <= w && box.y1 <= h;
                for (const Box& o : boxes) ok = ok && (box.x0 >= o.x1 || o.x0 >= box.x1 || box.y0 >= o.y1 || o.y0 >= box.y1);
                if (!ok) std::printf("  %s covered or off screen at %.0fx%.0f\n", b.label, w, h);
                clear = clear && ok;
                boxes.push_back(box);
            }
        }
    }
    CHECK(clear, "touch buttons stay on screen and apart");
    a.touch_controls_enabled = false;
    a.step_frame(drive(0), kDt);
}

// A virtual SDL controller through the real input path, with the real menu drawn by ImGui
void test_controller(SandboxApp& a) {
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type     = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes    = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name     = "Parkour test pad";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    a.input.gamepads_disabled = false;
    SDL_Event added{};
    added.type         = SDL_EVENT_GAMEPAD_ADDED;
    added.gdevice.which = id;
    a.input.process_event(added, false, false);
    SDL_Joystick* pad = SDL_OpenJoystick(id);
    CHECK(id != 0 && pad && a.input.has_gamepad(), "a virtual controller connects");
    if (!pad) return;

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1280.0f, 720.0f};
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad | ImGuiBackendFlags_RendererHasTextures;

    const auto frame = [&] {
        SDL_UpdateGamepads();
        a.step_frame(kDt, true);
        const bool nav = a.ui_open && a.controller_ui_focus; // as in main.cpp
        const auto key = [&](ImGuiKey k, SDL_GamepadButton b) { io.AddKeyEvent(k, nav && a.input.is_button_held(b)); };
        key(ImGuiKey_GamepadFaceDown, SDL_GAMEPAD_BUTTON_SOUTH);
        key(ImGuiKey_GamepadDpadDown, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        key(ImGuiKey_GamepadDpadLeft, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        key(ImGuiKey_GamepadDpadRight, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
        io.DeltaTime = kDt;
        ImGui::NewFrame();
        if (a.ui_open) draw_parkour_menu(a, 1280, 720);
        ImGui::Render();
        for (ImTextureData* t : ImGui::GetPlatformIO().Textures) t->SetStatus(ImTextureStatus_OK);
    };
    const auto frames = [&](int n) { for (int i = 0; i < n; ++i) frame(); };
    const auto press = [&](SDL_GamepadButton b) {
        SDL_SetJoystickVirtualButton(pad, b, true);
        frames(6);
        SDL_SetJoystickVirtualButton(pad, b, false);
        frames(12);
    };

    a.parkour.options = with_grapple();
    a.parkour.options.difficulty = PKG_EASY;
    a.enter_parkour();
    frames(10);
    CHECK(a.controller_ui_focus, "the controller drives the menu at once");
    press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);  // Style
    press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);  // Course type
    press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);  // Difficulty (Very easy)
    press(SDL_GAMEPAD_BUTTON_DPAD_RIGHT); // Easy, the current one
    const int before = a.parkour.options.difficulty;
    press(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    press(SDL_GAMEPAD_BUTTON_SOUTH);
    CHECK_F(a.ui_open && a.parkour.options.difficulty != before, "the D-pad and A change a choice (difficulty %d to %d)", before, a.parkour.options.difficulty);
    a.leave_parkour();
    a.ui_open = false;
    frames(5);

    a.enter_parkour();
    frames(10);
    press(SDL_GAMEPAD_BUTTON_SOUTH);
    CHECK(!a.ui_open && a.parkour.phase == ParkourPhase::Ready, "one A press on the menu plays, and is not a jump");
    const std::string seed = a.parkour.seed_text;
    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTY, -32767);
    frames(60);
    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTY, 0);
    CHECK_F(a.parkour.phase == ParkourPhase::Running && a.qm_state.horiz_speed > 3.0f, "the stick runs (%.1f m/s)", a.qm_state.horiz_speed);
    press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    CHECK(a.parkour.phase == ParkourPhase::Ready && a.parkour.seed_text == seed, "D-pad Down restarts the same course");

    lose(a);
    frames(120);
    CHECK(a.parkour.phase == ParkourPhase::Lost, "the fall ends the run");
    press(SDL_GAMEPAD_BUTTON_SOUTH);
    CHECK(a.parkour.phase == ParkourPhase::Ready && a.parkour.seed_text == seed, "A on the result plays the same course");
    lose(a);
    frames(120);
    press(SDL_GAMEPAD_BUTTON_NORTH);
    CHECK(a.parkour.phase == ParkourPhase::Ready && a.parkour.seed_text != seed, "Y on the result plays a new course");

    a.ui_open = true; // Start, which main.cpp handles
    frames(10);
    press(SDL_GAMEPAD_BUTTON_EAST);
    CHECK(!a.ui_open && a.parkour.in_run(), "B on the menu resumes");
    a.leave_parkour();
    a.parkour.options = with_grapple();
    ImGui::DestroyContext();
    a.input.shutdown();
    SDL_CloseJoystick(pad);
    SDL_DetachVirtualJoystick(id);
    a.input.gamepads_disabled = true;
}

void test_beside_rope_swing(SandboxApp& a) {
    a.toggle_rope_mode();
    a.enter_parkour();
    CHECK(a.parkour.active && !a.rope.active, "parkour takes over from Rope Swing");
    a.toggle_rope_mode();
    CHECK(!a.parkour.active && a.rope.active && a.parkour.pieces.empty(), "and Rope Swing from parkour");
    a.toggle_rope_mode();
    CHECK(!a.rope.active, "both leave cleanly");
}

// Every planned grapple has its target in the world, and the real grapple catches it from the planned take-off
void test_grapple_targets(SandboxApp& a) {
    int wanted = 0, found = 0, caught = 0, strays = 0;
    for (int seed = 1; seed <= 12; ++seed) {
        ParkourOptions o = with_grapple();
        o.difficulty = seed % PKG_DIFFICULTY_COUNT;
        begin(a, o, std::to_string(seed));
        a.step_frame(drive(1), kDt);
        const auto pieces = a.parkour.pieces;
        for (size_t i = 1; i < pieces.size(); ++i) {
            const PkgPiece& p = pieces[i].piece;
            if (p.move != PKG_MOVE_GRAPPLE) continue;
            ++wanted;
            const PkgPiece *hook = nullptr, *from = nullptr;
            for (size_t k = 0; k < i; ++k) {
                if (pieces[k].piece.id == p.anchor_id && pieces[k].piece.kind == PKG_ANCHOR) hook = &pieces[k].piece;
                else if (pieces[k].piece.kind != PKG_ANCHOR && !pieces[k].piece.optional) from = &pieces[k].piece;
            }
            if (!hook || !from) continue;
            ++found;
            a.place_player({from->exit[0], from->exit[1], from->exit[2] + 0.3f}, 0.0f, 0.0f);
            const Vec3 to = Vec3{hook->center[0], hook->center[1], hook->center[2]} - a.eye_position();
            a.cam_yaw_rad   = std::atan2(-to.x, to.y);
            a.cam_pitch_rad = std::atan2(to.z, std::hypot(to.x, to.y));
            InputFrame in = drive(1, 0, true);
            in.grapple_held = in.grapple_pressed = true;
            bool hooked = false;
            for (int t = 0; t < 90 && !hooked; ++t) {
                a.step_frame(in, kDt);
                in.grapple_pressed = in.jump_pressed = false;
                hooked = a.gr_state.phase == GR_PULLING;
            }
            caught += hooked;
        }
        a.leave_parkour();
        o.grapple_free = true;
        begin(a, o, std::to_string(seed));
        for (const auto& item : a.parkour.pieces) strays += item.piece.kind == PKG_ANCHOR || item.piece.move == PKG_MOVE_GRAPPLE;
        a.leave_parkour();
    }
    a.parkour.options = with_grapple();
    CHECK(strays == 0, "grapple-free courses have none");
    CHECK_F(wanted > 0 && found == wanted, "every grapple move has its target (%d of %d)", found, wanted);
    CHECK_F(caught == wanted, "the grapple catches the targets from the take-off (%d of %d)", caught, wanted);
}

void test_long_run(SandboxApp& a) {
    begin(a, with_grapple(), "77");
    a.step_frame(drive(1), kDt);
    bool ahead = true, solid = true;
    size_t most = 0;
    int hops = 0;
    Vec3 prev = a.player_char.feet_pos;
    bool rebased = false;
    float far_at = 0.0f;
    travel(a, [&](const PkgPiece& p) {
        if (&p != &a.parkour.pieces.front().piece) return false;
        ++hops;
        most = std::max(most, a.parkour.pieces.size());
        ahead = ahead && a.parkour.pieces.back().piece.distance > a.parkour.distance + 0.5f * PKG_AHEAD_M;
        const Vec3 now = a.player_char.feet_pos;
        if (length(prev) > PKG_REBASE_M * 0.9f && length(now) < 400.0f) rebased = true;
        prev = now;
        far_at = std::max(far_at, length(now));
        if (hops > 2) solid = solid && now.z > a.parkour.void_height(now);
        return a.parkour.distance > 9000.0f;
    });
    CHECK_F(a.parkour.distance > 9000.0f && a.parkour.phase == ParkourPhase::Running, "a 9 km run streams through (%.0f m)", a.parkour.distance);
    CHECK_F(ahead && solid && most <= PKG_MAX_PIECES, "the course is always built ahead (%zu pieces at most)", most);
    CHECK_F(rebased && far_at < PKG_REBASE_M + 400.0f, "the world moves back to the origin (furthest %.0f m)", far_at);
    // Still solid after thousands of adds and removes
    const PkgPiece* p = nullptr;
    for (const auto& item : a.parkour.pieces)
        if (item.piece.kind == PKG_PLATFORM && item.piece.distance > a.parkour.distance) { p = &item.piece; break; }
    if (p) {
        const Vec3 at = top_of(*p);
        a.place_player({at.x, at.y, at.z + 1.0f}, p->yaw, 0.0f);
        run(a, drive(0), 0.8f);
        CHECK(a.player_char.on_ground && std::fabs(a.player_char.feet_pos.z - at.z) < 0.2f, "and lands on it");
    } else {
        CHECK(false, "a platform lies ahead");
    }
    a.leave_parkour();
    CHECK(a.parkour.pieces.empty(), "leaving removes the course");
    a.teleport(TeleportId::HubSpawn);
    run(a, drive(0), 0.5f);
    CHECK(a.player_char.on_ground, "the gym is solid again");
}

// The gear town and its obstacle course are bodies of their own, inside the 4 km a run can use: all must go and come back
void test_beside_gear(SandboxApp& a) {
    const auto floor_at = [&](Vec3 p) { return a.physics.raycast_world(p + Vec3{0.0f, 0.0f, 0.5f}, {0.0f, 0.0f, -1.0f}, 2.0f).hit; };
    const Vec3 hub = GymMap::get_teleport(TeleportId::HubSpawn).position;
    const auto solid = [&] { return floor_at(hub) + 10 * floor_at(kGearSpawn) + 100 * floor_at(kGearCourse); };
    a.teleport(TeleportId::HubSpawn);
    CHECK(solid() == 111, "gym, gear town and gear course are solid");
    a.open_gear(true);
    run(a, InputFrame{}, 0.3f);
    a.enter_parkour();
    CHECK(a.parkour.active && !a.gear.active && !floor_at(kGearSpawn) && !floor_at(kGearCourse), "parkour takes the gear town and course out of the world");
    a.ui_open = false; // The parkour menu, which pauses the gear too
    a.open_gear(true);
    run(a, InputFrame{}, 0.3f);
    CHECK(!a.parkour.active && a.gear.active && solid() == 111 && a.parkour.pieces.empty(), "back on the gear course everything is solid again");
    CHECK(length(a.gear.feet - kGearCourse) < 0.5f && a.gear.on_floor, "standing on its start");
    a.enter_parkour();
    a.leave_parkour();
    CHECK(solid() == 111, "and after leaving parkour too");
    a.gear.course = false;
    a.teleport(TeleportId::HubSpawn);
}

// The style is part of the course and of its bests; files from before there were styles stay Mixed
void test_styles(SandboxApp& a, const std::string& file) {
    ParkourOptions walls = with_grapple();
    walls.style = PKG_STYLE_WALLS;
    begin(a, walls, "5");
    size_t count = 0;
    for (const auto& item : a.parkour.pieces) count += item.piece.kind == PKG_WALL;
    CHECK_F(count * 2 > a.parkour.pieces.size() - 6, "walls courses are made of walls (%zu of %zu)", count, a.parkour.pieces.size());
    a.leave_parkour();

    ParkourMode pk;
    std::ofstream(file, std::ios::trunc) << "medium_start=1\ndifficulty=1\nboards=4\nbest_distance_1_0=321\ncourse_time=5 1 1 600.0 8.33 0 44.5\n";
    pk.load(file);
    ParkourOptions mixed = with_grapple();
    mixed.difficulty = walls.difficulty = PKG_EASY;
    mixed.course = walls.course = true;
    CHECK(pk.options.style == PKG_STYLE_MIXED && pk.best_distance[PKG_EASY][mixed.board()] == 321.0f && pk.course_time(mixed, "5") == 44.5f,
          "bests from before the styles belong to Mixed");
    CHECK(pk.best_distance[PKG_EASY][walls.board()] == 0.0f && pk.course_time(walls, "5") == 0.0f, "and to no other style");
    CHECK(!mixed.same_run_settings(walls), "another style is another run");
    pk.options.style = PKG_STYLE_WALLS;
    pk.best_distance[PKG_EASY][walls.board()] = 123.0f;
    pk.course_times.push_back({ParkourMode::config(walls, "5"), walls.board(), 50.5f});
    pk.save();
    ParkourMode again;
    again.load(file);
    CHECK(again.options.style == PKG_STYLE_WALLS && again.best_distance[PKG_EASY][walls.board()] == 123.0f && again.course_time(walls, "5") == 50.5f &&
          again.best_distance[PKG_EASY][mixed.board()] == 321.0f && again.course_time(mixed, "5") == 44.5f, "both styles are saved side by side");
    // A grapple-free Hard Walls seed builds another course since boards=5: only that board starts afresh
    std::ofstream(file, std::ios::trunc) << "medium_start=1\nboards=4\nbest_distance_3_5=300\nbest_time_3_5=60\nbest_distance_3_3=301\nbest_distance_2_5=302\n"
                                            "best_distance_3_2=303\nbest_distance_3_8=304\ncourse_time=5 3 0 600.0 0.00 5 44.5\ncourse_time=5 3 1 600.0 8.33 3 45.5\n";
    ParkourMode old;
    old.load(file);
    CHECK(old.best_distance[PKG_HARD][5] == 0.0f && old.best_time[PKG_HARD][5] == 0.0f, "bests on the old Hard Walls courses are gone");
    CHECK(old.best_distance[PKG_HARD][3] == 301.0f && old.best_distance[PKG_MEDIUM][5] == 302.0f && old.best_distance[PKG_HARD][2] == 303.0f &&
          old.best_distance[PKG_HARD][8] == 304.0f && old.course_times.size() == 1 && old.course_times[0].board == 3, "all others stay");
    old.best_distance[PKG_HARD][5] = 111.0f;
    old.save();
    ParkourMode newer;
    newer.load(file);
    CHECK(newer.best_distance[PKG_HARD][5] == 111.0f && newer.best_distance[PKG_HARD][3] == 301.0f, "and new ones are kept");
    std::remove(file.c_str());
}

// The Apex Playground zone buttons, pressed in the middle of a run: Apex movement there, exactly as from the gym, and
// everything else as the player had it
void test_apex_zone(SandboxApp& a) {
    const qm_preset_id_t preset0 = a.qm_preset;
    const bool enabled0 = a.grapple_enabled, extra0 = a.grapple_extra, practice0 = a.apex_practice_mode, aim0 = a.fa_force_original_aim;
    const gr_params_t grapple0 = a.pilot_gr_params;
    const TeleportPoint& zone = a.gym.apex_playground.zone4a_grapple_jump_spawn;
    const auto mine = [&](qm_preset_id_t preset) {
        a.leave_parkour();
        a.set_qm_preset(preset);
        a.qm_speed_scale        = 1.25f;
        a.grapple_enabled       = false;
        a.grapple_extra         = true;
        a.apex_practice_mode    = true;
        a.fa_force_original_aim = false;
        a.pilot_gr_params       = SandboxApp::pilot_grapple_defaults();
        a.pilot_gr_params.cooldown_scale = 0.75f;
    };
    const auto kept = [&] {
        return a.qm_speed_scale == 1.25f && !a.grapple_enabled && a.grapple_extra && a.apex_practice_mode && !a.fa_force_original_aim &&
               a.pilot_gr_params.cooldown_scale == 0.75f;
    };
    ParkourOptions o = with_grapple();
    o.grapple = ParkourGrapple::Unlimited;

    mine(QM_PRESET_TITANFALL2);
    a.enter_apex_zone(zone);
    const qm_preset_id_t preset = a.qm_preset;
    const qm_params_t    params = a.qm_params;
    const bool           climbs = a.apex_traversal_cfg.enabled;

    mine(QM_PRESET_TITANFALL2);
    begin(a, o, "4");
    a.enter_apex_zone(zone);
    CHECK(!a.parkour.active && a.parkour.pieces.empty(), "a zone button leaves parkour");
    const Vec3 at = a.player_char.feet_pos;
    CHECK(std::fabs(at.x - zone.position.x) < 0.5f && std::fabs(at.y - zone.position.y) < 0.5f && a.last_teleport == TeleportId::ApexPlayground, "for that zone");
    CHECK(a.apex_preset_active() && a.qm_preset == preset && std::memcmp(&a.qm_params, &params, sizeof(params)) == 0 && climbs && a.apex_traversal_cfg.enabled,
          "with Apex movement, the same as from the gym");
    CHECK(kept(), "and the player's other settings as they were");
    run(a, drive(0), 0.5f);
    CHECK(a.player_char.on_ground, "standing on solid ground");

    mine(preset);
    a.qm_params.max_speed *= 1.1f; // tuned by the player
    const float tuned = a.qm_params.max_speed;
    begin(a, o, "4");
    a.enter_apex_zone(zone);
    CHECK(a.qm_preset == preset && a.qm_params.max_speed == tuned && kept(), "whoever plays Apex already keeps their own tuning");

    // Numbers from the settings lists: a change during a run leaves the run alone and counts afterwards
    a.leave_parkour();
    a.set_qm_preset(preset);
    const TunePage page{TunePart::Movement, preset};
    begin(a, o, "4");
    run(a, drive(0), 0.1f);
    const qm_params_t during = a.qm_params;
    a.set_tune(page, QMT_GRAVITY, 9.0f);
    a.set_tune({TunePart::Movement, a.qm_preset}, QMT_GRAVITY, 9.0f);
    run(a, drive(0), 0.1f);
    CHECK(std::memcmp(&a.qm_params, &during, sizeof(during)) == 0, "a number changed in the menu does not bend a run");
    a.leave_parkour();
    CHECK(a.qm_params.gravity == 9.0f, "and counts after it");
    a.tuning.reset_all();
    a.set_qm_preset(preset);

    mine(QM_PRESET_TITANFALL2);
    begin(a, o, "4");
    a.leave_parkour();
    CHECK(a.qm_preset == QM_PRESET_TITANFALL2 && kept(), "leaving the ordinary way does not touch the movement either");

    a.set_qm_preset(preset0);
    a.qm_speed_scale        = 1.0f;
    a.grapple_enabled       = enabled0;
    a.grapple_extra         = extra0;
    a.apex_practice_mode    = practice0;
    a.fa_force_original_aim = aim0;
    a.pilot_gr_params       = grapple0;
    a.teleport(TeleportId::HubSpawn);
}

// Parkour steps the player itself: its moves must be heard, and nothing may drone on behind the menu
void test_sounds(SandboxApp& a) {
    const MovementAudio& s = a.movement.audio;
    begin(a, with_grapple(), "3");
    const int jumps = s.play_count(MoveSound::Jump), lands = s.play_count(MoveSound::Land);
    a.step_frame(drive(0, 0, true), kDt);
    run(a, drive(0), 1.2f);
    CHECK(s.play_count(MoveSound::Jump) == jumps + 1 && s.play_count(MoveSound::Land) > lands, "a jump and its landing are heard");
    run(a, drive(1), 0.25f);
    run(a, drive(1, 0, false, true), 0.1f);
    CHECK(a.qm_state.sliding && s.loop_level(MoveLoop::Slide) > 0.0f, "a slide is heard");
    a.ui_open = true;
    a.step_frame(drive(0), kDt);
    CHECK(s.loop_level(MoveLoop::Slide) == 0.0f, "and stops with the menu");
    a.leave_parkour();
    a.ui_open = false;
}

// Climbs: height counts, the void comes along, a finish at a set height, and kilometres up nothing shakes loose
void test_climb(SandboxApp& a) {
    ParkourMode& pk = a.parkour;
    ParkourOptions o = with_grapple();
    o.style  = PKG_STYLE_CLIMB;
    o.course = true;
    begin(a, o, "5");
    a.step_frame(drive(1), kDt);
    const PkgPiece* gate = travel(a, [](const PkgPiece& p) { return p.kind == PKG_FINISH; });
    CHECK(gate != nullptr && pk.finish_distance() == kParkourClimbHeight, "a climb has a finish");
    if (!gate) return;
    CHECK_F(std::fabs(gate->climbed - kParkourClimbHeight) < 3.0f, "at the set height (%.1f m)", gate->climbed);
    a.place_player(top_of(*gate), gate->yaw, 0.0f);
    run(a, drive(0), 0.1f);
    CHECK_F(pk.phase == ParkourPhase::Finished && pk.course_time(o, "5") > 0.0f && std::fabs(pk.distance - gate->climbed) < 3.0f,
            "landing there finishes it (%.1f m up)", pk.distance);
    a.leave_parkour();

    o.course = false;
    begin(a, o, "8");
    a.step_frame(drive(1), kDt);
    PkgPiece old{};
    travel(a, [&](const PkgPiece& p) {
        if (p.kind == PKG_PLATFORM && p.distance > 20.0f && old.half[0] == 0.0f) old = p;
        return pk.distance > 30.0f;
    });
    CHECK_F(pk.distance > 30.0f && pk.route > 2.5f * pk.distance, "the score is height, not way (%.0f of %.0f m)", pk.distance, pk.route);
    const PkgPiece* here = nullptr;
    for (const auto& item : pk.pieces) {
        if (item.piece.kind != PKG_PLATFORM || item.piece.optional || item.piece.distance > pk.route) continue;
        here = &item.piece;
    }
    const float up = pk.distance;
    if (here) {
        a.place_player({here->exit[0], here->exit[1], here->exit[2] - 3.0f}, 0.0f, 0.0f);
        a.step_frame(drive(0), kDt);
        CHECK(pk.phase == ParkourPhase::Running && pk.distance >= up, "a small slip is no loss yet and costs no height");
    }
    a.place_player(top_of(old), old.yaw, 0.0f);
    a.step_frame(drive(0), kDt);
    CHECK(pk.phase == ParkourPhase::Falling, "falling back to an old piece is a loss");
    CHECK(pk.best_distance[o.difficulty][o.board()] == pk.distance, "the best is the height gained");
    a.leave_parkour();

    begin(a, o, "77");
    a.step_frame(drive(1), kDt);
    size_t most = 0;
    int    shifts = 0;
    float  far_at = 0.0f;
    bool   safe = true;
    Vec3   prev = a.player_char.feet_pos;
    travel(a, [&](const PkgPiece&) {
        const Vec3 now = a.player_char.feet_pos;
        shifts += length(prev) > PKG_REBASE_M * 0.9f && length(now) < 400.0f;
        prev   = now;
        most   = std::max(most, pk.pieces.size());
        far_at = std::max(far_at, length(now));
        safe   = safe && now.z > pk.void_height(now);
        return pk.distance > 9000.0f;
    });
    CHECK_F(pk.distance > 9000.0f && pk.phase == ParkourPhase::Running && safe, "climbs 9 km (%.0f m)", pk.distance);
    CHECK_F(shifts >= 2 && far_at < PKG_REBASE_M + 400.0f && most <= PKG_MAX_PIECES, "the tower moves back down to the origin (%d times, furthest %.0f m, %zu pieces)",
            shifts, far_at, most);
    const PkgPiece* p = nullptr;
    for (const auto& item : pk.pieces)
        if (item.piece.kind == PKG_PLATFORM && item.piece.distance > pk.route) { p = &item.piece; break; }
    CHECK(p != nullptr, "a platform lies ahead");
    if (p) {
        const Vec3 at = top_of(*p);
        a.place_player({at.x, at.y, at.z + 1.0f}, p->yaw, 0.0f);
        run(a, drive(0), 0.8f);
        CHECK(a.player_char.on_ground && std::fabs(a.player_char.feet_pos.z - at.z) < 0.2f, "up there it is still solid");
    }
    a.leave_parkour();
}

} // namespace

int main() {
    SandboxApp app{};
    if (!app.init_headless()) {
        std::fprintf(stderr, "init_headless failed\n");
        return 1;
    }
    app.adv_persist_to_disk = false;
    test_loss_and_restart(app);
    test_finish_and_bests(app, (std::filesystem::temp_directory_path() / "parkour_mode_test.txt").string());
    test_styles(app, (std::filesystem::temp_directory_path() / "parkour_style_test.txt").string());
    test_climb(app);
    test_grapple_numbers();
    test_seed_replay(app);
    test_pause(app);
    test_settings(app);
    test_sandbox_cooldown_is_separate(app);
    test_apex_zone(app);
    test_sounds(app);
    test_collision(app);
    test_touch(app);
    test_controller(app);
    test_beside_rope_swing(app);
    test_grapple_targets(app);
    test_long_run(app);
    test_beside_gear(app);
    app.shutdown();
    std::printf("\n=== Parkour Mode: %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
