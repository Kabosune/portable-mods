// The Titanfall 2 lessons: places, scripted inputs and judges.
#include "movement_lesson.h"

#include <algorithm>
#include <cstdio>

namespace sb {

namespace {

std::string words(const char* fmt, float a) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), fmt, static_cast<double>(a));
    return buf;
}

float speed_at(const LessonRun& run, int tick) {
    return run.ticks.empty() ? 0.0f : run.ticks[static_cast<size_t>(std::clamp(tick, 0, run.last()))].speed();
}

// ---------------------------------------------------------------- Crouch Kick

void kick_right(const LessonRun& run, LessonInput& in) {
    const float s = run.since(LE_WALL);
    in.jump = in.crouch = s > 0.0f && s < 0.16f;
}
void kick_jump_first(const LessonRun& run, LessonInput& in) {
    const float s = run.since(LE_WALL);
    in.jump   = s > 0.0f && s < 0.16f;
    in.crouch = s > 0.045f && s < 0.20f;
}
void kick_crouch_first(const LessonRun& run, LessonInput& in) {
    const float s = run.since(LE_WALL);
    in.crouch = s > 0.0f && s < 0.20f;
    in.jump   = s > 0.045f && s < 0.20f;
}
void kick_late(const LessonRun& run, LessonInput& in) {
    const float s = run.since(LE_WALL);
    in.jump = in.crouch = s > 0.08f && s < 0.24f;
}
void kick_held(const LessonRun& run, LessonInput& in) {
    const float s = run.since(LE_WALL);
    in.crouch = run.since(LE_JUMP) > 0.30f && s < 0.30f;
    in.jump   = s > 0.0f && s < 0.16f;
}

LessonVerdict judge_crouch_kick(const LessonRun& run) {
    LessonVerdict v;
    constexpr const char* kTogether = "Press both at the same moment, just as you touch the wall.";
    const int wall = run.find(LE_WALL);
    const int land = run.find(LE_LAND, 1);
    if (wall < 0 || (land >= 0 && land < wall)) {
        if (land < 0 && run.length_sec() < 2.5f) return v;
        v.done     = true;
        v.mistake  = LessonMistake::NoWall;
        v.text     = "You did not reach the wall.";
        v.tip      = "Keep looking along the wall and hold forward. You drift into it.";
        v.key_tick = land >= 0 ? land : run.last();
        v.before   = v.after = speed_at(run, v.key_tick - 1);
        return v;
    }
    v.key_tick     = wall;
    v.before       = speed_at(run, wall - 1);
    const int kick = run.find(LE_CROUCH_KICK, wall);
    const int left = run.find(LE_WALL_JUMP | LE_AIR_JUMP | LE_LAND, wall + 1);
    v.after        = speed_at(run, left >= 0 ? left : run.last());
    const int air  = run.find(LE_AIR_JUMP, 1);
    if (air >= 0 && air < wall && run.ms(wall - air) < 250.0f && run.find(LE_JUMP_KEY, wall) < 0) { // meant for the wall
        if (run.since(LE_WALL) < 0.2f) return v;
        v.done    = true;
        v.mistake = LessonMistake::TooEarly;
        v.text    = words("Jump came %.0f ms before the wall and spent your double jump.", run.ms(wall - air));
        v.tip     = "Wait until you touch.";
        return v;
    }
    if (kick >= 0) {
        v.done = true;
        v.text = words("Together, %.0f ms after the wall.", run.ms(kick - wall));
        return v;
    }
    if (left < 0) {
        v.done = run.since(LE_WALL) > 2.2f;
        if (v.done) {
            v.mistake = LessonMistake::NoJump;
            v.text    = "No jump.";
            v.tip     = kTogether;
        }
        return v;
    }
    // Which key came first can depend on a press just after leaving
    if (run.since(LE_WALL_JUMP | LE_AIR_JUMP | LE_LAND, wall + 1) < 0.15f) return v;
    v.done           = true;
    const int jump   = run.find(LE_JUMP_KEY, wall);
    const int crouch = run.find(LE_CROUCH_KEY, wall);
    if (run.ticks[static_cast<size_t>(wall)].crouch && crouch != wall) {
        v.mistake = LessonMistake::CrouchHeld;
        v.text    = "Crouch was already down at the wall, so you fell off it.";
        v.tip     = "Let go of crouch in the air, then press it fresh.";
    } else if (jump < 0) {
        v.mistake = LessonMistake::NoJump;
        v.text    = "No jump.";
        v.tip     = kTogether;
    } else if (crouch < 0) {
        v.mistake = LessonMistake::JumpOnly;
        v.text    = words("Only jump, %.0f ms after the wall: a normal wall kick.", run.ms(jump - wall));
        v.tip     = kTogether;
    } else if (jump < crouch) {
        v.mistake = LessonMistake::JumpFirst;
        v.text    = words("Jump first by %.0f ms: a normal wall kick.", run.ms(crouch - jump));
        v.tip     = kTogether;
    } else if (crouch < jump) {
        v.mistake = LessonMistake::CrouchFirst;
        v.text    = words("Crouch first by %.0f ms: it dropped you off the wall.", run.ms(jump - crouch));
        v.tip     = kTogether;
    } else {
        v.mistake = LessonMistake::TooLate;
        v.text    = words("Together, but %.0f ms after the wall.", run.ms(jump - wall));
        v.tip     = "Press earlier: the moment you touch.";
    }
    return v;
}

const LessonClip kCrouchKickClips[] = {
    {"Correct", "Crouch and jump go down together, right as you touch the wall. You get the wall jump and an extra shove.", kick_right, LessonMistake::None},
    {"Incorrect: jump first", "Jump alone is a normal wall kick. The crouch comes too late to add its shove.", kick_jump_first, LessonMistake::JumpFirst},
    {"Incorrect: crouch first", "Crouch alone lets go of the wall. The jump then spends your double jump.", kick_crouch_first, LessonMistake::CrouchFirst},
    {"Incorrect: too late", "Both together, but after the window. The wall already slowed you, and there is no extra shove.", kick_late, LessonMistake::TooLate},
    {"Incorrect: crouch already held", "A held crouch is not a fresh press. You fall off the wall, and the jump spends your double jump.", kick_held, LessonMistake::CrouchHeld},
};

} // namespace

const MovementLesson kCrouchKickLesson = {
    "crouch-kick", "Crouch Kick",
    "Leave a wall faster than any normal wall jump, the moment you touch it.",
    "Press crouch and jump together as you touch the wall.",
    QM_PRESET_TITANFALL2, false,
    {119.85f, 120.0f, 0.0f}, {2.5f, 12.0f, 0.0f}, 0.0f, // beside the first wall of the Pilot Yard, outside
    {-3.9f, -3.0f, 1.2f},
    kCrouchKickClips, 5, judge_crouch_kick,
    LE_WALL, "Wall", 25.0f, {-60.0f, 140.0f},
    "The 25 ms window is our estimate, not a number from the game.",
};

} // namespace sb
