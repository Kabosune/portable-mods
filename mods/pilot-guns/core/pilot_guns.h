/*
 * pilot_guns.h - Pure-C11 gunplay core for 31 fast movement-shooter guns.
 *
 * Covers fire cadence, bursts, speed-up, charging, bolt action, magazines and
 * reloads (with checkpoints or shell by shell), a magazine that refills itself
 * and overheats, hip and aimed spread, fixed bolt patterns, a cone blast,
 * spring recoil shared between camera and gun, aim-down-sights timing and zoom,
 * raise / swap times, and damage falloff. The host keeps the camera, the ray
 * casts, flying bolts, grenades and explosions (see mods/projectiles), hit zones, health, models and sound.
 *
 * Units: gun data stays in the units it was tuned in, and every field name
 * says which: _u = game units (1 unit = 1 inch), _sec, _deg, _per_sec.
 * Everything the host passes in or gets out is meters, seconds and degrees.
 *
 * Angles: [0] = pitch, + is up. [1] = yaw, + is right. [2] = roll, + leans right.
 *
 * Stepping: call pg_step() once per rendered frame with real frame time. Shots
 * are placed at their exact time inside the frame, so cadence, recoil and
 * reloads do not depend on the frame rate.
 *
 * Zero OS or third-party dependencies. Compiles cleanly under C11 with strict warnings.
 */

#ifndef PILOT_GUNS_H
#define PILOT_GUNS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PG_METERS_PER_UNIT 0.0254f /* 1 game unit = 1 inch */
#define PG_BASE_FOV_DEG    70.0f   /* unzoomed FOV that zoom_fov_deg is relative to */
#define PG_RUN_SPEED_U     173.5f  /* full (non-sprint) run speed, for the stand -> run spread blend */
#define PG_CROUCH_SEC      0.2f    /* time to get fully into or out of a crouch */
#define PG_MAX_SHOTS       8       /* most shots one pg_step() can return */
#define PG_MAX_DT          0.25f   /* longer frames are cut to this */
#define PG_RELOAD_STAGES   5       /* most checkpoints in one reload */
#define PG_MAX_BOLTS       8       /* most bolts in one shot's pattern */

typedef enum pg_gun_id {
    PG_CAR = 0, PG_ALTERNATOR, PG_R97, PG_VOLT,   /* SMGs */
    PG_RE45, PG_P2016, PG_WINGMAN,                /* pistols */
    PG_R201, PG_FLATLINE, PG_HEMLOK, PG_G2A5,     /* rifles */
    PG_SMART_PISTOL,                              /* pistol; its lock-on is in smart_lock.h */
    /* New guns go to the end, so saved ids stay valid. pg_gun.gun_class sorts them */
    PG_R101, PG_SPITFIRE, PG_LONGBOW, PG_DEVOTION, PG_CHARGE_RIFLE, PG_EVA8,
    PG_WINGMAN_ELITE, PG_KRABER, PG_MOZAMBIQUE, PG_MASTIFF, PG_DOUBLE_TAKE, PG_LSTAR,
    PG_EPG, PG_SOFTBALL, PG_SIDEWINDER, PG_COLD_WAR, PG_MGL, PG_THUNDERBOLT, PG_ARCHER,
    PG_GUN_COUNT
} pg_gun_id;

typedef enum pg_class { PG_CLASS_SMG = 0, PG_CLASS_PISTOL, PG_CLASS_RIFLE, PG_CLASS_LMG, PG_CLASS_SHOTGUN, PG_CLASS_SNIPER, PG_CLASS_LAUNCHER, PG_CLASS_COUNT } pg_class;
typedef enum pg_shell { PG_SHELL_BOLT = 0, PG_SHELL_GRENADE, PG_SHELL_ROCKET } pg_shell; /* what flies */
typedef enum pg_fire_mode { PG_FIRE_AUTO = 0, PG_FIRE_SEMI, PG_FIRE_BURST } pg_fire_mode;

/* One spring axis: angle'' = -constant * angle - damping * angle' */
typedef struct pg_spring { float constant, damping; } pg_spring;

