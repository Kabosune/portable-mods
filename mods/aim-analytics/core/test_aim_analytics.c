#include "aim_analytics.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg)                                                    \
    do {                                                                    \
        if (cond) {                                                         \
            g_pass++;                                                       \
        } else {                                                            \
            g_fail++;                                                       \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); \
        }                                                                   \
    } while (0)

static void test_flick_fitts_octants_and_replay(void) {
    aa_run_t run;
    aa_settings_snapshot_t snap;
    memset(&snap, 0, sizeof(snap));
    strcpy(snap.tag, "KBM_32cm");
    strcpy(snap.scenario_name, "Static Grid");
    strcpy(snap.weapon, "battle");
    snap.sens_cm_per_360 = 32.0f;
    snap.fov_deg = 75.0f;

    aa_run_begin(&run, AA_SKILL_STATIC_CLICKING, &snap, 0.0, 10.0f);

    double t = 0.0;
    const double dt = 1.0 / 120.0;

    /* Initial frame at (0, 0) */
    aa_frame_sample_t fs;
    memset(&fs, 0, sizeof(fs));
    fs.time_sec = t;
    fs.device = AA_DEV_KBM;
    fs.fov_deg = 75.0f;
    aa_on_frame(&run, &fs);

    /* Engagement 1: Target to the Right (+10 deg yaw, 0 pitch), size 2 deg -> overshoot to +13 deg, then back and headshot */
    aa_target_event_t te;
    memset(&te, 0, sizeof(te));
    te.target_id = 1;
    te.time_sec = t;
    te.yaw_deg = 10.0f;
    te.pitch_deg = 0.0f;
    te.width_deg = 2.0f;
    te.height_deg = 2.0f;
    te.visible = 1;
    te.primary = 1;
    aa_on_target_spawn(&run, &te);

    /* Wait 180 ms reaction delay */
    for (int i = 0; i < 22; ++i) {
        t += dt;
        fs.time_sec = t;
        aa_on_frame(&run, &fs);
    }
    /* Flick fast from 0 -> 13.0 deg over 120 ms (overshoot past 10 + 1 = 11 deg) */
    for (int i = 1; i <= 15; ++i) {
        t += dt;
        fs.time_sec = t;
        fs.aim_yaw_deg = 13.0f * (float)i / 15.0f;
        fs.raw_input_x = 0.8f;
        aa_on_frame(&run, &fs);
    }
    /* Pause briefly at apex (velocity valley) then correct back to 10.0 deg -> triggers corrective submovement */
    for (int i = 0; i < 3; ++i) {
        t += dt;
        fs.time_sec = t;
        fs.raw_input_x = 0.0f;
        aa_on_frame(&run, &fs);
    }
    for (int i = 1; i <= 10; ++i) {
        t += dt;
        fs.time_sec = t;
        fs.aim_yaw_deg = 13.0f - 3.0f * (float)i / 10.0f;
        fs.raw_input_x = -0.3f;
        aa_on_frame(&run, &fs);
    }
    aa_shot_event_t se;
    memset(&se, 0, sizeof(se));
    se.time_sec = t;
    se.aim_yaw_deg = 10.0f;
    se.aim_pitch_deg = 0.0f;
    se.hit = 1;
    se.killed = 1;
    se.target_id = 1;
    se.zone = AA_ZONE_HEAD;
    se.damage = 100.0f;
    se.player_speed_mps = 0.0f;
    aa_on_shot(&run, &se);
    aa_on_target_despawn(&run, 1, t, 1);

    /* Engagement 2: Target to the Left (0 deg yaw from 10 deg -> -10 deg delta, octant 4 = Left), undershoot stop halfway then finish */
    te.target_id = 2;
    te.time_sec = t;
    te.yaw_deg = 0.0f;
    te.pitch_deg = 0.0f;
    aa_on_target_spawn(&run, &te);
    for (int i = 0; i < 20; ++i) { t += dt; fs.time_sec = t; aa_on_frame(&run, &fs); }
    for (int i = 1; i <= 10; ++i) {
        t += dt; fs.time_sec = t;
        fs.aim_yaw_deg = 10.0f - 5.0f * (float)i / 10.0f; /* move to 5.0 */
        aa_on_frame(&run, &fs);
    }
    for (int i = 0; i < 6; ++i) { t += dt; fs.time_sec = t; aa_on_frame(&run, &fs); } /* stop short -> undershoot */
    for (int i = 1; i <= 10; ++i) {
        t += dt; fs.time_sec = t;
        fs.aim_yaw_deg = 5.0f - 5.0f * (float)i / 10.0f; /* finish to 0.0 */
        aa_on_frame(&run, &fs);
    }
    se.time_sec = t;
    se.aim_yaw_deg = 0.0f;
    se.target_id = 2;
    se.zone = AA_ZONE_UPPER;
    aa_on_shot(&run, &se);
    aa_on_target_despawn(&run, 2, t, 1);

    aa_run_summary_t sum;
    aa_run_finish(&run, t, 200, 1.0f, "2026-11-30T12:00:00", &sum);
    const aa_run_metrics_t* m = &sum.metrics;

    CHECK(m->shots == 2 && m->hits == 2 && m->kills == 2 && fabsf(m->accuracy_pct - 100.0f) < 0.01f,
          "Flick run records shots, hits, kills, 100% accuracy");
    CHECK(fabsf(m->first_shot_hit_pct - 100.0f) < 0.01f && fabsf(m->headshot_pct - 50.0f) < 0.01f &&
          fabsf(m->upper_pct - 50.0f) < 0.01f,
          "First-shot hit % and head/upper zone split computed accurately");
    CHECK(m->reaction_time_ms > 120.0f && m->reaction_time_ms < 260.0f,
          "Reaction time measures ~180 ms onset delay before movement toward target");
    CHECK(m->fitts_id_mean_bits > 2.3f && m->fitts_id_mean_bits < 2.8f && m->fitts_throughput_bps > 2.0f,
          "Fitts ID (log2(10/2 + 1) ~= 2.58 bits) and throughput computed");
    CHECK(m->octant_count[0] == 1 && m->octant_overshoot[0] == 1 &&
          m->octant_count[4] == 1 && m->octant_undershoot[4] == 1,
          "8-octant breakdown classifies Right overshoot (oct 0) and Left undershoot (oct 4)");
    CHECK(m->mean_submovements >= 0.5f, "Corrective submovements detected after velocity valley");
    const aa_replay_t* rep = aa_run_worst_replay(&run);
    CHECK(rep != NULL && rep->valid && rep->count >= 10 && rep->overshoot_deg > 1.0f,
          "Worst-engagement replay captured with crosshair & target paths");
}

