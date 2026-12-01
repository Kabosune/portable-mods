#include "aim_analytics.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AA_PI 3.14159265358979323846f

static float aa_clampf(float v, float lo, float hi) {
    if (!(v == v)) return lo;
    return v < lo ? lo : (v > hi ? hi : v);
}

static float aa_wrap_deg(float a) {
    while (a > 180.0f) a -= 360.0f;
    while (a < -180.0f) a += 360.0f;
    return a;
}

static int aa_octant_from_delta(float dx, float dy) {
    float ang = atan2f(dy, dx) * (180.0f / AA_PI); /* -180..+180, 0=+X(right), +90=+Y(up) */
    if (ang < 0.0f) ang += 360.0f;
    int idx = (int)floorf((ang + 22.5f) / 45.0f) & 7;
    return idx;
}

static void aa_copy_str(char* dst, size_t cap, const char* src) {
    if (!dst || cap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

const char* aa_skill_name(aa_skill_type_t skill) {
    switch (skill) {
    case AA_SKILL_STATIC_CLICKING:   return "Static Clicking";
    case AA_SKILL_DYNAMIC_CLICKING:  return "Dynamic Clicking";
    case AA_SKILL_PRECISE_TRACKING:  return "Precise Tracking";
    case AA_SKILL_REACTIVE_TRACKING: return "Reactive Tracking";
    case AA_SKILL_SPEED_SWITCHING:   return "Speed Switching";
    case AA_SKILL_EVASIVE_SWITCHING: return "Evasive Switching";
    case AA_SKILL_MOVEMENT_AIMING:   return "Movement Aiming";
    case AA_SKILL_DUEL:              return "1v1 Duel";
    default:                         return "Unknown";
    }
}

const char* aa_skill_key(aa_skill_type_t skill) {
    switch (skill) {
    case AA_SKILL_STATIC_CLICKING:   return "static_clicking";
    case AA_SKILL_DYNAMIC_CLICKING:  return "dynamic_clicking";
    case AA_SKILL_PRECISE_TRACKING:  return "precise_tracking";
    case AA_SKILL_REACTIVE_TRACKING: return "reactive_tracking";
    case AA_SKILL_SPEED_SWITCHING:   return "speed_switching";
    case AA_SKILL_EVASIVE_SWITCHING: return "evasive_switching";
    case AA_SKILL_MOVEMENT_AIMING:   return "movement_aiming";
    case AA_SKILL_DUEL:              return "duel";
    default:                         return "unknown";
    }
}

const char* aa_device_name(aa_input_device_t dev) {
    switch (dev) {
    case AA_DEV_KBM:     return "KB+Mouse";
    case AA_DEV_GAMEPAD: return "Gamepad";
    case AA_DEV_GYRO:    return "Gyro";
    case AA_DEV_TOUCH:   return "Touch";
    case AA_DEV_BOT:     return "Bot";
    default:             return "Unknown";
    }
}

const char* aa_octant_name(int octant) {
    static const char* kNames[AA_MAX_OCTANTS] = {
        "Right", "Up-Right", "Up", "Up-Left", "Left", "Down-Left", "Down", "Down-Right"
    };
    return kNames[octant & 7];
}

static aa_live_target_t* aa_find_target(aa_run_t* run, int target_id) {
    for (int i = 0; i < AA_MAX_ACTIVE_TARGETS; ++i) {
        if (run->targets[i].active && run->targets[i].target_id == target_id) {
            return &run->targets[i];
        }
    }
    return NULL;
}

static aa_live_target_t* aa_alloc_target(aa_run_t* run, int target_id) {
    aa_live_target_t* existing = aa_find_target(run, target_id);
    if (existing) return existing;
    for (int i = 0; i < AA_MAX_ACTIVE_TARGETS; ++i) {
        if (!run->targets[i].active) {
            memset(&run->targets[i], 0, sizeof(run->targets[i]));
            run->targets[i].active = 1;
            run->targets[i].target_id = target_id;
            return &run->targets[i];
        }
    }
    return &run->targets[0];
}

static const aa_live_target_t* aa_pick_primary_target(const aa_run_t* run, float aim_yaw, float aim_pitch) {
    const aa_live_target_t* best = NULL;
    float best_d2 = 1e18f;
    for (int i = 0; i < AA_MAX_ACTIVE_TARGETS; ++i) {
        const aa_live_target_t* t = &run->targets[i];
        if (!t->active || !t->visible) continue;
        if (t->primary) return t;
        float dx = aa_wrap_deg(t->yaw_deg - aim_yaw);
        float dy = t->pitch_deg - aim_pitch;
        float d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            best_d2 = d2;
            best = t;
        }
    }
    return best;
}

static void aa_begin_engagement(aa_run_t* run, const aa_live_target_t* tgt, double now_sec) {
    aa_engagement_state_t* e = &run->eng;
    memset(e, 0, sizeof(*e));
    e->active = 1;
    e->target_id = tgt->target_id;
    e->start_time = now_sec;
    e->start_aim[0] = run->have_prev_frame ? run->prev_aim[0] : 0.0f;
    e->start_aim[1] = run->have_prev_frame ? run->prev_aim[1] : 0.0f;
    e->tgt_start[0] = tgt->yaw_deg;
    e->tgt_start[1] = tgt->pitch_deg;
    e->tgt_size = (tgt->width_deg > 0.05f) ? tgt->width_deg : 1.0f;
    float dx = aa_wrap_deg(tgt->yaw_deg - e->start_aim[0]);
    float dy = tgt->pitch_deg - e->start_aim[1];
    e->init_dist_deg = hypotf(dx, dy);
    e->octant = aa_octant_from_delta(dx, dy);
    e->replay.valid = 1;
    e->replay.octant = e->octant;
}

static void aa_finalize_engagement(aa_run_t* run, double end_time, int killed) {
    aa_engagement_state_t* e = &run->eng;
    if (!e->active) return;

    run->engagements++;
    if (e->shots_fired > 0) {
        run->first_shot_engagements++;
        if (e->first_shot_hit) run->first_shot_hits++;
    }

    if (e->moved_toward && e->first_move_time >= e->start_time) {
        double rt_ms = (e->first_move_time - e->start_time) * 1000.0;
        if (rt_ms >= 30.0 && rt_ms <= 2500.0) {
            run->sum_reaction_ms += rt_ms;
            run->cnt_reaction++;
        }
    }

    double acq_s = -1.0;
    if (e->reached && e->acquire_time >= e->start_time) {
        acq_s = e->acquire_time - e->start_time;
    } else if (killed && end_time > e->start_time) {
        acq_s = end_time - e->start_time;
    }
    if (acq_s > 0.01 && acq_s < 10.0) {
        run->sum_acquire_ms += acq_s * 1000.0;
        run->cnt_acquire++;
    }

    if (killed && end_time > e->start_time) {
        double ttk_s = end_time - e->start_time;
        if (ttk_s > 0.01 && ttk_s < 15.0) {
            run->sum_ttk_ms += ttk_s * 1000.0;
            run->cnt_ttk++;
        }
    }

    /* Fitts' Law: ID = log2(D / W + 1), Throughput = ID / MT (bits/s) */
    if (e->init_dist_deg > e->tgt_size * 0.5f && e->tgt_size > 0.05f) {
        double id = log2((double)e->init_dist_deg / (double)e->tgt_size + 1.0);
        run->sum_fitts_id += id;
        run->cnt_fitts++;
        double mt = (killed && end_time > e->start_time) ? (end_time - e->start_time) : acq_s;
        if (mt > 0.04 && mt < 10.0) {
            run->sum_fitts_tp += id / mt;
            run->cnt_fitts_tp++;
        }
    }

    int oct = e->octant & 7;
    if (e->init_dist_deg > e->tgt_size * 0.75f) {
        run->oct_cnt[oct]++;
        if (e->overshot) {
            run->cnt_overshoot++;
            run->oct_over[oct]++;
        }
        if (e->undershot) {
            run->cnt_undershoot++;
            run->oct_under[oct]++;
        }
        float err = e->shots_fired > 0 ? e->last_shot_err_deg : e->max_overshoot_deg;
        run->oct_err_sum[oct] += (double)err;
    }

    run->sum_submovements += (double)e->submovements;
    run->cnt_submovements++;

    /* Evaluate worst-engagement severity and retain replay trace */
    float acq_ms = (acq_s > 0.0) ? (float)(acq_s * 1000.0) : 0.0f;
    float sev = e->max_overshoot_deg * 2.5f + e->last_shot_err_deg * 3.0f
              + (e->shots_fired > 0 && !e->first_shot_hit ? 8.0f : 0.0f)
              + (acq_ms / 150.0f) + (float)e->submovements * 1.2f;
    e->replay.severity = sev;
    e->replay.acquire_ms = acq_ms;
    e->replay.overshoot_deg = e->max_overshoot_deg;
    e->replay.shot_error_deg = e->last_shot_err_deg;
    e->replay.missed = (e->shots_fired > 0 && !e->first_shot_hit) ? 1 : 0;

    if (e->replay.count >= 4 && (!run->worst_replay.valid || sev > run->worst_replay.severity)) {
        run->worst_replay = e->replay;
    }

    e->active = 0;
}

void aa_run_begin(aa_run_t* run, aa_skill_type_t skill, const aa_settings_snapshot_t* settings,
                  double start_time_sec, float expected_duration_s) {
    if (!run) return;
    memset(run, 0, sizeof(*run));
    run->active = 1;
    run->skill = skill;
    if (settings) run->settings = *settings;
    run->start_time = start_time_sec;
    run->last_time = start_time_sec;
    run->expected_duration_s = (expected_duration_s > 1.0f) ? expected_duration_s : 30.0f;
}

void aa_on_target_spawn(aa_run_t* run, const aa_target_event_t* ev) {
    if (!run || !run->active || !ev) return;
    aa_live_target_t* t = aa_alloc_target(run, ev->target_id);
    t->active = 1;
    t->target_id = ev->target_id;
    t->spawn_time = ev->time_sec;
    t->yaw_deg = ev->yaw_deg;
    t->pitch_deg = ev->pitch_deg;
    t->vel_yaw = ev->vel_yaw_deg_s;
    t->vel_pitch = ev->vel_pitch_deg_s;
    t->prev_vel_yaw = ev->vel_yaw_deg_s;
    t->prev_vel_pitch = ev->vel_pitch_deg_s;
    t->width_deg = (ev->width_deg > 0.05f) ? ev->width_deg : 1.0f;
    t->height_deg = (ev->height_deg > 0.05f) ? ev->height_deg : t->width_deg;
    t->head_yaw_deg = ev->has_head ? ev->head_yaw_deg : ev->yaw_deg;
    t->head_pitch_deg = ev->has_head ? ev->head_pitch_deg : ev->pitch_deg;
    t->has_head = ev->has_head;
    t->visible = ev->visible;
    t->primary = ev->primary;

    if (ev->visible) {
        t->ever_visible = 1;
        if (run->skill == AA_SKILL_DUEL && run->have_prev_frame) {
            float dx = aa_wrap_deg(t->head_yaw_deg - run->prev_aim[0]);
            float dy = t->head_pitch_deg - run->prev_aim[1];
            run->sum_duel_xhair_err += (double)hypotf(dx, dy);
            run->cnt_duel_xhair++;
        }
    }

    if (!run->eng.active || ev->primary) {
        if (run->eng.active && run->eng.target_id != ev->target_id) {
            aa_finalize_engagement(run, ev->time_sec, 0);
        }
        if (ev->visible) {
            aa_begin_engagement(run, t, ev->time_sec);
        }
    }
}

void aa_on_target_update(aa_run_t* run, const aa_target_event_t* ev) {
    if (!run || !run->active || !ev) return;
    aa_live_target_t* t = aa_find_target(run, ev->target_id);
    if (!t) {
        aa_on_target_spawn(run, ev);
        return;
    }

    float prev_vx = t->vel_yaw;
    int was_visible = t->visible;

    t->prev_vel_yaw = t->vel_yaw;
    t->prev_vel_pitch = t->vel_pitch;
    t->yaw_deg = ev->yaw_deg;
    t->pitch_deg = ev->pitch_deg;
    t->vel_yaw = ev->vel_yaw_deg_s;
    t->vel_pitch = ev->vel_pitch_deg_s;
    if (ev->width_deg > 0.05f) t->width_deg = ev->width_deg;
    if (ev->height_deg > 0.05f) t->height_deg = ev->height_deg;
    t->head_yaw_deg = ev->has_head ? ev->head_yaw_deg : ev->yaw_deg;
    t->head_pitch_deg = ev->has_head ? ev->head_pitch_deg : ev->pitch_deg;
    t->has_head = ev->has_head;
    t->visible = ev->visible;
    t->primary = ev->primary;

    /* First time enemy becomes visible in duel -> crosshair placement error to head */
    if (!was_visible && ev->visible && !t->ever_visible) {
        t->ever_visible = 1;
        if (run->skill == AA_SKILL_DUEL && run->have_prev_frame) {
            float dx = aa_wrap_deg(t->head_yaw_deg - run->prev_aim[0]);
            float dy = t->head_pitch_deg - run->prev_aim[1];
            run->sum_duel_xhair_err += (double)hypotf(dx, dy);
            run->cnt_duel_xhair++;
        }
    }

    /* Detect target horizontal direction reversal for reactive tracking latency */
    if (ev->visible && fabsf(prev_vx) > 4.0f && fabsf(t->vel_yaw) > 4.0f && (prev_vx * t->vel_yaw < 0.0f)) {
        run->waiting_reversal = 1;
        run->reversal_time = ev->time_sec;
        run->reversal_dir_x = (t->vel_yaw > 0.0f) ? 1.0f : -1.0f;
    }
}

void aa_on_target_despawn(aa_run_t* run, int target_id, double time_sec, int killed) {
    if (!run || !run->active) return;
    if (run->eng.active && run->eng.target_id == target_id) {
        aa_finalize_engagement(run, time_sec, killed);
    }
    aa_live_target_t* t = aa_find_target(run, target_id);
    if (t) {
        t->active = 0;
    }
    /* Immediately start tracking the nearest remaining visible target */
    if (run->have_prev_frame) {
        const aa_live_target_t* next = aa_pick_primary_target(run, run->prev_aim[0], run->prev_aim[1]);
        if (next) aa_begin_engagement(run, next, time_sec);
    }
}

void aa_on_frame(aa_run_t* run, const aa_frame_sample_t* s) {
    if (!run || !run->active || !s) return;

    double dt = run->have_prev_frame ? (s->time_sec - run->last_time) : 0.0;
    if (dt < 0.0) dt = 0.0;
    if (dt > 0.25) dt = 0.25;

    if (s->device > AA_DEV_UNKNOWN && s->device < AA_DEV_COUNT) {
        if (fabsf(s->raw_input_x) + fabsf(s->raw_input_y) > 1e-4f || dt > 0.0) {
            double weight = (fabsf(s->raw_input_x) + fabsf(s->raw_input_y) > 1e-4f) ? (dt + 0.01) : (dt * 0.1);
            run->device_time[s->device] += weight;
        }
    }

    float vel[2] = {0.0f, 0.0f};
    float speed = 0.0f;
    if (run->have_prev_frame && dt > 1e-4) {
        vel[0] = aa_wrap_deg(s->aim_yaw_deg - run->prev_aim[0]) / (float)dt;
        vel[1] = (s->aim_pitch_deg - run->prev_aim[1]) / (float)dt;
        speed = hypotf(vel[0], vel[1]);

        if (run->have_prev_vel) {
            float acc[2] = {
                (vel[0] - run->prev_vel[0]) / (float)dt,
                (vel[1] - run->prev_vel[1]) / (float)dt
            };
            if (run->have_prev_acc && speed > 1.0f) {
                float jx = (acc[0] - run->prev_acc[0]) / (float)dt;
                float jy = (acc[1] - run->prev_acc[1]) / (float)dt;
                /* Clamp spikes from huge single-frame jumps */
                float j2 = jx * jx + jy * jy;
                if (j2 < 1e12f) {
                    run->jerk_sq_sum += (double)j2;
                    run->jerk_samples++;
                }
            }
            run->prev_acc[0] = acc[0];
            run->prev_acc[1] = acc[1];
            run->have_prev_acc = 1;
        }
        run->prev_vel[0] = vel[0];
        run->prev_vel[1] = vel[1];
        run->have_prev_vel = 1;
    }

    const aa_live_target_t* primary = aa_pick_primary_target(run, s->aim_yaw_deg, s->aim_pitch_deg);
    if (primary && dt > 0.0) {
        float err_x = aa_wrap_deg(s->aim_yaw_deg - primary->yaw_deg);
        float err_y = s->aim_pitch_deg - primary->pitch_deg;
        float err_deg = hypotf(err_x, err_y);
        float half_w = 0.5f * primary->width_deg;
        float half_h = 0.5f * primary->height_deg;
        int on_target = (fabsf(err_x) <= half_w && fabsf(err_y) <= half_h) ? 1 : 0;

        run->track_total_s += dt;
        if (on_target) run->track_on_s += dt;
        run->track_err_sq_sum += (double)(err_deg * err_deg);
        run->track_samples++;

        /* Signed lead/lag along target velocity */
        float tv_spd = hypotf(primary->vel_yaw, primary->vel_pitch);
        if (tv_spd > 2.0f) {
            float ux = primary->vel_yaw / tv_spd;
            float uy = primary->vel_pitch / tv_spd;
            float lead = err_x * ux + err_y * uy; /* + = ahead of target, - = behind target */
            run->track_lead_sum += (double)lead;
            run->track_lead_samples++;

            run->track_speed_sum += (double)speed;
            run->track_speed_sq_sum += (double)(speed * speed);
            run->track_speed_samples++;
        }

        /* Reversal reaction latency */
        if (run->waiting_reversal) {
            double age_ms = (s->time_sec - run->reversal_time) * 1000.0;
            if (age_ms > 1200.0) {
                run->waiting_reversal = 0;
            } else if (age_ms >= 50.0 && vel[0] * run->reversal_dir_x > 4.0f) {
                run->sum_rev_ms += age_ms;
                run->cnt_rev++;
                run->waiting_reversal = 0;
            }
        }

        /* Timeline bucket */
        float rel_t = (float)(s->time_sec - run->start_time);
        int b = (int)((rel_t / run->expected_duration_s) * (float)AA_TIMELINE_BUCKETS);
        if (b < 0) b = 0;
        if (b >= AA_TIMELINE_BUCKETS) b = AA_TIMELINE_BUCKETS - 1;
        run->bucket_err_sq[b] += (double)(err_deg * err_deg);
        run->bucket_cnt[b]++;

        /* Stability while holding on a still target */
        if (tv_spd < 0.5f && on_target) {
            if (!run->still_hold_active) {
                run->still_hold_active = 1;
                run->still_anchor[0] = s->aim_yaw_deg;
                run->still_anchor[1] = s->aim_pitch_deg;
                run->still_start_time = s->time_sec;
            } else {
                float dx = aa_wrap_deg(s->aim_yaw_deg - run->still_anchor[0]);
                float dy = s->aim_pitch_deg - run->still_anchor[1];
                float dev = hypotf(dx, dy);
                run->still_jitter_sq_sum += (double)(dev * dev);
                run->still_samples++;
                double hold_t = s->time_sec - run->still_start_time;
                if (hold_t >= 0.25) {
                    run->still_drift_sum += (double)(dev / (float)hold_t);
                    run->still_drift_cnt++;
                }
            }
        } else {
            run->still_hold_active = 0;
        }
    }

    /* Update active engagement */
    if (!run->eng.active && primary) {
        aa_begin_engagement(run, primary, s->time_sec);
    }
    if (run->eng.active) {
        aa_live_target_t* et = aa_find_target(run, run->eng.target_id);
        if (et && et->visible) {
            aa_engagement_state_t* e = &run->eng;
            float ox = aa_wrap_deg(et->yaw_deg - e->start_aim[0]);
            float oy = et->pitch_deg - e->start_aim[1];
            float L = hypotf(ox, oy);
            float r = 0.5f * et->width_deg;
            float cx = aa_wrap_deg(s->aim_yaw_deg - e->start_aim[0]);
            float cy = s->aim_pitch_deg - e->start_aim[1];

            if (L > r * 1.2f) {
                float ux = ox / L;
                float uy = oy / L;
                float along = cx * ux + cy * uy;
                float px = cx - ux * along;
                float py = cy - uy * along;
                float perp = hypotf(px, py);

                /* Reaction time: first movement toward target */
                if (!e->moved_toward && along > 0.25f && (vel[0] * ux + vel[1] * uy) > 10.0f) {
                    e->moved_toward = 1;
                    e->first_move_time = s->time_sec;
                }

                /* Overshoot: crossed past target far edge */
                if (along > L + r && perp < fmaxf(2.2f * r, 0.40f * L)) {
                    e->overshot = 1;
                    float ov = along - (L + r);
                    if (ov > e->max_overshoot_deg) e->max_overshoot_deg = ov;
                }

                /* Undershoot: slowed down short of target before reaching */
                if (!e->reached && !e->overshot && along > 0.25f * L && along < L - r && speed < 15.0f && e->moved_toward) {
                    e->undershot = 1;
                    float un = (L - r) - along;
                    if (un > e->max_undershoot_deg) e->max_undershoot_deg = un;
                }
            }

            /* Crosshair acquired target */
            float ex = fabsf(aa_wrap_deg(s->aim_yaw_deg - et->yaw_deg));
            float ey = fabsf(s->aim_pitch_deg - et->pitch_deg);
            if (!e->reached && ex <= 0.5f * et->width_deg && ey <= 0.5f * et->height_deg) {
                e->reached = 1;
                e->acquire_time = s->time_sec;
            }

            /* Corrective submovement detection (velocity valleys after initial ballistic peak) */
            if (speed > e->peak_speed_deg_s) e->peak_speed_deg_s = speed;
            if (e->peak_speed_deg_s > 35.0f && speed < e->peak_speed_deg_s * 0.35f) {
                e->peak_seen = 1;
                e->in_valley = 1;
            }
            if (e->peak_seen && e->in_valley && speed > e->prev_speed_deg_s + 12.0f && speed > 18.0f) {
                e->submovements++;
                e->in_valley = 0;
            }
            e->prev_speed_deg_s = speed;

            /* Record replay point */
            if (e->replay.count < AA_MAX_REPLAY_POINTS) {
                aa_replay_point_t* pt = &e->replay.points[e->replay.count++];
                pt->rel_t = (float)(s->time_sec - e->start_time);
                pt->aim_yaw_deg = s->aim_yaw_deg;
                pt->aim_pitch_deg = s->aim_pitch_deg;
                pt->tgt_yaw_deg = et->yaw_deg;
                pt->tgt_pitch_deg = et->pitch_deg;
                pt->tgt_size_deg = et->width_deg;
                pt->shot_fired = 0;
                pt->shot_hit = 0;
            }
        }
    }

    run->prev_aim[0] = s->aim_yaw_deg;
    run->prev_aim[1] = s->aim_pitch_deg;
    run->last_time = s->time_sec;
    run->have_prev_frame = 1;
}

void aa_on_shot(aa_run_t* run, const aa_shot_event_t* shot) {
    if (!run || !run->active || !shot) return;

    run->shots++;
    int pf = shot->pellets_fired > 0 ? shot->pellets_fired : 1;
    int ph = shot->pellets_hit >= 0 ? shot->pellets_hit : (shot->hit ? 1 : 0);
    run->pellets_fired += pf;
    run->pellets_hit += ph;
    if (shot->hit) run->hits++;
    if (shot->killed) run->kills++;

    if (shot->hit && shot->zone >= AA_ZONE_NONE && shot->zone < AA_ZONE_COUNT) {
        run->zone_hits[shot->zone]++;
    }

    /* Movement aiming / counter-strafe */
    run->sum_shot_speed_mps += (double)shot->player_speed_mps;
    if (shot->player_speed_mps >= 0.75f) {
        run->shots_moving++;
        if (shot->hit) run->hits_moving++;
    } else {
        run->shots_standing++;
        if (shot->hit) run->hits_standing++;
    }

    /* Duel time-to-first-damage & damage dealt */
    if (run->skill == AA_SKILL_DUEL && shot->hit && shot->damage > 0.0f) {
        run->duel_dmg_dealt += (double)shot->damage;
        run->duel_round_dmg_dealt += (double)shot->damage;
        if (run->duel_round_active && !run->duel_first_dmg_seen) {
            run->duel_first_dmg_seen = 1;
            double tfd = (shot->time_sec - run->duel_round_start_t) * 1000.0;
            if (tfd >= 0.0 && tfd < 30000.0) {
                run->sum_duel_tfd_ms += tfd;
                run->cnt_duel_tfd++;
            }
        }
    }

    /* Compute angular error relative to target at moment of shot + early/late timing for moving targets */
    const aa_live_target_t* t = (shot->target_id >= 0) ? aa_find_target(run, shot->target_id) : NULL;
    if (!t) t = aa_pick_primary_target(run, shot->aim_yaw_deg, shot->aim_pitch_deg);

    float shot_err = 0.0f;
    if (t) {
        float ex = aa_wrap_deg(shot->aim_yaw_deg - t->yaw_deg);
        float ey = shot->aim_pitch_deg - t->pitch_deg;
        shot_err = hypotf(ex, ey);
        run->sum_shot_err_deg += (double)shot_err;
        run->cnt_shot_err++;

        /* Timing relative to moving target crossing crosshair */
        float tv = hypotf(t->vel_yaw, t->vel_pitch);
        if (tv > 2.5f) {
            float ux = t->vel_yaw / tv;
            float uy = t->vel_pitch / tv;
            /* proj > 0 means crosshair is AHEAD of target -> shot fired EARLY before target arrived */
            float proj = ex * ux + ey * uy;
            float time_err_ms = (-proj / tv) * 1000.0f; /* negative = early, positive = late */
            float half_w = 0.5f * t->width_deg;
            if (shot->hit || fabsf(proj) <= half_w) {
                run->shots_on_time++;
            } else if (proj > half_w) {
                run->shots_early++;
            } else {
                run->shots_late++;
            }
            if (fabsf(time_err_ms) < 2000.0f) {
                run->sum_timing_bias_ms += (double)time_err_ms;
                run->cnt_timing++;
            }
        }
    }

    if (run->eng.active) {
        if (run->eng.shots_fired == 0) {
            run->eng.first_shot_hit = shot->hit ? 1 : 0;
        }
        run->eng.shots_fired++;
        run->eng.last_shot_err_deg = shot_err;
        if (run->eng.replay.count > 0) {
            aa_replay_point_t* pt = &run->eng.replay.points[run->eng.replay.count - 1];
            pt->shot_fired = 1;
            pt->shot_hit = shot->hit ? 1 : 0;
        }
    }
}

void aa_on_duel_round_begin(aa_run_t* run, double time_sec) {
    if (!run || !run->active) return;
    run->duel_round_active = 1;
    run->duel_round_start_t = time_sec;
    run->duel_first_dmg_seen = 0;
    run->duel_round_dmg_dealt = 0.0;
    for (int i = 0; i < AA_MAX_ACTIVE_TARGETS; ++i) {
        run->targets[i].ever_visible = 0;
    }
}

void aa_on_player_damaged(aa_run_t* run, double time_sec, float damage, aa_hitbox_zone_t zone) {
    (void)time_sec;
    (void)zone;
    if (!run || !run->active) return;
    if (damage > 0.0f) {
        run->duel_dmg_taken += (double)damage;
    }
}

void aa_on_duel_round_end(aa_run_t* run, double time_sec, int player_won, float damage_dealt, float damage_taken) {
    if (!run || !run->active) return;
    run->duel_rounds_played++;
    if (player_won) {
        run->duel_rounds_won++;
        double ttk = (time_sec - run->duel_round_start_t) * 1000.0;
        if (ttk > 50.0 && ttk < 60000.0) {
            run->sum_duel_ttk_ms += ttk;
            run->cnt_duel_ttk++;
        }
    }
    if (damage_dealt > 0.0f && run->duel_round_dmg_dealt <= 0.0) {
        run->duel_dmg_dealt += (double)damage_dealt;
    }
    if (damage_taken > 0.0f && run->duel_dmg_taken <= 0.0) {
        run->duel_dmg_taken += (double)damage_taken;
    }
    run->duel_round_active = 0;
}

static float aa_compute_skill_rating(aa_skill_type_t skill, const aa_run_metrics_t* m) {
    float r = 0.0f;
    switch (skill) {
    case AA_SKILL_STATIC_CLICKING:
    case AA_SKILL_DYNAMIC_CLICKING: {
        float acc_n = aa_clampf(m->accuracy_pct / 95.0f, 0.0f, 1.0f);
        float tp_n  = aa_clampf(m->fitts_throughput_bps / 7.5f, 0.0f, 1.0f);
        float fs_n  = aa_clampf(m->first_shot_hit_pct / 90.0f, 0.0f, 1.0f);
        r = (acc_n * 0.40f + tp_n * 0.40f + fs_n * 0.20f) * 100.0f;
        break;
    }
    case AA_SKILL_PRECISE_TRACKING:
    case AA_SKILL_REACTIVE_TRACKING: {
        float tot_n = aa_clampf(m->time_on_target_pct / 85.0f, 0.0f, 1.0f);
        float err_n = aa_clampf(1.0f - m->rms_error_deg / 6.0f, 0.0f, 1.0f);
        float sm_n  = aa_clampf(m->smoothness_score / 100.0f, 0.0f, 1.0f);
        r = (tot_n * 0.55f + err_n * 0.25f + sm_n * 0.20f) * 100.0f;
        break;
    }
    case AA_SKILL_SPEED_SWITCHING:
    case AA_SKILL_EVASIVE_SWITCHING: {
        float tot_n = aa_clampf(m->time_on_target_pct / 75.0f, 0.0f, 1.0f);
        float tp_n  = aa_clampf(m->fitts_throughput_bps / 6.5f, 0.0f, 1.0f);
        float acc_n = aa_clampf(m->accuracy_pct / 85.0f, 0.0f, 1.0f);
        r = (tp_n * 0.40f + tot_n * 0.30f + acc_n * 0.30f) * 100.0f;
        break;
    }
    case AA_SKILL_MOVEMENT_AIMING: {
        float acc_n = aa_clampf(m->accuracy_pct / 85.0f, 0.0f, 1.0f);
        float mov_n = (m->shots_moving > 0) ? aa_clampf(m->acc_moving_pct / 80.0f, 0.0f, 1.0f) : acc_n;
        float tot_n = aa_clampf(m->time_on_target_pct / 75.0f, 0.0f, 1.0f);
        r = (acc_n * 0.40f + mov_n * 0.35f + tot_n * 0.25f) * 100.0f;
        break;
    }
    case AA_SKILL_DUEL: {
        float win_n = aa_clampf(m->duel_win_rate_pct / 100.0f, 0.0f, 1.0f);
        float hs_n  = aa_clampf(m->headshot_pct / 50.0f, 0.0f, 1.0f);
        float xh_n  = aa_clampf(1.0f - m->duel_crosshair_placement_err_deg / 20.0f, 0.0f, 1.0f);
        r = (win_n * 0.55f + hs_n * 0.25f + xh_n * 0.20f) * 100.0f;
        break;
    }
    default:
        r = aa_clampf(m->accuracy_pct, 0.0f, 100.0f);
        break;
    }
    return aa_clampf(r, 0.0f, 100.0f);
}

static void aa_fill_metrics(const aa_run_t* run, double end_time_sec, aa_run_metrics_t* m) {
    memset(m, 0, sizeof(*m));
    m->shots = run->shots;
    m->hits = run->hits;
    m->pellets_fired = run->pellets_fired;
    m->pellets_hit = run->pellets_hit;
    m->kills = run->kills;
    m->engagements = run->engagements;
    m->first_shot_engagements = run->first_shot_engagements;
    m->first_shot_hits = run->first_shot_hits;
    for (int z = 0; z < AA_ZONE_COUNT; ++z) m->zone_hits[z] = run->zone_hits[z];

    double dur = end_time_sec - run->start_time;
    m->duration_s = (dur > 0.0) ? (float)dur : 0.0f;
    m->accuracy_pct = (m->shots > 0) ? (100.0f * (float)m->hits / (float)m->shots) : 0.0f;
    m->pellet_hit_pct = (m->pellets_fired > 0) ? (100.0f * (float)m->pellets_hit / (float)m->pellets_fired) : 0.0f;
    m->first_shot_hit_pct = (m->first_shot_engagements > 0)
        ? (100.0f * (float)m->first_shot_hits / (float)m->first_shot_engagements) : 0.0f;

    int zoned_total = m->zone_hits[AA_ZONE_HEAD] + m->zone_hits[AA_ZONE_UPPER] + m->zone_hits[AA_ZONE_LIMB];
    if (zoned_total > 0) {
        m->headshot_pct = 100.0f * (float)m->zone_hits[AA_ZONE_HEAD] / (float)zoned_total;
        m->upper_pct    = 100.0f * (float)m->zone_hits[AA_ZONE_UPPER] / (float)zoned_total;
        m->limb_pct     = 100.0f * (float)m->zone_hits[AA_ZONE_LIMB] / (float)zoned_total;
    }

    m->reaction_time_ms    = (run->cnt_reaction > 0) ? (float)(run->sum_reaction_ms / (double)run->cnt_reaction) : 0.0f;
    m->acquisition_time_ms = (run->cnt_acquire > 0)  ? (float)(run->sum_acquire_ms  / (double)run->cnt_acquire)  : 0.0f;
    m->ttk_ms              = (run->cnt_ttk > 0)      ? (float)(run->sum_ttk_ms      / (double)run->cnt_ttk)      : 0.0f;
    m->fitts_id_mean_bits  = (run->cnt_fitts > 0)    ? (float)(run->sum_fitts_id    / (double)run->cnt_fitts)    : 0.0f;
    m->fitts_throughput_bps = (run->cnt_fitts_tp > 0) ? (float)(run->sum_fitts_tp   / (double)run->cnt_fitts_tp) : 0.0f;

    int oct_total = 0;
    for (int i = 0; i < AA_MAX_OCTANTS; ++i) {
        m->octant_count[i]      = run->oct_cnt[i];
        m->octant_overshoot[i]  = run->oct_over[i];
        m->octant_undershoot[i] = run->oct_under[i];
        m->octant_mean_err_deg[i] = (run->oct_cnt[i] > 0) ? (float)(run->oct_err_sum[i] / (double)run->oct_cnt[i]) : 0.0f;
        oct_total += run->oct_cnt[i];
    }
    if (oct_total > 0) {
        m->overshoot_pct  = 100.0f * (float)run->cnt_overshoot  / (float)oct_total;
        m->undershoot_pct = 100.0f * (float)run->cnt_undershoot / (float)oct_total;
    }
    m->mean_submovements   = (run->cnt_submovements > 0) ? (float)(run->sum_submovements / (double)run->cnt_submovements) : 0.0f;
    m->mean_shot_error_deg = (run->cnt_shot_err > 0)     ? (float)(run->sum_shot_err_deg / (double)run->cnt_shot_err)     : 0.0f;

    /* Tracking */
    m->time_on_target_pct = (run->track_total_s > 1e-4)
        ? (float)(100.0 * run->track_on_s / run->track_total_s) : 0.0f;
    m->rms_error_deg = (run->track_samples > 0)
        ? (float)sqrt(run->track_err_sq_sum / (double)run->track_samples) : 0.0f;
    m->signed_lead_lag_deg = (run->track_lead_samples > 0)
        ? (float)(run->track_lead_sum / (double)run->track_lead_samples) : 0.0f;
    m->reversal_reaction_ms = (run->cnt_rev > 0)
        ? (float)(run->sum_rev_ms / (double)run->cnt_rev) : 0.0f;
    m->reversals_measured = run->cnt_rev;

    if (run->jerk_samples > 0) {
        m->rms_jerk_deg_s3 = (float)sqrt(run->jerk_sq_sum / (double)run->jerk_samples);
    }
    if (run->track_speed_samples > 2) {
        double mean_s = run->track_speed_sum / (double)run->track_speed_samples;
        double var_s  = run->track_speed_sq_sum / (double)run->track_speed_samples - mean_s * mean_s;
        if (var_s < 0.0) var_s = 0.0;
        m->speed_cv = (mean_s > 1.0) ? (float)(sqrt(var_s) / mean_s) : 0.0f;
    }
    /* Smoothness score 0..100 combining normalized jerk and speed coefficient of variation */
    {
        float jerk_pen = aa_clampf(log10f(1.0f + m->rms_jerk_deg_s3 * 0.0005f) * 28.0f, 0.0f, 65.0f);
        float cv_pen   = aa_clampf(m->speed_cv * 35.0f, 0.0f, 35.0f);
        m->smoothness_score = (run->jerk_samples > 0 || run->track_speed_samples > 2)
            ? aa_clampf(100.0f - jerk_pen - cv_pen, 0.0f, 100.0f) : 0.0f;
    }

    int last_b = 0;
    for (int b = 0; b < AA_TIMELINE_BUCKETS; ++b) {
        if (run->bucket_cnt[b] > 0) {
            m->tracking_err_timeline[b] = (float)sqrt(run->bucket_err_sq[b] / (double)run->bucket_cnt[b]);
            last_b = b + 1;
        }
    }
    m->timeline_count = last_b;

    /* Stability */
    if (run->still_samples > 0) {
        m->stability_jitter_rms_deg = (float)sqrt(run->still_jitter_sq_sum / (double)run->still_samples);
    }
    if (run->still_drift_cnt > 0) {
        m->stability_drift_deg_s = (float)(run->still_drift_sum / (double)run->still_drift_cnt);
    }

    /* Dynamic clicking timing */
    m->shots_early = run->shots_early;
    m->shots_late = run->shots_late;
    m->shots_on_time = run->shots_on_time;
    m->mean_timing_bias_ms = (run->cnt_timing > 0) ? (float)(run->sum_timing_bias_ms / (double)run->cnt_timing) : 0.0f;

    /* Movement aiming */
    m->shots_moving = run->shots_moving;
    m->hits_moving = run->hits_moving;
    m->shots_standing = run->shots_standing;
    m->hits_standing = run->hits_standing;
    m->acc_moving_pct = (m->shots_moving > 0) ? (100.0f * (float)m->hits_moving / (float)m->shots_moving) : 0.0f;
    m->acc_standing_pct = (m->shots_standing > 0) ? (100.0f * (float)m->hits_standing / (float)m->shots_standing) : 0.0f;
    m->mean_shot_speed_mps = (m->shots > 0) ? (float)(run->sum_shot_speed_mps / (double)m->shots) : 0.0f;

    /* Duel */
    m->duel_rounds_played = run->duel_rounds_played;
    m->duel_rounds_won = run->duel_rounds_won;
    m->duel_win_rate_pct = (m->duel_rounds_played > 0)
        ? (100.0f * (float)m->duel_rounds_won / (float)m->duel_rounds_played) : 0.0f;
    m->duel_damage_dealt = (float)run->duel_dmg_dealt;
    m->duel_damage_taken = (float)run->duel_dmg_taken;
    m->duel_ttk_ms = (run->cnt_duel_ttk > 0) ? (float)(run->sum_duel_ttk_ms / (double)run->cnt_duel_ttk) : 0.0f;
    m->duel_time_to_first_dmg_ms = (run->cnt_duel_tfd > 0) ? (float)(run->sum_duel_tfd_ms / (double)run->cnt_duel_tfd) : 0.0f;
    m->duel_crosshair_placement_err_deg = (run->cnt_duel_xhair > 0)
        ? (float)(run->sum_duel_xhair_err / (double)run->cnt_duel_xhair) : 0.0f;

    m->skill_rating = aa_compute_skill_rating(run->skill, m);
}

void aa_run_live_metrics(const aa_run_t* run, aa_run_metrics_t* out_metrics) {
    if (!run || !out_metrics) return;
    aa_fill_metrics(run, run->last_time, out_metrics);
}

void aa_run_finish(aa_run_t* run, double end_time_sec, int score, float difficulty_level,
                   const char* timestamp, aa_run_summary_t* out_summary) {
    if (!run) return;
    if (run->eng.active) {
        aa_finalize_engagement(run, end_time_sec, 0);
    }
    run->active = 0;
    run->last_time = end_time_sec;

    if (!out_summary) return;
    memset(out_summary, 0, sizeof(*out_summary));
    out_summary->valid = 1;
    aa_copy_str(out_summary->timestamp, sizeof(out_summary->timestamp), timestamp ? timestamp : "");
    out_summary->skill = run->skill;
    out_summary->score = score;
    out_summary->difficulty_level = difficulty_level;
    out_summary->settings = run->settings;

    /* Dominant input device */
    aa_input_device_t best_dev = AA_DEV_UNKNOWN;
    double best_t = 0.0;
    for (int d = 1; d < AA_DEV_COUNT; ++d) {
        if (run->device_time[d] > best_t) {
            best_t = run->device_time[d];
            best_dev = (aa_input_device_t)d;
        }
    }
    out_summary->dominant_device = best_dev;

    aa_fill_metrics(run, end_time_sec, &out_summary->metrics);
}

const aa_replay_t* aa_run_worst_replay(const aa_run_t* run) {
    if (!run || !run->worst_replay.valid) return NULL;
    return &run->worst_replay;
}

/* -------------------------------------------------------------------------
 * Session history, radar, consistency, fatigue, coaching & A/B compare
 * ------------------------------------------------------------------------- */
void aa_session_init(aa_session_t* session) {
    if (!session) return;
    memset(session, 0, sizeof(*session));
}

void aa_session_add_run(aa_session_t* session, const aa_run_summary_t* summary) {
    if (!session || !summary || !summary->valid) return;
    if (session->count >= AA_MAX_SESSION_RUNS) {
        /* Shift left, dropping oldest */
        memmove(&session->runs[0], &session->runs[1],
                (size_t)(AA_MAX_SESSION_RUNS - 1) * sizeof(aa_run_summary_t));
        session->count = AA_MAX_SESSION_RUNS - 1;
    }
    session->runs[session->count++] = *summary;
}

void aa_session_summarize(const aa_session_t* session, aa_session_summary_t* out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!session || session->count <= 0) return;

    out->total_runs = session->count;
    double skill_sum[AA_RADAR_SKILL_COUNT] = {0};
    double dev_acc[AA_DEV_COUNT] = {0}, dev_tp[AA_DEV_COUNT] = {0}, dev_tot[AA_DEV_COUNT] = {0}, dev_rat[AA_DEV_COUNT] = {0};

    /* Consistency & fatigue over normalized skill_rating */
    double sum_x = 0.0, sum_y = 0.0, sum_xy = 0.0, sum_xx = 0.0, sum_yy = 0.0;
    int n_rat = 0;

    for (int i = 0; i < session->count; ++i) {
        const aa_run_summary_t* r = &session->runs[i];
        if (!r->valid) continue;

        if (r->skill >= 0 && r->skill < AA_RADAR_SKILL_COUNT) {
            /* Recent runs carry slightly higher weight via exponential blend or simple mean */
            skill_sum[r->skill] += (double)r->metrics.skill_rating;
            out->skill_run_counts[r->skill]++;
        }

        int d = (int)r->dominant_device;
        if (d >= 0 && d < AA_DEV_COUNT) {
            out->by_device[d].runs++;
            dev_acc[d] += (double)r->metrics.accuracy_pct;
            dev_tp[d]  += (double)r->metrics.fitts_throughput_bps;
            dev_tot[d] += (double)r->metrics.time_on_target_pct;
            dev_rat[d] += (double)r->metrics.skill_rating;
        }

        double x = (double)n_rat;
        double y = (double)r->metrics.skill_rating;
        sum_x += x;
        sum_y += y;
        sum_xy += x * y;
        sum_xx += x * x;
        sum_yy += y * y;
        n_rat++;
    }

    for (int s = 0; s < AA_RADAR_SKILL_COUNT; ++s) {
        if (out->skill_run_counts[s] > 0) {
            out->skill_profile[s] = (float)(skill_sum[s] / (double)out->skill_run_counts[s]);
        }
    }
    for (int d = 0; d < AA_DEV_COUNT; ++d) {
        int c = out->by_device[d].runs;
        if (c > 0) {
            out->by_device[d].mean_accuracy_pct   = (float)(dev_acc[d] / (double)c);
            out->by_device[d].mean_throughput_bps = (float)(dev_tp[d]  / (double)c);
            out->by_device[d].mean_on_target_pct  = (float)(dev_tot[d] / (double)c);
            out->by_device[d].mean_skill_rating   = (float)(dev_rat[d] / (double)c);
        }
    }

    if (n_rat >= 2) {
        double mean_y = sum_y / (double)n_rat;
        double var_y = (sum_yy / (double)n_rat) - mean_y * mean_y;
        if (var_y < 0.0) var_y = 0.0;
        double sd = sqrt(var_y);
        double cv = (mean_y > 1.0) ? (sd / mean_y) : 0.0;
        out->consistency_score = aa_clampf((float)(100.0 * (1.0 - cv * 1.5)), 0.0f, 100.0f);

        double denom = (double)n_rat * sum_xx - sum_x * sum_x;
        if (fabs(denom) > 1e-6) {
            out->fatigue_slope_per_run = (float)(((double)n_rat * sum_xy - sum_x * sum_y) / denom);
        }
    } else if (n_rat == 1) {
        out->consistency_score = 100.0f;
    }
}

