// SPDX-License-Identifier: MIT
/* test_gear_walkers.c - The tall walkers and scripted rounds with them. --report prints the rounds of all presets, or of one. */
#include "dummy_pilot.h"

#include <stdio.h>
#include <stdlib.h>

static int g_pass, g_fail;
#define CHECK(ok, ...) do { if (ok) ++g_pass; else { ++g_fail; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const float rates[4] = { 30.0f, 60.0f, 90.0f, 144.0f };
static const float nobody[3] = { 900.0f, 900.0f, 0.0f };

static float dice(unsigned* r) { *r = *r * 1664525u + 1013904223u; return (float)(*r >> 12) / 1048576.0f; }
static float dist3(const float a[3], const float b[3]) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
static float size3(const float v[3]) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

static float room(const fl_world_t* w, const float p[3]) { /* m to the nearest building; the ground does not count */
    float best = 1e9f;
    int i, k;
    for (i = 0; i < w->count; ++i) {
        float d = 0.0f;
        if (w->box[i].kind == PT_GROUND) continue;
        for (k = 0; k < 3; ++k) { const float o = fmaxf(0.0f, fabsf(p[k] - w->box[i].center[k]) - w->box[i].half[k]); d += o * o; }
        best = fminf(best, sqrtf(d));
    }
    return best;
}

/* Two walks of the street: never into a building, with room to fly by, and easy ones first */
static void test_paths(const fl_world_t* w) {
    float box[TW_COUNT][4]; /* All that a walker ever covers: west, south, east, north */
    int i, k, j;
    for (i = 0; i < TW_COUNT; ++i) {
        const gw_spec_t* s = &tw_specs[i];
        gw_walker_t c;
        float feet = 1e9f, body = 1e9f, went = 0.0f;
        int n, turns = 0, way = 1;
        box[i][0] = box[i][1] = 1e9f;
        box[i][2] = box[i][3] = -1e9f;
        gw_reset(s, &c);
        for (n = 0; n < 60 * 200; ++n) {
            gw_step(s, &c, nobody, 0, 1.0f / 60.0f);
            went += fabsf(c.speed) / 60.0f;
            turns += c.way != way;
            way = c.way;
            if (n % 6) continue;
            for (k = 0; k < 1 + GW_LEGS; ++k) {
                const float *at = k ? c.foot[k - 1] : c.body, r = k ? GW_FOOT * s->size : 1.4f * s->size;
                box[i][0] = fminf(box[i][0], at[0] - r);
                box[i][1] = fminf(box[i][1], at[1] - r);
                box[i][2] = fmaxf(box[i][2], at[0] + r);
                box[i][3] = fmaxf(box[i][3], at[1] + r);
            }
            body = fminf(body, room(w, c.body) - s->size);
            for (k = 0; k < GW_LEGS; ++k) feet = fminf(feet, fminf(room(w, c.foot[k]) - GW_FOOT * s->size, room(w, c.knee[k]) - GW_LEG * s->size));
        }
        CHECK(feet > 0.8f && body > 6.0f, "walker %d: %.1f m between its legs and the walls, %.1f m beside its body", i, feet, body);
        CHECK(turns >= 1 && went > 120.0f, "walker %d walks up and down: %.0f m, %d turns", i, went, turns);
        if (i) CHECK(s->speed >= s[-1].speed && s->turn >= s[-1].turn && s->sign <= s[-1].sign && s->rest <= s[-1].rest && s->tough >= s[-1].tough && s->plate * s->size <= s[-1].plate * s[-1].size, "walker %d is no easier than the one before", i);
        CHECK(s->height + GW_HALF * s->size > 28.0f, "walker %d is tall", i);
        CHECK(box[i][1] > PT_START_Y + 11.0f + 8.0f && box[i][3] < PT_HALF_Y - 8.0f, "walker %d stays off the start (%.0f) and the far end (%.0f)", i, box[i][1], box[i][3]);
        for (j = 0; j < i; ++j) { /* Wherever each of them happens to be */
            const float gap = fmaxf(fmaxf(box[i][0] - box[j][2], box[j][0] - box[i][2]), fmaxf(box[i][1] - box[j][3], box[j][1] - box[i][3]));
            CHECK(gap > 5.0f, "walkers %d and %d never meet: %.1f m apart at least", j, i, gap);
            CHECK(fabsf(s->height - tw_specs[j].height) >= 1.0f, "walkers %d and %d differ in height", j, i);
        }
    }
}