typedef struct pg_gun {
    const char *key;   /* short id for settings files */
    const char *name;
    pg_class     gun_class;
    pg_fire_mode fire_mode;

    /* Firing */
    float fire_rate_per_sec;
    int   burst_count;           /* 1 = no burst */
    float burst_delay_sec;       /* from the last shot of a burst to the next burst */
    int   fires_sprinting;       /* 1 = firing does not end the sprint and needs no raise first */
    int   clip_size, ammo_min_to_fire;
    int   spare_ammo;            /* rounds carried besides the magazine. 0 = endless, as in every gun here */
    int   ammo_per_shot;         /* 0 or 1 = one */
    int   no_magazine;           /* 1 = never reloads: every shot comes straight from the spare rounds (clip_size stays 1) */

    /* Rate that climbs while the trigger is held: from fire_rate_per_sec to this. 0 = it does not */
    float fire_rate_max_per_sec, speedup_sec;
    float speedup_cooldown_sec;  /* from the top rate back to the first one. 0 = at once */
    float rechamber_sec;         /* bolt action: on top of the time between shots, while rounds are left */

    /* Charge first, fire when the trigger is let go at full charge. 0 = no charge */
    float charge_sec, charge_drain_sec, charge_drain_delay_sec;
    int   charge_fires_itself;   /* 1 = goes off by itself when full */

    /* A magazine that fills up by itself. No normal reload; run dry, it overheats and must vent (reload_empty_sec). 0 = no */
    float refill_per_sec, refill_delay_sec;
    float overheat_pitch_deg, overheat_pitch_random_deg, overheat_yaw_deg, overheat_yaw_random_deg; /* its own kick, stored like the one below */
    float overheat_soft, overheat_hard, overheat_ads_scale;

    /* Flying bolts instead of an instant hit. bolt_speed_u 0 = instant. mods/projectiles can fly them */
    float bolt_speed_u;          /* units per second */
    float bolt_fall_u;           /* downward acceleration, units per second^2 */
    float bolt_inherit;          /* share of the shooter's velocity that is added */
    float bolt_life_sec[2];      /* gone after a random time between these. 0 = no limit */
    float bolt_life_ads_scale;   /* times this when fired at more than 0.8 of the zoom */
    float bolt_size_u[4], bolt_grow_sec[3]; /* hit width at the start, after each of the first two times, and at the third */
    int   bolts;                 /* bolts per shot, 0 or 1 = one straight ahead */
    float bolt_at[PG_MAX_BOLTS][2];     /* the fixed pattern: right, up */
    float pattern_hip, pattern_ads;     /* times this: the share of the aim direction */
    unsigned faint_bolts;               /* bit i: bolt i of the pattern counts in full but is hardly shown */

    /* One hit per target inside a cone, by distance, instead of bullets: pg_cone_* below. 0 = no */
    float cone_scale;            /* half angle of the cone = half of the spread * this */
    float cone_graze_u;          /* added to the distance of a target that is only grazed */

    /* Damage per bullet: near -> far -> very far, straight lines between */
    float damage_near, damage_far, damage_very_far;
    float near_u, far_u, very_far_u;
    float inverse_u;             /* > 0: between near and far the damage is damage_near * inverse_u / distance */
    float headshot_scale;

    /* Reload. late[] = time still left after each checkpoint (0 = unused) */
    float reload_sec, reload_late_sec[PG_RELOAD_STAGES];
    float reload_empty_sec, reload_empty_late_sec[PG_RELOAD_STAGES];
    /* Shell by shell, when reload_round_sec > 0: the times above bring the first round, then one per reload_round_sec, then
     * the end. Firing breaks it off */
    float reload_round_sec, reload_end_sec;

    /* Handling */
    float zoom_in_sec, zoom_out_sec, zoom_fov_deg, ads_move_scale;
    float holster_sec, deploy_sec, lower_sec, raise_sec;

    /* Spread: full cone angle. Shots scatter in a bell curve, the edge of the cone is two standard deviations out */
    float spread_stand_deg, spread_run_deg, spread_sprint_deg, spread_crouch_deg, spread_air_deg;
    float spread_wallrun_deg;
    float spread_ads_deg[3];                                /* stand, crouch, air */
    float spread_kick_deg[3], spread_kick_ads_deg[3];       /* added per shot: stand, crouch, air */
    float spread_kick_max_deg[3], spread_kick_max_ads_deg[3];
    float spread_decay_per_sec, spread_decay_delay_sec;

    /*
     * Kick per shot, stored + up / + right. Pitch and yaw: *_random_deg is the full width of the random part and
     * *_exclude_deg the width of the hole in its middle, so 0.5 means up to 0.25 either way. Roll: min and max are
     * the size of the random part itself, on a random side.
     */
    float kick_pitch_deg, kick_pitch_random_deg, kick_pitch_soft, kick_pitch_hard;
    float kick_yaw_deg, kick_yaw_random_deg, kick_yaw_exclude_deg, kick_yaw_soft, kick_yaw_hard;
    float kick_roll_deg, kick_roll_min_deg, kick_roll_max_deg, kick_roll_soft, kick_roll_hard;
    float perm_pitch_deg, perm_pitch_random_deg, perm_pitch_exclude_deg; /* view change that does not spring back */
    float perm_yaw_deg, perm_yaw_random_deg, perm_yaw_exclude_deg;
    float gun_fraction_hip, gun_fraction_ads;               /* share of pitch and yaw that turns the gun, not the camera */
    float gun_model_scale_hip, gun_model_scale_ads;         /* extra motion for the drawn gun only */
    float drift_pitch_deg[3], drift_yaw_deg[3];             /* slow wander of the view while aimed: stand, crouch, air */
    float drift_pitch_speed, drift_yaw_speed;
    float drift_hip_pitch_deg[3], drift_hip_yaw_deg[3];     /* the same from the hip */
    float drift_hip_pitch_speed, drift_hip_yaw_speed;

    /* Kick size over a string of shots. Pitch and yaw only: roll is the same on every shot. first = 0: not set */
    float scale_first_hip, scale_min_hip, scale_max_hip;
    float scale_first_ads, scale_min_ads, scale_max_ads;
    float heat_per_shot, heat_start, heat_end, heat_decay_delay_sec, heat_decay_per_sec;
    float scale_air_ads, scale_duck, scale_move;

    pg_spring spring_hip[3], spring_ads[3];                 /* pitch, yaw, roll */

    /* One bullet or direct hit against armour, such as a Titan's: near_u -> far_u. Heads count as bodies there */
    float armour_near, armour_far;

    /* Explosion where the shot ends, on top of the direct hit. blast_outer_u 0 = none. mods/projectiles works it out */
    float blast_damage, blast_damage_armour;
    float blast_inner_u, blast_outer_u;
    float blast_force;           /* change of velocity = this / mass, units per second */
    float hit_force;             /* the same for a direct hit */

    /* What the shot is and what it does on the way. Bolts, grenades and rockets all use the bolt_ values above */
    pg_shell shell;
    float lift_deg;              /* grenades leave this much above the aim */
    float inherit_forward;       /* share of the shooter's speed towards the aim. Grenades: its level part only */
    float fuse_sec;              /* from the launch. 0 = none */
    int   sticks;                /* to what it touches */
    float stick_fuse_sec;        /* goes off this long after it stuck. 0 = the fuse from the launch goes on */
    float bounce_shallow, bounce_sharp, bounce_along, bounce_random, roll_per_sec;
    float magnet_accel_u, magnet_range_u; /* pulled towards armoured targets */
    float homing_u, homing_speedup_u, homing_speed_u; /* turn towards the locked target, speed gained per second, top speed */
    float wobble_u, wobble_sec;  /* the drawn rocket circles its line at most this far away; the time one circle takes */
    int   needs_aim;             /* fires only when fully aimed */
    int   needs_lock;            /* fires only while pg_input.locked. smart_lock.h can do the locking, with: */
    float lock_sec[2], lock_range_u, lock_angle_deg; /* time for a lock near and at full range, how far, how wide */
    float zap_sec, zap_range_u, zap_range_armour_u, zap_damage, zap_damage_armour; /* strikes everything near it this often */
} pg_gun;

