/* rope_anim.c - see rope_anim.h */

#include "rope_anim.h"

#include <math.h>
#include <string.h>

#define PI 3.14159265358979323846f
#define HIPS 0.95f   /* Hips above the feet, m (default skeleton) */
#define ARM  0.62f   /* From between the shoulders to a hand that hangs */

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float ease(float a, float b, float v) { v = clampf((v - a) / (b - a), 0.0f, 1.0f); return v * v * (3.0f - 2.0f * v); }
static float follow(float rate, float dt) { return 1.0f - expf(-rate * dt); }
static float wrap(float a) { a = fmodf(a + PI, 2.0f * PI); return a < 0.0f ? a + PI : a - PI; }
static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float len(const float a[3]) { return sqrtf(dot(a, a)); }
static void  set(float o[3], float x, float y, float z) { o[0] = x; o[1] = y; o[2] = z; }
static void  copy(float o[3], const float a[3]) { memmove(o, a, 3 * sizeof *o); }
static void  add(float o[3], const float a[3], const float b[3], float k) { for (int i = 0; i < 3; i++) o[i] = a[i] + b[i] * k; }
static void  unit(float a[3], float x, float y, float z) {
    const float l = len(a);
    if (l > 1e-4f) set(a, a[0] / l, a[1] / l, a[2] / l);
    else           set(a, x, y, z);
}
static void toward(float v[3], const float to[3], float share) { for (int i = 0; i < 3; i++) v[i] += (to[i] - v[i]) * share; }

static uint32_t roll(ra_state_t* a, uint32_t n) {
    a->seed = a->seed * 1664525u + 1013904223u;
    return (a->seed >> 12) % n;
}

/* One of `n` clips, but none of the last three when there is a choice. */
static int pick(ra_state_t* a, int kind, const int* clips, int n) {
    int fresh[16], count = 0;
    for (int i = 0; i < n && count < 16; i++) {
        int used = 0;
        for (int k = 0; k < (n > 3 ? 3 : n - 1); k++) used |= a->recent[kind][k] == clips[i];
        if (!used) fresh[count++] = clips[i];
    }
    const int c = count ? fresh[roll(a, (uint32_t)count)] : clips[0];
    memmove(&a->recent[kind][1], &a->recent[kind][0], 3 * sizeof(int));
    a->recent[kind][0] = c;
    return c;
}

static void play(ra_state_t* a, int clip, float fade, float rate, int mirrored) {
    sp_track_play(&a->track, clip, fade, rate, mirrored);
    a->clip = clip;
}
static void enter(ra_state_t* a, ra_mode_t mode) { a->mode = mode; a->mode_time = 0.0f; a->soon = 0; }

void ra_init(ra_state_t* a, uint32_t seed) {
    if (!a) return;
    memset(a, 0, sizeof *a);
    a->seed = seed * 2654435761u + 97u;
    ra_cut(a);
}
void ra_cut(ra_state_t* a) {
    if (!a) return;
    a->ready = 0;
    a->clip = -1;
    enter(a, RA_FOOT);
    sp_track_init(&a->track);
    sp_state_init(&a->pose);
    courier_init(&a->courier);
    set(a->up, 0.0f, 0.0f, 1.0f);
    set(a->offset, 0.0f, 0.0f, 0.0f);
    a->hold[0] = a->hold[1] = a->flat_n = a->lean = a->yaw_rate = a->dangle = 0.0f;
    a->seen_catch = a->seen_release = a->seen_jump = a->seen_land = a->seen_wall = RS_LONG_AGO;
    a->line_hand = 1;
    a->flip = a->last_way = -1;
    a->upending = a->wanted = 0;
    a->pace = 0.0f;
    memset(a->limb, 0, sizeof a->limb);
    memset(a->stood, 0, sizeof a->stood);
    memset(a->stand, 0, sizeof a->stand);
    memset(a->recent, -1, sizeof a->recent);
}

const char* ra_mode_name(ra_mode_t m) {
    static const char* const k[RA_MODES] = { "on foot", "landing", "slide", "catch", "arc", "dangle", "leap", "trick", "rise", "float", "fall", "long fall",
        "dive", "legs down", "wall ahead", "wall beside", "wall behind" };
    return (int)m >= 0 && m < RA_MODES ? k[m] : "?";
}

/* ---- Surroundings ------------------------------------------------------------------------------ */