/* Feet: one in the air at a time, those on the ground stand still, and the legs keep a believable length */
static void test_feet(void) {
    int i, r, k, j;
    for (i = 0; i < TW_COUNT; ++i) for (r = 0; r < 4; ++r) {
        const gw_spec_t* s = &tw_specs[i];
        const float dt = 1.0f / rates[r];
        gw_walker_t c;
        unsigned d = 3u + (unsigned)i;
        float slid = 0.0f, p[3] = { 0 }, lo = 1e9f, hi = 0.0f, jump = 0.0f, under = 0.0f, off = 0.0f;
        int n, both = 0, steps = 0;
        gw_reset(s, &c);
        for (n = 0; n < (int)(90.0f * rates[r]); ++n) {
            const gw_walker_t was = c;
            int air = 0, said;
            if (n % (int)(3.0f * rates[r]) == 0) for (k = 0; k < 3; ++k) p[k] = c.body[k] + 60.0f * (dice(&d) - 0.5f);
            said = gw_step(s, &c, p, n > (int)(30.0f * rates[r]), dt); /* First walks, then turns to a player all around it */
            for (k = 0; k < GW_LEGS; ++k) {
                const float leg = dist3(c.hip[k], c.foot[k]);
                steps += (said & (GW_EVENT_STEP << k)) != 0;
                air += c.foot[k][2] > 0.0f;
                if (was.lifted != k && c.lifted != k && !(said & (GW_EVENT_STEP << k))) slid = fmaxf(slid, dist3(was.foot[k], c.foot[k]));
                lo = fminf(lo, leg);
                hi = fmaxf(hi, leg);
                under = fminf(under, c.foot[k][2]);
                off = fmaxf(off, hypotf(c.foot[k][0] - c.body[0], c.foot[k][1] - c.body[1]));
                for (j = 0; j < 3; ++j) jump = fmaxf(jump, fmaxf(fabsf(c.foot[k][j] - was.foot[k][j]), fmaxf(fabsf(c.knee[k][j] - was.knee[k][j]), fabsf(c.hip[k][j] - was.hip[k][j]))) / dt);
            }
            both += air > 1;
        }
        CHECK(slid == 0.0f && !both && under == 0.0f && steps > 40, "walker %d at %.0f fps: standing feet slide %.4f m, two in the air %d times, %.2f m deep, %d steps", i, rates[r], slid, both, under, steps);
        CHECK(lo > 0.70f * s->height && hi < 1.04f * s->height && off < 3.1f * s->size, "walker %d at %.0f fps: legs from %.1f to %.1f m, feet up to %.1f m out", i, rates[r], lo, hi, off);
        CHECK(jump < 32.0f, "walker %d at %.0f fps: no part jumps (%.0f m/s)", i, rates[r], jump);
    }
}

/* The player hurries round it in every way there is: it keeps its limit, and nothing turns to them without a sign */
static void test_turning(void) {
    int i, r, k;
    for (i = 0; i < TW_COUNT; ++i) for (r = 0; r < 4; ++r) {
        const gw_spec_t* s = &tw_specs[i];
        const float dt = 1.0f / rates[r];
        gw_walker_t c;
        unsigned d = 5u + (unsigned)i;
        float fastest = 0.0f, early = 0.0f, since = 99.0f, crept = 0.0f, p[3] = { 0 };
        int n, signs = 0, turns = 0, rests = 0, unsaid = 0, wrong = 0, noside = 0;
        gw_reset(s, &c);
        for (n = 0; n < (int)(90.0f * rates[r]); ++n) {
            const float was = c.yaw, stood = c.along;
            const gw_mood_t mood = c.mood;
            const int side = c.side;
            int said;
            if (n % (int)(1.7f * rates[r]) == 0) for (k = 0; k < 3; ++k) p[k] = c.body[k] + 56.0f * (dice(&d) - 0.5f);
            if (n % (int)(28.0f * rates[r]) == (int)(26.0f * rates[r])) gw_hit(s, &c, n > (int)(50.0f * rates[r]) ? GW_SHIELD : GW_KNEE, 0.0f);
            said = gw_step(s, &c, p, 1, dt);
            fastest = fmaxf(fastest, fabsf(fl_wrap(c.yaw - was)) / dt);
            since += dt;
            if (said & GW_EVENT_SIGN) { ++signs; since = 0.0f; }
            if (said & GW_EVENT_TURN) { ++turns; early = fmaxf(early, s->sign - since); }
            rests += (said & GW_EVENT_REST) != 0;
            unsaid += mood != GW_GUARD && c.mood == GW_GUARD && !(said & GW_EVENT_TURN);
            if (mood == GW_GUARD && c.mood == GW_GUARD) {
                crept = fmaxf(crept, c.time > 1.0f ? fabsf(c.along - stood) / dt : 0.0f);
                wrong += side && c.side == side && fabsf(c.spin) > 0.6f * s->turn && c.spin * (float)side < 0.0f && fabsf(c.spin) > fabsf(fl_wrap(c.yaw - was)) / dt + 0.2f * s->turn;
            }
            noside += c.mood == GW_SIGN && c.side == 0;
        }
        CHECK(fastest <= s->turn * 1.002f, "walker %d at %.0f fps: turns with %.3f of %.3f rad/s", i, rates[r], fastest, s->turn);
        CHECK(signs >= 2 && turns >= 2 && rests >= 2 && turns <= signs && !unsaid && !noside && !wrong && early < 1.5f * dt, "walker %d at %.0f fps: %d signs, %d turns, %d rests, %.2f s early", i, rates[r], signs, turns, rests, early);
        CHECK(crept == 0.0f, "walker %d at %.0f fps: it stands while it turns to the player (%.2f m/s)", i, rates[r], crept);
    }
}

