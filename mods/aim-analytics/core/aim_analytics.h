/*
 * aim_analytics.h - Portable pure-C11 engine-agnostic FPS aim & duel analytics library.
 *
 * Zero OS or engine dependencies. Compiles cleanly under C11 (-Wall -Wextra -Werror) and C++20.
 *
 * Coordinate / angle convention:
 *   All aim and target angles are in degrees in a consistent frame relative to the shooter's eye:
 *     yaw_deg   (+ = right, wrapped to [-180, +180] on deltas)
 *     pitch_deg (+ = up)
 *   When free-aim is used, pass the effective shot aim (camera + reticle) in aim_yaw_deg/aim_pitch_deg
 *   and the reticle offset itself in reticle_yaw_deg/reticle_pitch_deg.
 */

#ifndef AIM_ANALYTICS_H
#define AIM_ANALYTICS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AA_MAX_OCTANTS          8
#define AA_TIMELINE_BUCKETS     60
#define AA_MAX_REPLAY_POINTS    240
#define AA_MAX_SESSION_RUNS     256
#define AA_MAX_RECOMMENDATIONS  4
#define AA_MAX_ACTIVE_TARGETS   16

typedef enum aa_skill_type {
    AA_SKILL_STATIC_CLICKING    = 0,
    AA_SKILL_DYNAMIC_CLICKING   = 1,
    AA_SKILL_PRECISE_TRACKING   = 2,
    AA_SKILL_REACTIVE_TRACKING  = 3,
    AA_SKILL_SPEED_SWITCHING    = 4,
    AA_SKILL_EVASIVE_SWITCHING  = 5,
    AA_SKILL_MOVEMENT_AIMING    = 6,
    AA_SKILL_DUEL               = 7,
    AA_SKILL_COUNT              = 8
} aa_skill_type_t;

#define AA_RADAR_SKILL_COUNT 6

typedef enum aa_input_device {
    AA_DEV_UNKNOWN = 0,
    AA_DEV_KBM     = 1,
    AA_DEV_GAMEPAD = 2,
    AA_DEV_GYRO    = 3,
    AA_DEV_TOUCH   = 4,
    AA_DEV_BOT     = 5,
    AA_DEV_COUNT   = 6
} aa_input_device_t;

typedef enum aa_hitbox_zone {
    AA_ZONE_NONE  = 0,
    AA_ZONE_HEAD  = 1,
    AA_ZONE_UPPER = 2,
    AA_ZONE_LIMB  = 3,
    AA_ZONE_COUNT = 4
} aa_hitbox_zone_t;

typedef struct aa_settings_snapshot {
    char     tag[48];            /* Grouping key for A/B comparison (e.g. "KBM 32cm FOV75") */
    char     scenario_name[48];
    char     difficulty_name[24];
    char     weapon[24];
    char     input_device[24];
    char     curve[24];
    float    sens_cm_per_360;
    float    stick_sens;
    float    gyro_sens;
    float    fov_deg;
    int      free_aim_active;
    uint32_t seed;
} aa_settings_snapshot_t;

typedef struct aa_frame_sample {
    double            time_sec;
    float             aim_yaw_deg;
    float             aim_pitch_deg;
    float             reticle_yaw_deg;
    float             reticle_pitch_deg;
    float             fov_deg;
    aa_input_device_t device;
    float             raw_input_x;
    float             raw_input_y;
    float             player_speed_mps;
    int               on_ground;
} aa_frame_sample_t;

typedef struct aa_target_event {
    int    target_id;
    double time_sec;
    float  yaw_deg;
    float  pitch_deg;
    float  vel_yaw_deg_s;
    float  vel_pitch_deg_s;
    float  width_deg;
    float  height_deg;
    float  head_yaw_deg;
    float  head_pitch_deg;
    int    has_head;
    int    visible;
    int    primary;
} aa_target_event_t;

typedef struct aa_shot_event {
    double           time_sec;
    float            aim_yaw_deg;
    float            aim_pitch_deg;
    int              weapon_id;
    int              pellets_fired;
    int              pellets_hit;
    int              hit;
    int              killed;
    int              target_id;
    aa_hitbox_zone_t zone;
    float            damage;
    float            player_speed_mps;
} aa_shot_event_t;

typedef struct aa_replay_point {
    float   rel_t;
    float   aim_yaw_deg;
    float   aim_pitch_deg;
    float   tgt_yaw_deg;
    float   tgt_pitch_deg;
    float   tgt_size_deg;
    uint8_t shot_fired;
    uint8_t shot_hit;
} aa_replay_point_t;

