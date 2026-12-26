#pragma once
#include <algorithm>
#include <cmath>

namespace webs {

struct Settings {
    float range = 48, assistRange = 35, inner = 3, outer = 6, near = 4;
    float shortest = 5, longest = 80, clearance = 2.2f, offset = 2, centering = .65f;
    float pull = 110, slack = 5, climb = 1.5f, gravity = 18, launch = 6;
    float speed = 21, extra = 6, driveLimit = 30, drive = 22, brake = 22, turn = 30;
    float idleDrag = 1.5f, activeDrag = .25f, orbit = 60, air = 22;
    float skidEnd = 6.4f, skidDrag = 2, skidJump = 5, skidSteer = 8;
    float tap = .3f, lift = 13, keep = .85f, cooldown = 1.5f;
    float nearAim = 6;
    float high = 1.8f;
    float sideMax = 14;
    float reel = 24.5f;
    float reelLen = 40;
    float down = 0.5f;
    float startSpeed = 5;
    float jumpMax = 15;
    float jumpLen = 60;
    float jumpGround = 2;
    float inputFull = 12;
    float inputMin = 0.1f;
    float tow = 7.5f;
    float towPull = 70;
    float towOver = 6;
    float carReel = 16;
    float carMax = 16;
    float carFriction = 0.2f;
    float rotMax = 6;
    float rotRamp = 0.75f;
    float rotAir = 2;
    float again = 0.2f;
    float slow = 4;
    float slowTick = 0.2f;
};

struct Control {
    const char *group, *key, *label, *help;
    float Settings::*field;
    float low, high;
};
#define WEB_FIELD(group, field, label, help, lo, hi) \
    {group, "web_" #field, label, help, &Settings::field, lo, hi}
inline constexpr Control controls[] = {
    WEB_FIELD("Targeting", high, "Height boost", "Reach multiplier at 30 m above ground.", 1, 3),
    WEB_FIELD("Targeting", nearAim, "Wall minimum (m)", "Reject closer static targets.", 0, 15),
    WEB_FIELD("Targeting", range, "Reach (m)", "Base reach before the height multiplier.", 8, 100),
    WEB_FIELD("Targeting", assistRange, "Assist reach (m)", "Base reach for the inner ring.", 0, 100),
    WEB_FIELD("Targeting", inner, "Inner radius (m)", "First ring of fallback rays at assist reach.", 0, 10),
    WEB_FIELD("Targeting", outer, "Outer radius (m)", "Second ring. Zero aims along the center ray.", 0, 15),
    WEB_FIELD("Targeting", near, "Vehicle minimum (m)", "Minimum distance to a vehicle.", 0, 7),
    WEB_FIELD("Web geometry", reelLen, "Reel reference (m)", "Length at curve input one.", 5, 100),
    WEB_FIELD("Web geometry", reel, "Reel speed (m/s)", "Scaled by the source reel curve.", 0, 55),
    WEB_FIELD("Web geometry", sideMax, "Lateral limit (m)", "Maximum anchor centering offset.", 0, 35),
    WEB_FIELD("Web geometry", shortest, "Reel minimum (m)", "Reeling stops at this length.", 1, 15),
    WEB_FIELD("Web geometry", longest, "Maximum length (m)", "Detach beyond this distance.", 16, 150),
    WEB_FIELD("Web geometry", clearance, "Clearance (m)", "Target feet height above the street at the bottom.", 0, 10),
    WEB_FIELD("Web geometry", offset, "Wall gap (m)", "Move the pivot away from the wall.", 0, 5),
    WEB_FIELD("Web geometry", centering, "Centering", "Reduce sideways pull toward buildings.", 0, 1),
    WEB_FIELD("Acceleration", jumpGround, "Height penalty", "Reduce lift above ground.", 0, 6),
    WEB_FIELD("Acceleration", jumpLen, "Jump reference (m)", "Distance for full launch.", 5, 100),
    WEB_FIELD("Acceleration", jumpMax, "Maximum jump (m/s)", "Upper bound of distance-based cast lift.", 0, 35),
    WEB_FIELD("Acceleration", startSpeed, "Attach speed (m/s)", "Impulse toward the physical anchor.", 0, 20),
    WEB_FIELD("Acceleration", down, "Extra gravity (m/s^2)", "Additional downward acceleration on the web.", 0, 12),
    WEB_FIELD("Acceleration", pull, "Pull (m/s^2)", "Maximum radial acceleration.", 5, 250),
    WEB_FIELD("Acceleration", slack, "Slack take-up (m/s)", "Maximum slack removed each second.", 0, 25),
    WEB_FIELD("Acceleration", climb, "Climb (m/s)", "Minimum reel speed until the swing settles.", 0, 8),
    WEB_FIELD("Acceleration", gravity, "Gravity (m/s^2)", "Downward acceleration in flight.", 1, 45),
    WEB_FIELD("Acceleration", launch, "Launch (m/s)", "First cast lift floor when jump exceeds current ascent.", 0, 18),
    WEB_FIELD("Speed and steering", inputMin, "Minimum response", "Air and skid input at rest.", 0, 1),
    WEB_FIELD("Speed and steering", inputFull, "Full input (m/s)", "Air and skid response reaches full strength.", 1, 40),
    WEB_FIELD("Speed and steering", speed, "Cruise (m/s)", "Base horizontal speed limit before boost or towing.", 3, 60),
    WEB_FIELD("Speed and steering", extra, "Boost (m/s)", "Additional cap with forward input.", 0, 30),
    WEB_FIELD("Speed and steering", driveLimit, "Drive cutoff (m/s)", "Forward acceleration tapers with total speed.", 0, 80),
    WEB_FIELD("Speed and steering", drive, "Forward (m/s^2)", "Pump the swing.", 0, 80),
    WEB_FIELD("Speed and steering", brake, "Reverse (m/s^2)", "Brake and turn back.", 0, 80),
    WEB_FIELD("Speed and steering", turn, "Side (m/s^2)", "Bend the arc with lateral input.", 0, 80),
    WEB_FIELD("Speed and steering", idleDrag, "Idle drag (1/s)", "Decay toward hanging with no input.", 0, 5),
    WEB_FIELD("Speed and steering", activeDrag, "Steering drag (1/s)", "Velocity decay while steering.", 0, 5),
    WEB_FIELD("Speed and steering", orbit, "Orbit angle (deg)", "Target lean when circling after a sway.", 0, 85),
    WEB_FIELD("Speed and steering", air, "Air control (m/s^2)", "Steer after release.", 0, 60),
    WEB_FIELD("Landing", skidEnd, "Skid threshold (m/s)", "Return to walking below this speed.", 6, 20),
    WEB_FIELD("Landing", skidDrag, "Skid drag (1/s)", "Slow down on landing.", .1f, 6),
    WEB_FIELD("Landing", skidJump, "Skid jump (m/s)", "Launch upward while sliding.", 1, 15),
    WEB_FIELD("Landing", skidSteer, "Skid steering (m/s^2)", "Turn during a fast landing.", .01f, 30),
    WEB_FIELD("Release", slowTick, "Stall interval (s)", "Time between ground speed checks.", 0.02f, 1),
    WEB_FIELD("Release", slow, "Stall threshold (m/s)", "Release after three slow ground checks.", 0, 12),
    WEB_FIELD("Release", again, "Reattach delay (s)", "Minimum delay after detachment.", 0, 1),
    WEB_FIELD("Release", tap, "Tap window (s)", "Shorter holds give a vertical boost.", 0, .8f),
    WEB_FIELD("Release", lift, "Tap lift (m/s)", "Minimum ascent speed after a tap.", 0, 30),
    WEB_FIELD("Release", keep, "Carry", "Fraction of swing speed carried forward.", 0, 1),
    WEB_FIELD("Release", cooldown, "Shot interval (s)", "Time between successful casts.", 0, 5),
    WEB_FIELD("Towing", carFriction, "Tow friction (1/s)", "Horizontal damping during tow.", 0, 3),
    WEB_FIELD("Towing", carMax, "Tow speed (m/s)", "Lower bound of the tow speed limit.", 1, 50),
    WEB_FIELD("Towing", carReel, "Tow reel (m/s)", "Close the gap using the reel curve.", 0, 50),
    WEB_FIELD("Towing", towOver, "Catch-up (m/s)", "Allowed speed above vehicle speed.", 0, 30),
    WEB_FIELD("Towing", towPull, "Tow pull (m/s^2)", "Maximum acceleration toward the vehicle.", 1, 200),
    WEB_FIELD("Towing", tow, "Tow length (m)", "Distance to trail the vehicle.", 2, 30),
    WEB_FIELD("Rotation", rotAir, "Air rotation (rad/s)", "Return upright after release.", 0.1f, 12),
    WEB_FIELD("Rotation", rotRamp, "Ramp (s)", "Blend into the hanging orientation.", 0.01f, 2),
    WEB_FIELD("Rotation", rotMax, "Swing rotation (rad/s)", "Maximum body rotation toward the web.", 0.1f, 15),
};
#undef WEB_FIELD

} // namespace webs
