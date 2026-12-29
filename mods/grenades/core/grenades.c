#include "grenades.h"

#include <math.h>
#include <string.h>

#define M GN_METERS_PER_UNIT
#define FALL 750.0f          /* units per second^2 */
#define OFF_SURFACE 0.05f    /* meters: a blast is asked for from just off the wall it sits on */
static const float kUp[3] = {0.0f, 0.0f, 1.0f};

/* game data */
#define BOUNCES(shallow, sharp) .bounce_shallow = shallow, .bounce_sharp = sharp, .bounce_along = 0.5f, .bounce_random = 0.2f, .roll_per_sec = 0.1f
static const gn_type kTypes[GN_COUNT] = {
    [GN_FRAG] = {
        .key = "frag", .name = "Frag Grenade", .effect = GN_BLAST,
        .pull_sec = 0.35f, .toss_sec = 0.33f, .max_cook_sec = 3.25f, .cooks = 1, .carried = 2, .recharge_sec = 15.0f,
        .speed_u = 1100.0f, .lift_deg = 8.0f, .fall_u = FALL, .inherit_forward = 1.0f, .size_u = 4.0f, BOUNCES(0.5f, 0.3f),
        .fuse_sec = 3.25f, .contact_fuse_sec = -1.0f,
        .hit_damage = 10.0f, .hit_force = 500.0f,
        .blast_damage = 200.0f, .blast_damage_armour = 800.0f, .blast_inner_u = 5.0f, .blast_outer_u = 320.0f, .blast_force = 50000.0f,
    },
    [GN_ARC] = {
        .key = "arc", .name = "Arc Grenade", .effect = GN_BLAST,
        .pull_sec = 0.3f, .toss_sec = 0.33f, .max_cook_sec = 4.5f, .carried = 1, .recharge_sec = 12.5f,
        .speed_u = 1100.0f, .lift_deg = 8.0f, .fall_u = FALL, .inherit_forward = 1.0f, .size_u = 4.0f, BOUNCES(0.53f, 0.32f),
        .sticks = 1, .contact_fuse_sec = 0.75f,
        .hit_force = 3000.0f,
        .blast_damage = 40.0f, .blast_damage_armour = 400.0f, .blast_inner_u = 75.0f, .blast_outer_u = 350.0f, .blast_force = 3000.0f,
        .shock_sec = {1.5f, 2.5f}, .shock_fade_sec = {0.0f, 1.0f}, .shock_screen = {0.15f, 0.4f}, .shock_turn = 0.35f, .shock_walk = 0.5f,
    },
    [GN_FIRESTAR] = {
        .key = "firestar", .name = "Firestar", .effect = GN_FIRE,
        .pull_sec = 0.25f, .toss_sec = 0.35f, .max_cook_sec = 4.5f, .carried = 1, .recharge_sec = 22.22f,
        .speed_u = 2800.0f, .fall_u = 2.0f * FALL, .inherit_forward = 1.0f, .size_u = 2.0f, BOUNCES(0.5f, 0.3f),
        .sticks = 1, .sticks_to_people = 1, .contact_fuse_sec = -1.0f,
        .hit_damage = 15.0f, .hit_damage_armour = 70.0f, .hit_force = 3000.0f,
        .blast_damage = 30.0f, .blast_damage_armour = 60.0f, .blast_inner_u = 5.0f, .blast_outer_u = 120.0f,
        .area_first_sec = 0.0f, .area_tick_sec = 0.2f, .area_end_sec = 6.0f, .first_scale = 1.2f, .first_scale_armour = 2.5f,
    },
    [GN_GRAVITY_STAR] = {
        .key = "gravity", .name = "Gravity Star", .effect = GN_PULL,
        .pull_sec = 0.25f, .toss_sec = 0.35f, .max_cook_sec = 4.5f, .carried = 1, .recharge_sec = 18.18f,
        .speed_u = 2800.0f, .fall_u = 2.0f * FALL, .inherit_forward = 1.0f, .size_u = 2.0f, BOUNCES(0.5f, 0.3f),
        .sticks = 1, .sticks_to_people = 1, .contact_fuse_sec = -1.0f,
        .hit_damage = 75.0f, .hit_damage_armour = 150.0f, .hit_force = 3000.0f,
        .blast_damage = 25.0f, .blast_damage_armour = 800.0f, .blast_inner_u = 160.0f, .blast_outer_u = 160.0f, .blast_force = 50000.0f,
        .rise_at_sec = 0.8f, .rise_u = 60.0f, .rise_sec = 0.8f, .pull_end_sec = 2.8f, .blast_at_sec = 2.9f,
        .gentle = {0.0f, 300.0f, 32.0f, 128.0f, 1500.0f, 600.0f, 20000.0f, 0.0f},
        .strong = {150.0f, 300.0f, 32.0f, 128.0f, 2000.0f, 400.0f, 20000.0f, 0.0f},
    },
    [GN_SMOKE] = {
        .key = "smoke", .name = "Electric Smoke", .effect = GN_CLOUD,
        .pull_sec = 0.3f, .toss_sec = 0.2f, .max_cook_sec = 4.5f, .carried = 1, .recharge_sec = 18.18f,
        .speed_u = 1100.0f, .lift_deg = 8.0f, .fall_u = FALL, .size_u = 4.0f, BOUNCES(0.53f, 0.32f),
        .sticks = 1, .sticks_to_people = 1, .contact_fuse_sec = -1.0f,
        .blast_damage = 15.0f, .blast_damage_armour = 80.0f, .blast_inner_u = 50.0f, .blast_outer_u = 210.0f,
        .area_first_sec = 1.0f, .area_tick_sec = 0.1f, .area_end_sec = 5.0f, .first_scale = 1.0f, .first_scale_armour = 1.0f,
        .sight_sec = 4.5f, .sight_u = 180.0f,
    },
    [GN_SATCHEL] = {
        .key = "satchel", .name = "Satchel", .effect = GN_BLAST,
        .pull_sec = 0.2f, .toss_sec = 0.25f, .carried = 2, .recharge_sec = 20.0f,
        .speed_u = 750.0f, .lift_deg = 8.0f, .fall_u = FALL, .inherit_forward = 1.0f, .size_u = 6.0f, BOUNCES(0.5f, 0.3f),
        .sticks = 1, .contact_fuse_sec = -1.0f, .by_hand = 1, .chain_sec = 0.25f, .health = 15.0f,
        .hit_force = 500.0f,
        .blast_damage = 125.0f, .blast_damage_armour = 2200.0f, .blast_inner_u = 120.0f, .blast_outer_u = 250.0f, .blast_force = 50000.0f,
    },
};

