#include "pg_tune.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define M PG_METERS_PER_UNIT
#define MOST_ALL 3.0f
#define GRAVITY_U 750.0f /* what grenades fall with, units per second^2 */

/* game data: the spare rounds of the guns that can run out of them */
static int spare_rounds(int gun) {
    switch (gun) {
    case PG_SMART_PISTOL: return 24;
    case PG_CHARGE_RIFLE: return 20;
    case PG_MGL:          return 30;
    case PG_THUNDERBOLT:  return 6;
    case PG_ARCHER:       return 7;
    default:              return 0;
    }
}

static const pgt_setting kSettings[PGT_COUNT] = {
    [PGT_DAMAGE_NEAR]     = {"damage_near", "Damage Up Close", "%.0f", "One bullet to the body, up to the first distance below.", 1, 500, PGT_G_DAMAGE, PGT_INT, 0},
    [PGT_DAMAGE_FAR]      = {"damage_far", "Damage Far Away", "%.0f", "One bullet to the body from the second distance on.", 1, 500, PGT_G_DAMAGE, PGT_INT, 0},
    [PGT_HEADSHOT]        = {"headshot", "Headshot Damage", "%.2fx", "Times the body damage. 1 = the same as the body.", 1, 5, PGT_G_DAMAGE, PGT_FLOAT, 0},
    [PGT_NEAR_M]          = {"near_m", "Full Damage Up To", "%.1f m", "From here on the damage starts to drop.", 1, 150, PGT_G_DAMAGE, PGT_FLOAT, 1},
    [PGT_FAR_M]           = {"far_m", "Drop Ends At", "%.1f m", "The far damage is reached here. Never nearer than the distance above.", 1, 400, PGT_G_DAMAGE, PGT_FLOAT, 1},
    [PGT_DAMAGE_VERY_FAR] = {"damage_very_far", "Damage Very Far", "%.0f", "A second, slower drop ends at this damage.", 1, 200, PGT_G_DAMAGE, PGT_INT, 1},
    [PGT_VERY_FAR_M]      = {"very_far_m", "Second Drop Ends At", "%.1f m", "Heads count as bodies past this distance.", 1, 250, PGT_G_DAMAGE, PGT_FLOAT, 1},

    [PGT_FIRE_RATE]       = {"fire_rate", "Fire Rate", "%.0f rounds/min", "The most the gun can fire. Inside a burst: how fast its shots follow each other.", 60, 1800, PGT_G_FIRING, PGT_FLOAT, 0},
    [PGT_SHOT_GAP]        = {"shot_gap", "Time Between Shots", "%.3f s", "Between the shots of a locked burst, and between normal pulls.", 0.04f, 1, PGT_G_FIRING, PGT_FLOAT, 0},
    [PGT_RATE_MAX]        = {"rate_max", "Top Fire Rate", "%.0f rounds/min", "Reached after holding the trigger for a while. It starts at Fire Rate.", 60, 1800, PGT_G_FIRING, PGT_FLOAT, 0},
    [PGT_SPEEDUP]         = {"speedup", "Time to Top Rate", "%.2f s", "How long to hold the trigger until the gun fires at its top rate. Letting go starts over.", 0.05f, 6, PGT_G_FIRING, PGT_FLOAT, 0},
    [PGT_BOLT_WAIT]       = {"bolt_wait", "Working the Bolt", "%.2f s", "Added after every shot, on top of the fire rate.", 0, 4, PGT_G_FIRING, PGT_FLOAT, 0},
    [PGT_CHARGE]          = {"charge", "Charge Time", "%.2f s", "Hold the trigger this long, then let go to fire.", 0.05f, 5, PGT_G_FIRING, PGT_FLOAT, 0},
    [PGT_CHARGE_AUTO]     = {"charge_auto", "Fire by Itself When Charged", "%.0f", "Off: keep holding as long as you like and fire by letting go, as in the game.", 0, 1, PGT_G_FIRING, PGT_SWITCH, 0},
    [PGT_CHARGE_FADE]     = {"charge_fade", "Charge Fades Over", "%.2f s", "Let go too early and the charge runs out over this time. What is left counts for the next try.", 0, 5, PGT_G_FIRING, PGT_FLOAT, 1},
    [PGT_CLIP]            = {"clip", "Magazine", "%.0f rounds", "Rounds before a reload.", 1, 200, PGT_G_FIRING, PGT_INT, 0},
    [PGT_LIMITED_SPARE]   = {"limited_spare", "Limited Spare Ammo", "%.0f", "Off: endless. On: as many as in the game: Smart Pistol 24, Charge Rifle 20, MGL 30, Thunderbolt 6, Archer 7. They come back when you respawn or teleport.", 0, 1, PGT_G_FIRING, PGT_SWITCH, 0},
    [PGT_REFILL_RATE]     = {"refill_rate", "Cooling Speed", "%.1f rounds/s", "How fast the magazine fills up again while you do not fire.", 0.5f, 60, PGT_G_FIRING, PGT_FLOAT, 0},
    [PGT_REFILL_DELAY]    = {"refill_delay", "Cooling Starts After", "%.2f s", "Counted from the last shot.", 0, 5, PGT_G_FIRING, PGT_FLOAT, 0},
    [PGT_BURST_COUNT]     = {"burst_count", "Burst Size", "%.0f rounds", "Rounds per pull.", 1, 8, PGT_G_FIRING, PGT_INT, 0},
    [PGT_BURST_DELAY]     = {"burst_delay", "Pause After Burst", "%.2f s", "From the last round of a burst to the next burst.", 0, 1, PGT_G_FIRING, PGT_FLOAT, 1},

    [PGT_PATTERN]         = {"pattern", "Pattern Size", "%.2fx", "How far the bolts of one shot fly apart. 0 = all on one spot.", 0, 4, PGT_G_BOLTS, PGT_FLOAT, 0},
    [PGT_BOLT_SPEED]      = {"bolt_speed", "Bolt Speed", "%.0f m/s", "Slower bolts need more lead on moving targets.", 10, 307, PGT_G_BOLTS, PGT_FLOAT, 0},
    [PGT_BOLT_DROP]       = {"bolt_drop", "Bolt Drop", "%.2fx", "How much bolts fall on the way. 0 = dead straight.", 0, 10, PGT_G_BOLTS, PGT_FLOAT, 0},
    [PGT_BOLT_SIZE]       = {"bolt_size", "Bolt Size", "%.2fx", "How near a bolt has to pass to count as a hit. It grows in the first moments of flight.", 0, 4, PGT_G_BOLTS, PGT_FLOAT, 1},
    [PGT_BOLT_LIFE]       = {"bolt_life", "Bolt Range", "%.2fx", "How long the bolts last before they fade.", 0.25f, 5, PGT_G_BOLTS, PGT_FLOAT, 1},

    [PGT_GRAVITY]         = {"gravity", "Gravity", "%.2fx", "How hard the shot falls. 1 = like a thrown grenade, 0 = dead straight.", 0, 3, PGT_G_BOLTS, PGT_FLOAT, 0},
    [PGT_NEEDS_AIM]       = {"needs_aim", "Only Fires When Aimed", "%.0f", "On, as in the game: aim down the sights first.", 0, 1, PGT_G_FIRING, PGT_SWITCH, 0},
    [PGT_NEEDS_LOCK]      = {"needs_lock", "Only Fires With a Lock", "%.0f", "On, as in the game. Off: without a lock the rocket flies straight.", 0, 1, PGT_G_FIRING, PGT_SWITCH, 0},
    [PGT_LOCK_TIME]       = {"lock_time", "Lock Time", "%.2fx", "Half = locks in half the time.", 0.1f, 3, PGT_G_FIRING, PGT_FLOAT, 0},
    [PGT_LOCK_RANGE]      = {"lock_range", "Lock Range", "%.0f m", "How far away a target can be locked.", 10, 300, PGT_G_FIRING, PGT_FLOAT, 1},
    [PGT_HOMING]          = {"homing", "Homing", "%.2fx", "How sharply the rocket turns towards its target. 0 = not at all.", 0, 4, PGT_G_BOLTS, PGT_FLOAT, 0},
    [PGT_TOP_SPEED]       = {"top_speed", "Rocket Top Speed", "%.1f m/s", "It speeds up to this on the way.", 10, 200, PGT_G_BOLTS, PGT_FLOAT, 1},

    [PGT_BLAST_DAMAGE]    = {"blast_damage", "Blast Damage", "%.0f", "In the middle of the explosion, on top of a direct hit.", 0, 500, PGT_G_BLAST, PGT_INT, 0},
    [PGT_BLAST_RADIUS]    = {"blast_radius", "Blast Radius", "%.1f m", "Nothing is hurt or pushed past this.", 0.2f, 20, PGT_G_BLAST, PGT_FLOAT, 0},
    [PGT_BLAST_INNER]     = {"blast_inner", "Full Blast Up To", "%.1f m", "From here on it gets weaker. Never more than the radius.", 0, 20, PGT_G_BLAST, PGT_FLOAT, 1},
    [PGT_BLAST_PUSH]      = {"blast_push", "Push", "%.2fx", "How hard the explosion throws people, you included.", 0, 10, PGT_G_BLAST, PGT_FLOAT, 0},
    [PGT_FUSE]            = {"fuse", "Fuse", "%.2f s", "Sticky ones count from sticking, the others from the shot.", 0.05f, 10, PGT_G_BLAST, PGT_FLOAT, 0},
    [PGT_STICKY]          = {"sticky", "Sticky", "%.0f", "On: stays where it hits. Off: bounces.", 0, 1, PGT_G_BLAST, PGT_SWITCH, 0},
    [PGT_BOUNCE]          = {"bounce", "Bounce", "%.2fx", "Speed kept when it bounces.", 0, 2, PGT_G_BLAST, PGT_FLOAT, 1},
    [PGT_MAGNET]          = {"magnet", "Magnet", "%.2fx", "How hard it is drawn to the armoured target.", 0, 4, PGT_G_BLAST, PGT_FLOAT, 0},
    [PGT_ZAP_DAMAGE]      = {"zap_damage", "Lightning Damage", "%.2fx", "What the ball does to everything it passes.", 0, 10, PGT_G_BLAST, PGT_FLOAT, 0},
    [PGT_ZAP_RANGE]       = {"zap_range", "Lightning Reach", "%.2fx", "How near the ball has to pass.", 0, 4, PGT_G_BLAST, PGT_FLOAT, 0},
    [PGT_ZAP_GAP]         = {"zap_gap", "Time Between Strikes", "%.2f s", "The ball strikes again after this long.", 0.05f, 3, PGT_G_BLAST, PGT_FLOAT, 1},
    [PGT_ARMOUR_DAMAGE]   = {"armour_damage", "Damage to Armour", "%.2fx", "Only for the armoured target.", 0, 5, PGT_G_DAMAGE, PGT_FLOAT, 1},

    [PGT_RECOIL_UP]       = {"recoil_up", "Recoil Up", "%.2fx", "How far shots push the aim up or down. 0 = not at all.", 0, 3, PGT_G_RECOIL, PGT_FLOAT, 0},
    [PGT_RECOIL_SIDE]     = {"recoil_side", "Recoil Sideways", "%.2fx", "How far shots push the aim left or right. 0 = not at all.", 0, 3, PGT_G_RECOIL, PGT_FLOAT, 0},
    [PGT_RECOIL_SETTLE]   = {"recoil_settle", "Settle Speed", "%.2fx", "How fast the aim comes back after a shot. 2 = twice as fast.", 0.25f, 4, PGT_G_RECOIL, PGT_FLOAT, 1},

    [PGT_BLAST_WIDTH]     = {"blast_width", "Blast Width", "%.1f deg", "Everyone inside this cone is hit once, the harder the nearer.", 0.5f, 40, PGT_G_SPREAD, PGT_FLOAT, 0},
    [PGT_SPREAD_STAND]    = {"spread_stand", "Hip Spread", "%.1f deg", "Width of the cone when you stand still and do not aim.", 0, 15, PGT_G_SPREAD, PGT_FLOAT, 0},
    [PGT_SPREAD_AIR]      = {"spread_air", "In the Air", "%.1f deg", "Hip spread while jumping.", 0, 15, PGT_G_SPREAD, PGT_FLOAT, 0},
    [PGT_SPREAD_RUN]      = {"spread_run", "Running", "%.1f deg", "Hip spread at full running speed.", 0, 15, PGT_G_SPREAD, PGT_FLOAT, 1},
    [PGT_SPREAD_SPRINT]   = {"spread_sprint", "Sprinting", "%.1f deg", "Hip spread while sprinting.", 0, 15, PGT_G_SPREAD, PGT_FLOAT, 1},
    [PGT_SPREAD_CROUCH]   = {"spread_crouch", "Crouched", "%.1f deg", "Hip spread while crouched or sliding.", 0, 15, PGT_G_SPREAD, PGT_FLOAT, 1},
    [PGT_SPREAD_WALLRUN]  = {"spread_wallrun", "Wall Running", "%.1f deg", "Hip spread on a wall.", 0, 15, PGT_G_SPREAD, PGT_FLOAT, 1},
    [PGT_SPREAD_AIMED]    = {"spread_aimed", "While Aiming", "%.2f deg", "0 = shots go exactly where you aim.", 0, 5, PGT_G_SPREAD, PGT_FLOAT, 1},
    [PGT_SPREAD_GROW]     = {"spread_grow", "Growth Per Shot", "%.2f deg", "Every shot from the hip widens the cone by this much, up to Most Growth.", 0, 4, PGT_G_SPREAD, PGT_FLOAT, 1},
    [PGT_SPREAD_GROW_MAX] = {"spread_grow_max", "Most Growth", "%.1f deg", "Shots never add more than this in total.", 0, 20, PGT_G_SPREAD, PGT_FLOAT, 1},
    [PGT_SPREAD_SHRINK]   = {"spread_shrink", "Shrink Speed", "%.1f deg/s", "How fast the growth goes away again.", 1, 60, PGT_G_SPREAD, PGT_FLOAT, 1},

    [PGT_ZOOM]            = {"zoom", "Aim Zoom", "%.2fx", "Magnification while aiming.", 1, 8, PGT_G_AIMING, PGT_FLOAT, 0},
    [PGT_AIM_IN]          = {"aim_in", "Time to Aim", "%.2f s", "From the hip to fully aimed.", 0.02f, 1, PGT_G_AIMING, PGT_FLOAT, 0},
    [PGT_AIM_MOVE]        = {"aim_move", "Walk Speed While Aiming", "%.2fx", "1 = no slower than normal.", 0.1f, 1, PGT_G_AIMING, PGT_FLOAT, 0},
    [PGT_AIM_OUT]         = {"aim_out", "Time to Stop Aiming", "%.2f s", "From fully aimed back to the hip.", 0.02f, 1, PGT_G_AIMING, PGT_FLOAT, 1},

    [PGT_RELOAD]          = {"reload", "Reload", "%.2f s", "With rounds left in the gun.", 0.1f, 10, PGT_G_RELOAD, PGT_FLOAT, 0},
    [PGT_RELOAD_EMPTY]    = {"reload_empty", "Reload When Empty", "%.2f s", "After the last round.", 0.1f, 10, PGT_G_RELOAD, PGT_FLOAT, 0},
    [PGT_RELOAD_ROUND]    = {"reload_round", "Each Further Shell", "%.2f s", "The times above bring the first shell. Fire to stop loading.", 0.05f, 3, PGT_G_RELOAD, PGT_FLOAT, 0},
    [PGT_RELOAD_END]      = {"reload_end", "After the Last Shell", "%.2f s", "Until the reload is over. Firing cuts it short.", 0, 3, PGT_G_RELOAD, PGT_FLOAT, 1},
    [PGT_DEPLOY]          = {"deploy", "Take Out", "%.2f s", "Until the gun can fire after a swap.", 0.05f, 3, PGT_G_RELOAD, PGT_FLOAT, 1},
    [PGT_HOLSTER]         = {"holster", "Put Away", "%.2f s", "Added before the next gun comes out.", 0.05f, 3, PGT_G_RELOAD, PGT_FLOAT, 1},
    [PGT_RAISE]           = {"raise", "Raise After Sprint", "%.2f s", "Until the gun can fire after sprinting.", 0.02f, 1.5f, PGT_G_RELOAD, PGT_FLOAT, 1},
};

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

