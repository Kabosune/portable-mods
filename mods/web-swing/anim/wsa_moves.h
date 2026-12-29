// SPDX-License-Identifier: GPL-3.0-only
/* Made by tools/bake.py from tools/moves.py (written by hand for this module). Don't edit. Private: wsa_motion.c plays them. */
#ifndef WSA_MOVES_H
#define WSA_MOVES_H

#include "wsa_clips.h"

typedef enum wsm_move {
    WSM_s_tap,
    WSM_s_run,
    WSM_s_ball,
    WSM_s_lazy,
    WSM_s_leap,
    WSM_s_twirl,
    WSM_s_low,
    WSM_s_skim,
    WSM_h_one,
    WSM_h_two,
    WSM_c_one,
    WSM_c_tuck,
    WSM_c_whip,
    WSM_c_two,
    WSM_c_low,
    WSM_t_layout,
    WSM_t_cork,
    WSM_t_gainer,
    WSM_t_stride,
    WSM_t_barrel,
    WSM_t_reach,
    WSM_t_double,
    WSM_t_grab,
    WSM_t_rest,
    WSM_t_wheel,
    WSM_t_hop,
    WSM_a_rise,
    WSM_a_float,
    WSM_a_fall,
    WSM_a_side,
    WSM_a_dive,
    WSM_a_spread,
    WSM_a_brace,
    WSM_a_leap,
    WSM_g_soft,
    WSM_g_hard,
    WSM_g_roll,
    WSM_COUNT
} wsm_move_t;

typedef struct wsm_move_data { wsa_clip_data_t keys; float seconds; const char* name; } wsm_move_data_t;

extern const wsm_move_data_t wsm_move_data[WSM_COUNT];
extern const int16_t wsm_move_key[][WSA_KEY_VALUES];

#endif /* WSA_MOVES_H */
