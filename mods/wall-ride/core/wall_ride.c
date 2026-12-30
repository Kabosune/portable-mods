#include "wall_ride.h"
#include <math.h>

WRConfig wr_defaults(void)
{
    WRConfig c = {7.15f, 24, 18, 3, 2.5f, 3, 6.54f, 11, .3f, -.2f, .08f, .05f, 2, .5f, 1};
    return c;
}

#define ROW(field, label, unit, lo, hi, help) {#field, label, unit, help, offsetof(WRConfig, field), lo, hi, 0}
static const WRSetting rows[] = {
    ROW(ride_speed, "Wall speed", "m/s", 1, 20, "Speed along the wall. A faster arrival is kept."),
    ROW(jump_boost, "Wall jump boost", "m/s", 0, 10, "Speed along the wall that a wall jump adds."),
    ROW(jump_out, "Wall jump push", "m/s", 0, 10, "Speed away from the wall in a wall jump."),
    ROW(jump_up, "Wall jump height", "m/s", 0, 12, "Upward speed of a wall jump."),
    ROW(boost_limit, "Boost limit", "m/s", 1, 30, "Wall jumps add no speed beyond this. Speed you already have is kept."),
    ROW(lock_time, "Reattach delay", "s", 0, 1, "Time after leaving a wall before any wall can be used."),
    ROW(reattach_distance, "Same wall distance", "m", 0, 10, "Distance from where you left before the same wall works again."),
    {"jump_on_release", "Jump on release", "", "Letting go of the ride button jumps. Off: letting go only drops.",
     offsetof(WRConfig, jump_on_release), 0, 1, 1},
    ROW(acceleration, "Wall acceleration", "m/s2", 1, 100, "How fast you reach wall speed, brake and turn round."),
    ROW(max_speed, "Top speed", "m/s", 1, 40, "Hard limit on a wall and in a wall jump."),
    ROW(climb_speed, "Upward carry", "m/s", 0, 10, "Most upward speed kept when you catch a wall. It fades quickly."),
    ROW(corner_hold, "Corner hold", "s", 0, 1, "Time on the wall before you can go round a sharp corner."),
    ROW(corner_cos, "Sharpest corner", "cos", -1, 1, "Cosine of the largest turn: 0 is 90 degrees, -0.2 about 100, 1 none."),
    ROW(gap_time, "Gap tolerance", "s", 0, .25f, "How long the wall may be missing before you fall."),
    ROW(max_normal_z, "Wall slope", "", 0, .9f, "How far a wall may lean. 0 is upright only, 0.3 about 17 degrees."),
};
#undef ROW

const WRSetting *wr_settings(int *count)
{
    if (count) *count = (int)(sizeof rows / sizeof rows[0]);
    return rows;
}

float wr_setting_get(const WRConfig *c, const WRSetting *r)
{
    const char *at = (const char *)c + r->offset;
    return r->toggle ? (float)*(const int *)at : *(const float *)at;
}

void wr_setting_set(WRConfig *c, const WRSetting *r, float v)
{
    char *at = (char *)c + r->offset;
    if (!isfinite(v)) return;
    v = fminf(r->max_value, fmaxf(r->min_value, v));
    if (r->toggle) *(int *)at = v > .5f;
    else *(float *)at = v;
}

void wr_sanitize(WRConfig *c)
{
    const WRConfig fresh = wr_defaults();
    for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
        const float v = wr_setting_get(c, &rows[i]);
        wr_setting_set(c, &rows[i], isfinite(v) ? v : wr_setting_get(&fresh, &rows[i]));
    }
    c->max_speed = fmaxf(c->max_speed, fmaxf(c->ride_speed, c->jump_out));
}

/* A ride that makes less than a quarter of its speed for this long has hit something. */
#define STALL_TIME .15f
/* A jump sooner than this after a bump, such as a corner about to be turned, keeps its speed. */
#define STALL_GRACE .05f
/* Leaving faster than this, or drifting along slower than this, does not count as arriving. */
#define ARRIVE_SPEED 1.f

static int valid_vec(WRVec v)
{
    return fabsf(v.x) <= 1e12f && fabsf(v.y) <= 1e12f && fabsf(v.z) <= 1e12f;
}

static int valid_config(const WRConfig *c)
{
    const float values[] = {c->ride_speed, c->acceleration, c->max_speed,
        c->climb_speed, c->jump_boost, c->jump_out, c->jump_up, c->max_normal_z,
        c->corner_hold, c->gap_time, c->reattach_distance, c->lock_time, c->boost_limit};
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
        if (in->velocity.x*n.x + in->velocity.y*n.y > ARRIVE_SPEED) return o;
        float direction = along(in->velocity, n), wanted = along(in->wish, n);
        if (fabsf(direction) < ARRIVE_SPEED && fabsf(wanted) > .1f) direction = wanted;
        if (fabsf(direction) < .1f) return o;
        float speed = hypotf(in->velocity.x, in->velocity.y);
        s->speed = copysignf(fminf(c->max_speed, fmaxf(speed, c->ride_speed)), direction);
        s->age = s->gap = s->stall = 0;
        s->wall = in->wall;
        s->normal = n;
        o.events = WR_ATTACH;
    } else {
        int jump = !in->cancel && (in->jump_pressed || (!in->held && c->jump_on_release));
        float dot = n.x*s->normal.x + n.y*s->normal.y;
        int turn = hit && dot < .999f;
        int blocked = hit && (dot < c->corner_cos || (dot < .95f && s->age < c->corner_hold));
        float made = along(in->velocity, s->normal) * copysignf(1, s->speed);
        int slow = fabsf(s->speed) > ARRIVE_SPEED && made < .25f * fabsf(s->speed);
        s->stall = slow && !turn ? s->stall + dt : 0;
        s->gap = hit ? 0 : s->gap + dt;
        if (jump || !in->held || in->cancel || blocked || s->gap > c->gap_time || s->stall > STALL_TIME) {
            s->last_wall = s->wall;
            s->wall = 0;
            s->exit_position = in->position;
            s->lock = c->lock_time;
            o.events = WR_DETACH;
            if (jump) {
                /* Boost up to boost_limit in total. Speed above it is carried, never added to. */
                float now = s->stall > STALL_GRACE ? fmaxf(0, made) : fabsf(s->speed);
                float total = fminf(c->max_speed, fmaxf(c->jump_out, fmaxf(now, c->boost_limit)));
                float cap = sqrtf((total-c->jump_out)*(total+c->jump_out));
                float speed = fminf(cap, now + c->jump_boost);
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