typedef struct pg_input {
    float dt_sec;
    int   fire_held, fire_pressed;   /* pressed = went down this frame */
    int   aim_held;
    int   volley;                    /* rounds this pull fires, one after the other at the gun's rate, e.g. one per lock. 0 or 1: the gun's own */
    int   locked;                    /* the host's lock-on is complete, for guns with needs_lock */
    int   reload_pressed;
    int   unlimited;                 /* no ammo limits: the magazine and the spare rounds stay full, so nothing reloads, runs dry or
                                      * overheats. Ends a running reload. Wins over spare_ammo. Every other wait stays */
    int   sprinting;                 /* the player is asking to sprint */
    int   crouched, airborne, wallrunning;
    float speed_mps;                 /* horizontal speed */
    int   recoil_off;                /* accessibility / practice: no kick and no drift at all */
    float roll_cut;                  /* comfort: 0 = the full camera roll (as in the game) .. 1 = none. Changes nothing else */
} pg_input;

typedef struct pg_shot {
    float time_sec;       /* time since the start of this step */
    float offset_deg[2];  /* bullet direction relative to the aim direction at the START of the step */
    float spread_deg;     /* full cone the bullet was drawn from */
    int   burst_index;    /* 0 = first shot of a burst or pull */
    float zoom;           /* pg_output.zoom_frac at that moment */
    uint32_t seed;        /* for pg_shot_bolts */
} pg_shot;

