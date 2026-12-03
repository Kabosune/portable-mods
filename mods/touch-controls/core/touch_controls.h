/*
 * touch_controls.h - Engine-agnostic pure-C11 multi-touch virtual controls core.
 *
 * Zero OS, SDL, Android, or graphics dependencies. Compiles cleanly under C11 with strict
 * warnings and from C++ callers.
 *
 * Coordinate / sign conventions:
 *   Touch input:   normalized screen coordinates in [0, 1] (+x right, +y DOWN), matching
 *                  SDL3 SDL_TouchFingerEvent and Android MotionEvent / view size.
 *   Short-side (ss) units: lengths measured as a fraction of the SHORTER screen side.
 *                  All radii / sizes in this API use ss units so circles stay round on any
 *                  aspect ratio (a 0.1 ss radius is 108 px on a 2400x1080 landscape phone,
 *                  both horizontally and vertically).
 *   Stick output:  [-1, +1] per axis (+x right, +y UP).
 *   Look output:   per-frame delta = finger travel (ss units) * sensitivity
 *                  (+dx = look right, +dy = look up). With the default sensitivity the
 *                  values are intended as radians.
 */

#ifndef TOUCH_CONTROLS_H
#define TOUCH_CONTROLS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TC_MAX_POINTERS   16 /* Simultaneous tracked fingers */
#define TC_MAX_STICKS     2  /* Index 0 = move / throttle stick, 1 = right / pitch-roll stick */
#define TC_MAX_BUTTONS    16
#define TC_LABEL_LEN      16
#define TC_MAX_DRAW_ITEMS (TC_MAX_STICKS * 4 + TC_MAX_BUTTONS + 2)

typedef enum tc_preset {
    TC_PRESET_FPS_TWO_THUMB = 0, /* Floating move stick, look pad, drag-to-aim Fire, Jump, Crouch */
    TC_PRESET_FPS_CLAW      = 1, /* 3/4-finger: upper-left Fire, upper-right Jump/Crouch */
    TC_PRESET_FPV_MODE_2    = 2, /* Dual radio sticks: left throttle/yaw, right pitch/roll */
    TC_PRESET_CUSTOM        = 3, /* Empty layout for host-defined controls */
    TC_PRESET_COUNT         = 4
} tc_preset_t;

typedef enum tc_action {
    TC_ACTION_NONE        = 0,
    TC_ACTION_JUMP        = 1,  /* Hold-friendly (Quake auto-bhop while held) */
    TC_ACTION_FIRE        = 2,  /* Usually drag-to-aim capable */
    TC_ACTION_CROUCH      = 3,  /* Crouch / slide */
    TC_ACTION_ALT_FIRE    = 4,  /* Alt-fire / ADS */
    TC_ACTION_AIM_TOGGLE  = 5,  /* Free-aim on/off toggle */
    TC_ACTION_MODE_SWITCH = 6,  /* FPS <-> FPV */
    TC_ACTION_ARM         = 7,  /* FPV arm / disarm (edge-triggered by host) */
    TC_ACTION_FLIGHT_MODE = 8,  /* FPV flight mode cycle (Angle / Horizon / Acro) */
    TC_ACTION_RESET       = 9,  /* Reset / respawn */
    TC_ACTION_MENU        = 10, /* Menu / settings toggle */
    TC_ACTION_SPRINT      = 11, /* Typically driven by a stick outer ring */
    TC_ACTION_RELOAD      = 12,
    TC_ACTION_USE         = 13,
    TC_ACTION_CUSTOM1     = 14,
    TC_ACTION_CUSTOM2     = 15,
    TC_ACTION_WEAPON_NEXT = 16, /* Cycle / next weapon */
    TC_ACTION_WEAPON_PREV = 17, /* Previous weapon */
    TC_ACTION_HUD_TOGGLE  = 18, /* Toggle / expand HUD overlays */
    TC_ACTION_GYRO_TOGGLE = 19, /* Gyro button / toggle pill */
    TC_ACTION_COUNT       = 20
} tc_action_t;

