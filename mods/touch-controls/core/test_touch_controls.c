/*
 * test_touch_controls.c - Standalone pure-C11 unit tests for touch_controls.
 */

#include "touch_controls.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));  \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

#define DT (1.0f / 60.0f)

/* 20:9 landscape phone: 1 normalized x unit = 2.222 ss units */
#define SCR_W 2400.0f
#define SCR_H 1080.0f

static int approx(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

static float sx_of(const tc_ctx_t* ctx) {
    return ctx->sx;
}

static void phone_ctx(tc_ctx_t* ctx, tc_preset_t preset) {
    tc_init(ctx, preset);
    tc_set_screen(ctx, SCR_W, SCR_H);
}

static int find_btn(const tc_ctx_t* ctx, tc_action_t a) {
    return tc_layout_find_button(&ctx->eff, a);
}

static void test_multitouch_isolation(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    const float sx = sx_of(&ctx);

    int fire = find_btn(&ctx, TC_ACTION_FIRE);
    int jump = find_btn(&ctx, TC_ACTION_JUMP);
    CHECK(fire >= 0 && jump >= 0, "Two-thumb preset has Fire and Jump");
    const float* fp = ctx.eff.buttons[fire].pos;
    const float* jp = ctx.eff.buttons[jump].pos;

    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 101, 0.20f, 0.70f) == TC_CLAIM_STICK, "Finger 1 claims move stick");
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 202, 0.60f, 0.30f) == TC_CLAIM_LOOK, "Finger 2 claims look pad");
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 303, fp[0], fp[1]) == TC_CLAIM_BUTTON, "Finger 3 claims Fire");
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 404, jp[0], jp[1]) == TC_CLAIM_BUTTON, "Finger 4 claims Jump");
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 505, 0.62f, 0.32f) == TC_CLAIM_NONE,
          "Second finger on an occupied look pad is not consumed");

    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->active_pointers == 4, "Four tracked pointers (unclaimed finger occupies no slot)");
    CHECK(o->held[TC_ACTION_FIRE] && o->held[TC_ACTION_JUMP], "Fire and Jump held simultaneously");
    CHECK(o->stick[0].active && approx(o->stick[0].x, 0.0f, 1e-5f), "Floating stick spawns centered");
    CHECK(approx(o->look_dx, 0.0f, 1e-6f), "No look before movement");

    /* Move the stick finger right, look finger left: outputs must not bleed */
    tc_touch(&ctx, TC_TOUCH_MOVE, 101, 0.20f + 0.16f / sx, 0.70f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 202, 0.60f - 0.05f / sx, 0.30f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 404, jp[0] + 0.02f / sx, jp[1]); /* Jump is not drag-to-aim */
    tc_touch(&ctx, TC_TOUCH_MOVE, 505, 0.9f, 0.9f);                 /* Unclaimed finger ignored */
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].x, 1.0f, 1e-4f) && approx(o->stick[0].y, 0.0f, 1e-4f), "Stick full right");
    CHECK(approx(o->look_dx, -0.05f * ctx.eff.look.sens_x, 1e-4f), "Look delta only from look finger");
    CHECK(approx(o->look_dy, 0.0f, 1e-5f), "No vertical look");
    CHECK(!o->stick[1].active, "Unused stick inactive");

    /* Lift look finger: stick still held, look stops */
    tc_touch(&ctx, TC_TOUCH_UP, 202, 0.60f - 0.05f / sx, 0.30f);
    o = tc_update(&ctx, DT);
    CHECK(o->stick[0].active && approx(o->stick[0].x, 1.0f, 1e-4f), "Stick unaffected by look finger lift");
    CHECK(o->look_active, "Look still active through Fire drag finger");
    CHECK(o->held[TC_ACTION_FIRE] && o->held[TC_ACTION_JUMP], "Buttons unaffected by look finger lift");

    tc_touch(&ctx, TC_TOUCH_UP, 101, 0.0f, 0.0f);
    o = tc_update(&ctx, DT);
    CHECK(!o->stick[0].active && approx(o->stick[0].x, 0.0f, 1e-6f), "Stick recenters on release");
}

static void test_stick_math(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    const float sx = sx_of(&ctx);
    const tc_stick_cfg_t* s = &ctx.eff.sticks[0];
    CHECK(s->mode == TC_STICK_FLOATING && approx(s->radius, 0.16f, 1e-6f), "Floating 0.16 move stick");

    /* Floating: anchor under finger */
    tc_touch(&ctx, TC_TOUCH_DOWN, 1, 0.30f, 0.60f);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].anchor[0], 0.30f, 1e-6f) && approx(o->stick[0].anchor[1], 0.60f, 1e-6f),
          "Floating anchor spawns under finger");

    /* Deadzone */
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, 0.30f + 0.01f / sx, 0.60f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].x, 0.0f, 1e-6f), "Inside radial deadzone gives zero");

    /* Half deflection with deadzone remap */
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, 0.30f + 0.08f / sx, 0.60f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].x, (0.5f - 0.08f) / 0.92f, 1e-4f), "Half deflection remapped past deadzone");
    CHECK(approx(o->stick[0].deflection, 0.5f, 1e-4f), "Raw deflection 0.5");

    /* Clamp + outer ring (sprint) */
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, 0.30f, 0.60f - 0.32f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, 1.0f, 1e-4f) && approx(o->stick[0].x, 0.0f, 1e-4f), "Full up, clamped");
    CHECK(approx(o->stick[0].knob[1], 0.60f - 0.16f, 1e-4f), "Knob clamped to base radius");
    CHECK(o->stick[0].in_ring && o->held[TC_ACTION_SPRINT] && o->just_pressed[TC_ACTION_SPRINT],
          "Outer ring holds Sprint");
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, 0.30f, 0.60f - 0.10f);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_SPRINT] && o->just_released[TC_ACTION_SPRINT], "Leaving ring releases Sprint");
    tc_touch(&ctx, TC_TOUCH_UP, 1, 0.30f, 0.50f);

    /* Floating anchor never clamps away from the finger (would spike output) */
    tc_touch(&ctx, TC_TOUCH_DOWN, 2, 0.0f, 0.99f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].anchor[0], 0.0f, 1e-6f) && approx(o->stick[0].anchor[1], 0.99f, 1e-6f) &&
              o->stick[0].x == 0.0f && o->stick[0].y == 0.0f,
          "Floating anchor spawns under finger at screen edges (no spike)");
    tc_touch(&ctx, TC_TOUCH_UP, 2, 0.0f, 0.99f);

    /* Fixed stick with outer clamp and response curve */
    tc_layout_t l;
    tc_layout_preset(TC_PRESET_CUSTOM, &l);
    l.sticks[0].enabled   = 1;
    l.sticks[0].mode      = TC_STICK_FIXED;
    l.sticks[0].region    = (tc_rect_t){ 0.0f, 0.0f, 0.5f, 1.0f };
    l.sticks[0].center[0] = 0.25f;
    l.sticks[0].center[1] = 0.5f;
    l.sticks[0].radius    = 0.2f;
    l.sticks[0].deadzone  = 0.0f;
    l.sticks[0].outer     = 0.5f;
    tc_set_layout(&ctx, &l);

    tc_touch(&ctx, TC_TOUCH_DOWN, 3, 0.25f + 0.05f / sx, 0.5f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].anchor[0], 0.25f, 1e-6f), "Fixed anchor stays at center");
    CHECK(approx(o->stick[0].x, 0.5f, 1e-4f), "Fixed stick deflects immediately (outer = 0.5)");
    tc_touch(&ctx, TC_TOUCH_MOVE, 3, 0.25f + 0.1f / sx, 0.5f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].x, 1.0f, 1e-4f), "Outer clamp saturates at half radius");
    CHECK(approx(o->stick[0].knob[0], 0.25f + 0.1f / sx, 1e-4f), "Knob still travels to full radius visually");
    tc_touch(&ctx, TC_TOUCH_UP, 3, 0.0f, 0.0f);

    ctx.layout.sticks[0].curve = 2.0f;
    tc_rebuild(&ctx);
    tc_touch(&ctx, TC_TOUCH_DOWN, 4, 0.25f, 0.5f - 0.05f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, 0.25f, 1e-4f), "Curve exponent 2: 0.5 -> 0.25 (up positive)");
    tc_touch(&ctx, TC_TOUCH_UP, 4, 0.0f, 0.0f);

    tc_touch(&ctx, TC_TOUCH_DOWN, 5, 0.75f, 0.5f);
    o = tc_update(&ctx, DT);
    CHECK(!o->stick[0].active, "Touch outside fixed region does not grab the stick");
}

static void test_fpv_throttle(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPV_MODE_2);
    const float sx = sx_of(&ctx);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(!ctx.eff.look.enabled, "FPV preset has no look pad");
    CHECK(approx(o->stick[0].y, -1.0f, 1e-6f), "Throttle rests at -1 (idle)");
    CHECK(find_btn(&ctx, TC_ACTION_ARM) >= 0 && find_btn(&ctx, TC_ACTION_FLIGHT_MODE) >= 0 &&
              find_btn(&ctx, TC_ACTION_RESET) >= 0 && find_btn(&ctx, TC_ACTION_MENU) >= 0,
          "FPV has Arm, Flight Mode, Reset, Menu");

    const float cx = ctx.eff.sticks[0].center[0];
    /* Touch anywhere: throttle does not jump */
    tc_touch(&ctx, TC_TOUCH_DOWN, 7, cx, 0.75f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, -1.0f, 1e-5f), "Throttle unchanged on touch-down (no jump)");
    tc_touch(&ctx, TC_TOUCH_MOVE, 7, cx, 0.75f - 0.20f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, 0.0f, 1e-4f), "Dragging up one radius raises throttle to 0");
    tc_touch(&ctx, TC_TOUCH_MOVE, 7, cx + 0.10f / sx, 0.75f - 0.20f);
    o = tc_update(&ctx, DT);
    CHECK(o->stick[0].x > 0.4f && approx(o->stick[0].y, 0.0f, 1e-4f), "Yaw independent of throttle");
    tc_touch(&ctx, TC_TOUCH_UP, 7, cx + 0.10f / sx, 0.75f - 0.20f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, 0.0f, 1e-4f), "Throttle holds after release (non-centering)");
    CHECK(approx(o->stick[0].x, 0.0f, 1e-6f), "Yaw self-centers on release");
    CHECK(approx(o->stick[0].knob[1], ctx.eff.sticks[0].center[1], 1e-4f), "Knob drawn at held throttle");

    /* Re-grab elsewhere: continues from held value */
    tc_touch(&ctx, TC_TOUCH_DOWN, 8, cx, 0.40f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 8, cx, 0.40f + 0.10f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, -0.5f, 1e-4f), "Relative throttle drag continues from held value");
    tc_touch(&ctx, TC_TOUCH_MOVE, 8, cx, 0.05f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, 1.0f, 1e-5f), "Throttle clamps at +1");

    /* Right stick: self-centering pitch / roll */
    const float rcx = ctx.eff.sticks[1].center[0];
    const float rcy = ctx.eff.sticks[1].center[1];
    tc_touch(&ctx, TC_TOUCH_DOWN, 9, rcx, rcy);
    tc_touch(&ctx, TC_TOUCH_MOVE, 9, rcx, rcy + 0.10f);
    o = tc_update(&ctx, DT);
    CHECK(o->stick[1].active && o->stick[1].y < -0.4f, "Right stick pitch down");
    CHECK(approx(o->stick[0].y, 1.0f, 1e-5f), "Throttle isolated from right stick");
    tc_touch(&ctx, TC_TOUCH_UP, 9, rcx, rcy + 0.10f);
    tc_touch(&ctx, TC_TOUCH_UP, 8, cx, 0.05f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[1].y, 0.0f, 1e-6f), "Right stick recenters");
    CHECK(approx(o->stick[0].y, 1.0f, 1e-5f), "Throttle still held");

    tc_reset_all(&ctx);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, 1.0f, 1e-5f), "reset_all keeps latched throttle");
    tc_reset_latched(&ctx);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, -1.0f, 1e-6f), "reset_latched returns throttle to rest");

    /* Floating non-centering: knob lands under the finger */
    ctx.layout.sticks[0].mode = TC_STICK_FLOATING;
    tc_rebuild(&ctx);
    tc_touch(&ctx, TC_TOUCH_DOWN, 10, 0.25f, 0.40f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, -1.0f, 1e-5f), "Floating throttle preserves value");
    CHECK(approx(o->stick[0].knob[1], 0.40f, 1e-4f), "Floating throttle knob spawns under finger");
}