typedef struct aa_replay {
    int               valid;
    int               count;
    int               octant;
    float             severity;        /* Larger = worse engagement (drives worst-engagement selection) */
    float             acquire_ms;
    float             overshoot_deg;
    float             shot_error_deg;
    int               missed;
    aa_replay_point_t points[AA_MAX_REPLAY_POINTS];
} aa_replay_t;

typedef struct aa_run_metrics {
    /* Core counts & accuracy */
    int   shots;
    int   hits;
    int   pellets_fired;
    int   pellets_hit;
    int   kills;
    int   engagements;
    int   first_shot_engagements;
    int   first_shot_hits;
    int   zone_hits[AA_ZONE_COUNT];

    float duration_s;
    float accuracy_pct;
    float pellet_hit_pct;
    float first_shot_hit_pct;
    float headshot_pct;
    float upper_pct;
    float limb_pct;

    /* Flick / Clicking & Fitts' Law */
    float reaction_time_ms;
    float acquisition_time_ms;
    float ttk_ms;
    float fitts_id_mean_bits;
    float fitts_throughput_bps;
    float overshoot_pct;
    float undershoot_pct;
    float mean_submovements;
    float mean_shot_error_deg;

    /* 8-direction octant breakdown (0=E, 1=NE, 2=N, 3=NW, 4=W, 5=SW, 6=S, 7=SE) */
    int   octant_count[AA_MAX_OCTANTS];
    int   octant_overshoot[AA_MAX_OCTANTS];
    int   octant_undershoot[AA_MAX_OCTANTS];
    float octant_mean_err_deg[AA_MAX_OCTANTS];

    /* Tracking */
    float time_on_target_pct;
    float rms_error_deg;
    float signed_lead_lag_deg;     /* + ahead of target velocity, - trailing behind */
    float reversal_reaction_ms;
    int   reversals_measured;
    float smoothness_score;        /* 0..100 (higher = smoother) */
    float rms_jerk_deg_s3;
    float speed_cv;
    int   timeline_count;
    float tracking_err_timeline[AA_TIMELINE_BUCKETS];

    /* Stability (holding on still target) */
    float stability_jitter_rms_deg;
    float stability_drift_deg_s;

    /* Dynamic clicking timing */
    int   shots_early;
    int   shots_late;
    int   shots_on_time;
    float mean_timing_bias_ms;     /* negative = early, positive = late */

    /* Movement aiming / counter-strafe */
    int   shots_moving;
    int   hits_moving;
    int   shots_standing;
    int   hits_standing;
    float acc_moving_pct;
    float acc_standing_pct;
    float mean_shot_speed_mps;

    /* Duel metrics (Phase 4) */
    int   duel_rounds_played;
    int   duel_rounds_won;
    float duel_win_rate_pct;
    float duel_damage_dealt;
    float duel_damage_taken;
    float duel_ttk_ms;
    float duel_time_to_first_dmg_ms;
    float duel_crosshair_placement_err_deg;

    /* Normalized skill score 0..100 for radar & adaptive difficulty */
    float skill_rating;
} aa_run_metrics_t;

typedef struct aa_run_summary {
    int                    valid;
    char                   timestamp[32];
    aa_skill_type_t        skill;
    aa_input_device_t      dominant_device;
    int                    score;
    float                  difficulty_level; /* e.g. 0.0 Easy .. 1.0 Standard .. 2.0 Hard, or adaptive scalar */
    aa_settings_snapshot_t settings;
    aa_run_metrics_t       metrics;
} aa_run_summary_t;

typedef struct aa_device_stats {
    int   runs;
    float mean_accuracy_pct;
    float mean_throughput_bps;
    float mean_on_target_pct;
    float mean_skill_rating;
} aa_device_stats_t;

typedef struct aa_session_summary {
    int               total_runs;
    float             skill_profile[AA_RADAR_SKILL_COUNT];
    int               skill_run_counts[AA_RADAR_SKILL_COUNT];
    float             consistency_score;         /* 0..100 */
    float             fatigue_slope_per_run;     /* + warming up, - fatiguing (rating pts / run) */
    aa_device_stats_t by_device[AA_DEV_COUNT];
} aa_session_summary_t;

typedef struct aa_recommendation {
    char            title[64];
    char            detail[224];
    aa_skill_type_t suggested_skill;
    float           priority; /* higher = more urgent */
} aa_recommendation_t;

