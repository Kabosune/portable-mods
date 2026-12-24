#include "parkour_mode.h"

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
    return difficulty == o.difficulty && course == o.course && grapple_free == o.grapple_free &&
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

bool ParkourMode::start(PhysicsWorld& physics, bool new_seed, const PkgMoveLimits& limits, const PkgGrappleLimits& grapple,
                        Vec3& out_feet, float& out_yaw) {
    if (new_seed) seed_text = parkour_random_seed_text();
    run = options;

    PkgConfig cfg{};
    cfg.seed       = parkour_seed_from_text(seed_text);
    cfg.difficulty = static_cast<PkgDifficulty>(run.difficulty);
    cfg.length     = run.course ? kParkourCourseLength : 0.0f;
    cfg.limits     = limits;
    cfg.course_type = run.grapple_free ? PKG_COURSE_GRAPPLE_FREE : PKG_COURSE_GRAPPLE;
    cfg.grapple     = grapple;
    clear(physics);
    if (!pkg_init(&course_, &cfg)) return false;
    clock = 0.0;
    sync_pieces(physics);
    for (Piece& p : pieces) p.born = -10.0; // the first view is there at once

    distance = time_sec = speed = top_speed = 0.0f;
    new_best    = false;
    best_before = current_best();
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
    distance  = std::max(distance, pkg_progress(&course_, f));
    if (pkg_finished(&course_, f)) {
        finish_run(true);
    } else if (feet.z < pkg_void_y(&course_, f)) {
        finish_run(false);
    } else if (pkg_advance(&course_, distance)) {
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
    } else {
        float& best = best_distance[d][b];
        new_best = distance > best;
        if (new_best) best = distance;
    }
    if (new_best) save();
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
    float d = kParkourCourseLength;
    pkg_finish_distance(&course_, &d);
    return d;
}

float ParkourMode::current_best() const {
    return run.course ? best_time[run.difficulty][run.board()] : best_distance[run.difficulty][run.board()];
}

// A small file of its own: the settings file is shared by builds that drop keys they do not know.
bool ParkourMode::load(const std::string& path) {
    save_path = path;
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);
        while (!val.empty() && (val.back() == '\r' || val.back() == ' ')) val.pop_back();
        const float num = std::strtof(val.c_str(), nullptr);
        if (!std::isfinite(num)) continue;
        int d = 0, b = 0;
        if (key == "grapple_free")          options.grapple_free = num > 0.5f;
        else if (key == "difficulty")            options.difficulty = std::clamp(static_cast<int>(num), 0, PKG_DIFFICULTY_COUNT - 1);
        else if (key == "course")           options.course = num > 0.5f;
        else if (key == "fixed_seed")       options.fixed_seed = num > 0.5f;
        else if (key == "seed")             { if (!val.empty()) options.seed_text = val.substr(0, 24); }
        else if (key == "grapple")          options.grapple = static_cast<ParkourGrapple>(std::clamp(static_cast<int>(num), 0, static_cast<int>(ParkourGrapple::Count) - 1));
        else if (key == "grapple_recharge") options.grapple_recharge = std::clamp(num, 0.0f, 2.0f);
        else if (std::sscanf(key.c_str(), "best_distance_%d_%d", &d, &b) == 2 && d >= 0 && d < PKG_DIFFICULTY_COUNT && b >= 0 && b < kParkourBoardCount)
            best_distance[d][b] = std::max(best_distance[d][b], num);
        else if (std::sscanf(key.c_str(), "best_time_%d_%d", &d, &b) == 2 && d >= 0 && d < PKG_DIFFICULTY_COUNT && b >= 0 && b < kParkourBoardCount)
            { if (num > 0.0f && (best_time[d][b] <= 0.0f || num < best_time[d][b])) best_time[d][b] = num; }
    }
    return true;
}

void ParkourMode::save() {
    if (save_path.empty()) return;
    std::ofstream out(save_path, std::ios::trunc);
    if (!out) return;
    out << "grapple_free=" << (options.grapple_free ? 1 : 0) << "\ndifficulty=" << options.difficulty << "\ncourse=" << (options.course ? 1 : 0)
        << "\nfixed_seed=" << (options.fixed_seed ? 1 : 0) << "\nseed=" << options.seed_text
        << "\ngrapple=" << static_cast<int>(options.grapple) << "\ngrapple_recharge=" << options.grapple_recharge << "\n";
    for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) {
        for (int b = 0; b < kParkourBoardCount; ++b) {
            if (best_distance[d][b] > 0.0f) out << "best_distance_" << d << "_" << b << "=" << best_distance[d][b] << "\n";
            if (best_time[d][b] > 0.0f)     out << "best_time_" << d << "_" << b << "=" << best_time[d][b] << "\n";
        }
    }
    save_dirty = true;
}

} // namespace sb
