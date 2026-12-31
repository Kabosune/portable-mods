#include "qm_tune.h"

#include <math.h>
#include <stddef.h>

typedef struct entry { qmt_setting s; size_t at; } entry;

#define F(id, field, key, label, fmt, help, lo, hi, group, adv) [id] = {{key, label, fmt, help, lo, hi, group, QMT_FLOAT, adv}, offsetof(qm_params_t, field)}
#define I(id, field, key, label, fmt, help, lo, hi, group, adv) [id] = {{key, label, fmt, help, lo, hi, group, QMT_INT, adv}, offsetof(qm_params_t, field)}
#define B(id, field, key, label, help, group, adv) [id] = {{key, label, "%.0f", help, 0, 1, group, QMT_SWITCH, adv}, offsetof(qm_params_t, field)}
#define MS "%.2f m/s"
#define MSS "%.1f m/s^2"

static const entry kList[QMT_COUNT] = {
    F(QMT_RUN_SPEED, max_speed, "run_speed", "Run Speed", MS, "Top speed on the ground without sprinting.", 1, 20, QMT_G_GROUND, 0),
    F(QMT_SPRINT_SPEED, sprint_speed, "sprint_speed", "Sprint Speed", MS, "0 = no sprint.", 0, 20, QMT_G_GROUND, 0),
    F(QMT_CROUCH_SPEED, crouch_speed, "crouch_speed", "Crouch Speed", MS, "0 = a part of the run speed.", 0, 10, QMT_G_GROUND, 1),
    F(QMT_GROUND_ACCEL, ground_accel, "ground_accel", "Ground Acceleration", "%.1f", "How quickly you reach your speed.", 1, 30, QMT_G_GROUND, 0),
    F(QMT_GROUND_ACCEL_ABS, ground_accel_abs, "ground_accel_abs", "Ground Acceleration", MSS, "How quickly you reach your speed.", 2, 150, QMT_G_GROUND, 1),
    F(QMT_FRICTION, friction, "friction", "Friction", "%.1f", "How quickly the ground stops you.", 0, 15, QMT_G_GROUND, 0),
    F(QMT_STOP_SPEED, stop_speed, "stop_speed", "Full Braking Below", MS, "Friction brakes slow movement as if it had this speed.", 0, 10, QMT_G_GROUND, 1),
    F(QMT_GROUND_DECEL, ground_decel, "ground_decel", "Ground Braking", MSS, "How quickly you stop.", 1, 150, QMT_G_GROUND, 1),
    F(QMT_GROUND_FREE_DECEL, ground_free_decel, "ground_free_decel", "Ground Braking", MSS, "How quickly speed you do not ask for goes away.", 1, 150, QMT_G_GROUND, 1),

    F(QMT_GRAVITY, gravity, "gravity", "Gravity", MSS, "How hard you are pulled down.", 2, 40, QMT_G_JUMP, 0),
    F(QMT_JUMP_SPEED, jump_speed, "jump_speed", "Jump Speed", MS, "Upward speed of a jump. Higher speed, higher jump.", 1, 20, QMT_G_JUMP, 0),
    I(QMT_AIR_JUMPS, air_jump_count, "air_jumps", "Air Jumps", "%.0f", "Jumps before you must touch the ground or a wall. 1 = double jump. Needs an Air Jump Speed.", 0, 5, QMT_G_JUMP, 0),
    F(QMT_AIR_JUMP_SPEED, air_jump_speed, "air_jump_speed", "Air Jump Speed", MS, "Upward speed of a jump in the air.", 0, 20, QMT_G_JUMP, 1),
    F(QMT_AIR_JUMP_REDIRECT, air_jump_redirect, "air_jump_redirect", "Air Jump Push", MS, "How far a jump in the air turns you to where you steer.", 0, 12, QMT_G_JUMP, 1),
    B(QMT_AUTO_BHOP, auto_bhop, "auto_bhop", "Auto-Bhop", "Holding jump jumps again as soon as you land.", QMT_G_JUMP, 0),
    F(QMT_COYOTE, coyote_time_sec, "coyote", "Late Jump", "%.2f s", "You can still jump this long after running off an edge.", 0, 0.5f, QMT_G_JUMP, 1),
    F(QMT_JUMP_BUFFER, jump_buffer_sec, "jump_buffer", "Early Jump", "%.2f s", "A press this long before landing still jumps.", 0, 0.5f, QMT_G_JUMP, 1),
    F(QMT_CROUCH_JUMP, crouch_jump_boost, "crouch_jump", "Crouch Jump Bonus", MS, "Added to a jump while crouched.", 0, 5, QMT_G_JUMP, 1),
    F(QMT_LAND_JUMP_HEIGHT, land_jump_height_frac, "land_jump_height", "Jump Height After Landing", "%.2fx", "The next jump right after a landing.", 0.1f, 1, QMT_G_JUMP, 1),
    F(QMT_HOP_LOSS, hop_speed_loss, "hop_loss", "Hop Speed Loss", MS, "Speed lost when you jump again soon after landing.", 0, 6, QMT_G_JUMP, 1),
    F(QMT_LAND_HOP_HEIGHT, land_hop_height_frac, "land_hop_height", "Quick Hop Height", "%.2fx", "Jump height right after a landing.", 0.1f, 1, QMT_G_JUMP, 1),
    F(QMT_LAND_HOP_LOSS, land_hop_speed_loss, "land_hop_loss", "Quick Hop Speed Loss", MS, "Speed lost by a jump right after a landing.", 0, 6, QMT_G_JUMP, 1),

    F(QMT_AIR_ACCEL, air_accel, "air_accel", "Air Acceleration", "%.1f", "How strongly you can steer in the air.", 0, 150, QMT_G_AIR, 0),
    F(QMT_AIR_ACCEL_ABS, air_accel_abs, "air_accel_abs", "Air Acceleration", MSS, "How strongly you can steer in the air.", 0.5f, 60, QMT_G_AIR, 0),
    F(QMT_AIR_CAP, air_wish_cap, "air_cap", "Air Steering Speed", MS, "Steering in the air pushes you up to this speed.", 0, 15, QMT_G_AIR, 0),
    F(QMT_AIR_CONTROL, air_control, "air_control", "Air Control", "%.1f", "Turning in the air with forward held. 0 = off.", 0, 15, QMT_G_AIR, 0),
    F(QMT_AIR_TURN, air_turn_accel, "air_turn", "Air Turn Push", "%.3f m/s^2", "A small extra push that bends your path in the air.", 0, 5, QMT_G_AIR, 1),

    B(QMT_LURCH, tap_strafe_enabled, "lurch", "Tap-Strafe (Lurch)", "A fresh key press just after a jump turns your speed.", QMT_G_LURCH, 0),
    F(QMT_LURCH_STRENGTH, tap_strafe_strength, "lurch_strength", "Lurch Strength", "%.2f", "How far it turns you.", 0, 1.5f, QMT_G_LURCH, 0),
    F(QMT_LURCH_WINDOW, tap_strafe_window_sec, "lurch_window", "Lurch Window", "%.2f s", "It works this long after a jump.", 0.05f, 1, QMT_G_LURCH, 1),
    F(QMT_LURCH_FULL, tap_strafe_full_sec, "lurch_full", "Full Strength For", "%.2f s", "Then it fades until the window ends.", 0, 0.6f, QMT_G_LURCH, 1),
    F(QMT_LURCH_KEEP, tap_strafe_retention, "lurch_keep", "Speed Kept at 90 deg", "%.2fx", "Speed left after a quarter turn.", 0.5f, 1, QMT_G_LURCH, 1),
    F(QMT_LURCH_LIMIT, tap_strafe_max_delta, "lurch_limit", "Most Speed Turned", MS, "One lurch never changes more speed than this.", 0.1f, 20, QMT_G_LURCH, 1),

    B(QMT_SLIDE, slide_enabled, "slide", "Slide", "Crouch at speed to slide.", QMT_G_SLIDE, 0),
    F(QMT_SLIDE_BOOST, slide_boost, "slide_boost", "Slide Boost", MS, "Speed added when a slide starts.", 0, 12, QMT_G_SLIDE, 0),
    F(QMT_SLIDE_BOOST_CAP, slide_boost_cap, "slide_boost_cap", "Boost Up To", MS, "The boost never lifts you above this speed.", 0.5f, 30, QMT_G_SLIDE, 1),
    F(QMT_SLIDE_FRICTION, slide_friction, "slide_friction", "Slide Friction", "%.2f", "How quickly a slide slows down.", 0, 5, QMT_G_SLIDE, 0),
    F(QMT_SLIDE_DECEL, slide_decel, "slide_decel", "Slide Slowdown", "%.2f m/s^2", "Speed lost every second on flat ground.", 0.05f, 15, QMT_G_SLIDE, 0),
    F(QMT_SLIDE_KEEP, slide_keep_per_sec, "slide_keep", "Slide Speed Kept", "%.2fx per s", "Part of the speed left after one second. 1 = all.", 0.1f, 1, QMT_G_SLIDE, 1),
    F(QMT_SLIDE_SLOPE, slide_slope_accel, "slide_slope", "Downhill Pull", MSS, "How much a slope speeds up a slide.", 0, 40, QMT_G_SLIDE, 1),
    F(QMT_SLIDE_JUMP_BOOST, slide_jump_boost, "slide_jump_boost", "Slide Jump Boost", MS, "Speed added when you jump out of a slide.", 0, 6, QMT_G_SLIDE, 1),
    F(QMT_SLIDE_JUMP_SPEED, slide_jump_speed, "slide_jump_speed", "Slide Jump Speed", MS, "Upward speed of a jump out of a slide.", 1, 20, QMT_G_SLIDE, 1),
    F(QMT_SLIDE_MIN, slide_min_speed, "slide_min", "Slide From", MS, "The least speed that starts a slide.", 0, 15, QMT_G_SLIDE, 1),
    F(QMT_SLIDE_EXIT, slide_exit_speed, "slide_exit", "Slide Ends Below", MS, "Slower than this you just crouch.", 0, 10, QMT_G_SLIDE, 1),
    F(QMT_SLIDE_COOLDOWN, slide_cooldown_sec, "slide_cooldown", "Boost Cooldown", "%.2f s", "Only counts with Slide Boost set to Classic.", 0, 5, QMT_G_SLIDE, 1),
    F(QMT_SLIDE_MAX, slide_max_speed, "slide_max", "Slide Speed Limit", MS, "0 = no limit.", 0, 60, QMT_G_SLIDE, 1),
    F(QMT_SLIDE_STEER, slide_steer_accel, "slide_steer", "Slide Steering", "%.2f", "How far you can steer a slide.", 0, 5, QMT_G_SLIDE, 1),

    B(QMT_WALL, wall_run_enabled, "wall_run", "Wall Run", "Jump along a wall to run on it.", QMT_G_WALL, 0),
    B(QMT_CROUCH_KICK, crouch_kick, "crouch_kick", "Crouch Kick", "Press crouch and jump together in the first 25 ms of wall contact or as you run off the edge for an extra push away. Holding crouch in advance gives no extra push.", QMT_G_WALL, 0),
    B(QMT_WALL_CROUCH, wall_run_crouch_hold, "wall_crouch", "Wall Run While Crouching", "Our own addition, not in the game. On: crouch held before you touch the wall no longer pushes you off, so you can wall run and land in a slide. Press crouch again on the wall to let go. Off: any crouch lets go.", QMT_G_WALL, 0),
    F(QMT_WALL_TIME, wall_run_time_limit, "wall_time", "Wall Run Time", "%.2f s", "The longest run on one wall.", 0.25f, 30, QMT_G_WALL, 0),
    F(QMT_WALL_SPEED, wall_run_max_speed, "wall_speed", "Wall Run Speed", MS, "The speed a run builds up to.", 2, 30, QMT_G_WALL, 0),
    F(QMT_WALL_JUMP_OUT, wall_jump_out, "wall_jump_out", "Wall Jump Away", MS, "Speed away from the wall.", 0, 20, QMT_G_WALL, 0),
    F(QMT_WALL_JUMP_UP, wall_jump_up, "wall_jump_up", "Wall Jump Up", MS, "Upward speed of a wall jump.", 0, 20, QMT_G_WALL, 0),
    F(QMT_WALL_JUMP_GAIN, wall_jump_input, "wall_jump_gain", "Wall Jump Speed Gain", MS, "Speed every wall jump adds where you steer. This is what chains build on.", 0, 10, QMT_G_WALL, 0),
    F(QMT_WALL_ACCEL, wall_run_accel, "wall_accel", "Wall Acceleration", MSS, "How quickly a run gets to its speed.", 2, 100, QMT_G_WALL, 1),
    F(QMT_WALL_FRICTION, wall_run_friction, "wall_friction", "Wall Friction", "%.2f", "How quickly speed above the wall run speed fades.", 0, 10, QMT_G_WALL, 1),
    F(QMT_WALL_LIFT, wall_run_up_boost, "wall_lift", "Lift on Contact", MS, "You rise at least this fast when you touch the wall.", 0, 15, QMT_G_WALL, 1),
    F(QMT_WALL_GRAVITY, wall_run_gravity_ramp, "wall_gravity", "Gravity Returns Over", "%.2f s", "Touching a wall stops gravity; it comes back over this time.", 0, 5, QMT_G_WALL, 1),
    F(QMT_WALL_CLIMB, wall_run_max_climb, "wall_climb", "Wall Climb Speed", MS, "The fastest you can go up a wall.", 0, 20, QMT_G_WALL, 1),
    F(QMT_WALL_REACH, wall_run_probe_dist, "wall_reach", "Attach Distance", "%.2f m", "How near a wall must be.", 0.1f, 1.5f, QMT_G_WALL, 1),
    F(QMT_WALL_MIN_SPEED, wall_run_min_speed, "wall_min_speed", "Attach From", MS, "The least speed along the wall.", 0, 8, QMT_G_WALL, 1),
    F(QMT_WALL_GRACE, wall_coyote_sec, "wall_grace", "Late Wall Jump", "%.2f s", "You can still wall jump this long after a run ends.", 0, 0.5f, QMT_G_WALL, 1),
    F(QMT_WALL_TILT, wall_run_tilt_deg, "wall_tilt", "Wall Lean", "%.0f deg", "How far the view leans on a wall, before Camera Tilt.", 0, 45, QMT_G_WALL, 1),

    B(QMT_DASH, dash_enabled, "dash", "Dash", "A quick burst in any direction.", QMT_G_DASH, 0),
    F(QMT_DASH_SPEED, dash_impulse, "dash_speed", "Dash Speed", MS, "Speed of the burst.", 3, 40, QMT_G_DASH, 0),
    F(QMT_DASH_JUMP, dash_jump_boost, "dash_jump", "Dash Jump Boost", MS, "Speed added by a well-timed jump in a dash.", 0, 12, QMT_G_DASH, 0),
    I(QMT_DASH_COUNT, dash_max_stamina, "dash_count", "Dashes in a Row", "%.0f", "Until you must wait for one to come back.", 1, 6, QMT_G_DASH, 1),
    F(QMT_DASH_RECHARGE, dash_recharge_sec, "dash_recharge", "Dash Recharge", "%.1f s", "Time for one dash to come back.", 0.2f, 20, QMT_G_DASH, 1),

    B(QMT_BOUNCE, wall_bounce_enabled, "bounce", "Wall Bounce", "Jump off a wall next to you.", QMT_G_BOUNCE, 0),
    F(QMT_BOUNCE_PUSH, wall_bounce_push, "bounce_push", "Bounce Away", MS, "Speed away from the wall.", 0, 20, QMT_G_BOUNCE, 0),
    F(QMT_BOUNCE_UP, wall_bounce_up, "bounce_up", "Bounce Up", MS, "Upward speed of a bounce.", 0, 20, QMT_G_BOUNCE, 0),
};

