#include "gn_tune.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define M GN_METERS_PER_UNIT
#define FALL 750.0f

static const gnt_setting kSettings[GNT_COUNT] = {
    [GNT_BLAST_DAMAGE]  = {"blast_damage", "Blast Damage", "%.0f", "In the middle. It gets weaker towards the edge.", 0, 500, GNT_INT, 0},
    [GNT_BLAST_RADIUS]  = {"blast_radius", "Blast Radius", "%.1f m", "Nothing is hurt past this.", 0.2f, 25, GNT_FLOAT, 0},
    [GNT_BLAST_INNER]   = {"blast_inner", "Full Damage Up To", "%.1f m", "From here on it gets weaker. Never more than the radius.", 0, 25, GNT_FLOAT, 1},
    [GNT_PUSH]          = {"push", "Push", "%.2fx", "How hard the blast throws people, you included.", 0, 10, GNT_FLOAT, 0},
    [GNT_HIT_DAMAGE]    = {"hit_damage", "Direct Hit", "%.0f", "Damage of the grenade itself when it hits someone.", 0, 500, GNT_INT, 0},
    [GNT_ARMOUR_DAMAGE] = {"armour_damage", "Damage to Armour", "%.2fx", "Only for the armoured target.", 0, 5, GNT_FLOAT, 1},
    [GNT_FUSE]          = {"fuse", "Fuse", "%.2f s", "Until it goes off.", 0.05f, 10, GNT_FLOAT, 0},
    [GNT_COOK]          = {"cook", "Cooking", "%.0f", "On: the fuse already runs while you hold it. Too long and it goes off in your hand.", 0, 1, GNT_SWITCH, 0},
    [GNT_DURATION]      = {"duration", "Lasts", "%.1f s", "How long it stays.", 0.5f, 30, GNT_FLOAT, 0},
    [GNT_TICK]          = {"tick", "Time Between Hits", "%.2f s", "It hurts everyone inside again after this long.", 0.05f, 2, GNT_FLOAT, 1},
    [GNT_START]         = {"start", "Hurts After", "%.1f s", "Before that you can run through it.", 0, 5, GNT_FLOAT, 1},
    [GNT_SIGHT_SEC]     = {"sight", "Blocks Sight For", "%.1f s", "How long the cloud stays thick.", 0, 30, GNT_FLOAT, 0},
    [GNT_SIGHT_M]       = {"sight_size", "Cloud Size", "%.1f m", "Radius of the smoke you see.", 0.5f, 20, GNT_FLOAT, 0},
    [GNT_PULL_STRENGTH] = {"pull", "Pull Strength", "%.2fx", "How hard it draws people in. 0 = not at all.", 0, 4, GNT_FLOAT, 0},
    [GNT_PULL_RADIUS]   = {"pull_radius", "Pull Radius", "%.1f m", "How far the pull reaches.", 0.5f, 30, GNT_FLOAT, 0},
    [GNT_SHOCK_SEC]     = {"shock_time", "Shock Length", "%.2fx", "How long the shock lasts.", 0, 5, GNT_FLOAT, 0},
    [GNT_SHOCK_SLOW]    = {"shock_slow", "Shock Strength", "%.2fx", "How much it slows walking and turning.", 0, 2, GNT_FLOAT, 0},
    [GNT_CHAIN]         = {"chain", "Time Between Two", "%.2f s", "Set off together, they go off one after the other.", 0, 2, GNT_FLOAT, 1},
    [GNT_SPEED]         = {"speed", "Throw Speed", "%.1f m/s", "How fast it leaves your hand. Your own forward speed comes on top.", 2, 200, GNT_FLOAT, 0},
    [GNT_GRAVITY]       = {"gravity", "Gravity", "%.2fx", "How hard it falls. 0 = dead straight.", 0, 4, GNT_FLOAT, 0},
    [GNT_LIFT]          = {"lift", "Throw Angle", "%.0f deg", "How far above your aim it leaves.", 0, 45, GNT_FLOAT, 1},
    [GNT_STICKY]        = {"sticky", "Sticky", "%.0f", "On: stays where it hits. Off: bounces.", 0, 1, GNT_SWITCH, 0},
    [GNT_STICK_PEOPLE]  = {"stick_people", "Sticks to People", "%.0f", "Off: it bounces off them.", 0, 1, GNT_SWITCH, 0},
    [GNT_BOUNCE]        = {"bounce", "Bounce", "%.2fx", "Speed kept when it bounces.", 0, 2, GNT_FLOAT, 1},
    [GNT_THROW_TIME]    = {"throw_time", "Throw Time", "%.2fx", "From the button to leaving your hand. 0 = at once.", 0, 3, GNT_FLOAT, 0},
    [GNT_CARRIED]       = {"carried", "Carried", "%.0f", "How many you have.", 1, 10, GNT_INT, 0},
    [GNT_RECHARGE]      = {"recharge", "Recharge", "%.1f s", "Until you get one back.", 0.5f, 60, GNT_FLOAT, 0},
};

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