typedef enum tc_touch_phase {
    TC_TOUCH_DOWN   = 0,
    TC_TOUCH_MOVE   = 1,
    TC_TOUCH_UP     = 2,
    TC_TOUCH_CANCEL = 3 /* Gesture aborted by the OS: released without applying the final position */
} tc_touch_phase_t;

typedef enum tc_claim {
    TC_CLAIM_NONE   = 0, /* Touch not consumed and not tracked (host UI may use it) */
    TC_CLAIM_STICK  = 1,
    TC_CLAIM_BUTTON = 2,
    TC_CLAIM_LOOK   = 3
} tc_claim_t;

typedef enum tc_stick_mode {
    TC_STICK_FIXED    = 0, /* Base stays at `center`; touches anywhere in `region` deflect from it */
    TC_STICK_FLOATING = 1  /* Base spawns under the finger anywhere inside `region` */
} tc_stick_mode_t;

typedef enum tc_shape {
    TC_SHAPE_CIRCLE = 0,
    TC_SHAPE_RRECT  = 1 /* Rounded rectangle */
} tc_shape_t;

typedef enum tc_behavior {
    TC_BEHAVIOR_MOMENTARY = 0, /* Held while touched */
    TC_BEHAVIOR_TOGGLE    = 1, /* Each new press flips a latched held state */
    TC_BEHAVIOR_RELEASE   = 2  /* Arms on press (allows drag-to-aim); emits 1-frame press on clean UP */
} tc_behavior_t;

/* Per-control layout override limits */
#define TC_OVERRIDE_SCALE_MIN   0.50f
#define TC_OVERRIDE_SCALE_MAX   1.80f
#define TC_OVERRIDE_OPACITY_MIN 0.25f
#define TC_OVERRIDE_OPACITY_MAX 1.00f

/* Exit hysteresis for stick outer rings */
#define TC_RING_EXIT_FRAC 0.92f /* Leave the ring below ring_threshold * this */
#define TC_RING_DIR_HYST  0.15f /* Leave the ring below ring_min_y - this */

/* Normalized rectangle (x0, y0) top-left .. (x1, y1) bottom-right */
typedef struct tc_rect {
    float x0, y0, x1, y1;
} tc_rect_t;

typedef struct tc_stick_cfg {
    int             enabled;
    tc_stick_mode_t mode;
    tc_rect_t       region;          /* Touch-down activation region (normalized) */
    float           center[2];       /* Fixed base / floating idle position (normalized) */
    float           radius;          /* Base radius (ss units, 0.03..0.5) */
    float           deadzone;        /* Inner radial deadzone fraction (0..0.9) */
    float           outer;           /* Fraction of radius giving full output (0.1..1) */
    float           curve;           /* Response exponent on post-deadzone magnitude (0.2..5, 1 = linear) */
    int             y_non_centering; /* 1 = Y holds its value on release (FPV Mode-2 throttle) */
    float           y_rest;          /* Initial / reset value of a non-centering Y axis (-1..1) */
    float           ring_threshold;        /* Raw distance / radius that enters the outer ring (0 = off) */
    tc_action_t     ring_action;           /* Action held while in the outer ring (e.g. Sprint) */
    float           ring_min_y;            /* Ring entry needs direction y (unit vector, +up) >= this
                                              (-1 = any direction, 0.25 = forward-ish for Sprint) */
} tc_stick_cfg_t;

/* Recommended look-acceleration curve (tc_look_cfg_defaults fills every field except `accel`,
 * which stays 0 = off so the library is linear unless a host opts in). Finger speed is in ss
 * units per second (screen-heights/s in landscape), so it is resolution and DPI independent.
 * At the default 2.5 rad / ss sensitivity class (140 deg / ss), drags slower than ~1.5 ss/s
 * (210 deg/s of camera) are untouched; a ~0.15-0.2 s flick across a third of a 20:9 screen
 * (0.74 ss, 104 deg linear) turns ~165-200 deg. */
