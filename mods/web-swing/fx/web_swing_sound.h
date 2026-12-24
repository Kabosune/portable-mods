// SPDX-License-Identifier: GPL-3.0-only
/*
 * web_swing_sound.h - The sounds of web_swing, worked out sample by sample from noise and sines. Pure C11, no
 * allocation, no files. Optional. Feed it the swing's events and the loop volumes of web_swing_fx.h; play what it renders.
 *
 * Ported from the synthesiser in src/sound.c of Web Shooters (see SOURCE.txt). What sounds when, and how each loop
 * follows the swing, is dreddsy's GTA-6-Webshooters (GPL-3.0); none of its or any game's sound files are used.
 */
#ifndef WEB_SWING_SOUND_H
#define WEB_SWING_SOUND_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { WSS_VOICES = 12, WSS_LOOPS = 6 };

typedef struct wss_filter { float low, band; } wss_filter_t;
typedef struct wss_state {
    int   rate;
    struct { int layer; float t, pitch, phase, gain; wss_filter_t f; } voice[WSS_VOICES]; /* layer 0 = free */
    struct { float vol, want, slow, grit, sway, pan; wss_filter_t a, b; } loop[WSS_LOOPS];
    uint32_t rnd;
    float t;
} wss_state_t;

void wss_init(wss_state_t* state, int sample_rate); /* 8000..192000, else 48000 */

/* On the thread that renders. events: ws_output_t.events of one step. loops: wsf_scene_t.loop; NULL = silence. */
void wss_events(wss_state_t* state, uint32_t events);
void wss_loops(wss_state_t* state, const float loops[WSS_LOOPS]);

/* Interleaved stereo. volume: 0..2, 1 = normal. */
void wss_render(wss_state_t* state, int16_t* out, int frames, float volume);

int wss_sounding(const wss_state_t* state); /* 0 once everything has rung out */

#ifdef __cplusplus
}
#endif

#endif /* WEB_SWING_SOUND_H */