typedef struct aa_auto_routine {
    int             count;
    aa_skill_type_t skills[AA_RADAR_SKILL_COUNT];
    float           current_ratings[AA_RADAR_SKILL_COUNT];
} aa_auto_routine_t;

typedef struct aa_ab_compare {
    int   valid;
    char  tag_a[48];
    char  tag_b[48];
    int   runs_a;
    int   runs_b;
    float acc_a, acc_b;
    float throughput_a, throughput_b;
    float reaction_ms_a, reaction_ms_b;
    float on_target_a, on_target_b;
    float rms_err_a, rms_err_b;
    float headshot_a, headshot_b;
    float score_a, score_b;
    float rating_a, rating_b;
} aa_ab_compare_t;

/* Internal tracked target state during a live run */
typedef struct aa_live_target {
    int    active;
    int    target_id;
    double spawn_time;
    float  yaw_deg, pitch_deg;
    float  vel_yaw, vel_pitch;
    float  prev_vel_yaw, prev_vel_pitch;
    float  width_deg, height_deg;
    float  head_yaw_deg, head_pitch_deg;
    int    has_head;
    int    visible;
    int    ever_visible;
    int    primary;
} aa_live_target_t;

/* Active engagement tracker */
typedef struct aa_engagement_state {
    int         active;
    int         target_id;
    double      start_time;
    float       start_aim[2];
    float       tgt_start[2];
    float       tgt_size;
    float       init_dist_deg;
    int         octant;
    int         moved_toward;
    double      first_move_time;
    int         reached;
    double      acquire_time;
    int         overshot;
    float       max_overshoot_deg;
    int         undershot;
    float       max_undershoot_deg;
    /* Submovement segmentation */
    int         peak_seen;
    int         in_valley;
    float       peak_speed_deg_s;
    float       prev_speed_deg_s;
    int         submovements;
    /* Shots in this engagement */
    int         shots_fired;
    int         first_shot_hit;
    float       last_shot_err_deg;
    aa_replay_t replay;
} aa_engagement_state_t;

/* Live run collector */
typedef struct aa_run {
    int                    active;
    aa_skill_type_t        skill;
    aa_settings_snapshot_t settings;
    double                 start_time;
    double                 last_time;
    int                    have_prev_frame;
    float                  prev_aim[2];
    float                  prev_vel[2];
    float                  prev_acc[2];
    int                    have_prev_vel;
    int                    have_prev_acc;
    double                 device_time[AA_DEV_COUNT];

    aa_live_target_t       targets[AA_MAX_ACTIVE_TARGETS];
    aa_engagement_state_t  eng;
    aa_replay_t            worst_replay;

    /* Running accumulators */
    int    shots, hits, pellets_fired, pellets_hit, kills;
    int    engagements, first_shot_engagements, first_shot_hits;
    int    zone_hits[AA_ZONE_COUNT];

    double sum_reaction_ms;    int cnt_reaction;
    double sum_acquire_ms;     int cnt_acquire;
    double sum_ttk_ms;         int cnt_ttk;
    double sum_fitts_id;       int cnt_fitts;
    double sum_fitts_tp;       int cnt_fitts_tp;
    int    cnt_overshoot;
    int    cnt_undershoot;
    double sum_submovements;   int cnt_submovements;
    double sum_shot_err_deg;   int cnt_shot_err;

    int    oct_cnt[AA_MAX_OCTANTS];
    int    oct_over[AA_MAX_OCTANTS];
    int    oct_under[AA_MAX_OCTANTS];
    double oct_err_sum[AA_MAX_OCTANTS];

    /* Tracking accumulators */
    double track_total_s;
    double track_on_s;
    double track_err_sq_sum;   int track_samples;
    double track_lead_sum;     int track_lead_samples;
    double track_speed_sum;
    double track_speed_sq_sum; int track_speed_samples;
    double jerk_sq_sum;        int jerk_samples;

    /* Target direction reversal reaction tracking */
    int    waiting_reversal;
    double reversal_time;
    float  reversal_dir_x;
    double sum_rev_ms;         int cnt_rev;

    /* Timeline error buckets */
    double bucket_err_sq[AA_TIMELINE_BUCKETS];
    int    bucket_cnt[AA_TIMELINE_BUCKETS];
    float  expected_duration_s;

    /* Stability on still target */
    int    still_hold_active;
    float  still_anchor[2];
    double still_start_time;
    double still_jitter_sq_sum; int still_samples;
    double still_drift_sum;     int still_drift_cnt;

    /* Dynamic clicking timing */
    int    shots_early;
    int    shots_late;
    int    shots_on_time;
    double sum_timing_bias_ms; int cnt_timing;

    /* Movement aiming */
    int    shots_moving, hits_moving;
    int    shots_standing, hits_standing;
    double sum_shot_speed_mps;

    /* Duel accumulators */
    int    duel_rounds_played;
    int    duel_rounds_won;
    double duel_dmg_dealt;
    double duel_dmg_taken;
    double duel_round_start_t;
    int    duel_first_dmg_seen;
    double sum_duel_tfd_ms;    int cnt_duel_tfd;
    double sum_duel_ttk_ms;    int cnt_duel_ttk;
    double sum_duel_xhair_err; int cnt_duel_xhair;
    int    duel_round_active;
    double duel_round_dmg_dealt;
} aa_run_t;

