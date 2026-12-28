#ifndef WALL_RIDE_H
#define WALL_RIDE_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct { float x, y, z; } WRVec;

typedef struct {
    float ride_speed, acceleration, max_speed, climb_speed;
    float jump_boost, jump_out, jump_up;
    float boost_limit;            /* wall jumps stop adding horizontal speed here */
    float max_normal_z, corner_cos, corner_hold, gap_time;
    float reattach_distance, lock_time;
    int jump_on_release;
} WRConfig;

typedef struct {
    WRVec position, velocity, wish; /* world space, Z up, horizontal wish */
    unsigned wall;                /* stable surface ID, zero for no hit */
    WRVec normal;                 /* outward */
    int grounded, held, jump_pressed, cancel;
} WRInput;

typedef struct {
    unsigned wall, last_wall;
    WRVec normal, exit_position;
    float speed, age, gap, lock, stall;
} WRState;

enum { WR_ATTACH = 1, WR_TURN = 2, WR_DETACH = 4, WR_JUMP = 8 };
typedef struct {
    WRVec velocity;
    int override_velocity, events;
} WROutput;

WRConfig wr_defaults(void);

/* One menu row and config entry per field of WRConfig. */
typedef struct {
    const char *key, *label, *unit, *help;
    size_t offset;                /* float, or int when toggle is set */
    float min_value, max_value;
    int toggle;
} WRSetting;
const WRSetting *wr_settings(int *count);
float wr_setting_get(const WRConfig *config, const WRSetting *setting);
void wr_setting_set(WRConfig *config, const WRSetting *setting, float value); /* clamped, ignores non-finite */
/* Makes any config usable: fields clamped to their ranges, speed limits put in order. */
void wr_sanitize(WRConfig *config);

/* Zero initialize state per player. Only apply velocity when override_velocity is set. */
WROutput wr_step(WRState *state, const WRConfig *config, const WRInput *input, float dt);

#ifdef __cplusplus
}
#endif
#endif