const gnt_setting *gnt_info(int id) { return id < 0 || id >= GNT_COUNT ? NULL : &kSettings[id]; }

const char *gnt_label(int kind, int id) {
    const gn_type *g = gn_get(kind);
    if (!gnt_info(id)) return "";
    if (g->effect == GN_FIRE || g->effect == GN_CLOUD) {
        if (id == GNT_BLAST_DAMAGE) return "Damage Per Hit";
        if (id == GNT_BLAST_RADIUS) return "Area Size";
    }
    if (g->effect == GN_PULL && id == GNT_DURATION) return "Pulls For";
    if (g->contact_fuse_sec >= 0.0f && id == GNT_FUSE) return "Goes Off After Contact";
    return kSettings[id].label;
}

int gnt_has(int kind, int id) {
    if (kind < 0 || kind >= GN_COUNT || id < 0 || id >= GNT_COUNT) return 0;
    const gn_type *g = gn_get(kind);
    switch (id) {
    case GNT_PUSH:          return g->blast_force > 0.0f;
    case GNT_HIT_DAMAGE:    return g->hit_damage > 0.0f;
    case GNT_FUSE:          return g->fuse_sec > 0.0f || g->contact_fuse_sec >= 0.0f;
    case GNT_COOK:          return g->cooks;
    case GNT_DURATION:      return g->effect != GN_BLAST;
    case GNT_TICK:          return g->area_tick_sec > 0.0f;
    case GNT_START:
    case GNT_SIGHT_SEC:
    case GNT_SIGHT_M:       return g->effect == GN_CLOUD;
    case GNT_PULL_STRENGTH:
    case GNT_PULL_RADIUS:   return g->effect == GN_PULL;
    case GNT_SHOCK_SEC:
    case GNT_SHOCK_SLOW:    return g->shock_sec[1] > 0.0f;
    case GNT_CHAIN:         return g->by_hand;
    case GNT_STICKY:        return g->effect == GN_BLAST || g->effect == GN_FIRE;
    case GNT_STICK_PEOPLE:  return g->effect != GN_CLOUD;
    case GNT_BOUNCE:        return !g->sticks;
    default:                return 1;
    }
}

