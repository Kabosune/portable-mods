#pragma once

// Movement lessons: what one is made of, and what a run of one looks like. A lesson is a place, scripted
// inputs with a title and a reason, and a judge. The demos and the player's tries are the same kind of run on
// the real movement, so the same judge reads both. Playing them: lesson_app.cpp. The look: lesson_ui.cpp.

#include "math_types.h"
#include "qm_physics.h"
#include "sandbox_settings.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sb {

struct MeshData;

// The buttons a lesson can ask for, in the order they are drawn
enum class LessonKey : int { Jump = 0, Crouch, Grapple, Forward, Count };
inline constexpr int kLessonKeys = static_cast<int>(LessonKey::Count);

enum LessonEvent : uint32_t {
    LE_JUMP_KEY    = 1u << 0, // presses, bit = LessonKey
    LE_CROUCH_KEY  = 1u << 1,
    LE_GRAPPLE_KEY = 1u << 2,
    LE_FORWARD_KEY = 1u << 3, // or another direction
    LE_JUMP        = 1u << 8, // what the movement made of them
    LE_AIR_JUMP    = 1u << 9,
    LE_WALL        = 1u << 10, // first contact of a wall run or climb
    LE_WALL_JUMP   = 1u << 11, // or a wall bounce
    LE_CROUCH_KICK = 1u << 12, // comes with LE_WALL_JUMP
    LE_WALL_LOST   = 1u << 13, // the run ended without a jump
    LE_LAND        = 1u << 14,
    LE_SLIDE       = 1u << 15, // a slide starts
    LE_HOOK        = 1u << 16, // the hook holds
    LE_UNHOOK      = 1u << 17, // it let go, for whatever reason
    LE_MANTLE      = 1u << 18, // the mantle goes forward: from here jump is a mantle jump
    LE_MANTLE_JUMP = 1u << 19,
    LE_SUPERGLIDE  = 1u << 20,
    LE_LURCH       = 1u << 21, // a fresh direction turned the speed
};

struct LessonTick {
    Vec3     feet{}, vel{};
    float    eye_h = 0.0f, yaw = 0.0f, pitch = 0.0f, roll = 0.0f; // the view, radians
    bool     down[kLessonKeys] = {};                              // held, by LessonKey
    bool     on_ground = false, wall = false, low = false;        // low: sliding or crouched
    float    wall_normal[2] = {0.0f, 0.0f};
    bool     rope = false;                                        // on the hook, at
    Vec3     hook{};
    uint32_t events = 0;
    float    speed() const { return qm_horiz_speed(&vel.x); }
};

struct LessonRun {
    int                     hz = 120;
    std::vector<LessonTick> ticks;

    int   last() const { return static_cast<int>(ticks.size()) - 1; }
    float length_sec() const { return static_cast<float>(ticks.size()) / static_cast<float>(hz); }
    float ms(int n) const { return 1000.0f * static_cast<float>(n) / static_cast<float>(hz); }
    int   find(uint32_t events, int from = 0) const;     // the first tick with one of these, or -1
    float since(uint32_t events, int from = 0) const;    // seconds from it to the step about to be made, or -1
    LessonTick at(float sec) const;                      // between two ticks; events and keys of the earlier one
};

// What the script holds down for the next step
struct LessonInput {
    float forward = 1.0f, right = 0.0f;
    bool  jump = false, crouch = false, grapple = false;
    float yaw = 0.0f, pitch = 0.0f; // from the lesson's start direction, radians, + = left and up
};
using LessonScript = void (*)(const LessonRun& run, LessonInput& in);

enum class LessonMistake : int {
    None = 0, JumpFirst, JumpOnly, CrouchFirst, CrouchHeld, TooLate, TooEarly, NoJump, NoWall,
    TooLong, SameWall, NoCrouch, NoHook, StraightIn, Together, NoMantle,
    HeldForward, NoTap, FewTaps, PushedIn,
};