#define TC_LOOK_ACCEL_RECOMMENDED  0.12f /* Gain per (ss/s above threshold)^exponent */
#define TC_LOOK_ACCEL_THRESHOLD    1.5f  /* ss/s: gain is exactly 1 at or below this speed */
#define TC_LOOK_ACCEL_EXPONENT     1.5f  /* > 1 = smooth knee (zero slope at the threshold) */
#define TC_LOOK_ACCEL_MAX          2.5f  /* Multiplier cap */
#define TC_LOOK_ACCEL_Y_SCALE      0.5f  /* Vertical gets this fraction of the extra gain */
#define TC_LOOK_ACCEL_SPEED_TAU    0.04f /* Finger-speed low-pass (s): steady gain, no jitter */
#define TC_LOOK_EDGE_WIDTH         0.08f /* Edge-turn zone width (ss units) */
#define TC_LOOK_EDGE_RATE          3.0f  /* Edge-turn rate at the very edge (output units / s) */

typedef struct tc_look_cfg {
    int       enabled;
    tc_rect_t region;     /* Relative-drag look region (normalized) */
    float     sens_x;     /* Output per ss unit of horizontal travel (0..50) */
    float     sens_y;     /* Output per ss unit of vertical travel (0..50) */
    int       invert_y;   /* 1 = dragging up looks down */
    /* Velocity-based acceleration (applies to look-pad and drag-to-aim travel):
     *   v    = finger speed (ss/s), low-passed with time constant accel_speed_tau
     *   gain = min(1 + accel * max(0, v - accel_threshold)^accel_exponent, accel_max)
     *   x travel *= gain,  y travel *= 1 + (gain - 1) * accel_y_scale */
    float     accel;           /* Curve amount (0 = off, 0..10) */
    float     accel_max;       /* Cap on the acceleration multiplier (1..10) */
    float     smoothing;       /* Output low-pass time constant in seconds (0 = off, 0..0.25) */
    float     accel_threshold; /* Speed (ss/s) at or below which gain is exactly 1 (0..20) */
    float     accel_exponent;  /* Exponent on speed above threshold (0.25..4, 1 = linear) */
    float     accel_y_scale;   /* Fraction of the extra gain applied vertically (0..1) */
    float     accel_speed_tau; /* Finger-speed low-pass time constant, s (0 = raw per frame, 0..0.2) */
    /* Edge-turn assist: while the look-pad finger sits within edge_width of the look region's
     * left / right edge (or past it), keep turning that way at up to edge_rate per second
     * (ramping in over the zone). Arms only once the finger has been outside the zone, so a
     * touch that lands near the edge does not start turning by itself. Look-pad finger only. */
    int       edge_turn;       /* 1 = enabled (default 0) */
    float     edge_width;      /* Zone width in ss units (0.01..0.3) */
    float     edge_rate;       /* Output units per second at full depth (0..20; not scaled by sens) */
} tc_look_cfg_t;

typedef struct tc_button_cfg {
    int           enabled;
    tc_action_t   action;
    tc_shape_t    shape;
    tc_behavior_t behavior;
    float         pos[2];     /* Center (normalized) */
    float         radius;     /* Circle radius, or rounded-rect half-height (ss units) */
    float         half_w;     /* Rounded-rect half-width (ss units; ignored for circles) */
    float         corner;     /* Rounded-rect corner radius (ss units) */
    float         hit_scale;  /* Touch slop multiplier on the visual shape (1..2) */
    int           drag_look;        /* 1 = dragging a finger that holds this button also aims */
    float         drag_scale;       /* Multiplier on look sensitivity for drag-to-aim (0..4) */
    tc_action_t   secondary_action; /* Optional extra momentary action held with this button (e.g. ADS+Fire) */
    char          label[TC_LABEL_LEN];
} tc_button_cfg_t;

typedef struct tc_layout {
    tc_preset_t     preset;
    tc_stick_cfg_t  sticks[TC_MAX_STICKS];
    tc_look_cfg_t   look;
    tc_button_cfg_t buttons[TC_MAX_BUTTONS];
    int             num_buttons;
} tc_layout_t;

typedef struct tc_settings {
    float scale;        /* Global size multiplier for sticks and buttons (0.5..2) */
    float opacity;      /* Draw-list alpha multiplier (0..1) */
    int   left_handed;  /* 1 = mirror the layout horizontally */
    float safe_left;    /* Safe-area insets as fractions of width / height (0..0.4) */
    float safe_right;
    float safe_top;
    float safe_bottom;
} tc_settings_t;