float gnt_default(int kind, int id) {
    const gn_type *g = gn_get(kind);
    switch (id) {
    case GNT_BLAST_DAMAGE: return g->blast_damage;
    case GNT_BLAST_RADIUS: return g->blast_outer_u * M;
    case GNT_BLAST_INNER:  return g->blast_inner_u * M;
    case GNT_HIT_DAMAGE:   return g->hit_damage;
    case GNT_FUSE:         return g->fuse_sec > 0.0f ? g->fuse_sec : fmaxf(0.0f, g->contact_fuse_sec);
    case GNT_COOK:         return g->cooks ? 1.0f : 0.0f;
    case GNT_DURATION:     return g->effect == GN_PULL ? g->pull_end_sec : g->area_end_sec;
    case GNT_TICK:         return g->area_tick_sec;
    case GNT_START:        return g->area_first_sec;
    case GNT_SIGHT_SEC:    return g->sight_sec;
    case GNT_SIGHT_M:      return g->sight_u * M;
    case GNT_PULL_RADIUS:  return g->strong.outer * M;
    case GNT_CHAIN:        return g->chain_sec;
    case GNT_SPEED:        return g->speed_u * M;
    case GNT_GRAVITY:      return g->fall_u / FALL;
    case GNT_LIFT:         return g->lift_deg;
    case GNT_STICKY:       return g->sticks ? 1.0f : 0.0f;
    case GNT_STICK_PEOPLE: return g->sticks_to_people ? 1.0f : 0.0f;
    case GNT_CARRIED:      return (float)g->carried;
    case GNT_RECHARGE:     return g->recharge_sec;
    default:               return id >= 0 && id < GNT_COUNT ? 1.0f : 0.0f;
    }
}

void gnt_defaults(int kind, float v[GNT_COUNT]) {
    for (int i = 0; i < GNT_COUNT; ++i) v[i] = gnt_default(kind, i);
}

/* Half of the last digit the format shows */
static float rounding(const gnt_setting *s) {
    const char *dot = strchr(s->format, '.');
    return 0.5f * powf(10.0f, dot ? -(float)atoi(dot + 1) : 0.0f);
}

static float checked(int kind, int id, float value) {
    const gnt_setting *s = &kSettings[id];
    const float def = gnt_default(kind, id);
    if (!isfinite(value)) return def;
    value = clampf(value, s->lo, s->hi);
    if (s->kind != GNT_FLOAT) value = floorf(value + 0.5f);
    return fabsf(value - def) <= rounding(s) * 1.001f ? def : value;
}

int gnt_set(int kind, float v[GNT_COUNT], int id, float value) {
    if (!gnt_has(kind, id) || !isfinite(value)) return 0;
    v[id] = checked(kind, id, value);
    return 1;
}

static void scale_pull(prj_pull *p, float strength, float reach) {
    p->accel *= strength;
    p->top_speed *= fminf(2.0f, sqrtf(strength));
    p->brake *= fminf(1.0f, strength);
    p->inner *= reach;
    p->outer *= reach;
    p->brake_inner *= fminf(1.0f, reach);
    p->brake_outer *= fminf(1.0f, reach);
}

