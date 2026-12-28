#ifndef WALL_RIDE_H
#define WALL_RIDE_H
#ifdef __cplusplus
extern "C" {
#endif

typedef struct { float x, y, z; } WRVec;

typedef struct {
    float ride_speed, acceleration, max_speed, climb_speed;
    float jump_boost, jump_out, jump_up;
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
    float speed, age, gap, lock;
} WRState;

enum { WR_ATTACH = 1, WR_TURN = 2, WR_DETACH = 4, WR_JUMP = 8 };
typedef struct {
    WRVec velocity;
    int override_velocity, events;
} WROutput;

WRConfig wr_defaults(void);
/* Zero initialize state per player. Only apply velocity when override_velocity is set. */
WROutput wr_step(WRState *state, const WRConfig *config, const WRInput *input, float dt);

#ifdef __cplusplus
}
#endif
#endif
