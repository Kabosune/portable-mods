#pragma once

// Phase 4: 1v1 Duel Arena vs Humanlike Bot.
// Pure headless simulation (no GL / SDL / ImGui) in sandbox_sim so it is stepped on the fixed
// sim clock and thoroughly unit-tested in sandbox_smoke_tests.
//
// Features:
// - Bot uses exact dummy_parts() human-proportioned hitboxes & weapon_defaults() weapon rules.
// - Quake-movement-style physics (qm_step) + Jolt static world collision/elevation/ramp walking.
// - Tactical ADAD strafing, cover peeking, and flank repositioning with STRICT Jolt LOS checks
//   (zero wallhacks: bot never sees, tracks, or shoots through cover).
// - Humanlike aim model: reaction delay, ballistic flick + micro-correction, tracking lag,
//   angular noise, headshot bias, recoil & spread. 4 difficulty presets + 5 advanced sliders.
// - Round loop (configurable HP, first-to-N rounds, countdown & symmetric respawn), arena-only
//   player damage, directional damage events, and full mods/aim-analytics integration.

#include "aim_analytics.h"
#include "gym_map.h"
#include "math_types.h"
#include "physics_world.h"
#include "qm_physics.h"
#include "range_common.h"
#include "range_dummy.h"
#include "weapons.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sb {

enum class DuelDifficulty : int {
    Easy = 0,
    Medium,
    Hard,
    Pro,
    Count
};
constexpr int kDuelDifficultyCount = static_cast<int>(DuelDifficulty::Count);

const char* duel_difficulty_name(DuelDifficulty d);
const char* duel_difficulty_key(DuelDifficulty d);
float       duel_difficulty_scalar(DuelDifficulty d);

struct DuelBotParams {
    float reaction_ms           = 260.0f; // Delay before reacting / firing on new LOS (100..550 ms)
    float aim_error_deg         = 2.60f;  // Baseline human angular noise / jitter (0.3..7.0 deg)
    float tracking_skill        = 0.52f;  // 0.1..0.98 (higher = lower tracking lag on direction changes)
    float strafe_aggressiveness = 0.50f;  // 0.0..1.0 (ADAD tempo, peek frequency, jump/crouch mix)
    float headshot_bias         = 0.28f;  // 0.0..0.9 (tendency to aim at head vs upper chest)
};

DuelBotParams duel_bot_preset(DuelDifficulty d);

struct DuelConfig {
    DuelDifficulty difficulty        = DuelDifficulty::Medium;
    DuelBotParams  bot_params        = duel_bot_preset(DuelDifficulty::Medium);
    WeaponId       bot_weapon        = WeaponId::AutoRifle;
    float          player_max_hp     = 100.0f;
    float          bot_max_hp        = 100.0f;
    int            first_to_rounds   = 5;
    float          round_countdown_s = 1.6f;
    float          round_end_pause_s = 1.4f;
    uint32_t       seed              = 7777u;

    void apply_difficulty_preset(DuelDifficulty d) {
        difficulty = d;
        bot_params = duel_bot_preset(d);
    }
};

enum class DuelPhase : int {
    Idle = 0,
    Countdown,
    Fighting,
    RoundOver,
    MatchOver
};

struct DuelBotShotEvent {
    Vec3      muzzle_pos{};
    Vec3      hit_point{};
    bool      hit_player      = false;
    float     damage          = 0.0f;
    DummyZone zone            = DummyZone::UpperBody;
    WeaponId  weapon          = WeaponId::AutoRifle;
    bool      is_first_pellet = true;
};

struct DuelPlayerDamageEvent {
    float     damage     = 0.0f;
    DummyZone zone       = DummyZone::UpperBody;
    Vec3      source_pos{}; // Bot eye/muzzle world pos (drives directional damage indicator)
    bool      killed     = false;
};

struct DuelStepEvents {
    std::vector<DuelBotShotEvent>      bot_shots;
    std::vector<DuelPlayerDamageEvent> player_damage;
    bool                               respawn_player   = false;
    Vec3                               respawn_pos{};
    float                              respawn_yaw_rad  = 0.0f;
    bool                               round_started    = false;
    bool                               round_ended      = false;
    bool                               round_player_won = false;
    bool                               match_finished   = false;
};