static void test_drag_to_aim(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    const float sx = sx_of(&ctx);
    int fire = find_btn(&ctx, TC_ACTION_FIRE);
    const float fx = ctx.eff.buttons[fire].pos[0];
    const float fy = ctx.eff.buttons[fire].pos[1];
    CHECK(ctx.eff.buttons[fire].drag_look, "Fire is drag-to-aim");

    tc_touch(&ctx, TC_TOUCH_DOWN, 1, fx, fy);
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, fx + 0.04f / sx, fy - 0.02f);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_FIRE], "Fire held while dragging");
    CHECK(approx(o->look_dx, 0.04f * ctx.eff.look.sens_x, 1e-4f), "Fire drag emits look_dx");
    CHECK(approx(o->look_dy, 0.02f * ctx.eff.look.sens_y, 1e-4f), "Fire drag emits look_dy (+up)");
    CHECK(o->look_active, "look_active while drag-aiming");

    /* Dragging far off the button keeps it held (claimed for life) */
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, 0.55f, 0.20f);
    o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_FIRE], "Fire stays held after dragging off the button");
    o = tc_update(&ctx, DT);
    CHECK(approx(o->look_dx, 0.0f, 1e-6f), "Look delta consumed each frame");

    /* drag_scale and invert */
    ctx.layout.buttons[fire].drag_scale = 0.5f;
    ctx.layout.look.invert_y            = 1;
    tc_rebuild(&ctx);
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, 0.55f, 0.20f - 0.1f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->look_dy, -0.05f * ctx.eff.look.sens_y, 1e-4f), "drag_scale 0.5 with invert_y");
    tc_touch(&ctx, TC_TOUCH_UP, 1, 0.55f, 0.10f);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_FIRE] && o->just_released[TC_ACTION_FIRE] && !o->look_active, "Fire released");
}

static void test_edge_flags(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    int jump = find_btn(&ctx, TC_ACTION_JUMP);
    int ads  = find_btn(&ctx, TC_ACTION_ALT_FIRE);
    const float* jp = ctx.eff.buttons[jump].pos;
    const float* ap = ctx.eff.buttons[ads].pos;

    tc_touch(&ctx, TC_TOUCH_DOWN, 1, jp[0], jp[1]);
    tc_update(&ctx, DT);
    CHECK(tc_action_held(&ctx, TC_ACTION_JUMP) && tc_action_pressed(&ctx, TC_ACTION_JUMP), "Jump pressed");
    tc_update(&ctx, DT);
    CHECK(tc_action_held(&ctx, TC_ACTION_JUMP) && !tc_action_pressed(&ctx, TC_ACTION_JUMP),
          "just_pressed clears next frame; held persists (bhop hold)");
    tc_touch(&ctx, TC_TOUCH_UP, 1, jp[0], jp[1]);
    tc_update(&ctx, DT);
    CHECK(!tc_action_held(&ctx, TC_ACTION_JUMP) && tc_action_released(&ctx, TC_ACTION_JUMP), "Jump released");
    tc_update(&ctx, DT);
    CHECK(!tc_action_released(&ctx, TC_ACTION_JUMP), "just_released clears next frame");

    /* Sub-frame tap still registers for one frame */
    tc_touch(&ctx, TC_TOUCH_DOWN, 2, jp[0], jp[1]);
    tc_touch(&ctx, TC_TOUCH_UP, 2, jp[0], jp[1]);
    tc_update(&ctx, DT);
    CHECK(tc_action_held(&ctx, TC_ACTION_JUMP) && tc_action_pressed(&ctx, TC_ACTION_JUMP),
          "Sub-frame tap held for one frame");
    tc_update(&ctx, DT);
    CHECK(!tc_action_held(&ctx, TC_ACTION_JUMP) && tc_action_released(&ctx, TC_ACTION_JUMP),
          "Sub-frame tap released next frame");

    /* Release + re-press within one frame while held reports a new press */
    tc_touch(&ctx, TC_TOUCH_DOWN, 3, jp[0], jp[1]);
    tc_update(&ctx, DT);
    tc_touch(&ctx, TC_TOUCH_UP, 3, jp[0], jp[1]);
    tc_touch(&ctx, TC_TOUCH_DOWN, 4, jp[0], jp[1]);
    tc_update(&ctx, DT);
    CHECK(tc_action_held(&ctx, TC_ACTION_JUMP) && tc_action_pressed(&ctx, TC_ACTION_JUMP), "Re-press detected");
    tc_touch(&ctx, TC_TOUCH_UP, 4, jp[0], jp[1]);
    tc_update(&ctx, DT);

    /* Two fingers on one button: released only when both lift */
    tc_touch(&ctx, TC_TOUCH_DOWN, 5, jp[0], jp[1]);
    tc_touch(&ctx, TC_TOUCH_DOWN, 6, jp[0], jp[1]);
    tc_update(&ctx, DT);
    tc_touch(&ctx, TC_TOUCH_UP, 5, jp[0], jp[1]);
    tc_update(&ctx, DT);
    CHECK(tc_action_held(&ctx, TC_ACTION_JUMP) && !tc_action_released(&ctx, TC_ACTION_JUMP),
          "Still held with second finger");
    tc_touch(&ctx, TC_TOUCH_UP, 6, jp[0], jp[1]);
    tc_update(&ctx, DT);
    CHECK(tc_action_released(&ctx, TC_ACTION_JUMP), "Released after both fingers lift");

    /* Toggle ADS */
    CHECK(ctx.eff.buttons[ads].behavior == TC_BEHAVIOR_TOGGLE, "ADS is a toggle");
    tc_touch(&ctx, TC_TOUCH_DOWN, 7, ap[0], ap[1]);
    tc_touch(&ctx, TC_TOUCH_UP, 7, ap[0], ap[1]);
    tc_update(&ctx, DT);
    CHECK(tc_action_held(&ctx, TC_ACTION_ALT_FIRE) && tc_action_pressed(&ctx, TC_ACTION_ALT_FIRE), "Toggle on");
    tc_update(&ctx, DT);
    CHECK(tc_action_held(&ctx, TC_ACTION_ALT_FIRE) && !tc_action_pressed(&ctx, TC_ACTION_ALT_FIRE), "Toggle latched");
    tc_touch(&ctx, TC_TOUCH_DOWN, 8, ap[0], ap[1]);
    tc_update(&ctx, DT);
    CHECK(!tc_action_held(&ctx, TC_ACTION_ALT_FIRE) && tc_action_released(&ctx, TC_ACTION_ALT_FIRE),
          "Second press toggles off");
    tc_touch(&ctx, TC_TOUCH_UP, 8, ap[0], ap[1]);
    tc_update(&ctx, DT);
    CHECK(!tc_action_held(&ctx, TC_ACTION_ALT_FIRE) && !tc_action_released(&ctx, TC_ACTION_ALT_FIRE),
          "Lifting after toggle-off emits nothing");

    /* Pause frame: no edges consumed */
    tc_touch(&ctx, TC_TOUCH_DOWN, 9, jp[0], jp[1]);
    tc_update(&ctx, 0.0f);
    CHECK(!tc_action_pressed(&ctx, TC_ACTION_JUMP), "dt = 0 emits no edges");
    tc_update(&ctx, DT);
    CHECK(tc_action_pressed(&ctx, TC_ACTION_JUMP), "Press delivered on next valid frame");
    tc_touch(&ctx, TC_TOUCH_UP, 9, jp[0], jp[1]);
    tc_update(&ctx, DT);
}

static void test_safe_area_and_customization(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    const float sx = sx_of(&ctx);
    int jump = find_btn(&ctx, TC_ACTION_JUMP);

    tc_settings_t st = ctx.settings;
    st.safe_right    = 0.10f;
    st.safe_bottom   = 0.10f;
    st.safe_left     = 0.05f;
    tc_set_settings(&ctx, &st);
    const tc_button_cfg_t* b = &ctx.eff.buttons[jump];
    CHECK(b->pos[0] + b->radius / sx <= 0.90f + 1e-5f, "Jump clamped left of right inset");
    CHECK(b->pos[1] + b->radius <= 0.90f + 1e-5f, "Jump clamped above bottom inset");

    /* Floating stick anchor respects left inset */
    tc_touch(&ctx, TC_TOUCH_DOWN, 1, 0.01f, 0.6f);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].anchor[0], 0.01f, 1e-6f) && o->stick[0].x == 0.0f,
          "Floating anchor under finger inside an inset (zero output)");
    tc_reset_all(&ctx);

    /* Rounded-rect top-bar button clamps with its half-width */
    int menu = find_btn(&ctx, TC_ACTION_MENU);
    tc_override_button(&ctx, menu, 0.99f, 0.0f, -1.0f);
    b = &ctx.eff.buttons[menu];
    CHECK(approx(b->pos[0] + b->half_w / sx, 0.90f, 1e-4f), "Rounded rect clamped by half-width");
    CHECK(approx(b->pos[1] - b->radius, 0.0f, 1e-4f), "Rounded rect clamped to top");

    /* Global scale */
    tc_settings_defaults(&st);
    st.scale = 1.5f;
    tc_set_settings(&ctx, &st);
    CHECK(approx(ctx.eff.sticks[0].radius, 0.24f, 1e-5f), "Scale enlarges stick radius");
    CHECK(approx(ctx.eff.buttons[jump].radius, 0.085f * 1.5f, 1e-5f), "Scale enlarges buttons");
    CHECK(approx(ctx.layout.buttons[jump].radius, 0.085f, 1e-6f), "Base layout untouched by scale");

    /* Left-handed mirror */
    tc_settings_defaults(&st);
    st.left_handed = 1;
    tc_set_settings(&ctx, &st);
    CHECK(approx(ctx.eff.buttons[jump].pos[0], 1.0f - 0.92f, 1e-5f), "Mirror moves Jump to the left");
    CHECK(approx(ctx.eff.look.region.x0, 0.0f, 1e-6f) && approx(ctx.eff.look.region.x1, 0.55f, 1e-6f),
          "Mirror flips look region");
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 2, 0.8f, 0.7f) == TC_CLAIM_STICK, "Move stick now on the right");
    tc_reset_all(&ctx);

    /* Per-control overrides & opacity */
    tc_settings_defaults(&st);
    st.opacity = 0.5f;
    tc_set_settings(&ctx, &st);
    CHECK(tc_override_button(&ctx, jump, 0.70f, 0.30f, 0.12f), "Override Jump");
    CHECK(approx(ctx.eff.buttons[jump].pos[0], 0.70f, 1e-6f) && approx(ctx.eff.buttons[jump].radius, 0.12f, 1e-6f),
          "Override applied");
    CHECK(tc_override_stick(&ctx, 0, 0.2f, -1.0f, 0.2f) && approx(ctx.eff.sticks[0].radius, 0.2f, 1e-6f),
          "Stick override applied");
    CHECK(!tc_override_button(&ctx, 99, 0.5f, 0.5f, 0.1f), "Bad override index rejected");
    tc_draw_list_t dl;
    tc_build_draw_list(&ctx, &dl);
    int ok = 1;
    for (int i = 0; i < dl.count; ++i) {
        if (dl.items[i].alpha > 0.5f + 1e-6f) {
            ok = 0;
        }
    }
    CHECK(ok, "Opacity caps all draw alphas");
}

static void test_cancel_and_reset(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    int fire = find_btn(&ctx, TC_ACTION_FIRE);
    int jump = find_btn(&ctx, TC_ACTION_JUMP);
    const float* fp = ctx.eff.buttons[fire].pos;
    const float* jp = ctx.eff.buttons[jump].pos;

    /* CANCEL releases without applying the final position */
    tc_touch(&ctx, TC_TOUCH_DOWN, 1, fp[0], fp[1]);
    tc_update(&ctx, DT);
    CHECK(tc_touch(&ctx, TC_TOUCH_CANCEL, 1, 0.5f, 0.1f) == TC_CLAIM_BUTTON, "Cancel returns prior claim");
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_FIRE] && o->just_released[TC_ACTION_FIRE], "Cancel releases Fire");
    CHECK(approx(o->look_dx, 0.0f, 1e-6f), "Cancel does not apply drag movement");

    /* Everything held, then focus loss */
    tc_touch(&ctx, TC_TOUCH_DOWN, 10, 0.2f, 0.7f);
    tc_touch(&ctx, TC_TOUCH_DOWN, 11, 0.6f, 0.3f);
    tc_touch(&ctx, TC_TOUCH_DOWN, 12, fp[0], fp[1]);
    tc_touch(&ctx, TC_TOUCH_DOWN, 13, jp[0], jp[1]);
    tc_touch(&ctx, TC_TOUCH_MOVE, 10, 0.3f, 0.7f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 11, 0.7f, 0.3f);
    o = tc_update(&ctx, DT);
    CHECK(o->active_pointers == 4 && o->held[TC_ACTION_FIRE] && o->stick[0].x > 0.5f, "All held");
    tc_touch(&ctx, TC_TOUCH_MOVE, 11, 0.8f, 0.3f); /* Pending look travel discarded by reset */
    tc_reset_all(&ctx);
    o = tc_update(&ctx, DT);
    CHECK(o->active_pointers == 0, "No pointers after reset_all");
    CHECK(!o->held[TC_ACTION_FIRE] && !o->held[TC_ACTION_JUMP], "No stuck buttons");
    CHECK(o->just_released[TC_ACTION_FIRE] && o->just_released[TC_ACTION_JUMP], "Releases reported once");
    CHECK(!o->stick[0].active && approx(o->stick[0].x, 0.0f, 1e-6f), "Stick recentered");
    CHECK(approx(o->look_dx, 0.0f, 1e-6f) && !o->look_active, "Look cleared");

    /* Late events for dead ids are ignored */
    CHECK(tc_touch(&ctx, TC_TOUCH_MOVE, 12, 0.5f, 0.5f) == TC_CLAIM_NONE, "Stale MOVE ignored");
    CHECK(tc_touch(&ctx, TC_TOUCH_UP, 13, 0.5f, 0.5f) == TC_CLAIM_NONE, "Stale UP ignored");
    o = tc_update(&ctx, DT);
    CHECK(!o->just_released[TC_ACTION_JUMP] && !o->held[TC_ACTION_JUMP], "No duplicate release");

    /* Press then reset before any update: no phantom press */
    tc_touch(&ctx, TC_TOUCH_DOWN, 14, jp[0], jp[1]);
    tc_reset_all(&ctx);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_JUMP] && !o->just_pressed[TC_ACTION_JUMP], "No phantom press after reset");

    /* Duplicate DOWN for the same id restarts cleanly */
    tc_touch(&ctx, TC_TOUCH_DOWN, 20, jp[0], jp[1]);
    tc_touch(&ctx, TC_TOUCH_DOWN, 20, 0.6f, 0.3f);
    o = tc_update(&ctx, DT);
    CHECK(o->active_pointers == 1 && o->look_active, "Duplicate DOWN re-claims");
    tc_touch(&ctx, TC_TOUCH_UP, 20, 0.6f, 0.3f);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_JUMP], "Jump not stuck after duplicate DOWN");

    /* Non-finite input */
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 30, NAN, 0.5f) == TC_CLAIM_NONE, "NaN DOWN ignored");
    tc_touch(&ctx, TC_TOUCH_DOWN, 31, 0.6f, 0.3f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 31, INFINITY, 0.3f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->look_dx, 0.0f, 1e-6f) && isfinite(o->look_dy), "Inf MOVE ignored");
    tc_reset_all(&ctx);

    /* Pointer capacity: more than 10 fingers, overflow ignored */
    int claimed = 0;
    for (int i = 0; i < TC_MAX_POINTERS + 4; ++i) {
        tc_touch(&ctx, TC_TOUCH_DOWN, (int64_t)1000000000000LL + i, jp[0], jp[1]); /* All on Jump */
    }
    o = tc_update(&ctx, DT);
    claimed = o->active_pointers;
    CHECK(TC_MAX_POINTERS >= 10 && claimed == TC_MAX_POINTERS, "Tracks TC_MAX_POINTERS fingers, ignores overflow");
    tc_reset_all(&ctx);
    o = tc_update(&ctx, DT);
    CHECK(o->active_pointers == 0, "Capacity freed after reset");
}