void ra_look_around(rs_raycast_fn_t raycast, void* ctx, const rs_state_t* s, const rs_motion_t* m, ra_near_t* out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (!raycast || !s || !m) return;
    const float yaw = m->facing_yaw_rad, fx = -sinf(yaw), fy = cosf(yaw);
    float o[3] = { s->pos[0], s->pos[1], s->pos[2] + 0.9f };
    static const float side[5][2] = { { 0, 0 }, { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (int i = 0; i < 6 && out->planes < RA_PLANES; i++) {
        float d[3] = { 0.0f, 0.0f, -1.0f }, far = 2.6f;
        rs_raycast_hit_t h;
        if (i == 1) { /* A wall being touched is asked for first, straight on */
            if (!m->wall_touching) continue;
            set(d, -m->wall_normal[0], -m->wall_normal[1], 0.0f);
            far = 1.4f;
        } else if (i > 1) {
            set(d, fx * side[i - 1][0] + fy * side[i - 1][1], fy * side[i - 1][0] - fx * side[i - 1][1], 0.0f);
            far = 1.5f;
        }
        unit(d, 0.0f, 0.0f, -1.0f);
        memset(&h, 0, sizeof h);
        if (!raycast(o, d, far, &h, ctx) || !h.hit || !isfinite(len(h.point) + len(h.normal)) || len(h.normal) < 0.5f) continue;
        if (i == 0 ? h.normal[2] < 0.5f : fabsf(h.normal[2]) > 0.3f) continue;
        int known = 0;
        for (int k = 0; k < out->planes; k++) {
            float off[3];
            add(off, h.point, out->plane[k].pos, -1.0f);
            known |= dot(h.normal, out->plane[k].normal) > 0.98f && fabsf(dot(off, h.normal)) < 0.05f;
        }
        if (known) continue;
        copy(out->plane[out->planes].pos, h.point);
        copy(out->plane[out->planes].normal, h.normal);
        out->ground |= i == 0;
        out->planes++;
    }
}

/* ---- Choosing ------------------------------------------------------------------------------------ */

/* `round`: the turn is as good as over, `peak`: the fastest it turns (s and rad/s at normal speed). */
typedef enum way { WAY_BACK, WAY_FRONT, WAY_SIDE, WAY_LONG } way_t;
typedef struct flip { int clip; float round, peak; way_t way; } flip_t;
#define QUICK_FLIPS 6
#define SPIN_LIMIT  21.0f  /* The fastest the body turns in a flip, rad/s */
#define HELD_AIR    0.45f  /* With the line button still down the next line comes about this soon */
static const flip_t FLIP[] = {
    { SP_QUICK_BACK_TUCK, 0.44f, 16.4f, WAY_BACK }, { SP_QUICK_BACK_SPLIT, 0.48f, 15.0f, WAY_BACK }, { SP_QUICK_BACK_TWIST, 0.52f, 23.7f, WAY_BACK },
    { SP_QUICK_FRONT_PIKE, 0.47f, 16.0f, WAY_FRONT }, { SP_QUICK_SIDE_TUCK, 0.45f, 15.4f, WAY_SIDE }, { SP_QUICK_SCREW, 0.53f, 17.9f, WAY_LONG },
    { SP_FLIP_BACK_STRAIGHT, 1.00f, 7.3f, WAY_BACK }, { SP_FLIP_BACK_TWO_TWISTS, 1.04f, 18.9f, WAY_BACK }, { SP_FLIP_BACK_KICK_TUCK, 0.82f, 9.7f, WAY_BACK },
    { SP_FLIP_BACK_DOUBLE_TUCK, 1.23f, 13.0f, WAY_BACK }, { SP_FLIP_FRONT_SCISSOR, 0.92f, 8.1f, WAY_FRONT }, { SP_CARTWHEEL_SPLIT, 1.00f, 7.4f, WAY_SIDE },
    { SP_BARREL_ROLL_FLAT, 0.91f, 13.7f, WAY_LONG } };
enum { FLIPS = sizeof FLIP / sizeof *FLIP };

/* The speed that has the turn over after `air` seconds; 0 = it cannot be. */
static float flip_rate(const flip_t* f, float air) {
    const float most = fminf(1.25f, SPIN_LIMIT / f->peak), rate = clampf(f->round / (0.85f * air), 0.9f, 1.25f);
    return f->round / most > air ? 0.0f : fminf(rate, most);
}

/* A flip that fits the way it goes and is over in time, not one of the last two. `held`: a new line comes soon. */
static int start_flip(ra_state_t* a, const rs_state_t* s, const rs_motion_t* m, int held) {
    const float room = m->time_to_land - 0.25f, flat = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1]);
    const float climb = atan2f(s->vel[2], fmaxf(flat, 0.1f)), turn = fabsf(m->turn_rate);
    uint32_t share[FLIPS], sum = 0;
    for (int i = 0; i < FLIPS; i++) {
        const way_t way = FLIP[i].way;
        const int big = i >= QUICK_FLIPS;
        /* The long ones need a high flight; those with two turns, which cannot be hurried, a very high one */
        int used = big && (held || s->vel[2] < 2.0f || (FLIP[i].peak > 12.0f && m->time_to_land < 2.0f));
        for (int k = 0; k < 2; k++) used |= a->recent[1][k] == FLIP[i].clip;
        share[i] = 0;
        if (used || flip_rate(&FLIP[i], held ? fminf(HELD_AIR + 0.15f, room) : room) <= 0.0f) continue; /* The last bit may go on into the catch */
        float w = way == WAY_BACK ? 1.0f + 1.5f * ease(0.3f, 0.9f, climb) : way == WAY_SIDE ? 2.0f + 5.0f * ease(0.2f, 0.9f, turn) : 2.0f + 2.5f * ease(0.6f, 0.1f, climb) * ease(8.0f, 20.0f, flat);
        if (big) w *= m->time_to_land > 2.0f ? 0.4f : 0.2f;
        if ((int)way == a->last_way) w *= 0.35f;
        share[i] = (uint32_t)(100.0f * w);
        sum += share[i];
    }
    if (!sum) return 0;
    int n = 0;
    for (uint32_t at = roll(a, sum); at >= share[n]; n++) at -= share[n];
    /* Sideways goes over the shoulder on the inside of the turn; drawn over the right one, the long cartwheel over the left */
    int mirrored = (int)roll(a, 2);
    if (FLIP[n].way == WAY_SIDE && turn > 0.15f) mirrored = (m->turn_rate > 0.0f) != (FLIP[n].clip == SP_CARTWHEEL_SPLIT);
    memmove(&a->recent[1][1], &a->recent[1][0], 3 * sizeof(int));
    a->recent[1][0] = FLIP[n].clip;
    a->last_way = (int)FLIP[n].way;
    play(a, FLIP[n].clip, 0.12f, flip_rate(&FLIP[n], held ? HELD_AIR : fminf(room, 0.7f)), mirrored);
    if (a->track.rate[0] <= 0.0f) a->track.rate[0] = fminf(1.25f, SPIN_LIMIT / FLIP[n].peak);
    enter(a, RA_TRICK);
    a->flip = n;
    return 1;
}

/* How upright the flip has the body now: 1 = feet down, -1 = head down */
static float flip_up(const ra_state_t* a) {
    sp_pose_t now;
    if (a->flip < 0 || a->clip != FLIP[a->flip].clip) return 1.0f;
    sp_clip_sample(a->clip, a->track.layer[0].time, a->track.layer[0].mirrored, &now);
    return 1.0f - 2.0f * (now.rot[SP_HIPS][0] * now.rot[SP_HIPS][0] + now.rot[SP_HIPS][1] * now.rot[SP_HIPS][1]);
}

/* Something else is wanted in the middle of a flip: hardly begun it is dropped, otherwise the rest goes by quickly. */
static int finish_flip(ra_state_t* a) {
    if (a->mode != RA_TRICK) return 0;
    const float up = flip_up(a);
    if (up > 0.5f || (up > 0.2f && a->track.layer[0].time < 0.4f * FLIP[a->flip].round)) return 0;
    a->track.rate[0] = fminf(3.0f, SPIN_LIMIT / FLIP[a->flip].peak);
    return 1;
}

typedef struct trick { int clip; float seconds, lift; } trick_t; /* lift: least upward speed it looks right with */

static void start_float(ra_state_t* a, ra_style_t style, const rs_state_t* s, const rs_motion_t* m) {
    static const trick_t full[] = { { SP_LEAP_LONG_REACH, 1.2f, -4 }, { SP_RECLINE_MIDAIR, 1.4f, 2 }, { SP_SPIN_SHOE_GRAB, 1.35f, 2 }, { SP_HOP_KNEE_UP, 0.8f, -2 }, { SP_LINE_HAUL_UP, 0.75f, 1 } };
    static const trick_t calm[] = { { SP_LEAP_LONG_REACH, 1.2f, -4 }, { SP_HOP_KNEE_UP, 0.8f, -4 }, { SP_RECLINE_MIDAIR, 1.4f, 3 } };
    const trick_t* from = style == RA_STYLE_FULL ? full : calm;
    const int n = style == RA_STYLE_FULL ? 5 : 3;
    const float rate = 1.0f + 0.22f * ease(25.0f, 60.0f, m->speed); /* Quicker at Rocket speeds */
    int clip[8], count = 0;
    for (int i = 0; i < n; i++) {
        if (s->vel[2] >= from[i].lift && m->time_to_land > from[i].seconds / rate + 0.35f) clip[count++] = from[i].clip;
    }
    if (!count && m->time_to_land < 0.95f) return; /* No time: the legs are needed */
    if (!count) clip[count++] = SP_HOP_KNEE_UP;
    if (count == 1 && style == RA_STYLE_FULL) { /* Never without a choice */
        clip[1] = clip[0] == SP_LINE_HAUL_UP ? SP_HOP_KNEE_UP : SP_LINE_HAUL_UP;
        count = 2;
    }
    play(a, pick(a, 1, clip, count), 0.12f, rate, (int)roll(a, 2));
    a->flip = -1;
    enter(a, RA_TRICK);
}

