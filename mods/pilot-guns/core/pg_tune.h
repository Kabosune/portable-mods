/*
 * pg_tune.h - Player settings for the guns in pilot_guns.h: a list to build a settings page from, and one call that
 * turns the chosen values into a changed copy of a gun's data. The module's own numbers are never touched.
 *
 *   float v[PGT_COUNT];                     one set per gun
 *   pgt_defaults(gun, v);                   the game's values, in the units of the list
 *   pgt_set(gun, v, PGT_CLIP, 40);          clamps, ignores NaN
 *   pgt_apply(gun, v, NULL, &my_gun);
 *   state.data = &my_gun;                   may change at any time, even while firing or reloading
 *
 * A value left at its default changes nothing at all: the copy keeps the exact bits of the module's data.
 */
#ifndef PG_TUNE_H
#define PG_TUNE_H

#include "pilot_guns.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum pgt_id {
    PGT_DAMAGE_NEAR = 0, PGT_DAMAGE_FAR, PGT_HEADSHOT, PGT_NEAR_M, PGT_FAR_M, PGT_DAMAGE_VERY_FAR, PGT_VERY_FAR_M,
    PGT_FIRE_RATE, PGT_SHOT_GAP, PGT_RATE_MAX, PGT_SPEEDUP, PGT_BOLT_WAIT, PGT_CHARGE, PGT_CHARGE_AUTO, PGT_CHARGE_FADE,
    PGT_CLIP, PGT_LIMITED_SPARE, PGT_REFILL_RATE, PGT_REFILL_DELAY, PGT_BURST_COUNT, PGT_BURST_DELAY,
    PGT_PATTERN, PGT_BOLT_SPEED, PGT_BOLT_DROP, PGT_BOLT_SIZE, PGT_BOLT_LIFE,
    PGT_GRAVITY, PGT_NEEDS_AIM, PGT_NEEDS_LOCK, PGT_LOCK_TIME, PGT_LOCK_RANGE, PGT_HOMING, PGT_TOP_SPEED,
    PGT_BLAST_DAMAGE, PGT_BLAST_RADIUS, PGT_BLAST_INNER, PGT_BLAST_PUSH, PGT_FUSE, PGT_STICKY, PGT_BOUNCE, PGT_MAGNET,
    PGT_ZAP_DAMAGE, PGT_ZAP_RANGE, PGT_ZAP_GAP, PGT_ARMOUR_DAMAGE,
    PGT_RECOIL_UP, PGT_RECOIL_SIDE, PGT_RECOIL_SETTLE,
    PGT_BLAST_WIDTH, PGT_SPREAD_STAND, PGT_SPREAD_AIR, PGT_SPREAD_RUN, PGT_SPREAD_SPRINT, PGT_SPREAD_CROUCH, PGT_SPREAD_WALLRUN, PGT_SPREAD_AIMED,
    PGT_SPREAD_GROW, PGT_SPREAD_GROW_MAX, PGT_SPREAD_SHRINK,
    PGT_ZOOM, PGT_AIM_IN, PGT_AIM_MOVE, PGT_AIM_OUT,
    PGT_RELOAD, PGT_RELOAD_EMPTY, PGT_RELOAD_ROUND, PGT_RELOAD_END, PGT_DEPLOY, PGT_HOLSTER, PGT_RAISE,
    PGT_COUNT
} pgt_id;

typedef enum pgt_group { PGT_G_DAMAGE = 0, PGT_G_FIRING, PGT_G_BOLTS, PGT_G_BLAST, PGT_G_RECOIL, PGT_G_SPREAD, PGT_G_AIMING, PGT_G_RELOAD, PGT_GROUP_COUNT } pgt_group;
typedef enum pgt_kind { PGT_FLOAT = 0, PGT_INT, PGT_SWITCH } pgt_kind;

typedef struct pgt_setting {
    const char *key;      /* for settings files; never changes */
    const char *label;
    const char *format;   /* printf format with the unit, takes one double (whole numbers and switches too) */
    const char *help;
    float lo, hi;
    int   group;          /* pgt_group */
    int   kind;           /* pgt_kind */
    int   advanced;       /* rarely needed: fold it away */
} pgt_setting;

/* On top of the per-gun values, for all guns. 1 = as they are, 0..3. damage is for hits, blast and push for explosions */
typedef struct pgt_all { float damage, recoil, spread, blast, push; } pgt_all;

const pgt_setting *pgt_info(int id);          /* NULL for a bad id */
const char *pgt_group_name(int group);
int   pgt_has(int gun, int id);               /* 0: this gun has no such thing (burst on a gun without one, ...) */
float pgt_default(int gun, int id);
void  pgt_defaults(int gun, float v[PGT_COUNT]);
/* Stores a value: clamped to lo..hi, whole for PGT_INT, and exactly the default when it is within the display's rounding of
 * it. Not a number, a bad id, or a setting this gun lacks: nothing changes and the result is 0. */
int   pgt_set(int gun, float v[PGT_COUNT], int id, float value);
/* `all` may be NULL. Values out of range are clamped here too, so the result is always safe to fire. */
void  pgt_apply(int gun, const float v[PGT_COUNT], const pgt_all *all, pg_gun *out);

#ifdef __cplusplus
}
#endif
#endif /* PG_TUNE_H */
