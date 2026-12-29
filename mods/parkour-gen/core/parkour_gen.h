/*
 * parkour_gen.h - Endless or fixed-length parkour courses for Titanfall 2 movement. Pure C11.
 *
 * Coordinate frame: the sandbox / qm_physics world, right-handed Z-up in metres.
 *   yaw = 0 faces +Y, positive turns counter-clockwise: forward = (-sin(yaw), cos(yaw), 0).
 *   "Height" is Z everywhere, including void_y (the name says y, the value is a Z height).
 *
 * The same seed, difficulty, length and limits give the same course on every platform, however pkg_advance is
 * called. Fixed memory: no allocation, no globals. A PkgCourse may be copied with memcpy.
 *
 *   PkgConfig cfg = { .seed = 7, .difficulty = PKG_EASY, .length = 0, .limits = pkg_titanfall2_limits() };
 *   pkg_init(&course, &cfg);
 *   every tick:  best = max(best, pkg_progress(&course, feet));
 *                if (pkg_advance(&course, best)) sync_boxes_by_id();
 *                if (feet[2] < pkg_void_y(&course, feet)) lose();
 */
#ifndef PARKOUR_GEN_H
#define PARKOUR_GEN_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PKG_MAX_PIECES   128  /* most pieces alive at once */
#define PKG_AHEAD_M      150.0f /* the course always exists this far past the player */
#define PKG_BEHIND_M     45.0f  /* pieces further behind than this are retired */
#define PKG_REBASE_M     4000.0f /* call pkg_rebase when the player is further than this from the origin */

typedef enum PkgDifficulty {
    PKG_VERY_EASY = 0,
    PKG_EASY,
    PKG_MEDIUM,
    PKG_HARD,
    PKG_DIFFICULTY_COUNT
} PkgDifficulty;

/* Same seed, other type: another course. Courses are unique by seed, difficulty, length, type, style and, for the
 * grapple type, pkg_layout_recharge(). */
typedef enum PkgCourseType {
    PKG_COURSE_GRAPPLE_FREE = 0, /* pure movement, nothing to hook */
    PKG_COURSE_GRAPPLE,          /* some gaps need the grapple; a charge is always ready for them */
    PKG_COURSE_TYPE_COUNT
} PkgCourseType;

/* What the course is mostly made of. Part of what makes a course unique, like the type. */
typedef enum PkgCourseStyle {
    PKG_STYLE_MIXED = 0, /* a bit of everything */
    PKG_STYLE_WALLS,     /* wall runs linked to wall runs, floors are the exception */
    PKG_STYLE_CLIMB,     /* up and around a tower; score and length are height */
    PKG_STYLE_COUNT
} PkgCourseStyle;

typedef enum PkgPieceKind {
    PKG_START = 0,
    PKG_PLATFORM,
    PKG_SLIDE_RAMP, /* downhill, pitch < 0 */
    PKG_WALL,       /* run along it; its long side faces the route */
    PKG_LEDGE,      /* top is out of jump reach: jump at its front and mantle */
    PKG_FINISH,     /* landing on it ends a fixed-length course; put the gate here */
    PKG_ANCHOR      /* grapple target above or beside a gap; never stood on. Colour it and show it early */
} PkgPieceKind;

/* How the route reaches a piece. For hints and guide lines; ignoring it is fine. */
typedef enum PkgMove {
    PKG_MOVE_NONE = 0,    /* start, optional extras */
    PKG_MOVE_JUMP,
    PKG_MOVE_DOUBLE_JUMP,
    PKG_MOVE_SLIDE_JUMP,  /* slide on the piece before, then jump (and double jump when double_jump is set) */
    PKG_MOVE_WALL_RUN,    /* jump onto this wall */
    PKG_MOVE_WALL_KICK,   /* jump off the wall before */
    PKG_MOVE_MANTLE,
    PKG_MOVE_GRAPPLE,     /* over a gap that needs the grapple; the target is the piece with id `anchor_id` */
    PKG_MOVE_WALL_ON      /* keep running without a jump: the wall bends, or ends and the next one starts lower down */
} PkgMove;