const pgt_setting *pgt_info(int id) { return id < 0 || id >= PGT_COUNT ? NULL : &kSettings[id]; }

const char *pgt_group_name(int group) {
    static const char *const names[PGT_GROUP_COUNT] = {"Damage", "Firing", "Flight", "Explosion", "Recoil", "Spread", "Aiming", "Reload & Swap"};
    return group < 0 || group >= PGT_GROUP_COUNT ? "" : names[group];
}

int pgt_has(int gun, int id) {
    if (id < 0 || id >= PGT_COUNT || gun < 0 || gun >= PG_GUN_COUNT) return 0;
    const pg_gun *g = pg_gun_get(gun);
    switch (id) {
    case PGT_DAMAGE_VERY_FAR:
    case PGT_VERY_FAR_M:    return g->very_far_u > g->far_u;
    case PGT_BURST_COUNT:
    case PGT_BURST_DELAY:   return g->fire_mode == PG_FIRE_BURST;
    case PGT_FIRE_RATE:     return gun != PG_SMART_PISTOL;
    case PGT_SHOT_GAP:      return gun == PG_SMART_PISTOL;
    case PGT_LIMITED_SPARE: return spare_rounds(gun) > 0;
    case PGT_RATE_MAX:
    case PGT_SPEEDUP:       return g->fire_rate_max_per_sec > 0.0f;
    case PGT_BOLT_WAIT:     return g->rechamber_sec > 0.0f;
    case PGT_CHARGE:
    case PGT_CHARGE_AUTO:
    case PGT_CHARGE_FADE:   return g->charge_sec > 0.0f;
    case PGT_REFILL_RATE:
    case PGT_REFILL_DELAY:  return g->refill_per_sec > 0.0f;
    case PGT_PATTERN:       return g->bolts > 1;
    case PGT_BOLT_SPEED:    return g->bolt_speed_u > 0.0f;
    case PGT_BOLT_DROP:     return g->bolt_speed_u > 0.0f && g->gun_class != PG_CLASS_LAUNCHER;
    case PGT_GRAVITY:       return g->gun_class == PG_CLASS_LAUNCHER;
    case PGT_BOLT_SIZE:     return g->bolt_speed_u > 0.0f && g->bolt_size_u[3] > 0.0f && g->shell != PG_SHELL_GRENADE;
    case PGT_NEEDS_AIM:     return g->needs_aim;
    case PGT_NEEDS_LOCK:
    case PGT_LOCK_TIME:
    case PGT_LOCK_RANGE:    return g->needs_lock;
    case PGT_HOMING:
    case PGT_TOP_SPEED:     return g->homing_u > 0.0f;
    case PGT_BLAST_DAMAGE:
    case PGT_BLAST_RADIUS:
    case PGT_BLAST_INNER:
    case PGT_BLAST_PUSH:    return g->blast_outer_u > 0.0f;
    case PGT_FUSE:
    case PGT_STICKY:
    case PGT_BOUNCE:        return g->shell == PG_SHELL_GRENADE;
    case PGT_MAGNET:        return g->magnet_accel_u > 0.0f;
    case PGT_ZAP_DAMAGE:
    case PGT_ZAP_RANGE:
    case PGT_ZAP_GAP:       return g->zap_sec > 0.0f;
    case PGT_BOLT_LIFE:     return g->bolt_life_sec[1] > 0.0f;
    case PGT_BLAST_WIDTH:   return g->cone_scale > 0.0f;
    case PGT_CLIP:
    case PGT_RELOAD_EMPTY:  return !g->no_magazine;
    case PGT_RELOAD:        return !g->no_magazine && g->refill_per_sec <= 0.0f;
    case PGT_RELOAD_ROUND:
    case PGT_RELOAD_END:    return g->reload_round_sec > 0.0f;
    case PGT_SPREAD_STAND:
    case PGT_SPREAD_RUN:
    case PGT_SPREAD_SPRINT:
    case PGT_SPREAD_CROUCH:
    case PGT_SPREAD_AIR:
    case PGT_SPREAD_WALLRUN:
    case PGT_SPREAD_AIMED:
    case PGT_SPREAD_GROW:
    case PGT_SPREAD_GROW_MAX:
    case PGT_SPREAD_SHRINK: return g->cone_scale <= 0.0f;
    case PGT_RAISE:         return !g->fires_sprinting;
    default:                return 1;
    }
}