/* The same at every frame rate */
static void test_rates(void) {
    int i, r;
    for (i = 0; i < TW_COUNT; ++i) {
        gw_walker_t at[4];
        float apart = 0.0f, turned = 0.0f;
        for (r = 0; r < 4; ++r) {
            const gw_spec_t* s = &tw_specs[i];
            int n, k;
            gw_reset(s, &at[r]);
            for (n = 1; n <= (int)(32.0f * rates[r] + 0.5f); ++n) {
                const float t = (float)n / rates[r], p[3] = { s->from[0] + 26.0f * sinf(0.9f * t), at[r].body[1] + 26.0f * cosf(0.9f * t), 24.0f };
                gw_step(s, &at[r], p, 1, 1.0f / rates[r]);
                if (n == (int)(12.0f * rates[r])) gw_hit(s, &at[r], GW_PLATE, 0.5f);
            }
            for (k = 0; k < GW_LEGS; ++k) apart = fmaxf(apart, dist3(at[r].foot[k], at[0].foot[k]));
            apart = fmaxf(apart, dist3(at[r].body, at[0].body));
            turned = fmaxf(turned, fabsf(fl_wrap(at[r].yaw - at[0].yaw)));
            CHECK(at[r].mood == at[0].mood, "walker %d: the same mood at %.0f fps", i, rates[r]);
        }
        CHECK(apart < 1.2f && turned < 0.08f, "walker %d: %.2f m and %.3f rad apart after 32 s", i, apart, turned);
    }
}

/* A player that flies round it at 28 m/s, 24 m off, gets behind it soon, from either side; and on its knees the plate is low */
static void test_reach(void) {
    int i, r, side;
    for (i = 0; i < TW_COUNT; ++i) for (r = 0; r < 4; ++r) for (side = -1; side <= 1; side += 2) {
        const gw_spec_t* s = &tw_specs[i];
        gw_walker_t c;
        float t = 0.0f, a, open = -1.0f, at[3], out[3], high, lasts = 0.0f;
        gw_reset(s, &c);
        a = c.yaw;
        while (t < 30.0f && open < 0.0f) { /* Begins right in front of it */
            const float p[3] = { c.body[0] - 24.0f * sinf(a), c.body[1] + 24.0f * cosf(a), s->height };
            gw_step(s, &c, p, 1, 1.0f / rates[r]);
            gw_plate(s, &c, at, out);
            if (((p[0] - c.body[0]) * out[0] + (p[1] - c.body[1]) * out[1]) / 24.0f > 0.7f) open = t;
            a += (float)side * 28.0f / 24.0f / rates[r];
            t += 1.0f / rates[r];
        }
        CHECK(open >= 0.0f && open < 4.0f, "walker %d, way %d, %.0f fps: its back is open after %.1f s", i, side, rates[r], open);
        high = at[2];
        gw_hit(s, &c, GW_KNEE, 0.0f);
        for (t = 0.0f; t < 25.0f && c.mood == GW_KNEEL; t += 1.0f / rates[r]) {
            gw_step(s, &c, nobody, 0, 1.0f / rates[r]);
            gw_plate(s, &c, at, out);
            if (at[2] < 0.5f * high + 1.0f) lasts += 1.0f / rates[r];
        }
        CHECK(lasts > 3.5f && out[2] > 0.15f && s->height * 0.44f - 1.15f * s->size > 3.0f, "walker %d: on its knees the plate stays low for %.1f s and looks up", i, lasts);
    }
}

static void test_hits(void) {
    int i, r;
    for (i = 0; i < TW_COUNT; ++i) for (r = 0; r < 4; ++r) {
        const gw_spec_t* s = &tw_specs[i];
        const float dt = 1.0f / rates[r], p[3] = { s->from[0] + 20.0f, 0.5f * (s->from[1] + s->to[1]), 20.0f };
        gw_walker_t c;
        int said = 0, down, k;
        float t, yaw, last;
        gw_reset(s, &c); /* A knee: no harm, but down on its knees and up again */
        down = gw_hit(s, &c, GW_KNEE, 1.0f);
        yaw = c.yaw;
        for (t = 0.0f; t < s->kneel - 0.1f; t += dt) said |= gw_step(s, &c, p, 1, dt);
        CHECK(!down && c.mood == GW_KNEEL && c.health == s->tough && (said & GW_EVENT_KNELT) && !(said & (GW_EVENT_LANDED | GW_EVENT_SIGN)), "walker %d: a knee brings it to its knees, unharmed", i);
        CHECK(fabsf(fl_wrap(c.yaw - yaw)) < 0.05f && c.body[2] < 0.5f * s->height, "and it does not turn there");
        for (t = 0.0f; t < 6.0f; t += dt) said |= gw_step(s, &c, p, 1, dt);
        CHECK(c.low == 0.0f && (said & GW_EVENT_RISE), "it gets up again (%.1f m low)", c.low);
        gw_reset(s, &c); /* The plate, standing: always the knees first, however fast */
        down = gw_hit(s, &c, GW_PLATE, 1.0f);
        CHECK(!down && c.mood == GW_KNEEL && c.health > 0.0f && c.health < s->tough, "the first hit on the plate never fells it");
        CHECK(!gw_hit(s, &c, GW_PLATE, 1.0f) && !gw_hit(s, &c, GW_PLATE, 1.0f) && c.health > 0.3f * s->tough, "nor do more of them before it has knelt");
        for (t = 0.0f; t < 3.0f; t += dt) gw_step(s, &c, p, 1, dt);
        last = c.health;
        CHECK(gw_hit(s, &c, GW_PLATE, last + 0.01f) == 1 && c.mood == GW_DOWN && c.health == 0.0f, "the second does");
        for (said = 0, k = 0, t = 0.0f; t < 6.0f; t += dt) { const int now = gw_step(s, &c, p, 1, dt); said |= now; k += (now & GW_EVENT_LANDED) != 0; }
        CHECK(k == 1 && !(said & (GW_EVENT_STEPS | GW_EVENT_RISE | GW_EVENT_SIGN)) && fabsf(c.body[2] - GW_HALF * s->size) < 0.5f && c.sink == 0.0f, "it buckles, lands once and stays there (%d, %.1f m)", k, c.body[2]);
        CHECK(!gw_hit(s, &c, GW_PLATE, 1.0f) && c.mood == GW_DOWN, "and stays down");
        gw_reset(s, &c); /* A knee, then the plate: down too */
        gw_hit(s, &c, GW_KNEE, 0.0f);
        for (t = 0.0f; t < 3.0f; t += dt) gw_step(s, &c, p, 1, dt);
        CHECK(gw_hit(s, &c, GW_PLATE, 0.9f) == 1, "a knee and one good hit on the plate fell it");
        gw_reset(s, &c); /* Weak hits add up */
        for (k = 0; k < 12 && c.health > 0.0f; ++k) {
            gw_hit(s, &c, GW_PLATE, 0.15f);
            for (t = 0.0f; t < 3.0f; t += dt) gw_step(s, &c, p, 1, dt);
        }
        CHECK(c.mood == GW_DOWN && k <= 6, "walker %d: %d slow hits do it as well", i, k);
        gw_reset(s, &c); /* The shield */
        gw_hit(s, &c, GW_SHIELD, 0.0f);
        CHECK(c.mood == GW_DAZED && c.health == s->tough, "the shield takes no harm, but it sways");
        for (t = 0.0f; t < 2.0f; t += dt) gw_step(s, &c, p, 1, dt);
        CHECK(c.mood == GW_REST, "and then it rests");
    }
}

