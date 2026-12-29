#include "parkour_mode.h"

#include "grapple_physics.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace sb {

const char* parkour_grapple_name(ParkourGrapple g) {
    switch (g) {
    case ParkourGrapple::Half:      return "Half";
    case ParkourGrapple::Original:  return "Original";
    case ParkourGrapple::Unlimited: return "Unlimited";
    case ParkourGrapple::Custom:    return "Custom";
    default:                        return "?";
    }
}

float ParkourOptions::recharge() const {
    switch (grapple) {
    case ParkourGrapple::Original:  return 1.0f;
    case ParkourGrapple::Unlimited: return 0.0f;
    case ParkourGrapple::Custom:    return grapple_recharge;
    default:                        return kParkourGrappleHalf;
    }
}

bool ParkourOptions::same_run_settings(const ParkourOptions& o) const {
    return style == o.style && difficulty == o.difficulty && course == o.course && grapple_free == o.grapple_free &&
           (grapple_free || recharge() == o.recharge()) && fixed_seed == o.fixed_seed &&
           (!fixed_seed || seed_text == o.seed_text);
}

uint64_t parkour_seed_from_text(const std::string& text) {
    const bool digits = !text.empty() && text.size() <= 18 &&
                        std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; });
    if (digits) return std::strtoull(text.c_str(), nullptr, 10);
    uint64_t h = 1469598103934665603ull; // FNV-1a
    for (const char c : text) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return h;
}

std::string parkour_random_seed_text() {
    static uint64_t state = static_cast<uint64_t>(std::chrono::system_clock::now().time_since_epoch().count());
    uint64_t z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%06u", static_cast<unsigned>((z >> 32) % 1000000u));
    return buf;
}

void ParkourMode::set_phase(ParkourPhase p) {
    phase     = p;
    phase_sec = 0.0f;
}

void ParkourMode::add_body(PhysicsWorld& physics, Piece& p) {
    float r[3], f[3], u[3];
    pkg_piece_axes(&p.piece, r, f, u);
    p.body = physics.add_box({p.piece.center[0], p.piece.center[1], p.piece.center[2]},
                             {p.piece.half[0], p.piece.half[1], p.piece.half[2]},
                             {r[0], r[1], r[2]}, {f[0], f[1], f[2]}, {u[0], u[1], u[2]});
}

void ParkourMode::sync_pieces(PhysicsWorld& physics) {
    const int count = pkg_piece_count(&course_);
    const uint32_t first = count > 0 ? pkg_piece_at(&course_, 0)->id : 0xFFFFFFFFu;
    size_t gone = 0;
    while (gone < pieces.size() && pieces[gone].piece.id < first) physics.remove_box(pieces[gone++].body);
    pieces.erase(pieces.begin(), pieces.begin() + static_cast<std::ptrdiff_t>(gone));
    for (int i = 0; i < count; ++i) {
        const PkgPiece* p = pkg_piece_at(&course_, i);
        if (!pieces.empty() && p->id <= pieces.back().piece.id) continue;
        Piece added{*p, 0, clock};
        add_body(physics, added);
        pieces.push_back(added);
    }
    physics.commit_boxes();
    ++pieces_version;
}

void ParkourMode::clear(PhysicsWorld& physics) {
    for (const Piece& p : pieces) physics.remove_box(p.body);
    pieces.clear();
    ++pieces_version;
}

// The parkour_app.cpp grapple is the same preset with the same recharge.
PkgConfig ParkourMode::config(const ParkourOptions& o, const std::string& seed) {
    gr_params_t gp{};
    gr_params_defaults(GR_PRESET_TITANFALL2, &gp);
    PkgConfig cfg{};
    cfg.seed        = parkour_seed_from_text(seed);
    cfg.style       = static_cast<PkgCourseStyle>(o.style);
    cfg.difficulty  = static_cast<PkgDifficulty>(o.difficulty);
    cfg.length      = !o.course ? 0.0f : o.style == PKG_STYLE_CLIMB ? kParkourClimbHeight : kParkourCourseLength;
    cfg.limits      = pkg_titanfall2_limits();
    cfg.course_type = o.grapple_free ? PKG_COURSE_GRAPPLE_FREE : PKG_COURSE_GRAPPLE;
    cfg.grapple     = pkg_titanfall2_grapple();
    cfg.grapple.uses           = gr_max_charges(&gp);
    cfg.grapple.recharge_sec   = gp.power_cost / gp.power_regen * o.recharge();
    cfg.grapple.recharge_delay = gp.power_regen_delay_sec;
    return cfg;
}

static bool same_course(const PkgConfig& a, const PkgConfig& b) {
    return a.seed == b.seed && a.difficulty == b.difficulty && a.length == b.length && a.course_type == b.course_type && a.style == b.style &&
           pkg_layout_recharge(&a) == pkg_layout_recharge(&b);
}

float ParkourMode::course_time(const ParkourOptions& o, const std::string& seed) const {
    const PkgConfig c = config(o, seed);
    for (const CourseTime& t : course_times)
        if (t.board == o.board() && same_course(t.course, c)) return t.sec; // the custom grapple stays apart here too
    return 0.0f;
}

