#include "duel_arena.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace sb {

namespace {

static constexpr float kBotRadius      = 0.36f;
static constexpr float kBotStandEye    = 1.60f;
static constexpr float kBotCrouchEye   = 1.08f;
static constexpr float kHeadMult       = 4.0f;
static constexpr float kUpperMult      = 1.0f;
static constexpr float kLimbMult       = 0.75f;

static inline void vec_to_aa_angles(Vec3 d, float& yaw_deg, float& pitch_deg) {
    const float len = std::max(1e-6f, length(d));
    yaw_deg   = std::atan2(d.x, d.y) * kRadToDeg;
    pitch_deg = std::asin(std::clamp(d.z / len, -1.0f, 1.0f)) * kRadToDeg;
}

static inline Vec3 aa_angles_to_dir(float yaw_deg, float pitch_deg) {
    const float y = yaw_deg * kDegToRad;
    const float p = pitch_deg * kDegToRad;
    const float cp = std::cos(p);
    return {cp * std::sin(y), cp * std::cos(y), std::sin(p)};
}

static inline aa_hitbox_zone_t to_aa_zone(DummyZone z) {
    switch (z) {
    case DummyZone::Head:      return AA_ZONE_HEAD;
    case DummyZone::UpperBody: return AA_ZONE_UPPER;
    default:                   return AA_ZONE_LIMB;
    }
}

static std::string current_iso_timestamp() {
    char ts[32] = "2026-01-01T00:00:00";
    const std::time_t now = std::time(nullptr);
    if (const std::tm* lt = std::localtime(&now)) {
        std::strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%S", lt);
    }
    return ts;
}

static const Vec3 kArenaWaypoints[] = {
    {  0.0f, -89.5f, 0.0f}, // South mid peek
    { -2.4f, -89.5f, 0.0f}, // South-west inner box peek
    {  2.4f, -89.5f, 0.0f}, // South-east inner box peek
    { -2.4f, -74.5f, 0.0f}, // North-west inner box peek
    {  2.4f, -74.5f, 0.0f}, // North-east inner box peek
    { -9.6f, -82.0f, 0.0f}, // West outer lane
    {  9.6f, -82.0f, 0.0f}, // East outer lane
    {-15.5f, -94.0f, 0.0f}, // West south ramp foot
    { 15.5f, -94.0f, 0.0f}, // East south ramp foot
    {-15.5f, -82.0f, 2.0f}, // West elevated deck
    { 15.5f, -82.0f, 2.0f}, // East elevated deck
    {  0.0f, -77.5f, 0.0f}, // Center-north control
};
static constexpr int kArenaWaypointCount = static_cast<int>(sizeof(kArenaWaypoints) / sizeof(kArenaWaypoints[0]));

} // namespace

const char* duel_difficulty_name(DuelDifficulty d) {
    switch (d) {
    case DuelDifficulty::Easy:   return "Easy";
    case DuelDifficulty::Medium: return "Medium";
    case DuelDifficulty::Hard:   return "Hard";
    case DuelDifficulty::Pro:    return "Pro";
    default:                     return "Medium";
    }
}

const char* duel_difficulty_key(DuelDifficulty d) {
    switch (d) {
    case DuelDifficulty::Easy:   return "easy";
    case DuelDifficulty::Medium: return "medium";
    case DuelDifficulty::Hard:   return "hard";
    case DuelDifficulty::Pro:    return "pro";
    default:                     return "medium";
    }
}

float duel_difficulty_scalar(DuelDifficulty d) {
    switch (d) {
    case DuelDifficulty::Easy:   return 0.50f;
    case DuelDifficulty::Medium: return 1.00f;
    case DuelDifficulty::Hard:   return 1.50f;
    case DuelDifficulty::Pro:    return 2.00f;
    default:                     return 1.00f;
    }
}

DuelBotParams duel_bot_preset(DuelDifficulty d) {
    DuelBotParams p{};
    switch (d) {
    case DuelDifficulty::Easy:
        p.reaction_ms           = 380.0f;
        p.aim_error_deg         = 4.60f;
        p.tracking_skill        = 0.28f;
        p.strafe_aggressiveness = 0.25f;
        p.headshot_bias         = 0.12f;
        break;
    case DuelDifficulty::Hard:
        p.reaction_ms           = 185.0f;
        p.aim_error_deg         = 1.45f;
        p.tracking_skill        = 0.74f;
        p.strafe_aggressiveness = 0.75f;
        p.headshot_bias         = 0.48f;
        break;
    case DuelDifficulty::Pro:
        p.reaction_ms           = 135.0f;
        p.aim_error_deg         = 0.80f;
        p.tracking_skill        = 0.90f;
        p.strafe_aggressiveness = 0.92f;
        p.headshot_bias         = 0.68f;
        break;
    case DuelDifficulty::Medium:
    default:
        p.reaction_ms           = 260.0f;
        p.aim_error_deg         = 2.60f;
        p.tracking_skill        = 0.52f;
        p.strafe_aggressiveness = 0.50f;
        p.headshot_bias         = 0.28f;
        break;
    }
    return p;
}

DuelArena::DuelArena() {
    qm_preset_defaults(QM_PRESET_QUAKE_VQ3, &bot_qm_params_);
    bot_qm_params_.max_speed    = 6.2f;
    bot_qm_params_.ground_accel = 11.0f;
    bot_qm_params_.air_accel    = 2.2f;
    bot_qm_params_.friction     = 6.5f;
    bot_qm_params_.gravity      = 20.0f;
    bot_qm_params_.jump_speed   = 6.8f;
    qm_state_init(&bot_qm_, &bot_qm_params_);
}

float DuelArena::zone_mult(DummyZone z) const {
    switch (z) {
    case DummyZone::Head:      return kHeadMult;
    case DummyZone::UpperBody: return kUpperMult;
    default:                   return kLimbMult;
    }
}

float DuelArena::gaussian_approx() {
    // Sum of 3 uniforms in [-1, 1] scaled to approximate N(0, 1)
    return (rng_.uniform() + rng_.uniform() + rng_.uniform() - 1.5f) * 1.1547f;
}

Vec3 DuelArena::bot_eye_pos() const {
    const float eh = kBotStandEye + (kBotCrouchEye - kBotStandEye) * std::clamp(bot_crouch_, 0.0f, 1.0f);
    return {bot_feet_.x, bot_feet_.y, bot_feet_.z + eh};
}

Vec3 DuelArena::bot_muzzle_pos() const {
    const Vec3 eye = bot_eye_pos();
    const Vec3 dir = aa_angles_to_dir(bot_aim_yaw_deg_, bot_aim_pitch_deg_);
    const Vec3 right = normalize(cross(dir, {0.0f, 0.0f, 1.0f}));
    return eye + dir * 0.45f + right * 0.16f - Vec3{0.0f, 0.0f, 0.12f};
}

void DuelArena::bot_part_world_box(int part_index, Vec3& center, Vec3& half) const {
    const auto& parts = dummy_parts();
    const DummyPart& p = parts[static_cast<size_t>(std::clamp(part_index, 0, static_cast<int>(parts.size()) - 1))];
    const float zs = 1.0f - 0.32f * std::clamp(bot_crouch_, 0.0f, 1.0f);
    const float c = std::cos(bot_render_yaw_);
    const float s = std::sin(bot_render_yaw_);
    const Vec3 local{p.center.x, p.center.y, p.center.z * zs};
    center = {
        bot_feet_.x + local.x * c - local.y * s,
        bot_feet_.y + local.x * s + local.y * c,
        bot_feet_.z + local.z,
    };
    half = {p.half.x, p.half.y, (p.zone == DummyZone::Head) ? p.half.z : p.half.z * zs};
}

Vec3 DuelArena::bot_zone_aim_point(DummyZone z) const {
    const int idx = (z == DummyZone::Head) ? 0 : (z == DummyZone::UpperBody ? 2 : 9);
    Vec3 c{}, h{};
    bot_part_world_box(idx, c, h);
    return c;
}

void DuelArena::debug_set_bot_state(Vec3 feet, float render_yaw_rad) {
    bot_feet_ = feet;
    bot_render_yaw_ = render_yaw_rad;
    bot_qm_.pos[0] = feet.x;
    bot_qm_.pos[1] = feet.y;
    bot_qm_.pos[2] = feet.z;
    bot_qm_.vel[0] = bot_qm_.vel[1] = bot_qm_.vel[2] = 0.0f;
}