/* Real slashes: flying past the plate and past a knee, at every frame rate */
static void test_slashes(void) {
    int i, r, leg;
    for (i = 0; i < TW_COUNT; ++i) for (r = 0; r < 4; ++r) for (leg = -1; leg < GW_LEGS; ++leg) {
        const float dt = 1.0f / rates[r];
        gw_walker_t w[TW_COUNT];
        pd_run_t run;
        gs_params_t gp;
        gs_state_t gs;
        float pos[3], out[3], vel[3], at[3];
        int n, k, plates = 0, knees = 0, shields = 0;
        tw_restart(&run, w);
        gs_params_default(&gp);
        gs_reset(&gs);
        if (leg < 0) gw_plate(&tw_specs[i], &w[i], at, out);
        else {
            memcpy(at, w[i].knee[leg], sizeof at);
            out[0] = at[0] - w[i].body[0];
            out[1] = at[1] - w[i].body[1];
            out[2] = 0.0f;
            for (k = 0, vel[0] = hypotf(out[0], out[1]); k < 2; ++k) out[k] /= vel[0];
        }
        vel[0] = -out[1] * 30.0f;
        vel[1] = out[0] * 30.0f;
        vel[2] = 0.0f;
        for (k = 0; k < 3; ++k) pos[k] = at[k] + out[k] * 2.6f - vel[k] * 0.4f;
        for (n = 0; n < (int)(0.8f / dt); ++n) {
            gs_hit_t hit[8];
            gw_spot_t what[8];
            int hits;
            for (k = 0; k < 3; ++k) pos[k] += vel[k] * dt;
            hits = tw_slash(&gp, &gs, fabsf((float)n * dt - 0.3f) < 0.6f * dt, pos, vel, &run, w, dt, hit, what, 8);
            for (k = 0; k < hits; ++k) { plates += what[k] == GW_PLATE && hit[k].target == i; knees += what[k] == GW_KNEE && hit[k].target == i; shields += what[k] == GW_SHIELD; }
        }
        CHECK(leg < 0 ? plates == 1 && !knees : knees >= 1 && !plates, "walker %d, %s, %.0f fps: %d plates, %d knees, %d shields", i, leg < 0 ? "plate" : "knee", rates[r], plates, knees, shields);
        CHECK(w[i].mood == GW_KNEEL && run.target[i].health > 0.0f, "walker %d: on its knees", i);
    }
}

/*
 * Flying or standing in the way of body, thighs, shins and feet, from any side, while it walks, turns, kneels, gets up and
 * falls: never a hard crash, never more speed, never deep inside, never stuck and never pushed into the street
 */