const gn_type *gn_get(int kind) { return &kTypes[kind < 0 || kind >= GN_COUNT ? 0 : kind]; }

int gn_from_key(const char *key) {
    if (key)
        for (int i = 0; i < GN_COUNT; ++i) if (strcmp(key, kTypes[i].key) == 0) return i;
    return -1;
}

static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }

/* ---- The hand ---- */
void gn_hand_init(gn_hand *h, const gn_type *types) {
    memset(h, 0, sizeof(*h));
    if (!types) types = kTypes;
    for (int i = 0; i < GN_COUNT; ++i) h->have[i] = (float)types[i].carried;
}

int gn_hand_count(const gn_hand *h, int kind) { return kind < 0 || kind >= GN_COUNT ? 0 : (int)floorf(h->have[kind] + 1e-3f); }

static void phase(gn_hand *h, int to) {
    h->phase = to;
    h->clock_sec = 0.0f;
}

void gn_hand_step(gn_hand *h, const gn_type *types, const gn_hand_input *in, gn_hand_output *out) {
    memset(out, 0, sizeof(*out));
    if (!types) types = kTypes;
    if (!isfinite(in->dt_sec) || in->dt_sec <= 0.0f) return;
    if (h->kind < 0 || h->kind >= GN_COUNT) h->kind = 0;
    const gn_type *g = &types[h->kind];
    const float dt = fminf(in->dt_sec, PRJ_MAX_DT);

    for (int i = 0; i < GN_COUNT; ++i) {
        const float most = (float)types[i].carried;
        if (in->unlimited || types[i].recharge_sec <= 0.0f) h->have[i] = most;
        else h->have[i] = fminf(most, h->have[i] + dt / types[i].recharge_sec);
    }
    if (in->stop) phase(h, GN_READY);

    if (h->phase == GN_READY && in->pressed && !in->stop) {
        if (gn_hand_count(h, h->kind) < 1) out->events |= GN_HEV_NONE_LEFT;
        else phase(h, GN_PIN);
    }
    float left = dt;
    while (h->phase != GN_READY && left > 0.0f) {
        if (h->phase == GN_PIN) {
            const float need = g->pull_sec - h->clock_sec;
            if (left < need) { h->clock_sec += left; break; }
            left -= fmaxf(0.0f, need);
            phase(h, GN_HELD);
            h->pin_sec = 0.0f;
            out->events |= GN_HEV_PIN;
        }
        if (h->phase == GN_HELD) {
            if (in->held) {
                const float room = g->max_cook_sec > 0.0f ? g->max_cook_sec - h->pin_sec : 1e9f;
                if (left < room) {
                    h->pin_sec += left;
                    h->clock_sec += left;
                    break;
                }
                left -= fmaxf(0.0f, room);
                h->pin_sec += fmaxf(0.0f, room);
                out->events |= GN_HEV_FORCED;
            }
            phase(h, GN_TOSS);
        }
        if (h->phase == GN_TOSS) {
            const float need = g->toss_sec - h->clock_sec;
            if (left < need) {
                h->clock_sec += left;
                h->pin_sec += left;
                break;
            }
            left -= fmaxf(0.0f, need);
            h->pin_sec += fmaxf(0.0f, need);
            out->events |= GN_HEV_THROW;
            out->left_in_frame_sec = left;
            out->fuse_left_sec = g->fuse_sec > 0.0f ? fmaxf(0.001f, g->cooks ? g->fuse_sec - h->pin_sec : g->fuse_sec) : -1.0f;
            if (!in->unlimited) h->have[h->kind] = fmaxf(0.0f, h->have[h->kind] - 1.0f);
            phase(h, GN_READY);
        }
    }
    if ((h->phase == GN_HELD || h->phase == GN_TOSS) && g->cooks && g->fuse_sec > 0.0f) out->cook_frac = clamp01(h->pin_sec / g->fuse_sec);
}