void DuelArena::start_match(const DuelConfig& cfg,
                            const DuelArenaLayout& layout,
                            const aa_settings_snapshot_t& settings_snap,
                            double sim_time_sec) {
    cfg_ = cfg;
    cfg_.player_max_hp     = std::clamp(cfg_.player_max_hp, 25.0f, 300.0f);
    cfg_.bot_max_hp        = std::clamp(cfg_.bot_max_hp, 25.0f, 300.0f);
    cfg_.first_to_rounds   = std::clamp(cfg_.first_to_rounds, 1, 15);
    cfg_.round_countdown_s = std::clamp(cfg_.round_countdown_s, 0.0f, 5.0f);
    cfg_.round_end_pause_s = std::clamp(cfg_.round_end_pause_s, 0.1f, 5.0f);
    cfg_.bot_params.reaction_ms           = std::clamp(cfg_.bot_params.reaction_ms, 80.0f, 700.0f);
    cfg_.bot_params.aim_error_deg         = std::clamp(cfg_.bot_params.aim_error_deg, 0.25f, 8.0f);
    cfg_.bot_params.tracking_skill        = std::clamp(cfg_.bot_params.tracking_skill, 0.05f, 0.98f);
    cfg_.bot_params.strafe_aggressiveness = std::clamp(cfg_.bot_params.strafe_aggressiveness, 0.0f, 1.0f);
    cfg_.bot_params.headshot_bias         = std::clamp(cfg_.bot_params.headshot_bias, 0.0f, 0.95f);

    layout_ = layout;
    rng_.reseed(cfg_.seed);
    sim_time_ = sim_time_sec;
    round_number_ = 0;
    player_rounds_ = 0;
    bot_rounds_ = 0;
    last_round_player_won_ = false;
    bot_shots_fired_ = 0;
    bot_shots_hit_ = 0;
    bot_headshots_ = 0;
    bot_target_id_ = 1;
    target_spawned_round_ = false;
    have_prev_tgt_ang_ = false;
    last_summary_ = {};
    last_worst_replay_ = {};

    aa_settings_snapshot_t snap = settings_snap;
    std::snprintf(snap.scenario_name, sizeof(snap.scenario_name), "1v1 Duel (%s)", duel_difficulty_name(cfg_.difficulty));
    std::snprintf(snap.difficulty_name, sizeof(snap.difficulty_name), "%s", duel_difficulty_name(cfg_.difficulty));
    snap.seed = cfg_.seed;

    aa_run_begin(&live_run_, AA_SKILL_DUEL, &snap, sim_time_sec, static_cast<float>(cfg_.first_to_rounds) * 18.0f);
    live_metrics_ = {};

    DuelStepEvents dummy_ev{};
    begin_round(sim_time_sec, dummy_ev);
    need_initial_respawn_ = true;
}

void DuelArena::stop_match() {
    phase_ = DuelPhase::Idle;
    live_run_.active = 0;
    need_initial_respawn_ = false;
    bot_has_los_ = false;
}

void DuelArena::dismiss() {
    if (phase_ == DuelPhase::MatchOver) {
        phase_ = DuelPhase::Idle;
    }
}

void DuelArena::begin_round(double sim_time_sec, DuelStepEvents& out_events) {
    round_number_++;
    player_hp_       = cfg_.player_max_hp;
    bot_hp_          = cfg_.bot_max_hp;
    round_dmg_dealt_ = 0.0f;
    round_dmg_taken_ = 0.0f;

    // Reset bot to South spawn facing North (+Y)
    bot_feet_ = layout_.bot_spawn;
    bot_feet_.z = 0.0f;
    qm_state_init(&bot_qm_, &bot_qm_params_);
    bot_qm_.pos[0] = bot_feet_.x;
    bot_qm_.pos[1] = bot_feet_.y;
    bot_qm_.pos[2] = bot_feet_.z;
    bot_on_ground_ = true;
    bot_slope_normal_ = {0.0f, 0.0f, 1.0f};
    bot_render_yaw_ = kPi; // local -Y rotated by pi faces +Y (North toward player)
    bot_crouch_ = 0.0f;
    bot_crouch_target_ = 0.0f;
    bot_reeled_sec_ = 0.0f;
    bot_life_ = next_target_life();

    // Reset bot tactical & aim state
    bot_tactic_ = BotTactic::StrafeEngage;
    tactic_timer_ = rng_.range(1.2f, 2.8f);
    strafe_dir_ = (rng_.uniform() < 0.5f) ? -1.0f : 1.0f;
    strafe_leg_timer_ = rng_.range(0.25f, 0.65f);
    jump_cooldown_ = rng_.range(0.6f, 1.8f);
    waypoint_ = kArenaWaypoints[rng_.range_int(0, 2)];
    last_seen_player_pos_ = layout_.player_spawn;
    have_last_seen_ = false;
    time_since_seen_ = 99.0f;

    bot_has_los_ = false;
    los_hold_time_ = 0.0f;
    cur_reaction_req_s_ = (cfg_.bot_params.reaction_ms * 0.001f) * rng_.range(0.88f, 1.15f);
    bot_aim_yaw_deg_ = 0.0f; // +Y North
    bot_aim_pitch_deg_ = 0.0f;
    bot_aim_vel_yaw_ = 0.0f;
    bot_aim_vel_pitch_ = 0.0f;
    have_perceived_pos_ = false;
    aim_noise_phase_ = rng_.range(0.0f, 100.0f);
    aim_bias_yaw_deg_ = gaussian_approx() * cfg_.bot_params.aim_error_deg * 0.5f;
    aim_bias_pitch_deg_ = gaussian_approx() * cfg_.bot_params.aim_error_deg * 0.35f;
    aim_bias_timer_ = rng_.range(0.22f, 0.45f);
    bot_fire_cooldown_ = 0.08f;
    bot_recoil_pitch_deg_ = 0.0f;
    bot_recoil_yaw_deg_ = 0.0f;
    bot_muzzle_flash_ = 0.0f;
    bot_hit_flash_ = 0.0f;
    bot_hit_kill_ = false;

    target_spawned_round_ = false;
    have_prev_tgt_ang_ = false;
    bot_target_id_ = round_number_;

    out_events.respawn_player  = true;
    out_events.respawn_pos     = layout_.player_spawn;
    out_events.respawn_yaw_rad = layout_.player_spawn_yaw;

    if (cfg_.round_countdown_s > 0.01f) {
        phase_ = DuelPhase::Countdown;
        phase_timer_ = cfg_.round_countdown_s;
    } else {
        phase_ = DuelPhase::Fighting;
        phase_timer_ = 0.0f;
        aa_on_duel_round_begin(&live_run_, sim_time_sec);
        out_events.round_started = true;
    }
}

void DuelArena::end_round(double sim_time_sec, bool player_won, DuelStepEvents& out_events) {
    if (phase_ != DuelPhase::Fighting) return;
    last_round_player_won_ = player_won;
    if (player_won) player_rounds_++;
    else            bot_rounds_++;

    if (target_spawned_round_) {
        aa_on_target_despawn(&live_run_, bot_target_id_, sim_time_sec, player_won ? 1 : 0);
        target_spawned_round_ = false;
    }
    aa_on_duel_round_end(&live_run_, sim_time_sec, player_won ? 1 : 0, round_dmg_dealt_, round_dmg_taken_);
    aa_run_live_metrics(&live_run_, &live_metrics_);

    out_events.round_ended = true;
    out_events.round_player_won = player_won;

    if (player_rounds_ >= cfg_.first_to_rounds || bot_rounds_ >= cfg_.first_to_rounds) {
        finish_match(sim_time_sec);
        out_events.match_finished = true;
    } else {
        phase_ = DuelPhase::RoundOver;
        phase_timer_ = cfg_.round_end_pause_s;
    }
}

void DuelArena::finish_match(double sim_time_sec) {
    phase_ = DuelPhase::MatchOver;
    aa_run_live_metrics(&live_run_, &live_metrics_);
    const float diff_sc = duel_difficulty_scalar(cfg_.difficulty);
    const float win_bonus = player_won_match() ? 500.0f : 0.0f;
    const float raw_score = win_bonus
                          + static_cast<float>(player_rounds_) * 220.0f
                          + live_metrics_.duel_damage_dealt * 0.8f
                          + live_metrics_.headshot_pct * 4.0f;
    const int score = static_cast<int>(std::lround(raw_score * (0.75f + 0.25f * diff_sc)));
    const std::string ts = current_iso_timestamp();
    aa_run_finish(&live_run_, sim_time_sec, score, diff_sc, ts.c_str(), &last_summary_);
    if (const aa_replay_t* rep = aa_run_worst_replay(&live_run_)) {
        last_worst_replay_ = *rep;
    } else {
        last_worst_replay_ = {};
    }
}