/* Off the line without a jump: the better and faster, the sooner a flip. */
static void start_release(ra_state_t* a, ra_style_t style, const rs_state_t* s, const rs_motion_t* m, float quality) {
    const uint32_t of_five = quality > 0.35f && m->speed > 12.0f ? 4u : m->speed > 8.0f && s->vel[2] > 0.0f ? 2u : 0u;
    if (style == RA_STYLE_FULL && roll(a, 5) < of_five && start_flip(a, s, m, 0)) return;
    start_float(a, style, s, m);
}

static void start_arc(ra_state_t* a, ra_style_t style, const rs_motion_t* m, float fade) {
    static const int full[] = { SP_HANG_ARCH_KICK, SP_HANG_AIR_RUN, SP_HANG_TUCK_OPEN, SP_HANG_ANKLE_ON_KNEE, SP_HANG_SPLIT_LEAP, SP_HANG_FULL_TWIST, SP_HANG_LEGS_AHEAD, SP_HANG_LEG_FOLDED };
    static const int calm[] = { SP_HANG_LEGS_AHEAD, SP_HANG_ARCH_KICK, SP_HANG_LEG_FOLDED };
    static const int fast[] = { SP_HANG_ARCH_KICK, SP_HANG_TUCK_OPEN, SP_HANG_SPLIT_LEAP, SP_HANG_LEGS_AHEAD, SP_HANG_LEG_FOLDED, SP_HANG_FULL_TWIST };
    /* A short, quick arc has no time for running strides or a lounge */
    const int quick = m->line_length > 1.0f && m->speed / m->line_length > 1.3f;
    const int clip = style != RA_STYLE_FULL ? pick(a, 0, calm, 3) : quick ? pick(a, 0, fast, 6) : pick(a, 0, full, 8);
    play(a, clip, fade, 1.0f, a->line_hand == 0);
    a->far_end = 0;
    enter(a, RA_ARC);
}

static void choose_hand(ra_state_t* a, const rs_motion_t* m) {
    /* The hand on the anchor's side; straight ahead they take turns. A hand on a wall stays free. */
    const float right[2] = { cosf(a->yaw), sinf(a->yaw) };
    const float aside = m->line_dir[0] * right[0] + m->line_dir[1] * right[1];
    int hand = !a->line_hand;
    if (fabsf(aside) > 0.16f) hand = aside > 0.0f;
    if (m->wall_touching && m->wall_side == RS_WALL_LEFT) hand = 1;
    if (m->wall_touching && m->wall_side == RS_WALL_RIGHT) hand = 0;
    a->line_hand = hand;
}

static void start_catch(ra_state_t* a, ra_style_t style, const rs_motion_t* m, int from_ground) {
    static const int full[] = { SP_REACH_UP_LUNGE, SP_REACH_UP_KNEES_SNAP, SP_REACH_UP_SIDE_WHIP };
    const int hand = a->line_hand;
    a->place = clampf(0.5f + 0.5f * m->swing_angle_rad / 1.1f, 0.0f, 1.0f);
    if (from_ground) play(a, SP_PUSH_OFF_REACH_UP, 0.06f, 1.15f, !hand);
    else             play(a, style == RA_STYLE_FULL ? full[roll(a, 3)] : SP_REACH_UP_LUNGE, 0.08f, 1.2f, !hand);
    enter(a, RA_CATCH);
}

static int in_air(ra_mode_t m) { return m >= RA_RISE && m <= RA_LEGS_DOWN; }

static void choose_air(ra_state_t* a, ra_style_t style, const rs_state_t* s, const rs_motion_t* m) {
    const float up = s->vel[2], flat = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1]), land = m->time_to_land;
    ra_mode_t want;
    const int was = in_air(a->mode);
    const float edge = 1.2f; /* A state begun holds on a little */
    if (up < -1.0f && land < (a->mode == RA_LEGS_DOWN || a->mode == RA_DIVE || a->mode == RA_LONG_FALL ? 0.6f : 0.42f)) want = RA_LEGS_DOWN;
    else if (up > (a->mode == RA_RISE ? 2.0f - edge : 2.0f)) want = RA_RISE;
    else if (up > (a->mode == RA_FLOAT ? -6.0f - edge : -6.0f)) want = RA_FLOAT;
    else if (land > (a->mode == RA_DIVE ? 0.0f : 1.3f) && m->climb_rad < (a->mode == RA_DIVE ? -0.45f : -0.6f) && flat > (a->mode == RA_DIVE ? 7.0f : 10.0f)) want = RA_DIVE;
    else if (a->mode == RA_LONG_FALL || (land > 1.5f && m->fall_time > 1.5f)) want = RA_LONG_FALL;
    else want = RA_FALL;
    if (was && want == a->mode) return;
    if (was && a->mode_time < 0.22f && want != RA_LEGS_DOWN) return;
    switch (want) {
    case RA_RISE:      play(a, SP_AIR_RISE, 0.28f, 1.0f, (int)roll(a, 2)); break;
    case RA_FLOAT:     play(a, SP_AIR_FLOAT, 0.38f, 1.0f, (int)roll(a, 2)); break;
    case RA_DIVE:      play(a, SP_DIVE_ARMS_AHEAD, 0.42f, 1.0f, 0); break;
    case RA_LONG_FALL: play(a, SP_FALL_SPREAD, 0.45f, 1.0f, (int)roll(a, 2)); break;
    case RA_LEGS_DOWN: play(a, SP_AIR_LEGS_DOWN, 0.20f, 1.0f, (int)roll(a, 2)); break;
    default:           play(a, style == RA_STYLE_FULL && roll(a, 2) ? SP_FALL_PEDAL : SP_FALL_SIDE_ON, 0.35f, 1.0f, (int)roll(a, 2)); break;
    }
    enter(a, want);
}