static void test_touch(void) {
    static const float rate[3] = { 30.0f, 60.0f, 144.0f };
    int i, r, v, a, part, what;
    for (i = 0; i < TW_COUNT; ++i) for (r = 0; r < 3; ++r) for (what = 0; what < 4; ++what) {
        const gw_spec_t* s = &tw_specs[i];
        const float dt = 1.0f / rate[r];
        float most_lost = 0.0f, most_deep = 0.0f, gained = 0.0f, least = 1.0f, held = 0.0f, low = 1e9f, long_deep = 0.0f;
        gw_walker_t begin;
        int n;
        gw_reset(s, &begin);
        for (n = 0; n < (int)(4.0f * rate[r]); ++n) gw_step(s, &begin, nobody, 0, dt);
        if (what) gw_hit(s, &begin, GW_KNEE, 0.0f);
        if (what == 2) { begin.mood = GW_REST; begin.low = 0.5f * s->height; }  /* Gets up */
        for (v = 0; v < 4; ++v) for (a = 0; a < 12; ++a) for (part = 0; part < 5; ++part) {
            const float v0 = 25.0f * (float)v, turn = 0.5236f * (float)a, off = (float)(a % 5 - 2) * 0.35f;
            gw_walker_t c = begin;
            float at[3], body[3], vel[3] = { -sinf(turn) * v0, cosf(turn) * v0, 0.0f }, deep_time = 0.0f, from[3], still = 0.0f;
            int k;
            for (k = 0; k < 3; ++k) at[k] = part == 0 ? c.body[k] : part == 1 ? 0.5f * (c.hip[a % 3][k] + c.knee[a % 3][k]) : part == 2 ? 0.5f * (c.knee[a % 3][k] + c.foot[a % 3][k]) : part == 3 ? c.foot[a % 3][k] : k < 2 ? c.body[k] : 0.0f;
            if (v == 0) { at[0] += part < 4 ? 0.3f : 0.0f; }
            for (k = 0; k < 3; ++k) body[k] = at[k] - 0.7f * vel[k];
            body[0] += cosf(turn) * off;
            body[1] += sinf(turn) * off;
            body[2] = fmaxf(body[2], 1.0f);
            if (v == 0) { /* Standing close by, on the street: under it, beside a foot */
                body[2] = 1.0f;
                body[0] = at[0] + cosf(turn) * 3.0f;
                body[1] = at[1] + sinf(turn) * 3.0f;
            }
            memcpy(from, body, sizeof from);
            for (n = 0; n < (int)((v ? 2.0f : 6.0f) / dt); ++n) {
                const float had = size3(vel);
                float dir[3], over, has;
                if (what == 3 && n == (int)(0.5f / dt)) gw_hit(s, &c, GW_PLATE, 1.0f); /* Falls on them */
                gw_lead_round(s, &c, body, vel, dt);
                has = size3(vel);
                most_lost = fmaxf(most_lost, had - has);
                gained = fmaxf(gained, has - had);
                for (k = 0; k < 3; ++k) body[k] += vel[k] * dt;
                if (body[2] < 1.0f) { body[2] = 1.0f; vel[2] = fmaxf(vel[2], 0.0f); }
                gw_step(s, &c, nobody, 0, dt);
                over = gw_overlap(s, &c, body, dir);
                if (over > 0.0f && body[2] < 3.0f) low = fminf(low, dir[2]);
                most_deep = fmaxf(most_deep, over);
                deep_time = over > 0.6f ? deep_time + dt : 0.0f;
                long_deep = fmaxf(long_deep, deep_time);
                for (k = 0; k < 3 && over > 0.0f; ++k) body[k] += dir[k] * fminf(over, 12.0f * dt); /* As the host does */
                body[2] = fmaxf(body[2], 1.0f);
                still = v && size3(vel) < 2.0f ? still + dt : 0.0f;
                held = fmaxf(held, still);
            }
            if (v) least = fminf(least, size3(vel) / v0);
        }
        CHECK(gained < 0.01f, "walker %d, %d, %.0f fps: never faster (%.2f m/s)", i, what, rate[r], gained);
        CHECK(most_lost < 16.0f && least > 0.45f, "walker %d, %d, %.0f fps: %.1f m/s lost at once, %.0f%% of the speed left", i, what, rate[r], most_lost, 100.0f * least);
        CHECK(most_deep < 2.6f && long_deep < 0.35f && held < 0.5f, "walker %d, %d, %.0f fps: %.2f m inside, more than 0.6 m for %.2f s; stuck for %.2f s", i, what, rate[r], most_deep, long_deep, held);
        CHECK(low > -0.01f, "walker %d, %d, %.0f fps: nobody is pushed into the street (%.2f)", i, what, rate[r], low);
    }
}