const qmt_setting *qmt_info(int id) { return id < 0 || id >= QMT_COUNT ? NULL : &kList[id].s; }

const char *qmt_group_name(int group) {
    static const char *const names[QMT_GROUP_COUNT] = {"Running", "Jumping", "Air Steering", "Tap-Strafe", "Sliding", "Wall Running", "Dash", "Wall Bounce"};
    return group < 0 || group >= QMT_GROUP_COUNT ? "" : names[group];
}

int qmt_group_switch(int group) {
    switch (group) {
    case QMT_G_LURCH:  return QMT_LURCH;
    case QMT_G_SLIDE:  return QMT_SLIDE;
    case QMT_G_WALL:   return QMT_WALL;
    case QMT_G_DASH:   return QMT_DASH;
    case QMT_G_BOUNCE: return QMT_BOUNCE;
    default:           return -1;
    }
}

float qmt_get(const qm_params_t *p, int id) {
    if (id < 0 || id >= QMT_COUNT) return 0.0f;
    const char *at = (const char *)p + kList[id].at;
    return kList[id].s.kind == QMT_FLOAT ? *(const float *)(const void *)at : (float)*(const int *)(const void *)at;
}

int qmt_set(qm_params_t *p, int id, float value) {
    if (id < 0 || id >= QMT_COUNT || !isfinite(value)) return 0;
    const qmt_setting *s = &kList[id].s;
    char *at = (char *)p + kList[id].at;
    value = value < s->lo ? s->lo : (value > s->hi ? s->hi : value);
    if (s->kind == QMT_FLOAT) *(float *)(void *)at = value;
    else *(int *)(void *)at = (int)floorf(value + 0.5f);
    return 1;
}