/* The movement the course is planned for. All positive, m, s, m/s, m/s^2. */
typedef struct PkgMoveLimits {
    float gravity;
    float jump_speed;        /* vertical launch */
    float air_jump_speed;    /* vertical launch of the double jump */
    float slide_jump_speed;  /* vertical launch out of a slide */
    float run_speed;         /* sprint */
    float slide_speed;       /* speed kept by a slide jump */
    float wall_run_speed;    /* speed a long wall run settles at */
    float wall_run_time;     /* grip time */
    float wall_lift;         /* upward speed on wall contact */
    float wall_climb_accel;  /* upward push while running forward along a wall */
    float wall_friction;     /* 1/s */
    float wall_gravity_ramp; /* s for gravity to fade in on a wall */
    float wall_jump_out;
    float wall_jump_up;
    float wall_jump_forward;
    float wall_reach;        /* from the hull's side to the wall */
    float mantle_height;     /* highest lip above the feet */
    float hull_radius;
    float hull_height;
} PkgMoveLimits;

/* The grapple the course is planned for; only read for PKG_COURSE_GRAPPLE. */
typedef struct PkgGrappleLimits {
    float range;             /* longest hook distance from the eye */
    float hook_speed;        /* flight of the hook */
    float pull_delay;        /* s between the hit and the pull */
    float pull_speed_min;    /* pull speed when it starts... */
    float pull_speed_max;    /* ...and after pull_ramp_sec */
    float pull_ramp_sec;
    float pull_gravity;      /* share of gravity left while pulled */
    float arrive_boost;      /* upward speed given on reaching the hook */
    int   uses;              /* uses when full */
    float recharge_sec;      /* refill time of one use (gr_params: power_cost / power_regen * cooldown_scale); 0 = unlimited */
    float recharge_delay;    /* refilling pauses this long after each use (gr_params: power_regen_delay_sec) */
} PkgGrappleLimits;

typedef struct PkgConfig {
    uint64_t         seed;
    PkgDifficulty    difficulty;
    float            length;      /* metres to the finish, metres up for PKG_STYLE_CLIMB; 0 = endless */
    PkgMoveLimits    limits;
    PkgCourseType    course_type;
    PkgGrappleLimits grapple;
    PkgCourseStyle   style;
} PkgConfig;

typedef struct PkgPiece {
    uint32_t     id;         /* 0, 1, 2, ... along the course, never reused */
    PkgPieceKind kind;
    float        center[3];
    float        half[3];    /* along the box's own right, forward and up axes; see pkg_piece_axes */
    float        yaw;
    float        pitch;      /* radians, > 0 lifts the forward end */
    float        distance;   /* along the course, where the route reaches this piece */
    uint32_t     section;    /* phrase number; pieces of one phrase belong together (colour, music, checkpoints) */
    float        void_y;     /* Z height: a player near this piece and below it has lost */

    PkgMove      move;
    int          double_jump; /* 1 = the way here is planned with a double jump */
    int          optional;    /* 1 = an extra beside the route, never needed */
    uint32_t     anchor_id;   /* for PKG_MOVE_GRAPPLE: the PKG_ANCHOR to hook, always generated before this piece */
    int          breather;    /* 1 = part of a rest phrase */
    float        entry[3];    /* planned feet position on arrival; joining entry and exit draws the route */
    float        exit[3];     /* planned feet position on leaving */
    float        speed;       /* planned horizontal speed on arrival */
    float        climbed;     /* highest the route has been above the start, up to this piece */
} PkgPiece;

typedef struct PkgVec3d { double x, y, z; } PkgVec3d;