/* One bolt of a shot */
typedef struct pg_bolt {
    float right, up;      /* direction = forward + right * this + up * this, with right and up level with the world */
    float life_sec;       /* 0 = no limit */
    int   faint;          /* 1 = it hits like the others, but draw and sound it barely or not at all, and never let it ricochet */
} pg_bolt;

enum {
    PG_EV_RELOAD_START = 1 << 0,
    PG_EV_RELOAD_DONE  = 1 << 1,
    PG_EV_READY        = 1 << 2,  /* swap finished */
    PG_EV_EMPTY        = 1 << 3,  /* fired the last round */
    PG_EV_ROUND_IN     = 1 << 4,  /* shell by shell: one more is in */
    PG_EV_OVERHEAT     = 1 << 5,  /* a self-refilling magazine ran dry */
    PG_EV_CHARGED      = 1 << 6   /* full charge reached */
};

typedef struct pg_output {
    int      shot_count;
    pg_shot  shots[PG_MAX_SHOTS];
    uint32_t events;
    float    cam_delta_deg[2];  /* add to the camera's pitch and yaw this frame */
    float    cam_roll_deg;      /* camera roll to show now (absolute) */
    float    gun_deg[2];        /* where the gun points relative to the camera now: draw the crosshair there */
    float    model_deg[3];      /* how far to turn the drawn gun against the camera (absolute). Roll undoes the camera's: the gun stays level with the world */
    float    spread_deg;        /* current full cone: size the crosshair with it. About 6 shots in 7 land inside */
    float    zoom_frac;         /* 0 hip .. 1 aimed, linear in time */
    float    move_scale;        /* multiply ground speed by this */
    int      blocks_sprint;     /* firing or aiming: the player should not sprint */
    float    reload_frac;       /* 0..1, or -1 when not reloading */
    float    charge_frac;       /* 0..1 */
    float    speedup_frac;      /* 0 = first rate .. 1 = top rate */
    float    bolt_frac;         /* bolt action: 0 just fired .. 1 closed, or -1 when it is not being worked */
    float    heat_frac;         /* self-refilling magazine: 0 cool .. 1 empty and overheated. 0 for other guns */
} pg_output;