static void aa_push_tip(aa_recommendation_t* tips, int* count, int max_tips,
                        const char* title, const char* detail, aa_skill_type_t skill, float priority) {
    if (*count >= max_tips) {
        /* Replace lowest priority if higher */
        int min_i = 0;
        for (int i = 1; i < max_tips; ++i) {
            if (tips[i].priority < tips[min_i].priority) min_i = i;
        }
        if (priority <= tips[min_i].priority) return;
        aa_copy_str(tips[min_i].title, sizeof(tips[min_i].title), title);
        aa_copy_str(tips[min_i].detail, sizeof(tips[min_i].detail), detail);
        tips[min_i].suggested_skill = skill;
        tips[min_i].priority = priority;
        return;
    }
    aa_recommendation_t* t = &tips[(*count)++];
    aa_copy_str(t->title, sizeof(t->title), title);
    aa_copy_str(t->detail, sizeof(t->detail), detail);
    t->suggested_skill = skill;
    t->priority = priority;
}

int aa_generate_recommendations(const aa_run_summary_t* latest, const aa_session_t* session,
                                aa_recommendation_t* out_tips, int max_tips) {
    if (!out_tips || max_tips <= 0) return 0;
    int count = 0;
    char buf[224];

    if (latest && latest->valid) {
        const aa_run_metrics_t* m = &latest->metrics;

        /* 1. Directional overshoot asymmetry (Right vs Left, Up vs Down) */
        int r_cnt = m->octant_count[0] + m->octant_count[1] + m->octant_count[7];
        int r_ov  = m->octant_overshoot[0] + m->octant_overshoot[1] + m->octant_overshoot[7];
        int l_cnt = m->octant_count[3] + m->octant_count[4] + m->octant_count[5];
        int l_ov  = m->octant_overshoot[3] + m->octant_overshoot[4] + m->octant_overshoot[5];
        if (r_cnt >= 3 && l_cnt >= 3) {
            float rp = 100.0f * (float)r_ov / (float)r_cnt;
            float lp = 100.0f * (float)l_ov / (float)l_cnt;
            if (fabsf(rp - lp) >= 12.0f) {
                const char* dir_more = (rp > lp) ? "rightward" : "leftward";
                const char* dir_less = (rp > lp) ? "leftward" : "rightward";
                snprintf(buf, sizeof(buf),
                         "You overshoot %s flicks %.0f%% more than %s (%.0f%% vs %.0f%%). Focus on braking smoothly before clicking.",
                         dir_more, fabsf(rp - lp), dir_less, fmaxf(rp, lp), fminf(rp, lp));
                aa_push_tip(out_tips, &count, max_tips, "Horizontal Overshoot Bias", buf,
                            AA_SKILL_STATIC_CLICKING, 85.0f);
            }
        }
        if (m->overshoot_pct >= 28.0f) {
            snprintf(buf, sizeof(buf),
                     "Overshoot rate is %.0f%% across flicks. Slightly lower sensitivity or focus on landing cleanly inside the target before firing.",
                     m->overshoot_pct);
            aa_push_tip(out_tips, &count, max_tips, "High Flick Overshoot", buf,
                        AA_SKILL_STATIC_CLICKING, 78.0f);
        } else if (m->undershoot_pct >= 30.0f) {
            snprintf(buf, sizeof(buf),
                     "Undershoot rate is %.0f%% (%.1f corrective micro-adjustments/target). Commit faster on the primary flick to cover full distance.",
                     m->undershoot_pct, m->mean_submovements);
            aa_push_tip(out_tips, &count, max_tips, "Frequent Flick Undershoot", buf,
                        AA_SKILL_SPEED_SWITCHING, 74.0f);
        }

        /* 2. Tracking lead/lag */
        if (fabsf(m->signed_lead_lag_deg) >= 0.30f && m->time_on_target_pct > 0.0f) {
            if (m->signed_lead_lag_deg < 0.0f) {
                snprintf(buf, sizeof(buf),
                         "You trail moving targets by ~%.2f deg on average (%.1f%% on-target). Match target velocity slightly closer to the leading edge.",
                         fabsf(m->signed_lead_lag_deg), m->time_on_target_pct);
                aa_push_tip(out_tips, &count, max_tips, "Trailing Moving Targets", buf,
                            AA_SKILL_PRECISE_TRACKING, 82.0f);
            } else {
                snprintf(buf, sizeof(buf),
                         "You over-lead moving targets by ~%.2f deg on average. Relax tension and keep the crosshair centered on the target body.",
                         m->signed_lead_lag_deg);
                aa_push_tip(out_tips, &count, max_tips, "Over-Leading Targets", buf,
                            AA_SKILL_PRECISE_TRACKING, 76.0f);
            }
        }

        /* 3. Reversal reaction time */
        if (m->reversals_measured >= 2 && m->reversal_reaction_ms > 280.0f) {
            snprintf(buf, sizeof(buf),
                     "Direction-reversal reaction averages %.0f ms. Watch the target's edges instead of the crosshair to catch strafe flips earlier.",
                     m->reversal_reaction_ms);
            aa_push_tip(out_tips, &count, max_tips, "Slow Strafe-Reversal Reaction", buf,
                        AA_SKILL_REACTIVE_TRACKING, 75.0f);
        }

        /* 4. Dynamic clicking timing (early vs late) */
        if (m->shots_early + m->shots_late >= 4) {
            if (m->shots_early > m->shots_late + 1) {
                snprintf(buf, sizeof(buf),
                         "%d shots fired early vs %d late (bias %.0f ms). Wait a beat for the target to enter your crosshair.",
                         m->shots_early, m->shots_late, m->mean_timing_bias_ms);
                aa_push_tip(out_tips, &count, max_tips, "Clicking Too Early", buf,
                            AA_SKILL_DYNAMIC_CLICKING, 72.0f);
            } else if (m->shots_late > m->shots_early + 1) {
                snprintf(buf, sizeof(buf),
                         "%d shots fired late vs %d early (bias +%.0f ms). Click as soon as the target touches the leading edge.",
                         m->shots_late, m->shots_early, fabsf(m->mean_timing_bias_ms));
                aa_push_tip(out_tips, &count, max_tips, "Clicking Too Late", buf,
                            AA_SKILL_DYNAMIC_CLICKING, 72.0f);
            }
        }

        /* 5. Counter-strafe / movement aiming */
        if (m->shots_moving >= 4 && m->shots_standing >= 4 && (m->acc_standing_pct - m->acc_moving_pct) >= 12.0f) {
            snprintf(buf, sizeof(buf),
                     "Accuracy drops from %.0f%% standing to %.0f%% while moving (avg shot speed %.1f m/s). Counter-strafe or mirror-strafe before firing.",
                     m->acc_standing_pct, m->acc_moving_pct, m->mean_shot_speed_mps);
            aa_push_tip(out_tips, &count, max_tips, "Movement Aiming Gap", buf,
                        AA_SKILL_MOVEMENT_AIMING, 80.0f);
        }

        /* 6. Duel crosshair placement */
        if (latest->skill == AA_SKILL_DUEL && m->duel_crosshair_placement_err_deg > 6.0f) {
            snprintf(buf, sizeof(buf),
                     "Average crosshair placement error on first sight is %.1f deg from head level. Pre-aim corners at head height to cut TTK.",
                     m->duel_crosshair_placement_err_deg);
            aa_push_tip(out_tips, &count, max_tips, "Pre-Aim at Head Height", buf,
                        AA_SKILL_DUEL, 86.0f);
        }
    }

    /* 7. Session-level fatigue / weakest skill fallback */
    if (session && session->count >= 3) {
        aa_session_summary_t ss;
        aa_session_summarize(session, &ss);
        if (ss.fatigue_slope_per_run < -1.5f) {
            snprintf(buf, sizeof(buf),
                     "Session performance trends down (%.1f rating/run across %d runs). Take a short break or switch to a lighter smoothness drill.",
                     ss.fatigue_slope_per_run, ss.total_runs);
            aa_push_tip(out_tips, &count, max_tips, "Session Fatigue Detected", buf,
                        AA_SKILL_PRECISE_TRACKING, 65.0f);
        }
        if (count < 2) {
            int weak = 0;
            float weak_val = 101.0f;
            for (int s = 0; s < AA_RADAR_SKILL_COUNT; ++s) {
                float val = (ss.skill_run_counts[s] > 0) ? ss.skill_profile[s] : 0.0f;
                if (val < weak_val) {
                    weak_val = val;
                    weak = s;
                }
            }
            snprintf(buf, sizeof(buf),
                     "%s is your lowest-rated category (%.0f/100). Queue the Auto-Routine to round out your 6-axis profile.",
                     aa_skill_name((aa_skill_type_t)weak), weak_val);
            aa_push_tip(out_tips, &count, max_tips, "Target Weakest Skill", buf,
                        (aa_skill_type_t)weak, 50.0f);
        }
    }

    if (count == 0) {
        aa_push_tip(out_tips, &count, max_tips, "Clean Mechanics",
                    "Solid baseline metrics with no major bias detected. Increase difficulty or enable Adaptive Difficulty to push throughput.",
                    AA_SKILL_EVASIVE_SWITCHING, 40.0f);
    }

    /* Sort descending by priority */
    for (int i = 0; i < count; ++i) {
        for (int j = i + 1; j < count; ++j) {
            if (out_tips[j].priority > out_tips[i].priority) {
                aa_recommendation_t tmp = out_tips[i];
                out_tips[i] = out_tips[j];
                out_tips[j] = tmp;
            }
        }
    }
    return count;
}