typedef struct tc_control_override {
    int   has_pos; /* 1 = override normalized base center (pre-mirror [0..1]) */
    float pos[2];  /* Normalized [0..1] (+x right, +y down) */
    float scale;   /* Per-control size multiplier [TC_OVERRIDE_SCALE_MIN..TC_OVERRIDE_SCALE_MAX] */
    float opacity; /* Per-control opacity multiplier [TC_OVERRIDE_OPACITY_MIN..TC_OVERRIDE_OPACITY_MAX] */
} tc_control_override_t;

typedef struct tc_layout_overrides {
    tc_control_override_t sticks[TC_MAX_STICKS];
    tc_control_override_t buttons[TC_MAX_BUTTONS];
} tc_layout_overrides_t;

typedef struct tc_stick_out {
    float x, y;              /* Conditioned output [-1, 1] (+y up) */
    float deflection;        /* Raw distance / radius before deadzone (may exceed 1) */
    int   active;            /* 1 while a finger drives the stick */
    int   in_ring;           /* 1 while past ring_threshold */
    float anchor[2];         /* Current base center (normalized) */
    float knob[2];           /* Current knob center (normalized, clamped to base radius) */
} tc_stick_out_t;

typedef struct tc_output {
    tc_stick_out_t stick[TC_MAX_STICKS];
    float          look_dx;      /* Per-frame look delta (+right) */
    float          look_dy;      /* Per-frame look delta (+up) */
    int            look_active;  /* 1 while a look-pad or drag-to-aim finger is down */
    float          look_speed;   /* Filtered finger speed (ss/s) driving acceleration */
    float          look_gain;    /* Horizontal acceleration multiplier applied this frame (>= 1) */
    int            look_edge;    /* Edge-turn direction this frame: -1 left, 0 none, +1 right */
    unsigned char  held[TC_ACTION_COUNT];
    unsigned char  just_pressed[TC_ACTION_COUNT];
    unsigned char  just_released[TC_ACTION_COUNT];
    unsigned char  armed[TC_ACTION_COUNT]; /* 1 while a TC_BEHAVIOR_RELEASE button is held & armed */
    int            active_pointers;
} tc_output_t;

/* Only CLAIMED touches occupy a pointer slot: a DOWN that returns TC_CLAIM_NONE is not
 * tracked, so hosts may hand unclaimed touches to their UI without forwarding UP/CANCEL. */
typedef struct tc_pointer {
    int        used;
    int64_t    id;
    float      x, y;     /* Last position (normalized) */
    tc_claim_t claim;
    int        index;    /* Stick or button index for the claim */
} tc_pointer_t;

typedef struct tc_stick_state {
    int   slot;              /* Owning pointer slot, -1 if idle */
    float anchor[2];         /* Base center (normalized) */
    float raw[2];            /* Finger offset from anchor (ss units, +y up) */
    float y_grab;            /* Non-centering Y grab offset (ss units) */
    float y_value;           /* Latched non-centering Y value */
    int   ring_latched;      /* Outer-ring state with exit hysteresis */
} tc_stick_state_t;

typedef struct tc_action_state {
    int   toggle_latch;   /* Latched state from TOGGLE buttons */
    int   hold_count;     /* MOMENTARY buttons of this action currently touched */
    int   tap_pending;    /* A momentary press or release-fire occurred since the last update */
    int   press_events;   /* Momentary 0->1 or release-fire transitions since the last update */
    int   release_events; /* Momentary 1->0 transitions since the last update */
    int   prev_held;
} tc_action_state_t;