/* Hooks on body and legs go along, on its skin, while it walks, kneels and gets up; and let go when it is down */
static void test_hook(void) {
    static fl_world_t open;
    int i, r, k, part, seek;
    for (seek = 0; seek < 2; ++seek) for (i = 0; i < TW_COUNT; ++i) for (r = 0; r < 4; r += r == 1 ? 2 : 1) for (part = 0; part < 4; ++part) {
        const gw_spec_t* s = &tw_specs[i];
        const float dt = 1.0f / rates[r];
        const int leg = part - 1;
        gw_walker_t c;
        gm_params_t moves;
        gm_state_t extra;
        mg_params_t p;
        mg_state_t g;
        mg_input_t in;
        gm_vehicle_t v[1 + GW_LEGS * TW_KNOTS];
        gm_traffic_t list = { v, 0 };
        float worst = 0.0f, went = 0.0f, last[3] = { 0 }, top = 0.0f, was;
        int n, held = 0, tows = 0, id = 0, first = -1, over;
        gw_reset(s, &c);
        for (n = 0; n < 120; ++n) gw_step(s, &c, nobody, 0, 1.0f / 60.0f);
        gm_params_defaults(&moves);
        moves.seek_on = seek;
        gm_state_init(&extra);
        mg_params_defaults(MG_PRESET_FLOW, &p);
        mg_state_init(&g);
        memset(&in, 0, sizeof in);
        in.raycast = fl_ray;
        in.raycast_ctx = &open;
        in.on_ground = -1;
        in.dt_sec = dt;
        in.hook_pressed[0] = in.hook_held[0] = 1;
        for (k = 0; k < 3; ++k) {
            const float to = part ? 0.6f * c.knee[leg][k] + 0.4f * c.foot[leg][k] : c.body[k];
            g.pos[k] = to + (k == 2 ? -1.0f : 1.6f * (to - c.body[k]) + (part ? 0.0f : k == 0 ? 18.0f : -9.0f));
            last[k] = to - g.pos[k] - (k == 2 ? MG_BODY_HEIGHT : 0.0f);
        }
        in.cam_yaw_rad = atan2f(-last[0], last[1]);
        in.cam_pitch_rad = atan2f(last[2], hypotf(last[0], last[1]));
        for (n = 0; n < (int)(12.0f / dt); ++n) {
            memcpy(in.pos, g.pos, sizeof in.pos);
            memcpy(in.vel, g.vel, sizeof in.vel);
            list.count = tw_holds(i, &c, v);
            gm_step(&moves, &p, &in, 0, &list, &extra, &g, &g);
            in.hook_pressed[0] = 0;
            if (n == (int)(3.0f / dt)) gw_hit(s, &c, GW_KNEE, 0.0f);
            gw_step(s, &c, nobody, 0, dt);
            tows += (extra.events & GM_EVENT_TOW) != 0 || extra.towed_by;
            top = fmaxf(top, g.speed);
            if (g.hook[0].phase != MG_HOOK_ATTACHED || !extra.vehicle[0]) continue;
            id = extra.vehicle[0];
            if (first < 0) first = n;
            else went += dist3(last, g.hook[0].anchor);
            memcpy(last, g.hook[0].anchor, sizeof last);
            ++held;
            { /* How far off the skin of what it is in */
                float off = 1e9f, d[3];
                if (id < 100) {
                    for (k = 0; k < 3; ++k) d[k] = last[k] - c.body[k];
                    d[0] += sinf(c.yaw) * sinf(c.tilt) * d[2];
                    d[1] -= cosf(c.yaw) * sinf(c.tilt) * d[2];
                    off = fabsf(hypotf(d[0], d[1]) - 0.95f * s->size);
                } else {
                    const int l = (id - 100) % (GW_LEGS * TW_KNOTS) / TW_KNOTS;
                    for (over = 0; over <= 40; ++over) {
                        const float t = (float)over / 20.0f;
                        for (k = 0; k < 3; ++k) d[k] = t < 1.0f ? c.hip[l][k] + (c.knee[l][k] - c.hip[l][k]) * t : c.knee[l][k] + (c.foot[l][k] - c.knee[l][k]) * (t - 1.0f);
                        off = fminf(off, dist3(d, last));
                    }
                    off = fmaxf(0.0f, off - GW_LEG * s->size);
                }
                worst = fmaxf(worst, off);
            }
        }
        CHECK(held > (int)(10.5f / dt) && !tows && (part ? id >= 100 && (id - 100) / TW_KNOTS % GW_LEGS == leg : id == i + 1) && tw_of(id < 100 ? id : id - 0) == (id < 100 ? i : 0 * i + (id - 100) / 12), "walker %d, part %d, %.0f fps, aim %d: the hook holds for %.1f s in %d, %d tows", i, part, rates[r], seek, (float)held * dt, id, tows);
        CHECK(went > 8.0f && worst < (part ? 0.6f : 0.30f * s->size), "walker %d, part %d, %.0f fps, aim %d: it goes along %.0f m and stays on the skin (%.2f m off)", i, part, rates[r], seek, went, worst);
        CHECK(top < p.top_speed, "walker %d, part %d: no sling (%.0f m/s)", i, part, top);
        list.count = 0; /* Down: gone from the list */
        was = g.speed;
        memcpy(in.pos, g.pos, sizeof in.pos);
        memcpy(in.vel, g.vel, sizeof in.vel);
        gm_step(&moves, &p, &in, 0, &list, &extra, &g, &g);
        CHECK(g.hook[0].phase == MG_HOOK_READY && fabsf(g.speed - was) < 1.0f, "it lets go of one that is down, and the speed stays");
    }
}