void aa_build_auto_routine(const aa_session_t* session, aa_auto_routine_t* out_routine) {
    if (!out_routine) return;
    memset(out_routine, 0, sizeof(*out_routine));
    aa_session_summary_t ss;
    aa_session_summarize(session, &ss);

    int order[AA_RADAR_SKILL_COUNT];
    float scores[AA_RADAR_SKILL_COUNT];
    for (int i = 0; i < AA_RADAR_SKILL_COUNT; ++i) {
        order[i] = i;
        /* Untested skills sort first with rating -1 so they get measured, otherwise lowest rating first */
        scores[i] = (ss.skill_run_counts[i] > 0) ? ss.skill_profile[i] : -1.0f;
    }
    for (int i = 0; i < AA_RADAR_SKILL_COUNT; ++i) {
        for (int j = i + 1; j < AA_RADAR_SKILL_COUNT; ++j) {
            if (scores[j] < scores[i]) {
                float ts = scores[i]; scores[i] = scores[j]; scores[j] = ts;
                int to = order[i]; order[i] = order[j]; order[j] = to;
            }
        }
    }
    out_routine->count = 4; /* 4-scenario focused routine */
    for (int i = 0; i < out_routine->count; ++i) {
        out_routine->skills[i] = (aa_skill_type_t)order[i];
        out_routine->current_ratings[i] = (scores[i] >= 0.0f) ? scores[i] : 0.0f;
    }
}