/* Complete per-player context. Treat everything except `layout` / `settings` / `overrides` as read-only. */
typedef struct tc_ctx {
    tc_layout_t           layout;    /* Base (user-editable) layout; call tc_rebuild() after edits */
    tc_settings_t         settings;  /* Call tc_rebuild() after edits */
    tc_layout_overrides_t overrides; /* Per-control pos / scale / opacity overrides; call tc_rebuild() after edits */
    tc_layout_t           eff;       /* Effective layout: scaled, overridden, mirrored, safe-area clamped */
    float                 screen_w;  /* Pixels (only used for aspect and draw-list pixel coords) */
    float                 screen_h;
    float                 sx, sy;    /* ss units per normalized unit on each axis */
    int                   built;          /* 1 once `eff` has been built */
    int                   built_mirror;   /* left_handed value `eff` was built with */
    float                 built_sx;       /* sx / sy `eff` was built with */
    float                 built_sy;
    tc_pointer_t          pointers[TC_MAX_POINTERS];
    tc_stick_state_t      sticks[TC_MAX_STICKS];
    int                   button_touches[TC_MAX_BUTTONS];
    int                   look_slot;        /* Look-pad pointer slot, -1 if none */
    float                 look_acc[2];      /* Accumulated raw look travel (ss units, +y up) */
    float                 look_smooth[2];   /* Low-pass filter state */
    float                 look_speed;       /* Low-passed finger speed (ss/s) */
    int                   look_edge_armed;  /* Look finger has been outside the edge-turn zones */
    tc_action_state_t     actions[TC_ACTION_COUNT];
    tc_output_t           out;
} tc_ctx_t;

/* Draw list */
typedef enum tc_draw_kind {
    TC_DRAW_STICK_BASE = 0, /* Outer base ring */
    TC_DRAW_STICK_RING = 1, /* Outer-ring threshold indicator (only when ring_threshold > 0) */
    TC_DRAW_STICK_KNOB = 2, /* Thumb knob */
    TC_DRAW_BUTTON     = 3,
    TC_DRAW_TOUCH      = 4  /* Active look-pad finger marker */
} tc_draw_kind_t;

typedef struct tc_draw_item {
    tc_draw_kind_t kind;
    tc_shape_t     shape;
    int            index;     /* Stick or button index (-1 for TC_DRAW_TOUCH) */
    tc_action_t    action;    /* Button action / stick ring action */
    int            active;    /* 1 = pressed / driven / ring entered */
    int            armed;     /* 1 = TC_BEHAVIOR_RELEASE button currently held & armed */
    float          x, y;      /* Center (normalized) */
    float          rx, ry;    /* Half extents (normalized; differ by aspect so the shape is round) */
    float          corner_x;  /* Corner radius (normalized x / y; 0 for circles) */
    float          corner_y;
    float          px, py;    /* Center in pixels */
    float          prx, pry;  /* Half extents in pixels */
    float          pcorner;   /* Corner radius in pixels (circle: equals prx) */
    float          alpha;     /* Suggested opacity 0..1 (settings.opacity * override.opacity applied) */
    char           label[TC_LABEL_LEN];
} tc_draw_item_t;

typedef struct tc_draw_list {
    tc_draw_item_t items[TC_MAX_DRAW_ITEMS];
    int            count;
} tc_draw_list_t;

/* Names */
const char* tc_preset_name(tc_preset_t preset);
const char* tc_action_name(tc_action_t action);

/* Defaults & presets (pure data; no context needed) */
void tc_settings_defaults(tc_settings_t* settings);
void tc_stick_cfg_defaults(tc_stick_cfg_t* cfg);
void tc_look_cfg_defaults(tc_look_cfg_t* cfg);
void tc_button_cfg_defaults(tc_button_cfg_t* cfg);
void tc_layout_preset(tc_preset_t preset, tc_layout_t* out_layout);
int  tc_layout_find_button(const tc_layout_t* layout, tc_action_t action); /* -1 if absent */
int  tc_layout_add_button(tc_layout_t* layout, const tc_button_cfg_t* cfg);  /* index or -1 */

/* Lifecycle & configuration */
void tc_init(tc_ctx_t* ctx, tc_preset_t preset); /* Default settings, 16:9 screen */
void tc_set_screen(tc_ctx_t* ctx, float width_px, float height_px);
void tc_set_preset(tc_ctx_t* ctx, tc_preset_t preset);   /* Resets touches & latches */
void tc_set_layout(tc_ctx_t* ctx, const tc_layout_t* layout); /* Resets touches & latches */
void tc_set_settings(tc_ctx_t* ctx, const tc_settings_t* settings);
/* Recompute `eff` after editing ctx->layout / ctx->settings. Safe with fingers down: held
 * throttle values survive radius changes, fingers on controls that were disabled / removed /
 * re-actioned are released, and every finger is released when the mirror or aspect changes. */
