/* rope_motion.c - see rope_motion.h */

#include "rope_motion.h"

#include <math.h>
#include <string.h>

#define RM_PI 3.14159265358979323846f

static float rm_wrap(float a) {
    a = fmodf(a + RM_PI, 2.0f * RM_PI);
    return a < 0.0f ? a + RM_PI : a - RM_PI;
}

static void rm_count(float* since, float dt, int now) {
    *since = now ? 0.0f : fminf(*since + dt, RS_LONG_AGO);
}

void rs_motion_init(rs_motion_t* m) {
    if (m) {
        memset(m, 0, sizeof(*m));
        m->line_dir[2] = 1.0f;
        m->since_catch = m->since_release = m->since_jump = RS_LONG_AGO;
        m->since_land = m->since_wall_hit = m->time_to_land = RS_LONG_AGO;
    }
}

static rs_swing_part_t rm_swing_part(const rs_state_t* s, const rs_motion_t* m) {
    /* A part already begun holds on a little longer, so it never flickers at a border. */
    const float hang = m->swing_part == RS_SWING_HANG ? 4.5f : 3.0f;
    const float level = m->swing_part == RS_SWING_BOTTOM ? 0.26f : 0.17f;
    if (s->swing_time_sec < 0.18f) return RS_SWING_CATCH;
    if (s->speed < hang) return RS_SWING_HANG;
    if (fabsf(m->climb_rad) < level && fabsf(m->swing_angle_rad) < 0.6f) return RS_SWING_BOTTOM;
    return s->vel[2] < 0.0f ? RS_SWING_DOWN : RS_SWING_UP;
}

static void rm_line(const rs_params_t* p, const rs_state_t* s, float dt, rs_motion_t* m) {
    float load = 0.0f;
    m->line_slack = 0.0f;
    if (s->line.active) {
        float to[3], rel[3];
        float len, reach;
        int i;
        for (i = 0; i < 3; ++i) {
            const float body = s->pos[i] + (i == 2 ? RS_BODY_HEIGHT : 0.0f);
            to[i] = s->anchor.point[i] - body;
            rel[i] = body - s->line.pivot[i];
        }
        len = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        reach = sqrtf(rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2]);
        m->line_length = len;
        if (len > 0.01f) {
            for (i = 0; i < 3; ++i) m->line_dir[i] = to[i] / len;
        }
        m->line_slack = fmaxf(0.0f, s->line.length - reach);
        m->swing_angle_rad = atan2f(-sinf(m->facing_yaw_rad) * rel[0] + cosf(m->facing_yaw_rad) * rel[1], fmaxf(-rel[2], 0.01f));
        load = s->line.pull / fmaxf(p->gravity, 1.0f);
    } else {
        m->swing_angle_rad = 0.0f;
    }
    m->line_load += (fmaxf(load, 0.0f) - m->line_load) * (1.0f - expf(-dt / 0.05f));
}

static void rm_wall(const rs_state_t* s, float dt, rs_motion_t* m) {
    const int hit = (s->events & RS_EVENT_WALL_HIT) != 0;
    rm_count(&m->since_wall_hit, dt, hit);
    m->wall_touching = s->wall_timer > 0.0f && !s->on_ground;
    m->wall_side = RS_WALL_NONE;
    if (hit) {
        m->wall_strength = s->wall_strength;
        m->wall_speed = s->wall_speed;
    }
    if (hit || m->wall_touching) {
        memcpy(m->wall_normal, s->wall_normal, sizeof(m->wall_normal));
    }
    if (m->wall_touching || m->since_wall_hit < 0.3f) {
        /* Direction to the wall, against the way the body faces */
        const float a = rm_wrap(atan2f(m->wall_normal[0], -m->wall_normal[1]) - m->facing_yaw_rad);
        m->wall_side = fabsf(a) < 0.8f ? RS_WALL_FRONT : fabsf(a) > 2.4f ? RS_WALL_BACK : a > 0.0f ? RS_WALL_LEFT : RS_WALL_RIGHT;
    }
}