int aa_list_snapshot_tags(const aa_session_t* session, char out_tags[][48], int max_tags) {
    if (!session || !out_tags || max_tags <= 0) return 0;
    int n = 0;
    for (int i = 0; i < session->count && n < max_tags; ++i) {
        const char* tag = session->runs[i].settings.tag;
        if (!tag[0]) continue;
        int dup = 0;
        for (int j = 0; j < n; ++j) {
            if (strcmp(out_tags[j], tag) == 0) { dup = 1; break; }
        }
        if (!dup) {
            aa_copy_str(out_tags[n++], 48, tag);
        }
    }
    return n;
}

void aa_compare_snapshots(const aa_session_t* session, const char* tag_a, const char* tag_b,
                          aa_ab_compare_t* out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!session || !tag_a || !tag_b) return;
    aa_copy_str(out->tag_a, sizeof(out->tag_a), tag_a);
    aa_copy_str(out->tag_b, sizeof(out->tag_b), tag_b);

    double acc_a = 0, tp_a = 0, rt_a = 0, tot_a = 0, rms_a = 0, hs_a = 0, sc_a = 0, rat_a = 0;
    double acc_b = 0, tp_b = 0, rt_b = 0, tot_b = 0, rms_b = 0, hs_b = 0, sc_b = 0, rat_b = 0;
    for (int i = 0; i < session->count; ++i) {
        const aa_run_summary_t* r = &session->runs[i];
        if (!r->valid) continue;
        if (strcmp(r->settings.tag, tag_a) == 0) {
            out->runs_a++;
            acc_a += r->metrics.accuracy_pct;
            tp_a  += r->metrics.fitts_throughput_bps;
            rt_a  += r->metrics.reaction_time_ms;
            tot_a += r->metrics.time_on_target_pct;
            rms_a += r->metrics.rms_error_deg;
            hs_a  += r->metrics.headshot_pct;
            sc_a  += r->score;
            rat_a += r->metrics.skill_rating;
        } else if (strcmp(r->settings.tag, tag_b) == 0) {
            out->runs_b++;
            acc_b += r->metrics.accuracy_pct;
            tp_b  += r->metrics.fitts_throughput_bps;
            rt_b  += r->metrics.reaction_time_ms;
            tot_b += r->metrics.time_on_target_pct;
            rms_b += r->metrics.rms_error_deg;
            hs_b  += r->metrics.headshot_pct;
            sc_b  += r->score;
            rat_b += r->metrics.skill_rating;
        }
    }
    if (out->runs_a > 0) {
        double d = (double)out->runs_a;
        out->acc_a = (float)(acc_a / d);
        out->throughput_a = (float)(tp_a / d);
        out->reaction_ms_a = (float)(rt_a / d);
        out->on_target_a = (float)(tot_a / d);
        out->rms_err_a = (float)(rms_a / d);
        out->headshot_a = (float)(hs_a / d);
        out->score_a = (float)(sc_a / d);
        out->rating_a = (float)(rat_a / d);
    }
    if (out->runs_b > 0) {
        double d = (double)out->runs_b;
        out->acc_b = (float)(acc_b / d);
        out->throughput_b = (float)(tp_b / d);
        out->reaction_ms_b = (float)(rt_b / d);
        out->on_target_b = (float)(tot_b / d);
        out->rms_err_b = (float)(rms_b / d);
        out->headshot_b = (float)(hs_b / d);
        out->score_b = (float)(sc_b / d);
        out->rating_b = (float)(rat_b / d);
    }
    out->valid = (out->runs_a > 0 && out->runs_b > 0) ? 1 : 0;
}