static void test_aspect_hit_testing(void) {
    tc_ctx_t ctx;
    tc_layout_t l;
    tc_init(&ctx, TC_PRESET_CUSTOM);
    tc_set_screen(&ctx, SCR_W, SCR_H);
    tc_layout_preset(TC_PRESET_CUSTOM, &l);
    tc_button_cfg_t b;
    tc_button_cfg_defaults(&b);
    b.action    = TC_ACTION_USE;
    b.pos[0]    = 0.5f;
    b.pos[1]    = 0.5f;
    b.radius    = 0.1f;
    b.hit_scale = 1.0f;
    CHECK(tc_layout_add_button(&l, &b) == 0, "Add custom button");
    b.action = TC_ACTION_RELOAD;
    b.shape  = TC_SHAPE_RRECT;
    b.pos[0] = 0.2f;
    b.pos[1] = 0.2f;
    b.radius = 0.05f;
    b.half_w = 0.15f;
    b.corner = 0.05f;
    CHECK(tc_layout_add_button(&l, &b) == 1, "Add rounded rect");
    tc_set_layout(&ctx, &l);
    const float sx = sx_of(&ctx);

    CHECK(approx(sx, 2400.0f / 1080.0f, 1e-5f) && approx(ctx.sy, 1.0f, 1e-6f), "Landscape ss scale");
    CHECK(tc_button_hit(&ctx, 0, 0.5f + 0.095f / sx, 0.5f), "Hit just inside horizontally (aspect corrected)");
    CHECK(!tc_button_hit(&ctx, 0, 0.5f + 0.105f / sx, 0.5f), "Miss just outside horizontally");
    CHECK(tc_button_hit(&ctx, 0, 0.5f, 0.5f + 0.095f), "Hit just inside vertically");
    CHECK(!tc_button_hit(&ctx, 0, 0.5f + 0.08f, 0.5f), "Naive normalized radius would wrongly hit");
    CHECK(!tc_button_hit(&ctx, 0, 0.5f + 0.075f / sx, 0.5f + 0.075f), "Diagonal outside circle (not a box)");
    CHECK(approx(tc_ss_distance(&ctx, 0.0f, 0.0f, 1.0f, 0.0f), sx, 1e-5f), "ss distance across width");

    CHECK(tc_button_hit(&ctx, 1, 0.2f + 0.14f / sx, 0.2f), "Rounded rect hit along long axis");
    CHECK(!tc_button_hit(&ctx, 1, 0.2f, 0.2f + 0.06f), "Rounded rect miss above");
    CHECK(!tc_button_hit(&ctx, 1, 0.2f + 0.149f / sx, 0.2f + 0.049f), "Rounded corner excluded");

    /* Portrait: x is the short side */
    tc_set_screen(&ctx, 1080.0f, 2400.0f);
    CHECK(approx(ctx.sx, 1.0f, 1e-6f) && approx(ctx.sy, 2400.0f / 1080.0f, 1e-5f), "Portrait ss scale");
    CHECK(tc_button_hit(&ctx, 0, 0.5f + 0.095f, 0.5f), "Portrait hit horizontally");
    CHECK(!tc_button_hit(&ctx, 0, 0.5f, 0.5f + 0.06f), "Portrait miss vertically (aspect corrected)");

    /* Overlap: the more-inside button wins */
    tc_set_screen(&ctx, SCR_W, SCR_H);
    tc_layout_preset(TC_PRESET_CUSTOM, &l);
    tc_button_cfg_defaults(&b);
    b.action = TC_ACTION_JUMP;
    b.pos[0] = 0.5f;
    b.pos[1] = 0.5f;
    b.radius = 0.1f;
    tc_layout_add_button(&l, &b);
    b.action = TC_ACTION_CROUCH;
    b.pos[0] = 0.5f + 0.15f / sx;
    tc_layout_add_button(&l, &b);
    tc_set_layout(&ctx, &l);
    tc_touch(&ctx, TC_TOUCH_DOWN, 1, 0.5f + 0.09f / sx, 0.5f);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_CROUCH] && !o->held[TC_ACTION_JUMP], "Overlap resolves to nearest center");
}

static void test_presets(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    static const tc_action_t two_thumb[] = { TC_ACTION_FIRE, TC_ACTION_JUMP, TC_ACTION_CROUCH,
                                             TC_ACTION_MENU, TC_ACTION_RESET, TC_ACTION_MODE_SWITCH };
    for (size_t i = 0; i < sizeof(two_thumb) / sizeof(two_thumb[0]); ++i) {
        CHECK(find_btn(&ctx, two_thumb[i]) >= 0, "Two-thumb has required buttons");
    }
    CHECK(ctx.eff.look.enabled && ctx.eff.sticks[0].enabled && !ctx.eff.sticks[1].enabled,
          "Two-thumb: move stick + look pad");

    /* Switching presets while holding releases everything */
    int jump = find_btn(&ctx, TC_ACTION_JUMP);
    tc_touch(&ctx, TC_TOUCH_DOWN, 1, ctx.eff.buttons[jump].pos[0], ctx.eff.buttons[jump].pos[1]);
    tc_update(&ctx, DT);
    tc_set_preset(&ctx, TC_PRESET_FPS_CLAW);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(ctx.eff.preset == TC_PRESET_FPS_CLAW, "Switched to claw");
    CHECK(!o->held[TC_ACTION_JUMP] && o->just_released[TC_ACTION_JUMP] && o->active_pointers == 0,
          "Preset switch releases held buttons");

    int fire = find_btn(&ctx, TC_ACTION_FIRE);
    int cj   = find_btn(&ctx, TC_ACTION_JUMP);
    int cc   = find_btn(&ctx, TC_ACTION_CROUCH);
    CHECK(fire >= 0 && ctx.eff.buttons[fire].pos[0] < 0.3f && ctx.eff.buttons[fire].pos[1] < 0.35f,
          "Claw: upper-left Fire");
    CHECK(cj >= 0 && cc >= 0 && ctx.eff.buttons[cj].pos[0] > 0.7f && ctx.eff.buttons[cj].pos[1] < 0.35f &&
              ctx.eff.buttons[cc].pos[1] < 0.35f,
          "Claw: upper-right Jump / Crouch");
    CHECK(ctx.eff.look.enabled && ctx.eff.sticks[0].enabled, "Claw: move stick + full look pad");

    tc_set_preset(&ctx, TC_PRESET_FPV_MODE_2);
    CHECK(ctx.eff.sticks[0].y_non_centering && !ctx.eff.sticks[1].y_non_centering &&
              ctx.eff.sticks[0].mode == TC_STICK_FLOATING && ctx.eff.sticks[1].mode == TC_STICK_FLOATING,
          "FPV: non-centering left throttle, self-centering right");

    /* Toggle latch cleared on preset switch */
    tc_set_preset(&ctx, TC_PRESET_FPS_TWO_THUMB);
    int ads = find_btn(&ctx, TC_ACTION_ALT_FIRE);
    tc_touch(&ctx, TC_TOUCH_DOWN, 2, ctx.eff.buttons[ads].pos[0], ctx.eff.buttons[ads].pos[1]);
    tc_touch(&ctx, TC_TOUCH_UP, 2, ctx.eff.buttons[ads].pos[0], ctx.eff.buttons[ads].pos[1]);
    tc_update(&ctx, DT);
    CHECK(tc_action_held(&ctx, TC_ACTION_ALT_FIRE), "ADS toggled on");
    tc_set_preset(&ctx, TC_PRESET_FPV_MODE_2);
    tc_update(&ctx, DT);
    CHECK(!tc_action_held(&ctx, TC_ACTION_ALT_FIRE) && tc_action_released(&ctx, TC_ACTION_ALT_FIRE),
          "Toggle cleared by preset switch");

    tc_set_preset(&ctx, TC_PRESET_CUSTOM);
    CHECK(ctx.eff.num_buttons == 0 && !ctx.eff.look.enabled && !ctx.eff.sticks[0].enabled, "Custom is empty");
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 3, 0.5f, 0.5f) == TC_CLAIM_NONE, "Empty layout claims nothing");

    CHECK(strcmp(tc_preset_name(TC_PRESET_FPV_MODE_2), "FPV Mode 2") == 0, "Preset name");
    CHECK(strcmp(tc_action_name(TC_ACTION_JUMP), "Jump") == 0, "Action name");
    CHECK(strcmp(tc_action_name((tc_action_t)99), "Unknown") == 0, "Unknown action name");
}

static void test_look_filters(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    const float sx = sx_of(&ctx);

    /* Pause preserves accumulated travel */
    tc_touch(&ctx, TC_TOUCH_DOWN, 1, 0.6f, 0.5f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, 0.6f + 0.02f / sx, 0.5f);
    const tc_output_t* o = tc_update(&ctx, 0.0f);
    CHECK(approx(o->look_dx, 0.0f, 1e-6f), "Paused frame outputs zero look");
    o = tc_update(&ctx, DT);
    CHECK(approx(o->look_dx, 0.02f * ctx.eff.look.sens_x, 1e-4f), "Travel delivered after pause");

    /* Acceleration (legacy linear curve: no threshold, exponent 1, raw per-frame speed) */
    ctx.layout.look.accel           = 1.0f;
    ctx.layout.look.accel_max       = 3.0f;
    ctx.layout.look.accel_threshold = 0.0f;
    ctx.layout.look.accel_exponent  = 1.0f;
    ctx.layout.look.accel_speed_tau = 0.0f;
    tc_rebuild(&ctx);
    float x = 0.6f + 0.02f / sx;
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, x + 0.001f / sx, 0.5f);
    o = tc_update(&ctx, DT);
    float slow_gain = o->look_dx / (0.001f * ctx.eff.look.sens_x);
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, x + 0.001f / sx + 0.05f / sx, 0.5f);
    o = tc_update(&ctx, DT);
    float fast_gain = o->look_dx / (0.05f * ctx.eff.look.sens_x);
    CHECK(slow_gain < 1.1f && fast_gain > 2.9f && fast_gain <= 3.0f + 1e-4f, "Acceleration boosts fast swipes, capped");

    /* Smoothing: lag but converges; frame-rate independent total */
    ctx.layout.look.accel     = 0.0f;
    ctx.layout.look.smoothing = 0.05f;
    tc_rebuild(&ctx);
    tc_touch(&ctx, TC_TOUCH_UP, 1, 0.6f, 0.5f);
    tc_reset_all(&ctx);
    tc_touch(&ctx, TC_TOUCH_DOWN, 2, 0.6f, 0.5f);
    float pos = 0.6f;
    float total = 0.0f;
    float first = 0.0f;
    for (int i = 0; i < 60; ++i) {
        if (i < 20) {
            pos += 0.005f / sx;
            tc_touch(&ctx, TC_TOUCH_MOVE, 2, pos, 0.5f);
        }
        o = tc_update(&ctx, DT);
        if (i == 0) {
            first = o->look_dx;
        }
        total += o->look_dx;
    }
    CHECK(first > 0.0f && first < 0.005f * ctx.eff.look.sens_x, "Smoothing lags first frame");
    CHECK(approx(total, 0.1f * ctx.eff.look.sens_x, 0.01f), "Smoothed total converges to raw total");
}