struct DuelPlayerShotFeedback {
    bool      hit          = false;
    bool      killed       = false;
    int       pellets_hit  = 0;
    int       head_pellets = 0;
    float     damage       = 0.0f;
    float     first_dist   = 0.0f;
    DummyZone best_zone    = DummyZone::LowerLimbs;
};

class DuelArena {
public:
    DuelArena();

    float player_width = 1.0f; // The same for its width, below 1 only for very short players
    float player_scale = 1.0f; // Player height against the 1.8 m body the hitboxes were made for

    void start_match(const DuelConfig& cfg,
                     const DuelArenaLayout& layout,
                     const aa_settings_snapshot_t& settings_snap,
                     double sim_time_sec);
    void stop_match();
    void dismiss();

    // Fixed-step update. Player takes damage ONLY when phase == Fighting and player_feet is inside layout.
    void step(float dt,
              double sim_time_sec,
              const PhysicsWorld* physics,
              Vec3 player_feet,
              Vec3 player_eye,
              Vec3 player_aim_dir,
              float player_yaw_rad,
              bool player_crouching,
              const float reticle_deg[2],
              float fov_deg,
              aa_input_device_t device,
              float raw_in_x,
              float raw_in_y,
              float player_speed_mps,
              bool player_on_ground,
              DuelStepEvents& out_events);

    // Handle player shot pellets against the bot's human-proportioned dummy_parts() hitboxes.
    DuelPlayerShotFeedback on_player_shot_pellets(double sim_time_sec,
                                                  Vec3 eye,
                                                  const std::vector<Vec3>& dirs,
                                                  const std::vector<float>& world_max_dists,
                                                  int weapon_id,
                                                  const WeaponStats& weapon_stats,
                                                  float player_speed_mps,
                                                  std::vector<float>* out_hit_dists = nullptr,
                                                  std::vector<bool>* out_hit_flags = nullptr);

    // Oriented hitbox raycast against the bot (only when alive during Countdown/Fighting).
    DummyHit raycast_bot(Vec3 origin, Vec3 dir_unit, float max_dist, float grow = 0.0f) const;

    // A shot whose bolts are still on their way: every bolt that reaches the bot (dist_m = how far it flew), then the whole
    // pull once. The round goes on until on_bolts_over gets a pull that killed.
    DuelPlayerShotFeedback on_bolt_hit(const DummyHit& hit, float dist_m, const WeaponStats& weapon_stats);
    void on_bolts_over(double sim_time_sec, const BoltPull& pull);

    // Blasts, fire and smoke. Launchers: the pull is recorded by on_bolts_over later, which also ends the round. from_grenade:
    // the round ends here
    DuelPlayerShotFeedback on_blast(double sim_time_sec, float damage, bool from_grenade);
    // Your own blast. Returns false when no round is being fought. The round is lost at 0 health
    bool hurt_player(double sim_time_sec, float damage, DuelPlayerDamageEvent& out_event);
    void push_bot(Vec3 dv);
    void set_bot_velocity(Vec3 v); // for a pull that lasts
    void reel_bot(Vec3 v);         // on a rope: call it every step while it lasts. The feet do not brake meanwhile
    int  bot_life() const { return bot_life_; } // another number in every round
    struct Smoke { Vec3 center{}; float radius = 0.0f; };
    std::vector<Smoke> smoke;      // the bot does not see through these. The host sets them every step
    float bot_slow = 0.0f;         // share of its walking and turning a shock takes away, set every step

    // Render bot mannequin, held weapon, muzzle flash, and floating HP bar.
    void append_render_boxes(std::vector<RenderBox>& out) const;