static void test_tracking_lead_lag_reversals_and_stability(void) {
    aa_run_t run;
    aa_settings_snapshot_t snap;
    memset(&snap, 0, sizeof(snap));
    strcpy(snap.tag, "TrackTest");
    aa_run_begin(&run, AA_SKILL_REACTIVE_TRACKING, &snap, 0.0, 4.0f);

    const double dt = 1.0 / 120.0;
    double t = 0.0;
    float tgt_yaw = 0.0f;
    float tgt_vel = 20.0f; /* +20 deg/s right */

    aa_target_event_t te;
    memset(&te, 0, sizeof(te));
    te.target_id = 10;
    te.time_sec = 0.0;
    te.yaw_deg = tgt_yaw;
    te.vel_yaw_deg_s = tgt_vel;
    te.width_deg = 3.0f;
    te.height_deg = 3.0f;
    te.visible = 1;
    te.primary = 1;
    aa_on_target_spawn(&run, &te);

    aa_frame_sample_t fs;
    memset(&fs, 0, sizeof(fs));
    fs.device = AA_DEV_KBM;
    fs.fov_deg = 75.0f;

    /* Phase A (0..1.5s): trail behind moving target by 0.6 deg (signed_lead_lag ~= -0.6) */
    for (int i = 0; i < 180; ++i) {
        t += dt;
        tgt_yaw += tgt_vel * (float)dt;
        te.time_sec = t;
        te.yaw_deg = tgt_yaw;
        te.vel_yaw_deg_s = tgt_vel;
        aa_on_target_update(&run, &te);

        fs.time_sec = t;
        fs.aim_yaw_deg = tgt_yaw - 0.6f; /* trailing behind +vel target */
        fs.raw_input_x = 0.2f;
        aa_on_frame(&run, &fs);
    }

    /* Reversal at t = 1.5s: target flips to -20 deg/s; player keeps going right for 200 ms, then reverses */
    tgt_vel = -20.0f;
    for (int i = 0; i < 120; ++i) {
        t += dt;
        tgt_yaw += tgt_vel * (float)dt;
        te.time_sec = t;
        te.yaw_deg = tgt_yaw;
        te.vel_yaw_deg_s = tgt_vel;
        aa_on_target_update(&run, &te);

        fs.time_sec = t;
        if (i < 24) { /* 200 ms reaction lag */
            fs.aim_yaw_deg += 15.0f * (float)dt;
        } else {
            fs.aim_yaw_deg = tgt_yaw + 0.6f; /* trailing behind -vel target (aim > tgt) */
        }
        aa_on_frame(&run, &fs);
    }

    /* Phase B: Hold on a still target for 0.6s with small 0.1 deg jitter */
    te.vel_yaw_deg_s = 0.0f;
    for (int i = 0; i < 72; ++i) {
        t += dt;
        te.time_sec = t;
        aa_on_target_update(&run, &te);
        fs.time_sec = t;
        fs.aim_yaw_deg = tgt_yaw + ((i & 1) ? 0.10f : -0.10f);
        aa_on_frame(&run, &fs);
    }

    aa_run_summary_t sum;
    aa_run_finish(&run, t, 850, 1.0f, "2026-11-30T12:05:00", &sum);
    const aa_run_metrics_t* m = &sum.metrics;

    CHECK(m->time_on_target_pct > 75.0f && m->rms_error_deg > 0.3f && m->rms_error_deg < 3.0f,
          "Tracking computes on-target % and RMS angular error");
    CHECK(m->signed_lead_lag_deg < -0.3f && m->signed_lead_lag_deg > -1.5f,
          "Signed lead/lag detects trailing behind moving target (negative deg)");
    CHECK(m->reversals_measured == 1 && m->reversal_reaction_ms >= 170.0f && m->reversal_reaction_ms <= 240.0f,
          "Reversal reaction latency measures ~200 ms flip response");
    CHECK(m->stability_jitter_rms_deg > 0.05f && m->stability_jitter_rms_deg < 0.35f,
          "Stability jitter RMS measured while holding on still target");
    CHECK(m->timeline_count > 10, "Tracking error timeline buckets populated");
}