float pgt_default(int gun, int id) {
    const pg_gun *g = pg_gun_get(gun);
    switch (id) {
    case PGT_DAMAGE_NEAR:     return g->damage_near;
    case PGT_DAMAGE_FAR:      return g->damage_far;
    case PGT_DAMAGE_VERY_FAR: return g->damage_very_far;
    case PGT_HEADSHOT:        return g->headshot_scale;
    case PGT_NEAR_M:          return g->near_u * M;
    case PGT_FAR_M:           return g->far_u * M;
    case PGT_VERY_FAR_M:      return g->very_far_u * M;
    case PGT_FIRE_RATE:       return 60.0f * g->fire_rate_per_sec;
    case PGT_SHOT_GAP:        return 1.0f / g->fire_rate_per_sec;
    case PGT_RATE_MAX:        return 60.0f * g->fire_rate_max_per_sec;
    case PGT_SPEEDUP:         return g->speedup_sec;
    case PGT_BOLT_WAIT:       return g->rechamber_sec;
    case PGT_CHARGE:          return g->charge_sec;
    case PGT_CHARGE_AUTO:     return g->charge_fires_itself ? 1.0f : 0.0f;
    case PGT_CHARGE_FADE:     return g->charge_drain_sec;
    case PGT_REFILL_RATE:     return g->refill_per_sec;
    case PGT_REFILL_DELAY:    return g->refill_delay_sec;
    case PGT_BOLT_SPEED:      return g->bolt_speed_u * M;
    case PGT_BLAST_WIDTH:     return g->spread_stand_deg;
    case PGT_RELOAD_ROUND:    return g->reload_round_sec;
    case PGT_RELOAD_END:      return g->reload_end_sec;
    case PGT_CLIP:            return (float)g->clip_size;
    case PGT_LIMITED_SPARE:   return g->spare_ammo > 0 ? 1.0f : 0.0f;
    case PGT_BURST_COUNT:     return (float)g->burst_count;
    case PGT_BURST_DELAY:     return g->burst_delay_sec;
    case PGT_GRAVITY:         return g->bolt_fall_u / GRAVITY_U;
    case PGT_NEEDS_AIM:       return g->needs_aim ? 1.0f : 0.0f;
    case PGT_NEEDS_LOCK:      return g->needs_lock ? 1.0f : 0.0f;
    case PGT_LOCK_RANGE:      return g->lock_range_u * M;
    case PGT_TOP_SPEED:       return g->homing_speed_u * M;
    case PGT_BLAST_DAMAGE:    return g->blast_damage;
    case PGT_BLAST_RADIUS:    return g->blast_outer_u * M;
    case PGT_BLAST_INNER:     return g->blast_inner_u * M;
    case PGT_FUSE:            return g->sticks ? g->stick_fuse_sec : g->fuse_sec;
    case PGT_STICKY:          return g->sticks ? 1.0f : 0.0f;
    case PGT_ZAP_GAP:         return g->zap_sec;
    case PGT_LOCK_TIME:
    case PGT_HOMING:
    case PGT_BLAST_PUSH:
    case PGT_BOUNCE:
    case PGT_MAGNET:
    case PGT_ZAP_DAMAGE:
    case PGT_ZAP_RANGE:
    case PGT_ARMOUR_DAMAGE:
    case PGT_PATTERN:
    case PGT_BOLT_DROP:
    case PGT_BOLT_SIZE:
    case PGT_BOLT_LIFE:
    case PGT_RECOIL_UP:
    case PGT_RECOIL_SIDE:
    case PGT_RECOIL_SETTLE:   return 1.0f;
    case PGT_SPREAD_STAND:    return g->spread_stand_deg;
    case PGT_SPREAD_RUN:      return g->spread_run_deg;
    case PGT_SPREAD_SPRINT:   return g->spread_sprint_deg;
    case PGT_SPREAD_CROUCH:   return g->spread_crouch_deg;
    case PGT_SPREAD_AIR:      return g->spread_air_deg;
    case PGT_SPREAD_WALLRUN:  return g->spread_wallrun_deg;
    case PGT_SPREAD_AIMED:    return g->spread_ads_deg[0];
    case PGT_SPREAD_GROW:     return g->spread_kick_deg[0];
    case PGT_SPREAD_GROW_MAX: return g->spread_kick_max_deg[0];
    case PGT_SPREAD_SHRINK:   return g->spread_decay_per_sec;
    case PGT_ZOOM:            return pg_zoom_magnification(g);
    case PGT_AIM_IN:          return g->zoom_in_sec;
    case PGT_AIM_OUT:         return g->zoom_out_sec;
    case PGT_AIM_MOVE:        return g->ads_move_scale;
    case PGT_RELOAD:          return g->reload_sec;
    case PGT_RELOAD_EMPTY:    return g->reload_empty_sec;
    case PGT_DEPLOY:          return g->deploy_sec;
    case PGT_HOLSTER:         return g->holster_sec;
    case PGT_RAISE:           return g->raise_sec;
    default:                  return 0.0f;
    }
}

