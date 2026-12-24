// SPDX-License-Identifier: GPL-3.0-only
/*
 * wsa_motion.h - Private: what Animations: Full adds on top of the ported player in web_swing_anim.c. New work for
 * this module, not part of Web Shooters. Classic and Minimal never come here.
 *
 * In the order of a frame:  wsm_choose   which move (wsa_moves.h) plays instead of the ported clip, if any
 *                           wsm_up       how the body leans, by the forces on it
 *                           wsm_pose     the move's pose: swings by the place on the arc, flying by the speed
 *                           wsm_follow   weight: every joint follows its pose on its own spring, pulled by g-force and wind
 *                           wsm_head     the eyes and head look at something
 *                           wsm_hands    fingers
 */
#ifndef WSA_MOTION_H
#define WSA_MOTION_H

#include "wsa_math.h"
#include "wsa_moves.h"

enum { WSM_NONE = -1, WSM_AIR = WSM_COUNT }; /* WSM_AIR: flying, mixed from the a_ loops */

/* web_swing_anim.c: a pose out of baked keys, x = 0..1 through them */
void wsa_key_pose(const wsa_clip_data_t* c, const int16_t (*key)[WSA_KEY_VALUES], float x, wsa_body_t* p);

int  wsm_choose(wsa_state_t* a, const ws_state_t* w, const ws_output_t* o, int clip, float dt);
void wsm_off(wsa_state_t* a);
vec  wsm_up(const wsa_state_t* a, const ws_state_t* w, vec up);
void wsm_pose(const wsa_state_t* a, int move, wsa_body_t* p);
void wsm_follow(wsa_state_t* a, const ws_state_t* w, const ws_output_t* o, int clip, float dt);
void wsm_head(const wsa_state_t* a, chain_t* c, float free_);
void wsm_look(wsa_state_t* a, const ws_state_t* w, const ws_output_t* o, float dt);
void wsm_hands(const wsa_state_t* a, const float grip[2], wsa_output_t* out);
int  wsm_on_ground(int move);

#endif /* WSA_MOTION_H */