    // Accessors
    DuelPhase phase() const { return phase_; }
    bool      active() const { return phase_ == DuelPhase::Countdown || phase_ == DuelPhase::Fighting || phase_ == DuelPhase::RoundOver; }
    bool      fighting() const { return phase_ == DuelPhase::Fighting; }
    bool      match_over() const { return phase_ == DuelPhase::MatchOver; }
    int       round_number() const { return round_number_; }
    int       player_rounds() const { return player_rounds_; }
    int       bot_rounds() const { return bot_rounds_; }
    float     player_hp() const { return player_hp_; }
    // Health the player can get back right now: 0 unless alive in a running round
    float     player_missing_hp() const { return fighting() && player_hp_ > 0.0f ? cfg_.player_max_hp - player_hp_ : 0.0f; }
    void      heal_player(float hp) { if (hp > 0.0f) player_hp_ += hp < player_missing_hp() ? hp : player_missing_hp(); }
    float     bot_hp() const { return bot_hp_; }
    float     phase_timer() const { return phase_timer_; }
    bool      last_round_player_won() const { return last_round_player_won_; }
    bool      player_won_match() const { return player_rounds_ >= cfg_.first_to_rounds; }

    Vec3      bot_feet_pos() const { return bot_feet_; }
    Vec3      bot_eye_pos() const;
    Vec3      bot_muzzle_pos() const;
    Vec3      bot_velocity() const { return {bot_qm_.vel[0], bot_qm_.vel[1], bot_qm_.vel[2]}; }
    bool      bot_on_ground() const { return bot_on_ground_; }
    float     bot_yaw_rad() const { return bot_render_yaw_; }
    float     bot_crouch_amount() const { return bot_crouch_; }
    bool      bot_has_los() const { return bot_has_los_; }
    bool      bot_alive() const { return bot_hp_ > 0.0f && (phase_ == DuelPhase::Countdown || phase_ == DuelPhase::Fighting); }
    Vec3      bot_zone_aim_point(DummyZone z) const;
    void      bot_part_world_box(int part_index, Vec3& center, Vec3& half) const;

    const DuelConfig&       config() const { return cfg_; }
    const DuelArenaLayout&  layout() const { return layout_; }
    const aa_run_metrics_t& live_metrics() const { return live_metrics_; }
    const aa_run_summary_t& last_summary() const { return last_summary_; }
    const aa_replay_t&      last_worst_replay() const { return last_worst_replay_; }
    int                     bot_shots_fired() const { return bot_shots_fired_; }
    int                     bot_shots_hit() const { return bot_shots_hit_; }
    int                     bot_headshots() const { return bot_headshots_; }

    // Direct state placement for deterministic headless tests.
    void debug_set_bot_state(Vec3 feet, float render_yaw_rad);
    // Populate a synthetic finished duel match summary for instant UI preview (--duel-show-summary).
    void seed_demo_summary(const DuelConfig& cfg, const aa_settings_snapshot_t& settings_snap);

private:
    void hurt_bot(DuelPlayerShotFeedback& fb); // takes fb.damage off the bot and fills in fb.killed
    void record_player_shot(double sim_time_sec, Vec3 aim, int weapon_id, int pellets, float player_speed_mps, const DuelPlayerShotFeedback& fb);

    enum class BotTactic : int {
        StrafeEngage = 0,
        PeekCover,
        Reposition,
    };

    void begin_round(double sim_time_sec, DuelStepEvents& out_events);
    void end_round(double sim_time_sec, bool player_won, DuelStepEvents& out_events);
    void finish_match(double sim_time_sec);

    bool check_los(const PhysicsWorld* physics, Vec3 from, Vec3 to) const;
    bool check_bot_sees_player(const PhysicsWorld* physics, Vec3 bot_eye, Vec3 player_feet, Vec3 player_eye, bool player_crouching) const;
    bool check_player_sees_bot(const PhysicsWorld* physics, Vec3 player_eye) const;

    void step_bot_movement(float dt, const PhysicsWorld* physics, Vec3 player_feet, bool has_los);
    void step_bot_aim_and_fire(float dt,
                               double sim_time_sec,
                               const PhysicsWorld* physics,
                               Vec3 player_feet,
                               Vec3 player_eye,
                               float player_yaw_rad,
                               bool player_crouching,
                               bool player_in_arena,
                               DuelStepEvents& out_events);