void pgt_defaults(int gun, float v[PGT_COUNT]) {
    for (int i = 0; i < PGT_COUNT; ++i) v[i] = pgt_default(gun, i);
}

/* Half of the last digit the format shows */
static float rounding(const pgt_setting *s) {
    const char *dot = strchr(s->format, '.');
    return 0.5f * powf(10.0f, dot ? -(float)atoi(dot + 1) : 0.0f);
}

static float checked(int gun, int id, float value) {
    const pgt_setting *s = &kSettings[id];
    const float def = pgt_default(gun, id);
    if (!isfinite(value)) return def;
    value = clampf(value, s->lo, s->hi);
    if (s->kind != PGT_FLOAT) value = floorf(value + 0.5f);
    return fabsf(value - def) <= rounding(s) * 1.001f ? def : value;
}

int pgt_set(int gun, float v[PGT_COUNT], int id, float value) {
    if (!pgt_has(gun, id) || !isfinite(value)) return 0;
    v[id] = checked(gun, id, value);
    return 1;
}

static void scale(float *v, int count, float by) {
    for (int i = 0; i < count; ++i) v[i] *= by;
}

/* The checkpoints of a reload keep their place in it */
static void set_reload(float *sec, float late[PG_RELOAD_STAGES], float to) {
    scale(late, PG_RELOAD_STAGES, to / *sec);
    *sec = to;
}