static void test_draw_list(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    const float sx = sx_of(&ctx);
    tc_draw_list_t dl;

    int n = tc_build_draw_list(&ctx, &dl);
    /* stick base + ring + knob + 7 buttons */
    CHECK(n == 3 + ctx.eff.num_buttons && n == dl.count, "Idle draw list item count");
    CHECK(dl.items[0].kind == TC_DRAW_STICK_BASE && !dl.items[0].active, "First item is idle stick base");
    CHECK(approx(dl.items[0].x, ctx.eff.sticks[0].center[0], 1e-6f), "Idle floating base at rest center");
    CHECK(approx(dl.items[0].prx, dl.items[0].pry, 1e-3f) && approx(dl.items[0].prx, 0.16f * 1080.0f, 1e-2f),
          "Circle pixel radii equal (round on screen)");
    CHECK(approx(dl.items[0].rx * sx, dl.items[0].ry, 1e-5f), "Normalized radii differ by aspect");
    CHECK(dl.items[1].kind == TC_DRAW_STICK_RING && dl.items[1].action == TC_ACTION_SPRINT, "Ring indicator");

    int fire = find_btn(&ctx, TC_ACTION_FIRE);
    int menu = find_btn(&ctx, TC_ACTION_MENU);
    tc_touch(&ctx, TC_TOUCH_DOWN, 1, 0.25f, 0.6f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, 0.25f + 0.08f / sx, 0.6f);
    tc_touch(&ctx, TC_TOUCH_DOWN, 2, ctx.eff.buttons[fire].pos[0], ctx.eff.buttons[fire].pos[1]);
    tc_touch(&ctx, TC_TOUCH_DOWN, 3, 0.6f, 0.2f);
    n = tc_build_draw_list(&ctx, &dl);
    CHECK(n == 4 + ctx.eff.num_buttons, "Look finger marker appended");

    int found_fire = 0, found_menu = 0, found_touch = 0;
    for (int i = 0; i < n; ++i) {
        const tc_draw_item_t* it = &dl.items[i];
        if (it->kind == TC_DRAW_STICK_BASE) {
            CHECK(it->active && approx(it->x, 0.25f, 1e-6f), "Active base under first touch");
        } else if (it->kind == TC_DRAW_STICK_KNOB) {
            CHECK(approx(it->x, 0.25f + 0.08f / sx, 1e-5f) && approx(it->y, 0.6f, 1e-6f), "Knob tracks finger");
        } else if (it->kind == TC_DRAW_BUTTON && it->index == fire) {
            found_fire = it->active && strcmp(it->label, "Fire") == 0 && it->shape == TC_SHAPE_CIRCLE;
        } else if (it->kind == TC_DRAW_BUTTON && it->index == menu) {
            found_menu = !it->active && it->shape == TC_SHAPE_RRECT && it->prx > it->pry &&
                         it->pcorner > 0.0f && it->pcorner < it->pry + 1e-3f && strcmp(it->label, "Menu") == 0;
        } else if (it->kind == TC_DRAW_TOUCH) {
            found_touch = approx(it->x, 0.6f, 1e-6f) && approx(it->px, 0.6f * SCR_W, 1e-2f);
        }
        CHECK(it->alpha >= 0.0f && it->alpha <= 1.0f, "Alpha in range");
    }
    CHECK(found_fire, "Pressed Fire drawn active with label");
    CHECK(found_menu, "Menu drawn as rounded rect");
    CHECK(found_touch, "Look touch marker at finger");

    /* Draw list is read-only: does not consume input */
    {
        const tc_output_t* o = tc_update(&ctx, DT);
        CHECK(o->just_pressed[TC_ACTION_FIRE], "Draw list did not consume edges");
    }
    CHECK(tc_build_draw_list(NULL, &dl) == 0 && dl.count == 0, "NULL ctx yields empty list");
}

/* ---- Audit regressions ------------------------------------------------------------------- */

static void test_throttle_overtravel(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPV_MODE_2);
    const float cx = ctx.eff.sticks[0].center[0];

    tc_touch(&ctx, TC_TOUCH_DOWN, 1, cx, 0.90f);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, -1.0f, 1e-5f), "Throttle idle at touch-down");
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, cx, 0.20f); /* 0.7 ss up: far past full */
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, 1.0f, 1e-5f), "Over-travel clamps at full throttle");
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, cx, 0.30f); /* Pull back 0.1 ss = half radius */
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, 0.5f, 1e-4f), "Immediate pull-back after over-travel (no dead slack)");
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, cx, 1.00f); /* Far below idle */
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, -1.0f, 1e-5f), "Under-travel clamps at idle");
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, cx, 0.95f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, -0.75f, 1e-4f), "Immediate push-up after under-travel");
}

static void test_look_variable_dt(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    const float sx = sx_of(&ctx);
    ctx.layout.look.smoothing = 0.05f;
    tc_rebuild(&ctx);
    const float sens = ctx.eff.look.sens_x;

    static const float dts[] = { 1.0f / 60.0f, 1.0f / 90.0f, 1.0f / 120.0f, 0.1f, 1.0f / 60.0f, 1.0f / 144.0f };
    tc_touch(&ctx, TC_TOUCH_DOWN, 1, 0.6f, 0.5f);
    float x = 0.6f, total = 0.0f;
    for (int i = 0; i < 30; ++i) {
        x += 0.004f / sx;
        tc_touch(&ctx, TC_TOUCH_MOVE, 1, x, 0.5f);
        total += tc_update(&ctx, dts[i % 6])->look_dx;
    }
    for (int i = 0; i < 200; ++i) {
        total += tc_update(&ctx, DT)->look_dx;
    }
    CHECK(approx(total, 30.0f * 0.004f * sens, 1e-4f), "Smoothing conserves travel under variable dt");

    /* Tiny dt with acceleration: no NaN / INF, speed overflow gives accel_max */
    ctx.layout.look.smoothing       = 0.0f;
    ctx.layout.look.accel           = 1.0f;
    ctx.layout.look.accel_max       = 3.0f;
    ctx.layout.look.accel_speed_tau = 0.0f; /* Raw per-frame speed overflows on a tiny dt */
    tc_rebuild(&ctx);
    x += 0.01f / sx;
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, x, 0.5f);
    const tc_output_t* o = tc_update(&ctx, 1e-44f);
    CHECK(isfinite(o->look_dx) && approx(o->look_dx, 0.01f * sens * 3.0f, 1e-4f),
          "Tiny dt: overflowing speed maps to accel_max");

    ctx.layout.look.smoothing = 0.05f;
    tc_rebuild(&ctx);
    x += 0.01f / sx;
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, x, 0.5f);
    o = tc_update(&ctx, 1e-44f);
    CHECK(isfinite(o->look_dx) && isfinite(ctx.look_smooth[0]), "Tiny dt with smoothing does not poison state");
    total = o->look_dx;
    o     = tc_update(&ctx, NAN);
    CHECK(approx(o->look_dx, 0.0f, 1e-9f) && isfinite(ctx.look_smooth[0]), "NaN dt outputs zero, state finite");
    for (int i = 0; i < 200; ++i) {
        total += tc_update(&ctx, DT)->look_dx;
    }
    CHECK(approx(total, 0.01f * sens * 3.0f, 1e-4f), "Travel from tiny-dt frame drains intact");
}

static void test_unclaimed_and_input_ranges(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    for (int i = 0; i < 100; ++i) {
        CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 5000 + i, 0.20f, 0.10f) == TC_CLAIM_NONE, "Empty-space touch unclaimed");
    }
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->active_pointers == 0, "Unclaimed touches never occupy slots (no UP forwarded)");
    int jump = find_btn(&ctx, TC_ACTION_JUMP);
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 1, ctx.eff.buttons[jump].pos[0], ctx.eff.buttons[jump].pos[1]) ==
              TC_CLAIM_BUTTON,
          "Claims still work after 100 leaked UI touches");
    CHECK(tc_touch(&ctx, TC_TOUCH_UP, 5000, 0.2f, 0.1f) == TC_CLAIM_NONE, "Late UP for unclaimed id is harmless");
    tc_reset_all(&ctx);

    /* Out-of-range coordinates are clamped */
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 2, -0.5f, 1.5f) == TC_CLAIM_STICK, "Off-screen DOWN clamped into stick region");
    o = tc_update(&ctx, DT);
    const float ay = o->stick[0].anchor[1];
    CHECK(approx(ay, 1.0f, 1e-6f) && approx(o->stick[0].anchor[0], 0.0f, 1e-6f), "Off-screen DOWN clamped to edge");
    tc_touch(&ctx, TC_TOUCH_MOVE, 2, 5.0f, ay);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].x, 1.0f, 1e-4f) && approx(o->stick[0].y, 0.0f, 1e-4f) && isfinite(o->stick[0].knob[0]),
          "Off-screen MOVE clamped");
    tc_reset_all(&ctx);

    /* Invalid screen sizes are ignored */
    const float sx0 = ctx.sx;
    tc_set_screen(&ctx, 0.0f, 0.0f);
    tc_set_screen(&ctx, -5.0f, 100.0f);
    tc_set_screen(&ctx, NAN, 100.0f);
    tc_set_screen(&ctx, 100.0f, INFINITY);
    CHECK(approx(ctx.sx, sx0, 1e-6f) && approx(ctx.screen_w, SCR_W, 1e-3f) && approx(ctx.screen_h, SCR_H, 1e-3f),
          "Invalid tc_set_screen sizes ignored");
}

static void test_live_rebuild(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPV_MODE_2);
    const float cx = ctx.eff.sticks[0].center[0];

    /* Scale change while throttle held keeps the value */
    tc_touch(&ctx, TC_TOUCH_DOWN, 1, cx, 0.90f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, cx, 0.60f);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, 0.5f, 1e-4f), "Throttle at 0.5");
    tc_settings_t st = ctx.settings;
    st.scale         = 1.5f;
    tc_set_settings(&ctx, &st);
    o = tc_update(&ctx, DT);
    CHECK(o->stick[0].active && approx(o->stick[0].y, 0.5f, 1e-4f), "Scale change does not jump held throttle");
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, cx, 0.50f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->stick[0].y, 0.5f + 0.1f / 0.3f, 1e-4f), "Throttle travel uses the new radius");
    tc_touch(&ctx, TC_TOUCH_UP, 1, cx, 0.50f);

    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    int fire = find_btn(&ctx, TC_ACTION_FIRE);
    int jump = find_btn(&ctx, TC_ACTION_JUMP);
    const float fx = ctx.eff.buttons[fire].pos[0], fy = ctx.eff.buttons[fire].pos[1];

    /* Cosmetic change keeps touches */
    tc_touch(&ctx, TC_TOUCH_DOWN, 10, 0.2f, 0.7f);
    tc_touch(&ctx, TC_TOUCH_DOWN, 11, fx, fy);
    tc_update(&ctx, DT);
    st         = ctx.settings;
    st.opacity = 0.3f;
    tc_set_settings(&ctx, &st);
    o = tc_update(&ctx, DT);
    CHECK(o->stick[0].active && o->held[TC_ACTION_FIRE] && o->active_pointers == 2, "Opacity change keeps touches");

    /* Resize / rotation releases everything once */
    tc_set_screen(&ctx, 1920.0f, 1080.0f);
    o = tc_update(&ctx, DT);
    CHECK(!o->stick[0].active && !o->held[TC_ACTION_FIRE] && o->just_released[TC_ACTION_FIRE] &&
              o->active_pointers == 0,
          "Aspect change releases active touches");
    CHECK(tc_touch(&ctx, TC_TOUCH_MOVE, 10, 0.3f, 0.7f) == TC_CLAIM_NONE, "Released finger is no longer tracked");
    tc_set_screen(&ctx, SCR_W, SCR_H);

    /* Mirror toggle releases everything */
    fire = find_btn(&ctx, TC_ACTION_FIRE);
    tc_touch(&ctx, TC_TOUCH_DOWN, 12, ctx.eff.buttons[fire].pos[0], ctx.eff.buttons[fire].pos[1]);
    tc_update(&ctx, DT);
    st             = ctx.settings;
    st.left_handed = 1;
    tc_set_settings(&ctx, &st);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_FIRE] && o->just_released[TC_ACTION_FIRE], "Mirror toggle releases held Fire");
    st.left_handed = 0;
    tc_set_settings(&ctx, &st);

    /* Disabling a held button releases it */
    const float jx = ctx.eff.buttons[jump].pos[0], jy = ctx.eff.buttons[jump].pos[1];
    tc_touch(&ctx, TC_TOUCH_DOWN, 13, jx, jy);
    tc_update(&ctx, DT);
    ctx.layout.buttons[jump].enabled = 0;
    tc_rebuild(&ctx);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_JUMP] && o->just_released[TC_ACTION_JUMP], "Disabled held button released");
    ctx.layout.buttons[jump].enabled = 1;
    tc_rebuild(&ctx);

    /* Re-actioning a held button releases the OLD action */
    tc_touch(&ctx, TC_TOUCH_DOWN, 14, jx, jy);
    tc_update(&ctx, DT);
    ctx.layout.buttons[jump].action = TC_ACTION_USE;
    tc_rebuild(&ctx);
    o = tc_update(&ctx, DT);
    CHECK(o->just_released[TC_ACTION_JUMP] && !o->held[TC_ACTION_USE], "Re-actioned button releases old action");
    ctx.layout.buttons[jump].action = TC_ACTION_JUMP;
    tc_rebuild(&ctx);

    /* Removing a held button (num_buttons shrink) releases it */
    int last = ctx.layout.num_buttons - 1;
    tc_action_t la = ctx.eff.buttons[last].action;
    tc_touch(&ctx, TC_TOUCH_DOWN, 15, ctx.eff.buttons[last].pos[0], ctx.eff.buttons[last].pos[1]);
    tc_update(&ctx, DT);
    CHECK(tc_action_held(&ctx, la), "Last button held");
    ctx.layout.num_buttons--;
    tc_rebuild(&ctx);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[la] && o->just_released[la] && o->active_pointers == 0, "Removed held button released");
    ctx.layout.num_buttons++;
    tc_rebuild(&ctx);

    /* Disabling the look pad while aiming stops look */
    tc_touch(&ctx, TC_TOUCH_DOWN, 16, 0.6f, 0.3f);
    tc_update(&ctx, DT);
    ctx.layout.look.enabled = 0;
    tc_rebuild(&ctx);
    tc_touch(&ctx, TC_TOUCH_MOVE, 16, 0.7f, 0.3f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->look_dx, 0.0f, 1e-9f) && !o->look_active, "Disabled look pad stops aiming");

    /* Disabling a held stick recenters it */
    ctx.layout.look.enabled = 1;
    tc_rebuild(&ctx);
    tc_touch(&ctx, TC_TOUCH_DOWN, 17, 0.2f, 0.7f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 17, 0.3f, 0.7f);
    tc_update(&ctx, DT);
    ctx.layout.sticks[0].enabled = 0;
    tc_rebuild(&ctx);
    o = tc_update(&ctx, DT);
    CHECK(!o->stick[0].active && approx(o->stick[0].x, 0.0f, 1e-9f), "Disabled held stick released");
}

