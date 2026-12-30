// What the grapple can catch: the world, and in the range and the duel also the dummies, the bot, the armoured targets and the
// moving boxes. The rope itself is in mods/grapple.

#include "sandbox_app.h"

#include <algorithm>
#include <cmath>

namespace sb {

namespace {

// Negative IDs belong to range boxes. Each bot, dummy and armour life has a positive ID.
constexpr float kAssist = 0.14f;    // scenery assist for thin poles

void put(float out[3], Vec3 v) { out[0] = v.x, out[1] = v.y, out[2] = v.z; }

} // namespace

// The nearest of the world and everything that can be held. user: the SandboxApp
int SandboxApp::grapple_ray(const float from[3], const float dir[3], float max_dist, gr_raycast_hit_t* out, void* user) {
    const auto* app = static_cast<const SandboxApp*>(user);
    if (!app || !out) return 0;
    const Vec3 o{from[0], from[1], from[2]}, d{dir[0], dir[1], dir[2]};
    // On the rope no aim assist: one lying close to a wall must not count as blocked
    const bool exact = app->active_gr_params().solver == GR_SOLVER_REEL && gr_is_attached(&app->gr_state) != 0;
    RaycastHit h = app->physics.raycast_world(o, d, max_dist);

    int  target = 0;

    if (app->grapple_takes_targets() && (!gr_is_attached(&app->gr_state) || app->gr_state.target_id)) {
        float near = h.hit ? h.distance : max_dist;
        const auto take = [&](int id, float distance) {
            if (distance >= 0.0f && distance <= near && (!h.hit || distance < h.distance)) {
                target = id;
                near = distance;
            }
        };
        // Only real body hits count. Expanding a box can put its front on our side of a wall.
        if (app->shot_mode() == 2) {
            const DummyHit b = app->duel.raycast_bot(o, d, near);
            if (b.hit) take(app->duel.bot_life(), b.distance);
        } else {
            int index = -1;
            const DummyHit b = app->dummies.raycast(o, d, near, &index, 0.0f);
            if (b.hit && index >= 0) take(app->dummies.dummies[static_cast<size_t>(index)].life(), b.distance);
            int plate = 0;
            const float at_armour = app->blasts.armour.raycast(o, d, near, &plate);
            take(app->blasts.armour.each[static_cast<size_t>(plate)].life(), at_armour);
            for (const RangeTarget& t : app->gym.targets) {
                float at = 0.0f;
                if (!t.hidden && ray_yaw_box_intersect(o, d, near, t.current_pos, t.half_extents, 0.0f, at))
                    take(-t.id, at);
            }
        }
        if (target) {
            const Vec3 point = o + d * near;
            out->hit = 1;
            out->target_id = target;
            put(out->point, point);
            put(out->normal, d * -1.0f);
            out->distance_m = near;
            return 1;
        }
    }

    if (!h.hit && !exact) {
        // Thin-pole / overhead-beam assist: 4-ray diamond
        const Vec3 world_up = (std::fabs(d.z) < 0.95f) ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{1.0f, 0.0f, 0.0f};
        const Vec3 right = normalize(cross(d, world_up));
        const Vec3 up    = normalize(cross(right, d));
        const Vec3 offsets[4] = {right * kAssist, right * (-kAssist), up * kAssist, up * (-kAssist)};
        float best_dist = max_dist + 1.0f;
        for (const Vec3& off : offsets) {
            const RaycastHit cand = app->physics.raycast_world(o + off, d, max_dist);
            if (cand.hit && cand.distance < best_dist) {
                best_dist = cand.distance;
                h = cand;
            }
        }
    }
    out->hit = h.hit ? 1 : 0;
    out->target_id = 0;
    if (!h.hit) return 0;
    put(out->point, h.point);
    put(out->normal, h.normal);
    out->distance_m = h.distance;
    return 1;
}

// Where the target with this number is now. 0: gone, dead, switched off, or back as another one
int SandboxApp::grapple_target_pose(int id, gr_target_t* out, void* user) {
    const auto* app = static_cast<const SandboxApp*>(user);
    if (!app || !out || !app->grapple_takes_targets()) return 0;
    if (app->shot_mode() == 2) {
        if (id != app->duel.bot_life() || !app->duel.bot_alive()) return 0;
        put(out->pos, app->duel.bot_feet_pos());
        put(out->vel, app->duel.bot_velocity());
        out->yaw_rad = app->duel.bot_yaw_rad();
        out->light = 1;
        out->on_ground = app->duel.bot_on_ground() ? 1 : 0;
        return 1;
    }
    for (const StrafeDummy& d : app->dummies.dummies) {
        if (d.life() != id) continue;
        if (!d.active()) return 0;
        put(out->pos, d.feet_pos());
        put(out->vel, d.drift());
        out->yaw_rad = d.yaw_rad();
        out->light = 1;
        out->on_ground = d.on_floor() ? 1 : 0;
        return 1;
    }
    for (int i = 0; i < ArmourTargets::kCount; ++i) {
        if (id != app->blasts.armour.each[static_cast<size_t>(i)].life()) continue;
        if (!app->blasts.armour.standing(i)) return 0;
        const ArmourTarget& armour = app->blasts.armour.each[static_cast<size_t>(i)];
        put(out->pos, armour.feet());
        put(out->vel, armour.velocity());
        out->yaw_rad = armour.yaw();
        return 1;
    }
    for (const RangeTarget& t : app->gym.targets) {
        if (-t.id != id) continue;
        if (t.hidden) return 0;
        put(out->pos, t.current_pos);
        if (t.moving) {
            const float phase = static_cast<float>(app->sim_time_sec) * t.move_speed + t.move_phase;
            put(out->vel, t.move_axis * (t.move_amplitude * t.move_speed * std::cos(phase)));
        }
        return 1;
    }
    return 0;
}

// Hands the rope's pull to the target it holds. No damage and no statistics
void SandboxApp::pull_grapple_target() {
    if (!gr_state.target_moved) return;
    const Vec3 v{gr_state.target_vel[0], gr_state.target_vel[1], gr_state.target_vel[2]};
    if (shot_mode() == 2) {
        if (gr_state.target_id == duel.bot_life()) duel.reel_bot(v);
        return;
    }
    for (StrafeDummy& d : dummies.dummies) {
        if (d.life() == gr_state.target_id) d.reel(v);
    }
}

} // namespace sb