    DummyHit raycast_player_hitbox(Vec3 origin, Vec3 dir_unit, float max_dist,
                                   Vec3 player_feet, float player_yaw_rad, bool player_crouching) const;
    float    zone_mult(DummyZone z) const;
    float    gaussian_approx();
    void     pick_reposition_waypoint(Vec3 player_feet);
    void     update_analytics_target(double sim_time_sec, Vec3 player_eye, bool player_sees_bot, bool spawn_new);

    DuelConfig       cfg_{};
    DuelArenaLayout  layout_{};
    DuelPhase        phase_                = DuelPhase::Idle;
    RangeRng         rng_{7777u};
    double           sim_time_             = 0.0;
    float            phase_timer_          = 0.0f;
    bool             need_initial_respawn_ = false;

    int              round_number_         = 0;
    int              player_rounds_        = 0;
    int              bot_rounds_           = 0;
    bool             last_round_player_won_= false;
    float            player_hp_            = 100.0f;
    float            bot_hp_               = 100.0f;
    float            round_dmg_dealt_      = 0.0f;
    float            round_dmg_taken_      = 0.0f;

    // Bot physical state (Quake-movement solver + Jolt collision)
    qm_params_t      bot_qm_params_{};
    qm_state_t       bot_qm_{};
    Vec3             bot_feet_{};
    bool             bot_on_ground_        = true;
    Vec3             bot_slope_normal_{0.0f, 0.0f, 1.0f};
    float            bot_render_yaw_       = kPi; // dummy_parts() yaw (local -Y = forward)
    float            bot_crouch_           = 0.0f;
    float            bot_crouch_target_    = 0.0f;
    float            bot_reeled_sec_       = 0.0f; // the rope still holds it this long without another reel_bot()
    int              bot_life_             = next_target_life();

    // Bot tactical movement state
    BotTactic        bot_tactic_           = BotTactic::StrafeEngage;
    float            tactic_timer_         = 0.0f;
    float            strafe_dir_           = 1.0f;
    float            strafe_leg_timer_     = 0.0f;
    float            jump_cooldown_        = 0.0f;
    Vec3             waypoint_{};
    Vec3             last_seen_player_pos_{};
    bool             have_last_seen_       = false;
    float            time_since_seen_      = 99.0f;

    // Bot humanlike aim & weapon state
    bool             bot_has_los_          = false;
    float            los_hold_time_        = 0.0f;  // continuous LOS duration since sighting
    float            cur_reaction_req_s_   = 0.26f; // sampled reaction threshold for current sighting
    float            bot_aim_yaw_deg_      = 0.0f;  // aa convention: + = right (atan2(dx, dy))
    float            bot_aim_pitch_deg_    = 0.0f;  // + = up
    float            bot_aim_vel_yaw_      = 0.0f;
    float            bot_aim_vel_pitch_    = 0.0f;
    Vec3             perceived_target_pos_{};
    bool             have_perceived_pos_   = false;
    float            aim_noise_phase_      = 0.0f;
    float            aim_bias_yaw_deg_     = 0.0f;
    float            aim_bias_pitch_deg_   = 0.0f;
    float            aim_bias_timer_       = 0.0f;
    float            bot_fire_cooldown_    = 0.0f;
    float            bot_recoil_pitch_deg_ = 0.0f;
    float            bot_recoil_yaw_deg_   = 0.0f;
    float            bot_muzzle_flash_     = 0.0f;
    float            bot_hit_flash_        = 0.0f;
    DummyZone        bot_hit_zone_         = DummyZone::UpperBody;
    bool             bot_hit_kill_         = false;

    int              bot_shots_fired_      = 0;
    int              bot_shots_hit_        = 0;
    int              bot_headshots_        = 0;

    // Analytics integration
    aa_run_t         live_run_{};
    aa_run_metrics_t live_metrics_{};
    aa_run_summary_t last_summary_{};
    aa_replay_t      last_worst_replay_{};
    int              bot_target_id_        = 1;
    bool             target_spawned_round_ = false;
    float            prev_bot_tgt_yaw_     = 0.0f;
    float            prev_bot_tgt_pitch_   = 0.0f;
    bool             have_prev_tgt_ang_    = false;
};

} // namespace sb