static void test_timing_movement_and_duel_metrics(void) {
    /* 1. Dynamic clicking early/late + movement aiming */
    aa_run_t run;
    aa_run_begin(&run, AA_SKILL_MOVEMENT_AIMING, NULL, 0.0, 5.0f);
    aa_target_event_t te;
    memset(&te, 0, sizeof(te));
    te.target_id = 1;
    te.time_sec = 0.1;
    te.yaw_deg = 0.0f;
    te.vel_yaw_deg_s = 15.0f; /* moving right */
    te.width_deg = 2.0f;
    te.height_deg = 2.0f;
    te.visible = 1;
    te.primary = 1;
    aa_on_target_spawn(&run, &te);

    /* Shot 1: moving, fired ahead of target (+2.5 deg) -> early miss */
    aa_shot_event_t se;
    memset(&se, 0, sizeof(se));
    se.time_sec = 0.2; se.aim_yaw_deg = 2.5f; se.hit = 0; se.target_id = 1; se.player_speed_mps = 5.0f;
    aa_on_shot(&run, &se);
    /* Shot 2: standing, hit */
    se.time_sec = 0.3; se.aim_yaw_deg = 0.0f; se.hit = 1; se.player_speed_mps = 0.0f;
    aa_on_shot(&run, &se);
    /* Shot 3: standing, fired behind target (-2.5 deg) -> late miss */
    se.time_sec = 0.4; se.aim_yaw_deg = -2.5f; se.hit = 0; se.player_speed_mps = 0.1f;
    aa_on_shot(&run, &se);

    aa_run_summary_t sum;
    aa_run_finish(&run, 1.0, 100, 1.0f, "2026-11-30T12:10:00", &sum);
    CHECK(sum.metrics.shots_early == 1 && sum.metrics.shots_late == 1 && sum.metrics.shots_on_time == 1,
          "Dynamic clicking classifies early, late, and on-time shots relative to moving target");
    CHECK(sum.metrics.shots_moving == 1 && sum.metrics.shots_standing == 2 &&
          fabsf(sum.metrics.acc_moving_pct - 0.0f) < 0.01f &&
          fabsf(sum.metrics.acc_standing_pct - 50.0f) < 0.01f &&
          sum.metrics.mean_shot_speed_mps > 1.5f,
          "Movement aiming splits moving vs standing accuracy and tracks mean shot speed");

    /* 2. Duel metrics */
    aa_run_t duel;
    aa_run_begin(&duel, AA_SKILL_DUEL, NULL, 0.0, 30.0f);
    aa_on_duel_round_begin(&duel, 0.0);
    aa_frame_sample_t fs;
    memset(&fs, 0, sizeof(fs));
    fs.time_sec = 0.1; fs.aim_yaw_deg = 0.0f; fs.aim_pitch_deg = 0.0f; fs.device = AA_DEV_KBM;
    aa_on_frame(&duel, &fs);

    /* Enemy becomes visible with head at (8 deg, 0 deg) -> 8 deg crosshair placement error */
    memset(&te, 0, sizeof(te));
    te.target_id = 99; te.time_sec = 0.2; te.yaw_deg = 8.0f; te.head_yaw_deg = 8.0f; te.has_head = 1;
    te.width_deg = 2.0f; te.height_deg = 4.0f; te.visible = 1; te.primary = 1;
    aa_on_target_spawn(&duel, &te);

    memset(&se, 0, sizeof(se));
    se.time_sec = 0.5; se.aim_yaw_deg = 8.0f; se.hit = 1; se.killed = 1; se.target_id = 99;
    se.zone = AA_ZONE_HEAD; se.damage = 100.0f;
    aa_on_shot(&duel, &se);
    aa_on_player_damaged(&duel, 0.4, 36.0f, AA_ZONE_UPPER);
    aa_on_duel_round_end(&duel, 0.5, 1, 100.0f, 36.0f);

    aa_run_summary_t dsum;
    aa_run_finish(&duel, 1.0, 1, 1.0f, "2026-11-30T12:12:00", &dsum);
    CHECK(dsum.metrics.duel_rounds_played == 1 && dsum.metrics.duel_rounds_won == 1 &&
          fabsf(dsum.metrics.duel_win_rate_pct - 100.0f) < 0.01f &&
          fabsf(dsum.metrics.duel_damage_dealt - 100.0f) < 0.1f &&
          fabsf(dsum.metrics.duel_damage_taken - 36.0f) < 0.1f &&
          fabsf(dsum.metrics.duel_crosshair_placement_err_deg - 8.0f) < 0.1f &&
          fabsf(dsum.metrics.duel_time_to_first_dmg_ms - 500.0f) < 5.0f &&
          fabsf(dsum.metrics.duel_ttk_ms - 500.0f) < 5.0f,
          "Duel analytics record win rate, dmg dealt/taken, TTK, time-to-first-dmg, and crosshair placement error");
}