/* Machine aim: one hook straight at the body and the reel held, from `bearing` round its plate. Whether the plate can be cut */
static int approach(mg_preset_id_t preset, int i, int guards, float bearing, float speed, int seek, float fps, float* lost) {
    static fl_world_t open;
    const gw_spec_t* s = &tw_specs[i];
    const float dt = 1.0f / fps;
    gw_walker_t c;
    gm_params_t moves;
    gm_state_t extra;
    mg_params_t p;
    mg_state_t g;
    mg_input_t in;
    gs_params_t gp;
    float at[3], out[3], a;
    int n, k;
    gw_reset(s, &c);
    if (guards) c.mood = GW_GUARD;
    memset(&moves, 0, sizeof moves);
    moves.tow_on = 1;
    moves.seek_on = seek;
    gm_state_init(&extra);
    mg_params_defaults(preset, &p);
    mg_state_init(&g);
    gs_params_default(&gp);
    gw_plate(s, &c, at, out);
    a = atan2f(out[1], out[0]) + bearing;
    g.pos[0] = c.body[0] + cosf(a) * 38.0f;
    g.pos[1] = c.body[1] + sinf(a) * 38.0f;
    g.pos[2] = s->height + 3.0f;
    g.vel[0] = -cosf(a) * speed;
    g.vel[1] = -sinf(a) * speed;
    memset(&in, 0, sizeof in);
    in.raycast = fl_ray;
    in.raycast_ctx = &open;
    in.on_ground = -1;
    in.dt_sec = dt;
    in.reel_held = in.hook_held[0] = in.hook_pressed[0] = 1;
    in.wish_forward = 1.0f;
    for (n = 0; n < (int)(3.0f / dt); ++n) {
        gm_vehicle_t v[1 + GW_LEGS * TW_KNOTS];
        gm_traffic_t list = { v, 0 };
        float body[3], dir[3], over, had, d = 0.0f, face = 0.0f, away = 0.0f, fast;
        const float x = c.body[0] - g.pos[0], y = c.body[1] - g.pos[1];
        list.count = tw_holds(i, &c, v);
        in.cam_yaw_rad = atan2f(-x, y);
        in.cam_pitch_rad = atan2f(c.body[2] - 1.0f - g.pos[2], hypotf(x, y));
        memcpy(in.pos, g.pos, sizeof in.pos);
        memcpy(in.vel, g.vel, sizeof in.vel);
        gm_step(&moves, &p, &in, 0, &list, &extra, &g, &g);
        in.hook_pressed[0] = 0;
        for (k = 0; k < 3; ++k) body[k] = g.pos[k] + (k == 2 ? MG_BODY_HEIGHT : 0.0f);
        had = size3(g.vel);
        gw_lead_round(s, &c, body, g.vel, dt);
        *lost = fmaxf(*lost, (had - size3(g.vel)) * fminf(1.0f, dt * 60.0f));
        over = gw_overlap(s, &c, body, dir);
        for (k = 0; k < 3 && over > 0.0f; ++k) { const float by = dir[k] * fminf(over, 12.0f * dt); g.pos[k] += by; body[k] += by; }
        gw_step(s, &c, body, 1, dt);
        gw_plate(s, &c, at, out);
        for (k = 0; k < 3; ++k) { d += (body[k] - at[k]) * (body[k] - at[k]); face += (body[k] - at[k]) * out[k]; away += (g.vel[k] - c.vel[k]) * out[k]; }
        d = sqrtf(d);
        fast = size3(g.vel);
        if (d < gp.reach + fminf(gp.reach_speed * fast, 2.0f) + s->plate * s->size && face >= 0.5f * d && away <= 0.7f * fast) return 1;
    }
    return 0;
}

static void test_aim(void) {
    int guards, f, id, k, i;
    for (guards = 0; guards < 2; ++guards) for (f = 0; f < 4; f += f == 1 ? 2 : 1) {
        int cut[2] = { 0, 0 }, front = 0, n = 0, fronts = 0, seek;
        float lost = 0.0f;
        for (id = 0; id < MG_PRESET_COUNT; ++id) for (i = 0; i < TW_COUNT; ++i) for (k = -9; k <= 9; ++k) {
            if (abs(k) == 7) continue;
            if (abs(k) >= 8) { ++fronts; front += approach((mg_preset_id_t)id, i, guards, 0.34907f * (float)k, 25.0f, 1, rates[f], &lost); continue; }
            ++n;
            for (seek = 0; seek < 2; ++seek) cut[seek] += approach((mg_preset_id_t)id, i, guards, 0.34907f * (float)k, 25.0f, seek, rates[f], &lost);
        }
        CHECK(cut[1] > cut[0] && cut[1] > n / 2, "%.0f fps, %s: with machine aim the plate comes into reach %d of %d times, %d without", rates[f], guards ? "on guard" : "calm", cut[1], n, cut[0]);
        CHECK(front < fronts / 2, "%.0f fps, %s: from dead ahead %d of %d: no free hit", rates[f], guards ? "on guard" : "calm", front, fronts);
        CHECK(lost < 16.0f, "and no hard bump on the way (%.1f m/s)", lost);
        if (f == 1) printf("  machine aim, %s: the plate comes into reach %d of %d times, %d without; from dead ahead %d of %d; at most %.1f m/s lost at once\n", guards ? "on guard" : "calm", cut[1], n, cut[0], front, fronts, lost);
    }
    for (id = 0; id < MG_PRESET_COUNT; ++id) { /* With no preset it is in the way, also at the speed that one flies: a strong winch must not lift you over the plate */
        int cut[2] = { 0, 0 }, n = 0, seek, fast;
        float lost = 0.0f;
        mg_params_t p;
        mg_params_defaults((mg_preset_id_t)id, &p);
        for (fast = 0; fast < 2; ++fast) for (guards = 0; guards < 2; ++guards) for (i = 0; i < TW_COUNT; ++i) for (k = -6; k <= 6; k += 2, ++n)
            for (seek = 0; seek < 2; ++seek) cut[seek] += approach((mg_preset_id_t)id, i, guards, 0.34907f * (float)k, fast ? 0.55f * p.top_speed : 25.0f, seek, 60.0f, &lost);
        CHECK(cut[1] > cut[0] && cut[1] > n / 2, "%s: with machine aim the plate comes into reach %d of %d times, %d without", mg_preset_name((mg_preset_id_t)id), cut[1], n, cut[0]);
    }
}