float aa_adaptive_next_difficulty(float current_diff, float success_rate_0_to_1, float min_diff, float max_diff) {
    float s = aa_clampf(success_rate_0_to_1, 0.0f, 1.0f);
    /* Target 75% success zone [0.70, 0.80]: gentle proportional adjustment */
    float err = s - 0.75f;
    float step = 0.0f;
    if (fabsf(err) > 0.03f) {
        step = aa_clampf(err * 0.65f, -0.25f, 0.25f);
    }
    return aa_clampf(current_diff + step, min_diff, max_diff);
}

/* -------------------------------------------------------------------------
 * JSON & CSV serialization / deserialization (zero external dependencies)
 * ------------------------------------------------------------------------- */
typedef struct aa_strbuf {
    char*  buf;
    size_t cap;
    size_t len;
} aa_strbuf_t;

static void aa_sb_appendf(aa_strbuf_t* sb, const char* fmt, ...) {
    if (!sb || !sb->buf || sb->len >= sb->cap) return;
    va_list ap;
    va_start(ap, fmt);
    int w = vsnprintf(sb->buf + sb->len, sb->cap - sb->len, fmt, ap);
    va_end(ap);
    if (w > 0) {
        size_t adv = (size_t)w;
        if (sb->len + adv >= sb->cap) sb->len = sb->cap - 1;
        else sb->len += adv;
    }
}