bool DuelArena::check_los(const PhysicsWorld* physics, Vec3 from, Vec3 to) const {
    if (!physics && smoke.empty()) return true;
    const Vec3 delta = to - from;
    const float dist = length(delta);
    if (dist < 0.08f) return true;
    const Vec3 dir = delta / dist;
    for (const Smoke& s : smoke) {
        const float along = std::clamp(dot(s.center - from, dir), 0.0f, dist);
        if (length(from + dir * along - s.center) < s.radius) return false;
    }
    return !physics || !physics->raycast_world(from, dir, dist - 0.08f).hit;
}

bool DuelArena::check_bot_sees_player(const PhysicsWorld* physics, Vec3 bot_eye,
                                      Vec3 player_feet, Vec3 player_eye, bool player_crouching) const {
    if (check_los(physics, bot_eye, player_eye)) return true;
    const float chest_h = (player_crouching ? 0.72f : 1.24f) * player_scale;
    const Vec3 player_chest{player_feet.x, player_feet.y, player_feet.z + chest_h};
    return check_los(physics, bot_eye, player_chest);
}

bool DuelArena::check_player_sees_bot(const PhysicsWorld* physics, Vec3 player_eye) const {
    if (check_los(physics, player_eye, bot_zone_aim_point(DummyZone::Head))) return true;
    return check_los(physics, player_eye, bot_zone_aim_point(DummyZone::UpperBody));
}

void DuelArena::pick_reposition_waypoint(Vec3 player_feet) {
    // Choose a tactical arena peek/flank point without teleporting or wallhacking:
    // bias toward points near last_seen_player_pos_ (when known) or symmetric mid-arena lanes.
    const Vec3 ref = have_last_seen_ ? last_seen_player_pos_ : layout_.center;
    (void)player_feet;
    int best_idx = rng_.range_int(0, kArenaWaypointCount - 1);
    float best_score = -1e9f;
    for (int tries = 0; tries < 4; ++tries) {
        const int idx = rng_.range_int(0, kArenaWaypointCount - 1);
        const Vec3 wp = kArenaWaypoints[idx];
        const float dist_self = length(wp - bot_feet_);
        if (dist_self < 2.2f) continue;
        const float dist_ref = length(wp - ref);
        const float score = -std::fabs(dist_ref - 14.0f) + rng_.range(-4.0f, 4.0f);
        if (score > best_score) {
            best_score = score;
            best_idx = idx;
        }
    }
    waypoint_ = kArenaWaypoints[best_idx];
}

