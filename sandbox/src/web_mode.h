#pragma once
#include "../../mods/web-swing-inbox/core/web_swing.h"
#include "physics_world.h"

namespace sb {
struct WebMode {
    bool active = false, chase = false;
    webs::Settings settings;
    webs::Flight<Vec3> flight;
    RaycastHit target;
    Vec3 feet{}, return_feet{};
    float return_yaw = 0, return_pitch = 0;

    void reset_settings() { settings = {}; }

    void reset(PhysicsWorld& world, Vec3 spawn) {
        world.teleport_player(spawn);
        feet = world.query_character_state().feet_pos;
        flight = {};
        target = {};
    }

    template<class World>
    RaycastHit aim(const World& world, CameraBasis b) const {
        const Vec3 origin = feet + Vec3{0,0,1.62f};
        const auto probe = [&](Vec3 dir, float reach) {
            auto h = world.raycast_world(origin, dir, reach);
            return h.hit && h.distance >= settings.near && h.distance <= settings.longest &&
                   h.normal.z < .7f && h.point.z > feet.z ? h : RaycastHit{};
        };
        auto hit = probe(b.forward, settings.range);
        const float reach = std::min(settings.assistRange, settings.range);
        if (hit.hit || reach <= settings.near) return hit;
        for (float radius : {settings.inner, settings.outer}) {
            if (radius <= 0) continue;
            for (int i = 0; i < 8; ++i) {
                const float a = i * kPi / 4;
                auto dir = b.forward * reach + (b.up * std::cos(a) + b.right * std::sin(a)) * radius;
                hit = probe(normalize(dir), reach);
                if (hit.hit) return hit;
            }
        }
        return {};
    }

    template<class World>
    void step(World& world, float dt, CameraBasis b, float x, float y, bool fire, bool jump) {
        target = aim(world,b);
        bool floor = world.query_character_state().on_ground;
        if (fire && !flight.held && flight.remaining <= .00001f && target.hit)
            flight.cast(settings, feet, target.point, target.normal, b.right, floor);
        const int count = std::max(1, int(std::ceil(dt * 120.f)));
        const float h = dt / count;
        const Vec3 forward{-b.right.y,b.right.x,0};
        for (int i = 0; i < count && h > 0; ++i) {
            flight.step(settings,h,feet,forward,b.right,x,y,fire,jump && i == 0,floor);
            const bool air = !floor || flight.velocity.z > .1f || flight.attached;
            const auto moved = world.step_character(flight.velocity,h,false,air,air);
            feet = moved.feet_pos;
            flight.velocity = moved.velocity;
            floor = moved.on_ground;
            if (floor && flight.velocity.z < 0) flight.velocity.z = 0;
        }
    }
};
} // namespace sb