static void aa_sb_json_str(aa_strbuf_t* sb, const char* s) {
    aa_sb_appendf(sb, "\"");
    if (s) {
        for (const unsigned char* p = (const unsigned char*)s; *p; ++p) {
            if (*p == '"' || *p == '\\') aa_sb_appendf(sb, "\\%c", (char)*p);
            else if (*p == '\n') aa_sb_appendf(sb, "\\n");
            else if (*p >= 32 && *p < 127) aa_sb_appendf(sb, "%c", (char)*p);
        }
    }
    aa_sb_appendf(sb, "\"");
}

static void aa_write_run_obj(aa_strbuf_t* sb, const aa_run_summary_t* r, const aa_replay_t* replay) {
    const aa_run_metrics_t* m = &r->metrics;
    aa_sb_appendf(sb, "{\"ts\":"); aa_sb_json_str(sb, r->timestamp);
    aa_sb_appendf(sb, ",\"skill\":%d,\"dev\":%d,\"score\":%d,\"diff\":%.3f",
                  (int)r->skill, (int)r->dominant_device, r->score, r->difficulty_level);
    aa_sb_appendf(sb, ",\"tag\":"); aa_sb_json_str(sb, r->settings.tag);
    aa_sb_appendf(sb, ",\"scen\":"); aa_sb_json_str(sb, r->settings.scenario_name);
    aa_sb_appendf(sb, ",\"dname\":"); aa_sb_json_str(sb, r->settings.difficulty_name);
    aa_sb_appendf(sb, ",\"weap\":"); aa_sb_json_str(sb, r->settings.weapon);
    aa_sb_appendf(sb, ",\"idev\":"); aa_sb_json_str(sb, r->settings.input_device);
    aa_sb_appendf(sb, ",\"curve\":"); aa_sb_json_str(sb, r->settings.curve);
    aa_sb_appendf(sb, ",\"cm360\":%.2f,\"fov\":%.1f,\"gsens\":%.2f,\"fa\":%d,\"seed\":%u",
                  r->settings.sens_cm_per_360, r->settings.fov_deg, r->settings.gyro_sens,
                  r->settings.free_aim_active, r->settings.seed);
    aa_sb_appendf(sb,
        ",\"shots\":%d,\"hits\":%d,\"pf\":%d,\"ph\":%d,\"kills\":%d,\"dur\":%.2f,"
        "\"acc\":%.2f,\"ppct\":%.2f,\"fsh\":%.2f,\"hs\":%.2f,\"rt\":%.1f,\"acq\":%.1f,\"ttk\":%.1f,"
        "\"fid\":%.3f,\"ftp\":%.3f,\"ov\":%.2f,\"un\":%.2f,\"subm\":%.2f,\"serr\":%.3f,"
        "\"tot\":%.2f,\"rms\":%.3f,\"lead\":%.3f,\"rev\":%.1f,\"smooth\":%.1f,\"jit\":%.3f,\"drift\":%.3f,"
        "\"early\":%d,\"late\":%d,\"tbias\":%.1f,\"acc_mov\":%.2f,\"acc_std\":%.2f,\"sspd\":%.2f,"
        "\"drp\":%d,\"drw\":%d,\"dwin\":%.2f,\"ddmg\":%.1f,\"dtkn\":%.1f,\"dttk\":%.1f,\"dtfd\":%.1f,\"dxh\":%.2f,"
        "\"rating\":%.2f",
        m->shots, m->hits, m->pellets_fired, m->pellets_hit, m->kills, m->duration_s,
        m->accuracy_pct, m->pellet_hit_pct, m->first_shot_hit_pct, m->headshot_pct,
        m->reaction_time_ms, m->acquisition_time_ms, m->ttk_ms,
        m->fitts_id_mean_bits, m->fitts_throughput_bps, m->overshoot_pct, m->undershoot_pct,
        m->mean_submovements, m->mean_shot_error_deg,
        m->time_on_target_pct, m->rms_error_deg, m->signed_lead_lag_deg, m->reversal_reaction_ms,
        m->smoothness_score, m->stability_jitter_rms_deg, m->stability_drift_deg_s,
        m->shots_early, m->shots_late, m->mean_timing_bias_ms,
        m->acc_moving_pct, m->acc_standing_pct, m->mean_shot_speed_mps,
        m->duel_rounds_played, m->duel_rounds_won, m->duel_win_rate_pct,
        m->duel_damage_dealt, m->duel_damage_taken, m->duel_ttk_ms,
        m->duel_time_to_first_dmg_ms, m->duel_crosshair_placement_err_deg,
        m->skill_rating);

    aa_sb_appendf(sb, ",\"oct_c\":[");
    for (int i = 0; i < AA_MAX_OCTANTS; ++i) aa_sb_appendf(sb, "%s%d", i ? "," : "", m->octant_count[i]);
    aa_sb_appendf(sb, "],\"oct_o\":[");
    for (int i = 0; i < AA_MAX_OCTANTS; ++i) aa_sb_appendf(sb, "%s%d", i ? "," : "", m->octant_overshoot[i]);
    aa_sb_appendf(sb, "],\"oct_u\":[");
    for (int i = 0; i < AA_MAX_OCTANTS; ++i) aa_sb_appendf(sb, "%s%d", i ? "," : "", m->octant_undershoot[i]);
    aa_sb_appendf(sb, "]");

    if (replay && replay->valid && replay->count > 0) {
        aa_sb_appendf(sb, ",\"worst_replay\":{\"oct\":%d,\"acq_ms\":%.1f,\"ov_deg\":%.2f,\"pts\":[",
                      replay->octant, replay->acquire_ms, replay->overshoot_deg);
        for (int i = 0; i < replay->count; ++i) {
            const aa_replay_point_t* pt = &replay->points[i];
            aa_sb_appendf(sb, "%s[%.3f,%.2f,%.2f,%.2f,%.2f,%d,%d]", i ? "," : "",
                          pt->rel_t, pt->aim_yaw_deg, pt->aim_pitch_deg,
                          pt->tgt_yaw_deg, pt->tgt_pitch_deg, (int)pt->shot_fired, (int)pt->shot_hit);
        }
        aa_sb_appendf(sb, "]}");
    }
    aa_sb_appendf(sb, "}");
}