void DuelArena::step_bot_movement(float dt, const PhysicsWorld* physics, Vec3 player_feet, bool has_los) {
    const float aggr = cfg_.bot_params.strafe_aggressiveness;
    const WeaponStats bw = weapon_defaults(cfg_.bot_weapon);

    // Preferred engagement range by weapon
    float pref_dist = 15.0f;
    if (cfg_.bot_weapon == WeaponId::Shotgun)      pref_dist = 8.0f;
    else if (cfg_.bot_weapon == WeaponId::Sniper)  pref_dist = 24.0f;
    else if (cfg_.bot_weapon == WeaponId::BattleRifle) pref_dist = 19.0f;
    (void)bw;

    bot_qm_params_.max_speed = (4.6f + 2.2f * aggr) * (1.0f - bot_slow); // Easy ~5.1 m/s -> Pro ~6.6 m/s

    tactic_timer_     -= dt;
    strafe_leg_timer_ -= dt;
    jump_cooldown_     = std::max(0.0f, jump_cooldown_ - dt);

    if (!has_los) {
        if (bot_tactic_ != BotTactic::Reposition) {
            bot_tactic_ = BotTactic::Reposition;
            pick_reposition_waypoint(player_feet);
            tactic_timer_ = rng_.range(2.2f, 4.0f);
        } else if (length(Vec3{waypoint_.x - bot_feet_.x, waypoint_.y - bot_feet_.y, 0.0f}) < 1.3f || tactic_timer_ <= 0.0f) {
            pick_reposition_waypoint(player_feet);
            tactic_timer_ = rng_.range(2.2f, 4.0f);
        }
    } else {
        if (bot_tactic_ == BotTactic::Reposition || tactic_timer_ <= 0.0f) {
            // Alternate between active ADAD strafing and brief cover peek/jiggle
            if (bot_tactic_ == BotTactic::StrafeEngage && rng_.uniform() < 0.25f + 0.30f * aggr) {
                bot_tactic_ = BotTactic::PeekCover;
                tactic_timer_ = rng_.range(0.65f, 1.25f);
                // Pick nearest cover pillar X to jiggle toward
                const float target_x = (bot_feet_.x < 0.0f) ? -3.8f : 3.8f;
                const float target_y = (bot_feet_.y < layout_.center.y) ? -91.0f : -73.0f;
                waypoint_ = {target_x, target_y, 0.0f};
            } else {
                bot_tactic_ = BotTactic::StrafeEngage;
                tactic_timer_ = rng_.range(1.6f, 3.2f);
            }
        }
    }

    if (strafe_leg_timer_ <= 0.0f) {
        strafe_dir_ = -strafe_dir_;
        const float lo = 0.24f + (1.0f - aggr) * 0.28f;
        const float hi = 0.58f + (1.0f - aggr) * 0.52f;
        strafe_leg_timer_ = rng_.range(lo, hi);

        // Occasional crouch tap / dip during active gunfights
        if (has_los && aggr > 0.25f && rng_.uniform() < 0.20f * aggr) {
            bot_crouch_target_ = (bot_crouch_target_ > 0.5f) ? 0.0f : 1.0f;
        } else {
            bot_crouch_target_ = 0.0f;
        }
    }
    if (!has_los) bot_crouch_target_ = 0.0f;

    // Build wish direction in bot_qm yaw frame
    Vec3 wish_world{};
    bool want_jump = false;
    if (bot_tactic_ == BotTactic::StrafeEngage && has_los) {
        Vec3 to_p = player_feet - bot_feet_;
        to_p.z = 0.0f;
        const float d = length(to_p);
        const Vec3 fwd = (d > 1e-3f) ? (to_p / d) : Vec3{0.0f, 1.0f, 0.0f};
        const Vec3 right{fwd.y, -fwd.x, 0.0f};

        float fwd_push = 0.0f;
        if (d > pref_dist + 2.5f)      fwd_push =  0.55f;
        else if (d < pref_dist - 2.5f) fwd_push = -0.55f;

        // Gently keep away from arena perimeter walls while strafing
        if (bot_feet_.x < layout_.min_x + 2.5f && right.x * strafe_dir_ < 0.0f) strafe_dir_ = -strafe_dir_;
        if (bot_feet_.x > layout_.max_x - 2.5f && right.x * strafe_dir_ > 0.0f) strafe_dir_ = -strafe_dir_;

        wish_world = right * strafe_dir_ + fwd * fwd_push;
        if (bot_on_ground_ && jump_cooldown_ <= 0.0f && aggr > 0.45f && rng_.uniform() < 0.012f * aggr) {
            want_jump = true;
            jump_cooldown_ = rng_.range(1.6f, 3.4f);
        }
    } else {
        Vec3 to_wp = waypoint_ - bot_feet_;
        to_wp.z = 0.0f;
        if (length_sq(to_wp) > 0.09f) {
            wish_world = normalize(to_wp);
        }
    }

    // Convert world wish vector to qm_input in world frame (cam_yaw_rad = 0 -> fwd=+Y, right=+X)
    qm_input_t qin{};
    qin.dt_sec          = dt;
    qin.cam_yaw_rad     = 0.0f;
    qin.wish_right      = std::clamp(wish_world.x, -1.0f, 1.0f);
    qin.wish_forward    = std::clamp(wish_world.y, -1.0f, 1.0f);
    qin.jump_held       = want_jump ? 1 : 0;
    qin.jump_pressed    = want_jump ? 1 : 0;
    qin.crouch_held     = (bot_crouch_target_ > 0.5f) ? 1 : 0;
    qin.on_ground       = bot_on_ground_ ? 1 : 0;
    qin.slope_normal[0] = bot_slope_normal_.x;
    qin.slope_normal[1] = bot_slope_normal_.y;
    qin.slope_normal[2] = bot_slope_normal_.z;

    bot_qm_.pos[0] = bot_feet_.x;
    bot_qm_.pos[1] = bot_feet_.y;
    bot_qm_.pos[2] = bot_feet_.z;
    const bool reeled = bot_reeled_sec_ > 0.0f;
    bot_reeled_sec_ = std::max(0.0f, bot_reeled_sec_ - dt);
    if (reeled) { // on the rope only that moves it
        qin.wish_right = qin.wish_forward = 0.0f;
        qin.jump_held = qin.jump_pressed = 0;
        const float drop[3] = {bot_qm_.vel[0], bot_qm_.vel[1], bot_qm_.vel[2]};
        qm_step(&bot_qm_params_, &qin, &bot_qm_, &bot_qm_);
        std::copy_n(drop, 3, bot_qm_.vel);
    } else {
        qm_step(&bot_qm_params_, &qin, &bot_qm_, &bot_qm_);
    }

    // Crouch speed dampening & visual crouch blend
    const float crouch_speed_mult = reeled ? 1.0f : 1.0f - 0.35f * bot_crouch_;
    Vec3 vel{bot_qm_.vel[0] * crouch_speed_mult, bot_qm_.vel[1] * crouch_speed_mult, bot_qm_.vel[2]};
    bot_crouch_ += std::clamp(bot_crouch_target_ - bot_crouch_, -7.5f * dt, 7.5f * dt);

    // Horizontal collision against Jolt static arena cover/walls (slide cleanly, never clip through cover)
    Vec3 hvel{vel.x, vel.y, 0.0f};
    const float hspd = length(hvel);
    if (physics && hspd > 1e-4f) {
        const float move_dist = hspd * dt;
        const float probe_len = kBotRadius + move_dist + 0.08f;
        const Vec3 hdir = hvel / hspd;
        static const float kFanAngles[3] = {0.0f, 0.55f, -0.55f};
        static const float kProbeHeights[2] = {0.55f, 1.25f}; // Above 0.38m step height so ramps are walked smoothly

        bool blocked_wall = false;
        for (int pass = 0; pass < 2; ++pass) {
            const float cur_spd = length(hvel);
            if (cur_spd < 1e-4f) break;
            const Vec3 cur_dir = hvel / cur_spd;
            for (float ph : kProbeHeights) {
                for (float ang : kFanAngles) {
                    const float cs = std::cos(ang), sn = std::sin(ang);
                    const Vec3 pdir{cur_dir.x * cs - cur_dir.y * sn, cur_dir.x * sn + cur_dir.y * cs, 0.0f};
                    const Vec3 orig{bot_feet_.x, bot_feet_.y, bot_feet_.z + ph};
                    const RaycastHit rh = physics->raycast_world(orig, pdir, probe_len);
                    if (rh.hit && std::fabs(rh.normal.z) < 0.62f) {
                        Vec3 wn{rh.normal.x, rh.normal.y, 0.0f};
                        const float wlen = length(wn);
                        if (wlen > 1e-4f) {
                            wn = wn / wlen;
                            const float vn = dot(hvel, wn);
                            if (vn < 0.0f) {
                                hvel = hvel - wn * vn;
                                blocked_wall = true;
                            }
                            if (rh.distance < kBotRadius) {
                                bot_feet_.x += wn.x * (kBotRadius - rh.distance);
                                bot_feet_.y += wn.y * (kBotRadius - rh.distance);
                            }
                        }
                    }
                }
            }
        }
        // If we bumped into cover during strafing, flip strafe direction so we don't rub endlessly against a pillar
        if (blocked_wall && bot_tactic_ == BotTactic::StrafeEngage && strafe_leg_timer_ > 0.12f) {
            strafe_dir_ = -strafe_dir_;
            strafe_leg_timer_ = std::min(strafe_leg_timer_, 0.25f);
        }
        (void)hdir;
    }

    bot_feet_.x += hvel.x * dt;
    bot_feet_.y += hvel.y * dt;
    bot_feet_.x = std::clamp(bot_feet_.x, layout_.min_x + kBotRadius, layout_.max_x - kBotRadius);
    bot_feet_.y = std::clamp(bot_feet_.y, layout_.min_y + kBotRadius, layout_.max_y - kBotRadius);

    // Vertical integration & ground/ramp elevation raycast
    float ground_z = 0.0f;
    Vec3 ground_n{0.0f, 0.0f, 1.0f};
    if (physics) {
        const Vec3 probe_orig{bot_feet_.x, bot_feet_.y, bot_feet_.z + 0.65f};
        const float down_len = bot_on_ground_ ? 1.45f : std::max(1.45f, std::fabs(vel.z) * dt + 1.2f);
        const RaycastHit gh = physics->raycast_world(probe_orig, {0.0f, 0.0f, -1.0f}, down_len);
        if (gh.hit && gh.normal.z >= 0.65f) {
            ground_z = gh.point.z;
            ground_n = gh.normal;
        }
    }

    bot_feet_.z += vel.z * dt;
    if (bot_feet_.z <= ground_z + 0.06f && vel.z <= 0.25f) {
        bot_feet_.z = ground_z;
        vel.z = 0.0f;
        bot_on_ground_ = true;
        bot_slope_normal_ = ground_n;
    } else {
        bot_on_ground_ = false;
        bot_slope_normal_ = {0.0f, 0.0f, 1.0f};
    }
    if (bot_feet_.z < 0.0f) {
        bot_feet_.z = 0.0f;
        vel.z = 0.0f;
        bot_on_ground_ = true;
    }

    bot_qm_.pos[0] = bot_feet_.x;
    bot_qm_.pos[1] = bot_feet_.y;
    bot_qm_.pos[2] = bot_feet_.z;
    bot_qm_.vel[0] = hvel.x / std::max(0.2f, crouch_speed_mult);
    bot_qm_.vel[1] = hvel.y / std::max(0.2f, crouch_speed_mult);
    bot_qm_.vel[2] = vel.z;
    bot_qm_.horiz_speed = qm_horiz_speed(bot_qm_.vel);
}

DummyHit DuelArena::raycast_player_hitbox(Vec3 origin, Vec3 dir_unit, float max_dist,
                                          Vec3 player_feet, float player_yaw_rad, bool player_crouching) const {
    DummyHit best{};
    float best_t = max_dist;
    const auto& parts = dummy_parts();
    const float crouch = player_crouching ? 1.0f : 0.0f;
    const float zs = 1.0f - 0.32f * crouch;
    const float render_yaw = player_yaw_rad + kPi; // Align dummy local -Y with player forward
    const float c = std::cos(render_yaw);
    const float s = std::sin(render_yaw);
    for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
        const DummyPart& p = parts[static_cast<size_t>(i)];
        const Vec3 local{p.center.x * player_width, p.center.y * player_width, p.center.z * zs};
        const Vec3 center{
            player_feet.x + local.x * c - local.y * s,
            player_feet.y + local.x * s + local.y * c,
            player_feet.z + local.z * player_scale,
        };
        const Vec3 half{p.half.x * player_width, p.half.y * player_width, ((p.zone == DummyZone::Head) ? p.half.z : p.half.z * zs) * player_scale};
        float t = 0.0f;
        if (ray_yaw_box_intersect(origin, dir_unit, best_t, center, half, render_yaw, t)) {
            best_t = t;
            best.hit = true;
            best.distance = t;
            best.point = origin + dir_unit * t;
            best.zone = p.zone;
            best.part = i;
        }
    }
    return best;
}