static void test_claw_aim_isolation(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_CLAW);
    const float sx   = sx_of(&ctx);
    const float sens = ctx.eff.look.sens_x;
    int ul = -1, rt = -1;
    for (int i = 0; i < ctx.eff.num_buttons; ++i) {
        if (ctx.eff.buttons[i].action == TC_ACTION_FIRE) {
            if (ctx.eff.buttons[i].pos[0] < 0.5f) {
                ul = i;
            } else {
                rt = i;
            }
        }
    }
    CHECK(ul >= 0 && rt >= 0, "Claw has index-finger and thumb Fire buttons");
    CHECK(!ctx.eff.buttons[ul].drag_look && ctx.eff.buttons[rt].drag_look, "Only thumb Fire is drag-to-aim");
    const float ux = ctx.eff.buttons[ul].pos[0], uy = ctx.eff.buttons[ul].pos[1];
    const float rx = ctx.eff.buttons[rt].pos[0], ry = ctx.eff.buttons[rt].pos[1];

    tc_touch(&ctx, TC_TOUCH_DOWN, 1, ux, uy);
    tc_touch(&ctx, TC_TOUCH_DOWN, 2, 0.6f, 0.5f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, ux + 0.05f / sx, uy);
    tc_touch(&ctx, TC_TOUCH_MOVE, 2, 0.6f + 0.02f / sx, 0.5f);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_FIRE] && approx(o->look_dx, 0.02f * sens, 1e-4f),
          "Claw: index Fire drift does not add to look-pad aim");

    /* Thumb Fire drag yields while a look finger is active */
    tc_touch(&ctx, TC_TOUCH_DOWN, 3, rx, ry);
    tc_touch(&ctx, TC_TOUCH_MOVE, 3, rx + 0.03f / sx, ry);
    tc_touch(&ctx, TC_TOUCH_MOVE, 2, 0.6f + 0.03f / sx, 0.5f);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->look_dx, 0.01f * sens, 1e-4f), "Drag-to-aim suppressed while look finger active");
    tc_touch(&ctx, TC_TOUCH_UP, 2, 0.6f + 0.03f / sx, 0.5f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 3, rx + 0.05f / sx, ry);
    o = tc_update(&ctx, DT);
    CHECK(approx(o->look_dx, 0.02f * sens, 1e-4f), "Drag-to-aim resumes after look finger lifts");
}

static void test_fpv_no_spike_and_shared_actions(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPV_MODE_2);
    tc_touch(&ctx, TC_TOUCH_DOWN, 1, 0.95f, 0.90f);
    tc_touch(&ctx, TC_TOUCH_DOWN, 2, 0.02f, 0.30f);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->stick[1].active && o->stick[1].x == 0.0f && o->stick[1].y == 0.0f,
          "FPV right stick: zero output on far-corner touch-down");
    CHECK(o->stick[0].active && o->stick[0].x == 0.0f && approx(o->stick[0].y, -1.0f, 1e-5f),
          "FPV left stick: zero yaw, throttle unchanged on touch-down");

    /* Two buttons sharing an action: sub-frame tap on B while A held */
    phone_ctx(&ctx, TC_PRESET_FPS_CLAW);
    int a = -1, b = -1;
    for (int i = 0; i < ctx.eff.num_buttons; ++i) {
        if (ctx.eff.buttons[i].action == TC_ACTION_FIRE) {
            if (a < 0) {
                a = i;
            } else {
                b = i;
            }
        }
    }
    tc_touch(&ctx, TC_TOUCH_DOWN, 10, ctx.eff.buttons[a].pos[0], ctx.eff.buttons[a].pos[1]);
    tc_update(&ctx, DT);
    tc_touch(&ctx, TC_TOUCH_DOWN, 11, ctx.eff.buttons[b].pos[0], ctx.eff.buttons[b].pos[1]);
    tc_touch(&ctx, TC_TOUCH_UP, 11, ctx.eff.buttons[b].pos[0], ctx.eff.buttons[b].pos[1]);
    o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_FIRE] && !o->just_pressed[TC_ACTION_FIRE], "No spurious press from shared-action tap");
    o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_FIRE] && !o->just_released[TC_ACTION_FIRE], "No spurious release either");
    tc_touch(&ctx, TC_TOUCH_UP, 10, 0.0f, 0.0f);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_FIRE] && o->just_released[TC_ACTION_FIRE], "Released when last holder lifts");
}

static void test_ring_hysteresis_and_mirror_parity(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    const float sx = sx_of(&ctx);
    const float r  = ctx.eff.sticks[0].radius;
    const float x0 = 0.2f, y0 = 0.7f;

    tc_touch(&ctx, TC_TOUCH_DOWN, 1, x0, y0);
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, x0, y0 - r * 1.10f);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_SPRINT], "Forward push past ring sprints");
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, x0, y0 - r * 1.00f);
    o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_SPRINT], "Hysteresis: slightly under threshold keeps sprint");
    float c15 = 0.15f, s15 = sqrtf(1.0f - c15 * c15);
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, x0 + r * 1.2f * s15 / sx, y0 - r * 1.2f * c15);
    o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_SPRINT], "Direction hysteresis keeps sprint at dir.y 0.15");
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, x0 + r * 1.2f / sx, y0);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_SPRINT], "Sideways exits sprint");
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, x0, y0 - r * 1.10f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, x0, y0 - r * 0.90f);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_SPRINT], "Pulling inside exit radius stops sprint");
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, x0, y0 + r * 1.5f);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_SPRINT] && o->stick[0].y < -0.9f, "Pulling backward never sprints");

    tc_draw_list_t dl;
    tc_build_draw_list(&ctx, &dl);
    int ring_unlabeled = 0;
    for (int i = 0; i < dl.count; ++i) {
        if (dl.items[i].kind == TC_DRAW_STICK_RING) {
            ring_unlabeled = dl.items[i].label[0] == '\0';
        }
    }
    CHECK(ring_unlabeled, "Ring indicator has no label over the knob");
    tc_reset_all(&ctx);

    /* Rounded-rect corner clamp keeps draw list consistent with hit test */
    tc_layout_t l;
    tc_layout_preset(TC_PRESET_CUSTOM, &l);
    tc_button_cfg_t bc;
    tc_button_cfg_defaults(&bc);
    bc.action = TC_ACTION_USE;
    bc.shape  = TC_SHAPE_RRECT;
    bc.pos[0] = 0.5f;
    bc.pos[1] = 0.5f;
    bc.radius = 0.03f;
    bc.half_w = 0.10f;
    bc.corner = 0.20f;
    tc_layout_add_button(&l, &bc);
    tc_set_layout(&ctx, &l);
    CHECK(approx(ctx.eff.buttons[0].corner, 0.03f, 1e-6f), "Corner clamped to min(half_w, radius)");
    tc_build_draw_list(&ctx, &dl);
    CHECK(dl.count == 1 && dl.items[0].pcorner <= dl.items[0].pry + 1e-3f &&
              dl.items[0].corner_y <= dl.items[0].ry + 1e-6f,
          "Draw corner never exceeds half extents");

    /* Left-handed: hit test and draw list agree */
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    tc_settings_t st = ctx.settings;
    st.left_handed   = 1;
    tc_set_settings(&ctx, &st);
    tc_build_draw_list(&ctx, &dl);
    int parity = 1, buttons = 0;
    for (int i = 0; i < dl.count; ++i) {
        const tc_draw_item_t* it = &dl.items[i];
        if (it->kind != TC_DRAW_BUTTON) {
            continue;
        }
        buttons++;
        float base_x = ctx.layout.buttons[it->index].pos[0];
        if (!tc_button_hit(&ctx, it->index, it->x, it->y) ||
            tc_button_hit(&ctx, it->index, it->x + it->rx * 1.2f, it->y) ||
            tc_button_hit(&ctx, it->index, it->x, it->y + it->ry * 1.2f) ||
            !approx(it->x, 1.0f - base_x, 1e-5f) ||
            !tc_button_hit(&ctx, it->index, it->x + it->rx * 0.95f, it->y)) {
            parity = 0;
        }
    }
    CHECK(buttons == ctx.eff.num_buttons && parity, "Mirrored hit test matches draw-list geometry");
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 2, 0.85f, 0.7f) == TC_CLAIM_STICK, "Mirrored stick region claims");
    o = tc_update(&ctx, DT);
    tc_build_draw_list(&ctx, &dl);
    CHECK(dl.items[0].kind == TC_DRAW_STICK_BASE && approx(dl.items[0].x, o->stick[0].anchor[0], 1e-6f) &&
              approx(dl.items[0].x, 0.85f, 1e-6f),
          "Mirrored stick base drawn under finger");
}

/* Look-pad context with the recommended acceleration curve at the sandbox default sensitivity
 * (140 deg / ss in radians, vertical 0.8x). Helpers below report degrees (output * R2D). */
#define R2D 57.29577951f
static void accel_ctx(tc_ctx_t* ctx) {
    phone_ctx(ctx, TC_PRESET_FPS_TWO_THUMB);
    ctx->layout.look.sens_x = 140.0f / R2D;
    ctx->layout.look.sens_y = 112.0f / R2D;
    ctx->layout.look.accel  = TC_LOOK_ACCEL_RECOMMENDED;
    tc_rebuild(ctx);
}

static float minjerk(float t, float dur) {
    float s = t / dur;
    s       = s < 0.0f ? 0.0f : (s > 1.0f ? 1.0f : s);
    return s * s * s * (10.0f - 15.0f * s + 6.0f * s * s);
}

/* Drag the look finger along a min-jerk profile of `dist_ss` (horizontal, plus `dist_y_ss`
 * vertical, +up) over `dur` seconds, rendering frames at `hz` with one touch MOVE per frame
 * (or per 1/touch_hz when touch_hz > 0, so faster frames see zero-travel gaps). Returns total
 * look_dx; total look_dy and the peak gain go to the optional outputs. */
static float drag_flick(tc_ctx_t* ctx, int64_t id, float dist_ss, float dist_y_ss, float dur, float hz, float touch_hz,
                        float* out_dy, float* out_peak) {
    const float x0 = 0.62f, y0 = 0.5f;
    const float sx = ctx->sx, sy = ctx->sy;
    const float dt = 1.0f / hz;
    tc_touch(ctx, TC_TOUCH_DOWN, id, x0, y0);
    float total = 0.0f, total_y = 0.0f, peak = 1.0f;
    const int frames = (int)ceilf((dur + 0.25f) * hz);
    for (int i = 1; i <= frames; ++i) {
        float t = (float)i * dt;
        if (touch_hz > 0.0f) {
            t = floorf(t * touch_hz + 1e-4f) / touch_hz;
        }
        const float m = minjerk(t, dur);
        tc_touch(ctx, TC_TOUCH_MOVE, id, x0 + dist_ss * m / sx, y0 - dist_y_ss * m / sy);
        const tc_output_t* o = tc_update(ctx, dt);
        total += o->look_dx * R2D;
        total_y += o->look_dy * R2D;
        peak = o->look_gain > peak ? o->look_gain : peak;
    }
    tc_touch(ctx, TC_TOUCH_UP, id, x0 + dist_ss / sx, y0 - dist_y_ss / sy);
    tc_update(ctx, dt);
    if (out_dy) {
        *out_dy = total_y;
    }
    if (out_peak) {
        *out_peak = peak;
    }
    return total;
}