bool ParkourMode::start(PhysicsWorld& physics, bool new_seed, Vec3& out_feet, float& out_yaw) {
    if (new_seed) seed_text = parkour_random_seed_text();
    run = options;

    const PkgConfig cfg = config(run, seed_text);
    clear(physics);
    if (!pkg_init(&course_, &cfg)) return false;
    clock = 0.0;
    sync_pieces(physics);
    for (Piece& p : pieces) p.born = -10.0; // the first view is there at once

    distance = route = time_sec = speed = top_speed = 0.0f;
    new_best    = false;
    best_before = current_best();
    new_course_best    = false;
    course_best_before = course_time(run, seed_text);
    set_phase(ParkourPhase::Ready);

    float feet[3];
    pkg_spawn(&course_, feet, &out_yaw);
    out_feet = {feet[0], feet[1], feet[2]};
    return true;
}

bool ParkourMode::after_tick(PhysicsWorld& physics, float dt, Vec3 feet, float speed_mps, bool moved) {
    const ParkourPhase before = phase;
    phase_sec += dt;
    clock     += dt;
    speed      = speed_mps;
    if (phase == ParkourPhase::Falling) {
        if (phase_sec >= kParkourFallSec) set_phase(ParkourPhase::Lost);
        return phase != before;
    }
    if (!in_run()) return false;
    if (phase == ParkourPhase::Ready) {
        if (!moved) return false;
        set_phase(ParkourPhase::Running);
    }

    const float f[3] = {feet.x, feet.y, feet.z};
    time_sec += dt;
    top_speed = std::max(top_speed, speed_mps);
    route     = std::max(route, pkg_progress(&course_, f));
    distance  = std::max(distance, pkg_score(&course_, route));
    if (pkg_finished(&course_, f)) {
        finish_run(true);
    } else if (feet.z < pkg_void_y(&course_, f)) {
        finish_run(false);
    } else if (pkg_advance(&course_, route)) {
        sync_pieces(physics);
    }
    return phase != before;
}

void ParkourMode::finish_run(bool reached_gate) {
    const int d = run.difficulty, b = run.board();
    if (run.course) {
        float& best = best_time[d][b];
        new_best = reached_gate && (best <= 0.0f || time_sec < best);
        if (new_best) best = time_sec;
        if (reached_gate) {
            new_course_best = course_best_before <= 0.0f || time_sec < course_best_before;
            const PkgConfig c = config(run, seed_text);
            std::erase_if(course_times, [&](const CourseTime& t) { return t.board == b && same_course(t.course, c); });
            course_times.push_back({c, b, new_course_best ? time_sec : course_best_before});
            if (course_times.size() > kParkourMaxCourseTimes) course_times.erase(course_times.begin());
        }
    } else {
        float& best = best_distance[d][b];
        new_best = distance > best;
        if (new_best) best = distance;
    }
    if (new_best || (run.course && reached_gate)) save();
    set_phase(reached_gate ? ParkourPhase::Finished : ParkourPhase::Falling);
}

bool ParkourMode::rebase_if_far(PhysicsWorld& physics, Vec3 feet, Vec3& out_shift) {
    if (!in_run() || length(feet) < PKG_REBASE_M) return false;
    const float f[3] = {feet.x, feet.y, feet.z};
    float shift[3];
    pkg_rebase(&course_, f, shift);
    out_shift = {shift[0], shift[1], shift[2]};
    for (Piece& p : pieces) {
        physics.remove_box(p.body);
        for (int i = 0; i < pkg_piece_count(&course_); ++i) {
            const PkgPiece* moved = pkg_piece_at(&course_, i);
            if (moved->id == p.piece.id) { p.piece = *moved; break; }
        }
        add_body(physics, p);
    }
    physics.commit_boxes();
    ++pieces_version;
    return true;
}

float ParkourMode::void_height(Vec3 feet) const {
    const float f[3] = {feet.x, feet.y, feet.z};
    return pkg_void_y(&course_, f);
}

float ParkourMode::finish_distance() const {
    if (!run.course) return 0.0f;
    if (run.style == PKG_STYLE_CLIMB) return kParkourClimbHeight;
    float d = kParkourCourseLength;
    pkg_finish_distance(&course_, &d);
    return d;
}

float ParkourMode::current_best() const {
    return run.course ? best_time[run.difficulty][run.board()] : best_distance[run.difficulty][run.board()];
}

// A small file of its own: the settings file is shared by builds that drop keys they do not know.
// When the generator changes what a seed builds, raise kBoards and return it for the boards that changed: only their bests
// start afresh, and the menu choices always stay.
static constexpr int kBoards = 5;
static constexpr int boards_since(int tier, int board) {
    if (tier == PKG_HARD && board == PKG_STYLE_WALLS * kParkourBoardsPerStyle + kParkourBoardFree) return 5;
    return tier >= PKG_MEDIUM ? 4 : 3;
}