/* Multi-run session history */
typedef struct aa_session {
    int              count;
    aa_run_summary_t runs[AA_MAX_SESSION_RUNS];
} aa_session_t;

/* Metadata helpers */
const char* aa_skill_name(aa_skill_type_t skill);
const char* aa_skill_key(aa_skill_type_t skill);
const char* aa_device_name(aa_input_device_t dev);
const char* aa_octant_name(int octant);

/* Run lifecycle & event ingestion */
void aa_run_begin(aa_run_t* run, aa_skill_type_t skill, const aa_settings_snapshot_t* settings,
                  double start_time_sec, float expected_duration_s);
void aa_on_frame(aa_run_t* run, const aa_frame_sample_t* sample);
void aa_on_target_spawn(aa_run_t* run, const aa_target_event_t* ev);
void aa_on_target_update(aa_run_t* run, const aa_target_event_t* ev);
void aa_on_target_despawn(aa_run_t* run, int target_id, double time_sec, int killed);
void aa_on_shot(aa_run_t* run, const aa_shot_event_t* shot);

/* Duel hooks */
void aa_on_duel_round_begin(aa_run_t* run, double time_sec);
void aa_on_player_damaged(aa_run_t* run, double time_sec, float damage, aa_hitbox_zone_t zone);
void aa_on_duel_round_end(aa_run_t* run, double time_sec, int player_won, float damage_dealt, float damage_taken);

/* Finalize a run and produce metrics + summary */
void aa_run_finish(aa_run_t* run, double end_time_sec, int score, float difficulty_level,
                   const char* timestamp, aa_run_summary_t* out_summary);
/* Live snapshot of current metrics mid-run (for optional live metric strip) */
void aa_run_live_metrics(const aa_run_t* run, aa_run_metrics_t* out_metrics);
/* Retrieve the worst engagement replay recorded in the run */
const aa_replay_t* aa_run_worst_replay(const aa_run_t* run);

/* Session management, aggregation, A/B comparison & coaching */
void aa_session_init(aa_session_t* session);
void aa_session_add_run(aa_session_t* session, const aa_run_summary_t* summary);
void aa_session_summarize(const aa_session_t* session, aa_session_summary_t* out);
int  aa_generate_recommendations(const aa_run_summary_t* latest, const aa_session_t* session,
                                 aa_recommendation_t* out_tips, int max_tips);
void aa_build_auto_routine(const aa_session_t* session, aa_auto_routine_t* out_routine);
void aa_compare_snapshots(const aa_session_t* session, const char* tag_a, const char* tag_b,
                          aa_ab_compare_t* out);
int  aa_list_snapshot_tags(const aa_session_t* session, char out_tags[][48], int max_tags);

/* Adaptive difficulty helper: adjusts difficulty scalar to keep player near ~75% success */
float aa_adaptive_next_difficulty(float current_diff, float success_rate_0_to_1, float min_diff, float max_diff);

/* JSON + CSV serialization (pure C11, zero external deps) */
int aa_export_run_json(const aa_run_summary_t* summary, const aa_replay_t* worst_replay, char* buf, size_t cap);
int aa_export_session_json(const aa_session_t* session, char* buf, size_t cap);
int aa_import_session_json(aa_session_t* session, const char* json_text);
int aa_export_csv_header(char* buf, size_t cap);
int aa_export_run_csv_row(const aa_run_summary_t* summary, char* buf, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* AIM_ANALYTICS_H */