void qmt_base(qm_preset_id_t preset, int wall_run, qm_params_t *p) {
    qm_preset_defaults(preset, p);
    if (!wall_run || p->wall_run_time_limit > 0.0f) return;
    qm_params_t t;
    qm_preset_defaults(QM_PRESET_TITANFALL2, &t);
#define COPY(field) p->field = t.field
    COPY(wall_run_probe_dist);   COPY(wall_run_min_speed);
    COPY(wall_run_min_air_sec);  COPY(wall_run_time_limit);
    COPY(wall_run_max_speed);    COPY(wall_run_back_speed);
    COPY(wall_run_accel);        COPY(wall_run_friction);
    COPY(wall_run_max_climb);    COPY(wall_run_climb_accel);
    COPY(wall_run_auto_climb);   COPY(wall_run_up_boost);
    COPY(wall_run_gravity_ramp); COPY(wall_run_slip_start);
    COPY(wall_run_slip_sec);     COPY(wall_run_idle_slip);
    COPY(wall_run_fall_push);    COPY(wall_run_away_dot);
    COPY(wall_run_away_sec);     COPY(wall_run_turn_dot);
    COPY(wall_run_same_wall_dot); COPY(wall_run_top_decel);
    COPY(wall_jump_out);         COPY(wall_jump_up);
    COPY(wall_jump_input);       COPY(wall_jump_repel_sec);
    COPY(wall_run_tilt_deg);     COPY(wall_run_tilt_rate);
    COPY(wall_run_tilt_lead_sec); COPY(wall_coyote_sec);
    COPY(wall_run_game_rules);   COPY(wall_run_max_lean);
#undef COPY
}