bool ParkourMode::load(const std::string& path) {
    save_path = path;
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    bool medium_start = false; // files from when Easy was the starting difficulty move to Medium once
    int boards = 0; // times and distances on another generation of courses do not compare
    const auto current = [&](int tier, int board) { return boards >= boards_since(tier, board) && boards <= kBoards; };
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);
        while (!val.empty() && (val.back() == '\r' || val.back() == ' ')) val.pop_back();
        const float num = std::strtof(val.c_str(), nullptr);
        if (!std::isfinite(num)) continue;
        int d = 0, b = 0;
        if (key == "boards")                { boards = static_cast<int>(num); continue; }
        if (key == "medium_start")          { medium_start = num > 0.5f; continue; }
        if (key == "style")                 options.style = std::clamp(static_cast<int>(num), 0, PKG_STYLE_COUNT - 1);
        else if (key == "grapple_free")          options.grapple_free = num > 0.5f;
        else if (key == "difficulty")            options.difficulty = std::clamp(static_cast<int>(num), 0, PKG_DIFFICULTY_COUNT - 1);
        else if (key == "course")           options.course = num > 0.5f;
        else if (key == "fixed_seed")       options.fixed_seed = num > 0.5f;
        else if (key == "seed")             { if (!val.empty()) options.seed_text = val.substr(0, 24); }
        else if (key == "grapple")          options.grapple = static_cast<ParkourGrapple>(std::clamp(static_cast<int>(num), 0, static_cast<int>(ParkourGrapple::Count) - 1));
        else if (key == "grapple_recharge") options.grapple_recharge = std::clamp(num, 0.0f, 2.0f);
        else if (key == "course_time") {
            CourseTime t;
            unsigned long long seed = 0;
            int type = 0;
            if (std::sscanf(val.c_str(), "%llu %d %d %f %f %d %f", &seed, &d, &type, &t.course.length, &t.course.grapple.recharge_sec,
                            &t.board, &t.sec) != 7 || d < 0 || d >= PKG_DIFFICULTY_COUNT || type < 0 || type >= PKG_COURSE_TYPE_COUNT ||
                t.board < 0 || t.board >= kParkourBoardCount ||
                !current(d, t.board) || !(t.sec > 0.0f) || course_times.size() >= kParkourMaxCourseTimes) continue;
            t.course.seed        = seed;
            t.course.style       = static_cast<PkgCourseStyle>(t.board / kParkourBoardsPerStyle);
            t.course.difficulty  = static_cast<PkgDifficulty>(d);
            t.course.course_type = static_cast<PkgCourseType>(type);
            const bool known = std::any_of(course_times.begin(), course_times.end(), [&](const CourseTime& o) {
                return o.board == t.board && same_course(o.course, t.course);
            });
            if (!known) course_times.push_back(t);
        }
        else if (std::sscanf(key.c_str(), "best_distance_%d_%d", &d, &b) == 2 && d >= 0 && d < PKG_DIFFICULTY_COUNT && b >= 0 && b < kParkourBoardCount)
            { if (current(d, b)) best_distance[d][b] = std::max(best_distance[d][b], num); }
        else if (std::sscanf(key.c_str(), "best_time_%d_%d", &d, &b) == 2 && d >= 0 && d < PKG_DIFFICULTY_COUNT && b >= 0 && b < kParkourBoardCount)
            { if (current(d, b) && num > 0.0f && (best_time[d][b] <= 0.0f || num < best_time[d][b])) best_time[d][b] = num; }
    }
    if (!medium_start) options.difficulty = PKG_MEDIUM;
    return true;
}

void ParkourMode::save() {
    if (save_path.empty()) return;
    std::ofstream out(save_path, std::ios::trunc);
    if (!out) return;
    out << "medium_start=1\nstyle=" << options.style << "\ngrapple_free=" << (options.grapple_free ? 1 : 0) << "\ndifficulty=" << options.difficulty << "\ncourse=" << (options.course ? 1 : 0)
        << "\nfixed_seed=" << (options.fixed_seed ? 1 : 0) << "\nseed=" << options.seed_text
        << "\ngrapple=" << static_cast<int>(options.grapple) << "\ngrapple_recharge=" << options.grapple_recharge << "\nboards=" << kBoards << "\n";
    for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) {
        for (int b = 0; b < kParkourBoardCount; ++b) {
            if (best_distance[d][b] > 0.0f) out << "best_distance_" << d << "_" << b << "=" << best_distance[d][b] << "\n";
            if (best_time[d][b] > 0.0f)     out << "best_time_" << d << "_" << b << "=" << best_time[d][b] << "\n";
        }
    }
    for (const CourseTime& t : course_times) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "course_time=%llu %d %d %.1f %.2f %d %.4f\n", static_cast<unsigned long long>(t.course.seed),
                      static_cast<int>(t.course.difficulty), static_cast<int>(t.course.course_type), t.course.length,
                      pkg_layout_recharge(&t.course), t.board, t.sec);
        out << buf;
    }
    save_dirty = true;
}

} // namespace sb
