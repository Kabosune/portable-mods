/*
 * gn_tune.h - Player settings for the grenades in grenades.h: a list to build a settings page from, and one call that turns
 * the chosen values into a changed copy of a grenade's data. The module's own numbers are never touched. A value left at its
 * default changes nothing at all.
 */
#ifndef GN_TUNE_H
#define GN_TUNE_H

#include "grenades.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum gnt_id {
    GNT_BLAST_DAMAGE = 0, GNT_BLAST_RADIUS, GNT_BLAST_INNER, GNT_PUSH, GNT_HIT_DAMAGE, GNT_ARMOUR_DAMAGE,
    GNT_FUSE, GNT_COOK, GNT_DURATION, GNT_TICK, GNT_START, GNT_SIGHT_SEC, GNT_SIGHT_M,
    GNT_PULL_STRENGTH, GNT_PULL_RADIUS, GNT_SHOCK_SEC, GNT_SHOCK_SLOW, GNT_CHAIN,
    GNT_SPEED, GNT_GRAVITY, GNT_LIFT, GNT_STICKY, GNT_STICK_PEOPLE, GNT_BOUNCE, GNT_THROW_TIME,
    GNT_CARRIED, GNT_RECHARGE,
    GNT_COUNT
} gnt_id;
typedef enum gnt_kind { GNT_FLOAT = 0, GNT_INT, GNT_SWITCH } gnt_kind;

typedef struct gnt_setting {
    const char *key;      /* for settings files; never changes */
    const char *label;
    const char *format;   /* printf format with the unit, takes one double */
    const char *help;
    float lo, hi;
    int   kind;           /* gnt_kind */
    int   advanced;       /* rarely needed: fold it away */
} gnt_setting;

/* On top of the values of each grenade. 1 = as they are, 0..3 */
typedef struct gnt_all { float blast, push; } gnt_all;

const gnt_setting *gnt_info(int id);          /* NULL for a bad id */
const char *gnt_label(int kind, int id);      /* some mean something else on some grenades */
int   gnt_has(int kind, int id);
float gnt_default(int kind, int id);
void  gnt_defaults(int kind, float v[GNT_COUNT]);
/* Clamped, whole where it has to be, exactly the default when it looks the same. 0 and no change for anything unusable */
int   gnt_set(int kind, float v[GNT_COUNT], int id, float value);
void  gnt_apply(int kind, const float v[GNT_COUNT], const gnt_all *all, gn_type *out); /* all may be NULL */

#ifdef __cplusplus
}
#endif
#endif /* GN_TUNE_H */