struct LessonVerdict {
    bool          done = false; // else: too soon to tell
    LessonMistake mistake = LessonMistake::None;
    std::string   text;         // what the player did, with numbers
    std::string   tip;          // what to do instead, empty if it was right
    int           key_tick = -1; // the moment that counts, zero of the timeline; -1 = it has not come
    float         before = 0.0f, after = 0.0f; // m/s along the ground, as the move starts and as it ends
    bool          good() const { return done && mistake == LessonMistake::None; }
};
std::string lesson_words(const char* fmt, float a);    // one number into a sentence
float lesson_speed_at(const LessonRun& run, int tick); // m/s along the ground
using LessonJudge = LessonVerdict (*)(const LessonRun& run);

struct LessonClip {
    const char*   title;
    const char*   why;
    LessonScript  play;
    LessonMistake expect; // what the judge must say about it: the tests hold every clip to this
};

struct MovementLesson {
    const char*       key;    // --lesson <key>
    const char*       name;
    const char*       intro;  // what it is and what it is good for
    const char*       how;    // the inputs in one line
    qm_preset_id_t    preset;
    bool              grapple;
    Vec3              feet, vel; // every run starts here, moving like this, with a jump
    float             yaw, pitch;  // the view it starts with
    Vec3              camera;    // of the outside view, from the ghost
    bool              camera_in_line; // it does not follow to the side: between two walls
    const LessonClip* clips;     // the first is the right one
    int               clip_count;
    LessonJudge       judge;
    unsigned          keys;         // which buttons it shows, bits by LessonKey
    const char*       origin_name;  // of the zero of the timeline
    const char*       before_name;  // where the first speed is measured
    const char*       after_name;   // and the second
    float             window_ms[2]; // from there. Both 0: exactly the next tick
    float             line_ms[2];   // how much of the time around it the timeline shows
    const char*       window_note;  // where the number comes from
    bool              own_move = false; // moving is part of the lesson: nothing holds forward for the player
};

int                   movement_lesson_count();
const MovementLesson& movement_lesson(int index);
int                   movement_lesson_index(const std::string& key); // -1 = none

extern const MovementLesson kCrouchKickLesson, kWallChainLesson, kSlideHopLesson, kEdgeBoostLesson, kSlingshotLesson; // lesson_titanfall.cpp
extern const MovementLesson kSuperglideLesson, kTapStrafeLesson, kWallBounceLesson; // lesson_apex.cpp

inline constexpr float kLessonSpeeds[3] = {0.25f, 0.5f, 1.0f};
inline constexpr int   kLessonGoodTries = 3; // this many finish a lesson

enum class LessonGhost : int { Ahead = 0, Race, Off, Count };

struct LessonMode {
    bool             active = false;
    int              index  = 0;
    int              page   = 0; // watch, one per clip, side by side, try it
    int              rival  = 1; // the wrong clip beside the right one
    std::vector<LessonRun>     demos;
    std::vector<LessonVerdict> results; // of the demos
    float            clip_sec = 0.0f;   // into the demo on screen

    // The player's own tries
    LessonRun     attempt;
    LessonVerdict result;           // of the last try that ended; stays until the next one does
    bool          running    = false;
    bool          wait_jump_up = false;
    float         rest_sec   = 0.0f; // since the verdict
    int           tries = 0, good_tries = 0;
    bool          finished   = false; // the panel says so
    int           device     = 0;     // whose button names to show: 0 keyboard, 1 controller, 2 touch
    bool          keys_down[kLessonKeys] = {}; // while waiting

    // Saved
    float clip_speed = 1.0f, practice_speed = kLessonSpeeds[0];
    int   ghost = 0;
    int   done_bits = 0; // finished lessons, by their place in the list

    // The player's own things, back on leaving
    SandboxSettings kept{};
    Mat4            view_proj{}; // of the last frame, for the names over the ghosts

    const MovementLesson& lesson() const { return movement_lesson(index); }
    int  pages() const { return lesson().clip_count + 3; }
    bool watching() const { return page == 0; }
    int  clip() const { return page >= 1 && page <= lesson().clip_count ? page - 1 : -1; }
    bool comparing() const { return page == lesson().clip_count + 1; }
    bool trying() const { return page == lesson().clip_count + 2; }
    float clip_length() const;  // of what this page plays
    float play_rate() const;    // slower around the moment that counts
};

void add_lesson_ghost(MeshData& out, const LessonTick& t, float stride_m, Vec3 offset, Vec3 color);

} // namespace sb