int aa_export_run_json(const aa_run_summary_t* summary, const aa_replay_t* worst_replay, char* buf, size_t cap) {
    if (!summary || !buf || cap < 4) return 0;
    aa_strbuf_t sb = { buf, cap, 0 };
    buf[0] = '\0';
    aa_write_run_obj(&sb, summary, worst_replay);
    return (int)sb.len;
}

int aa_export_session_json(const aa_session_t* session, char* buf, size_t cap) {
    if (!session || !buf || cap < 16) return 0;
    aa_strbuf_t sb = { buf, cap, 0 };
    buf[0] = '\0';
    aa_sb_appendf(&sb, "{\"version\":1,\"runs\":[\n");
    for (int i = 0; i < session->count; ++i) {
        if (i > 0) aa_sb_appendf(&sb, ",\n");
        aa_write_run_obj(&sb, &session->runs[i], NULL);
    }
    aa_sb_appendf(&sb, "\n]}\n");
    return (int)sb.len;
}

/* Minimal focused parser for our exported session JSON lines */
static const char* aa_find_key(const char* obj, const char* end, const char* key) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    size_t plen = strlen(pat);
    const char* p = obj;
    while (p + plen < end) {
        const char* hit = strstr(p, pat);
        if (!hit || hit >= end) return NULL;
        return hit + plen;
    }
    return NULL;
}

static void aa_parse_json_str(const char* val, const char* end, char* out, size_t cap) {
    if (!val || !out || cap == 0) return;
    while (val < end && isspace((unsigned char)*val)) val++;
    if (val >= end || *val != '"') return;
    val++;
    size_t n = 0;
    while (val < end && *val != '"' && n + 1 < cap) {
        if (*val == '\\' && val + 1 < end) {
            val++;
            out[n++] = *val++;
        } else {
            out[n++] = *val++;
        }
    }
    out[n] = '\0';
}

static float aa_parse_json_float(const char* val, float fallback) {
    if (!val) return fallback;
    char* ep = NULL;
    float v = strtof(val, &ep);
    return (ep && ep != val && isfinite(v)) ? v : fallback;
}

static int aa_parse_json_int(const char* val, int fallback) {
    if (!val) return fallback;
    char* ep = NULL;
    long v = strtol(val, &ep, 10);
    return (ep && ep != val) ? (int)v : fallback;
}

static void aa_parse_int_array8(const char* val, const char* end, int out[8]) {
    if (!val) return;
    while (val < end && *val != '[') val++;
    if (val >= end) return;
    val++;
    for (int i = 0; i < 8 && val < end; ++i) {
        char* ep = NULL;
        out[i] = (int)strtol(val, &ep, 10);
        if (!ep || ep == val) break;
        val = ep;
        while (val < end && (*val == ',' || isspace((unsigned char)*val))) val++;
    }
}

