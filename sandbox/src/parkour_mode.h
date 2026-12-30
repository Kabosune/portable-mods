#pragma once

// Parkour: Titanfall 2 movement on generated courses over a void (mods/parkour-gen).
// This file holds the run itself: course, solid pieces, timer, results and bests. The SandboxApp side (entering,
// input, stepping) is parkour_app.cpp, drawing is parkour_view.cpp, menu and HUD are parkour_ui.cpp.

#include "math_types.h"
#include "parkour_gen.h"
#include "physics_world.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sb {

enum class ParkourPhase : int {
    Menu = 0, // no run yet
    Ready,    // on the start, the clock waits for the first move
    Running,
    Falling,  // just lost; the fall plays out for a moment
    Lost,
    Finished,
};

// The grapple of the grapple courses. Its own choice: it never reads or writes the sandbox's grapple settings.
enum class ParkourGrapple : int { Half = 0, Original, Unlimited, Custom, Count };
const char* parkour_grapple_name(ParkourGrapple g);

inline constexpr float kParkourGrappleHalf    = 0.5f;   // Recharge Time; 1 = the real game, 0 = no wait
inline constexpr float kParkourCourseLength   = 600.0f; // m, about a minute
inline constexpr float kParkourClimbHeight    = 100.0f; // m up, the same for the Climb style
inline constexpr size_t kParkourMaxCourseTimes = 100;
inline constexpr float kParkourFallSec        = 0.45f;  // from losing to the result
inline constexpr float kParkourResultGuardSec = 0.25f;  // a jump still being mashed must not skip the result

enum { kParkourBoardGrapple = 0, kParkourBoardCustom, kParkourBoardFree, kParkourBoardsPerStyle };
inline constexpr int kParkourBoardCount = kParkourBoardsPerStyle * static_cast<int>(PKG_STYLE_COUNT); // Mixed first: its boards are the oldest

// Set to true (or delete, with its two uses) once parkour-gen builds grapple targets. Until then the menu says so on
// Grapple, and Grapple-free is the starting choice.
inline constexpr bool kParkourGrappleSpotsReady = true;

struct ParkourOptions {
    int            style            = PKG_STYLE_MIXED;
    int            difficulty       = PKG_MEDIUM;
    bool           grapple_free     = !kParkourGrappleSpotsReady; // course type: grapple moves on the main line, or none at all
    bool           course           = false; // false = endless
    bool           fixed_seed       = false;
    std::string    seed_text        = "1";
    ParkourGrapple grapple          = ParkourGrapple::Half;
    float          grapple_recharge = kParkourGrappleHalf; // used by Custom

    float recharge() const;
    // Which bests a run counts for. Recharging faster than the default is a different challenge, so it has its own
    int   grapple_board() const {
        if (grapple_free) return kParkourBoardFree;
        return recharge() < kParkourGrappleHalf - 1e-3f ? kParkourBoardCustom : kParkourBoardGrapple;
    }
    int   board() const { return style * kParkourBoardsPerStyle + grapple_board(); }
    bool  same_run_settings(const ParkourOptions& o) const;
};

// Digits are the number itself; anything else is hashed, so words work too.
uint64_t    parkour_seed_from_text(const std::string& text);
std::string parkour_random_seed_text();

struct ParkourMode {
    bool           active = false;
    bool           tuning = false; // the open menu shows the Tuning Panel instead of the parkour menu
    ParkourPhase   phase  = ParkourPhase::Menu;
    ParkourOptions options;        // what the menu shows; the next run uses it
    ParkourOptions run;            // what the current run was started with
    std::string    seed_text = "1";

    // Current run
    float distance  = 0.0f; // furthest point reached (m), or height gained on a Climb: what a run is worth
    float route     = 0.0f; // furthest point along the course
    float time_sec  = 0.0f;
    float speed     = 0.0f;
    float top_speed = 0.0f;
    float phase_sec = 0.0f;
    bool  new_best  = false;
    float best_before = 0.0f; // best on this board when the run started, 0 = none

    // [difficulty][board]; metres and seconds, 0 = none
    float best_distance[PKG_DIFFICULTY_COUNT][kParkourBoardCount] = {};
    float best_time[PKG_DIFFICULTY_COUNT][kParkourBoardCount]     = {};
    // A time only compares fairly on the same course, so each course played to its finish keeps its own.
    // Newest last; the oldest goes when the list is full.
    struct CourseTime {
        PkgConfig course{};
        int       board = 0;
        float     sec   = 0.0f;
    };
    std::vector<CourseTime> course_times;
    float course_time(const ParkourOptions& o, const std::string& seed) const; // 0 = none
    bool  new_course_best    = false;
    float course_best_before = 0.0f;

    std::string save_path; // empty = nothing is written
    bool        save_dirty = false; // written since the last persistent-storage sync

    struct Piece {
        PkgPiece piece;
        uint32_t body = 0;
        double   born = 0.0; // clock when it appeared, for the fade-in
    };
    std::vector<Piece> pieces;
    uint32_t           pieces_version = 0; // changes whenever `pieces` does
    double             clock = 0.0;        // seconds of unpaused play

    bool in_run() const { return phase == ParkourPhase::Ready || phase == ParkourPhase::Running; }
    bool has_result() const { return phase == ParkourPhase::Lost || phase == ParkourPhase::Finished; }

    // Builds the course and puts the player on the start.
    bool start(PhysicsWorld& physics, bool new_seed, Vec3& out_feet, float& out_yaw);
    void clear(PhysicsWorld& physics);
    // After every physics tick. `moved` = the player has given input. Returns true when the phase changed.
    bool after_tick(PhysicsWorld& physics, float dt, Vec3 feet, float speed_mps, bool moved);
    // Long endless runs: brings the world back to the origin. Everything the host keeps in world space moves by -out.
    bool rebase_if_far(PhysicsWorld& physics, Vec3 feet, Vec3& out_shift);

    float void_height(Vec3 feet) const;
    float finish_distance() const; // metres to the gate, 0 when endless; metres up on a Climb
    float current_best() const;    // of the board this run counts for
    const PkgCourse& course() const { return course_; }
    // The course these options make: planned for the grapple the run will have
    static PkgConfig config(const ParkourOptions& o, const std::string& seed);

    bool load(const std::string& path);
    void save();

private:
    PkgCourse course_{};
    void sync_pieces(PhysicsWorld& physics);
    void add_body(PhysicsWorld& physics, Piece& p);
    void set_phase(ParkourPhase p);
    void finish_run(bool reached_gate);
};

} // namespace sb