static int wall_mode(const rs_motion_t* m, const ra_state_t* a) {
    /* Seen from the way the body moves, but one that is held on to stays the same kind */
    if (a->mode >= RA_WALL_FRONT && a->mode <= RA_WALL_BACK && m->speed < 3.0f) return a->mode;
    if (m->wall_side == RS_WALL_BACK) return m->since_wall_hit < 0.5f || m->since_jump < 0.5f ? RA_WALL_BACK : RA_WALL_FRONT;
    if (m->wall_side == RS_WALL_LEFT || m->wall_side == RS_WALL_RIGHT) return RA_WALL_SIDE;
    return RA_WALL_FRONT;
}

/* A hard hit bounces: which side it was on is asked of the body, not of the new way it moves */
static int hit_ahead(const ra_state_t* a, const rs_motion_t* m) {
    return -sinf(a->yaw) * m->wall_normal[0] + cosf(a->yaw) * m->wall_normal[1] < -0.6f;
}

static int is_wall(int mode) { return mode >= RA_WALL_FRONT && mode <= RA_WALL_BACK; }

static void choose(ra_state_t* a, ra_style_t style, const rs_state_t* s, const rs_motion_t* m, float dt) {
    const float flat = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1]);
    const int   full = style == RA_STYLE_FULL;
    /* A time that did not grow means it happened again */
#define NEW(seen, since) ((since) < 0.5f && (since) < (seen) + dt * 0.5f)
    const int caught = NEW(a->seen_catch, m->since_catch), released = NEW(a->seen_release, m->since_release);
    const int jumped = NEW(a->seen_jump, m->since_jump), landed = NEW(a->seen_land, m->since_land), hit = NEW(a->seen_wall, m->since_wall_hit);
#undef NEW
    a->seen_catch = m->since_catch;
    a->seen_release = m->since_release;
    a->seen_jump = m->since_jump;
    a->seen_land = m->since_land;
    a->seen_wall = m->since_wall_hit;
    const int held = a->wanted; /* The jump itself clears it for a moment */
    a->wanted = s->wants_line;

    if (m->action == RS_ACTION_SWING) {
        const int on_line = a->mode == RA_CATCH || a->mode == RA_ARC || a->mode == RA_DANGLE || is_wall(a->mode);
        a->dangle = m->swing_part == RS_SWING_HANG && fabsf(m->swing_angle_rad) < 0.35f ? a->dangle + dt : 0.0f;
        if (caught || !on_line) {
            if (caught || !a->upending) choose_hand(a, m);
            a->upending = finish_flip(a);
            if (a->upending) return;
            start_catch(a, style, m, a->mode == RA_FOOT || a->mode == RA_SLIDE || a->mode == RA_LAND);
            return;
        }
        if (m->wall_touching && s->line.active) { /* The feet take the wall, the hand keeps the line */
            const ra_mode_t w = (ra_mode_t)wall_mode(m, a);
            if (a->mode != w) {
                if (w == RA_WALL_SIDE) play(a, SP_WALL_RUN_BESIDE, 0.15f, 1.0f, m->wall_side == RS_WALL_LEFT);
                else                   play(a, w == RA_WALL_BACK ? SP_WALL_BACK_CROUCH : hit ? SP_WALL_BRACE : SP_WALL_HOLD, 0.12f, 1.0f, 0);
                enter(a, w);
            } else if (a->clip == SP_WALL_BRACE && sp_track_done(&a->track, 0.15f)) {
                play(a, SP_WALL_HOLD, 0.3f, 1.0f, 0);
            }
            return;
        }
        if (is_wall(a->mode)) {
            start_arc(a, style, m, 0.3f);
            return;
        }
        if (a->mode == RA_CATCH) {
            if (sp_track_done(&a->track, 0.22f)) start_arc(a, style, m, 0.24f);
            return;
        }
        if (a->mode == RA_ARC && a->dangle > 0.7f) {
            play(a, roll(a, 2) ? SP_HANG_STILL : SP_HANG_STILL_BOTH, 0.7f, 1.0f, a->line_hand == 0);
            a->spare_hand = a->clip == SP_HANG_STILL_BOTH;
            enter(a, RA_DANGLE);
        } else if (a->mode == RA_DANGLE && m->swing_part != RS_SWING_HANG && m->speed > 4.0f) {
            start_arc(a, style, m, 0.5f);
        }
        return;
    }

    a->upending = 0;

    if (s->on_ground) {
        if (landed) {
            const int heavy = m->land_strength >= RS_STRENGTH_FIRM;
            if (heavy && flat > 6.0f && (m->land_strength == RS_STRENGTH_HARD || (m->action != RS_ACTION_SLIDE && full))) {
                play(a, SP_LAND_ROLL, 0.05f, clampf(0.85f + flat * 0.015f, 0.95f, 1.35f), (int)roll(a, 2));
                enter(a, RA_LAND);
                return;
            }
            if (heavy && flat < 6.0f) {
                play(a, m->land_strength == RS_STRENGTH_HARD ? SP_LAND_KNEEL : SP_LAND_SOFT, 0.06f, 1.0f, (int)roll(a, 2));
                enter(a, RA_LAND);
                return;
            }
            if (m->action != RS_ACTION_SLIDE && flat < 1.5f) {
                play(a, SP_LAND_SOFT, 0.06f, 1.25f, (int)roll(a, 2));
                enter(a, RA_LAND);
                return;
            }
        }
        if (a->mode == RA_LAND) {
            const int rolling = a->clip == SP_LAND_ROLL;
            const int leave = rolling ? sp_track_done(&a->track, 0.14f) : sp_track_done(&a->track, 0.05f) || (flat > 1.6f && a->mode_time > 0.22f);
            if (!leave) return;
        }
        if (m->action == RS_ACTION_SLIDE && flat > 3.0f) {
            if (a->mode != RA_SLIDE) {
                play(a, SP_SLIDE_LOW, 0.16f, 1.0f, (int)roll(a, 2));
                enter(a, RA_SLIDE);
            }
            return;
        }
        if (a->mode != RA_FOOT) {
            play(a, -1, a->mode == RA_SLIDE ? 0.26f : 0.16f, 1.0f, 0);
            enter(a, RA_FOOT);
        }
        /* Stopping from a run */
        if (a->clip == -1 && a->mode_time > 0.3f && a->last_speed > 5.0f && flat < a->last_speed - 14.0f * dt && flat < 6.5f && flat > 2.0f) {
            play(a, SP_RUN_BRAKE, 0.09f, 1.0f, (int)roll(a, 2));
        } else if (a->clip == SP_RUN_BRAKE && (sp_track_done(&a->track, 0.15f) || flat > a->last_speed + 0.02f)) {
            play(a, -1, 0.15f, 1.0f, 0);
        }
        return;
    }

    /* In the air */
    if (jumped && m->last_jump == RS_JUMP_LINE) {
        if (full && start_flip(a, s, m, held)) return;
        play(a, SP_LINE_HAUL_UP, 0.06f, 1.1f, a->line_hand == 0);
        enter(a, RA_LEAP);
        return;
    }
    if (jumped && m->last_jump == RS_JUMP_WALL) {
        play(a, SP_WALL_KICK_OFF, 0.05f, 1.1f, (int)roll(a, 2));
        enter(a, RA_LEAP);
        a->soon = full;
        return;
    }
    if (jumped) {
        /* At speed two of three go over into a flip; standing or slow it stays a hop */
        static const int hop[] = { SP_LEAP_OFF_GROUND, SP_HOP_KNEE_UP };
        const int flips = full && flat > 6.0f && m->time_to_land > 0.75f && roll(a, 3);
        play(a, full && !flips ? pick(a, 1, hop, 2) : SP_LEAP_OFF_GROUND, 0.07f, 1.1f, (int)roll(a, 2));
        enter(a, RA_LEAP);
        a->soon = flips;
        return;
    }
    if (released) {
        const int own_will = m->release_reason == RS_RELEASE_BUTTON;
        if (own_will || m->release_reason == RS_RELEASE_OVER_TOP) start_release(a, style, s, m, own_will ? m->release_quality : 0.5f);
        else enter(a, RA_LEAP); /* Lost the line: straight on to the air poses */
        if (a->mode == RA_TRICK) return;
    }
    const int firm = hit && m->wall_strength >= RS_STRENGTH_FIRM && hit_ahead(a, m) && m->wall_speed > 0.7f * flat;
    const int taking = a->mode == RA_WALL_FRONT && ((a->clip == SP_WALL_SLAM && a->mode_time < 0.65f) || (a->clip == SP_WALL_BRACE && a->mode_time < 0.3f));
    if ((m->wall_touching || firm || taking) && m->since_jump > 0.25f) {
        const ra_mode_t w = firm || taking ? RA_WALL_FRONT : (ra_mode_t)wall_mode(m, a);
        const int left = m->wall_side == RS_WALL_LEFT;
        if (firm) {
            play(a, m->wall_strength == RS_STRENGTH_HARD ? SP_WALL_SLAM : SP_WALL_BRACE, 0.05f, 1.0f, (int)roll(a, 2));
            enter(a, w);
        } else if (a->mode != w) {
            const int clip = w == RA_WALL_SIDE ? SP_WALL_RUN_BESIDE : w == RA_WALL_BACK ? SP_WALL_BACK_CROUCH : s->vel[2] > 2.0f ? SP_WALL_CLIMB : SP_WALL_HOLD;
            play(a, clip, 0.14f, 1.0f, w == RA_WALL_SIDE && left);
            enter(a, w);
        } else if (w == RA_WALL_FRONT) {
            const int climb = s->vel[2] > (a->clip == SP_WALL_CLIMB ? 1.0f : 2.5f);
            const int busy = a->clip == SP_WALL_SLAM || a->clip == SP_WALL_BRACE;
            if (busy ? sp_track_done(&a->track, 0.15f) || (climb && a->mode_time > 0.25f && a->clip == SP_WALL_BRACE) : climb != (a->clip == SP_WALL_CLIMB)) {
                play(a, climb ? SP_WALL_CLIMB : SP_WALL_HOLD, 0.2f, 1.0f, 0);
            }
        }
        return;
    }
    if (a->mode == RA_LEAP && a->soon && a->mode_time > (a->clip == SP_WALL_KICK_OFF ? 0.16f : 0.13f)) {
        a->soon = 0;
        if (start_flip(a, s, m, 0)) return;
    }
    if (a->mode == RA_LEAP || a->mode == RA_TRICK) {
        const int once = a->clip >= 0 && !sp_track_done(&a->track, 0.2f);
        if (once && !(m->time_to_land < 0.35f && s->vel[2] < 0.0f)) return;
        if (once && finish_flip(a)) return;
    }
    choose_air(a, style, s, m);
}