/* ---- In the world ---- */
static prj_desc flight(const gn_type *g) {
    prj_desc d;
    memset(&d, 0, sizeof(d));
    d.speed = g->speed_u * M;
    d.accel[2] = -g->fall_u * M;
    d.inherit = 1.0f; /* of the part gn_throw() picks out */
    for (int i = 0; i < 4; ++i) d.size[i] = g->size_u * M;
    return d;
}

int gn_throw(const gn_type *g, int kind, const float hand[3], const float aim[3], const float vel[3], float fuse_left_sec, uint32_t seed, gn_live *l) {
    memset(l, 0, sizeof(*l));
    l->kind = kind;
    l->attached = -1;
    l->set_off_sec = l->rise_m = -1.0f;
    l->health = g->health;
    const float n = sqrtf(aim[0] * aim[0] + aim[1] * aim[1] + aim[2] * aim[2]);
    if (!(n > 0.0f) || !isfinite(n)) return 0;
    const float dir[3] = {aim[0] / n, aim[1] / n, aim[2] / n};
    float up_dir[3], own[3] = {0.0f, 0.0f, 0.0f};
    prj_lift(dir, kUp, g->lift_deg, up_dir);
    if (vel) prj_forward_speed(vel, dir, kUp, own);
    for (int i = 0; i < 3; ++i) own[i] *= g->inherit_forward;
    const prj_desc d = flight(g);
    return prj_throw(&d, hand, up_dir, own, g->fuse_sec > 0.0f ? fuse_left_sec : -1.0f, seed, &l->t);
}

float gn_contact_age(const gn_live *l) { return l->t.first_contact_sec < 0.0f ? -1.0f : l->t.st.age_sec - l->t.first_contact_sec; }