static void test_session_ab_recommendations_adaptive_and_io(void) {
    aa_session_t sess;
    aa_session_init(&sess);

    aa_run_summary_t r1, r2, r3;
    memset(&r1, 0, sizeof(r1));
    r1.valid = 1; strcpy(r1.timestamp, "2026-11-30T12:00:00"); r1.skill = AA_SKILL_STATIC_CLICKING;
    r1.dominant_device = AA_DEV_KBM; r1.score = 1800; r1.difficulty_level = 1.0f;
    strcpy(r1.settings.tag, "Sens_A"); strcpy(r1.settings.scenario_name, "Static Grid");
    strcpy(r1.settings.weapon, "battle"); r1.settings.sens_cm_per_360 = 35.0f; r1.settings.fov_deg = 75.0f;
    r1.metrics.accuracy_pct = 82.0f; r1.metrics.fitts_throughput_bps = 4.2f; r1.metrics.skill_rating = 68.0f;
    r1.metrics.overshoot_pct = 35.0f;
    r1.metrics.octant_count[0] = 6; r1.metrics.octant_overshoot[0] = 4;
    r1.metrics.octant_count[4] = 6; r1.metrics.octant_overshoot[4] = 1;

    r2 = r1;
    strcpy(r2.timestamp, "2026-11-30T12:02:00");
    strcpy(r2.settings.tag, "Sens_B"); r2.settings.sens_cm_per_360 = 42.0f;
    r2.score = 2150; r2.metrics.accuracy_pct = 91.0f; r2.metrics.fitts_throughput_bps = 5.1f; r2.metrics.skill_rating = 81.0f;

    memset(&r3, 0, sizeof(r3));
    r3.valid = 1; strcpy(r3.timestamp, "2026-11-30T12:04:00"); r3.skill = AA_SKILL_PRECISE_TRACKING;
    r3.dominant_device = AA_DEV_GYRO; r3.score = 620; r3.difficulty_level = 1.0f;
    strcpy(r3.settings.tag, "Sens_B"); strcpy(r3.settings.scenario_name, "Smooth Track");
    r3.metrics.time_on_target_pct = 62.0f; r3.metrics.signed_lead_lag_deg = -0.65f; r3.metrics.skill_rating = 54.0f;

    aa_session_add_run(&sess, &r1);
    aa_session_add_run(&sess, &r2);
    aa_session_add_run(&sess, &r3);

    aa_session_summary_t ss;
    aa_session_summarize(&sess, &ss);
    CHECK(ss.total_runs == 3 && ss.skill_run_counts[AA_SKILL_STATIC_CLICKING] == 2 &&
          ss.skill_run_counts[AA_SKILL_PRECISE_TRACKING] == 1 &&
          ss.by_device[AA_DEV_KBM].runs == 2 && ss.by_device[AA_DEV_GYRO].runs == 1 &&
          ss.consistency_score > 0.0f && ss.consistency_score <= 100.0f,
          "Session summary aggregates 6-skill radar, device breakdown, consistency, and fatigue");

    /* Recommendations */
    aa_recommendation_t tips[AA_MAX_RECOMMENDATIONS];
    int n_tips = aa_generate_recommendations(&r1, &sess, tips, AA_MAX_RECOMMENDATIONS);
    CHECK(n_tips >= 2 && strstr(tips[0].detail, "rightward") != NULL,
          "Recommendations detect rightward overshoot bias in plain language");

    /* Auto-routine prioritizes weakest / untested skills */
    aa_auto_routine_t routine;
    aa_build_auto_routine(&sess, &routine);
    CHECK(routine.count == 4, "Auto-routine queues 4 scenarios targeting weakest skills");

    /* A/B snapshot comparison */
    aa_ab_compare_t ab;
    aa_compare_snapshots(&sess, "Sens_A", "Sens_B", &ab);
    CHECK(ab.valid && ab.runs_a == 1 && ab.runs_b == 2 &&
          ab.acc_a > 80.0f && ab.score_b < ab.score_a,
          "Settings A/B comparison aggregates metrics per settings tag");

    /* Adaptive difficulty pushes up above 75% and down below 75% */
    float up = aa_adaptive_next_difficulty(1.0f, 0.95f, 0.2f, 2.5f);
    float dn = aa_adaptive_next_difficulty(1.0f, 0.45f, 0.2f, 2.5f);
    float eq = aa_adaptive_next_difficulty(1.0f, 0.75f, 0.2f, 2.5f);
    CHECK(up > 1.0f && dn < 1.0f && fabsf(eq - 1.0f) < 1e-5f,
          "Adaptive difficulty tracks ~75% target success rate");

    /* JSON export + import round-trip & CSV export */
    static char json_buf[32768];
    int jlen = aa_export_session_json(&sess, json_buf, sizeof(json_buf));
    CHECK(jlen > 100 && strstr(json_buf, "Sens_A") != NULL && strstr(json_buf, "Sens_B") != NULL,
          "Session exports valid JSON");

    aa_session_t loaded;
    aa_session_init(&loaded);
    int n_loaded = aa_import_session_json(&loaded, json_buf);
    CHECK(n_loaded == 3 && loaded.count == 3 &&
          strcmp(loaded.runs[0].settings.tag, "Sens_A") == 0 &&
          loaded.runs[1].score == 2150 &&
          fabsf(loaded.runs[2].metrics.signed_lead_lag_deg - (-0.65f)) < 0.02f &&
          loaded.runs[0].metrics.octant_overshoot[0] == 4,
          "Session JSON round-trip preserves runs, tags, metrics, and octant arrays");

    char hdr[1024], row[1024];
    int hl = aa_export_csv_header(hdr, sizeof(hdr));
    int rl = aa_export_run_csv_row(&r1, row, sizeof(row));
    CHECK(hl > 100 && rl > 50 && strstr(hdr, "fitts_tp_bps") != NULL && strstr(row, "Sens_A") != NULL,
          "CSV header and run row export cleanly");
}

int main(void) {
    test_flick_fitts_octants_and_replay();
    test_tracking_lead_lag_reversals_and_stability();
    test_timing_movement_and_duel_metrics();
    test_session_ab_recommendations_adaptive_and_io();

    if (g_fail == 0) {
        printf("aim_analytics tests: ALL PASSED (%d assertions)\n", g_pass);
        return 0;
    }
    fprintf(stderr, "aim_analytics tests: %d passed, %d FAILED\n", g_pass, g_fail);
    return 1;
}
