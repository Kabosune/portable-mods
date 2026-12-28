#include "wall_ride.h"
#include <math.h>

WRConfig wr_defaults(void)
{
    WRConfig c = {7.15f, 24, 18, 3, 2.5f, 3, 5, .3f, -.2f, .08f, .05f, 2, .1f, 1};
    return c;
}

static int valid_vec(WRVec v)
{
    return fabsf(v.x) <= 1e12f && fabsf(v.y) <= 1e12f && fabsf(v.z) <= 1e12f;
}

static int valid_config(const WRConfig *c)
{
    const float values[] = {c->ride_speed, c->acceleration, c->max_speed,
        c->climb_speed, c->jump_boost, c->jump_out, c->jump_up, c->max_normal_z,
        c->corner_hold, c->gap_time, c->reattach_distance, c->lock_time};
    for (unsigned i = 0; i < sizeof values / sizeof values[0]; ++i)
        if (!(values[i] >= 0 && values[i] <= 1e6f)) return 0;
    return c->max_normal_z < 1 && fabsf(c->corner_cos) <= 1 &&
        c->max_speed >= c->ride_speed && c->jump_out <= c->max_speed;
}

static float along(WRVec v, WRVec n)
{
    return v.y * n.x - v.x * n.y;
}

static WRVec launch(WRVec n, float tangent, float out, float up)
{
    WRVec v = {out*n.x - tangent*n.y, out*n.y + tangent*n.x, up};
    return v;
}

static float approach(float value, float target, float delta)
{
    return value + fminf(delta, fmaxf(-delta, target - value));
}

WROutput wr_step(WRState *s, const WRConfig *c, const WRInput *in, float dt)
{
    WROutput o = {0};
    if (!s || !c || !in || !(dt > 0 && dt <= .25f) || !valid_config(c) ||
        !valid_vec(in->position) || !valid_vec(in->velocity) ||
        !valid_vec(in->wish) || !valid_vec(in->normal)) return o;

    if (in->grounded) {
        if (s->wall) o.events = WR_DETACH;
        *s = (WRState){0};
        return o;
    }
    s->lock = fmaxf(0, s->lock - dt);
    WRVec n = in->normal;
    float len = hypotf(n.x, n.y);
    int hit = in->wall && len > 1e-5f &&
        fabsf(n.z) <= c->max_normal_z * hypotf(len, n.z);
    if (hit) n = (WRVec){n.x / len, n.y / len, 0};

    if (!s->wall) {
        if (!hit || !in->held || in->cancel || s->lock > 0) return o;
        WRVec p = in->position, q = s->exit_position;
        if (s->last_wall == in->wall &&
            hypotf(hypotf(p.x-q.x, p.y-q.y), p.z-q.z) < c->reattach_distance)
            return o;
        float direction = along(in->velocity, n);
        if (fabsf(direction) < .1f) direction = along(in->wish, n);
        if (fabsf(direction) < .1f) return o;
        float speed = hypotf(in->velocity.x, in->velocity.y);
        s->speed = copysignf(fminf(c->max_speed, fmaxf(speed, c->ride_speed)), direction);
        s->age = s->gap = 0;
        s->wall = in->wall;
        s->normal = n;
        o.events = WR_ATTACH;
    } else {
        int jump = !in->cancel && (in->jump_pressed || (!in->held && c->jump_on_release));
        float dot = n.x*s->normal.x + n.y*s->normal.y;
        int turn = hit && dot < .999f;
        int blocked = hit && (dot < c->corner_cos || (dot < .95f && s->age < c->corner_hold));
        s->gap = hit ? 0 : s->gap + dt;
        if (jump || !in->held || in->cancel || blocked || s->gap > c->gap_time) {
            s->last_wall = s->wall;
            s->wall = 0;
            s->exit_position = in->position;
            s->lock = c->lock_time;
            o.events = WR_DETACH;
            if (jump) {
                float cap = sqrtf((c->max_speed-c->jump_out)*(c->max_speed+c->jump_out));
                float speed = fminf(cap, fabsf(s->speed) + c->jump_boost);
                o.velocity = launch(s->normal, copysignf(speed, s->speed), c->jump_out, c->jump_up);
                o.events |= WR_JUMP;
                o.override_velocity = 1;
            }
            return o;
        }
        if (hit) {
            if (turn) o.events |= WR_TURN;
            s->wall = in->wall;
            s->normal = n;
        }
    }

    /* Rotate signed momentum with the surface. Brake only for deliberate reversal. */
    float wish = along(in->wish, s->normal);
    float target = fabsf(wish) > .1f ? copysignf(c->ride_speed, wish) : s->speed;
    if (target*s->speed <= 0 || fabsf(s->speed) < fabsf(target))
        s->speed = approach(s->speed, target, c->acceleration * dt);
    s->speed = copysignf(fminf(fabsf(s->speed), c->max_speed), s->speed);
    s->age += dt;
    float up = approach(fminf(c->climb_speed, fmaxf(0, in->velocity.z)), 0, c->acceleration*dt);
    o.velocity = launch(s->normal, s->speed, 0, up);
    o.override_velocity = 1;
    return o;
}
