// The Titanfall 2 lessons: places, scripted inputs and judges.
#include "movement_lesson.h"

#include <algorithm>
#include <cmath>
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
        v.before   = v.after = speed_at(run, (land >= 0 ? land : run.last()) - 1);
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
    if (run.ticks[static_cast<size_t>(wall)].down[1] && crouch != wall) {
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

// ---------------------------------------------------------------- Wall Run Chain

// Our advice. A wall takes all but about 9 m/s within 0.1 s, whatever came in. A jump then adds the same 2 m/s,
// early or late, so what a long run costs is the time spent at the wall's own pace, and at 1.75 s the push off
constexpr float kChainStay = 0.5f; // s on one wall

int last_event(const LessonRun& run, uint32_t events) {
    for (int i = run.last(); i >= 0; --i)
        if (run.ticks[static_cast<size_t>(i)].events & events) return i;
    return -1;
}

// Jumps off every wall this long after touching it
void chain(const LessonRun& run, LessonInput& in, float stay) {
    const int wall = last_event(run, LE_WALL);
    const float s = wall < 0 ? -1.0f : run.since(LE_WALL, wall);
    in.jump = s > stay && s < stay + 0.12f;
}
void chain_right(const LessonRun& run, LessonInput& in) { chain(run, in, 0.12f); }
void chain_long(const LessonRun& run, LessonInput& in) { chain(run, in, 9.0f); }
void chain_same(const LessonRun& run, LessonInput& in) {
    chain(run, in, 0.12f);
    const float s = run.since(LE_WALL_JUMP);
    if (s > 0.12f) in.right = 1.0f, in.forward = 0.0f; // steering back at it
    if (s > 0.4f && s < 0.52f) in.jump = true;
}

LessonVerdict judge_wall_chain(const LessonRun& run) {
    LessonVerdict v;
    const int first = run.find(LE_WALL);
    const int land  = run.find(LE_LAND, 1);
    const int end   = land >= 0 ? land : run.last();
    if (first < 0) {
        v.done = land >= 0 || run.length_sec() > 2.5f;
        if (!v.done) return v;
        v.mistake = LessonMistake::NoWall;
        v.text    = "You did not reach the first wall.";
        v.tip     = "Hold forward. You drift into it.";
        v.before  = v.after = speed_at(run, end - 1);
        return v;
    }
    v.key_tick = first;
    v.before   = speed_at(run, first - 1);
    v.after    = speed_at(run, end);
    int wall = first;
    for (int link = 1;; ++link) {
        const int off = run.find(LE_WALL_JUMP | LE_WALL_LOST | LE_LAND, wall + 1);
        const float stay = 0.001f * run.ms((off >= 0 ? off : run.last()) - wall);
        if (off < 0 && stay < 1.9f) return v;
        if (stay > kChainStay) {
            v.done    = true;
            v.mistake = LessonMistake::TooLong;
            v.text    = words("You stayed %.1f s on one wall.", stay);
            v.tip     = "In the air you are faster than on a wall. Jump sooner.";
            v.after   = speed_at(run, off >= 0 ? off : run.last());
            return v;
        }
        if (off < 0 || !(run.ticks[static_cast<size_t>(off)].events & LE_WALL_JUMP)) {
            v.done    = true;
            v.mistake = LessonMistake::NoJump;
            v.text    = words("You came off the wall after %.1f s without a jump.", stay);
            v.tip     = "Jump to the other wall soon after you touch.";
            v.after   = speed_at(run, off >= 0 ? off : run.last());
            return v;
        }
        if (link == 2) {
            v.done  = true;
            v.after = speed_at(run, off);
            v.text  = words("Two walls, two short runs. %.0f ms on the second.", 1000.0f * stay);
            return v;
        }
        // On the way to the other wall. Coming back to the same one counts from the moment the body is there again
        const LessonTick& from = run.ticks[static_cast<size_t>(off)];
        const float* n = from.wall_normal;
        for (int i = off + 1; i <= run.last(); ++i) {
            const LessonTick& t = run.ticks[static_cast<size_t>(i)];
            const float gap = (t.feet.x - from.feet.x) * n[0] + (t.feet.y - from.feet.y) * n[1];
            const bool grabbed = (t.events & LE_WALL) != 0;
            if (grabbed && t.wall_normal[0] * n[0] + t.wall_normal[1] * n[1] < 0.8f) {
                wall = v.key_tick = i;
                break;
            }
            if (grabbed || (run.ms(i - off) > 120.0f && gap < 0.06f)) {
                const int seen = i + run.hz * 3 / 10;
                v.done    = run.last() >= seen; // the speed is gone a moment later
                v.mistake = LessonMistake::SameWall;
                v.text    = grabbed ? "Back on the same wall, lower than before." : "The same wall did not take you again.";
                v.tip     = "Go to the other wall. That one always takes you.";
                v.after   = speed_at(run, seen);
                return v;
            }
            if (t.events & LE_LAND) {
                v.done    = true;
                v.mistake = LessonMistake::NoWall;
                v.text    = "You landed before the other wall.";
                v.tip     = "Hold forward and keep looking along the walls.";
                v.after   = speed_at(run, i - 1);
                return v;
            }
        }
        if (wall == first) return v; // still in the air
    }
}

const LessonClip kWallChainClips[] = {
    {"Correct", "Short runs. Every wall jump adds speed, and the other wall takes you at once.", chain_right, LessonMistake::None},
    {"Incorrect: staying too long", "On a wall you run at about 9 m/s, slower than in the air. After 1.75 s it drops you, and you get no speed from it.", chain_long, LessonMistake::TooLong},
    {"Incorrect: the same wall again", "A wall you just left takes you back only lower than where you first touched it. You drop along it, and the speed is gone.", chain_same, LessonMistake::SameWall},
};

// ---------------------------------------------------------------- Slide Hop

constexpr float kHopWindowMs = 100.0f; // land_hop_sec, a number from the game

bool nearly_down(const LessonRun& run) {
    if (run.ticks.empty()) return false;
    const LessonTick& t = run.ticks.back();
    return run.find(LE_LAND, 1) >= 0 || (t.vel.z < 0.0f && t.feet.z < 1.2f);
}
void hop(const LessonRun& run, LessonInput& in, float jump_sec, bool crouch) {
    const float s = run.since(LE_LAND, 1);
    in.jump   = s > jump_sec && s < jump_sec + 0.12f;
    in.crouch = crouch && nearly_down(run) && s < jump_sec + 0.12f;
}
void hop_right(const LessonRun& run, LessonInput& in) { hop(run, in, 0.04f, true); }
void hop_late(const LessonRun& run, LessonInput& in) { hop(run, in, 0.6f, true); }
void hop_standing(const LessonRun& run, LessonInput& in) { hop(run, in, 0.06f, false); }

LessonVerdict judge_slide_hop(const LessonRun& run) {
    LessonVerdict v;
    const int land = run.find(LE_LAND, 1), air = run.find(LE_AIR_JUMP, 1);
    if (air >= 0 && (land < 0 || air < land)) {
        v.done    = run.since(LE_AIR_JUMP, 1) > 0.15f;
        v.mistake = LessonMistake::TooEarly;
        v.text    = "Jump came before the ground and spent your double jump.";
        v.tip     = "Wait until you touch the ground.";
        v.before  = speed_at(run, air - 1);
        v.after   = speed_at(run, air);
        return v;
    }
    if (land < 0) return v;
    v.key_tick = land;
    v.before   = speed_at(run, land - 1);
    const int   jump  = run.find(LE_JUMP, land);
    const float after = run.ms(jump - land);
    if (jump < 0 && run.since(LE_LAND, 1) < 1.2f) return v;
    v.done  = true;
    v.after = speed_at(run, jump >= 0 ? jump : run.last());
    const int slide = run.find(LE_SLIDE, land);
    if (slide < 0 || (jump >= 0 && slide > jump)) {
        v.mistake = LessonMistake::NoCrouch;
        v.text    = "You landed standing. Your feet brake hard.";
        v.tip     = "Hold crouch before you land.";
    } else if (jump < 0) {
        v.mistake = LessonMistake::NoJump;
        v.text    = "You slid, but did not jump.";
        v.tip     = "Jump as soon as you land.";
    } else if (after > kHopWindowMs) {
        v.mistake = LessonMistake::TooLate;
        v.text    = words("You jumped %.0f ms after landing. The slide used up speed.", after);
        v.tip     = "Jump as soon as you land.";
    } else {
        v.text = words("You landed in a slide and jumped after %.0f ms.", after);
    }
    return v;
}

const LessonClip kSlideHopClips[] = {
    {"Correct", "Crouch is down before you land, so you land in a slide. Jump right away, and nearly all your speed goes on.", hop_right, LessonMistake::None},
    {"Incorrect: jumping too late", "A slide gets slower all the time. The longer you wait, the less is left when you jump.", hop_late, LessonMistake::TooLate},
    {"Incorrect: landing without crouch", "Standing feet brake hard above running speed. Even a quick jump loses a lot.", hop_standing, LessonMistake::NoCrouch},
};

// ---------------------------------------------------------------- Edge Boost

constexpr float kEdgeWindowMs = 200.0f; // wall_coyote_sec, a number from the game
constexpr float kWallEndY     = 172.0f; // of the Pilot Yard's walls

void edge_right(const LessonRun& run, LessonInput& in) {
    const float s = run.since(LE_WALL_LOST);
    in.jump = in.crouch = s > 0.05f && s < 0.18f;
}
void edge_early(const LessonRun& run, LessonInput& in) {
    in.jump = in.crouch = run.since(LE_WALL) > 0.05f && run.ticks.back().feet.y > kWallEndY - 1.4f && !(run.since(LE_WALL_JUMP) > 0.12f);
}
void edge_late(const LessonRun& run, LessonInput& in) {
    const float s = run.since(LE_WALL_LOST);
    in.jump = in.crouch = s > 0.28f && s < 0.4f;
}
void edge_crouch_first(const LessonRun& run, LessonInput& in) {
    const float lost = run.since(LE_WALL_LOST);
    in.crouch = run.since(LE_WALL) > 0.05f && run.ticks.back().feet.y > kWallEndY - 0.4f && lost < 0.2f;
    in.jump   = lost > 0.05f && lost < 0.2f;
}

LessonVerdict judge_edge_boost(const LessonRun& run) {
    LessonVerdict v;
    const int wall = run.find(LE_WALL);
    const auto out = [&](int tick) { // away from the wall: along it the end of the wall takes some speed, so the sum says little
        const LessonTick& t = run.ticks[static_cast<size_t>(tick)];
        const float* n = run.ticks[static_cast<size_t>(wall)].wall_normal;
        return t.vel.x * n[0] + t.vel.y * n[1];
    };
    const int land = run.find(LE_LAND, 1);
    if (wall < 0) {
        v.done = land >= 0 || run.length_sec() > 2.5f;
        if (!v.done) return v;
        v.mistake = LessonMistake::NoWall;
        v.text    = "You did not reach the wall.";
        v.tip     = "Keep looking along the wall and hold forward. You drift into it.";
                return v;
    }
    const int off = run.find(LE_WALL_JUMP | LE_WALL_LOST, wall);
    if (off < 0) return v;
    const LessonTick& at = run.ticks[static_cast<size_t>(off)];
    if (at.events & LE_WALL_JUMP) { // where the end would have been, at this speed
        const float early = (kWallEndY - at.feet.y) / std::max(1.0f, at.vel.y);
        v.done     = true;
        v.key_tick = off + static_cast<int>(early * static_cast<float>(run.hz));
        v.after    = out(off);
        v.mistake  = LessonMistake::TooEarly;
        v.text     = words("You jumped %.0f ms before the end of the wall: a normal wall jump.", 1000.0f * early);
        v.tip      = "Let the wall run out, then jump.";
        return v;
    }
    v.key_tick     = off;
    const int jump = run.find(LE_WALL_JUMP | LE_AIR_JUMP, off);
    if (jump < 0 && land < 0 && run.since(LE_WALL_LOST, wall) < 1.0f) return v;
    v.done        = true;
    v.after       = out(jump >= 0 ? jump : run.last());
    const float s = run.ms(jump - off);
    if (at.feet.y < kWallEndY - 0.6f) {
        v.mistake = at.down[1] ? LessonMistake::CrouchFirst : LessonMistake::NoWall;
        v.text    = "You let go of the wall before its end.";
        v.tip     = at.down[1] ? "Keep off crouch while you run." : "Look along the wall and hold only forward.";
    } else if (jump < 0) {
        v.mistake = LessonMistake::NoJump;
        v.text    = "No jump after the end of the wall.";
        v.tip     = "Jump as soon as the wall runs out.";
    } else if (run.ticks[static_cast<size_t>(jump)].events & LE_WALL_JUMP) {
        v.text = words("%.0f ms after the end of the wall. You kept the shove.", s);
    } else if (at.down[1]) {
        v.mistake = LessonMistake::CrouchFirst;
        v.text    = "Crouch was down at the end of the wall. That jump was your double jump.";
        v.tip     = "Never crouch before the jump. Together is fine.";
    } else {
        v.mistake = LessonMistake::TooLate;
        v.text    = words("%.0f ms after the end of the wall. That jump was your double jump.", s);
        v.tip     = "Jump sooner after the wall runs out.";
    }
    return v;
}

const LessonClip kEdgeBoostClips[] = {
    {"Correct", "At its end the wall shoves you off, and a jump right after adds a whole wall jump to it. Jump alone does the same.", edge_right, LessonMistake::None},
    {"Incorrect: too early", "The wall is still beside you, so this is a normal wall jump. You never get the shove.", edge_early, LessonMistake::TooEarly},
    {"Incorrect: too late", "After 200 ms the wall no longer counts. The jump spends your double jump.", edge_late, LessonMistake::TooLate},
    {"Incorrect: crouch before jump", "With crouch down you let go of the wall for good, so the jump spends your double jump.", edge_crouch_first, LessonMistake::CrouchFirst},
};

// ---------------------------------------------------------------- Grapple Slingshot

constexpr float kSlingWindowMs = 150.0f; // either side of passing under the bar. Our estimate: past it the speed drops fast
constexpr Vec3  kSlingBar{134.0f, 127.6f, 12.0f}; // the first bar of the Pilot Yard's grapple line, its near side

void sling(const LessonRun& run, LessonInput& in, bool look_ahead, float let_go_y) {
    if (run.ticks.empty()) return;
    const LessonTick& t = run.ticks.back();
    const Vec3  to = kSlingBar - t.feet - Vec3{0.0f, 0.0f, t.eye_h};
    const float hooked = run.since(LE_HOOK), sec = run.length_sec();
    in.pitch = std::atan2(to.z, std::max(0.1f, std::hypot(to.x, to.y)));
    if (look_ahead && hooked > 0.05f) in.pitch *= std::max(0.0f, 1.0f - (hooked - 0.05f) / 0.3f);
    if (!t.rope && hooked > 0.0f) in.pitch = look_ahead ? 0.0f : 0.4f;
    in.grapple = (sec > 0.25f && sec < 0.35f) || (hooked > 0.0f && t.feet.y > let_go_y && t.feet.y < let_go_y + 1.2f);
}
void sling_right(const LessonRun& run, LessonInput& in) { sling(run, in, true, 127.6f); }
void sling_straight(const LessonRun& run, LessonInput& in) { sling(run, in, false, 1e6f); }
void sling_late(const LessonRun& run, LessonInput& in) { sling(run, in, true, 132.6f); }

LessonVerdict judge_slingshot(const LessonRun& run) {
    LessonVerdict v;
    const int hook = run.find(LE_HOOK), land = run.find(LE_LAND, 1);
    if (hook < 0 || run.ticks[static_cast<size_t>(hook)].hook.z < 8.0f) {
        v.done = land >= 0 || hook >= 0;
        if (!v.done) return v;
        v.mistake = LessonMistake::NoHook;
        v.text    = hook >= 0 ? "That hook is too low to swing on." : "You landed without a hook.";
        v.tip     = "Aim at the bar above you and press Grapple in the air.";
        v.before  = v.after = speed_at(run, run.last() - 1);
        return v;
    }
    v.before = speed_at(run, hook);
    // Passing under the hook: from here on the rope pulls back
    const Vec3 at = run.ticks[static_cast<size_t>(hook)].hook;
    const auto ahead = [&](int i) { // seconds to go, at the speed of this tick
        const LessonTick& t = run.ticks[static_cast<size_t>(i)];
        return ((at.x - t.feet.x) * t.vel.x + (at.y - t.feet.y) * t.vel.y) / std::max(1.0f, t.speed() * t.speed());
    };
    const int off  = run.find(LE_UNHOOK, hook);
    const int last = off >= 0 ? off : run.last();
    int under = hook;
    while (under < last && ahead(under) > 0.0f) ++under;
    const bool passed = ahead(under) <= 0.0f;
    if (passed) v.key_tick = under;
    if (off < 0) {
        v.after = speed_at(run, last);
        return v;
    }
    v.done  = true;
    v.after = speed_at(run, off);
    if (!passed) v.key_tick = off + static_cast<int>(ahead(off) * static_cast<float>(run.hz));
    const float ms   = run.ms(off - v.key_tick);
    const bool  self = (run.ticks[static_cast<size_t>(off)].events & (LE_GRAPPLE_KEY | LE_CROUCH_KEY)) == 0;
    if (self && !passed) {
        v.mistake = LessonMistake::StraightIn;
        v.text    = "The rope pulled you straight up to the hook.";
        v.tip     = "Look level ahead once it holds, so you swing under it.";
    } else if (ms < -kSlingWindowMs) {
        v.mistake = LessonMistake::TooEarly;
        v.text    = words("You let go %.0f ms before the bar.", -ms);
        v.tip     = "Stay on the rope until you pass under the bar.";
    } else if (self || ms > kSlingWindowMs) {
        v.mistake = LessonMistake::TooLate;
        v.text    = self ? "The rope swung you up and let go by itself." : words("You let go %.0f ms after the bar.", ms);
        v.tip     = "Let go as you pass under the bar. After it the rope pulls you back.";
    } else {
        v.text = words(ms < 0.0f ? "You let go %.0f ms before the bar." : "You let go %.0f ms after the bar.", std::fabs(ms));
    }
    return v;
}

const LessonClip kSlingshotClips[] = {
    {"Correct", "Hook the bar, look level ahead so you swing under it, and let go as you pass it. That is where you are fastest.", sling_right, LessonMistake::None},
    {"Incorrect: looking at the hook", "You swing the way you look. Looking at the hook takes you straight up to the bar, and there you stop.", sling_straight, LessonMistake::StraightIn},
    {"Incorrect: letting go too late", "Past the bar the rope pulls back. Every moment costs speed.", sling_late, LessonMistake::TooLate},
};

} // namespace