/* Constant-speed horizontal drag; returns the gain reported on the last frame */
static float drag_constant(tc_ctx_t* ctx, int64_t id, float speed_ss, float secs, float hz, float* out_total,
                           float* out_max_gain) {
    const float dt = 1.0f / hz;
    float       x  = 0.47f;
    float       total = 0.0f, gmax = 1.0f, g = 1.0f;
    tc_touch(ctx, TC_TOUCH_DOWN, id, x, 0.5f);
    const int frames = (int)lroundf(secs * hz);
    for (int i = 0; i < frames; ++i) {
        x += speed_ss * dt / ctx->sx;
        tc_touch(ctx, TC_TOUCH_MOVE, id, x, 0.5f);
        const tc_output_t* o = tc_update(ctx, dt);
        total += o->look_dx * R2D;
        g    = o->look_gain;
        gmax = g > gmax ? g : gmax;
    }
    tc_touch(ctx, TC_TOUCH_UP, id, x, 0.5f);
    tc_update(ctx, dt);
    if (out_total) {
        *out_total = total;
    }
    if (out_max_gain) {
        *out_max_gain = gmax;
    }
    return g;
}

static void test_look_accel_curve(void) {
    tc_ctx_t ctx;
    accel_ctx(&ctx);
    tc_look_cfg_t def;
    tc_look_cfg_defaults(&def);
    CHECK(def.accel == 0.0f && def.edge_turn == 0 && approx(def.accel_threshold, TC_LOOK_ACCEL_THRESHOLD, 1e-6f) &&
              approx(def.accel_max, TC_LOOK_ACCEL_MAX, 1e-6f) && approx(def.accel_y_scale, TC_LOOK_ACCEL_Y_SCALE, 1e-6f),
          "Look defaults: accel off (linear library), recommended curve pre-filled, edge-turn off");

    /* Slow, precise drags are untouched: gain exactly 1, total exactly linear */
    float total = 0.0f, gmax = 0.0f;
    drag_constant(&ctx, 1, 1.0f, 1.0f, 60.0f, &total, &gmax);
    CHECK(gmax == 1.0f && approx(total, 1.0f * 140.0f, 0.05f), "Slow drag (1 ss/s, below threshold): gain == 1");
    drag_constant(&ctx, 2, TC_LOOK_ACCEL_THRESHOLD * 0.98f, 0.3f, 144.0f, &total, &gmax);
    CHECK(gmax == 1.0f, "Drag just under the threshold: gain == 1 at 144 Hz");
    float slow_y = 0.0f;
    drag_flick(&ctx, 3, 0.3f, 0.3f, 1.0f, 60.0f, 0.0f, &slow_y, &gmax);
    CHECK(gmax == 1.0f && approx(slow_y, 0.3f * 112.0f, 0.05f), "Slow diagonal 1 s drag: both axes linear");

    /* Gain rises monotonically with speed */
    float g_prev = 1.0f;
    int   rising = 1;
    static const float speeds[] = { 2.0f, 3.0f, 4.5f, 6.0f, 7.5f };
    for (int i = 0; i < 5; ++i) {
        const float g = drag_constant(&ctx, 10 + i, speeds[i], 0.12f, 60.0f, NULL, NULL);
        if (!(g > g_prev)) {
            rising = 0;
        }
        g_prev = g;
    }
    CHECK(rising, "Steady gain rises with finger speed (2 / 3 / 4.5 / 6 / 7.5 ss/s)");
    const float g4    = drag_constant(&ctx, 20, 4.0f, 0.25f, 60.0f, NULL, NULL);
    const float want4 = 1.0f + TC_LOOK_ACCEL_RECOMMENDED * powf(4.0f - TC_LOOK_ACCEL_THRESHOLD, TC_LOOK_ACCEL_EXPONENT);
    CHECK(approx(g4, want4, 0.01f), "Steady 4 ss/s gain matches 1 + accel * (v - threshold)^exponent");

    /* Cap respected */
    drag_constant(&ctx, 21, 40.0f, 0.034f, 60.0f, &total, &gmax);
    CHECK(approx(gmax, TC_LOOK_ACCEL_MAX, 1e-5f), "Very fast drag saturates exactly at accel_max");
    ctx.layout.look.accel_max = 1.7f;
    tc_rebuild(&ctx);
    drag_constant(&ctx, 22, 40.0f, 0.021f, 144.0f, NULL, &gmax);
    CHECK(approx(gmax, 1.7f, 1e-5f), "Custom accel_max cap respected");
    ctx.layout.look.accel_max = TC_LOOK_ACCEL_MAX;
    tc_rebuild(&ctx);

    /* Goal: a quick flick across a third of a 20:9 screen (0.74 ss, 104 deg linear) ~180 deg */
    float peak = 0.0f;
    const float flick = drag_flick(&ctx, 30, 2400.0f / 3.0f / 1080.0f, 0.0f, 0.17f, 60.0f, 0.0f, NULL, &peak);
    CHECK(flick > 160.0f && flick < 210.0f && peak <= TC_LOOK_ACCEL_MAX + 1e-5f,
          "0.17 s flick over 1/3 of a 20:9 width turns ~180 deg (linear 104)");

    /* Vertical gets only accel_y_scale of the extra gain */
    float dy = 0.0f;
    const float dx = drag_flick(&ctx, 31, 0.5f, 0.5f, 0.12f, 60.0f, 0.0f, &dy, &peak);
    const float gx = dx / (0.5f * 140.0f), gy = dy / (0.5f * 112.0f);
    CHECK(gx > 1.3f && gy > 1.0f && approx(gy - 1.0f, (gx - 1.0f) * TC_LOOK_ACCEL_Y_SCALE, 0.02f),
          "Vertical gain = 1 + (gain - 1) * accel_y_scale");

    /* A new gesture starts from rest: no carried-over speed */
    drag_constant(&ctx, 32, 10.0f, 0.1f, 60.0f, NULL, NULL);
    tc_touch(&ctx, TC_TOUCH_DOWN, 33, 0.6f, 0.5f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 33, 0.6f + 0.01f / ctx.sx, 0.5f);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->look_gain == 1.0f && approx(o->look_dx * R2D, 0.01f * 140.0f, 1e-3f), "Speed resets between gestures");
    tc_touch(&ctx, TC_TOUCH_UP, 33, 0.6f + 0.01f / ctx.sx, 0.5f);
    tc_update(&ctx, DT);

    /* accel = 0 disables entirely */
    ctx.layout.look.accel = 0.0f;
    tc_rebuild(&ctx);
    drag_constant(&ctx, 34, 10.0f, 0.1f, 60.0f, &total, &gmax);
    CHECK(gmax == 1.0f && approx(total, 1.0f * 140.0f, 0.05f), "accel = 0: fast drags stay linear");
}

static void test_look_accel_frame_rate(void) {
    static const float hzs[] = { 30.0f, 60.0f, 144.0f };
    static const float durs[] = { 0.12f, 0.17f, 0.25f, 0.4f };
    for (int d = 0; d < 4; ++d) {
        float r[3];
        for (int h = 0; h < 3; ++h) {
            tc_ctx_t ctx;
            accel_ctx(&ctx);
            r[h] = drag_flick(&ctx, 1, 0.74f, 0.0f, durs[d], hzs[h], 0.0f, NULL, NULL);
        }
        const float ref = r[1];
        char msg[128];
        snprintf(msg, sizeof(msg), "Flick %.2f s: same turn at 30 / 60 / 144 Hz (%.1f / %.1f / %.1f deg)",
                 (double)durs[d], (double)r[0], (double)r[1], (double)r[2]);
        CHECK(fabsf(r[0] - ref) < 0.05f * ref && fabsf(r[2] - ref) < 0.05f * ref, msg);
    }
    /* 144 Hz render with 120 Hz touch (some frames carry no travel) stays close to 120 / 120 */
    tc_ctx_t a, b;
    accel_ctx(&a);
    accel_ctx(&b);
    const float even   = drag_flick(&a, 1, 0.74f, 0.0f, 0.17f, 120.0f, 0.0f, NULL, NULL);
    const float uneven = drag_flick(&b, 1, 0.74f, 0.0f, 0.17f, 144.0f, 120.0f, NULL, NULL);
    CHECK(fabsf(uneven - even) < 0.07f * even, "Touch rate below frame rate: speed filter keeps gain steady");

    /* Speed filter state stays finite under tiny / NaN dt */
    tc_ctx_t c;
    accel_ctx(&c);
    tc_touch(&c, TC_TOUCH_DOWN, 1, 0.6f, 0.5f);
    tc_touch(&c, TC_TOUCH_MOVE, 1, 0.61f, 0.5f);
    const tc_output_t* o = tc_update(&c, 1e-44f);
    CHECK(isfinite(o->look_dx) && isfinite(c.look_speed) && o->look_gain >= 1.0f, "Tiny dt: speed filter finite");
    o = tc_update(&c, NAN);
    CHECK(isfinite(c.look_speed) && o->look_dx == 0.0f, "NaN dt: speed filter untouched");
}

static void test_look_edge_turn(void) {
    tc_ctx_t ctx;
    accel_ctx(&ctx);
    const tc_rect_t r = ctx.eff.look.region; /* Two-thumb: x 0.45 .. 1.0 */

    /* Off by default: holding at the edge does nothing */
    tc_touch(&ctx, TC_TOUCH_DOWN, 1, 0.75f, 0.5f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, r.x1 - 0.001f, 0.5f);
    tc_update(&ctx, DT);
    float held = 0.0f;
    for (int i = 0; i < 30; ++i) {
        held += tc_update(&ctx, DT)->look_dx;
    }
    CHECK(held == 0.0f, "Edge-turn off by default");
    tc_touch(&ctx, TC_TOUCH_UP, 1, r.x1 - 0.001f, 0.5f);

    ctx.layout.look.edge_turn = 1;
    ctx.layout.look.edge_rate = 180.0f / R2D; /* 180 deg/s */
    tc_rebuild(&ctx);
    const float w = ctx.eff.look.edge_width;

    /* Drag into the right edge and hold: turns right at edge_rate * depth, frame-rate independent */
    static const float hzs[] = { 30.0f, 60.0f, 144.0f };
    float turned[3];
    const float hold_x = r.x1 - 0.25f * w / ctx.sx; /* 75% deep */
    for (int h = 0; h < 3; ++h) {
        tc_touch(&ctx, TC_TOUCH_DOWN, 2, 0.75f, 0.5f);
        tc_touch(&ctx, TC_TOUCH_MOVE, 2, hold_x, 0.5f);
        tc_update(&ctx, 1.0f / hzs[h]); /* Drag frame */
        float sum = 0.0f;
        int   dir = 0;
        const int frames = (int)lroundf(hzs[h]);
        for (int i = 0; i < frames; ++i) {
            const tc_output_t* o = tc_update(&ctx, 1.0f / hzs[h]);
            sum += o->look_dx * R2D;
            dir = o->look_edge;
        }
        turned[h] = sum;
        CHECK(dir == 1, "look_edge reports +1 at the right edge");
        tc_touch(&ctx, TC_TOUCH_UP, 2, hold_x, 0.5f);
        tc_update(&ctx, DT);
    }
    CHECK(approx(turned[1], 180.0f * 0.75f, 0.5f), "Held 1 s at 75% depth: 0.75 * edge_rate");
    CHECK(approx(turned[0], turned[1], 0.5f) && approx(turned[2], turned[1], 0.5f), "Edge-turn same at 30/60/144 Hz");

    /* Left edge turns left */
    tc_touch(&ctx, TC_TOUCH_DOWN, 3, 0.75f, 0.5f);
    tc_touch(&ctx, TC_TOUCH_MOVE, 3, r.x0, 0.5f);
    tc_update(&ctx, DT);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->look_edge == -1 && approx(o->look_dx * R2D, -180.0f * DT, 1e-3f), "Left edge turns left at full rate");
    tc_touch(&ctx, TC_TOUCH_UP, 3, r.x0, 0.5f);
    tc_update(&ctx, DT);

    /* A touch that lands in the zone does not turn until it has left the zone once */
    tc_touch(&ctx, TC_TOUCH_DOWN, 4, hold_x, 0.5f);
    o = tc_update(&ctx, DT);
    CHECK(o->look_edge == 0 && o->look_dx == 0.0f, "Touch landing in the edge zone does not auto-turn");
    tc_touch(&ctx, TC_TOUCH_MOVE, 4, 0.75f, 0.5f);
    tc_update(&ctx, DT);
    tc_touch(&ctx, TC_TOUCH_MOVE, 4, hold_x, 0.5f);
    tc_update(&ctx, DT);
    o = tc_update(&ctx, DT);
    CHECK(o->look_edge == 1 && o->look_dx > 0.0f, "Re-entering the zone arms edge-turn");
    tc_touch(&ctx, TC_TOUCH_UP, 4, hold_x, 0.5f);
    o = tc_update(&ctx, DT);
    CHECK(o->look_edge == 0 && o->look_dx == 0.0f, "Lifting stops edge-turn");
}