/* Between the module that flies it and the host, which only says what was met */
typedef struct relay { const gn_type *g; prj_touch_fn touch; void *user; int on; } relay;
static int relay_touch(void *user, const prj_sweep *s, prj_touch *out) {
    relay *r = (relay *)user;
    memset(out, 0, sizeof(*out));
    if (!r->touch || !r->touch(r->user, s, out)) return 0;
    r->on = out->action;
    const int stick = r->g->sticks && (out->action != GN_ON_PERSON || r->g->sticks_to_people);
    out->action = stick ? PRJ_STICKS : PRJ_BOUNCES;
    return 1;
}

static prj_blast blast_of(const gn_type *g) {
    const prj_blast b = {g->blast_damage, g->blast_damage_armour, g->blast_inner_u * M, g->blast_outer_u * M, g->blast_force * M};
    return b;
}
static prj_pull meters(prj_pull p) {
    p.inner *= M;
    p.outer *= M;
    p.brake_inner *= M;
    p.brake_outer *= M;
    p.accel *= M;
    p.top_speed *= M;
    p.brake *= M;
    p.brake_floor *= M;
    return p;
}

int gn_step(const gn_type *g, gn_live *l, float dt_sec, prj_touch_fn touch, void *user, gn_report *out) {
    memset(out, 0, sizeof(*out));
    out->blast = blast_of(g);
    out->first_scale = out->first_scale_armour = 1.0f;
    if (!isfinite(dt_sec) || dt_sec <= 0.0f) return 0;
    if (l->t.mode == PRJ_GONE) return out->events = GN_EV_GONE;

    const prj_desc d = flight(g);
    const prj_bounce b = {g->bounce_shallow, g->bounce_sharp, g->bounce_along, g->bounce_random, g->bounce_random, g->roll_per_sec, 200.0f * M, 20.0f * M, 0.002f};
    relay r = {g, touch, user, l->on};
    const float before = gn_contact_age(l);
    const int ev = prj_thrown_step(&d, &b, &l->t, dt_sec, NULL, relay_touch, &r);
    l->on = r.on;
    if (ev & (PRJ_TEV_BOUNCE | PRJ_TEV_STUCK)) out->events |= GN_EV_CONTACT;
    if (ev & PRJ_TEV_STUCK) {
        out->events |= GN_EV_STUCK;
        l->attached = l->on != GN_ON_WORLD ? l->t.last.id : -1;
        memcpy(l->base, l->t.st.pos, sizeof(l->base));
    }
    const int stuck = l->t.mode == PRJ_STUCK;
    const float clock = gn_contact_age(l);
    const int starts = clock >= 0.0f && before < 0.0f;
    for (int i = 0; i < 3; ++i) out->at[i] = l->t.st.pos[i] + (stuck && l->rise_m < 0.0f ? l->t.normal[i] * OFF_SURFACE : 0.0f);

    int blast = (ev & PRJ_TEV_FUSE) != 0;
    if (g->effect == GN_BLAST) {
        if (g->contact_fuse_sec >= 0.0f && clock >= g->contact_fuse_sec) blast = 1;
        if (l->set_off_sec >= 0.0f) {
            l->set_off_sec = fmaxf(0.0f, l->set_off_sec - dt_sec);
            if (l->set_off_sec <= 0.0f && (stuck || l->t.mode == PRJ_RESTING)) blast = 1;
        }
    } else if (clock >= 0.0f) {
        if (starts) out->events |= GN_EV_START;
        if (g->effect == GN_PULL) {
            memcpy(out->pull_at, l->t.st.pos, sizeof(out->pull_at));
            if (clock >= g->rise_at_sec && stuck) {
                if (l->rise_m < 0.0f) {
                    /* Off a surface it rises, on a target it stays. Not through a ceiling */
                    l->rise_m = l->on == GN_ON_WORLD ? g->rise_u * M : 0.0f;
                    prj_sweep s;
                    prj_touch t;
                    memset(&s, 0, sizeof(s));
                    memset(&t, 0, sizeof(t));
                    s.length = l->rise_m;
                    for (int i = 0; i < 3; ++i) {
                        s.dir[i] = l->t.normal[i];
                        s.from[i] = l->base[i] + s.dir[i] * 0.01f;
                        s.to[i] = s.from[i] + s.dir[i] * s.length;
                    }
                    if (s.length > 0.0f && touch && touch(user, &s, &t)) l->rise_m = fmaxf(0.0f, t.at - 0.05f);
                    out->events |= GN_EV_RISE;
                }
                if (l->on == GN_ON_WORLD) {
                    const float left = 1.0f - clamp01((clock - g->rise_at_sec) / g->rise_sec), up = 1.0f - left * left;
                    for (int i = 0; i < 3; ++i) {
                        l->t.st.pos[i] = l->base[i] + l->t.normal[i] * l->rise_m * up;
                        out->pull_at[i] = l->base[i] + l->t.normal[i] * l->rise_m;
                        out->at[i] = l->t.st.pos[i];
                    }
                }
            }
            out->pulling = clock < g->pull_end_sec;
            out->pull = meters(clock < g->rise_at_sec ? g->gentle : g->strong);
            if (clock >= g->blast_at_sec) blast = 1;
        } else {
            const prj_area a = {g->area_first_sec, g->area_tick_sec, g->area_end_sec};
            out->ticks = prj_area_due(&a, clock, l->ticks);
            if (out->ticks > 0) {
                out->events |= GN_EV_TICK;
                if (l->ticks == 0) out->first_scale = g->first_scale, out->first_scale_armour = g->first_scale_armour;
                l->ticks += out->ticks;
            }
            out->smoking = g->effect == GN_CLOUD && clock < g->sight_sec;
            out->smoke_m = g->sight_u * M * clamp01(0.35f + clock / 0.6f);
            if (clock >= fmaxf(g->area_end_sec, g->effect == GN_CLOUD ? g->sight_sec : 0.0f)) l->gone_off = 1;
        }
    }
    if (blast) {
        out->events |= GN_EV_BLAST | (g->shock_sec[1] > 0.0f ? GN_EV_SHOCK : 0);
        l->gone_off = 1;
    }
    if (l->gone_off) {
        l->t.mode = PRJ_GONE;
        out->pulling = 0;
        out->events |= GN_EV_GONE;
    }
    return out->events;
}

