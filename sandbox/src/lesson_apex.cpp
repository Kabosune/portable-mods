// The Apex Legends lessons: places, scripted inputs and judges.
#include "movement_lesson.h"

#include <algorithm>
#include <cmath>

namespace sb {

namespace {

constexpr auto words    = lesson_words;
constexpr auto speed_at = lesson_speed_at;

// ---------------------------------------------------------------- Superglide

void glide(const LessonRun& run, LessonInput& in, float crouch_sec) {
    const float s = run.since(LE_MANTLE) - 0.06f;
    if (run.find(LE_MANTLE) < 0) return;
    in.jump   = s > 0.0f && s < 0.12f;
    in.crouch = s > crouch_sec && s < 0.4f;
}
void glide_right(const LessonRun& run, LessonInput& in) { glide(run, in, 1.0f / static_cast<float>(run.hz)); }
void glide_crouch_first(const LessonRun& run, LessonInput& in) { glide(run, in, -0.03f); }
void glide_together(const LessonRun& run, LessonInput& in) { glide(run, in, 0.0f); }
void glide_late(const LessonRun& run, LessonInput& in) { glide(run, in, 0.05f); }

LessonVerdict judge_superglide(const LessonRun& run) {
    LessonVerdict v;
    constexpr const char* kRoll = "Roll your finger from jump to crouch as fast as you can.";
    v.before = speed_at(run, run.hz / 10); // the run-up
    const int mantle = run.find(LE_MANTLE), jump = run.find(LE_MANTLE_JUMP);
    if (mantle < 0) {
        v.done    = run.length_sec() > 1.5f;
        v.mistake = LessonMistake::NoMantle;
        v.text    = "You did not get onto the ledge.";
        v.tip     = "Look straight at it and hold forward.";
        v.after   = speed_at(run, run.last());
        return v;
    }
    const float since = run.since(LE_MANTLE);
    if (jump < 0) {
        const int land = run.find(LE_LAND, mantle);
        if (land < 0 && since < 0.5f) return v;
        v.done    = true;
        v.after   = speed_at(run, run.last());
        const int press = run.find(LE_JUMP_KEY, run.hz / 5);
        if (press >= 0 && press < mantle) {
            v.key_tick = press;
            v.mistake  = LessonMistake::TooEarly;
            v.text     = words("Jump came %.0f ms too early. You were still climbing.", run.ms(mantle - press));
        } else {
            v.mistake = LessonMistake::NoJump;
            v.text    = "The mantle ended without a jump.";
        }
        v.tip = "Jump when you move forward over the ledge, then crouch.";
        return v;
    }
    v.key_tick       = jump;
    v.after          = speed_at(run, jump + 1);
    const int crouch = run.find(LE_CROUCH_KEY, std::max(0, mantle - run.hz / 4));
    if (run.find(LE_SUPERGLIDE, jump) >= 0) {
        v.done = true;
        v.text = words("Crouch came one step after jump: %.1f ms.", run.ms(1));
    } else if (crouch >= 0 && crouch < jump) {
        v.done    = true;
        v.mistake = LessonMistake::CrouchFirst;
        v.text    = words("Crouch came %.0f ms before jump.", run.ms(jump - crouch));
        v.tip     = "Jump first. " + std::string(kRoll);
    } else if (crouch == jump) {
        v.done    = true;
        v.mistake = LessonMistake::Together;
        v.text    = "Jump and crouch came at the same moment.";
        v.tip     = "Crouch has to be a touch later. " + std::string(kRoll);
    } else if (crouch > jump) {
        v.done    = true;
        v.mistake = LessonMistake::TooLate;
        v.text    = words("Crouch came %.0f ms after jump: a mantle jump.", run.ms(crouch - jump));
        v.tip     = kRoll;
    } else {
        v.done    = run.since(LE_MANTLE_JUMP) > 0.3f;
        v.mistake = LessonMistake::JumpOnly;
        v.text    = "Only jump: a mantle jump.";
        v.tip     = "Crouch right after it. " + std::string(kRoll);
    }
    return v;
}

const LessonClip kSuperglideClips[] = {
    {"Correct", "Jump while you move over the ledge, then crouch one step later. The crouch turns the jump into a fast slide through the air.", glide_right, LessonMistake::None},
    {"Incorrect: crouch first", "Crouch ends your sprint, so the jump after it is slow and there is no slide.", glide_crouch_first, LessonMistake::CrouchFirst},
    {"Incorrect: both together", "Crouch has to come after the jump. At the same moment it only slows you down.", glide_together, LessonMistake::Together},
    {"Incorrect: too late", "50 ms after the jump the chance is gone. It stays a mantle jump at running speed.", glide_late, LessonMistake::TooLate},
};

} // namespace

const MovementLesson kSuperglideLesson = {
    "superglide", "Superglide",
    "Fly off a ledge at half again your running speed.",
    "Jump near the end of the mantle, then crouch right after, one step later.",
    QM_PRESET_APEX_LEGENDS, false,
    {59.8f, -64.0f, 4.4f}, {6.6f, 0.0f, 0.0f}, -0.5f * kPi, 0.0f, // the middle lane of the Superglide Terrace
    {-3.0f, -5.0f, 1.5f}, false,
    kSuperglideClips, 4, judge_superglide,
    0b011, "Jump", "running", "after", {0.0f, 0.0f}, {-60.0f, 80.0f},
    "One step is one physics tick here and one frame in Apex. The jump counts in about the last 0.17 s of the mantle, which is our estimate.",
};

} // namespace sb