void DuelArena::step_bot_aim_and_fire(float dt,
                                      double sim_time_sec,
                                      const PhysicsWorld* physics,
                                      Vec3 player_feet,
                                      Vec3 player_eye,
                                      float player_yaw_rad,
                                      bool player_crouching,
                                      bool player_in_arena,
                                      DuelStepEvents& out_events) {
    const Vec3 bot_eye = bot_eye_pos();
    const WeaponStats bw = weapon_defaults(cfg_.bot_weapon);

    // Recover bot weapon recoil exponentially
    const float rec_decay = std::exp(-std::max(1.0f, bw.recoil_recover_hz) * dt);
    bot_recoil_pitch_deg_ *= rec_decay;
    bot_recoil_yaw_deg_   *= rec_decay;
    bot_fire_cooldown_     = std::max(0.0f, bot_fire_cooldown_ - dt);
    aim_noise_phase_      += dt;

    // Refresh slowly-drifting human aim bias
    aim_bias_timer_ -= dt;
    if (aim_bias_timer_ <= 0.0f) {
        aim_bias_timer_ = rng_.range(0.22f, 0.48f);
        aim_bias_yaw_deg_   = gaussian_approx() * cfg_.bot_params.aim_error_deg * 0.48f;
        aim_bias_pitch_deg_ = gaussian_approx() * cfg_.bot_params.aim_error_deg * 0.34f;
    }

    const bool prev_los = bot_has_los_;
    bot_has_los_ = check_bot_sees_player(physics, bot_eye, player_feet, player_eye, player_crouching);

    if (bot_has_los_) {
        last_seen_player_pos_ = player_feet;
        have_last_seen_ = true;
        time_since_seen_ = 0.0f;

        if (!prev_los) {
            // Fresh sighting: sample human reaction delay and seed initial perceived point slightly off
            los_hold_time_ = 0.0f;
            cur_reaction_req_s_ = (cfg_.bot_params.reaction_ms * 0.001f) * rng_.range(0.85f, 1.18f);
            if (!have_perceived_pos_) {
                perceived_target_pos_ = player_eye + Vec3{gaussian_approx() * 0.6f, gaussian_approx() * 0.6f, gaussian_approx() * 0.25f};
                have_perceived_pos_ = true;
            }
        } else {
            los_hold_time_ += dt;
        }
    } else {
        time_since_seen_ += dt;
        // Brief occlusion grace (0.18s) before fully resetting reaction timer on re-peek
        if (time_since_seen_ > 0.18f) {
            los_hold_time_ = 0.0f;
        }
    }

    // Determine desired aim angles (strictly NO wallhacks: without LOS, look toward last seen / waypoint)
    float des_yaw_deg   = bot_aim_yaw_deg_;
    float des_pitch_deg = 0.0f;
    const bool reacted  = bot_has_los_ && (los_hold_time_ >= cur_reaction_req_s_);

    if (reacted) {
        // Blend between upper chest and head using headshot_bias
        const float chest_z = player_feet.z + (player_crouching ? 0.74f : 1.28f) * player_scale;
        const Vec3 chest_pt{player_feet.x, player_feet.y, chest_z};
        const float hb = std::clamp(cfg_.bot_params.headshot_bias, 0.0f, 0.95f);
        const Vec3 true_aim = chest_pt * (1.0f - hb) + player_eye * hb;

        // First-order tracking lag (higher tracking_skill = shorter lag tau)
        const float ts  = std::clamp(cfg_.bot_params.tracking_skill, 0.05f, 0.98f);
        const float tau = 0.028f + (1.0f - ts) * 0.24f;
        const float alpha = 1.0f - std::exp(-dt / std::max(0.01f, tau));
        if (!have_perceived_pos_) {
            perceived_target_pos_ = true_aim;
            have_perceived_pos_ = true;
        } else {
            perceived_target_pos_ = perceived_target_pos_ + (true_aim - perceived_target_pos_) * alpha;
        }
        vec_to_aa_angles(perceived_target_pos_ - bot_eye, des_yaw_deg, des_pitch_deg);

        // Add low-frequency smooth human hand sway + drifting bias
        const float err_s = cfg_.bot_params.aim_error_deg;
        const float sway_y = (0.28f * std::sin(aim_noise_phase_ * 4.3f) + 0.14f * std::cos(aim_noise_phase_ * 9.1f)) * err_s;
        const float sway_p = (0.20f * std::cos(aim_noise_phase_ * 3.7f) + 0.10f * std::sin(aim_noise_phase_ * 7.8f)) * err_s;
        des_yaw_deg   = wrap_deg(des_yaw_deg + aim_bias_yaw_deg_ + sway_y);
        des_pitch_deg = std::clamp(des_pitch_deg + aim_bias_pitch_deg_ + sway_p, -60.0f, 60.0f);
    } else if (have_last_seen_ && time_since_seen_ < 3.5f) {
        const Vec3 look_pt{last_seen_player_pos_.x, last_seen_player_pos_.y, last_seen_player_pos_.z + 1.45f};
        vec_to_aa_angles(look_pt - bot_eye, des_yaw_deg, des_pitch_deg);
    } else {
        Vec3 look_dir = waypoint_ - bot_feet_;
        look_dir.z = 0.0f;
        if (length_sq(look_dir) > 0.1f) {
            vec_to_aa_angles(look_dir, des_yaw_deg, des_pitch_deg);
            des_pitch_deg = 0.0f;
        }
    }

    // Ballistic flick + micro-correction spring-damper angular solver
    const float ts = std::clamp(cfg_.bot_params.tracking_skill, 0.05f, 0.98f);
    const float err_y = wrap_deg(des_yaw_deg - bot_aim_yaw_deg_);
    const float err_p = des_pitch_deg - bot_aim_pitch_deg_;
    const float err_mag = std::hypot(err_y, err_p);

    // Larger error (>5 deg) uses a slightly under-damped ballistic flick; small error micro-corrects
    const float omega = 9.0f + 15.0f * ts; // natural freq rad/s
    const float zeta  = (err_mag > 5.0f) ? (0.68f + 0.18f * ts) : (0.86f + 0.12f * ts);
    const float max_slew = (150.0f + 380.0f * ts) * (1.0f - bot_slow); // deg/s cap

    const float acc_y = omega * omega * err_y - 2.0f * zeta * omega * bot_aim_vel_yaw_;
    const float acc_p = omega * omega * err_p - 2.0f * zeta * omega * bot_aim_vel_pitch_;
    bot_aim_vel_yaw_   = std::clamp(bot_aim_vel_yaw_   + acc_y * dt, -max_slew, max_slew);
    bot_aim_vel_pitch_ = std::clamp(bot_aim_vel_pitch_ + acc_p * dt, -max_slew, max_slew);

    bot_aim_yaw_deg_   = wrap_deg(bot_aim_yaw_deg_ + bot_aim_vel_yaw_ * dt);
    bot_aim_pitch_deg_ = std::clamp(bot_aim_pitch_deg_ + bot_aim_vel_pitch_ * dt, -75.0f, 75.0f);

    // Sync mannequin body yaw to bot aim yaw (local -Y = forward)
    const Vec3 aim_flat = aa_angles_to_dir(bot_aim_yaw_deg_, 0.0f);
    bot_render_yaw_ = std::atan2(aim_flat.x, -aim_flat.y);

    // Firing gate: ONLY when LOS is active, reaction delay has elapsed, and crosshair is near target
    if (!reacted || bot_fire_cooldown_ > 0.0f) return;

    const float align_tol = (cfg_.bot_weapon == WeaponId::Sniper) ? (2.2f + cfg_.bot_params.aim_error_deg * 0.45f)
                          : (cfg_.bot_weapon == WeaponId::Shotgun) ? (6.5f + cfg_.bot_params.aim_error_deg * 0.6f)
                          : (3.8f + cfg_.bot_params.aim_error_deg * 0.65f);
    if (err_mag > align_tol) return;

    // Effective bot fire cadence (respects weapon RPM + human semi-auto trigger rate)
    float eff_rpm = bw.rpm;
    if (!bw.auto_fire && cfg_.bot_weapon == WeaponId::BattleRifle) {
        eff_rpm = std::min(bw.rpm, 190.0f + 160.0f * ts);
    } else if (bw.auto_fire && ts < 0.45f) {
        // Easy bots tap/burst slightly slower than holding max 600 RPM
        eff_rpm = bw.rpm * (0.62f + 0.60f * ts);
    }
    bot_fire_cooldown_ = (60.0f / std::max(30.0f, eff_rpm)) * rng_.range(0.92f, 1.12f);

    // Build shot direction with human per-shot angular noise + weapon recoil + weapon spread
    const float shot_jit = cfg_.bot_params.aim_error_deg * 0.40f;
    const float shot_yaw = wrap_deg(bot_aim_yaw_deg_ + bot_recoil_yaw_deg_ + gaussian_approx() * shot_jit);
    const float shot_pit = std::clamp(bot_aim_pitch_deg_ + bot_recoil_pitch_deg_ + gaussian_approx() * shot_jit * 0.78f, -80.0f, 80.0f);
    const Vec3 base_shot_dir = aa_angles_to_dir(shot_yaw, shot_pit);

    // ADS spread blend (bot aims more steadily with Sniper/BattleRifle)
    const float bot_ads = (cfg_.bot_weapon == WeaponId::Sniper || cfg_.bot_weapon == WeaponId::BattleRifle) ? 0.85f : 0.45f;
    const float spread_deg = bw.hip_spread_deg + (bw.ads_spread_deg - bw.hip_spread_deg) * bot_ads;
    const Vec3 muzzle = bot_muzzle_pos();
    const int pellets = std::max(1, bw.pellet_count);
    const float max_range = 140.0f;

    bot_shots_fired_++;
    bot_muzzle_flash_ = 0.06f;

    float total_player_dmg = 0.0f;
    DummyZone best_zone = DummyZone::LowerLimbs;
    bool any_hit_player = false;

    for (int p = 0; p < pellets; ++p) {
        const Vec3 pdir = apply_spread(base_shot_dir, spread_deg, rng_);
        // Static world raycast FIRST (strictly prevents shooting through cover!)
        float world_dist = max_range;
        if (physics) {
            const RaycastHit wh = physics->raycast_world(muzzle, pdir, max_range);
            if (wh.hit) world_dist = wh.distance;
        }

        DummyHit phit{};
        if (player_in_arena && phase_ == DuelPhase::Fighting) {
            phit = raycast_player_hitbox(muzzle, pdir, world_dist, player_feet, player_yaw_rad, player_crouching);
        }

        DuelBotShotEvent sev{};
        sev.muzzle_pos = muzzle;
        sev.weapon = cfg_.bot_weapon;
        sev.is_first_pellet = (p == 0);
        if (phit.hit && phit.distance < world_dist) {
            sev.hit_player = true;
            sev.hit_point = phit.point;
            sev.zone = phit.zone;
            const float dmg = weapon_damage_at_distance(bw, phit.distance) * zone_mult(phit.zone);
            sev.damage = dmg;
            total_player_dmg += dmg;
            any_hit_player = true;
            if (static_cast<int>(phit.zone) < static_cast<int>(best_zone)) best_zone = phit.zone;
        } else {
            sev.hit_player = false;
            sev.hit_point = muzzle + pdir * world_dist;
        }
        out_events.bot_shots.push_back(sev);
    }

    // Apply bot weapon recoil kick
    bot_recoil_pitch_deg_ = std::min(8.5f, bot_recoil_pitch_deg_ + bw.recoil_pitch_deg * 0.72f);
    bot_recoil_yaw_deg_   = std::clamp(bot_recoil_yaw_deg_ + rng_.range(-bw.recoil_yaw_deg, bw.recoil_yaw_deg), -3.5f, 3.5f);

    if (any_hit_player && total_player_dmg > 0.0f && player_in_arena && phase_ == DuelPhase::Fighting) {
        bot_shots_hit_++;
        if (best_zone == DummyZone::Head) bot_headshots_++;

        player_hp_ = std::max(0.0f, player_hp_ - total_player_dmg);
        round_dmg_taken_ += total_player_dmg;
        aa_on_player_damaged(&live_run_, sim_time_sec, total_player_dmg, to_aa_zone(best_zone));

        DuelPlayerDamageEvent dev{};
        dev.damage     = total_player_dmg;
        dev.zone       = best_zone;
        dev.source_pos = bot_eye;
        dev.killed     = (player_hp_ <= 0.0f);
        out_events.player_damage.push_back(dev);

        if (player_hp_ <= 0.0f) {
            end_round(sim_time_sec, false, out_events);
        }
    }
}

