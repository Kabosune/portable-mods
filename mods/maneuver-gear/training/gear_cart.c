// SPDX-License-Identifier: MIT
/* gear_cart.c - see gear_cart.h */

#include "gear_cart.h"

#include <math.h>
#include <string.h>

#define GC_PI      3.14159265f
#define GC_SUB     (1.0f / 240.0f) /* Its own step, so that the frame rate does not matter */
#define GC_PUSH    4.0f  /* m/s2 it speeds up with, */
#define GC_BRAKE   9.0f  /* and brakes with when hit */
#define GC_DAZE    2.6f  /* s after a weak hit on the plate, */
#define GC_RATTLE  1.4f  /* and after one on the shield: whoever misses gets a moment to come round */
#define GC_FAR     1.5f  /* Times the notice distance: the player is gone, */
#define GC_GONE    1.0f  /* after so many s */

static float gc_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float gc_wrap(float a) { return remainderf(a, 2.0f * GC_PI); }

float gc_path_length(const gc_spec_t* s) {
    return 2.0f * (s->east - s->west + s->north - s->south) - (8.0f - 2.0f * GC_PI) * s->corner;
}

void gc_path(const gc_spec_t* s, float along, float pos[3], float* heading) {
    const float whole = gc_path_length(s), r = s->corner, arc = 0.5f * GC_PI * r;
    const float side[2] = {s->north - s->south - 2.0f * r, s->east - s->west - 2.0f * r};
    float at = fmodf(s->back ? -along : along, whole), x = s->east, y = s->south + r, yaw = 0.0f;
    int k;
    if (at < 0.0f) at += whole;
    for (k = 0; k < 4; ++k) { /* North, west, south, east: a straight, then a corner to the left */
        const float turn = 0.5f * GC_PI * (float)k, straight = fminf(at, side[k & 1]);
        float bend;
        x -= sinf(turn) * straight;
        y += cosf(turn) * straight;
        yaw = turn;
        at -= straight;
        if (at <= 0.0f) break;
        bend = fminf(at, arc) / r;
        x += r * (cosf(turn + bend) - cosf(turn));
        y += r * (sinf(turn + bend) - sinf(turn));
        yaw = turn + bend;
        at -= bend * r;
        if (at <= 1e-4f) break;
    }
    pos[0] = x;
    pos[1] = y;
    pos[2] = 0.0f;
    *heading = gc_wrap(yaw + (s->back ? GC_PI : 0.0f));
}

static void gc_place(const gc_spec_t* s, gc_cart_t* c) {
    gc_path(s, c->along, c->pos, &c->heading);
    c->vel[0] = -sinf(c->heading) * c->speed;
    c->vel[1] = cosf(c->heading) * c->speed;
    c->vel[2] = 0.0f;
}

void gc_reset(const gc_spec_t* s, gc_cart_t* c) {
    memset(c, 0, sizeof *c);
    c->along = s->start * gc_path_length(s);
    gc_place(s, c);
    c->yaw = c->heading;
}

static float gc_distance(const gc_spec_t* s, const gc_cart_t* c, const float p[3]) {
    const float x = p[0] - c->pos[0], y = p[1] - c->pos[1], z = p[2] - c->pos[2] - s->height;
    return sqrtf(x * x + y * y + z * z);
}

int gc_in_range(const gc_spec_t* s, const gc_cart_t* c, const float player[3]) { return gc_distance(s, c, player) < s->notice; }

static void gc_become(gc_cart_t* c, gc_mood_t mood) {
    c->mood = mood;
    c->time = c->away = 0.0f;
}

static int gc_fall(const gc_spec_t* s, gc_cart_t* c, float h) { /* Like a pole, until the drum lies on the street */
    const float flat = acosf(fminf(0.95f, s->size / s->height));
    if (c->fall >= flat && c->fall_speed == 0.0f) return 0;
    c->fall_speed += 24.0f / s->height * sinf(c->fall + 0.06f) * h;
    c->fall += c->fall_speed * h;
    if (c->fall < flat) return 0;
    c->fall = flat;
    if (c->fall_speed < 0.35f) {
        c->fall_speed = 0.0f;
        return 0;
    }
    h = c->fall_speed;
    c->fall_speed *= -0.22f; /* A small bounce */
    return h > 0.6f ? GC_EVENT_LANDED : 0;
}

