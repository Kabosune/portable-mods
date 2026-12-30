// SPDX-License-Identifier: GPL-3.0-only
// Web Shooters: the interface between its parts. Metres, seconds, radians, y up. Positions of Link are at his FEET.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { float x, y, z; } V3;

// ---- supplied by the game side (game.c), faked by the PC tests ----
enum { WEB_RAY_SOLID = 1, WEB_RAY_TARGET = 2 };        // what a body collides with / what a web can stick to
typedef struct { V3 pos, normal; float dist; uint64_t actor; } WebHit; // actor: 0 = the fixed world, else a movable actor
bool web_ray(V3 from, V3 to, int kind, WebHit *hit);   // never hits Link himself
bool web_actor_to_world(uint64_t actor, V3 local, V3 *world); // false: the actor is gone
bool web_actor_to_local(uint64_t actor, V3 world, V3 *local);
void web_log(const char *fmt, ...);
uint64_t web_ticks(void);                              // the system's clock
float web_seconds(uint64_t ticks);                     // ticks of it as time: its speed is asked for, never assumed
// What the mod itself takes, for the log: time since `start` goes on that account. The lower ones are parts of WEB_T_MOVE
enum { WEB_T_FRAME, WEB_T_INPUT, WEB_T_MOVE, WEB_T_MODEL, WEB_T_VIEW, WEB_T_DRAW, WEB_T_EVENTS, WEB_T_CORE = WEB_T_EVENTS, WEB_T_RAYS, WEB_T_POSE, WEB_T_WEBS, WEB_T_SOUND, WEB_T_COUNT };
void web_spent(int account, uint64_t start);           // any thread
extern uint32_t web_rects;                             // in strand.c: rectangles drawn so far

// ---- swing core (swing.c): no game calls except the ones above, no allocation, no libc beyond what the SDK has ----
typedef enum { WEB_OFF, WEB_READY, WEB_SWING, WEB_AIR, WEB_SKID } WebMode;
typedef struct {
    float dt;
    V3 pos, vel, fwd;                 // Link as the game has him
    float body_h;                     // his height: child and adult differ
    V3 cam_pos, cam_f, cam_r, cam_u;  // the game's own camera this frame, before the mod changes it
    float cam_fov;                    // vertical
    float stick_x, stick_y;           // -1..1, right and forward
    bool fire_held, jump_pressed, toggle_pressed, camera_toggle_pressed;
    bool allowed;                     // false in cutscenes, menus, talking, loading, swimming, riding ...: let go at once
} WebIn;

enum { WEB_EV_EQUIP = 1, WEB_EV_UNEQUIP = 2, WEB_EV_FIRE = 4, WEB_EV_SWING_START = 8, WEB_EV_CANNOT = 16,
       WEB_EV_RELEASE = 32, WEB_EV_LAND = 64, WEB_EV_HIT = 128, WEB_EV_ATTACH_WALL = 256 };
typedef struct { bool on; V3 from, to, normal; int hand; float age; bool loose; } WebStrand; // hand 0 right, 1 left
typedef struct {
    WebMode mode;
    bool holds_link;                  // the mod moves Link this frame: use pos / vel / fwd / up
    bool safe_fall;                   // no fall damage right now
    V3 pos, vel, fwd, up;
    int clip; float clip_phase, clip_time, clip_blend; bool clip_loop; // WebClip, -1 = the game's own animation
    WebStrand strand[2];              // [0] the live web, [1] the one just let go
    bool aim_ok; V3 aim;              // where a web would stick now
    uint32_t events; V3 event_pos, event_normal;
    float loop_vertical, loop_horizontal, loop_rope, loop_speed, loop_lowest, loop_skid; // sound loop volumes 0..1
    bool cam_on; V3 cam_offset; float cam_fov;  // added to the game's camera, already kept out of walls
} WebOut;
#define WEB_TUNE_IN_WEB_H
typedef struct { float scale, range, strength, gravity, wait, camera; } WebTune; // all 1 = the original; camera 0 = off
extern WebTune web_tune;          // in swing.c; the settings page writes it
void web_core_reset(void);
void web_core_step(const WebIn *in, WebOut *out);

// ---- clips: the original's ids. X(id, length in s, loops). Lengths come from the original's converter/clips.py ----
// The list lives in clips.h (made by the animation part); WebClip is generated from it.

// ---- animation (anim.c) ----
bool web_anim_init(void);
void web_anim_apply(uint64_t link_actor, const WebOut *out);  // after the game posed him, before he is drawn
bool web_anim_hand(int hand, V3 *world);                      // where the web leaves the wrist
bool web_anim_elbow(int hand, V3 *world);                     // the elbow of that arm; false when unknown
bool web_anim_root(V3 *world);                                // where his model stood when those two were measured
uint32_t web_anim_count(void);                                // how often his pose was worked out so far
void web_anim_release(uint64_t link_actor);                   // his model gets the game's own function table back

// ---- webs, web shooters, effects (strand.c) and sounds (sound.c) ----
bool web_strand_init(void);
void web_strand_draw(const WebOut *out, const V3 hand[2]);
bool web_sound_init(void);
void web_sound_tick(const WebOut *out, float volume);