void DuelArena::update_analytics_target(double sim_time_sec, Vec3 player_eye, bool player_sees_bot, bool spawn_new) {
    const Vec3 chest = bot_zone_aim_point(DummyZone::UpperBody);
    const Vec3 head  = bot_zone_aim_point(DummyZone::Head);
    const float dist = std::max(0.5f, length(chest - player_eye));

    float yaw_deg = 0.0f, pitch_deg = 0.0f;
    float hyaw_deg = 0.0f, hpitch_deg = 0.0f;
    vec_to_aa_angles(chest - player_eye, yaw_deg, pitch_deg);
    vec_to_aa_angles(head - player_eye, hyaw_deg, hpitch_deg);

    float vy = 0.0f, vp = 0.0f;
    if (have_prev_tgt_ang_ && !spawn_new) {
        const double dt_s = std::max(1e-3, sim_time_sec - live_run_.last_time);
        vy = wrap_deg(yaw_deg - prev_bot_tgt_yaw_) / static_cast<float>(dt_s);
        vp = (pitch_deg - prev_bot_tgt_pitch_) / static_cast<float>(dt_s);
    }
    prev_bot_tgt_yaw_   = yaw_deg;
    prev_bot_tgt_pitch_ = pitch_deg;
    have_prev_tgt_ang_  = true;

    aa_target_event_t ev{};
    ev.target_id      = bot_target_id_;
    ev.time_sec       = sim_time_sec;
    ev.yaw_deg        = yaw_deg;
    ev.pitch_deg      = pitch_deg;
    ev.vel_yaw_deg_s  = vy;
    ev.vel_pitch_deg_s = vp;
    ev.width_deg      = 2.0f * std::atan(0.32f / dist) * kRadToDeg;
    ev.height_deg     = 2.0f * std::atan(0.85f / dist) * kRadToDeg;
    ev.head_yaw_deg   = hyaw_deg;
    ev.head_pitch_deg = hpitch_deg;
    ev.has_head       = 1;
    ev.visible        = player_sees_bot ? 1 : 0;
    ev.primary        = 1;

    if (spawn_new) {
        aa_on_target_spawn(&live_run_, &ev);
        target_spawned_round_ = true;
    } else {
        aa_on_target_update(&live_run_, &ev);
    }
}

void DuelArena::step(float dt,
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
                     DuelStepEvents& out_events) {
    out_events = {};
    if (dt <= 0.0f) return;
    sim_time_ = sim_time_sec;
    bot_muzzle_flash_ = std::max(0.0f, bot_muzzle_flash_ - dt);
    bot_hit_flash_    = std::max(0.0f, bot_hit_flash_ - dt);

    if (need_initial_respawn_) {
        need_initial_respawn_ = false;
        out_events.respawn_player  = true;
        out_events.respawn_pos     = layout_.player_spawn;
        out_events.respawn_yaw_rad = layout_.player_spawn_yaw;
    }

    if (phase_ == DuelPhase::Idle || phase_ == DuelPhase::MatchOver) return;

    if (phase_ == DuelPhase::Countdown) {
        phase_timer_ -= dt;
        // Face player while counting down
        const Vec3 to_p = player_feet - bot_feet_;
        if (to_p.x * to_p.x + to_p.y * to_p.y > 1e-4f) {
            bot_render_yaw_ = std::atan2(to_p.x, -to_p.y);
            vec_to_aa_angles(player_eye - bot_eye_pos(), bot_aim_yaw_deg_, bot_aim_pitch_deg_);
        }
        if (phase_timer_ <= 0.0f) {
            phase_ = DuelPhase::Fighting;
            phase_timer_ = 0.0f;
            aa_on_duel_round_begin(&live_run_, sim_time_sec);
            out_events.round_started = true;
        }
        return;
    }

    if (phase_ == DuelPhase::RoundOver) {
        phase_timer_ -= dt;
        if (phase_timer_ <= 0.0f) {
            begin_round(sim_time_sec, out_events);
        }
        return;
    }

    // phase_ == DuelPhase::Fighting
    // 1. Feed player frame sample FIRST so have_prev_frame is true before first-sight crosshair placement check
    float p_aim_yaw = 0.0f, p_aim_pit = 0.0f;
    vec_to_aa_angles(player_aim_dir, p_aim_yaw, p_aim_pit);
    aa_frame_sample_t fs{};
    fs.time_sec          = sim_time_sec;
    fs.aim_yaw_deg       = p_aim_yaw;
    fs.aim_pitch_deg     = p_aim_pit;
    fs.reticle_yaw_deg   = reticle_deg ? reticle_deg[0] : 0.0f;
    fs.reticle_pitch_deg = reticle_deg ? reticle_deg[1] : 0.0f;
    fs.fov_deg           = fov_deg;
    fs.device            = device;
    fs.raw_input_x       = raw_in_x;
    fs.raw_input_y       = raw_in_y;
    fs.player_speed_mps  = player_speed_mps;
    fs.on_ground         = player_on_ground ? 1 : 0;
    aa_on_frame(&live_run_, &fs);

    // 2. Step bot movement & humanlike aim/fire
    const bool player_in_arena = layout_.contains(player_feet);
    const bool prev_los = bot_has_los_;
    step_bot_movement(dt, physics, player_feet, prev_los);
    step_bot_aim_and_fire(dt, sim_time_sec, physics, player_feet, player_eye,
                          player_yaw_rad, player_crouching, player_in_arena, out_events);

    // 3. Update analytics target (visible flag driven by exact Jolt LOS)
    if (phase_ == DuelPhase::Fighting) {
        const bool p_sees_bot = check_player_sees_bot(physics, player_eye);
        update_analytics_target(sim_time_sec, player_eye, p_sees_bot, !target_spawned_round_);
        aa_run_live_metrics(&live_run_, &live_metrics_);
    }
}

