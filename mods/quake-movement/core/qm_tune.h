/*
 * qm_tune.h - Player settings for qm_physics.h: a list to build a settings page from, with safe ranges, for every preset.
 *
 *   qm_params_t p;
 *   qmt_base(QM_PRESET_TITANFALL2, 0, &p);      the preset's own values
 *   qmt_set(&p, QMT_GRAVITY, 12.0f);            clamps, ignores NaN; safe at any time, also during a wall run or slide
 *
 * The presets themselves are never touched. Fields that are not in the list are rules of the game or timing details.
 */
#ifndef QM_TUNE_H
#define QM_TUNE_H

#include "qm_physics.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum qmt_id {
    QMT_RUN_SPEED = 0, QMT_SPRINT_SPEED, QMT_CROUCH_SPEED, QMT_GROUND_ACCEL, QMT_GROUND_ACCEL_ABS, QMT_FRICTION, QMT_STOP_SPEED,
    QMT_GROUND_DECEL, QMT_GROUND_FREE_DECEL,
    QMT_GRAVITY, QMT_JUMP_SPEED, QMT_AIR_JUMPS, QMT_AIR_JUMP_SPEED, QMT_AIR_JUMP_REDIRECT, QMT_AUTO_BHOP, QMT_COYOTE, QMT_JUMP_BUFFER,
    QMT_CROUCH_JUMP, QMT_LAND_JUMP_HEIGHT, QMT_HOP_LOSS, QMT_LAND_HOP_HEIGHT, QMT_LAND_HOP_LOSS,
    QMT_AIR_ACCEL, QMT_AIR_ACCEL_ABS, QMT_AIR_CAP, QMT_AIR_CONTROL, QMT_AIR_TURN,
    QMT_LURCH, QMT_LURCH_STRENGTH, QMT_LURCH_WINDOW, QMT_LURCH_FULL, QMT_LURCH_KEEP, QMT_LURCH_LIMIT,
    QMT_SLIDE, QMT_SLIDE_BOOST, QMT_SLIDE_BOOST_CAP, QMT_SLIDE_FRICTION, QMT_SLIDE_DECEL, QMT_SLIDE_KEEP, QMT_SLIDE_SLOPE,
    QMT_SLIDE_JUMP_BOOST, QMT_SLIDE_JUMP_SPEED, QMT_SLIDE_MIN, QMT_SLIDE_EXIT, QMT_SLIDE_COOLDOWN, QMT_SLIDE_MAX, QMT_SLIDE_STEER,
    QMT_WALL, QMT_WALL_TIME, QMT_WALL_SPEED, QMT_WALL_JUMP_OUT, QMT_WALL_JUMP_UP, QMT_WALL_JUMP_GAIN, QMT_WALL_ACCEL, QMT_WALL_FRICTION,
    QMT_WALL_LIFT, QMT_WALL_GRAVITY, QMT_WALL_CLIMB, QMT_WALL_REACH, QMT_WALL_MIN_SPEED, QMT_WALL_GRACE, QMT_WALL_TILT,
    QMT_DASH, QMT_DASH_SPEED, QMT_DASH_JUMP, QMT_DASH_COUNT, QMT_DASH_RECHARGE,
    QMT_BOUNCE, QMT_BOUNCE_PUSH, QMT_BOUNCE_UP,
    QMT_CROUCH_KICK, QMT_WALL_CROUCH,
    QMT_COUNT
} qmt_id;

typedef enum qmt_group { QMT_G_GROUND = 0, QMT_G_JUMP, QMT_G_AIR, QMT_G_LURCH, QMT_G_SLIDE, QMT_G_WALL, QMT_G_DASH, QMT_G_BOUNCE, QMT_GROUP_COUNT } qmt_group;
typedef enum qmt_kind { QMT_FLOAT = 0, QMT_INT, QMT_SWITCH } qmt_kind;

typedef struct qmt_setting {
    const char *key;      /* for settings files; never changes */
    const char *label;
    const char *format;   /* printf format with the unit, takes one double */
    const char *help;
    float lo, hi;
    int   group, kind, advanced;
} qmt_setting;

const qmt_setting *qmt_info(int id);          /* NULL for a bad id */
const char *qmt_group_name(int group);
int   qmt_group_switch(int group);            /* the setting that turns the whole group on, or -1 */
float qmt_get(const qm_params_t *p, int id);
int   qmt_set(qm_params_t *p, int id, float value); /* 0 and no change for a bad id or not a number */
/* The preset's own values. wall_run: a preset without wall runs gets Titanfall 2's wall values, switched off. */
void  qmt_base(qm_preset_id_t preset, int wall_run, qm_params_t *p);
/* 0: this preset never reads the value (it has another rule in its place). Pass the preset's own values. */
int   qmt_used(const qm_params_t *base, int id);

#ifdef __cplusplus
}
#endif
#endif /* QM_TUNE_H */