/* ---- Hands and feet on a wall ---------------------------------------------------------------------- */

/* Takes steps: a limb stays on its spot while the body goes by, then swings on to the next one. */
static void step_limb(ra_step_limb_t* l, const float home[3], const float n[3], const float vel[3], float half, float lift, float shift, float pace, float want, float dt, sp_hold_t* out) {
    const float speed = len(vel);
    float along[3] = { 0.0f, 0.0f, 0.0f }, off[3];
    if (speed > 0.05f) add(along, along, vel, 1.0f / speed);
    l->weight += clampf(want - l->weight, -dt / 0.10f, dt / 0.08f);
    if (l->weight <= 0.0f) {
        l->down = 0;
        out->kind = SP_HOLD_NONE;
        return;
    }
    const float stand = clampf(2.0f * half / (1.35f + 0.17f * speed), 0.10f, 0.46f), ph = pace + shift - floorf(pace + shift);
    if (l->down == 0) { /* First touch: right here */
        copy(l->at, home);
        copy(l->from, home);
        l->down = 1;
        l->phase = ph;
    }
    if (speed < 0.8f) { /* Standing on the wall; a new spot when the old one gets too far */
        add(off, home, l->at, -1.0f);
        if (len(off) > half * 0.8f) toward(l->at, home, follow(14.0f, dt));
        copy(l->from, l->at);
    } else if (ph < stand) {
        if (l->down != 1 || ph < l->phase) {
            add(l->at, home, along, half * (1.0f - 2.0f * ph / stand));
            l->down = 1;
        }
        add(off, l->at, home, -1.0f);
        const float d = len(off);
        if (d > half * 1.6f) add(l->at, home, off, half * 1.6f / d); /* Out of reach: it drags */
        copy(l->from, l->at);
    } else {
        const float t = (ph - stand) / (1.0f - stand), e = t * t * (3.0f - 2.0f * t);
        float goal[3], at[3];
        l->down = 2;
        add(goal, home, along, half);
        /* `from` is left behind quickly: carry it in the body's frame */
        add(off, l->from, home, -1.0f);
        const float d = len(off);
        if (d > half * 1.6f) add(l->from, home, off, half * 1.6f / d);
        for (int i = 0; i < 3; i++) at[i] = l->from[i] + (goal[i] - l->from[i]) * e + n[i] * lift * sinf(PI * t);
        copy(l->at, at);
    }
    l->phase = ph;
    out->kind = SP_HOLD_FLAT;
    copy(out->pos, l->at);
    copy(out->dir, n);
    out->weight = l->weight * l->weight * (3.0f - 2.0f * l->weight);
}