DummyHit DuelArena::raycast_bot(Vec3 origin, Vec3 dir_unit, float max_dist, float grow) const {
    DummyHit best{};
    if (!bot_alive()) return best;
    float best_t = max_dist;
    const int n = static_cast<int>(dummy_parts().size());
    for (int i = 0; i < n; ++i) {
        Vec3 c{}, h{};
        bot_part_world_box(i, c, h);
        h = h + Vec3{grow, grow, grow};
        float t = 0.0f;
        if (ray_yaw_box_intersect(origin, dir_unit, best_t, c, h, bot_render_yaw_, t)) {
            best_t = t;
            best.hit = true;
            best.distance = t;
            best.point = origin + dir_unit * t;
            best.zone = dummy_parts()[static_cast<size_t>(i)].zone;
            best.part = i;
        }
    }
    return best;
}

DuelPlayerShotFeedback DuelArena::on_player_shot_pellets(double sim_time_sec,
                                                         Vec3 eye,
                                                         const std::vector<Vec3>& dirs,
                                                         const std::vector<float>& world_max_dists,
                                                         int weapon_id,
                                                         const WeaponStats& weapon_stats,
                                                         float player_speed_mps,
                                                         std::vector<float>* out_hit_dists,
                                                         std::vector<bool>* out_hit_flags) {
    DuelPlayerShotFeedback fb{};
    if (out_hit_dists) out_hit_dists->assign(dirs.size(), -1.0f);
    if (out_hit_flags) out_hit_flags->assign(dirs.size(), false);
    if (phase_ != DuelPhase::Fighting || !bot_alive() || dirs.empty()) return fb;

    const int pellets = static_cast<int>(dirs.size());
    for (size_t i = 0; i < dirs.size(); ++i) {
        const float max_d = (i < world_max_dists.size()) ? world_max_dists[i] : 180.0f;
        const DummyHit h = raycast_bot(eye, dirs[i], max_d);
        if (h.hit) {
            fb.hit = true;
            fb.pellets_hit++;
            if (out_hit_dists) (*out_hit_dists)[i] = h.distance;
            if (out_hit_flags) (*out_hit_flags)[i] = true;
            if (fb.pellets_hit == 1) fb.first_dist = h.distance;
            if (h.zone == DummyZone::Head) fb.head_pellets++;
            if (static_cast<int>(h.zone) < static_cast<int>(fb.best_zone)) fb.best_zone = h.zone;
            const float dmg = weapon_damage_at_distance(weapon_stats, h.distance) *
                              weapon_zone_mult(weapon_stats, h.zone == DummyZone::Head, h.distance, zone_mult(h.zone));
            fb.damage += dmg;
        }
    }

    hurt_bot(fb);
    record_player_shot(sim_time_sec, dirs[0], weapon_id, pellets, player_speed_mps, fb);
    return fb;
}

DuelPlayerShotFeedback DuelArena::on_bolt_hit(const DummyHit& hit, float dist_m, const WeaponStats& weapon_stats) {
    DuelPlayerShotFeedback fb{};
    if (phase_ != DuelPhase::Fighting || !bot_alive() || !hit.hit) return fb;
    fb.hit = true;
    fb.pellets_hit = 1;
    fb.head_pellets = hit.zone == DummyZone::Head ? 1 : 0;
    fb.first_dist = dist_m;
    fb.best_zone = hit.zone;
    fb.damage = weapon_damage_at_distance(weapon_stats, dist_m) *
                weapon_zone_mult(weapon_stats, hit.zone == DummyZone::Head, dist_m, zone_mult(hit.zone));
    hurt_bot(fb);
    return fb;
}

DuelPlayerShotFeedback DuelArena::on_blast(double sim_time_sec, float damage, bool from_grenade) {
    DuelPlayerShotFeedback fb{};
    if (phase_ != DuelPhase::Fighting || !bot_alive() || damage <= 0.0f) return fb;
    fb.hit = true;
    fb.pellets_hit = 1;
    fb.best_zone = DummyZone::UpperBody;
    fb.damage = damage;
    hurt_bot(fb);
    if (fb.killed && from_grenade) {
        DuelStepEvents ev{};
        end_round(sim_time_sec, true, ev);
    }
    return fb;
}

bool DuelArena::hurt_player(double sim_time_sec, float damage, DuelPlayerDamageEvent& e) {
    if (phase_ != DuelPhase::Fighting || damage <= 0.0f || player_hp_ <= 0.0f) return false;
    player_hp_ = std::max(0.0f, player_hp_ - damage);
    round_dmg_taken_ += damage;
    aa_on_player_damaged(&live_run_, sim_time_sec, damage, to_aa_zone(DummyZone::UpperBody));
    e.damage = damage;
    e.killed = player_hp_ <= 0.0f;
    if (e.killed) {
        DuelStepEvents ev{};
        end_round(sim_time_sec, false, ev);
    }
    return true;
}

void DuelArena::push_bot(Vec3 dv) {
    if (!bot_alive()) return;
    set_bot_velocity(bot_velocity() + dv);
}

void DuelArena::reel_bot(Vec3 v) {
    if (!bot_alive()) return;
    bot_reeled_sec_ = 0.1f;
    set_bot_velocity(v);
}

void DuelArena::set_bot_velocity(Vec3 v) {
    if (!bot_alive()) return;
    if (bot_on_ground_ && v.z <= 0.25f) v.z = 0.0f;
    else if (v.z > 0.25f) bot_on_ground_ = false;
    bot_qm_.vel[0] = v.x;
    bot_qm_.vel[1] = v.y;
    bot_qm_.vel[2] = v.z;
    bot_qm_.horiz_speed = qm_horiz_speed(bot_qm_.vel);
}

void DuelArena::on_bolts_over(double sim_time_sec, const BoltPull& pull) {
    if (phase_ != DuelPhase::Fighting) return;
    DuelPlayerShotFeedback fb{};
    fb.hit = pull.hits > 0;
    fb.killed = pull.killed;
    fb.pellets_hit = pull.hits;
    fb.damage = pull.damage;
    fb.best_zone = pull.best_zone;
    record_player_shot(sim_time_sec, pull.aim, pull.weapon, pull.fired, pull.player_speed, fb);
}

void DuelArena::hurt_bot(DuelPlayerShotFeedback& fb) {
    if (!fb.hit) return;
    bot_hp_ = std::max(0.0f, bot_hp_ - fb.damage);
    round_dmg_dealt_ += fb.damage;
    bot_hit_flash_ = 0.24f;
    bot_hit_zone_ = fb.best_zone;
    bot_hit_kill_ = (bot_hp_ <= 0.0f);
    fb.killed = bot_hit_kill_;
}

void DuelArena::record_player_shot(double sim_time_sec, Vec3 aim, int weapon_id, int pellets, float player_speed_mps,
                                   const DuelPlayerShotFeedback& fb) {
    float aim_yaw = 0.0f, aim_pit = 0.0f;
    vec_to_aa_angles(aim, aim_yaw, aim_pit);
    aa_shot_event_t sev{};
    sev.time_sec         = sim_time_sec;
    sev.aim_yaw_deg      = aim_yaw;
    sev.aim_pitch_deg    = aim_pit;
    sev.weapon_id        = weapon_id;
    sev.pellets_fired    = pellets;
    sev.pellets_hit      = fb.pellets_hit;
    sev.hit              = fb.hit ? 1 : 0;
    sev.killed           = fb.killed ? 1 : 0;
    sev.target_id        = fb.hit ? bot_target_id_ : -1;
    sev.zone             = fb.hit ? to_aa_zone(fb.best_zone) : AA_ZONE_NONE;
    sev.damage           = fb.damage;
    sev.player_speed_mps = player_speed_mps;
    aa_on_shot(&live_run_, &sev);
    aa_run_live_metrics(&live_run_, &live_metrics_);

    if (fb.killed) {
        DuelStepEvents dummy_ev{};
        end_round(sim_time_sec, true, dummy_ev);
    }
}