void rs_motion_update(const rs_params_t* p, const rs_state_t* s, float dt, rs_motion_t* m) {
    rs_action_t action;
    rs_swing_part_t part;
    float flat, turn = 0.0f;
    if (!p || !s || !m || !isfinite(dt) || dt <= 0.0f) {
        return;
    }
    dt = fminf(dt, 0.1f);
    flat = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1]);
    if (flat > 1.0f) {
        const float gap = rm_wrap(atan2f(-s->vel[0], s->vel[1]) - m->facing_yaw_rad);
        turn = gap * (1.0f - expf(-14.0f * dt));
        m->facing_yaw_rad = rm_wrap(m->facing_yaw_rad + turn);
    }
    m->turn_rate += (turn / dt - m->turn_rate) * (1.0f - expf(-10.0f * dt));
    m->climb_rad = s->speed > 0.5f ? atan2f(s->vel[2], flat) : 0.0f;
    m->speed = s->speed;
    m->speed_share = s->speed / fmaxf(p->top_speed, 1.0f);

    rm_line(p, s, dt, m);
    rm_wall(s, dt, m);

    rm_count(&m->since_catch, dt, (s->events & RS_EVENT_ATTACHED) != 0);
    rm_count(&m->since_release, dt, (s->events & RS_EVENT_RELEASED) != 0);
    rm_count(&m->since_jump, dt, (s->events & RS_EVENT_JUMPED) != 0);
    rm_count(&m->since_land, dt, (s->events & RS_EVENT_LANDED) != 0);
    if (s->events & RS_EVENT_RELEASED) {
        m->release_reason = s->release_reason;
        m->release_quality = s->launch_quality;
    }
    if (s->events & RS_EVENT_JUMPED) {
        m->last_jump = s->jump_kind;
    }
    if (s->events & RS_EVENT_LANDED) {
        m->land_strength = s->land_strength;
        m->land_speed = s->impact_speed;
    }

    m->air_time = s->on_ground ? 0.0f : m->air_time + dt;
    m->fall_speed = s->on_ground ? 0.0f : fmaxf(0.0f, -s->vel[2]);
    m->fall_time = (!s->on_ground && !s->line.active && s->vel[2] < 0.0f) ? m->fall_time + dt : 0.0f;
    m->time_to_land = RS_LONG_AGO;
    if (!s->on_ground && !s->line.active && s->height_above_ground < 200.0f) {
        const float g = fmaxf(p->gravity, 1.0f);
        const float height = fmaxf(s->height_above_ground, 0.0f);
        m->time_to_land = (s->vel[2] + sqrtf(s->vel[2] * s->vel[2] + 2.0f * g * height)) / g;
    }

    if (s->line.active) action = RS_ACTION_SWING;
    else if (s->on_ground) action = s->phase == RS_SLIDE ? RS_ACTION_SLIDE : flat > 0.5f ? RS_ACTION_RUN : RS_ACTION_STAND;
    else if (m->wall_touching) action = RS_ACTION_WALL;
    else if (s->vel[2] > (m->action == RS_ACTION_RISE ? 0.0f : 0.5f)) action = RS_ACTION_RISE;
    else action = RS_ACTION_FALL;
    if (action != m->action) {
        m->last_action = m->action;
        m->action = action;
        m->action_time = 0.0f;
    } else {
        m->action_time += dt;
    }

    part = s->line.active ? rm_swing_part(s, m) : RS_SWING_NONE;
    m->swing_part_time = part != m->swing_part ? 0.0f : m->swing_part_time + dt;
    m->swing_part = part;
}

const char* rs_action_name(rs_action_t a) {
    static const char* const k[RS_ACTION_COUNT] = { "Stand", "Run", "Slide", "Rise", "Fall", "Swing", "Wall" };
    return (int)a >= 0 && a < RS_ACTION_COUNT ? k[a] : "?";
}

const char* rs_swing_part_name(rs_swing_part_t part) {
    static const char* const k[6] = { "None", "Catch", "Down", "Bottom", "Up", "Hang" };
    return (int)part >= 0 && (int)part < 6 ? k[part] : "?";
}