static void test_weapon_switch_and_hud_toggle(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);

    int wpn = find_btn(&ctx, TC_ACTION_WEAPON_NEXT);
    CHECK(wpn >= 0, "FPS Two-Thumb preset includes Weapon Next button");
    CHECK(ctx.eff.buttons[wpn].pos[0] > 0.80f && ctx.eff.buttons[wpn].pos[1] < 0.35f,
          "Two-Thumb Weapon button sits in upper-right clear of center sightline");
    CHECK(strcmp(tc_action_name(TC_ACTION_WEAPON_NEXT), "Weapon Next") == 0, "Weapon Next action name");
    CHECK(strcmp(tc_action_name(TC_ACTION_WEAPON_PREV), "Weapon Prev") == 0, "Weapon Prev action name");
    CHECK(strcmp(tc_action_name(TC_ACTION_HUD_TOGGLE), "HUD") == 0, "HUD Toggle action name");

    /* Tapping Weapon claims the touch (does not leak to look pad) and fires a 1-frame press edge */
    const float wx = ctx.eff.buttons[wpn].pos[0];
    const float wy = ctx.eff.buttons[wpn].pos[1];
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 71, wx, wy) == TC_CLAIM_BUTTON, "Weapon button claims touch");
    tc_touch(&ctx, TC_TOUCH_MOVE, 71, wx + 0.03f, wy);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->just_pressed[TC_ACTION_WEAPON_NEXT] && o->held[TC_ACTION_WEAPON_NEXT] &&
              approx(o->look_dx, 0.0f, 1e-6f) && approx(o->look_dy, 0.0f, 1e-6f),
          "Weapon tap triggers rising edge without moving look camera");
    tc_touch(&ctx, TC_TOUCH_UP, 71, wx, wy);
    o = tc_update(&ctx, DT);
    CHECK(!o->just_pressed[TC_ACTION_WEAPON_NEXT] && o->just_released[TC_ACTION_WEAPON_NEXT],
          "Weapon edge clears on release");

    /* Claw preset also has Weapon Next clear of upper-right Jump/Crouch and lower-right Fire */
    tc_set_preset(&ctx, TC_PRESET_FPS_CLAW);
    int cwpn = find_btn(&ctx, TC_ACTION_WEAPON_NEXT);
    CHECK(cwpn >= 0 && ctx.eff.buttons[cwpn].pos[0] > 0.80f &&
              ctx.eff.buttons[cwpn].pos[1] > 0.35f && ctx.eff.buttons[cwpn].pos[1] < 0.62f,
          "FPS Claw preset includes Weapon Next button in open mid-right slot");

    /* Host-added HUD toggle action fires edge cleanly */
    tc_button_cfg_t hud;
    tc_button_cfg_defaults(&hud);
    hud.action = TC_ACTION_HUD_TOGGLE;
    hud.shape  = TC_SHAPE_RRECT;
    hud.pos[0] = 0.55f;
    hud.pos[1] = 0.05f;
    hud.half_w = 0.06f;
    hud.radius = 0.032f;
    int hidx = tc_layout_add_button(&ctx.layout, &hud);
    tc_rebuild(&ctx);
    CHECK(hidx >= 0, "Added HUD toggle button");
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 72, ctx.eff.buttons[hidx].pos[0], ctx.eff.buttons[hidx].pos[1]) == TC_CLAIM_BUTTON,
          "HUD toggle claims touch");
    o = tc_update(&ctx, DT);
    CHECK(o->just_pressed[TC_ACTION_HUD_TOGGLE] != 0, "HUD toggle emits rising edge");
    tc_touch(&ctx, TC_TOUCH_UP, 72, 0.55f, 0.05f);
    tc_update(&ctx, DT);
}

static void test_ads_toggle_and_mobile_fps_qol(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    const float sx = sx_of(&ctx);

    /* 1. ADS defaults to TOGGLE in FPS presets; helpers allow clean exit and Toggle<->Hold switching */
    int ads = find_btn(&ctx, TC_ACTION_ALT_FIRE);
    CHECK(ads >= 0 && ctx.eff.buttons[ads].behavior == TC_BEHAVIOR_TOGGLE,
          "FPS Two-Thumb ADS button defaults to TOGGLE");
    const float ax = ctx.eff.buttons[ads].pos[0];
    const float ay = ctx.eff.buttons[ads].pos[1];

    tc_touch(&ctx, TC_TOUCH_DOWN, 1, ax, ay);
    tc_touch(&ctx, TC_TOUCH_UP, 1, ax, ay);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_ALT_FIRE] && o->just_pressed[TC_ACTION_ALT_FIRE] &&
              tc_action_get_toggle(&ctx, TC_ACTION_ALT_FIRE) == 1,
          "First ADS tap latches ADS ON");

    /* Host clean exit (e.g. reload / weapon switch / reset) clears ADS toggle without touching other state */
    tc_action_set_toggle(&ctx, TC_ACTION_ALT_FIRE, 0);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_ALT_FIRE] && o->just_released[TC_ACTION_ALT_FIRE] &&
              tc_action_get_toggle(&ctx, TC_ACTION_ALT_FIRE) == 0,
          "tc_action_set_toggle(0) cleanly exits ADS");

    /* Tap ON then tap OFF */
    tc_touch(&ctx, TC_TOUCH_DOWN, 2, ax, ay);
    tc_touch(&ctx, TC_TOUCH_UP, 2, ax, ay);
    o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_ALT_FIRE], "Tap toggles ADS ON");
    tc_touch(&ctx, TC_TOUCH_DOWN, 3, ax, ay);
    tc_touch(&ctx, TC_TOUCH_UP, 3, ax, ay);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_ALT_FIRE], "Second tap toggles ADS OFF");

    /* Switch ADS to Momentary (Hold) via tc_set_action_behavior */
    tc_action_set_toggle(&ctx, TC_ACTION_ALT_FIRE, 1);
    CHECK(tc_set_action_behavior(&ctx, TC_ACTION_ALT_FIRE, TC_BEHAVIOR_MOMENTARY) == 1,
          "tc_set_action_behavior updates ADS button");
    CHECK(tc_action_get_toggle(&ctx, TC_ACTION_ALT_FIRE) == 0,
          "Switching to Momentary clears stale toggle latch");
    tc_touch(&ctx, TC_TOUCH_DOWN, 4, ax, ay);
    o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_ALT_FIRE], "Hold ADS active while touched");
    tc_touch(&ctx, TC_TOUCH_UP, 4, ax, ay);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_ALT_FIRE], "Hold ADS releases when finger lifts");

    /* Restore Toggle for secondary_action composition test */
    CHECK(tc_set_action_behavior(&ctx, TC_ACTION_ALT_FIRE, TC_BEHAVIOR_TOGGLE) == 1,
          "Restored ADS to TOGGLE");

    /* 2. 1-Tap ADS + Fire (secondary_action on Fire) + Drag-to-Aim + Toggle ADS coexistence */
    int fire = find_btn(&ctx, TC_ACTION_FIRE);
    CHECK(fire >= 0, "Fire button present");
    ctx.layout.buttons[fire].secondary_action = TC_ACTION_ALT_FIRE;
    tc_rebuild(&ctx);
    const float fx = ctx.eff.buttons[fire].pos[0];
    const float fy = ctx.eff.buttons[fire].pos[1];

    tc_touch(&ctx, TC_TOUCH_DOWN, 10, fx, fy);
    tc_touch(&ctx, TC_TOUCH_MOVE, 10, fx + 0.03f / sx, fy);
    o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_FIRE] && o->held[TC_ACTION_ALT_FIRE] &&
              o->just_pressed[TC_ACTION_ALT_FIRE] && o->look_dx > 0.0f,
          "1-Tap ADS+Fire holds both Fire and ADS while supporting drag-to-aim");
    tc_touch(&ctx, TC_TOUCH_UP, 10, fx + 0.03f / sx, fy);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_FIRE] && !o->held[TC_ACTION_ALT_FIRE] && o->just_released[TC_ACTION_ALT_FIRE],
          "Releasing 1-Tap ADS+Fire exits fire-triggered ADS when toggle is off");

    /* If manual ADS toggle is ON, releasing Fire preserves manual ADS toggle */
    tc_action_set_toggle(&ctx, TC_ACTION_ALT_FIRE, 1);
    tc_update(&ctx, DT);
    tc_touch(&ctx, TC_TOUCH_DOWN, 11, fx, fy);
    tc_update(&ctx, DT);
    tc_touch(&ctx, TC_TOUCH_UP, 11, fx, fy);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_FIRE] && o->held[TC_ACTION_ALT_FIRE],
          "Manual ADS toggle stays ON after releasing 1-Tap ADS+Fire");
    tc_action_set_toggle(&ctx, TC_ACTION_ALT_FIRE, 0);
    tc_update(&ctx, DT);

    /* 3. Walk-forward / Sprint-Lock removed: dragging past upper rim & releasing recenters cleanly */
    const float r  = ctx.eff.sticks[0].radius;
    const float x0 = 0.20f, y0 = 0.72f;
    tc_touch(&ctx, TC_TOUCH_DOWN, 20, x0, y0);
    tc_touch(&ctx, TC_TOUCH_MOVE, 20, x0, y0 - r * 1.45f);
    o = tc_update(&ctx, DT);
    CHECK(o->stick[0].active && approx(o->stick[0].y, 1.0f, 1e-5f) && o->held[TC_ACTION_SPRINT],
          "Dragging past upper rim drives forward + outer-ring sprint while held");
    tc_draw_list_t dl;
    tc_build_draw_list(&ctx, &dl);
    int found_lock_label = 0;
    for (int i = 0; i < dl.count; ++i) {
        if (strcmp(dl.items[i].label, "Lock") == 0) {
            found_lock_label = 1;
        }
    }
    CHECK(!found_lock_label, "No walk-forward lock badge in draw list");

    /* Releasing past upper rim immediately recenters stick with zero walk-forward lock */
    tc_touch(&ctx, TC_TOUCH_UP, 20, x0, y0 - r * 1.45f);
    o = tc_update(&ctx, DT);
    CHECK(!o->stick[0].active && approx(o->stick[0].x, 0.0f, 1e-5f) && approx(o->stick[0].y, 0.0f, 1e-5f) &&
              !o->held[TC_ACTION_SPRINT],
          "Releasing past upper rim recenters stick immediately (no walk-forward lock)");

    /* 4. TC_ACTION_GYRO_TOGGLE action name & press/release */
    CHECK(strcmp(tc_action_name(TC_ACTION_GYRO_TOGGLE), "Gyro") == 0, "Gyro action name");
    tc_button_cfg_t gb;
    tc_button_cfg_defaults(&gb);
    gb.action = TC_ACTION_GYRO_TOGGLE;
    gb.shape  = TC_SHAPE_RRECT;
    gb.pos[0] = 0.91f;
    gb.pos[1] = 0.052f;
    gb.half_w = 0.06f;
    gb.radius = 0.032f;
    int gidx = tc_layout_add_button(&ctx.layout, &gb);
    tc_rebuild(&ctx);
    CHECK(gidx >= 0, "Added Gyro touch button");
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 30, ctx.eff.buttons[gidx].pos[0], ctx.eff.buttons[gidx].pos[1]) == TC_CLAIM_BUTTON,
          "Gyro pill claims touch");
    o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_GYRO_TOGGLE] && o->just_pressed[TC_ACTION_GYRO_TOGGLE],
          "Gyro pill reports held & just_pressed");
    tc_touch(&ctx, TC_TOUCH_UP, 30, 0.91f, 0.052f);
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_GYRO_TOGGLE] && o->just_released[TC_ACTION_GYRO_TOGGLE],
          "Gyro pill releases cleanly");
}