typedef struct pg_state {
    int      gun;
    int      ammo;
    float    cooldown_sec;
    int      burst_left, burst_size;
    float    press_sec;          /* > 0: a trigger pull is waiting */
    float    swap_sec;
    float    lowered;            /* 0 up .. 1 lowered for sprinting */
    float    reload_left_sec;
    int      reload_empty, reload_stage;
    float    zoom;
    float    crouch;             /* 0 standing .. 1 crouched, linear in time */
    float    off_ground;         /* 0 on the ground .. 1 in the air, eased for the drift only */
    float    spread_base_deg, spread_kick_deg, spread_kick_ads_deg, spread_idle_sec;
    float    heat, heat_idle_sec;
    int      string_shots;       /* shots since the trigger was last let go */
    float    kick_deg[3], kick_vel[3]; /* the recoil spring: pitch, yaw, roll */
    float    drift_sec;          /* clock of the aimed drift */
    float    cam_deg[2];         /* recoil and drift that are in the camera's pitch and yaw right now */
    uint32_t rng;
    uint32_t total_shots;
    const pg_gun *data;          /* the host's own numbers for this gun, NULL = the module's. May change at any time, even mid-shot */
    int      spare;              /* rounds left besides the magazine. Only with data->spare_ammo > 0 */
    int      seen_clip, seen_spare; /* sizes at the last step, to notice a change */
    float    speedup_at_sec;     /* how long the rate has been climbing */
    float    charge, charge_idle_sec;
    float    refill_idle_sec, refill_part; /* time since the last shot, and the round that is growing back */
    int      reload_phase;       /* shell by shell: 0 first round, 1 more rounds, 2 the end */
} pg_state;

/* Gun data. pg_gun_get() clamps a bad id to the first gun. */
const pg_gun *pg_gun_get(int id);
int pg_gun_from_key(const char *key); /* -1 when unknown */

/* Full magazine, gun up and ready. The same seed gives the same shots. */
void pg_init(pg_state *st, int gun, uint32_t seed);

/* The numbers in use: st->data, or the module's own. */
const pg_gun *pg_data(const pg_state *st);
/* Full magazine and spare rounds, e.g. after a respawn. */
void pg_refill(pg_state *st);
/* 1 when the gun can get rounds from somewhere. */
int pg_can_reload(const pg_state *st);

/* The camera was placed somewhere new: forget recoil and drift that are still in it. */
void pg_still(pg_state *st);

/* Put the gun away: stops a burst, keeps a reload's last checkpoint. Returns the seconds it takes. */
float pg_holster(pg_state *st);
/* Bring the gun out. It cannot fire or aim for delay_sec (the old gun's holster time) + its deploy time. */
void pg_deploy(pg_state *st, float delay_sec);

/* Returns 0 and leaves the state alone when dt is not finite or <= 0. */
int pg_step(pg_state *st, const pg_input *in, pg_output *out);

/* Damage of one bullet, and the range past which a head hit counts as a body hit. */
float pg_damage(const pg_gun *g, float distance_m, int headshot);
float pg_headshot_range_m(const pg_gun *g);
/* The same against armour */
float pg_armour_damage(const pg_gun *g, float distance_m);

/* The bolts of one shot of a gun with bolt_speed_u > 0. Returns how many; 0 for an instant gun. */
int pg_shot_bolts(const pg_gun *g, const pg_shot *shot, pg_bolt out[PG_MAX_BOLTS]);

/* Guns with cone_scale > 0: every target in sight inside the cone takes one hit. Its half angle, how far it
 * reaches (the graze does not count for that), and the damage of the hit.
 * squarely = the body is well inside the cone, not just touched by its edge. */
float pg_cone_half_deg(const pg_gun *g, float spread_deg);
float pg_cone_range_m(const pg_gun *g);
float pg_cone_damage(const pg_gun *g, float distance_m, int squarely, int headshot);

/* Optical magnification at full aim: tan(base / 2) / tan(zoom / 2). */
float pg_zoom_magnification(const pg_gun *g);
/* Average shots per second with the trigger held (or pulled as fast as the gun allows), at the top rate if it climbs. */
float pg_sustained_rate(const pg_gun *g);

#ifdef __cplusplus
}
#endif

#endif /* PILOT_GUNS_H */