const MovementLesson kCrouchKickLesson = {
    "crouch-kick", "Crouch Kick",
    "Leave a wall faster than any normal wall jump, the moment you touch it.",
    "Press crouch and jump together as you touch the wall.",
    QM_PRESET_TITANFALL2, false,
    {119.85f, 120.0f, 0.0f}, {2.5f, 12.0f, 0.0f}, 0.0f, 0.0f, // beside the first wall of the Pilot Yard, outside
    {-3.9f, -3.0f, 1.2f}, false,
    kCrouchKickClips, 5, judge_crouch_kick,
    0b11, "Wall", "at the wall", "after", {0.0f, 25.0f}, {-60.0f, 140.0f},
    "The 25 ms window is our estimate, not a number from the game.",
};

const MovementLesson kWallChainLesson = {
    "wall-chain", "Wall Run Chain",
    "Go from wall to wall and keep your speed without touching the ground.",
    "Touch a wall, jump off it soon, and touch the other wall.",
    QM_PRESET_TITANFALL2, false,
    {123.8f, 114.0f, 0.0f}, {3.0f, 9.0f, 0.0f}, 0.0f, 0.0f, // between the two long walls of the Pilot Yard
    {0.0f, -6.5f, 2.2f}, true,
    kWallChainClips, 3, judge_wall_chain,
    0b01, "Wall", "at the first wall", "after", {0.0f, 1000.0f * kChainStay}, {-300.0f, 1000.0f},
    "Under 500 ms on each wall is our advice, not a rule of the game.",
};

