/*
 * smart_lock.h - Pure-C11 lock-on: gathers locks on targets near the crosshair and hands out the shots of a burst.
 *
 * Knows nothing about guns, so a pistol that fires bullets and a launcher that fires homing rockets can both use it.
 * The host brings the targets and answers "is there a clear line"; the shots and what they do stay with the host.
 *
 * Units: any length unit, the same one everywhere (sl_cfg_smart_pistol() takes the length of an inch in it), seconds,
 * degrees. Axes: any; target boxes are aligned with the host's axes.
 *
 * Call sl_step() once per rendered frame with the real frame time.
 */
#ifndef SMART_LOCK_H
#define SMART_LOCK_H

#ifdef __cplusplus
extern "C" {
#endif

#define SL_MAX_TRACKED 8
#define SL_MAX_BURST   12

typedef struct sl_cfg {
    float range;                 /* eye to the nearest point of the target's box */
    float keep_range;            /* added for a target already held */
    float angle_deg;             /* search angle, as the weapon file gives it: about the full width */
    float start_share;           /* a new target must be within this share of the region */
    float near_sec, far_sec;     /* time for one lock, point blank and at full range */
    float weak_near_sec, weak_far_sec; /* the same for targets marked weak */
    float new_target_sec;        /* at least this long between the starts of two targets */
    float hold_sec;              /* a target out of sight keeps its locks this long, then they drain */
    int   max_charging;          /* targets that gather locks at the same time */
    int   max_burst;
    float damage;                /* of one shot: decides how many locks a target takes */
    float weak_damage_scale;
    int   fixed_locks;           /* 0 = as many as kill the target. Above 0: this many on every target */
} sl_cfg;

typedef struct sl_target {
    int   id;                    /* the same number every frame, 0 or more */
    int   visible;               /* clear line from the eye to lock_point (or the line ends on this target) */
    int   weak;                  /* foot soldier and the like: faster, fewer locks */
    float max_health;
    float lock_point[3];         /* where the shots go, usually the chest */
    float box_center[3], box_half[3];
} sl_target;

typedef struct sl_view {
    float eye[3], forward[3], right[3], up[3]; /* forward = where the crosshair points */
} sl_view;

typedef struct sl_input {
    float   dt_sec;
    sl_view view;
    int     searching;           /* 0 clears every lock: reloading, empty, gun not up */
    int     trigger_waiting;     /* a pull is waiting for the gun: finished locks do not drain */
} sl_input;

typedef struct sl_lock {
    int   id;
    float progress;              /* in locks: 1.6 = one lock and 0.6 of the next */
    int   need;                  /* locks that kill it */
    int   seen;                  /* in the region and in sight this frame */
    float unseen_sec;
    float angle_deg;             /* from the crosshair to the nearest edge of its box */
    float distance;
} sl_lock;

typedef struct sl_state {
    int     count;
    sl_lock lock[SL_MAX_TRACKED]; /* best first */
    float   wait_sec;             /* until another target may start */
    int     burst_count;
    int     burst[SL_MAX_BURST];  /* id of the target of each shot */
} sl_state;

enum { SL_EV_LOCK = 1 << 0, SL_EV_FULL = 1 << 1 }; /* one more lock finished; a target got its last one */

void sl_cfg_smart_pistol(sl_cfg *cfg, float unit);
/* One lock on one target, as a rocket launcher needs it */
void sl_cfg_launcher(sl_cfg *cfg, float unit, float range, float angle_deg, float near_sec, float far_sec);

/* The values a player may change, for a settings page. Lengths are shown in meters; `unit` = an inch in the host's unit, as
 * in sl_cfg_smart_pistol(). Changing them while locking is safe. */
typedef enum sl_setting_id {
    SLS_RANGE = 0, SLS_ANGLE, SLS_NEAR_SEC, SLS_FAR_SEC, SLS_LOCKS, SLS_TARGETS, SLS_BURST, SLS_HOLD_SEC, SLS_NEXT_SEC, SLS_COUNT
} sl_setting_id;
typedef struct sl_setting {
    const char *key, *label, *format, *help; /* format: printf with the unit, one double */
    float lo, hi;
    int   whole, advanced;
} sl_setting;
const sl_setting *sl_info(int id); /* NULL for a bad id */
float sl_get(const sl_cfg *cfg, int id, float unit);
int   sl_set(sl_cfg *cfg, int id, float value, float unit); /* clamps; 0 and no change for a bad id or not a number */

/* Half-angles of the search circle: to keep a target, and to start one */
float sl_keep_angle_deg(const sl_cfg *cfg);
float sl_start_angle_deg(const sl_cfg *cfg);
int   sl_locks_needed(const sl_cfg *cfg, float max_health, int weak);
float sl_lock_sec(const sl_cfg *cfg, float distance, int weak);

void sl_clear(sl_state *st); /* also when the gun is put away */
/* Returns SL_EV_* flags. Does nothing when dt is not finite or <= 0. */
int  sl_step(const sl_cfg *cfg, sl_state *st, const sl_input *in, const sl_target *targets, int count);

/* Shots the trigger would fire now: every finished lock on every target. 0 = no lock, fire normally. */
int  sl_shots(const sl_cfg *cfg, const sl_state *st);
/* At the first shot: writes down who gets which shot, all of the best target's first. Returns the number of shots. */
int  sl_begin_burst(const sl_cfg *cfg, sl_state *st);
/* Target of shot `index`, or -1. Call sl_clear() after the last one. */
int  sl_burst_target(const sl_state *st, int index);

#ifdef __cplusplus
}
#endif
#endif /* SMART_LOCK_H */