int aa_import_session_json(aa_session_t* session, const char* json_text) {
    if (!session || !json_text) return 0;
    const char* p = strstr(json_text, "\"runs\"");
    if (!p) return 0;
    p = strchr(p, '[');
    if (!p) return 0;
    p++;

    int loaded = 0;
    while (*p) {
        while (*p && *p != '{' && *p != ']') p++;
        if (*p != '{') break;
        const char* obj_start = p;
        int depth = 0;
        int in_str = 0;
        while (*p) {
            if (*p == '"' && (p == obj_start || p[-1] != '\\')) in_str = !in_str;
            else if (!in_str) {
                if (*p == '{') depth++;
                else if (*p == '}') {
                    depth--;
                    if (depth == 0) { p++; break; }
                }
            }
            p++;
        }
        const char* obj_end = p;
        if (depth != 0) break;

        aa_run_summary_t r;
        memset(&r, 0, sizeof(r));
        r.valid = 1;
        aa_parse_json_str(aa_find_key(obj_start, obj_end, "ts"), obj_end, r.timestamp, sizeof(r.timestamp));
        r.skill = (aa_skill_type_t)aa_parse_json_int(aa_find_key(obj_start, obj_end, "skill"), 0);
        if (r.skill < 0 || r.skill >= AA_SKILL_COUNT) r.skill = AA_SKILL_STATIC_CLICKING;
        r.dominant_device = (aa_input_device_t)aa_parse_json_int(aa_find_key(obj_start, obj_end, "dev"), 0);
        if (r.dominant_device < 0 || r.dominant_device >= AA_DEV_COUNT) r.dominant_device = AA_DEV_UNKNOWN;
        r.score = aa_parse_json_int(aa_find_key(obj_start, obj_end, "score"), 0);
        r.difficulty_level = aa_parse_json_float(aa_find_key(obj_start, obj_end, "diff"), 1.0f);

        aa_parse_json_str(aa_find_key(obj_start, obj_end, "tag"), obj_end, r.settings.tag, sizeof(r.settings.tag));
        aa_parse_json_str(aa_find_key(obj_start, obj_end, "scen"), obj_end, r.settings.scenario_name, sizeof(r.settings.scenario_name));
        aa_parse_json_str(aa_find_key(obj_start, obj_end, "dname"), obj_end, r.settings.difficulty_name, sizeof(r.settings.difficulty_name));
        aa_parse_json_str(aa_find_key(obj_start, obj_end, "weap"), obj_end, r.settings.weapon, sizeof(r.settings.weapon));
        aa_parse_json_str(aa_find_key(obj_start, obj_end, "idev"), obj_end, r.settings.input_device, sizeof(r.settings.input_device));
        aa_parse_json_str(aa_find_key(obj_start, obj_end, "curve"), obj_end, r.settings.curve, sizeof(r.settings.curve));
        r.settings.sens_cm_per_360 = aa_parse_json_float(aa_find_key(obj_start, obj_end, "cm360"), 0.0f);
        r.settings.fov_deg = aa_parse_json_float(aa_find_key(obj_start, obj_end, "fov"), 75.0f);
        r.settings.gyro_sens = aa_parse_json_float(aa_find_key(obj_start, obj_end, "gsens"), 0.0f);
        r.settings.free_aim_active = aa_parse_json_int(aa_find_key(obj_start, obj_end, "fa"), 0);
        r.settings.seed = (uint32_t)aa_parse_json_int(aa_find_key(obj_start, obj_end, "seed"), 0);

        aa_run_metrics_t* m = &r.metrics;
        m->shots = aa_parse_json_int(aa_find_key(obj_start, obj_end, "shots"), 0);
        m->hits  = aa_parse_json_int(aa_find_key(obj_start, obj_end, "hits"), 0);
        m->pellets_fired = aa_parse_json_int(aa_find_key(obj_start, obj_end, "pf"), 0);
        m->pellets_hit   = aa_parse_json_int(aa_find_key(obj_start, obj_end, "ph"), 0);
        m->kills = aa_parse_json_int(aa_find_key(obj_start, obj_end, "kills"), 0);
        m->duration_s = aa_parse_json_float(aa_find_key(obj_start, obj_end, "dur"), 0.0f);
        m->accuracy_pct = aa_parse_json_float(aa_find_key(obj_start, obj_end, "acc"), 0.0f);
        m->pellet_hit_pct = aa_parse_json_float(aa_find_key(obj_start, obj_end, "ppct"), 0.0f);
        m->first_shot_hit_pct = aa_parse_json_float(aa_find_key(obj_start, obj_end, "fsh"), 0.0f);
        m->headshot_pct = aa_parse_json_float(aa_find_key(obj_start, obj_end, "hs"), 0.0f);
        m->reaction_time_ms = aa_parse_json_float(aa_find_key(obj_start, obj_end, "rt"), 0.0f);
        m->acquisition_time_ms = aa_parse_json_float(aa_find_key(obj_start, obj_end, "acq"), 0.0f);
        m->ttk_ms = aa_parse_json_float(aa_find_key(obj_start, obj_end, "ttk"), 0.0f);
        m->fitts_id_mean_bits = aa_parse_json_float(aa_find_key(obj_start, obj_end, "fid"), 0.0f);
        m->fitts_throughput_bps = aa_parse_json_float(aa_find_key(obj_start, obj_end, "ftp"), 0.0f);
        m->overshoot_pct = aa_parse_json_float(aa_find_key(obj_start, obj_end, "ov"), 0.0f);
        m->undershoot_pct = aa_parse_json_float(aa_find_key(obj_start, obj_end, "un"), 0.0f);
        m->mean_submovements = aa_parse_json_float(aa_find_key(obj_start, obj_end, "subm"), 0.0f);
        m->mean_shot_error_deg = aa_parse_json_float(aa_find_key(obj_start, obj_end, "serr"), 0.0f);
        m->time_on_target_pct = aa_parse_json_float(aa_find_key(obj_start, obj_end, "tot"), 0.0f);
        m->rms_error_deg = aa_parse_json_float(aa_find_key(obj_start, obj_end, "rms"), 0.0f);
        m->signed_lead_lag_deg = aa_parse_json_float(aa_find_key(obj_start, obj_end, "lead"), 0.0f);
        m->reversal_reaction_ms = aa_parse_json_float(aa_find_key(obj_start, obj_end, "rev"), 0.0f);
        m->smoothness_score = aa_parse_json_float(aa_find_key(obj_start, obj_end, "smooth"), 0.0f);
        m->stability_jitter_rms_deg = aa_parse_json_float(aa_find_key(obj_start, obj_end, "jit"), 0.0f);
        m->stability_drift_deg_s = aa_parse_json_float(aa_find_key(obj_start, obj_end, "drift"), 0.0f);
        m->shots_early = aa_parse_json_int(aa_find_key(obj_start, obj_end, "early"), 0);
        m->shots_late = aa_parse_json_int(aa_find_key(obj_start, obj_end, "late"), 0);
        m->mean_timing_bias_ms = aa_parse_json_float(aa_find_key(obj_start, obj_end, "tbias"), 0.0f);
        m->acc_moving_pct = aa_parse_json_float(aa_find_key(obj_start, obj_end, "acc_mov"), 0.0f);
        m->acc_standing_pct = aa_parse_json_float(aa_find_key(obj_start, obj_end, "acc_std"), 0.0f);
        m->mean_shot_speed_mps = aa_parse_json_float(aa_find_key(obj_start, obj_end, "sspd"), 0.0f);
        m->duel_rounds_played = aa_parse_json_int(aa_find_key(obj_start, obj_end, "drp"), 0);
        m->duel_rounds_won = aa_parse_json_int(aa_find_key(obj_start, obj_end, "drw"), 0);
        m->duel_win_rate_pct = aa_parse_json_float(aa_find_key(obj_start, obj_end, "dwin"), 0.0f);
        m->duel_damage_dealt = aa_parse_json_float(aa_find_key(obj_start, obj_end, "ddmg"), 0.0f);
        m->duel_damage_taken = aa_parse_json_float(aa_find_key(obj_start, obj_end, "dtkn"), 0.0f);
        m->duel_ttk_ms = aa_parse_json_float(aa_find_key(obj_start, obj_end, "dttk"), 0.0f);
        m->duel_time_to_first_dmg_ms = aa_parse_json_float(aa_find_key(obj_start, obj_end, "dtfd"), 0.0f);
        m->duel_crosshair_placement_err_deg = aa_parse_json_float(aa_find_key(obj_start, obj_end, "dxh"), 0.0f);
        m->skill_rating = aa_parse_json_float(aa_find_key(obj_start, obj_end, "rating"), 0.0f);

        aa_parse_int_array8(aa_find_key(obj_start, obj_end, "oct_c"), obj_end, m->octant_count);
        aa_parse_int_array8(aa_find_key(obj_start, obj_end, "oct_o"), obj_end, m->octant_overshoot);
        aa_parse_int_array8(aa_find_key(obj_start, obj_end, "oct_u"), obj_end, m->octant_undershoot);

        aa_session_add_run(session, &r);
        loaded++;
    }
    return loaded;
}

int aa_export_csv_header(char* buf, size_t cap) {
    if (!buf || cap == 0) return 0;
    return snprintf(buf, cap,
        "timestamp,skill,scenario,difficulty,difficulty_level,score,rating,settings_tag,weapon,device,"
        "cm_per_360,fov_deg,gyro_sens,free_aim,seed,duration_s,shots,hits,accuracy_pct,pellets_hit_pct,"
        "kills,first_shot_hit_pct,headshot_pct,reaction_ms,acquire_ms,ttk_ms,fitts_id_bits,fitts_tp_bps,"
        "overshoot_pct,undershoot_pct,submovements,shot_err_deg,on_target_pct,rms_err_deg,lead_lag_deg,"
        "reversal_ms,smoothness,jitter_rms_deg,drift_deg_s,shots_early,shots_late,timing_bias_ms,"
        "acc_moving_pct,acc_standing_pct,shot_speed_mps,duel_win_pct,duel_dmg_dealt,duel_dmg_taken,"
        "duel_ttk_ms,duel_tfd_ms,duel_xhair_err_deg");
}

int aa_export_run_csv_row(const aa_run_summary_t* r, char* buf, size_t cap) {
    if (!r || !buf || cap == 0) return 0;
    const aa_run_metrics_t* m = &r->metrics;
    return snprintf(buf, cap,
        "%s,%s,%s,%s,%.2f,%d,%.2f,%s,%s,%s,%.2f,%.1f,%.2f,%d,%u,%.2f,%d,%d,%.2f,%.2f,"
        "%d,%.2f,%.2f,%.1f,%.1f,%.1f,%.3f,%.3f,%.2f,%.2f,%.2f,%.3f,%.2f,%.3f,%.3f,"
        "%.1f,%.1f,%.3f,%.3f,%d,%d,%.1f,%.2f,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,%.1f,%.2f",
        r->timestamp, aa_skill_key(r->skill), r->settings.scenario_name, r->settings.difficulty_name,
        r->difficulty_level, r->score, m->skill_rating, r->settings.tag, r->settings.weapon,
        aa_device_name(r->dominant_device), r->settings.sens_cm_per_360, r->settings.fov_deg,
        r->settings.gyro_sens, r->settings.free_aim_active, r->settings.seed,
        m->duration_s, m->shots, m->hits, m->accuracy_pct, m->pellet_hit_pct,
        m->kills, m->first_shot_hit_pct, m->headshot_pct, m->reaction_time_ms, m->acquisition_time_ms,
        m->ttk_ms, m->fitts_id_mean_bits, m->fitts_throughput_bps, m->overshoot_pct, m->undershoot_pct,
        m->mean_submovements, m->mean_shot_error_deg, m->time_on_target_pct, m->rms_error_deg,
        m->signed_lead_lag_deg, m->reversal_reaction_ms, m->smoothness_score,
        m->stability_jitter_rms_deg, m->stability_drift_deg_s, m->shots_early, m->shots_late,
        m->mean_timing_bias_ms, m->acc_moving_pct, m->acc_standing_pct, m->mean_shot_speed_mps,
        m->duel_win_rate_pct, m->duel_damage_dealt, m->duel_damage_taken,
        m->duel_ttk_ms, m->duel_time_to_first_dmg_ms, m->duel_crosshair_placement_err_deg);
}
