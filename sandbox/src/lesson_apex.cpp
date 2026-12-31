// The Apex Legends lessons: places, scripted inputs and judges.
#include "movement_lesson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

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

// ---------------------------------------------------------------- Tap Strafe

// Looks a quarter turn to the right during the jump
void corner(const LessonRun& run, LessonInput& in) {
    in.yaw = -0.5f * kPi * std::clamp((run.length_sec() - 0.05f) / 0.2f, 0.0f, 1.0f);
}
void taps(const LessonRun& run, LessonInput& in, float first_sec) {
    corner(run, in);
    const float t = run.length_sec() - first_sec;
    if (run.length_sec() > 0.04f) in.forward = t > 0.0f && (t > 3.0f * 0.09f || std::fmod(t, 0.09f) < 0.045f) ? 1.0f : 0.0f; // the fourth stays down
}
void corner_right(const LessonRun& run, LessonInput& in) { taps(run, in, 0.09f); }
void corner_hold(const LessonRun& run, LessonInput& in) { corner(run, in); }
void corner_look(const LessonRun& run, LessonInput& in) { taps(run, in, 9.0f); }
void corner_late(const LessonRun& run, LessonInput& in) { taps(run, in, 0.53f); }

LessonVerdict judge_tap_strafe(const LessonRun& run) {
    LessonVerdict v;
    constexpr float kWindow = 0.5f, kTurned = 60.0f;
    v.before = speed_at(run, 0);
    v.key_tick = run.find(LE_JUMP);
    if (v.key_tick < 0 || run.since(LE_JUMP) < kWindow + 0.2f) return v;
    v.done = true;
    const Vec3 a = run.ticks.front().vel, b = run.ticks.back().vel;
    const float turned = std::fabs(std::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y)) * 180.0f / kPi;
    v.after = std::fabs(a.x * b.y - a.y * b.x) / std::max(0.1f, v.before); // what goes sideways now
    int taps = 0, straight = 0, late = 0;
    bool let_go = false;
    for (int i = v.key_tick + 1; i <= run.last(); ++i) {
        const LessonTick& t = run.ticks[static_cast<size_t>(i)];
        if (t.events & LE_LURCH) ++taps;
        else if (t.events & LE_FORWARD_KEY) ++(run.ms(i - v.key_tick) < 1000.0f * kWindow ? straight : late);
        let_go |= !t.down[3];
    }
    char text[96];
    std::snprintf(text, sizeof(text), "%d %s turned you %.0f degrees.", taps, taps == 1 ? "tap" : "taps", static_cast<double>(turned));
    if (turned >= kTurned) {
        v.text = text;
    } else if (taps > 0) {
        v.mistake = LessonMistake::FewTaps;
        v.text    = text;
        v.tip     = "Look around the corner first, and tap faster.";
    } else if (straight > 0) {
        v.mistake = LessonMistake::FewTaps;
        v.text    = "You tapped, but looked where you were already going.";
        v.tip     = "Look around the corner as you tap.";
    } else if (late > 0) {
        v.mistake = LessonMistake::TooLate;
        v.text    = "Your taps came too late. They count for 0.5 s after the jump.";
        v.tip     = "Start tapping as soon as you are in the air.";
    } else if (!let_go) {
        v.mistake = LessonMistake::HeldForward;
        v.text    = "You held forward the whole time.";
        v.tip     = "Let go and tap it. Only a new press turns you.";
    } else {
        v.mistake = LessonMistake::NoTap;
        v.text    = "You did not tap forward.";
        v.tip     = "Looking alone does not turn you. Tap forward while you look.";
    }
    return v;
}

const LessonClip kTapStrafeClips[] = {
    {"Correct", "Every new press of forward pulls your flight toward where you look. Four quick ones take you around the corner.", corner_right, LessonMistake::None},
    {"Incorrect: forward held", "A key that stays down is one press, and it came before the jump. You fly almost straight on.", corner_hold, LessonMistake::HeldForward},
    {"Incorrect: only looking", "Your view turns, but your flight does not.", corner_look, LessonMistake::NoTap},
    {"Incorrect: too late", "Taps count for half a second after the jump. These came after that.", corner_late, LessonMistake::TooLate},
};

// ---------------------------------------------------------------- Wall Bounce

constexpr float kFullBounce = 4.0f; // m/s away from the wall: the full push is 4.8, and 1 to 2 with forward held

void bounce(const LessonRun& run, LessonInput& in, bool let_go) {
    const float s = run.since(LE_WALL);
    in.jump = s > 0.12f && s < 0.25f;
    if (let_go && s > 0.07f) in.forward = 0.0f;
}
void bounce_right(const LessonRun& run, LessonInput& in) { bounce(run, in, true); }
void bounce_push(const LessonRun& run, LessonInput& in) { bounce(run, in, false); }
void bounce_early(const LessonRun& run, LessonInput& in) {
    const float t = run.length_sec();
    in.jump = t > 0.19f && t < 0.3f;
    if (t > 0.15f) in.forward = 0.0f;
}
void bounce_along(const LessonRun& run, LessonInput& in) {
    const float t = run.length_sec();
    in.yaw  = 0.9f * std::clamp(t / 0.2f, 0.0f, 1.0f);
    in.jump = t > 0.45f && t < 0.6f;
}