/* Everything below the config is private. */
typedef struct PkgCourse {
    PkgConfig config;

    PkgPiece  pieces[PKG_MAX_PIECES]; /* ring; x, y, z relative to origin */
    PkgVec3d  centers[PKG_MAX_PIECES];
    PkgVec3d  entries[PKG_MAX_PIECES];
    PkgVec3d  exits[PKG_MAX_PIECES];
    double    voids[PKG_MAX_PIECES];
    int       count;         /* live pieces; the newest is next_id - 1, a piece sits in slot id % PKG_MAX_PIECES */
    PkgVec3d  origin;

    /* Generator: where the route has got to, always independent of the player */
    PkgVec3d  pos;
    double    heading;
    double    speed;
    double    distance;
    uint32_t  next_id;
    uint32_t  section;
    int       recent[3];
    int       tension;       /* hard phrases since the last breather */
    double    slide_clock;   /* planned seconds since the last slide boost */
    double    charge;        /* grapple uses a fast player has left here */
    double    refill_wait;
    double    since_grapple;
    uint32_t  fallbacks;     /* phrases replaced by a plain hop because nothing else fitted; stays near 0 */
    int       done;
    double    spin;          /* PKG_STYLE_CLIMB: +1 = the tower turns left, -1 = right */
    double    top;           /* highest the route has been */
    float     reached;       /* the largest distance passed to pkg_advance */
} PkgCourse;

/* Titanfall 2 preset numbers, with the sandbox's player size. */
PkgMoveLimits pkg_titanfall2_limits(void);
PkgGrappleLimits pkg_titanfall2_grapple(void); /* two uses at half the game's cooldown: 8.3 s each after a 3 s pause */
/* The recharge time the layout is planned for. Anything faster than the default, unlimited included, gives the default
 * spacing. Use this value, not the raw setting, to tell grapple courses (and their best times) apart. */
float         pkg_layout_recharge(const PkgConfig* config);
const char*   pkg_difficulty_name(PkgDifficulty difficulty);
const char*   pkg_course_type_name(PkgCourseType type);
const char*   pkg_style_name(PkgCourseStyle style);

/* Builds the start and the first PKG_AHEAD_M metres. Returns 0 and leaves an empty course on unusable input. */
int  pkg_init(PkgCourse* course, const PkgConfig* config);

/* Generates ahead of, and retires behind, this distance along the course. Returns 1 when pieces changed.
 * Going backwards is harmless: retired pieces do not come back. */
int  pkg_advance(PkgCourse* course, float player_distance);

int             pkg_piece_count(const PkgCourse* course);
const PkgPiece* pkg_piece_at(const PkgCourse* course, int index); /* 0 = oldest; NULL outside the window */

void  pkg_spawn(const PkgCourse* course, float out_feet[3], float* out_yaw);
float pkg_progress(const PkgCourse* course, const float feet[3]); /* metres along the course; can go down */
/* Z height below which the run is lost. PKG_STYLE_CLIMB: it follows the largest distance given to pkg_advance, not the feet, so
 * falling to an old part of the tower is a loss; one piece down is still safe. */
float pkg_void_y(const PkgCourse* course, const float feet[3]);
/* What a run that got this far along the course is worth: metres along it, or metres up for PKG_STYLE_CLIMB. Never goes down. */
float pkg_score(const PkgCourse* course, float distance);
int   pkg_finished(const PkgCourse* course, const float feet[3]); /* always 0 when endless */
int   pkg_finish_distance(const PkgCourse* course, float* out);   /* 1 once the finish has been generated */

/* Unit axes of the box in world space. */
void  pkg_piece_axes(const PkgPiece* piece, float right[3], float forward[3], float up[3]);

/* Long endless runs: moves the world so that `feet` lands near zero. Every live piece shifts, ids and distances stay.
 * Subtract out_shift from the player and everything else in the scene in the same tick. The spawn is not kept. */
void  pkg_rebase(PkgCourse* course, const float feet[3], float out_shift[3]);

#ifdef __cplusplus
}
#endif

#endif /* PARKOUR_GEN_H */
