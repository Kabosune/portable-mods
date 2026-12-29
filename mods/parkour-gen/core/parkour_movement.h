/*
 * parkour_movement.h - The movement every parkour course is built and tuned for: Titanfall 2, without the
 * later comforts that would make the courses easier. Used by the host and by the tests alike.
 */
#ifndef PARKOUR_MOVEMENT_H
#define PARKOUR_MOVEMENT_H

#include "qm_physics.h"

static inline void pkg_movement_params(qm_params_t* p) {
    qm_preset_defaults(QM_PRESET_TITANFALL2_CLASSIC, p); /* the courses are planned for these numbers, not the newer Titanfall 2 preset */
    p->wall_coyote_sec = 0.0f;  /* a wall jump needs the wall */
    p->slide_no_cooldown = 0;   /* one slide boost per 2 s */
}

#endif /* PARKOUR_MOVEMENT_H */