static void test_round(void) {
    pd_run_t r;
    gw_walker_t w[TW_COUNT];
    const float far[3] = { 0.0f, -318.0f, 200.0f };
    int i, k, said[TW_COUNT] = { 0 };
    float was;
    tw_restart(&r, w);
    was = w[0].along;
    tw_step(&r, w, far, NULL, NULL, 0.5f, said);
    CHECK(r.left == TW_COUNT && w[0].along == was, "they wait for the clock, so that every round is the same");
    pd_update(&r, 1, 0.1f);
    tw_step(&r, w, far, NULL, NULL, 0.2f, said);
    CHECK(w[0].along > was && !r.done, "and set off with it");
    for (i = 0; i < TW_COUNT; ++i) {
        gw_hit(&tw_specs[i], &w[i], GW_KNEE, 0.0f);
        for (k = 0; k < 40; ++k) gw_step(&tw_specs[i], &w[i], far, 0, 0.1f);
        gw_hit(&tw_specs[i], &w[i], GW_PLATE, 1.0f);
        tw_step(&r, w, far, NULL, NULL, 0.1f, said);
        CHECK(w[i].mood == GW_DOWN && pd_update(&r, 0, 0.5f) == (i == TW_COUNT - 1), "%d left", r.left);
    }
    CHECK(r.done && r.left == 0, "all down");
}

/* Checked are rounds of 3 min, which is plenty to see that they can be beaten */
static void report(const fl_world_t* w, int seeds, int check, const char* only) {
    static const int order[7] = { MG_PRESET_FLOW, MG_PRESET_PULSE, MG_PRESET_PENDULUM, MG_PRESET_NIMBLE, MG_PRESET_GLIDE, MG_PRESET_HEAVY, MG_PRESET_STORM };
    int i, a, k;
    if (!check) printf("| Preset | Hooks | All eight down in 6 min | Time, middle | Down on average | Speed of the hits | Lost at once, deep, stuck |\n");
    for (i = 0; i < 7; ++i) for (a = 0; a < 3; ++a) { /* By hand, automatic, and by hand with machine aim */
        float time[32], speed = 0.0f, lost = 0.0f, deep = 0.0f, stuck = 0.0f;
        int done = 0, down = 0;
        if (only && strcmp(only, mg_preset_name((mg_preset_id_t)order[i]))) continue;
        for (k = 0; k < seeds; ++k) {
            const dp_result_t r = dp_round(w, DP_WALKERS, (mg_preset_id_t)order[i], a == 1, a == 2 ? DP_SIMPLE : DP_NEVER, a == 2, rates[k % 3], check ? 180.0f : 360.0f, 7u * (unsigned)k + 1u);
            int j = k;
            done += r.down == TW_COUNT;
            down += r.down;
            speed += r.damage_speed / (float)seeds;
            lost = fmaxf(lost, r.lost);
            deep = fmaxf(deep, r.deep);
            stuck = fmaxf(stuck, r.stuck);
            while (j > 0 && time[j - 1] > r.time) { time[j] = time[j - 1]; --j; }
            time[j] = r.time;
        }
        if (check) {
            CHECK((float)down / (float)seeds >= (a == 2 ? 0.5f : 1.0f), "%s, %d: %d down in %d rounds", mg_preset_name((mg_preset_id_t)order[i]), a, down, seeds);
            CHECK(lost < 16.0f && stuck < 1.0f, "%s, %d: %.1f m/s lost at once, stuck %.1f s", mg_preset_name((mg_preset_id_t)order[i]), a, lost, stuck);
        } else printf("| %s | %s | %d of %d | %.0f s | %.1f | %.0f m/s | %.1f m/s, %.1f m, %.1f s |\n", mg_preset_name((mg_preset_id_t)order[i]), a == 2 ? "With machine aim" : a ? "Automatic" : "By hand", done, seeds, time[seeds / 2], (float)down / (float)seeds, speed, lost, deep, stuck);
    }
}

int main(int argc, char** argv) {
    static fl_world_t w;
    const char* part = argc > 1 ? argv[1] : "";
    w.count = pt_build(w.box);
    if (!strcmp(part, "--report")) {
        report(&w, 12, 0, argc > 2 ? argv[2] : NULL);
        return 0;
    }
    if (!*part || !strcmp(part, "--rules")) {
        test_paths(&w);
        test_feet();
        test_turning();
        test_rates();
        test_reach();
        test_hits();
        test_slashes();
        test_round();
    }
    if (!*part || !strcmp(part, "--touch")) test_touch();
    if (!*part || !strcmp(part, "--hooks")) test_hook();
    if (!*part || !strcmp(part, "--aim")) test_aim();
    if (!*part || !strcmp(part, "--pilot")) report(&w, 2, 1, argc > 2 ? argv[2] : NULL);
    printf("gear_walkers %s: %d passed, %d failed\n", part, g_pass, g_fail);
    return g_fail ? 1 : 0;
}