static void wall_limbs(ra_state_t* a, const rs_state_t* s, const float hips[3], float dt, sp_input_t* in) {
    const int on = is_wall(a->mode), line = s->line.active;
    const int kicking = a->clip == SP_WALL_KICK_OFF && a->mode_time < 0.11f;
    const float *n = a->wall_n;
    float side[3] = { -n[1], n[0], 0.0f }, base[3], vel[3], home[3]; /* side: to the right when facing the wall */
    set(side, -n[1], n[0], 0.0f);
    if (on || kicking) a->flat_n = 1.0f;
    else a->flat_n = fmaxf(0.0f, a->flat_n - dt / 0.12f);
    if (a->flat_n <= 0.0f) {
        memset(a->limb, 0, sizeof a->limb);
        return;
    }
    add(base, hips, n, a->wall_d - dot(hips, n)); /* The hips on the wall */
    add(vel, s->vel, n, -dot(s->vel, n));
    const float speed = len(vel);
    const float gap = dot(hips, n) - a->wall_d;
    const int near_it = gap < 0.72f;
    /* Slipping down, or too fast to take steps: the soles brake */
    a->skid = (vel[2] < -1.5f && a->mode != RA_WALL_SIDE) || speed > (a->skid ? 10.0f : 12.0f);
    const int skid = a->skid;
    float ahead[3] = { 0.0f, 0.0f, 0.0f };
    if (skid && a->mode == RA_WALL_SIDE) add(ahead, ahead, vel, 1.0f / speed);
    if (skid) set(vel, 0.0f, 0.0f, 0.0f);
    a->pace = fmodf(a->pace + speed * dt / (1.35f + 0.17f * speed), 64.0f);
    for (int right = 0; right < 2; right++) {
        const float sx = right ? 1.0f : -1.0f;
        const float shift = right ? 0.5f : 0.0f;
        float drop, aside, half = 0.34f, want = near_it && (on || kicking) ? 1.0f : 0.0f;
        /* Feet. For a wall behind, right and left change over */
        if (a->mode == RA_WALL_SIDE) { drop = -0.60f; aside = 0.0f; }
        else if (a->mode == RA_WALL_FRONT) { drop = right ? -0.44f : -0.20f; aside = 0.13f * sx; }
        else { drop = right ? -0.42f : -0.30f; aside = -0.11f * sx; }
        if (a->clip == SP_WALL_SLAM && a->mode_time < 0.55f) drop -= 0.18f;
        add(home, base, side, aside);
        home[2] += drop;
        if (skid) { /* The soles chatter down it, faster and harder with the speed */
            const float much = ease(3.0f, 25.0f, speed), beat = sinf(a->clock * (17.0f + 4.0f * sx) + sx);
            add(home, home, ahead, 0.24f * sx);
            home[2] += (a->mode == RA_WALL_SIDE ? 0.04f : 0.10f) * much * beat;
            add(home, home, n, 0.05f * much * fmaxf(0.0f, cosf(a->clock * (17.0f + 4.0f * sx) + sx)));
            copy(a->limb[2 + right].at, home);
        }
        step_limb(&a->limb[2 + right], home, n, vel, half, 0.17f, shift, a->pace, want, dt, &in->foot[right]);
        /* Hands: both on one ahead, the near one on one beside, none behind */
        if (line && right == a->line_hand) { a->limb[right].weight = 0.0f; a->limb[right].down = 0; continue; }
        want = near_it && a->mode == RA_WALL_FRONT && on ? 1.0f : 0.0f;
        float up = right ? 0.72f : 0.80f;
        aside = 0.27f * sx;
        half = 0.20f;
        if (a->mode == RA_WALL_SIDE) {
            float f[3] = { -sinf(a->yaw), cosf(a->yaw), 0.0f };
            const int near_right = f[1] * n[0] - f[0] * n[1] < 0.0f; /* The wall is to the right when its normal points left */
            want = near_it && near_right == right ? 1.0f : 0.0f;
            aside = 0.30f * (dot(f, side) > 0.0f ? 1.0f : -1.0f);
            up = 0.52f;
            half = 0.22f;
        }
        if (a->clip == SP_WALL_SLAM && a->mode_time < 0.55f) { up -= right ? 0.30f : 0.0f; aside *= 1.5f; }
        add(home, base, side, aside);
        home[2] += up;
        if (skid) {
            home[2] += 0.05f * ease(3.0f, 25.0f, speed) * sinf(a->clock * (13.0f - 3.0f * sx) + 2.0f * sx);
            copy(a->limb[right].at, home);
        }
        step_limb(&a->limb[right], home, n, vel, half, 0.10f, shift + 0.5f, a->pace, want, dt, &in->hand[right]);
    }
}

/* A foot that stands stays on its spot, whatever the body above it does. */
static void stand_on(ra_state_t* a, const rs_state_t* s, const sp_skeleton_t* k, float dt, sp_input_t* in) {
    const float run = clampf((a->courier.speed - 1.5f) / 4.0f, 0.0f, 1.0f);
    const float stands = (0.62f + (0.28f - 0.62f) * run) * 0.70f; /* Until the heel is up; the walk is the courier's */
    for (int right = 0; right < 2; right++) {
        const float p = (float)a->courier.phase + (right ? 0.5f : 0.0f), part = p - floorf(p);
        const int alone = a->mode == RA_FOOT && a->clip == -1 && a->mode_time > 0.2f && s->on_ground && a->courier.speed > 0.4f;
        const float *q = a->body.world[SP_FOOT_L + right], *f = a->body.pos[SP_FOOT_L + right], z = -k->sole;
        float sole[3], off[3];
        set(sole, f[0] + 2.0f * (q[0] * q[2] + q[3] * q[1]) * z, f[1] + 2.0f * (q[1] * q[2] - q[3] * q[0]) * z, f[2] + (1.0f - 2.0f * (q[0] * q[0] + q[1] * q[1])) * z);
        const int now = alone && part < stands && fabsf(sole[2] - s->pos[2]) < 0.06f;
        if (now && !a->stood[right]) {
            copy(a->spot[right], sole);
            a->spot[right][2] = s->pos[2];
            a->stand[right] = 1.0f;
        }
        add(off, a->spot[right], a->body.pos[SP_HIPS], -1.0f);
        a->stood[right] = now && len(off) < 1.15f;
        if (!a->stood[right]) a->stand[right] = alone ? fmaxf(0.0f, a->stand[right] - dt / 0.08f) : 0.0f;
        if (a->stand[right] <= 0.0f) continue;
        in->foot[right].kind = SP_HOLD_FLAT;
        copy(in->foot[right].pos, a->spot[right]);
        set(in->foot[right].dir, 0.0f, 0.0f, 1.0f);
        in->foot[right].weight = a->stand[right];
    }
}