/* The value is the one for standing; the other stances keep their share of it, or get the same when there is none yet */
static void set_stances(float v[3], float to) {
    const float was = v[0];
    for (int i = 0; i < 3; ++i) v[i] = was > 0.0f ? v[i] * (to / was) : to;
}

void pgt_apply(int gun, const float v[PGT_COUNT], const pgt_all *all, pg_gun *out) {
    const pg_gun *base = pg_gun_get(gun);
    pg_gun g = *base;
    float x[PGT_COUNT];
    int changed[PGT_COUNT];
    for (int i = 0; i < PGT_COUNT; ++i) {
        x[i] = pgt_has(gun, i) ? checked(gun, i, v[i]) : pgt_default(gun, i);
        changed[i] = x[i] != pgt_default(gun, i);
    }

    if (changed[PGT_DAMAGE_NEAR])     g.damage_near = x[PGT_DAMAGE_NEAR];
    if (changed[PGT_DAMAGE_FAR])      g.damage_far = x[PGT_DAMAGE_FAR];
    if (changed[PGT_DAMAGE_VERY_FAR]) g.damage_very_far = x[PGT_DAMAGE_VERY_FAR];
    if (changed[PGT_HEADSHOT])        g.headshot_scale = x[PGT_HEADSHOT];
    if (changed[PGT_NEAR_M])          g.near_u = x[PGT_NEAR_M] / M;
    if (changed[PGT_FAR_M])           g.far_u = x[PGT_FAR_M] / M;
    if (changed[PGT_NEAR_M] && g.inverse_u > 0.0f) g.inverse_u = g.near_u; /* keeps the curve in one piece */
    if (changed[PGT_VERY_FAR_M])      g.very_far_u = x[PGT_VERY_FAR_M] / M;
    g.far_u = fmaxf(g.far_u, g.near_u);
    if (pgt_has(gun, PGT_VERY_FAR_M)) g.very_far_u = fmaxf(g.very_far_u, g.far_u + 1.0f);

    if (changed[PGT_FIRE_RATE])       g.fire_rate_per_sec = x[PGT_FIRE_RATE] / 60.0f;
    if (changed[PGT_SHOT_GAP]) {
        g.fire_rate_per_sec = 1.0f / x[PGT_SHOT_GAP];
        g.burst_delay_sec = x[PGT_SHOT_GAP];
    }
    if (changed[PGT_RATE_MAX])        g.fire_rate_max_per_sec = x[PGT_RATE_MAX] / 60.0f;
    if (changed[PGT_SPEEDUP])         g.speedup_sec = x[PGT_SPEEDUP];
    if (changed[PGT_BOLT_WAIT])       g.rechamber_sec = x[PGT_BOLT_WAIT];
    if (changed[PGT_CHARGE])          g.charge_sec = x[PGT_CHARGE];
    if (changed[PGT_CHARGE_AUTO])     g.charge_fires_itself = x[PGT_CHARGE_AUTO] > 0.5f;
    if (changed[PGT_CHARGE_FADE])     g.charge_drain_sec = x[PGT_CHARGE_FADE];
    if (changed[PGT_REFILL_RATE])     g.refill_per_sec = x[PGT_REFILL_RATE];
    if (changed[PGT_REFILL_DELAY])    g.refill_delay_sec = x[PGT_REFILL_DELAY];
    if (changed[PGT_CLIP])            g.clip_size = (int)x[PGT_CLIP];
    if (changed[PGT_LIMITED_SPARE])   g.spare_ammo = x[PGT_LIMITED_SPARE] > 0.5f ? spare_rounds(gun) : 0;
    if (changed[PGT_BURST_DELAY])     g.burst_delay_sec = x[PGT_BURST_DELAY];
    if (changed[PGT_BURST_COUNT]) {
        g.burst_count = (int)x[PGT_BURST_COUNT];
        g.ammo_min_to_fire = g.burst_count;
    }
    if (g.ammo_min_to_fire > g.clip_size) g.ammo_min_to_fire = g.clip_size;

    if (changed[PGT_PATTERN]) {
        g.pattern_hip *= x[PGT_PATTERN];
        g.pattern_ads *= x[PGT_PATTERN];
    }
    if (changed[PGT_BOLT_SPEED])      g.bolt_speed_u = x[PGT_BOLT_SPEED] / M;
    if (changed[PGT_BOLT_DROP])       g.bolt_fall_u *= x[PGT_BOLT_DROP];
    if (changed[PGT_BOLT_SIZE])       scale(g.bolt_size_u, 4, x[PGT_BOLT_SIZE]);
    if (changed[PGT_BOLT_LIFE])       scale(g.bolt_life_sec, 2, x[PGT_BOLT_LIFE]);

    if (changed[PGT_GRAVITY])         g.bolt_fall_u = x[PGT_GRAVITY] * GRAVITY_U;
    if (changed[PGT_NEEDS_AIM])       g.needs_aim = x[PGT_NEEDS_AIM] > 0.5f;
    if (changed[PGT_NEEDS_LOCK])      g.needs_lock = x[PGT_NEEDS_LOCK] > 0.5f;
    if (changed[PGT_LOCK_TIME])       scale(g.lock_sec, 2, x[PGT_LOCK_TIME]);
    if (changed[PGT_LOCK_RANGE])      g.lock_range_u = x[PGT_LOCK_RANGE] / M;
    if (changed[PGT_HOMING])          g.homing_u *= x[PGT_HOMING];
    if (changed[PGT_TOP_SPEED])       g.homing_speed_u = x[PGT_TOP_SPEED] / M;

    if (changed[PGT_BLAST_DAMAGE]) {
        g.blast_damage_armour *= x[PGT_BLAST_DAMAGE] / g.blast_damage;
        g.blast_damage = x[PGT_BLAST_DAMAGE];
    }
    if (changed[PGT_BLAST_RADIUS]) {
        /* the inner part keeps its share, unless it has a value of its own */
        g.blast_inner_u *= x[PGT_BLAST_RADIUS] / M / g.blast_outer_u;
        g.blast_outer_u = x[PGT_BLAST_RADIUS] / M;
    }
    if (changed[PGT_BLAST_INNER])     g.blast_inner_u = x[PGT_BLAST_INNER] / M;
    if (g.blast_inner_u > g.blast_outer_u) g.blast_inner_u = g.blast_outer_u;
    if (changed[PGT_BLAST_PUSH])      g.blast_force *= x[PGT_BLAST_PUSH];
    if (changed[PGT_FUSE] || changed[PGT_STICKY]) {
        g.sticks = x[PGT_STICKY] > 0.5f;
        g.stick_fuse_sec = g.sticks ? x[PGT_FUSE] : 0.0f;
        g.fuse_sec = g.sticks ? 0.0f : x[PGT_FUSE];
    }
    if (changed[PGT_BOUNCE]) {
        g.bounce_shallow = fminf(1.0f, g.bounce_shallow * x[PGT_BOUNCE]);
        g.bounce_sharp = fminf(1.0f, g.bounce_sharp * x[PGT_BOUNCE]);
    }
    if (changed[PGT_MAGNET])          g.magnet_accel_u *= x[PGT_MAGNET];
    if (changed[PGT_ZAP_DAMAGE]) {
        g.zap_damage *= x[PGT_ZAP_DAMAGE];
        g.zap_damage_armour *= x[PGT_ZAP_DAMAGE];
    }
    if (changed[PGT_ZAP_RANGE]) {
        g.zap_range_u *= x[PGT_ZAP_RANGE];
        g.zap_range_armour_u *= x[PGT_ZAP_RANGE];
    }
    if (changed[PGT_ZAP_GAP])         g.zap_sec = x[PGT_ZAP_GAP];
    if (changed[PGT_ARMOUR_DAMAGE]) {
        const float k = x[PGT_ARMOUR_DAMAGE];
        g.armour_near *= k;
        g.armour_far *= k;
        g.blast_damage_armour *= k;
        g.zap_damage_armour *= k;
    }

    if (changed[PGT_RECOIL_UP]) {
        const float k = x[PGT_RECOIL_UP];
        g.overheat_pitch_deg *= k;
        g.overheat_pitch_random_deg *= k;
        g.perm_pitch_exclude_deg *= k;
        g.kick_pitch_deg *= k;
        g.kick_pitch_random_deg *= k;
        g.perm_pitch_deg *= k;
        g.perm_pitch_random_deg *= k;
    }
    if (changed[PGT_RECOIL_SIDE]) {
        const float k = x[PGT_RECOIL_SIDE];
        g.overheat_yaw_deg *= k;
        g.overheat_yaw_random_deg *= k;
        g.kick_yaw_deg *= k;
        g.kick_yaw_random_deg *= k;
        g.kick_yaw_exclude_deg *= k;
        g.perm_yaw_deg *= k;
        g.perm_yaw_random_deg *= k;
        g.perm_yaw_exclude_deg *= k;
    }
    if (changed[PGT_RECOIL_SETTLE]) {
        /* The same swing played faster: a push must grow with the speed, or it would also get smaller */
        const float k = x[PGT_RECOIL_SETTLE];
        for (int i = 0; i < 3; ++i) {
            g.spring_hip[i].constant *= k * k;
            g.spring_hip[i].damping *= k;
            g.spring_ads[i].constant *= k * k;
            g.spring_ads[i].damping *= k;
        }
        g.kick_pitch_soft *= k;
        g.kick_yaw_soft *= k;
        g.kick_roll_soft *= k;
        g.overheat_soft *= k;
    }

    if (changed[PGT_BLAST_WIDTH]) {
        g.spread_stand_deg = g.spread_run_deg = g.spread_sprint_deg = g.spread_crouch_deg = g.spread_air_deg = g.spread_wallrun_deg = x[PGT_BLAST_WIDTH];
        for (int i = 0; i < 3; ++i) g.spread_ads_deg[i] = x[PGT_BLAST_WIDTH];
    }
    if (changed[PGT_SPREAD_STAND])    g.spread_stand_deg = x[PGT_SPREAD_STAND];
    if (changed[PGT_SPREAD_RUN])      g.spread_run_deg = x[PGT_SPREAD_RUN];
    if (changed[PGT_SPREAD_SPRINT])   g.spread_sprint_deg = x[PGT_SPREAD_SPRINT];
    if (changed[PGT_SPREAD_CROUCH])   g.spread_crouch_deg = x[PGT_SPREAD_CROUCH];
    if (changed[PGT_SPREAD_AIR])      g.spread_air_deg = x[PGT_SPREAD_AIR];
    if (changed[PGT_SPREAD_WALLRUN])  g.spread_wallrun_deg = x[PGT_SPREAD_WALLRUN];
    if (changed[PGT_SPREAD_AIMED])    set_stances(g.spread_ads_deg, x[PGT_SPREAD_AIMED]);
    if (changed[PGT_SPREAD_GROW])     set_stances(g.spread_kick_deg, x[PGT_SPREAD_GROW]);
    if (changed[PGT_SPREAD_GROW_MAX]) set_stances(g.spread_kick_max_deg, x[PGT_SPREAD_GROW_MAX]);
    if (changed[PGT_SPREAD_SHRINK])   g.spread_decay_per_sec = x[PGT_SPREAD_SHRINK];

    if (changed[PGT_ZOOM])
        g.zoom_fov_deg = atanf(tanf(PG_BASE_FOV_DEG * 3.14159265f / 360.0f) / x[PGT_ZOOM]) * 360.0f / 3.14159265f;
    if (changed[PGT_AIM_IN])          g.zoom_in_sec = x[PGT_AIM_IN];
    if (changed[PGT_AIM_OUT])         g.zoom_out_sec = x[PGT_AIM_OUT];
    if (changed[PGT_AIM_MOVE])        g.ads_move_scale = x[PGT_AIM_MOVE];

    if (changed[PGT_RELOAD])          set_reload(&g.reload_sec, g.reload_late_sec, x[PGT_RELOAD]);
    if (changed[PGT_RELOAD_EMPTY])    set_reload(&g.reload_empty_sec, g.reload_empty_late_sec, x[PGT_RELOAD_EMPTY]);
    if (changed[PGT_RELOAD_ROUND])    g.reload_round_sec = x[PGT_RELOAD_ROUND];
    if (changed[PGT_RELOAD_END])      g.reload_end_sec = x[PGT_RELOAD_END];
    if (changed[PGT_DEPLOY])          g.deploy_sec = x[PGT_DEPLOY];
    if (changed[PGT_HOLSTER])         g.holster_sec = x[PGT_HOLSTER];
    if (changed[PGT_RAISE])           g.raise_sec = x[PGT_RAISE];

    const float damage = all && isfinite(all->damage) ? clampf(all->damage, 0.0f, MOST_ALL) : 1.0f;
    const float recoil = all && isfinite(all->recoil) ? clampf(all->recoil, 0.0f, MOST_ALL) : 1.0f;
    const float spread = all && isfinite(all->spread) ? clampf(all->spread, 0.0f, MOST_ALL) : 1.0f;
    const float blast = all && isfinite(all->blast) ? clampf(all->blast, 0.0f, MOST_ALL) : 1.0f;
    const float push = all && isfinite(all->push) ? clampf(all->push, 0.0f, MOST_ALL) : 1.0f;
    if (blast != 1.0f) {
        g.blast_damage *= blast;
        g.blast_damage_armour *= blast;
    }
    if (push != 1.0f) g.blast_force *= push;
    if (damage != 1.0f) {
        g.damage_near *= damage;
        g.damage_far *= damage;
        g.damage_very_far *= damage;
        g.armour_near *= damage;
        g.armour_far *= damage;
        g.zap_damage *= damage;
        g.zap_damage_armour *= damage;
    }
    if (recoil != 1.0f) {
        float *const part[] = {
            &g.kick_pitch_deg, &g.kick_pitch_random_deg, &g.kick_yaw_deg, &g.kick_yaw_random_deg, &g.kick_yaw_exclude_deg,
            &g.kick_roll_deg, &g.kick_roll_min_deg, &g.kick_roll_max_deg, &g.perm_pitch_deg, &g.perm_pitch_random_deg,
            &g.perm_yaw_deg, &g.perm_yaw_random_deg, &g.perm_yaw_exclude_deg, &g.perm_pitch_exclude_deg,
            &g.overheat_pitch_deg, &g.overheat_pitch_random_deg, &g.overheat_yaw_deg, &g.overheat_yaw_random_deg,
        };
        for (size_t i = 0; i < sizeof(part) / sizeof(part[0]); ++i) *part[i] *= recoil;
        scale(g.drift_pitch_deg, 3, recoil);
        scale(g.drift_yaw_deg, 3, recoil);
        scale(g.drift_hip_pitch_deg, 3, recoil);
        scale(g.drift_hip_yaw_deg, 3, recoil);
    }
    if (spread != 1.0f) {
        float *const part[] = {&g.spread_stand_deg, &g.spread_run_deg, &g.spread_sprint_deg, &g.spread_crouch_deg,
                               &g.spread_air_deg, &g.spread_wallrun_deg,
                               &g.pattern_hip, &g.pattern_ads};
        for (size_t i = 0; i < sizeof(part) / sizeof(part[0]); ++i) *part[i] *= spread;
        scale(g.spread_ads_deg, 3, spread);
        scale(g.spread_kick_deg, 3, spread);
        scale(g.spread_kick_ads_deg, 3, spread);
        scale(g.spread_kick_max_deg, 3, spread);
        scale(g.spread_kick_max_ads_deg, 3, spread);
    }
    *out = g;
}
