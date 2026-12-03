/*
 * touch_controls.c - Pure-C11 multi-touch tracker, virtual sticks, look pad, action buttons,
 * layout presets, and renderer-agnostic draw list.
 */

#include "touch_controls.h"
#include "tc_look_accel.h"

#include <math.h>
#include <string.h>

#define TC_KNOB_RADIUS_FRAC 0.45f /* Knob radius as a fraction of the base radius */
#define TC_TOUCH_MARK_SS    0.04f /* Look-pad finger marker radius (ss units) */
#define TC_ALPHA_IDLE       0.45f
#define TC_ALPHA_ACTIVE     0.85f
#define TC_ALPHA_BASE_IDLE  0.30f
#define TC_ALPHA_BASE_ACT   0.55f

/* ------------------------------------------------------------------------------------------ */
/* Math helpers                                                                                */
/* ------------------------------------------------------------------------------------------ */

static float tc_clampf(float v, float lo, float hi) {
    if (!isfinite(v)) {
        return lo;
    }
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static float tc_finite_or(float v, float fallback) {
    return isfinite(v) ? v : fallback;
}

static float tc_len2(float x, float y) {
    return sqrtf(x * x + y * y);
}

static int tc_rect_contains(const tc_rect_t* r, float x, float y) {
    return x >= r->x0 && x <= r->x1 && y >= r->y0 && y <= r->y1;
}

static tc_rect_t tc_make_rect(float x0, float y0, float x1, float y1) {
    tc_rect_t r;
    r.x0 = x0;
    r.y0 = y0;
    r.x1 = x1;
    r.y1 = y1;
    return r;
}

static void tc_copy_label(char* dst, const char* src) {
    size_t i = 0;
    if (src) {
        for (; i + 1 < TC_LABEL_LEN && src[i] != '\0'; ++i) {
            dst[i] = src[i];
        }
    }
    for (; i < TC_LABEL_LEN; ++i) {
        dst[i] = '\0';
    }
}

/* Clamp a center so a shape with normalized half extent `ex` fits inside [lo, hi]. */
static float tc_fit_center(float c, float ex, float lo, float hi) {
    if (hi - lo <= 2.0f * ex) {
        return 0.5f * (lo + hi);
    }
    return tc_clampf(c, lo + ex, hi - ex);
}

/* ------------------------------------------------------------------------------------------ */
/* Names                                                                                       */
/* ------------------------------------------------------------------------------------------ */

const char* tc_preset_name(tc_preset_t preset) {
    switch (preset) {
    case TC_PRESET_FPS_TWO_THUMB: return "FPS Two-Thumb";
    case TC_PRESET_FPS_CLAW:      return "FPS Claw";
    case TC_PRESET_FPV_MODE_2:    return "FPV Mode 2";
    case TC_PRESET_CUSTOM:        return "Custom";
    default:                      return "Unknown";
    }
}

const char* tc_action_name(tc_action_t action) {
    switch (action) {
    case TC_ACTION_NONE:        return "None";
    case TC_ACTION_JUMP:        return "Jump";
    case TC_ACTION_FIRE:        return "Fire";
    case TC_ACTION_CROUCH:      return "Crouch";
    case TC_ACTION_ALT_FIRE:    return "Alt Fire";
    case TC_ACTION_AIM_TOGGLE:  return "Free Aim";
    case TC_ACTION_MODE_SWITCH: return "Mode";
    case TC_ACTION_ARM:         return "Arm";
    case TC_ACTION_FLIGHT_MODE: return "Flight Mode";
    case TC_ACTION_RESET:       return "Reset";
    case TC_ACTION_MENU:        return "Menu";
    case TC_ACTION_SPRINT:      return "Sprint";
    case TC_ACTION_RELOAD:      return "Reload";
    case TC_ACTION_USE:         return "Use";
    case TC_ACTION_CUSTOM1:     return "Custom 1";
    case TC_ACTION_CUSTOM2:     return "Custom 2";
    case TC_ACTION_WEAPON_NEXT: return "Weapon Next";
    case TC_ACTION_WEAPON_PREV: return "Weapon Prev";
    case TC_ACTION_HUD_TOGGLE:  return "HUD";
    case TC_ACTION_GYRO_TOGGLE: return "Gyro";
    default:                    return "Unknown";
    }
}

static int tc_action_valid(tc_action_t action) {
    return (int)action > (int)TC_ACTION_NONE && (int)action < (int)TC_ACTION_COUNT;
}

/* ------------------------------------------------------------------------------------------ */
/* Defaults & presets                                                                          */
/* ------------------------------------------------------------------------------------------ */

void tc_settings_defaults(tc_settings_t* settings) {
    if (!settings) {
        return;
    }
    settings->scale       = 1.0f;
    settings->opacity     = 0.8f;
    settings->left_handed = 0;
    settings->safe_left   = 0.0f;
    settings->safe_right  = 0.0f;
    settings->safe_top    = 0.0f;
    settings->safe_bottom = 0.0f;
}

void tc_control_override_defaults(tc_control_override_t* ov) {
    if (!ov) {
        return;
    }
    ov->has_pos = 0;
    ov->pos[0]  = 0.5f;
    ov->pos[1]  = 0.5f;
    ov->scale   = 1.0f;
    ov->opacity = 1.0f;
}

void tc_layout_overrides_defaults(tc_layout_overrides_t* ov) {
    if (!ov) {
        return;
    }
    for (int i = 0; i < TC_MAX_STICKS; ++i) {
        tc_control_override_defaults(&ov->sticks[i]);
    }
    for (int i = 0; i < TC_MAX_BUTTONS; ++i) {
        tc_control_override_defaults(&ov->buttons[i]);
    }
}

static void tc_sanitize_override(tc_control_override_t* ov) {
    ov->has_pos = ov->has_pos ? 1 : 0;
    ov->pos[0]  = tc_clampf(tc_finite_or(ov->pos[0], 0.5f), 0.0f, 1.0f);
    ov->pos[1]  = tc_clampf(tc_finite_or(ov->pos[1], 0.5f), 0.0f, 1.0f);
    ov->scale   = tc_clampf(tc_finite_or(ov->scale, 1.0f), TC_OVERRIDE_SCALE_MIN, TC_OVERRIDE_SCALE_MAX);
    ov->opacity = tc_clampf(tc_finite_or(ov->opacity, 1.0f), TC_OVERRIDE_OPACITY_MIN, TC_OVERRIDE_OPACITY_MAX);
}

static tc_behavior_t tc_sanitize_behavior(tc_behavior_t b) {
    if (b == TC_BEHAVIOR_TOGGLE) {
        return TC_BEHAVIOR_TOGGLE;
    }
    if (b == TC_BEHAVIOR_RELEASE) {
        return TC_BEHAVIOR_RELEASE;
    }
    return TC_BEHAVIOR_MOMENTARY;
}

void tc_stick_cfg_defaults(tc_stick_cfg_t* cfg) {
    if (!cfg) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->enabled         = 0;
    cfg->mode            = TC_STICK_FLOATING;
    cfg->region          = tc_make_rect(0.0f, 0.0f, 0.5f, 1.0f);
    cfg->center[0]       = 0.18f;
    cfg->center[1]       = 0.70f;
    cfg->radius          = 0.16f;
    cfg->deadzone        = 0.08f;
    cfg->outer           = 1.0f;
    cfg->curve           = 1.0f;
    cfg->y_non_centering = 0;
    cfg->y_rest          = 0.0f;
    cfg->ring_threshold  = 0.0f;
    cfg->ring_action     = TC_ACTION_NONE;
    cfg->ring_min_y      = -1.0f;
}

void tc_look_cfg_defaults(tc_look_cfg_t* cfg) {
    if (!cfg) {
        return;
    }
    cfg->enabled   = 0;
    cfg->region    = tc_make_rect(0.5f, 0.0f, 1.0f, 1.0f);
    cfg->sens_x    = 2.5f;
    cfg->sens_y    = 2.0f;
    cfg->invert_y  = 0;
    cfg->accel           = 0.0f; /* Off; TC_LOOK_ACCEL_RECOMMENDED enables the tuned curve */
    cfg->accel_max       = TC_LOOK_ACCEL_MAX;
    cfg->smoothing       = 0.0f;
    cfg->accel_threshold = TC_LOOK_ACCEL_THRESHOLD;
    cfg->accel_exponent  = TC_LOOK_ACCEL_EXPONENT;
    cfg->accel_y_scale   = TC_LOOK_ACCEL_Y_SCALE;
    cfg->accel_speed_tau = TC_LOOK_ACCEL_SPEED_TAU;
    cfg->edge_turn       = 0;
    cfg->edge_width      = TC_LOOK_EDGE_WIDTH;
    cfg->edge_rate       = TC_LOOK_EDGE_RATE;
}

void tc_button_cfg_defaults(tc_button_cfg_t* cfg) {
    if (!cfg) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->enabled    = 1;
    cfg->action     = TC_ACTION_NONE;
    cfg->shape      = TC_SHAPE_CIRCLE;
    cfg->behavior   = TC_BEHAVIOR_MOMENTARY;
    cfg->pos[0]     = 0.5f;
    cfg->pos[1]     = 0.5f;
    cfg->radius     = 0.08f;
    cfg->half_w     = 0.08f;
    cfg->corner     = 0.02f;
    cfg->hit_scale        = 1.15f;
    cfg->drag_look        = 0;
    cfg->drag_scale       = 1.0f;
    cfg->secondary_action = TC_ACTION_NONE;
}

int tc_layout_add_button(tc_layout_t* layout, const tc_button_cfg_t* cfg) {
    if (!layout || !cfg || layout->num_buttons < 0 || layout->num_buttons >= TC_MAX_BUTTONS) {
        return -1;
    }
    layout->buttons[layout->num_buttons] = *cfg;
    return layout->num_buttons++;
}

int tc_layout_find_button(const tc_layout_t* layout, tc_action_t action) {
    if (!layout) {
        return -1;
    }
    for (int i = 0; i < layout->num_buttons && i < TC_MAX_BUTTONS; ++i) {
        if (layout->buttons[i].action == action) {
            return i;
        }
    }
    return -1;
}

static void tc_add_circle(tc_layout_t* l, tc_action_t action, float x, float y, float r,
                          tc_behavior_t behavior, int drag_look, const char* label) {
    tc_button_cfg_t b;
    tc_button_cfg_defaults(&b);
    b.action    = action;
    b.pos[0]    = x;
    b.pos[1]    = y;
    b.radius    = r;
    b.behavior  = behavior;
    b.drag_look = drag_look;
    tc_copy_label(b.label, label);
    (void)tc_layout_add_button(l, &b);
}

static void tc_add_rrect(tc_layout_t* l, tc_action_t action, float x, float y, float half_w,
                         float half_h, const char* label) {
    tc_button_cfg_t b;
    tc_button_cfg_defaults(&b);
    b.action = action;
    b.shape  = TC_SHAPE_RRECT;
    b.pos[0] = x;
    b.pos[1] = y;
    b.radius = half_h;
    b.half_w = half_w;
    b.corner = half_h * 0.5f;
    tc_copy_label(b.label, label);
    (void)tc_layout_add_button(l, &b);
}

/* Top utility bar shared by all presets (small rounded rects, centered-top) */
static void tc_add_utility_bar(tc_layout_t* l) {
    tc_add_rrect(l, TC_ACTION_RESET, 0.38f, 0.06f, 0.07f, 0.035f, "Reset");
    tc_add_rrect(l, TC_ACTION_MODE_SWITCH, 0.50f, 0.06f, 0.07f, 0.035f, "Mode");
    tc_add_rrect(l, TC_ACTION_MENU, 0.62f, 0.06f, 0.07f, 0.035f, "Menu");
}

void tc_layout_preset(tc_preset_t preset, tc_layout_t* out) {
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    for (int i = 0; i < TC_MAX_STICKS; ++i) {
        tc_stick_cfg_defaults(&out->sticks[i]);
    }
    tc_look_cfg_defaults(&out->look);
    out->num_buttons = 0;
    out->preset      = preset;

    switch (preset) {
    case TC_PRESET_FPS_TWO_THUMB: {
        tc_stick_cfg_t* s = &out->sticks[0];
        s->enabled        = 1;
        s->mode           = TC_STICK_FLOATING;
        s->region         = tc_make_rect(0.0f, 0.25f, 0.45f, 1.0f);
        s->center[0]      = 0.16f;
        s->center[1]      = 0.72f;
        s->radius         = 0.16f;
        s->deadzone       = 0.08f;
        s->ring_threshold = 1.05f;
        s->ring_action    = TC_ACTION_SPRINT;
        s->ring_min_y     = 0.25f; /* Sprint only when pushing forward-ish */

        out->look.enabled = 1;
        out->look.region  = tc_make_rect(0.45f, 0.0f, 1.0f, 1.0f);

        tc_add_circle(out, TC_ACTION_FIRE, 0.78f, 0.68f, 0.10f, TC_BEHAVIOR_MOMENTARY, 1, "Fire");
        tc_add_circle(out, TC_ACTION_JUMP, 0.92f, 0.80f, 0.085f, TC_BEHAVIOR_MOMENTARY, 0, "Jump");
        tc_add_circle(out, TC_ACTION_CROUCH, 0.92f, 0.54f, 0.07f, TC_BEHAVIOR_MOMENTARY, 0, "Crouch");
        tc_add_circle(out, TC_ACTION_ALT_FIRE, 0.80f, 0.40f, 0.065f, TC_BEHAVIOR_TOGGLE, 0, "ADS");
        tc_add_rrect(out, TC_ACTION_WEAPON_NEXT, 0.91f, 0.24f, 0.085f, 0.042f, "Weapon");
        tc_add_utility_bar(out);
        break;
    }
    case TC_PRESET_FPS_CLAW: {
        tc_stick_cfg_t* s = &out->sticks[0];
        s->enabled        = 1;
        s->mode           = TC_STICK_FLOATING;
        s->region         = tc_make_rect(0.0f, 0.38f, 0.42f, 1.0f);
        s->center[0]      = 0.17f;
        s->center[1]      = 0.74f;
        s->radius         = 0.15f;
        s->deadzone       = 0.08f;
        s->ring_threshold = 1.05f;
        s->ring_action    = TC_ACTION_SPRINT;
        s->ring_min_y     = 0.25f; /* Sprint only when pushing forward-ish */

        out->look.enabled = 1;
        out->look.region  = tc_make_rect(0.42f, 0.0f, 1.0f, 1.0f);

        /* Index fingers: upper-left Fire (no drag-aim: the look-pad thumb aims), upper-right Jump / Crouch */
        tc_add_circle(out, TC_ACTION_FIRE, 0.09f, 0.24f, 0.085f, TC_BEHAVIOR_MOMENTARY, 0, "Fire");
        tc_add_circle(out, TC_ACTION_ALT_FIRE, 0.22f, 0.16f, 0.06f, TC_BEHAVIOR_TOGGLE, 0, "ADS");
        tc_add_circle(out, TC_ACTION_JUMP, 0.92f, 0.24f, 0.085f, TC_BEHAVIOR_MOMENTARY, 0, "Jump");
        tc_add_circle(out, TC_ACTION_CROUCH, 0.80f, 0.16f, 0.06f, TC_BEHAVIOR_MOMENTARY, 0, "Crouch");
        tc_add_rrect(out, TC_ACTION_WEAPON_NEXT, 0.91f, 0.49f, 0.085f, 0.042f, "Weapon");
        /* Right-thumb fallback Fire for comfort */
        tc_add_circle(out, TC_ACTION_FIRE, 0.86f, 0.74f, 0.08f, TC_BEHAVIOR_MOMENTARY, 1, "Fire");
        tc_add_utility_bar(out);
        break;
    }
    case TC_PRESET_FPV_MODE_2: {
        tc_stick_cfg_t* l = &out->sticks[0]; /* Throttle (Y, non-centering) + Yaw (X) */
        l->enabled         = 1;
        l->mode            = TC_STICK_FLOATING; /* Gimbal spawns under the thumb: no spikes */
        l->region          = tc_make_rect(0.0f, 0.15f, 0.5f, 1.0f);
        l->center[0]       = 0.17f;
        l->center[1]       = 0.62f;
        l->radius          = 0.20f;
        l->deadzone        = 0.04f;
        l->y_non_centering = 1;
        l->y_rest          = -1.0f;

        tc_stick_cfg_t* r = &out->sticks[1]; /* Pitch (Y) + Roll (X), self-centering */
        r->enabled   = 1;
        r->mode      = TC_STICK_FLOATING;
        r->region    = tc_make_rect(0.5f, 0.15f, 1.0f, 1.0f);
        r->center[0] = 0.83f;
        r->center[1] = 0.62f;
        r->radius    = 0.20f;
        r->deadzone  = 0.03f;

        out->look.enabled = 0;

        tc_add_rrect(out, TC_ACTION_ARM, 0.08f, 0.06f, 0.07f, 0.035f, "Arm");
        tc_add_rrect(out, TC_ACTION_FLIGHT_MODE, 0.92f, 0.06f, 0.07f, 0.035f, "Flt Mode");
        tc_add_utility_bar(out);
        break;
    }
    case TC_PRESET_CUSTOM:
    default:
        out->preset = TC_PRESET_CUSTOM;
        break;
    }
}

/* ------------------------------------------------------------------------------------------ */
/* Effective layout                                                                            */
/* ------------------------------------------------------------------------------------------ */

static void tc_sanitize_settings(tc_settings_t* s) {
    s->scale       = tc_clampf(tc_finite_or(s->scale, 1.0f), 0.5f, 2.0f);
    s->opacity     = tc_clampf(tc_finite_or(s->opacity, 0.8f), 0.0f, 1.0f);
    s->left_handed = s->left_handed ? 1 : 0;
    s->safe_left   = tc_clampf(s->safe_left, 0.0f, 0.4f);
    s->safe_right  = tc_clampf(s->safe_right, 0.0f, 0.4f);
    s->safe_top    = tc_clampf(s->safe_top, 0.0f, 0.4f);
    s->safe_bottom = tc_clampf(s->safe_bottom, 0.0f, 0.4f);
}

static tc_rect_t tc_sanitize_rect(tc_rect_t r, int mirror) {
    tc_rect_t o;
    o.x0 = tc_clampf(r.x0, 0.0f, 1.0f);
    o.x1 = tc_clampf(r.x1, 0.0f, 1.0f);
    o.y0 = tc_clampf(r.y0, 0.0f, 1.0f);
    o.y1 = tc_clampf(r.y1, 0.0f, 1.0f);
    if (o.x1 < o.x0) {
        float t = o.x0;
        o.x0    = o.x1;
        o.x1    = t;
    }
    if (o.y1 < o.y0) {
        float t = o.y0;
        o.y0    = o.y1;
        o.y1    = t;
    }
    if (mirror) {
        float x0 = 1.0f - o.x1;
        float x1 = 1.0f - o.x0;
        o.x0     = x0;
        o.x1     = x1;
    }
    return o;
}

static void  tc_release_slot(tc_ctx_t* ctx, int slot, int canceled);
static void  tc_stick_ring_step(tc_ctx_t* ctx, int si);
static float tc_stick_full(const tc_stick_cfg_t* cfg);

/* 1 if the base layout no longer has the control this pointer holds (in the same meaning). */
static int tc_pointer_target_changed(const tc_ctx_t* ctx, const tc_pointer_t* p) {
    const tc_layout_t* base = &ctx->layout;
    int                nb   = base->num_buttons;
    if (nb < 0) {
        nb = 0;
    }
    if (nb > TC_MAX_BUTTONS) {
        nb = TC_MAX_BUTTONS;
    }
    switch (p->claim) {
    case TC_CLAIM_STICK:
        return p->index < 0 || p->index >= TC_MAX_STICKS || !base->sticks[p->index].enabled;
    case TC_CLAIM_BUTTON: {
        if (p->index < 0 || p->index >= nb || p->index >= ctx->eff.num_buttons) {
            return 1;
        }
        const tc_button_cfg_t* nb_cfg = &base->buttons[p->index];
        const tc_button_cfg_t* ob_cfg = &ctx->eff.buttons[p->index];
        tc_action_t   na  = tc_action_valid(nb_cfg->action) ? nb_cfg->action : TC_ACTION_NONE;
        tc_action_t   ns  = tc_action_valid(nb_cfg->secondary_action) ? nb_cfg->secondary_action : TC_ACTION_NONE;
        tc_behavior_t nv  = tc_sanitize_behavior(nb_cfg->behavior);
        return !nb_cfg->enabled || na != ob_cfg->action || ns != ob_cfg->secondary_action || nv != ob_cfg->behavior;
    }
    case TC_CLAIM_LOOK:
        return !base->look.enabled;
    case TC_CLAIM_NONE:
    default:
        return 1;
    }
}

void tc_rebuild(tc_ctx_t* ctx) {
    if (!ctx) {
        return;
    }
    tc_sanitize_settings(&ctx->settings);
    const tc_settings_t* st = &ctx->settings;
    const int   mirror      = st->left_handed;
    const float scale       = st->scale;
    const float lo_x        = st->safe_left;
    const float hi_x        = 1.0f - st->safe_right;
    const float lo_y        = st->safe_top;
    const float hi_y        = 1.0f - st->safe_bottom;

    /* Live-rebuild safety: release fingers whose target changes meaning (using the OLD
     * effective layout so releases go to the right action), and remember held throttles. */
    float y_keep[TC_MAX_STICKS] = { 0.0f };
    int   keep[TC_MAX_STICKS]   = { 0 };
    if (ctx->built) {
        int reflow = mirror != ctx->built_mirror || fabsf(ctx->sx - ctx->built_sx) > 1e-4f ||
                     fabsf(ctx->sy - ctx->built_sy) > 1e-4f;
        for (int i = 0; i < TC_MAX_POINTERS; ++i) {
            if (ctx->pointers[i].used && (reflow || tc_pointer_target_changed(ctx, &ctx->pointers[i]))) {
                tc_release_slot(ctx, i, 1);
            }
        }
        for (int i = 0; i < TC_MAX_STICKS; ++i) {
            const tc_stick_cfg_t*   old = &ctx->eff.sticks[i];
            const tc_stick_state_t* ss  = &ctx->sticks[i];
            if (ss->slot >= 0 && old->y_non_centering) {
                keep[i]   = 1;
                y_keep[i] = tc_clampf((ss->raw[1] + ss->y_grab) / tc_stick_full(old), -1.0f, 1.0f);
            }
        }
    }

    ctx->eff = ctx->layout;
    tc_layout_t* e = &ctx->eff;
    if (e->num_buttons < 0) {
        e->num_buttons = 0;
    }
    if (e->num_buttons > TC_MAX_BUTTONS) {
        e->num_buttons = TC_MAX_BUTTONS;
    }

    for (int i = 0; i < TC_MAX_STICKS; ++i) {
        tc_stick_cfg_t*        s  = &e->sticks[i];
        tc_control_override_t* ov = &ctx->overrides.sticks[i];
        tc_sanitize_override(ov);
        s->enabled         = s->enabled ? 1 : 0;
        s->mode            = (s->mode == TC_STICK_FIXED) ? TC_STICK_FIXED : TC_STICK_FLOATING;
        s->region          = tc_sanitize_rect(s->region, mirror);
        s->radius          = tc_clampf(tc_clampf(s->radius, 0.03f, 0.5f) * scale * ov->scale, 0.015f, 0.5f);
        s->deadzone        = tc_clampf(s->deadzone, 0.0f, 0.9f);
        s->outer           = tc_clampf(tc_finite_or(s->outer, 1.0f), 0.1f, 1.0f);
        s->curve           = tc_clampf(tc_finite_or(s->curve, 1.0f), 0.2f, 5.0f);
        s->y_non_centering = s->y_non_centering ? 1 : 0;
        s->y_rest          = tc_clampf(tc_finite_or(s->y_rest, 0.0f), -1.0f, 1.0f);
        s->ring_threshold  = tc_clampf(s->ring_threshold, 0.0f, 2.0f);
        if (!tc_action_valid(s->ring_action)) {
            s->ring_action = TC_ACTION_NONE;
        }
        s->ring_min_y = tc_clampf(tc_finite_or(s->ring_min_y, -1.0f), -1.0f, 1.0f);
        float cx      = ov->has_pos ? ov->pos[0] : tc_clampf(tc_finite_or(s->center[0], 0.5f), 0.0f, 1.0f);
        float cy      = ov->has_pos ? ov->pos[1] : tc_clampf(tc_finite_or(s->center[1], 0.5f), 0.0f, 1.0f);
        if (mirror) {
            cx = 1.0f - cx;
        }
        const float rx = s->radius / ctx->sx;
        const float ry = s->radius / ctx->sy;
        s->center[0]   = tc_fit_center(cx, rx, lo_x, hi_x);
        s->center[1]   = tc_fit_center(cy, ry, lo_y, hi_y);
        if (ov->has_pos) {
            /* Ensure touching a relocated stick's visual circle always activates it */
            float r_x0 = tc_clampf(s->center[0] - rx, 0.0f, 1.0f);
            float r_x1 = tc_clampf(s->center[0] + rx, 0.0f, 1.0f);
            float r_y0 = tc_clampf(s->center[1] - ry, 0.0f, 1.0f);
            float r_y1 = tc_clampf(s->center[1] + ry, 0.0f, 1.0f);
            if (r_x0 < s->region.x0) s->region.x0 = r_x0;
            if (r_x1 > s->region.x1) s->region.x1 = r_x1;
            if (r_y0 < s->region.y0) s->region.y0 = r_y0;
            if (r_y1 > s->region.y1) s->region.y1 = r_y1;
        }
    }

    tc_look_cfg_t* lk = &e->look;
    lk->enabled   = lk->enabled ? 1 : 0;
    lk->region    = tc_sanitize_rect(lk->region, mirror);
    lk->sens_x    = tc_clampf(lk->sens_x, 0.0f, 50.0f);
    lk->sens_y    = tc_clampf(lk->sens_y, 0.0f, 50.0f);
    lk->invert_y  = lk->invert_y ? 1 : 0;
    lk->accel     = tc_clampf(lk->accel, 0.0f, 10.0f);
    lk->accel_max = tc_clampf(tc_finite_or(lk->accel_max, 1.0f), 1.0f, 10.0f);
    lk->smoothing = tc_clampf(lk->smoothing, 0.0f, 0.25f);
    lk->accel_threshold = tc_clampf(lk->accel_threshold, 0.0f, 20.0f);
    lk->accel_exponent  = tc_clampf(tc_finite_or(lk->accel_exponent, 1.0f), 0.25f, 4.0f);
    lk->accel_y_scale   = tc_clampf(lk->accel_y_scale, 0.0f, 1.0f);
    lk->accel_speed_tau = tc_clampf(lk->accel_speed_tau, 0.0f, 0.2f);
    lk->edge_turn       = lk->edge_turn ? 1 : 0;
    lk->edge_width      = tc_clampf(tc_finite_or(lk->edge_width, TC_LOOK_EDGE_WIDTH), 0.01f, 0.3f);
    lk->edge_rate       = tc_clampf(lk->edge_rate, 0.0f, 20.0f);

    for (int i = 0; i < e->num_buttons; ++i) {
        tc_button_cfg_t*       b  = &e->buttons[i];
        tc_control_override_t* ov = &ctx->overrides.buttons[i];
        tc_sanitize_override(ov);
        b->enabled  = b->enabled ? 1 : 0;
        b->shape    = (b->shape == TC_SHAPE_RRECT) ? TC_SHAPE_RRECT : TC_SHAPE_CIRCLE;
        b->behavior = tc_sanitize_behavior(b->behavior);
        if (!tc_action_valid(b->action)) {
            b->action = TC_ACTION_NONE;
        }
        const float bscale = scale * ov->scale;
        b->radius     = tc_clampf(tc_clampf(b->radius, 0.01f, 0.5f) * bscale, 0.005f, 0.5f);
        b->half_w     = tc_clampf(tc_clampf(b->half_w, 0.01f, 0.5f) * bscale, 0.005f, 0.5f);
        b->corner     = tc_clampf(b->corner * bscale, 0.0f, b->half_w < b->radius ? b->half_w : b->radius);
        b->hit_scale  = tc_clampf(tc_finite_or(b->hit_scale, 1.0f), 1.0f, 2.0f);
        b->drag_look  = b->drag_look ? 1 : 0;
        b->drag_scale = tc_clampf(tc_finite_or(b->drag_scale, 1.0f), 0.0f, 4.0f);
        if (!tc_action_valid(b->secondary_action) || b->secondary_action == b->action) {
            b->secondary_action = TC_ACTION_NONE;
        }
        b->label[TC_LABEL_LEN - 1] = '\0';

        float ex = (b->shape == TC_SHAPE_RRECT ? b->half_w : b->radius) / ctx->sx;
        float ey = b->radius / ctx->sy;
        float px = ov->has_pos ? ov->pos[0] : tc_clampf(tc_finite_or(b->pos[0], 0.5f), 0.0f, 1.0f);
        float py = ov->has_pos ? ov->pos[1] : tc_clampf(tc_finite_or(b->pos[1], 0.5f), 0.0f, 1.0f);
        if (mirror) {
            px = 1.0f - px;
        }
        b->pos[0] = tc_fit_center(px, ex, lo_x, hi_x);
        b->pos[1] = tc_fit_center(py, ey, lo_y, hi_y);
    }
    for (int i = e->num_buttons; i < TC_MAX_BUTTONS; ++i) {
        e->buttons[i].enabled = 0;
    }

    for (int i = 0; i < TC_MAX_STICKS; ++i) {
        const tc_stick_cfg_t* cfg = &e->sticks[i];
        tc_stick_state_t*     ss  = &ctx->sticks[i];
        if (ss->slot < 0) {
            /* Idle sticks follow their (possibly moved) rest center */
            ss->anchor[0]    = cfg->center[0];
            ss->anchor[1]    = cfg->center[1];
            ss->ring_latched = 0;
            continue;
        }
        /* Active stick: re-anchor fixed bases, recompute the finger offset, and keep the
         * held throttle value exactly across radius / scale changes. */
        if (cfg->mode == TC_STICK_FIXED) {
            ss->anchor[0] = cfg->center[0];
            ss->anchor[1] = cfg->center[1];
        }
        const tc_pointer_t* p = &ctx->pointers[ss->slot];
        ss->raw[0]            = (p->x - ss->anchor[0]) * ctx->sx;
        ss->raw[1]            = -(p->y - ss->anchor[1]) * ctx->sy;
        if (cfg->y_non_centering) {
            float yv   = keep[i] ? y_keep[i] : ss->y_value;
            ss->y_grab = yv * tc_stick_full(cfg) - ss->raw[1];
        } else {
            ss->y_grab = 0.0f;
        }
        tc_stick_ring_step(ctx, i);
    }

    ctx->built        = 1;
    ctx->built_mirror = mirror;
    ctx->built_sx     = ctx->sx;
    ctx->built_sy     = ctx->sy;
}

/* ------------------------------------------------------------------------------------------ */
/* Lifecycle                                                                                   */
/* ------------------------------------------------------------------------------------------ */

void tc_set_screen(tc_ctx_t* ctx, float width_px, float height_px) {
    if (!ctx) {
        return;
    }
    if (!isfinite(width_px) || !isfinite(height_px) || width_px < 1.0f || height_px < 1.0f) {
        return;
    }
    ctx->screen_w = width_px;
    ctx->screen_h = height_px;
    float m       = width_px < height_px ? width_px : height_px;
    ctx->sx       = width_px / m;
    ctx->sy       = height_px / m;
    tc_rebuild(ctx);
}

void tc_init(tc_ctx_t* ctx, tc_preset_t preset) {
    if (!ctx) {
        return;
    }
    memset(ctx, 0, sizeof(*ctx));
    tc_settings_defaults(&ctx->settings);
    tc_layout_overrides_defaults(&ctx->overrides);
    ctx->screen_w = 1920.0f;
    ctx->screen_h = 1080.0f;
    ctx->sx       = 1920.0f / 1080.0f;
    ctx->sy       = 1.0f;
    ctx->look_slot = -1;
    for (int i = 0; i < TC_MAX_STICKS; ++i) {
        ctx->sticks[i].slot = -1;
    }
    tc_set_preset(ctx, preset);
}

void tc_set_layout(tc_ctx_t* ctx, const tc_layout_t* layout) {
    if (!ctx || !layout) {
        return;
    }
    tc_reset_all(ctx);
    ctx->layout = *layout;
    tc_layout_overrides_defaults(&ctx->overrides);
    tc_rebuild(ctx);
    tc_reset_latched(ctx);
}

void tc_set_preset(tc_ctx_t* ctx, tc_preset_t preset) {
    if (!ctx) {
        return;
    }
    tc_layout_t l;
    tc_layout_preset(preset, &l);
    tc_set_layout(ctx, &l);
}

void tc_set_settings(tc_ctx_t* ctx, const tc_settings_t* settings) {
    if (!ctx || !settings) {
        return;
    }
    ctx->settings = *settings;
    tc_rebuild(ctx);
}

int tc_override_button(tc_ctx_t* ctx, int index, float x, float y, float radius) {
    if (!ctx || index < 0 || index >= ctx->layout.num_buttons || index >= TC_MAX_BUTTONS) {
        return 0;
    }
    tc_button_cfg_t* b = &ctx->layout.buttons[index];
    if (isfinite(x) && x >= 0.0f) {
        b->pos[0] = x;
    }
    if (isfinite(y) && y >= 0.0f) {
        b->pos[1] = y;
    }
    if (isfinite(radius) && radius > 0.0f) {
        if (b->shape == TC_SHAPE_RRECT && b->radius > 0.0f) {
            float k   = radius / b->radius;
            b->half_w *= k;
            b->corner *= k;
        }
        b->radius = radius;
    }
    tc_rebuild(ctx);
    return 1;
}

int tc_override_stick(tc_ctx_t* ctx, int index, float x, float y, float radius) {
    if (!ctx || index < 0 || index >= TC_MAX_STICKS) {
        return 0;
    }
    tc_stick_cfg_t* s = &ctx->layout.sticks[index];
    if (isfinite(x) && x >= 0.0f) {
        s->center[0] = x;
    }
    if (isfinite(y) && y >= 0.0f) {
        s->center[1] = y;
    }
    if (isfinite(radius) && radius > 0.0f) {
        s->radius = radius;
    }
    tc_rebuild(ctx);
    return 1;
}

int tc_set_button_override(tc_ctx_t* ctx, int index, const tc_control_override_t* ov) {
    if (!ctx || !ov || index < 0 || index >= ctx->layout.num_buttons || index >= TC_MAX_BUTTONS) {
        return 0;
    }
    ctx->overrides.buttons[index] = *ov;
    tc_sanitize_override(&ctx->overrides.buttons[index]);
    tc_rebuild(ctx);
    return 1;
}

int tc_set_stick_override(tc_ctx_t* ctx, int index, const tc_control_override_t* ov) {
    if (!ctx || !ov || index < 0 || index >= TC_MAX_STICKS) {
        return 0;
    }
    ctx->overrides.sticks[index] = *ov;
    tc_sanitize_override(&ctx->overrides.sticks[index]);
    tc_rebuild(ctx);
    return 1;
}

int tc_get_button_override(const tc_ctx_t* ctx, int index, tc_control_override_t* out_ov) {
    if (!ctx || !out_ov || index < 0 || index >= ctx->layout.num_buttons || index >= TC_MAX_BUTTONS) {
        return 0;
    }
    *out_ov = ctx->overrides.buttons[index];
    return 1;
}

int tc_get_stick_override(const tc_ctx_t* ctx, int index, tc_control_override_t* out_ov) {
    if (!ctx || !out_ov || index < 0 || index >= TC_MAX_STICKS) {
        return 0;
    }
    *out_ov = ctx->overrides.sticks[index];
    return 1;
}

int tc_reset_button_override(tc_ctx_t* ctx, int index) {
    if (!ctx || index < 0 || index >= ctx->layout.num_buttons || index >= TC_MAX_BUTTONS) {
        return 0;
    }
    tc_control_override_defaults(&ctx->overrides.buttons[index]);
    tc_rebuild(ctx);
    return 1;
}

int tc_reset_stick_override(tc_ctx_t* ctx, int index) {
    if (!ctx || index < 0 || index >= TC_MAX_STICKS) {
        return 0;
    }
    tc_control_override_defaults(&ctx->overrides.sticks[index]);
    tc_rebuild(ctx);
    return 1;
}

void tc_reset_all_overrides(tc_ctx_t* ctx) {
    if (!ctx) {
        return;
    }
    tc_layout_overrides_defaults(&ctx->overrides);
    tc_rebuild(ctx);
}

void tc_screen_to_override_pos(const tc_ctx_t* ctx, float screen_x, float screen_y, float out_pos[2]) {
    if (!out_pos) {
        return;
    }
    float sx = tc_clampf(tc_finite_or(screen_x, 0.5f), 0.0f, 1.0f);
    float sy = tc_clampf(tc_finite_or(screen_y, 0.5f), 0.0f, 1.0f);
    if (ctx && ctx->settings.left_handed) {
        sx = 1.0f - sx;
    }
    out_pos[0] = sx;
    out_pos[1] = sy;
}

/* ------------------------------------------------------------------------------------------ */
/* Hit testing                                                                                 */
/* ------------------------------------------------------------------------------------------ */

float tc_ss_distance(const tc_ctx_t* ctx, float x0, float y0, float x1, float y1) {
    if (!ctx) {
        return 0.0f;
    }
    return tc_len2((x1 - x0) * ctx->sx, (y1 - y0) * ctx->sy);
}

/* Signed distance (ss units) from the slop-expanded button shape; <= 0 is a hit. */
static float tc_button_sdf(const tc_ctx_t* ctx, const tc_button_cfg_t* b, float x, float y) {
    float lx = fabsf((x - b->pos[0]) * ctx->sx);
    float ly = fabsf((y - b->pos[1]) * ctx->sy);
    float hs = b->hit_scale;
    if (b->shape == TC_SHAPE_CIRCLE) {
        return tc_len2(lx, ly) - b->radius * hs;
    }
    float hw = b->half_w * hs;
    float hh = b->radius * hs;
    float c  = b->corner * hs;
    float cm = hw < hh ? hw : hh;
    if (c > cm) {
        c = cm;
    }
    float qx = lx - (hw - c);
    float qy = ly - (hh - c);
    float ox = qx > 0.0f ? qx : 0.0f;
    float oy = qy > 0.0f ? qy : 0.0f;
    float in = qx > qy ? qx : qy;
    if (in > 0.0f) {
        in = 0.0f;
    }
    return tc_len2(ox, oy) + in - c;
}

int tc_button_hit(const tc_ctx_t* ctx, int index, float x, float y) {
    if (!ctx || index < 0 || index >= ctx->eff.num_buttons) {
        return 0;
    }
    const tc_button_cfg_t* b = &ctx->eff.buttons[index];
    if (!b->enabled) {
        return 0;
    }
    return tc_button_sdf(ctx, b, x, y) <= 0.0f;
}

int tc_hit_test_control(const tc_ctx_t* ctx, float x, float y, int* out_is_stick, int* out_index) {
    if (!ctx || !isfinite(x) || !isfinite(y)) {
        return 0;
    }
    /* 1. Buttons first: most-inside hit wins on overlap */
    int   best       = -1;
    float best_score = 0.0f;
    for (int i = 0; i < ctx->eff.num_buttons && i < TC_MAX_BUTTONS; ++i) {
        const tc_button_cfg_t* b = &ctx->eff.buttons[i];
        if (!b->enabled) {
            continue;
        }
        float sd = tc_button_sdf(ctx, b, x, y);
        if (sd > 0.0f) {
            continue;
        }
        float score = sd / (b->radius * b->hit_scale);
        if (best < 0 || score < best_score) {
            best       = i;
            best_score = score;
        }
    }
    if (best >= 0) {
        if (out_is_stick) *out_is_stick = 0;
        if (out_index)    *out_index    = best;
        return 1;
    }
    /* 2. Sticks: hit within base circle (slightly forgiving 1.1x slop for easy selection) */
    int   best_stick = -1;
    float best_sdist = 0.0f;
    for (int i = 0; i < TC_MAX_STICKS; ++i) {
        const tc_stick_cfg_t* s = &ctx->eff.sticks[i];
        if (!s->enabled) {
            continue;
        }
        float d = tc_ss_distance(ctx, x, y, s->center[0], s->center[1]);
        if (d <= s->radius * 1.10f) {
            float score = d / s->radius;
            if (best_stick < 0 || score < best_sdist) {
                best_stick = i;
                best_sdist = score;
            }
        }
    }
    if (best_stick >= 0) {
        if (out_is_stick) *out_is_stick = 1;
        if (out_index)    *out_index    = best_stick;
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------------------------------ */
/* Pointer handling                                                                            */
/* ------------------------------------------------------------------------------------------ */

static int tc_find_slot(const tc_ctx_t* ctx, int64_t id) {
    for (int i = 0; i < TC_MAX_POINTERS; ++i) {
        if (ctx->pointers[i].used && ctx->pointers[i].id == id) {
            return i;
        }
    }
    return -1;
}

static float tc_stick_full(const tc_stick_cfg_t* cfg) {
    return cfg->radius * cfg->outer;
}

/* Effective knob offset from the anchor (ss units, +y up, unclamped). */
static void tc_stick_offset(const tc_ctx_t* ctx, int si, float* kx, float* ky) {
    const tc_stick_cfg_t*   cfg    = &ctx->eff.sticks[si];
    const tc_stick_state_t* st     = &ctx->sticks[si];
    const int               active = st->slot >= 0;
    *kx = active ? st->raw[0] : 0.0f;
    if (cfg->y_non_centering) {
        float rf = tc_stick_full(cfg);
        float yv = active ? tc_clampf((st->raw[1] + st->y_grab) / rf, -1.0f, 1.0f) : st->y_value;
        *ky      = yv * rf;
    } else {
        *ky = active ? st->raw[1] : 0.0f;
    }
}

/* Outer-ring latch with distance and direction exit hysteresis. */
static void tc_stick_ring_step(tc_ctx_t* ctx, int si) {
    const tc_stick_cfg_t* cfg = &ctx->eff.sticks[si];
    tc_stick_state_t*     st  = &ctx->sticks[si];
    if (!cfg->enabled || st->slot < 0) {
        st->ring_latched = 0;
        return;
    }
    float kx, ky;
    tc_stick_offset(ctx, si, &kx, &ky);
    float d   = tc_len2(kx, ky);
    float def = d / cfg->radius;
    float dir = d > 1e-6f ? ky / d : 0.0f;
    if (cfg->ring_threshold > 0.0f) {
        if (!st->ring_latched) {
            st->ring_latched = def >= cfg->ring_threshold && dir >= cfg->ring_min_y;
        } else if (def < cfg->ring_threshold * TC_RING_EXIT_FRAC || dir < cfg->ring_min_y - TC_RING_DIR_HYST) {
            st->ring_latched = 0;
        }
    } else {
        st->ring_latched = 0;
    }
}

static void tc_stick_set_raw(tc_ctx_t* ctx, int si, float x, float y) {
    const tc_stick_cfg_t* cfg = &ctx->eff.sticks[si];
    tc_stick_state_t*     st  = &ctx->sticks[si];
    st->raw[0]                = (x - st->anchor[0]) * ctx->sx;
    st->raw[1]                = -(y - st->anchor[1]) * ctx->sy;
    if (cfg->y_non_centering) {
        /* Ratchet the grab offset so over-travel past +-1 never leaves dead slack */
        float rf  = tc_stick_full(cfg);
        float eff = st->raw[1] + st->y_grab;
        if (eff > rf) {
            st->y_grab = rf - st->raw[1];
        } else if (eff < -rf) {
            st->y_grab = -rf - st->raw[1];
        }
    }
    tc_stick_ring_step(ctx, si);
}

static void tc_stick_down(tc_ctx_t* ctx, int si, int slot, float x, float y) {
    const tc_stick_cfg_t* cfg = &ctx->eff.sticks[si];
    tc_stick_state_t*     st  = &ctx->sticks[si];
    float                 rf  = tc_stick_full(cfg);

    st->slot = slot;
    if (cfg->mode == TC_STICK_FIXED) {
        st->anchor[0] = cfg->center[0];
        st->anchor[1] = cfg->center[1];
    } else {
        /* The base always spawns so the knob sits exactly under the finger (zero output on
         * touch-down, even at screen edges); near edges the base ring may overhang the screen.
         * Clamping the base inward would offset it from the finger and spike the output. */
        st->anchor[0] = x;
        st->anchor[1] = cfg->y_non_centering ? y + st->y_value * rf / ctx->sy : y;
    }
    st->y_grab       = 0.0f;
    st->ring_latched = 0;
    tc_stick_set_raw(ctx, si, x, y);
    st->y_grab = cfg->y_non_centering ? (st->y_value * rf - st->raw[1]) : 0.0f;
    tc_stick_ring_step(ctx, si);
}

static void tc_stick_release(tc_ctx_t* ctx, int si) {
    const tc_stick_cfg_t* cfg = &ctx->eff.sticks[si];
    tc_stick_state_t*     st  = &ctx->sticks[si];
    if (cfg->y_non_centering && st->slot >= 0) {
        st->y_value = tc_clampf((st->raw[1] + st->y_grab) / tc_stick_full(cfg), -1.0f, 1.0f);
    }
    st->slot         = -1;
    st->ring_latched = 0;
    st->raw[0]       = 0.0f;
    st->raw[1]       = 0.0f;
    st->y_grab       = 0.0f;
    st->anchor[0]    = cfg->center[0];
    st->anchor[1]    = cfg->center[1];
}

static void tc_button_press(tc_ctx_t* ctx, int bi) {
    const tc_button_cfg_t* b = &ctx->eff.buttons[bi];
    if (ctx->button_touches[bi]++ > 0) {
        return;
    }
    if (tc_action_valid(b->action)) {
        tc_action_state_t* a = &ctx->actions[b->action];
        if (b->behavior == TC_BEHAVIOR_TOGGLE) {
            a->toggle_latch ^= 1;
        } else if (b->behavior == TC_BEHAVIOR_MOMENTARY && a->hold_count++ == 0) {
            /* Only the action's first holder is a press: a tap on a second button sharing the
             * action while the first is held must not emit a spurious just_pressed. */
            a->tap_pending = 1;
            a->press_events++;
        }
        /* TC_BEHAVIOR_RELEASE arms while touched and fires only on clean release */
    }
    if (tc_action_valid(b->secondary_action) && b->secondary_action != b->action) {
        tc_action_state_t* sa = &ctx->actions[b->secondary_action];
        if (sa->hold_count++ == 0) {
            sa->tap_pending = 1;
            sa->press_events++;
        }
    }
}

static void tc_button_release(tc_ctx_t* ctx, int bi, int canceled) {
    const tc_button_cfg_t* b = &ctx->eff.buttons[bi];
    if (ctx->button_touches[bi] <= 0) {
        ctx->button_touches[bi] = 0;
        return;
    }
    if (--ctx->button_touches[bi] > 0) {
        return;
    }
    if (tc_action_valid(b->action)) {
        tc_action_state_t* a = &ctx->actions[b->action];
        if (b->behavior == TC_BEHAVIOR_MOMENTARY && a->hold_count > 0 && --a->hold_count == 0) {
            a->release_events++;
        } else if (b->behavior == TC_BEHAVIOR_RELEASE && !canceled) {
            a->tap_pending = 1;
            a->press_events++;
            a->release_events++;
        }
    }
    if (tc_action_valid(b->secondary_action) && b->secondary_action != b->action) {
        tc_action_state_t* sa = &ctx->actions[b->secondary_action];
        if (sa->hold_count > 0 && --sa->hold_count == 0) {
            sa->release_events++;
        }
    }
}

static void tc_release_slot(tc_ctx_t* ctx, int slot, int canceled) {
    tc_pointer_t* p = &ctx->pointers[slot];
    if (!p->used) {
        return;
    }
    switch (p->claim) {
    case TC_CLAIM_STICK:
        if (p->index >= 0 && p->index < TC_MAX_STICKS && ctx->sticks[p->index].slot == slot) {
            tc_stick_release(ctx, p->index);
        }
        break;
    case TC_CLAIM_BUTTON:
        if (p->index >= 0 && p->index < TC_MAX_BUTTONS) {
            tc_button_release(ctx, p->index, canceled);
        }
        break;
    case TC_CLAIM_LOOK:
        if (ctx->look_slot == slot) {
            ctx->look_slot = -1;
        }
        break;
    case TC_CLAIM_NONE:
    default:
        break;
    }
    memset(p, 0, sizeof(*p));
    p->index = -1;
}

/* ------------------------------------------------------------------------------------------ */
/* Look acceleration & edge-turn helpers                                                       */
/* ------------------------------------------------------------------------------------------ */

/* Depth (0..1) of normalized x into the look region's left / right edge-turn zone, ramping
 * from 0 at the zone's inner boundary to 1 at (or past) the region edge. 0 outside both. */
static float tc_look_edge_depth(const tc_ctx_t* ctx, float x, int* out_dir) {
    const tc_look_cfg_t* lk  = &ctx->eff.look;
    const float          w   = lk->edge_width;
    const float          dl  = (x - lk->region.x0) * ctx->sx; /* ss distance to the left edge */
    const float          dr  = (lk->region.x1 - x) * ctx->sx;
    int                  dir = 0;
    float                d   = w;
    if (dl < w && dl <= dr) {
        dir = -1;
        d   = dl;
    } else if (dr < w) {
        dir = 1;
        d   = dr;
    }
    if (out_dir) {
        *out_dir = dir;
    }
    if (dir == 0 || !(w > 0.0f)) {
        return 0.0f;
    }
    return tc_clampf(1.0f - d / w, 0.0f, 1.0f);
}

/* Shared acceleration curve parameters (tc_look_accel.h) from the look config */
static tc_accel_params_t tc_look_accel_params(const tc_look_cfg_t* lk) {
    tc_accel_params_t p;
    p.accel     = lk->accel;
    p.accel_max = lk->accel_max;
    p.threshold = lk->accel_threshold;
    p.exponent  = lk->accel_exponent;
    p.y_scale   = lk->accel_y_scale;
    p.speed_tau = lk->accel_speed_tau;
    return p;
}

static tc_claim_t tc_claim_new(tc_ctx_t* ctx, int slot, float x, float y) {
    tc_pointer_t* p = &ctx->pointers[slot];

    /* 1. Buttons: most-inside hit wins on overlap */
    int   best       = -1;
    float best_score = 0.0f;
    for (int i = 0; i < ctx->eff.num_buttons; ++i) {
        const tc_button_cfg_t* b = &ctx->eff.buttons[i];
        if (!b->enabled) {
            continue;
        }
        float sd = tc_button_sdf(ctx, b, x, y);
        if (sd > 0.0f) {
            continue;
        }
        float score = sd / (b->radius * b->hit_scale);
        if (best < 0 || score < best_score) {
            best       = i;
            best_score = score;
        }
    }
    if (best >= 0) {
        p->claim = TC_CLAIM_BUTTON;
        p->index = best;
        tc_button_press(ctx, best);
        return TC_CLAIM_BUTTON;
    }

    /* 2. Sticks */
    for (int i = 0; i < TC_MAX_STICKS; ++i) {
        const tc_stick_cfg_t* s = &ctx->eff.sticks[i];
        if (!s->enabled || ctx->sticks[i].slot >= 0 || !tc_rect_contains(&s->region, x, y)) {
            continue;
        }
        p->claim = TC_CLAIM_STICK;
        p->index = i;
        tc_stick_down(ctx, i, slot, x, y);
        return TC_CLAIM_STICK;
    }

    /* 3. Look pad */
    const tc_look_cfg_t* lk = &ctx->eff.look;
    if (lk->enabled && ctx->look_slot < 0 && tc_rect_contains(&lk->region, x, y)) {
        p->claim             = TC_CLAIM_LOOK;
        p->index             = -1;
        ctx->look_slot       = slot;
        ctx->look_edge_armed = tc_look_edge_depth(ctx, x, NULL) <= 0.0f;
        return TC_CLAIM_LOOK;
    }

    /* Unclaimed: free the slot immediately so UI-handled touches can never leak slots */
    memset(p, 0, sizeof(*p));
    p->index = -1;
    return TC_CLAIM_NONE;
}

static void tc_pointer_move(tc_ctx_t* ctx, int slot, float x, float y) {
    tc_pointer_t* p  = &ctx->pointers[slot];
    float         dx = (x - p->x) * ctx->sx;
    float         dy = -(y - p->y) * ctx->sy;
    p->x             = x;
    p->y             = y;

    switch (p->claim) {
    case TC_CLAIM_STICK:
        if (p->index >= 0 && p->index < TC_MAX_STICKS && ctx->sticks[p->index].slot == slot) {
            tc_stick_set_raw(ctx, p->index, x, y);
        }
        break;
    case TC_CLAIM_BUTTON:
        /* Drag-to-aim yields to a dedicated look finger so two fingers never fight */
        if (p->index >= 0 && p->index < ctx->eff.num_buttons && ctx->eff.buttons[p->index].enabled &&
            ctx->eff.buttons[p->index].drag_look && ctx->look_slot < 0) {
            float k = ctx->eff.buttons[p->index].drag_scale;
            ctx->look_acc[0] += dx * k;
            ctx->look_acc[1] += dy * k;
        }
        break;
    case TC_CLAIM_LOOK:
        if (ctx->look_slot == slot && ctx->eff.look.enabled) {
            ctx->look_acc[0] += dx;
            ctx->look_acc[1] += dy;
            if (tc_look_edge_depth(ctx, x, NULL) <= 0.0f) {
                ctx->look_edge_armed = 1;
            }
        }
        break;
    case TC_CLAIM_NONE:
    default:
        break;
    }
}

tc_claim_t tc_touch(tc_ctx_t* ctx, tc_touch_phase_t phase, int64_t id, float x, float y) {
    if (!ctx) {
        return TC_CLAIM_NONE;
    }
    int finite = isfinite(x) && isfinite(y);
    x          = tc_clampf(x, 0.0f, 1.0f);
    y          = tc_clampf(y, 0.0f, 1.0f);
    int slot   = tc_find_slot(ctx, id);

    switch (phase) {
    case TC_TOUCH_DOWN: {
        if (slot >= 0) {
            tc_release_slot(ctx, slot, 1); /* Duplicate DOWN (missed UP): restart cleanly */
        }
        if (!finite) {
            return TC_CLAIM_NONE;
        }
        slot = -1;
        for (int i = 0; i < TC_MAX_POINTERS; ++i) {
            if (!ctx->pointers[i].used) {
                slot = i;
                break;
            }
        }
        if (slot < 0) {
            return TC_CLAIM_NONE;
        }
        tc_pointer_t* p = &ctx->pointers[slot];
        p->used         = 1;
        p->id           = id;
        p->x            = x;
        p->y            = y;
        return tc_claim_new(ctx, slot, x, y);
    }
    case TC_TOUCH_MOVE: {
        if (slot < 0 || !finite) {
            return slot < 0 ? TC_CLAIM_NONE : ctx->pointers[slot].claim;
        }
        tc_pointer_move(ctx, slot, x, y);
        return ctx->pointers[slot].claim;
    }
    case TC_TOUCH_UP:
    case TC_TOUCH_CANCEL: {
        if (slot < 0) {
            return TC_CLAIM_NONE;
        }
        tc_claim_t claim = ctx->pointers[slot].claim;
        if (phase == TC_TOUCH_UP && finite) {
            tc_pointer_move(ctx, slot, x, y);
        }
        tc_release_slot(ctx, slot, phase == TC_TOUCH_UP ? 0 : 1);
        return claim;
    }
    default:
        return TC_CLAIM_NONE;
    }
}

void tc_reset_all(tc_ctx_t* ctx) {
    if (!ctx) {
        return;
    }
    for (int i = 0; i < TC_MAX_POINTERS; ++i) {
        if (ctx->pointers[i].used) {
            tc_release_slot(ctx, i, 1);
        }
    }
    for (int i = 0; i < TC_MAX_STICKS; ++i) {
        if (ctx->sticks[i].slot >= 0) {
            tc_stick_release(ctx, i);
        }
    }
    for (int i = 0; i < TC_MAX_BUTTONS; ++i) {
        ctx->button_touches[i] = 0;
    }
    for (int a = 0; a < TC_ACTION_COUNT; ++a) {
        ctx->actions[a].tap_pending  = 0; /* No phantom press after resume */
        ctx->actions[a].press_events = 0;
        ctx->actions[a].hold_count   = 0;
    }
    ctx->look_slot      = -1;
    ctx->look_acc[0]    = 0.0f;
    ctx->look_acc[1]    = 0.0f;
    ctx->look_smooth[0] = 0.0f;
    ctx->look_smooth[1] = 0.0f;
    ctx->look_speed     = 0.0f;
    ctx->look_edge_armed = 0;
}

void tc_reset_latched(tc_ctx_t* ctx) {
    if (!ctx) {
        return;
    }
    for (int a = 0; a < TC_ACTION_COUNT; ++a) {
        ctx->actions[a].toggle_latch = 0;
    }
    for (int i = 0; i < TC_MAX_STICKS; ++i) {
        const tc_stick_cfg_t* cfg = &ctx->eff.sticks[i];
        tc_stick_state_t*     st  = &ctx->sticks[i];
        st->y_value               = cfg->y_non_centering ? cfg->y_rest : 0.0f;
        if (st->slot >= 0 && cfg->y_non_centering) {
            st->y_grab = st->y_value * tc_stick_full(cfg) - st->raw[1];
            tc_stick_ring_step(ctx, i);
        }
    }
}

/* ------------------------------------------------------------------------------------------ */
/* Evaluation                                                                                  */
/* ------------------------------------------------------------------------------------------ */

static float tc_shape_axis(float mag, float deadzone, float curve) {
    float n = tc_clampf((mag - deadzone) / (1.0f - deadzone), 0.0f, 1.0f);
    if (curve != 1.0f && n > 0.0f) {
        n = powf(n, curve);
    }
    return n;
}

static void tc_stick_eval(const tc_ctx_t* ctx, int si, tc_stick_out_t* o) {
    const tc_stick_cfg_t*   cfg = &ctx->eff.sticks[si];
    const tc_stick_state_t* st  = &ctx->sticks[si];
    memset(o, 0, sizeof(*o));
    o->anchor[0] = st->anchor[0];
    o->anchor[1] = st->anchor[1];
    o->knob[0]   = st->anchor[0];
    o->knob[1]   = st->anchor[1];
    if (!cfg->enabled) {
        return;
    }

    const float r      = cfg->radius;
    const float rf     = tc_stick_full(cfg);
    const int   active = st->slot >= 0;
    float       vx     = active ? st->raw[0] : 0.0f;
    float       vy     = active ? st->raw[1] : 0.0f;
    float       kx, ky;

    o->active = active;
    if (cfg->y_non_centering) {
        float yv = active ? tc_clampf((vy + st->y_grab) / rf, -1.0f, 1.0f) : st->y_value;
        float ax = tc_clampf(fabsf(vx) / rf, 0.0f, 1.0f);
        float sx = tc_shape_axis(ax, cfg->deadzone, cfg->curve);
        o->x     = vx < 0.0f ? -sx : sx;
        o->y     = yv;
        kx       = vx;
        ky       = yv * rf;
    } else {
        float dist = tc_len2(vx, vy);
        float n    = tc_shape_axis(tc_clampf(dist / rf, 0.0f, 1.0f), cfg->deadzone, cfg->curve);
        if (dist > 1e-6f) {
            o->x = vx / dist * n;
            o->y = vy / dist * n;
        }
        kx = vx;
        ky = vy;
    }

    float kd      = tc_len2(kx, ky);
    o->deflection = kd / r;
    o->in_ring    = active && st->ring_latched;
    if (kd > r) {
        kx *= r / kd;
        ky *= r / kd;
    }
    o->knob[0] = st->anchor[0] + kx / ctx->sx;
    o->knob[1] = st->anchor[1] - ky / ctx->sy;
}

const tc_output_t* tc_update(tc_ctx_t* ctx, float dt_sec) {
    if (!ctx) {
        return NULL;
    }
    tc_output_t* out = &ctx->out;
    for (int i = 0; i < TC_MAX_STICKS; ++i) {
        tc_stick_eval(ctx, i, &out->stick[i]);
    }

    int pointers = 0;
    int dragging = 0;
    for (int i = 0; i < TC_MAX_POINTERS; ++i) {
        const tc_pointer_t* p = &ctx->pointers[i];
        if (!p->used) {
            continue;
        }
        pointers++;
        if (p->claim == TC_CLAIM_BUTTON && p->index >= 0 && p->index < ctx->eff.num_buttons &&
            ctx->eff.buttons[p->index].enabled && ctx->eff.buttons[p->index].drag_look) {
            dragging = 1;
        }
    }
    out->active_pointers = pointers;
    out->look_active     = (ctx->look_slot >= 0 && ctx->eff.look.enabled) || dragging;

    memset(out->just_pressed, 0, sizeof(out->just_pressed));
    memset(out->just_released, 0, sizeof(out->just_released));
    memset(out->armed, 0, sizeof(out->armed));
    for (int i = 0; i < ctx->eff.num_buttons; ++i) {
        const tc_button_cfg_t* b = &ctx->eff.buttons[i];
        if (b->enabled && b->behavior == TC_BEHAVIOR_RELEASE && ctx->button_touches[i] > 0 &&
            tc_action_valid(b->action)) {
            out->armed[b->action] = 1;
        }
    }
    out->look_dx   = 0.0f;
    out->look_dy   = 0.0f;
    out->look_gain = 1.0f;
    out->look_edge = 0;
    if (!out->look_active) {
        ctx->look_speed = 0.0f; /* Every new aiming gesture starts from rest */
    }
    out->look_speed = ctx->look_speed;

    if (!isfinite(dt_sec) || dt_sec <= 0.0f) {
        return out; /* Paused: keep accumulators, latches, and held states */
    }

    /* Look */
    const tc_look_cfg_t* lk = &ctx->eff.look;
    float rx = tc_finite_or(ctx->look_acc[0], 0.0f);
    float ry = tc_finite_or(ctx->look_acc[1], 0.0f);
    ctx->look_acc[0] = 0.0f;
    ctx->look_acc[1] = 0.0f;
    /* Acceleration (tc_look_accel.h): Simpson-averaged gain over the frame keeps total turn nearly
     * identical at 30 / 60 / 144 Hz and when touch events arrive slower than frames. */
    const tc_accel_params_t ap = tc_look_accel_params(lk);
    float                   mult_y = 1.0f;
    const float mult = tc_accel_step(&ap, &ctx->look_speed, tc_len2(rx, ry), dt_sec, &mult_y);
    float ox = rx * lk->sens_x * mult;
    float oy = ry * lk->sens_y * mult_y * (lk->invert_y ? -1.0f : 1.0f);
    out->look_speed = ctx->look_speed;
    out->look_gain  = mult;

    /* Edge-turn assist: constant-rate yaw (not scaled by sens / accel) while held at an edge */
    if (lk->enabled && lk->edge_turn && lk->edge_rate > 0.0f && ctx->look_edge_armed && ctx->look_slot >= 0 &&
        ctx->look_slot < TC_MAX_POINTERS && ctx->pointers[ctx->look_slot].used) {
        int   dir   = 0;
        float depth = tc_look_edge_depth(ctx, ctx->pointers[ctx->look_slot].x, &dir);
        if (depth > 0.0f && dir != 0) {
            ox += (float)dir * lk->edge_rate * depth * dt_sec;
            out->look_edge = dir;
        }
    }
    /* Delta reservoir smoothing: total travel is conserved exactly under any dt sequence */
    float d[2] = {ox, oy};
    tc_smooth_release(ctx->look_smooth, lk->smoothing, dt_sec, d);
    ox = d[0];
    oy = d[1];
    out->look_dx = ox;
    out->look_dy = oy;

    /* Actions */
    unsigned char src[TC_ACTION_COUNT];
    memset(src, 0, sizeof(src));
    for (int i = 0; i < ctx->eff.num_buttons; ++i) {
        const tc_button_cfg_t* b = &ctx->eff.buttons[i];
        if (b->enabled && ctx->button_touches[i] > 0) {
            if (b->behavior == TC_BEHAVIOR_MOMENTARY && tc_action_valid(b->action)) {
                src[b->action] = 1;
            }
            if (tc_action_valid(b->secondary_action) && b->secondary_action != b->action) {
                src[b->secondary_action] = 1;
            }
        }
    }
    for (int i = 0; i < TC_MAX_STICKS; ++i) {
        tc_action_t ra = ctx->eff.sticks[i].ring_action;
        if (out->stick[i].in_ring && tc_action_valid(ra)) {
            src[ra] = 1;
        }
    }
    for (int a = 0; a < TC_ACTION_COUNT; ++a) {
        tc_action_state_t* as = &ctx->actions[a];
        int held = src[a] || as->tap_pending || as->toggle_latch;
        int pressed  = held && !as->prev_held;
        int repress  = held && as->prev_held && as->press_events > 0 && as->release_events > 0;
        out->held[a]          = (unsigned char)(held ? 1 : 0);
        out->just_pressed[a]  = (unsigned char)((pressed || repress) ? 1 : 0);
        out->just_released[a] = (unsigned char)((!held && as->prev_held) ? 1 : 0);
        as->prev_held         = held;
        as->tap_pending       = 0;
        as->press_events      = 0;
        as->release_events    = 0;
    }
    out->held[TC_ACTION_NONE]          = 0;
    out->just_pressed[TC_ACTION_NONE]  = 0;
    out->just_released[TC_ACTION_NONE] = 0;
    return out;
}

int tc_action_held(const tc_ctx_t* ctx, tc_action_t action) {
    return (ctx && tc_action_valid(action)) ? ctx->out.held[action] : 0;
}

int tc_action_pressed(const tc_ctx_t* ctx, tc_action_t action) {
    return (ctx && tc_action_valid(action)) ? ctx->out.just_pressed[action] : 0;
}

int tc_action_released(const tc_ctx_t* ctx, tc_action_t action) {
    return (ctx && tc_action_valid(action)) ? ctx->out.just_released[action] : 0;
}

int tc_action_armed(const tc_ctx_t* ctx, tc_action_t action) {
    return (ctx && tc_action_valid(action)) ? ctx->out.armed[action] : 0;
}

void tc_action_set_toggle(tc_ctx_t* ctx, tc_action_t action, int latched) {
    if (!ctx || !tc_action_valid(action)) {
        return;
    }
    ctx->actions[action].toggle_latch = latched ? 1 : 0;
}

int tc_action_get_toggle(const tc_ctx_t* ctx, tc_action_t action) {
    return (ctx && tc_action_valid(action)) ? (ctx->actions[action].toggle_latch ? 1 : 0) : 0;
}

int tc_set_action_behavior(tc_ctx_t* ctx, tc_action_t action, tc_behavior_t behavior) {
    if (!ctx || !tc_action_valid(action)) {
        return 0;
    }
    tc_behavior_t nb = tc_sanitize_behavior(behavior);
    int updated = 0;
    for (int i = 0; i < ctx->layout.num_buttons && i < TC_MAX_BUTTONS; ++i) {
        if (ctx->layout.buttons[i].action == action) {
            ctx->layout.buttons[i].behavior = nb;
            updated++;
        }
    }
    if (nb != TC_BEHAVIOR_TOGGLE) {
        ctx->actions[action].toggle_latch = 0;
    }
    if (updated > 0) {
        tc_rebuild(ctx);
    }
    return updated;
}

int tc_set_action_enabled(tc_ctx_t* ctx, tc_action_t action, int enabled) {
    if (!ctx || !tc_action_valid(action)) {
        return 0;
    }
    int en      = enabled ? 1 : 0;
    int updated = 0;
    for (int i = 0; i < ctx->layout.num_buttons && i < TC_MAX_BUTTONS; ++i) {
        if (ctx->layout.buttons[i].action == action) {
            if (ctx->layout.buttons[i].enabled != en) {
                ctx->layout.buttons[i].enabled = en;
                updated++;
            }
        }
    }
    if (updated > 0) {
        tc_rebuild(ctx);
    }
    return updated;
}

int tc_cancel_action(tc_ctx_t* ctx, tc_action_t action) {
    if (!ctx || !tc_action_valid(action)) {
        return 0;
    }
    int canceled = 0;
    for (int i = 0; i < TC_MAX_POINTERS; ++i) {
        const tc_pointer_t* p = &ctx->pointers[i];
        if (!p->used || p->claim != TC_CLAIM_BUTTON) {
            continue;
        }
        if (p->index >= 0 && p->index < ctx->eff.num_buttons && ctx->eff.buttons[p->index].action == action) {
            tc_release_slot(ctx, i, 1);
            canceled++;
        }
    }
    ctx->actions[action].tap_pending  = 0;
    ctx->actions[action].press_events = 0;
    ctx->out.armed[action]            = 0;
    return canceled;
}

/* ------------------------------------------------------------------------------------------ */
/* Draw list                                                                                   */
/* ------------------------------------------------------------------------------------------ */

static tc_draw_item_t* tc_draw_push(const tc_ctx_t* ctx, tc_draw_list_t* l, tc_draw_kind_t kind,
                                    tc_shape_t shape, float x, float y, float half_w_ss,
                                    float half_h_ss, float corner_ss, float alpha) {
    if (l->count >= TC_MAX_DRAW_ITEMS) {
        return NULL;
    }
    tc_draw_item_t* it = &l->items[l->count++];
    memset(it, 0, sizeof(*it));
    float m      = ctx->screen_w < ctx->screen_h ? ctx->screen_w : ctx->screen_h;
    it->kind     = kind;
    it->shape    = shape;
    it->index    = -1;
    it->x        = x;
    it->y        = y;
    it->rx       = half_w_ss / ctx->sx;
    it->ry       = half_h_ss / ctx->sy;
    it->corner_x = shape == TC_SHAPE_RRECT ? corner_ss / ctx->sx : 0.0f;
    it->corner_y = shape == TC_SHAPE_RRECT ? corner_ss / ctx->sy : 0.0f;
    it->px       = x * ctx->screen_w;
    it->py       = y * ctx->screen_h;
    it->prx      = half_w_ss * m;
    it->pry      = half_h_ss * m;
    it->pcorner  = shape == TC_SHAPE_RRECT ? corner_ss * m : it->prx;
    it->alpha    = tc_clampf(alpha * ctx->settings.opacity, 0.0f, 1.0f);
    return it;
}

int tc_build_draw_list(const tc_ctx_t* ctx, tc_draw_list_t* out_list) {
    if (!out_list) {
        return 0;
    }
    out_list->count = 0;
    if (!ctx) {
        return 0;
    }

    for (int i = 0; i < TC_MAX_STICKS; ++i) {
        const tc_stick_cfg_t* cfg = &ctx->eff.sticks[i];
        if (!cfg->enabled) {
            continue;
        }
        tc_stick_out_t so;
        tc_stick_eval(ctx, i, &so);
        float r        = cfg->radius;
        float ov_alpha = tc_clampf(tc_finite_or(ctx->overrides.sticks[i].opacity, 1.0f),
                                   TC_OVERRIDE_OPACITY_MIN, TC_OVERRIDE_OPACITY_MAX);

        tc_draw_item_t* it = tc_draw_push(ctx, out_list, TC_DRAW_STICK_BASE, TC_SHAPE_CIRCLE, so.anchor[0],
                                          so.anchor[1], r, r, 0.0f,
                                          (so.active ? TC_ALPHA_BASE_ACT : TC_ALPHA_BASE_IDLE) * ov_alpha);
        if (it) {
            it->index  = i;
            it->active = so.active;
        }
        if (cfg->ring_threshold > 0.0f) {
            float rr = r * cfg->ring_threshold;
            it = tc_draw_push(ctx, out_list, TC_DRAW_STICK_RING, TC_SHAPE_CIRCLE, so.anchor[0], so.anchor[1], rr,
                              rr, 0.0f, (so.in_ring ? TC_ALPHA_ACTIVE : TC_ALPHA_BASE_IDLE) * ov_alpha);
            if (it) {
                it->index  = i;
                it->action = cfg->ring_action;
                it->active = so.in_ring; /* No label: it would sit dead-center over the knob */
            }
        }
        float kr = r * TC_KNOB_RADIUS_FRAC;
        it = tc_draw_push(ctx, out_list, TC_DRAW_STICK_KNOB, TC_SHAPE_CIRCLE, so.knob[0], so.knob[1], kr, kr, 0.0f,
                          (so.active ? TC_ALPHA_ACTIVE : TC_ALPHA_IDLE) * ov_alpha);
        if (it) {
            it->index  = i;
            it->active = so.active;
        }
    }

    for (int i = 0; i < ctx->eff.num_buttons; ++i) {
        const tc_button_cfg_t* b = &ctx->eff.buttons[i];
        if (!b->enabled) {
            continue;
        }
        int active = ctx->button_touches[i] > 0;
        int armed  = (b->behavior == TC_BEHAVIOR_RELEASE && ctx->button_touches[i] > 0) ? 1 : 0;
        if (b->behavior == TC_BEHAVIOR_TOGGLE && tc_action_valid(b->action) && ctx->actions[b->action].toggle_latch) {
            active = 1;
        }
        float ov_alpha = tc_clampf(tc_finite_or(ctx->overrides.buttons[i].opacity, 1.0f),
                                   TC_OVERRIDE_OPACITY_MIN, TC_OVERRIDE_OPACITY_MAX);
        float hw = b->shape == TC_SHAPE_RRECT ? b->half_w : b->radius;
        tc_draw_item_t* it = tc_draw_push(ctx, out_list, TC_DRAW_BUTTON, b->shape, b->pos[0], b->pos[1], hw,
                                          b->radius, b->corner, (active ? TC_ALPHA_ACTIVE : TC_ALPHA_IDLE) * ov_alpha);
        if (it) {
            it->index  = i;
            it->action = b->action;
            it->active = active;
            it->armed  = armed;
            tc_copy_label(it->label, b->label[0] ? b->label : tc_action_name(b->action));
        }
    }

    if (ctx->look_slot >= 0 && ctx->look_slot < TC_MAX_POINTERS && ctx->pointers[ctx->look_slot].used) {
        const tc_pointer_t* p  = &ctx->pointers[ctx->look_slot];
        tc_draw_item_t*     it = tc_draw_push(ctx, out_list, TC_DRAW_TOUCH, TC_SHAPE_CIRCLE, p->x, p->y,
                                              TC_TOUCH_MARK_SS, TC_TOUCH_MARK_SS, 0.0f, TC_ALPHA_BASE_ACT);
        if (it) {
            it->active = 1;
        }
    }
    return out_list->count;
}