/* Heads, knees and elbows have no hold to keep them out of a wall: the whole body gives way instead. */
static void make_room(const ra_state_t* a, const rs_state_t* s, const ra_near_t* around, const float hips[3], float room[3], int* crowded) {
    static const struct { int joint; float r; } PART[] = { { SP_HEAD, 0.17f }, { SP_CHEST, 0.16f }, { SP_SHIN_L, 0.09f }, { SP_SHIN_R, 0.09f }, { SP_FOREARM_L, 0.08f }, { SP_FOREARM_R, 0.08f } };
    for (int i = 0; around && i < around->planes && i < RA_PLANES; i++) {
        const sp_plane_t* w = &around->plane[i];
        if (w->normal[2] > 0.5f) continue;
        float need = 0.0f, at[3];
        add(at, hips, w->pos, -1.0f);
        const float have = dot(at, w->normal), closing = fmaxf(0.0f, -dot(s->vel, w->normal)) * 0.04f;
        for (int k = 0; k < (int)(sizeof PART / sizeof *PART); k++) {
            float arm[3];
            add(arm, a->body.pos[PART[k].joint], a->body.pos[SP_HIPS], -1.0f);
            need = fmaxf(need, PART[k].r - (have + dot(arm, w->normal)));
        }
        if (need > 0.0f) need += fminf(closing, 0.15f);
        const float already = dot(room, w->normal);
        if (need > already) {
            add(room, room, w->normal, fminf(need, 0.6f) - already);
            *crowded = 1;
        }
    }
}

/* ---- One frame --------------------------------------------------------------------------------------- */

static void turn_body(ra_state_t* a, ra_style_t style, const rs_params_t* p, const rs_state_t* s, const rs_motion_t* m, float dt, float forward[3]) {
    const float g = fmaxf(p->gravity, 1.0f), flat = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1]);
    float yaw = m->facing_yaw_rad, rate = 14.0f, most = 16.0f, up[3] = { 0.0f, 0.0f, 1.0f };
    if (a->mode == RA_WALL_FRONT) yaw = atan2f(a->wall_n[0], -a->wall_n[1]);
    else if (a->mode == RA_WALL_BACK || a->clip == SP_WALL_KICK_OFF) { yaw = atan2f(-a->wall_n[0], a->wall_n[1]); rate = 22.0f; }
    else if (a->mode == RA_DANGLE) rate = 4.0f;
    if (a->clip == SP_WALL_KICK_OFF && a->mode_time > 0.3f) yaw = m->facing_yaw_rad;
    if (s->on_ground && flat > 1.0f) { /* Feet that step along the way it goes do not slip sideways */
        yaw = atan2f(-s->vel[0], s->vel[1]);
        rate = 24.0f;
        most = 14.0f;
    }
    const float turn = clampf(wrap(yaw - a->yaw) * follow(rate, dt), -most * dt, most * dt);
    a->yaw = wrap(a->yaw + turn);
    set(forward, -sinf(a->yaw), cosf(a->yaw), 0.0f);

    /* Leaning into turns; on the line the line itself says it */
    float lean = clampf(m->turn_rate * flat / g, -1.4f, 1.4f) * (style == RA_STYLE_FULL ? 0.42f : 0.25f);
    if (s->on_ground) lean = clampf(lean, -0.30f, 0.30f) * ease(1.5f, 5.0f, flat);
    if (is_wall(a->mode) || a->mode == RA_LAND) lean = 0.0f;
    a->lean += (lean - a->lean) * follow(8.0f, dt);

    if (s->line.active) {
        /* Hanging: along the line, less so when it is loose or nearly level */
        const float taut = 0.35f + 0.65f * ease(0.15f, 0.9f, m->line_load);
        const float level = acosf(clampf(m->line_dir[2], -1.0f, 1.0f)), most = style == RA_STYLE_FULL ? 1.15f : 0.95f;
        const float tilt = most * tanhf(level * taut / most);
        float h[3] = { m->line_dir[0], m->line_dir[1], 0.0f };
        unit(h, 0.0f, 1.0f, 0.0f);
        const float share = is_wall(a->mode) ? 0.35f : 1.0f;
        set(up, h[0] * sinf(tilt * share), h[1] * sinf(tilt * share), cosf(tilt * share));
    } else {
        /* Diving and long leaps point along the flight */
        if (a->mode == RA_DIVE) {
            const float more = clampf(-m->climb_rad - 0.60f, -0.25f, 0.75f);
            set(up, forward[0] * sinf(more), forward[1] * sinf(more), cosf(more));
        }
        const float right[3] = { cosf(a->yaw), sinf(a->yaw), 0.0f };
        add(up, up, right, -sinf(a->lean));
    }
    if (a->mode == RA_WALL_SIDE) add(up, up, a->wall_n, 0.36f);
    if (a->mode == RA_WALL_FRONT) add(up, up, a->wall_n, s->vel[2] > 2.0f ? 0.16f : 0.05f);
    unit(up, 0.0f, 0.0f, 1.0f);
    toward(a->up, up, follow(s->line.active ? 13.0f : is_wall(a->mode) ? 16.0f : 9.0f, dt));
    unit(a->up, 0.0f, 0.0f, 1.0f);
}

static int bad(const rs_state_t* s, float dt) {
    return !isfinite(dt) || dt <= 0.0f || !isfinite(len(s->pos)) || !isfinite(len(s->vel));
}