const MovementLesson kSlideHopLesson = {
    "slide-hop", "Slide Hop",
    "Touch the ground at high speed and keep going just as fast.",
    "Hold crouch before you land, then jump as soon as you touch the ground.",
    QM_PRESET_TITANFALL2, false,
    {117.5f, 113.0f, 0.0f}, {0.0f, 12.0f, 0.0f}, 0.0f, 0.0f, // the open strip beside the walls of the Pilot Yard
    {-3.6f, -3.6f, 1.2f}, false,
    kSlideHopClips, 3, judge_slide_hop,
    0b11, "Ground", "before landing", "after", {0.0f, kHopWindowMs}, {-450.0f, 700.0f},
    "The 100 ms window is the game's. Such a quick jump is a little lower.",
};

const MovementLesson kEdgeBoostLesson = {
    "edge-boost", "Edge Boost",
    "Get off the end of a wall harder than with a normal wall jump, to reach something far to the side.",
    "Run off the end of the wall, then press jump and crouch together.",
    QM_PRESET_TITANFALL2, false,
    {119.85f, 158.0f, 0.0f}, {2.5f, 12.0f, 0.0f}, 0.0f, 0.0f, // outside the first wall of the Pilot Yard, near its end
    {-3.9f, -3.0f, 1.2f}, false,
    kEdgeBoostClips, 4, judge_edge_boost,
    0b11, "Wall ends", "on the wall", "away from the wall", {0.0f, kEdgeWindowMs}, {-250.0f, 450.0f},
    "The 200 ms window is the game's.",
};

const MovementLesson kSlingshotLesson = {
    "slingshot", "Grapple Slingshot",
    "Turn a grapple into speed: swing under the hook and fly on.",
    "Jump, hook the bar, look level ahead, and press Grapple again as you pass under it.",
    QM_PRESET_TITANFALL2, true,
    {134.0f, 104.0f, 0.0f}, {0.0f, 6.6f, 0.0f}, 0.0f, 0.36f, // before the grapple line of the Pilot Yard
    {6.5f, -3.0f, 1.5f}, false,
    kSlingshotClips, 3, judge_slingshot,
    0b100, "Bar", "on hooking", "after", {-kSlingWindowMs, kSlingWindowMs}, {-450.0f, 450.0f},
    "The 150 ms either way are our estimate. Letting go always costs some speed, so be fast first. Crouch lets go too.",
};

} // namespace sb