LessonVerdict judge_wall_bounce(const LessonRun& run) {
    LessonVerdict v;
    v.before = speed_at(run, 0);
    const int start = run.hz / 10; // the take-off is over
    const int wall = run.find(LE_WALL), jump = run.find(LE_WALL_JUMP), land = run.find(LE_LAND, start);
    const int press = run.find(LE_JUMP_KEY, start);
    const auto at = [&](int tick) { return run.ticks[static_cast<size_t>(tick)]; };
    const auto change = [&](int tick) { // of the speed along the ground in one step
        const Vec3 d = at(tick).vel - at(tick - 1).vel;
        return Vec3{d.x, d.y, 0.0f};
    };
    int touch = wall; // without a climb: where the wall took the speed into it
    for (int i = start; touch < 0 && i <= run.last() && !at(i).on_ground; ++i)
        if (length(change(i)) > 1.5f) touch = i;
    v.key_tick = touch;
    if (jump > 0) {
        v.done  = true;
        v.after = dot(at(jump).vel, normalize(change(jump)));
        v.text  = words("You jumped %.0f ms after you touched the wall.", run.ms(jump - touch));
        if (v.after >= kFullBounce) return v;
        v.mistake = LessonMistake::PushedIn;
        v.text    = "You were still pushing into the wall, so you got only a small push.";
        v.tip     = "Let go of forward just before you jump.";
        return v;
    }
    if (land < 0 && (press < 0 || run.since(LE_JUMP_KEY, start) < 0.5f)) return v;
    const float yaw = touch >= 0 ? at(touch).yaw : 0.0f;
    if (press >= 0 && (touch < 0 || press < touch)) {
        v.mistake = LessonMistake::TooEarly;
        v.text    = touch >= 0 ? words("Your jump came %.0f ms before the wall. Nothing happened.", run.ms(touch - press)) : "You jumped far from the wall. Nothing happened.";
        v.tip     = "Hold forward until you climb, then jump.";
    } else if (wall >= 0) {
        if (land < 0) return v;
        v.mistake = LessonMistake::NoJump;
        v.text    = "You climbed, but did not jump off.";
        v.tip     = "Let go of forward and jump while you are on the wall.";
    } else {
        v.mistake = LessonMistake::NoWall;
        v.text    = "You did not get onto the wall.";
        if (touch >= 0 && dot(Vec3{-std::sin(yaw), std::cos(yaw), 0.0f}, normalize(change(touch))) > -0.7f) v.text = "You looked along the wall, so you did not climb it.";
        v.tip     = "Look at the wall and hold forward until you climb.";
    }
    v.done = true;
    return v;
}

const LessonClip kWallBounceClips[] = {
    {"Correct", "Touch the wall with forward held, so you start to climb. Let go of forward, then jump: the wall pushes you off with full force.", bounce_right, LessonMistake::None},
    {"Incorrect: pushing in", "The jump works, but with forward still held most of the push is lost.", bounce_push, LessonMistake::PushedIn},
    {"Incorrect: too early", "Before you are on the wall there is nothing to jump off, and this movement has no double jump.", bounce_early, LessonMistake::TooEarly},
    {"Incorrect: looking along it", "You only climb a wall that you look at. Look too far to the side and you just brush past it.", bounce_along, LessonMistake::NoWall},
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

const MovementLesson kTapStrafeLesson = {
    "tap-strafe", "Tap Strafe",
    "Turn a corner in the air and keep most of your speed.",
    "Jump, look around the corner, and tap forward four times right away.",
    QM_PRESET_APEX_LEGENDS, false,
    {135.9f, -65.4f, 0.016f}, {11.0f, 0.0f, 0.0f}, -0.5f * kPi, 0.0f, // past the 90 degree pillar of zone 3, as fast as after a slide
    {3.0f, 6.0f, 2.5f}, false,
    kTapStrafeClips, 4, judge_tap_strafe,
    0b1000, "Jump", "jumping", "around the corner", {0.0f, 500.0f}, {-60.0f, 750.0f},
    "Taps count for 0.5 s after the jump, and turn you most in the first 0.2 s. Both are the game's numbers. A turn of 60 degrees is enough here, which is our choice.",
    true,
};

const MovementLesson kWallBounceLesson = {
    "wall-bounce", "Wall Bounce",
    "Jump off a wall you ran at, to change direction in the air or get out of sight.",
    "Jump at the wall with forward held. When you climb, let go of forward and jump again.",
    QM_PRESET_APEX_LEGENDS, false,
    {117.0f, -85.0f, 0.0f}, {3.3f, -5.7f, 0.0f}, -5.0f / 6.0f * kPi, 0.0f, // at the wall bounce panel of zone 3, 30 degrees off straight
    {-4.5f, 5.0f, 1.8f}, false,
    kWallBounceClips, 4, judge_wall_bounce,
    0b1001, "On the wall", "running", "away from the wall", {0.0f, 500.0f}, {-250.0f, 700.0f},
    "Any moment of the climb works. The 0.5 s shown are our choice, to make it quick.",
    true,
};

} // namespace sb