int qmt_used(const qm_params_t *b, int id) {
    switch (id) {
    case QMT_GROUND_ACCEL:      return b->ground_accel_abs <= 0.0f;
    case QMT_GROUND_ACCEL_ABS:  return b->ground_accel_abs > 0.0f;
    case QMT_FRICTION:
    case QMT_STOP_SPEED:        return b->ground_decel <= 0.0f && b->ground_free_decel <= 0.0f;
    case QMT_GROUND_DECEL:      return b->ground_decel > 0.0f;
    case QMT_GROUND_FREE_DECEL: return b->ground_free_decel > 0.0f;
    case QMT_CROUCH_JUMP:       return b->crouch_jump_boost > 0.0f;
    case QMT_LAND_JUMP_HEIGHT:  return b->land_jump_height_frac > 0.0f;
    case QMT_HOP_LOSS:          return b->hop_loss_sec > 0.0f;
    case QMT_LAND_HOP_HEIGHT:
    case QMT_LAND_HOP_LOSS:     return b->land_hop_sec > 0.0f;
    case QMT_AIR_ACCEL:
    case QMT_AIR_CONTROL:       return b->air_accel_abs <= 0.0f;
    case QMT_AIR_ACCEL_ABS:
    case QMT_AIR_TURN:          return b->air_accel_abs > 0.0f;
    case QMT_LURCH_KEEP:        return b->tap_strafe_max_delta <= 0.0f;
    case QMT_LURCH_LIMIT:       return b->tap_strafe_max_delta > 0.0f;
    case QMT_SLIDE_FRICTION:    return b->slide_decel <= 0.0f;
    case QMT_SLIDE_DECEL:
    case QMT_SLIDE_KEEP:        return b->slide_decel > 0.0f;
    case QMT_SLIDE_BOOST_CAP:   return b->slide_boost_cap > 0.0f;
    case QMT_SLIDE_JUMP_BOOST:  return b->slide_jump_speed <= 0.0f;
    case QMT_SLIDE_JUMP_SPEED:  return b->slide_jump_speed > 0.0f;
    case QMT_WALL_MIN_SPEED:    return !b->wall_run_game_rules;
    case QMT_CROUCH_KICK:       return b->crouch_kick;
    default:                    return id >= 0 && id < QMT_COUNT;
    }
}