int gn_set_off(const gn_type *types, gn_live *const *lives, int count) {
    int n = 0;
    float at = 0.0f;
    if (!types) types = kTypes;
    for (int i = 0; i < count; ++i) {
        gn_live *l = lives[i];
        if (!types[l->kind].by_hand || l->t.mode == PRJ_GONE) continue;
        if (l->set_off_sec < 0.0f) l->set_off_sec = at;
        at += types[l->kind].chain_sec;
        n++;
    }
    return n;
}

int gn_damage(gn_live *l, float damage) {
    if (l->t.mode == PRJ_GONE || l->health <= 0.0f || !isfinite(damage) || damage <= 0.0f) return 0;
    l->health -= damage;
    if (l->health > 0.0f) return 0;
    l->t.mode = PRJ_GONE;
    return 1;
}

int gn_shock_at(const gn_type *g, float distance_m, gn_shock *out) {
    memset(out, 0, sizeof(*out));
    const float outer = g->blast_outer_u * M;
    if (g->shock_sec[1] <= 0.0f || !isfinite(distance_m) || distance_m >= outer) return 0;
    const float t = clamp01((outer - distance_m) / (0.5f * outer));
    out->sec = mixf(g->shock_sec[0], g->shock_sec[1], t);
    out->fade_sec = mixf(g->shock_fade_sec[0], g->shock_fade_sec[1], t);
    out->screen = mixf(g->shock_screen[0], g->shock_screen[1], t);
    out->turn = g->shock_turn;
    out->walk = g->shock_walk;
    return 1;
}

float gn_shock_strength(const gn_shock *s, float age) {
    if (age < 0.0f || age >= s->sec) return 0.0f;
    const float left = s->sec - age;
    return s->fade_sec > 0.0f && left < s->fade_sec ? left / s->fade_sec : 1.0f;
}