int gc_step(const gc_spec_t* s, gc_cart_t* c, const float player[3], int in_sight, float dt) {
    int events = 0, steps, i;
    float h;
    if (!(dt > 0.0f) || !isfinite(dt) || !isfinite(player[0] + player[1] + player[2])) return 0;
    dt = fminf(dt, 0.25f);
    steps = (int)ceilf(dt / GC_SUB - 0.01f);
    if (steps < 1) steps = 1;
    h = dt / (float)steps;
    for (i = 0; i < steps; ++i) {
        const float dx = player[0] - c->pos[0], dy = player[1] - c->pos[1], away = gc_distance(s, c, player);
        float want = s->speed, look = c->heading, rate, gain;
        c->time += h;
        switch (c->mood) {
        case GC_ROLL:
            if (in_sight && away < s->notice) {
                gc_become(c, GC_SIGN);
                events |= GC_EVENT_SIGN;
            }
            break;
        case GC_SIGN:
            if (c->time >= s->sign) {
                gc_become(c, GC_GUARD);
                events |= GC_EVENT_TURN;
            }
            break;
        case GC_GUARD:
            c->away = away > GC_FAR * s->notice ? c->away + h : 0.0f;
            if (c->time >= s->guard || c->away >= GC_GONE) {
                gc_become(c, GC_REST);
                events |= GC_EVENT_REST;
            }
            break;
        case GC_REST:
            if (c->time >= s->rest) gc_become(c, GC_ROLL);
            break;
        case GC_DAZED:
            if (c->time >= 0.0f) { /* gc_hit counts it up from below 0 */
                gc_become(c, GC_REST);
                events |= GC_EVENT_REST;
            }
            break;
        case GC_DOWN:
            events |= gc_fall(s, c, h);
            break;
        }
        if (c->mood == GC_DOWN || c->mood == GC_DAZED) want = 0.0f;
        if (c->mood == GC_GUARD) want *= 0.6f; /* Busy with the shield */
        c->speed += gc_clamp(want - c->speed, -(want > 0.0f ? GC_PUSH : GC_BRAKE) * h, GC_PUSH * h);
        c->along += c->speed * h;
        gc_place(s, c);

        /* The shield */
        if (c->mood == GC_GUARD) look = dx * dx + dy * dy > 4.0f ? atan2f(-dx, dy) : c->yaw; /* Right above it: stays */
        rate = c->mood == GC_SIGN || c->mood == GC_DAZED || c->mood == GC_DOWN ? 0.0f : gc_clamp(3.0f * gc_wrap(look - c->yaw), -s->turn, s->turn);
        gain = 4.0f * s->turn * h;
        c->spin = gc_clamp(c->spin + gc_clamp(rate - c->spin, -gain, gain), -s->turn, s->turn);
        c->yaw = gc_wrap(c->yaw + c->spin * h);
    }
    return events;
}

void gc_hit(const gc_spec_t* s, gc_cart_t* c, int weak, int down, const float way[3]) {
    (void)s;
    if (c->mood == GC_DOWN) return;
    if (down) {
        const float ahead[2] = {-sinf(c->heading), cosf(c->heading)}, sign = way[0] * ahead[0] + way[1] * ahead[1] < 0.0f ? -1.0f : 1.0f;
        gc_become(c, GC_DOWN);
        c->fall_way[0] = ahead[0] * sign; /* The street is long that way, and walls stand to the sides */
        c->fall_way[1] = ahead[1] * sign;
        c->fall_speed = 0.35f;
        return;
    }
    if (c->mood == GC_DAZED && c->time < -(weak ? GC_DAZE : GC_RATTLE)) return;
    gc_become(c, GC_DAZED);
    c->time = -(weak ? GC_DAZE : GC_RATTLE);
}
