// SPDX-License-Identifier: MIT
/*
 * gear_tricks.h - Which trick to show when the player lets go of a cable.
 *
 * It depends on where in the arc that was. Each place has a few tricks, dealt like a shuffled deck: none comes back
 * before the others of its place had their turn, and never the same one twice in a row. It only picks. The tricks are
 * clips of mods/swing-poses, and nothing here moves the player.
 *
 * The picking is that of Web Swing (MIT, Copyright (c) 2026 Web Swing contributors), rewritten in C. None of its
 * animations are used. Pure C11, no allocation, no globals.
 */
#ifndef GEAR_TRICKS_H
#define GEAR_TRICKS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum gk_place {
    GK_START, /* The cable still pulls far ahead */
    GK_BACK,  /* On the way down */
    GK_MID,   /* At the bottom */
    GK_LOW,   /* On the way up, close to the ground: also the short ones for whenever there is little time */
    GK_HIGH,  /* On the way up */
    GK_TOP,   /* At the end of the arc, or over an edge: the big ones */
    GK_PLACES
} gk_place_t;

/* Zeroes are a fresh deck. */
typedef struct gk_deck {
    uint32_t dealt[GK_PLACES]; /* Bits of the tricks that are gone */
    int      last;             /* Clip + 1, 0 = none yet */
} gk_deck_t;

/* Degrees along the arc: -90 = the hook is level ahead, 0 = right above, 90 = level behind. dir: the way of the flight, any length */
float      gk_arc(const float hook[3], const float body[3], const float dir[3]);
gk_place_t gk_place(float arc_deg, float ground_gap);
int        gk_count(gk_place_t place);
int        gk_clip(gk_place_t place, int i); /* sp_clip_t, or -1 */
int        gk_deal(gk_deck_t* deck, gk_place_t place, uint32_t random); /* The next clip. random: any number, a new one each time */

#ifdef __cplusplus
}
#endif

#endif /* GEAR_TRICKS_H */