static void test_release_to_fire(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    const float sx   = sx_of(&ctx);
    const int   fire = find_btn(&ctx, TC_ACTION_FIRE);
    CHECK(fire >= 0, "Two-thumb preset has Fire");
    CHECK(tc_set_action_behavior(&ctx, TC_ACTION_FIRE, TC_BEHAVIOR_RELEASE) == 1,
          "Switched Fire to TC_BEHAVIOR_RELEASE");
    const float fx = ctx.eff.buttons[fire].pos[0];
    const float fy = ctx.eff.buttons[fire].pos[1];

    /* 1. Press arms without firing, allows drag-to-aim, draw list marks armed */
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 1, fx, fy) == TC_CLAIM_BUTTON, "Release-to-fire claims press");
    tc_touch(&ctx, TC_TOUCH_MOVE, 1, fx + 0.04f / sx, fy - 0.02f);
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->armed[TC_ACTION_FIRE] && tc_action_armed(&ctx, TC_ACTION_FIRE), "Fire armed while held");
    CHECK(!o->held[TC_ACTION_FIRE] && !o->just_pressed[TC_ACTION_FIRE], "Does NOT fire on press");
    CHECK(o->look_active && o->look_dx > 0.0f && o->look_dy > 0.0f, "Drag-to-aim works while armed");

    tc_draw_list_t dl;
    tc_build_draw_list(&ctx, &dl);
    int armed_draw = 0;
    for (int i = 0; i < dl.count; ++i) {
        if (dl.items[i].kind == TC_DRAW_BUTTON && dl.items[i].index == fire && dl.items[i].armed) {
            armed_draw = 1;
        }
    }
    CHECK(armed_draw, "Draw list marks Fire button as armed");

    /* 2. Clean release emits a 1-frame fire pulse */
    tc_touch(&ctx, TC_TOUCH_UP, 1, fx + 0.04f / sx, fy - 0.02f);
    o = tc_update(&ctx, DT);
    CHECK(!o->armed[TC_ACTION_FIRE] && o->held[TC_ACTION_FIRE] && o->just_pressed[TC_ACTION_FIRE],
          "Clean release fires 1-frame shot");
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_FIRE] && !o->just_pressed[TC_ACTION_FIRE] && o->just_released[TC_ACTION_FIRE],
          "Fire pulse clears cleanly on next frame");

    /* 3. Quick sub-frame tap (DOWN + UP before update) fires with zero dropped shots */
    tc_touch(&ctx, TC_TOUCH_DOWN, 2, fx, fy);
    tc_touch(&ctx, TC_TOUCH_UP, 2, fx, fy);
    o = tc_update(&ctx, DT);
    CHECK(o->held[TC_ACTION_FIRE] && o->just_pressed[TC_ACTION_FIRE], "Sub-frame tap fires cleanly");
    tc_update(&ctx, DT);

    /* 4. OS CANCEL cancels armed shot without firing */
    tc_touch(&ctx, TC_TOUCH_DOWN, 3, fx, fy);
    o = tc_update(&ctx, DT);
    CHECK(o->armed[TC_ACTION_FIRE], "Armed before OS cancel");
    tc_touch(&ctx, TC_TOUCH_CANCEL, 3, fx, fy);
    o = tc_update(&ctx, DT);
    CHECK(!o->armed[TC_ACTION_FIRE] && !o->held[TC_ACTION_FIRE] && !o->just_pressed[TC_ACTION_FIRE],
          "TC_TOUCH_CANCEL cancels armed shot without firing");

    /* 5. Opening Menu (tc_reset_all) cancels armed shot without firing */
    tc_touch(&ctx, TC_TOUCH_DOWN, 4, fx, fy);
    tc_update(&ctx, DT);
    tc_reset_all(&ctx);
    o = tc_update(&ctx, DT);
    CHECK(!o->armed[TC_ACTION_FIRE] && !o->held[TC_ACTION_FIRE] && !o->just_pressed[TC_ACTION_FIRE],
          "tc_reset_all cancels armed shot without firing");

    /* 6. Weapon switch while holding (tc_cancel_action) cancels armed shot without dropping move stick */
    tc_touch(&ctx, TC_TOUCH_DOWN, 5, 0.20f, 0.72f); /* Move stick */
    tc_touch(&ctx, TC_TOUCH_DOWN, 6, fx, fy);       /* Armed Fire */
    o = tc_update(&ctx, DT);
    CHECK(o->stick[0].active && o->armed[TC_ACTION_FIRE], "Stick active and Fire armed");
    CHECK(tc_cancel_action(&ctx, TC_ACTION_FIRE) == 1, "tc_cancel_action cancels Fire pointer");
    o = tc_update(&ctx, DT);
    CHECK(o->stick[0].active && !o->armed[TC_ACTION_FIRE] && !o->held[TC_ACTION_FIRE] && !o->just_pressed[TC_ACTION_FIRE],
          "Weapon switch cancels armed Fire without firing and keeps move stick active");
    tc_touch(&ctx, TC_TOUCH_UP, 6, fx, fy); /* Stale UP after cancel must not fire */
    o = tc_update(&ctx, DT);
    CHECK(!o->just_pressed[TC_ACTION_FIRE], "Stale UP after cancel never fires");
    tc_reset_all(&ctx);
    tc_update(&ctx, DT);

    /* 7. Disabling release-to-fire restores standard press-to-fire */
    CHECK(tc_set_action_behavior(&ctx, TC_ACTION_FIRE, TC_BEHAVIOR_MOMENTARY) == 1,
          "Restored Fire to TC_BEHAVIOR_MOMENTARY");
    tc_touch(&ctx, TC_TOUCH_DOWN, 7, fx, fy);
    o = tc_update(&ctx, DT);
    CHECK(!o->armed[TC_ACTION_FIRE] && o->held[TC_ACTION_FIRE] && o->just_pressed[TC_ACTION_FIRE],
          "Momentary Fire fires immediately on press");
    tc_touch(&ctx, TC_TOUCH_UP, 7, fx, fy);
    tc_update(&ctx, DT);
}

static void test_contextual_dash_and_layout_overrides(void) {
    tc_ctx_t ctx;
    phone_ctx(&ctx, TC_PRESET_FPS_TWO_THUMB);
    const float sx = sx_of(&ctx);

    /* 1. Contextual Dash button visibility & input gating */
    tc_button_cfg_t dash;
    tc_button_cfg_defaults(&dash);
    dash.action  = TC_ACTION_CUSTOM1;
    dash.pos[0]  = 0.675f;
    dash.pos[1]  = 0.86f;
    dash.radius  = 0.065f;
    dash.enabled = 0; /* Hidden when Dash disabled/unavailable */
    int didx = tc_layout_add_button(&ctx.layout, &dash);
    tc_rebuild(&ctx);
    CHECK(didx >= 0, "Added contextual Dash button");

    tc_draw_list_t dl;
    tc_build_draw_list(&ctx, &dl);
    int found_dash = 0;
    for (int i = 0; i < dl.count; ++i) {
        if (dl.items[i].kind == TC_DRAW_BUTTON && dl.items[i].index == didx) {
            found_dash = 1;
        }
    }
    CHECK(!found_dash, "Disabled Dash omitted from draw list");
    CHECK(!tc_button_hit(&ctx, didx, 0.675f, 0.86f), "Disabled Dash fails hit test");
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 1, 0.675f, 0.86f) == TC_CLAIM_LOOK,
          "Touch over hidden Dash falls through to look pad");
    tc_touch(&ctx, TC_TOUCH_UP, 1, 0.675f, 0.86f);
    tc_update(&ctx, DT);

    /* Enable Dash: appears in draw list and claims touches */
    CHECK(tc_set_action_enabled(&ctx, TC_ACTION_CUSTOM1, 1) == 1, "Enabled Dash via tc_set_action_enabled");
    tc_build_draw_list(&ctx, &dl);
    found_dash = 0;
    for (int i = 0; i < dl.count; ++i) {
        if (dl.items[i].kind == TC_DRAW_BUTTON && dl.items[i].index == didx) {
            found_dash = 1;
        }
    }
    CHECK(found_dash && tc_button_hit(&ctx, didx, 0.675f, 0.86f), "Enabled Dash drawn and hit-tested");
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 2, 0.675f, 0.86f) == TC_CLAIM_BUTTON, "Enabled Dash claims touch");
    const tc_output_t* o = tc_update(&ctx, DT);
    CHECK(o->just_pressed[TC_ACTION_CUSTOM1], "Dash emits press when enabled");
    CHECK(tc_set_action_enabled(&ctx, TC_ACTION_CUSTOM1, 0) == 1, "Disabling held Dash releases it");
    o = tc_update(&ctx, DT);
    CHECK(!o->held[TC_ACTION_CUSTOM1] && o->just_released[TC_ACTION_CUSTOM1], "Held Dash released on disable");

    /* 2. Per-control layout overrides: position, scale, opacity, clamping, hit-testing, reset */
    tc_settings_t st = ctx.settings;
    st.safe_left     = 0.05f;
    st.safe_right    = 0.05f;
    st.safe_top      = 0.04f;
    st.safe_bottom   = 0.04f;
    st.opacity       = 1.0f;
    tc_set_settings(&ctx, &st);

    const int jump    = find_btn(&ctx, TC_ACTION_JUMP);
    const float base_jx = ctx.layout.buttons[jump].pos[0];
    const float base_jy = ctx.layout.buttons[jump].pos[1];
    const float base_jr = ctx.layout.buttons[jump].radius;

    /* Out-of-bounds position and out-of-range scale/opacity are safely clamped */
    tc_control_override_t ov;
    tc_control_override_defaults(&ov);
    ov.has_pos = 1;
    ov.pos[0]  = 1.5f;   /* Way off right edge */
    ov.pos[1]  = -0.5f;  /* Way off top edge */
    ov.scale   = 5.0f;   /* Above TC_OVERRIDE_SCALE_MAX (1.80) */
    ov.opacity = 0.05f;  /* Below TC_OVERRIDE_OPACITY_MIN (0.25) */
    CHECK(tc_set_button_override(&ctx, jump, &ov), "Applied out-of-range Jump override");

    tc_control_override_t got;
    CHECK(tc_get_button_override(&ctx, jump, &got) && approx(got.scale, TC_OVERRIDE_SCALE_MAX, 1e-5f) &&
              approx(got.opacity, TC_OVERRIDE_OPACITY_MIN, 1e-5f),
          "Override scale & opacity clamped to [0.50..1.80] and [0.25..1.00]");
    const tc_button_cfg_t* jb = &ctx.eff.buttons[jump];
    CHECK(approx(jb->radius, base_jr * TC_OVERRIDE_SCALE_MAX, 1e-5f), "Button scaled to 1.80x");
    CHECK(jb->pos[0] + jb->radius / sx <= 0.95f + 1e-4f && jb->pos[1] - jb->radius >= 0.04f - 1e-4f,
          "Overridden button clamped inside safe screen bounds");

    /* Custom mid-screen position + 1.5x scale: hit-test works at custom position/scale */
    ov.has_pos = 1;
    ov.pos[0]  = 0.60f;
    ov.pos[1]  = 0.45f;
    ov.scale   = 1.50f;
    ov.opacity = 0.50f;
    CHECK(tc_set_button_override(&ctx, jump, &ov), "Moved Jump to (0.60, 0.45) at 1.5x");
    CHECK(!tc_button_hit(&ctx, jump, base_jx, base_jy), "Old default position no longer hits");
    CHECK(tc_button_hit(&ctx, jump, 0.60f, 0.45f), "New overridden center hits");
    CHECK(tc_button_hit(&ctx, jump, 0.60f + (base_jr * 1.40f) / sx, 0.45f),
          "Expanded 1.5x radius hits past original radius");

    /* Editor hit-test selects the moved button and stick */
    int is_stick = -1, hit_idx = -1;
    CHECK(tc_hit_test_control(&ctx, 0.60f, 0.45f, &is_stick, &hit_idx) && is_stick == 0 && hit_idx == jump,
          "tc_hit_test_control selects overridden button");

    /* Draw list applies per-control opacity */
    tc_build_draw_list(&ctx, &dl);
    float jump_alpha = 1.0f;
    for (int i = 0; i < dl.count; ++i) {
        if (dl.items[i].kind == TC_DRAW_BUTTON && dl.items[i].index == jump) {
            jump_alpha = dl.items[i].alpha;
        }
    }
    CHECK(jump_alpha <= 0.50f * 0.50f + 1e-4f, "Per-control opacity scales draw item alpha");

    /* Relocated stick expands region and is selectable */
    tc_control_override_t sov;
    tc_control_override_defaults(&sov);
    sov.has_pos = 1;
    sov.pos[0]  = 0.30f;
    sov.pos[1]  = 0.22f; /* Above default floating region y0=0.25 */
    sov.scale   = 0.75f;
    sov.opacity = 0.80f;
    CHECK(tc_set_stick_override(&ctx, 0, &sov), "Applied Move Stick override");
    CHECK(tc_hit_test_control(&ctx, 0.30f, 0.22f, &is_stick, &hit_idx) && is_stick == 1 && hit_idx == 0,
          "tc_hit_test_control selects relocated Move Stick");
    CHECK(tc_touch(&ctx, TC_TOUCH_DOWN, 9, 0.30f, 0.22f) == TC_CLAIM_STICK,
          "Touching relocated stick activates it even above default region");
    tc_touch(&ctx, TC_TOUCH_UP, 9, 0.30f, 0.22f);
    tc_update(&ctx, DT);

    /* Left-handed mirror + tc_screen_to_override_pos round-trip */
    st.left_handed = 1;
    tc_set_settings(&ctx, &st);
    float mapped[2] = { 0.0f, 0.0f };
    tc_screen_to_override_pos(&ctx, 0.25f, 0.60f, mapped);
    CHECK(approx(mapped[0], 0.75f, 1e-5f) && approx(mapped[1], 0.60f, 1e-5f),
          "tc_screen_to_override_pos mirrors X when left-handed");
    st.left_handed = 0;
    tc_set_settings(&ctx, &st);

    /* Reset one & reset all */
    CHECK(tc_reset_button_override(&ctx, jump), "Reset Jump override");
    CHECK(approx(ctx.eff.buttons[jump].radius, base_jr, 1e-5f), "Jump restored to default radius");
    CHECK(approx(ctx.eff.sticks[0].center[1], 0.22f, 1e-5f), "Stick override untouched by button reset");
    tc_reset_all_overrides(&ctx);
    CHECK(approx(ctx.eff.sticks[0].center[0], ctx.layout.sticks[0].center[0], 1e-5f) &&
              approx(ctx.eff.sticks[0].radius, ctx.layout.sticks[0].radius, 1e-5f),
          "tc_reset_all_overrides restores all controls to defaults");
}

int main(void) {
    test_multitouch_isolation();
    test_stick_math();
    test_fpv_throttle();
    test_drag_to_aim();
    test_edge_flags();
    test_safe_area_and_customization();
    test_cancel_and_reset();
    test_aspect_hit_testing();
    test_presets();
    test_look_filters();
    test_draw_list();
    test_throttle_overtravel();
    test_look_variable_dt();
    test_unclaimed_and_input_ranges();
    test_live_rebuild();
    test_claw_aim_isolation();
    test_fpv_no_spike_and_shared_actions();
    test_ring_hysteresis_and_mirror_parity();
    test_look_accel_curve();
    test_look_accel_frame_rate();
    test_look_edge_turn();
    test_weapon_switch_and_hud_toggle();
    test_ads_toggle_and_mobile_fps_qol();
    test_release_to_fire();
    test_contextual_dash_and_layout_overrides();

    if (g_failures > 0) {
        fprintf(stderr, "touch_controls tests: %d failure(s)\n", g_failures);
        return 1;
    }
    printf("touch_controls tests: ALL PASSED (25 suites)\n");
    return 0;
}