void DuelArena::append_render_boxes(std::vector<RenderBox>& out) const {
    if (phase_ == DuelPhase::Idle || phase_ == DuelPhase::MatchOver) return;
    const bool alive_now = bot_alive();
    if (!alive_now && bot_hit_flash_ <= 0.0f) return;

    const auto& parts = dummy_parts();
    const float f = std::clamp(bot_hit_flash_ / 0.24f, 0.0f, 1.0f);
    const Vec3 head_flash{1.0f, 0.24f, 0.18f};
    const Vec3 body_flash{1.0f, 0.96f, 0.64f};

    // Bot armor palette: dark tactical carbon + crimson/orange visor & chest plate for crisp arena contrast
    for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
        RenderBox b{};
        bot_part_world_box(i, b.center, b.half);
        b.yaw_rad = bot_render_yaw_;
        const DummyPart& p = parts[static_cast<size_t>(i)];
        if (p.zone == DummyZone::Head) {
            b.color = {0.96f, 0.88f, 0.78f};
        } else if (i == 2) { // chest
            b.color = {0.90f, 0.24f, 0.20f};
        } else if (p.zone == DummyZone::UpperBody) {
            b.color = {0.74f, 0.20f, 0.18f};
        } else {
            b.color = {0.22f, 0.25f, 0.30f};
        }

        const bool flash_part = f > 0.0f && (p.zone == bot_hit_zone_ || bot_hit_zone_ == DummyZone::Head || bot_hit_kill_);
        if (flash_part) {
            const Vec3 fc = (bot_hit_zone_ == DummyZone::Head) ? head_flash : body_flash;
            const float k = (p.zone == bot_hit_zone_) ? f : f * (bot_hit_kill_ ? 0.75f : 0.35f);
            b.color = b.color * (1.0f - k) + fc * k;
            b.emissive = k * 0.92f;
        }
        out.push_back(b);
    }

    // Glowing red visor strip on front of bot head (local -Y)
    {
        Vec3 hc{}, hh{};
        bot_part_world_box(0, hc, hh);
        const float c = std::cos(bot_render_yaw_);
        const float s = std::sin(bot_render_yaw_);
        RenderBox visor{};
        const float ly = -(hh.y + 0.012f);
        visor.center = {hc.x - ly * s, hc.y + ly * c, hc.z + 0.015f};
        visor.half = {0.078f, 0.016f, 0.024f};
        visor.yaw_rad = bot_render_yaw_;
        visor.color = {1.0f, 0.26f, 0.14f};
        visor.emissive = 0.85f;
        out.push_back(visor);
    }

    // Stylized weapon held in bot's right hand + brief muzzle flash box
    if (alive_now) {
        const float c = std::cos(bot_render_yaw_);
        const float s = std::sin(bot_render_yaw_);
        const float zs = 1.0f - 0.32f * std::clamp(bot_crouch_, 0.0f, 1.0f);
        const float gun_len = (cfg_.bot_weapon == WeaponId::Sniper) ? 0.44f
                            : (cfg_.bot_weapon == WeaponId::Shotgun) ? 0.36f : 0.32f;
        const float lx = 0.22f;
        const float ly = -0.32f;
        RenderBox gun{};
        gun.center = {bot_feet_.x + lx * c - ly * s, bot_feet_.y + lx * s + ly * c, bot_feet_.z + 1.24f * zs};
        gun.half = {0.036f, gun_len, 0.045f};
        gun.yaw_rad = bot_render_yaw_;
        gun.color = {0.16f, 0.18f, 0.22f};
        out.push_back(gun);

        if (bot_muzzle_flash_ > 0.005f) {
            const float mf = std::clamp(bot_muzzle_flash_ / 0.06f, 0.0f, 1.0f);
            const float mly = ly - gun_len - 0.08f;
            RenderBox flash{};
            flash.center = {bot_feet_.x + lx * c - mly * s, bot_feet_.y + lx * s + mly * c, bot_feet_.z + 1.25f * zs};
            flash.half = {0.10f * mf + 0.03f, 0.12f * mf + 0.03f, 0.10f * mf + 0.03f};
            flash.yaw_rad = bot_render_yaw_;
            flash.color = {1.0f, 0.78f, 0.24f};
            flash.emissive = 1.0f;
            out.push_back(flash);
        }

        // Floating HP bar above bot's head
        const float frac = std::clamp(bot_hp_ / std::max(1.0f, cfg_.bot_max_hp), 0.0f, 1.0f);
        Vec3 hc{}, hh{};
        bot_part_world_box(0, hc, hh);
        const float top = hc.z + hh.z + 0.18f;
        const float full_w = 0.36f;

        RenderBox bg{};
        bg.center = {bot_feet_.x, bot_feet_.y, top};
        bg.half = {full_w + 0.018f, 0.012f, 0.040f};
        bg.yaw_rad = bot_render_yaw_;
        bg.color = {0.07f, 0.08f, 0.11f};
        out.push_back(bg);

        RenderBox fg = bg;
        const float w = full_w * frac;
        const float bar_lx = -full_w + w;
        fg.center = {bot_feet_.x + bar_lx * c - (-0.022f) * s,
                     bot_feet_.y + bar_lx * s + (-0.022f) * c, top};
        fg.half = {std::max(0.006f, w), 0.014f, 0.028f};
        fg.color = Vec3{0.96f, 0.24f, 0.18f} * (1.0f - frac) + Vec3{1.00f, 0.56f, 0.20f} * frac;
        fg.emissive = 0.65f;
        out.push_back(fg);
    }
}

void DuelArena::seed_demo_summary(const DuelConfig& cfg, const aa_settings_snapshot_t& settings_snap) {
    cfg_ = cfg;
    phase_ = DuelPhase::MatchOver;
    player_rounds_ = cfg_.first_to_rounds;
    bot_rounds_ = std::max(1, cfg_.first_to_rounds - 2);
    round_number_ = player_rounds_ + bot_rounds_;
    last_round_player_won_ = true;
    bot_shots_fired_ = 58;
    bot_shots_hit_   = 21;
    bot_headshots_   = 5;

    aa_run_summary_t s{};
    s.valid = 1;
    std::snprintf(s.timestamp, sizeof(s.timestamp), "%s", current_iso_timestamp().c_str());
    s.skill = AA_SKILL_DUEL;
    s.dominant_device = AA_DEV_KBM;
    s.difficulty_level = duel_difficulty_scalar(cfg_.difficulty);
    s.settings = settings_snap;
    std::snprintf(s.settings.scenario_name, sizeof(s.settings.scenario_name), "1v1 Duel (%s)", duel_difficulty_name(cfg_.difficulty));
    std::snprintf(s.settings.difficulty_name, sizeof(s.settings.difficulty_name), "%s", duel_difficulty_name(cfg_.difficulty));

    auto& m = s.metrics;
    m.duration_s = 68.4f;
    m.shots = 64;
    m.hits = 31;
    m.pellets_fired = 64;
    m.pellets_hit = 31;
    m.kills = player_rounds_;
    m.accuracy_pct = 48.4f;
    m.pellet_hit_pct = 48.4f;
    m.first_shot_engagements = round_number_;
    m.first_shot_hits = std::max(1, round_number_ - 2);
    m.first_shot_hit_pct = 100.0f * static_cast<float>(m.first_shot_hits) / static_cast<float>(m.first_shot_engagements);
    m.zone_hits[AA_ZONE_HEAD] = 10;
    m.zone_hits[AA_ZONE_UPPER] = 15;
    m.zone_hits[AA_ZONE_LIMB] = 6;
    m.headshot_pct = 32.3f;
    m.upper_pct = 48.4f;
    m.limb_pct = 19.3f;
    m.shots_moving = 42;
    m.hits_moving = 19;
    m.shots_standing = 22;
    m.hits_standing = 12;
    m.acc_moving_pct = 45.2f;
    m.acc_standing_pct = 54.5f;
    m.mean_shot_speed_mps = 3.8f;

    m.duel_rounds_played = round_number_;
    m.duel_rounds_won = player_rounds_;
    m.duel_win_rate_pct = 100.0f * static_cast<float>(player_rounds_) / static_cast<float>(round_number_);
    m.duel_damage_dealt = static_cast<float>(player_rounds_) * 100.0f + static_cast<float>(bot_rounds_) * 62.0f;
    m.duel_damage_taken = static_cast<float>(bot_rounds_) * 100.0f + static_cast<float>(player_rounds_) * 44.0f;
    m.duel_ttk_ms = 1480.0f;
    m.duel_time_to_first_dmg_ms = 490.0f;
    m.duel_crosshair_placement_err_deg = 4.2f;
    m.skill_rating = 76.5f;
    s.score = 1840;

    last_summary_ = s;
    live_metrics_ = m;
    last_worst_replay_ = {};
}

} // namespace sb