void tc_rebuild(tc_ctx_t* ctx);

/* Per-control overrides on the base layout (pre-mirror coordinates). Pass a negative
 * value to keep a field. Rebuilds automatically. Returns 0 on a bad index. */
int tc_override_button(tc_ctx_t* ctx, int index, float x, float y, float radius);
int tc_override_stick(tc_ctx_t* ctx, int index, float x, float y, float radius);

/* Structured per-control layout overrides (normalized pos, scale 0.5..1.8, opacity 0.25..1.0).
 * Coordinates are pre-mirror normalized [0..1] and clamped inside safe screen bounds on rebuild. */
void tc_control_override_defaults(tc_control_override_t* ov);
void tc_layout_overrides_defaults(tc_layout_overrides_t* ov);
int  tc_set_button_override(tc_ctx_t* ctx, int index, const tc_control_override_t* ov);
int  tc_set_stick_override(tc_ctx_t* ctx, int index, const tc_control_override_t* ov);
int  tc_get_button_override(const tc_ctx_t* ctx, int index, tc_control_override_t* out_ov);
int  tc_get_stick_override(const tc_ctx_t* ctx, int index, tc_control_override_t* out_ov);
int  tc_reset_button_override(tc_ctx_t* ctx, int index);
int  tc_reset_stick_override(tc_ctx_t* ctx, int index);
void tc_reset_all_overrides(tc_ctx_t* ctx);
void tc_screen_to_override_pos(const tc_ctx_t* ctx, float screen_x, float screen_y, float out_pos[2]);

/* Input */
tc_claim_t tc_touch(tc_ctx_t* ctx, tc_touch_phase_t phase, int64_t id, float x, float y);
void       tc_reset_all(tc_ctx_t* ctx);     /* Release every finger (focus loss / backgrounding) */
void       tc_reset_latched(tc_ctx_t* ctx); /* Clear toggles and return non-centering axes to rest */

/* Per-frame step: builds ctx->out and consumes accumulated look travel and edge events.
 * dt_sec <= 0 or non-finite: zero look delta and edges, state preserved. */
const tc_output_t* tc_update(tc_ctx_t* ctx, float dt_sec);

int  tc_action_held(const tc_ctx_t* ctx, tc_action_t action);
int  tc_action_pressed(const tc_ctx_t* ctx, tc_action_t action);
int  tc_action_released(const tc_ctx_t* ctx, tc_action_t action);
int  tc_action_armed(const tc_ctx_t* ctx, tc_action_t action);
void tc_action_set_toggle(tc_ctx_t* ctx, tc_action_t action, int latched);
int  tc_action_get_toggle(const tc_ctx_t* ctx, tc_action_t action);
int  tc_set_action_behavior(tc_ctx_t* ctx, tc_action_t action, tc_behavior_t behavior);
int  tc_set_action_enabled(tc_ctx_t* ctx, tc_action_t action, int enabled);
int  tc_cancel_action(tc_ctx_t* ctx, tc_action_t action);

/* Read-only geometry query for any renderer. Returns the item count. */
int tc_build_draw_list(const tc_ctx_t* ctx, tc_draw_list_t* out_list);

/* Aspect-correct hit testing helpers (exposed for hosts and tests). Lengths in ss units. */
float tc_ss_distance(const tc_ctx_t* ctx, float x0, float y0, float x1, float y1);
int   tc_button_hit(const tc_ctx_t* ctx, int index, float x, float y);
/* Layout-editor hit test: checks enabled buttons first, then enabled sticks. Returns 1 on hit. */
int   tc_hit_test_control(const tc_ctx_t* ctx, float x, float y, int* out_is_stick, int* out_index);

#ifdef __cplusplus
}
#endif

#endif /* TOUCH_CONTROLS_H */
