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
    float tap = .3f, lift = 13, keep = .85f, cooldown = 1.5f, breakAngle = 100;
};

struct Control {
    const char *group, *key, *label, *help;
    float Settings::*field;
    float low, high;
};
#define WEB_FIELD(group, field, label, help, lo, hi) \
    {group, "web_" #field, label, help, &Settings::field, lo, hi}
inline constexpr Control controls[] = {
    WEB_FIELD("Targeting", range, "Reach (m)", "Longest direct shot.", 8, 100),
    WEB_FIELD("Targeting", assistRange, "Assist reach (m)", "Distance for nearby off-axis surfaces.", 0, 100),
    WEB_FIELD("Targeting", inner, "Inner radius (m)", "First ring of fallback rays at assist reach.", 0, 10),
    WEB_FIELD("Targeting", outer, "Outer radius (m)", "Second ring. Zero disables it.", 0, 15),
    WEB_FIELD("Targeting", near, "Minimum range (m)", "Reject hits closer than this.", 0, 7),
    WEB_FIELD("Web geometry", shortest, "Minimum length (m)", "Reeling stops at this length.", 1, 15),
    WEB_FIELD("Web geometry", longest, "Maximum length (m)", "Detach beyond this distance.", 16, 150),
    WEB_FIELD("Web geometry", clearance, "Clearance (m)", "Target feet height above the street at the bottom.", 0, 10),
    WEB_FIELD("Web geometry", offset, "Wall gap (m)", "Move the pivot away from the wall.", 0, 5),
    WEB_FIELD("Web geometry", centering, "Centering", "Reduce sideways pull toward buildings.", 0, 1),
    WEB_FIELD("Acceleration", pull, "Pull (m/s^2)", "Maximum radial acceleration.", 5, 250),
    WEB_FIELD("Acceleration", slack, "Slack take-up (m/s)", "Initial shortening to reach clearance.", 0, 25),
    WEB_FIELD("Acceleration", climb, "Climb (m/s)", "Continuous shortening after take-up.", 0, 8),
    WEB_FIELD("Acceleration", gravity, "Gravity (m/s^2)", "Downward acceleration in flight.", 1, 45),
    WEB_FIELD("Acceleration", launch, "Launch (m/s)", "Minimum upward speed on grounded casts.", 0, 18),
    WEB_FIELD("Speed and steering", speed, "Cruise (m/s)", "Horizontal speed cap without forward input.", 3, 60),
    WEB_FIELD("Speed and steering", extra, "Boost (m/s)", "Additional cap with forward input.", 0, 30),
    WEB_FIELD("Speed and steering", driveLimit, "Drive cutoff (m/s)", "Stop pumping above this forward speed.", 0, 80),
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
    WEB_FIELD("Landing", skidSteer, "Skid steering (m/s^2)", "Turn during a fast landing.", 0, 30),
    WEB_FIELD("Release", tap, "Tap window (s)", "Shorter holds give a vertical boost.", 0, .8f),
    WEB_FIELD("Release", lift, "Tap lift (m/s)", "Minimum ascent speed after a tap.", 0, 30),
    WEB_FIELD("Release", keep, "Carry", "Fraction of swing speed carried forward.", 0, 1),
    WEB_FIELD("Release", cooldown, "Shot interval (s)", "Time between successful casts.", 0, 5),
    WEB_FIELD("Release", breakAngle, "Break angle (deg)", "Release past this angle from hanging straight down.", 60, 180)
};
#undef WEB_FIELD

// Z-up metres. The host supplies vector arithmetic, length, dot and collision response.
template<class V> struct Flight {
    V velocity{}, anchor{}, pivot{};
    float remaining = 0, elapsed = 0, radius = 0;
    bool attached = false, held = false;
    int orbitSign = 0;

    void cast(const Settings& p, V feet, V hit, V normal, V right, bool grounded) {
        anchor = hit;
        pivot = hit + normal * p.offset;
        pivot = pivot - right * std::clamp(dot(pivot - feet, right) * p.centering, -14.f, 14.f);
        radius = std::clamp(length(pivot - feet), p.shortest, p.longest);
        if (grounded) velocity.z = std::max(velocity.z, p.launch);
        attached = true;
        orbitSign = 0;
        elapsed = 0;
        remaining = p.cooldown;
    }

    void step(const Settings& p, float dt, V feet, V forward, V right,
              float x, float y, bool down, bool jump, bool floor) {
        remaining = std::max(0.f, remaining - dt);
        held = down;
        const V delta = pivot - feet;
        const float distance = length(delta);
        const V inward = delta / std::max(.001f, distance);
        if (attached && (!down || distance > p.longest ||
                         inward.z < std::cos(p.breakAngle * .017453293f))) {
            attached = false;
            if (!down && elapsed + .00001f < p.tap) velocity.z = std::max(velocity.z, p.lift);
            else {
                const float carry = length(velocity) * p.keep;
                velocity = velocity + forward * std::max(0.f, carry - dot(velocity, forward));
            }
        }
        const float scale = std::max(1.f, std::hypot(x,y));
        x /= scale;
        y /= scale;
        const V wish = forward * y + right * x;
        if (!attached && floor && velocity.z <= .1f) {
            if (std::hypot(velocity.x,velocity.y) > p.skidEnd) {
                velocity = velocity * std::exp(-p.skidDrag * dt) + wish * (p.skidSteer * dt);
                velocity.z = jump ? p.skidJump : 0.f;
                return;
            }
            velocity = wish * 6.f;
            velocity.z = jump ? 6.f : 0.f;
            return;
        }
        velocity.z -= p.gravity * dt;
        if (attached) {
            elapsed += dt;
            const float drag = std::hypot(x,y) > .1f ? p.activeDrag : p.idleDrag;
            // Preserve the first arc before allowing the swing to settle.
            if (elapsed > .75f) velocity = velocity * std::exp(-drag * dt);
            V driveDir = forward;
            const V tangent{inward.y, -inward.x, 0};
            if (elapsed > 1 && std::abs(x) > .3f) orbitSign = x > 0 ? 1 : -1;
            if (orbitSign && y > .1f && length(tangent) > .05f && p.orbit > 0) {
                driveDir = tangent * (float(orbitSign) / length(tangent));
                const float angle = p.orbit * .017453293f;
                const float target = std::sin(angle) * std::sqrt(p.gravity * radius / std::cos(angle));
                if (dot(velocity,driveDir) >= target) y = 0;
            }
            const float push = y < 0 ? p.brake : dot(velocity,driveDir) < p.driveLimit ? p.drive : 0;
            velocity = velocity + (driveDir * (push*y) + right * (p.turn*x)) * dt;
            const float reel = radius > pivot.z - p.clearance ? p.slack : p.climb;
            radius = std::max(p.shortest, radius - reel * dt);
            // Unilateral constraint with a bounded correction speed. Never push outward.
            const float desired = std::min(24.5f, (distance - radius) * 12.f);
            velocity = velocity + inward * std::clamp(desired - dot(velocity,inward), 0.f, p.pull*dt);
        } else {
            velocity = velocity + wish * (p.air * dt);
        }
        const float cap = p.speed + p.extra * std::max(0.f,y);
        const float limit = cap / std::max(cap, std::hypot(velocity.x,velocity.y));
        velocity.x *= limit;
        velocity.y *= limit;
    }
};
} // namespace webs