void gnt_apply(int kind, const float v[GNT_COUNT], const gnt_all *all, gn_type *out) {
    gn_type g = *gn_get(kind);
    float x[GNT_COUNT];
    int changed[GNT_COUNT];
    for (int i = 0; i < GNT_COUNT; ++i) {
        x[i] = gnt_has(kind, i) ? checked(kind, i, v[i]) : gnt_default(kind, i);
        changed[i] = x[i] != gnt_default(kind, i);
    }
    if (changed[GNT_BLAST_DAMAGE]) {
        g.blast_damage_armour *= x[GNT_BLAST_DAMAGE] / g.blast_damage;
        g.blast_damage = x[GNT_BLAST_DAMAGE];
    }
    if (changed[GNT_BLAST_RADIUS]) {
        g.blast_inner_u *= x[GNT_BLAST_RADIUS] / M / g.blast_outer_u;
        g.blast_outer_u = x[GNT_BLAST_RADIUS] / M;
    }
    if (changed[GNT_BLAST_INNER])  g.blast_inner_u = x[GNT_BLAST_INNER] / M;
    if (g.blast_inner_u > g.blast_outer_u) g.blast_inner_u = g.blast_outer_u;
    if (changed[GNT_PUSH])         g.blast_force *= x[GNT_PUSH];
    if (changed[GNT_HIT_DAMAGE]) {
        g.hit_damage_armour *= x[GNT_HIT_DAMAGE] / g.hit_damage;
        g.hit_damage = x[GNT_HIT_DAMAGE];
    }
    if (changed[GNT_ARMOUR_DAMAGE]) {
        g.blast_damage_armour *= x[GNT_ARMOUR_DAMAGE];
        g.hit_damage_armour *= x[GNT_ARMOUR_DAMAGE];
    }
    if (changed[GNT_COOK])         g.cooks = 0;
    if (changed[GNT_FUSE]) {
        if (g.fuse_sec > 0.0f) {
            if (g.max_cook_sec == g.fuse_sec) g.max_cook_sec = x[GNT_FUSE];
            g.fuse_sec = x[GNT_FUSE];
        } else g.contact_fuse_sec = x[GNT_FUSE];
    }
    if (!g.cooks)                  g.max_cook_sec = g.fuse_sec > 0.0f ? 0.0f : g.max_cook_sec;
    if (changed[GNT_DURATION]) {
        if (g.effect == GN_PULL) {
            g.blast_at_sec += x[GNT_DURATION] - g.pull_end_sec;
            g.pull_end_sec = x[GNT_DURATION];
        } else g.area_end_sec = x[GNT_DURATION];
    }
    if (changed[GNT_TICK])         g.area_tick_sec = x[GNT_TICK];
    if (changed[GNT_START])        g.area_first_sec = x[GNT_START];
    if (changed[GNT_SIGHT_SEC])    g.sight_sec = x[GNT_SIGHT_SEC];
    if (changed[GNT_SIGHT_M])      g.sight_u = x[GNT_SIGHT_M] / M;
    if (changed[GNT_PULL_STRENGTH] || changed[GNT_PULL_RADIUS]) {
        const float reach = x[GNT_PULL_RADIUS] / gnt_default(kind, GNT_PULL_RADIUS);
        scale_pull(&g.gentle, x[GNT_PULL_STRENGTH], reach);
        scale_pull(&g.strong, x[GNT_PULL_STRENGTH], reach);
    }
    if (changed[GNT_SHOCK_SEC])
        for (int i = 0; i < 2; ++i) {
            g.shock_sec[i] *= x[GNT_SHOCK_SEC];
            g.shock_fade_sec[i] *= x[GNT_SHOCK_SEC];
        }
    if (changed[GNT_SHOCK_SLOW]) {
        g.shock_turn = fminf(0.95f, g.shock_turn * x[GNT_SHOCK_SLOW]);
        g.shock_walk = fminf(0.95f, g.shock_walk * x[GNT_SHOCK_SLOW]);
    }
    if (changed[GNT_CHAIN])        g.chain_sec = x[GNT_CHAIN];
    if (changed[GNT_SPEED])        g.speed_u = x[GNT_SPEED] / M;
    if (changed[GNT_GRAVITY])      g.fall_u = x[GNT_GRAVITY] * FALL;
    if (changed[GNT_LIFT])         g.lift_deg = x[GNT_LIFT];
    if (changed[GNT_STICKY])       g.sticks = x[GNT_STICKY] > 0.5f;
    if (changed[GNT_STICK_PEOPLE]) g.sticks_to_people = x[GNT_STICK_PEOPLE] > 0.5f;
    if (changed[GNT_BOUNCE]) {
        g.bounce_shallow = fminf(1.0f, g.bounce_shallow * x[GNT_BOUNCE]);
        g.bounce_sharp = fminf(1.0f, g.bounce_sharp * x[GNT_BOUNCE]);
    }
    if (changed[GNT_THROW_TIME]) {
        g.pull_sec *= x[GNT_THROW_TIME];
        g.toss_sec *= x[GNT_THROW_TIME];
    }
    if (changed[GNT_CARRIED])      g.carried = (int)x[GNT_CARRIED];
    if (changed[GNT_RECHARGE])     g.recharge_sec = x[GNT_RECHARGE];

    const float blast = all && isfinite(all->blast) ? clampf(all->blast, 0.0f, 3.0f) : 1.0f;
    const float push = all && isfinite(all->push) ? clampf(all->push, 0.0f, 3.0f) : 1.0f;
    if (blast != 1.0f) {
        g.blast_damage *= blast;
        g.blast_damage_armour *= blast;
    }
    if (push != 1.0f) g.blast_force *= push;
    *out = g;
}