void ra_step(ra_style_t style, const rs_params_t* p, const rs_state_t* s, const rs_motion_t* m, const ra_near_t* around, float dt, ra_state_t* a) {
    sp_input_t in;
    sp_params_t feel;
    sp_skeleton_t k;
    sp_pose_t foot;
    float hips[3], forward[3], moved[3];
    if (!p || !s || !m || !a || bad(s, dt)) return;
    dt = fminf(dt, 0.1f);

    add(moved, s->pos, a->pos, -1.0f);
    if (a->ready && len(moved) > 2.0f + 2.0f * len(s->vel) * dt) ra_cut(a); /* A teleport */
    copy(a->pos, s->pos);
    if (!a->ready) {
        a->yaw = m->facing_yaw_rad;
        a->seen_catch = m->since_catch;
        a->seen_release = m->since_release;
        a->seen_jump = m->since_jump;
        a->seen_land = m->since_land;
        a->seen_wall = m->since_wall_hit;
    }
    a->mode_time += dt;
    a->clock = fmodf(a->clock + dt, 600.0f);

    /* The wall in question, and how far away it is */
    if (m->wall_touching || m->since_wall_hit < 0.12f) {
        copy(a->wall_n, m->wall_normal);
        a->wall_n[2] = 0.0f;
        unit(a->wall_n, 0.0f, -1.0f, 0.0f);
        a->wall_d = dot(s->pos, a->wall_n) - RS_BODY_RADIUS;
        for (int i = around ? around->ground : 0; around && i < around->planes; i++) {
            if (dot(around->plane[i].normal, a->wall_n) > 0.97f) a->wall_d = dot(around->plane[i].pos, a->wall_n);
        }
    }
    choose(a, style, s, m, dt);
    turn_body(a, style, p, s, m, dt, forward);

    /* Sweeps follow the arc; a new one when it swings back */
    if (s->line.active && a->mode == RA_ARC) {
        const float place = clampf(0.5f + 0.5f * m->swing_angle_rad / 1.1f, 0.0f, 1.0f);
        a->far_end |= place > 0.62f;
        if (a->far_end && place < 0.46f) {
            start_arc(a, style, m, 0.45f);
            a->place = place;
        }
        a->place += clampf((place - a->place) * follow(16.0f, dt), -2.6f * dt, 2.6f * dt);
        sp_track_place(&a->track, a->place);
    } else if (s->line.active) {
        a->place = clampf(0.5f + 0.5f * m->swing_angle_rad / 1.1f, 0.0f, 1.0f);
    }
    if (a->clip == SP_WALL_CLIMB || a->clip == SP_WALL_RUN_BESIDE) { /* In step with the feet */
        const float speed = m->speed;
        a->track.rate[0] = clampf(0.62f * speed / (1.35f + 0.17f * speed), 0.3f, 3.0f);
    }
    sp_track_step(&a->track, dt);

    sp_skeleton_default(&k, 1.8f);
    memset(&in, 0, sizeof in);
    in.layer = a->track.layer;
    in.layers = a->track.count;
    const float ground = s->on_ground ? 0.0f : fmaxf(s->height_above_ground, 0.0f);
    float walk[3] = { s->vel[0], s->vel[1], s->vel[2] };
    if (a->mode == RA_SLIDE || a->mode == RA_LAND) walk[0] = walk[1] = 0.0f;
    courier_pose(&a->courier, &k, walk, s->on_ground, ground, dt, &foot);
    in.base = &foot;
    copy(in.forward, forward);
    copy(in.up, a->up);
    copy(in.velocity, s->vel);

    /* Room for the knees between the body and a wall */
    float room[3] = { 0.0f, 0.0f, 0.0f };
    copy(hips, s->pos);
    hips[2] += HIPS;
    if (is_wall(a->mode)) {
        const float keep = a->mode == RA_WALL_SIDE ? 0.46f : a->clip == SP_WALL_SLAM && a->mode_time < 0.5f ? 0.36f : a->mode == RA_WALL_BACK ? 0.42f : 0.56f;
        add(room, room, a->wall_n, clampf(keep - (dot(hips, a->wall_n) - a->wall_d), 0.0f, 0.4f));
    }
    int crowded = 0;
    if (a->ready) make_room(a, s, around, hips, room, &crowded);
    toward(a->offset, room, follow(crowded ? 26.0f : is_wall(a->mode) ? 16.0f : 6.0f, dt));
    add(hips, hips, a->offset, 1.0f);
    copy(in.hips, hips);

    /* The line: through a hand's place above the shoulders, straight to the anchor */
    for (int h = 0; h < 2; h++) {
        const int main = h == a->line_hand, both = a->mode == RA_DANGLE && a->spare_hand;
        const int on = s->line.active && (main || both) && !a->upending;
        a->hold[h] += clampf((on ? 1.0f : 0.0f) - a->hold[h], -dt / 0.09f, dt / (main ? 0.13f : 0.25f));
        if (!s->line.active && !(a->hold[h] > 0.0f)) continue;
        if (a->hold[h] <= 0.0f) continue;
        if (s->line.active) {
            float chest[3], dir[3], right[3] = { cosf(a->yaw), sinf(a->yaw), 0.0f };
            add(chest, hips, a->up, 0.48f);
            add(chest, chest, right, a->line_hand ? 0.07f : -0.07f);
            add(dir, s->anchor.point, chest, -1.0f);
            unit(dir, 0.0f, 0.0f, 1.0f);
            /* Light on the line the elbow bends; heavy it is stretched */
            const float stretch = ARM - 0.10f * (1.0f - ease(0.2f, 1.4f, m->line_load)) - (main ? 0.0f : 0.13f);
            in.hand[h].kind = SP_HOLD_LINE;
            add(in.hand[h].pos, chest, dir, stretch);
            copy(in.hand[h].dir, dir);
            in.hand[h].weight = a->hold[h] * a->hold[h] * (3.0f - 2.0f * a->hold[h]);
        } else if (a->ready) { /* Just let go: the hand leaves where it is */
            in.hand[h].kind = SP_HOLD_LINE;
            add(in.hand[h].pos, a->body.palm[h], moved, 1.0f);
            set(in.hand[h].dir, m->line_dir[0], m->line_dir[1], m->line_dir[2]);
            in.hand[h].weight = 0.6f * a->hold[h] * a->hold[h];
        }
    }
    wall_limbs(a, s, hips, dt, &in);
    if (a->ready && !is_wall(a->mode)) stand_on(a, s, &k, dt, &in);

    if (around) {
        in.solids = around->planes < SP_PLANES ? around->planes : SP_PLANES;
        memcpy(in.solid, around->plane, sizeof(sp_plane_t) * (size_t)in.solids);
    }
    /* The eyes go ahead of the movement, and to the ground before it comes */
    if (!s->on_ground && a->mode != RA_TRICK && !is_wall(a->mode)) {
        const float ahead = clampf(m->time_to_land < 1.2f && !s->line.active ? m->time_to_land : 0.7f, 0.1f, 1.0f);
        add(in.look, s->pos, s->vel, ahead);
        in.look[2] += s->line.active ? 2.0f : 0.0f;
        in.look_weight = m->speed > 4.0f ? 0.55f : 0.0f;
    } else if (s->on_ground && fabsf(m->turn_rate) > 0.6f && m->speed > 1.0f) {
        set(in.look, s->pos[0] - 6.0f * sinf(a->yaw + m->turn_rate * 0.25f), s->pos[1] + 6.0f * cosf(a->yaw + m->turn_rate * 0.25f), s->pos[2] + 1.6f);
        in.look_weight = 0.5f;
    }

    sp_params_default(&feel);
    feel.gravity = fmaxf(p->gravity, 1.0f);
    feel.pull = 0.12f;
    feel.turn_rate = a->mode == RA_TRICK ? SPIN_LIMIT : 14.0f;
    feel.joint_rate = 17.0f;
    if (style != RA_STYLE_FULL) {
        feel.looseness = 0.6f;
        feel.life = 0.6f;
    }
    /* Quick steps leave the joints no time to lag */
    const float loose = a->mode == RA_FOOT && a->clip == -1 ? 1.0f - 0.95f * ease(1.0f, 6.0f, m->speed) : 1.0f;
    a->loose += (loose - a->loose) * (a->ready ? follow(9.0f, dt) : 1.0f);
    feel.looseness *= a->loose;
    feel.joint_rate += 23.0f * (1.0f - a->loose);
    sp_step(&feel, &k, &in, dt, &a->pose, &a->body);
    courier_scarf(&a->courier, &a->body, s->vel, dt);
    copy(a->grip, a->body.palm[a->line_hand]);
    a->last_speed = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1]);
    a->ready = 1;
}
