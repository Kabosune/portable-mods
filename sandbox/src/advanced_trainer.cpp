#include "advanced_trainer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>

namespace sb {

const char* adv_scenario_name(AdvScenarioId id) {
    switch (id) {
    case AdvScenarioId::StaticClicking:   return "Static Clicking";
    case AdvScenarioId::DynamicClicking:  return "Dynamic Clicking";
    case AdvScenarioId::PreciseTracking:  return "Precise Tracking";
    case AdvScenarioId::ReactiveTracking: return "Reactive Tracking";
    case AdvScenarioId::SpeedSwitching:   return "Speed Switching";
    case AdvScenarioId::EvasiveSwitching: return "Evasive Switching";
    case AdvScenarioId::VerticalFlicks:   return "Vertical Flicks";
    case AdvScenarioId::MovementAiming:   return "Movement Aiming";
    case AdvScenarioId::BrushStroke:      return "Brush Stroke";
    default:                              return "Static Clicking";
    }
}

const char* adv_scenario_key(AdvScenarioId id) {
    switch (id) {
    case AdvScenarioId::StaticClicking:   return "static";
    case AdvScenarioId::DynamicClicking:  return "dynamic";
    case AdvScenarioId::PreciseTracking:  return "precise";
    case AdvScenarioId::ReactiveTracking: return "reactive";
    case AdvScenarioId::SpeedSwitching:   return "speed";
    case AdvScenarioId::EvasiveSwitching: return "evasive";
    case AdvScenarioId::VerticalFlicks:   return "vertical";
    case AdvScenarioId::MovementAiming:   return "movement";
    case AdvScenarioId::BrushStroke:      return "brush";
    default:                              return "static";
    }
}

const char* adv_scenario_desc(AdvScenarioId id) {
    switch (id) {
    case AdvScenarioId::StaticClicking:   return "3 crisp static targets on a wide 5x3 angular grid (1-shot kill). Trains flick speed & stopping accuracy.";
    case AdvScenarioId::DynamicClicking:  return "3 bouncing moving targets (1-shot kill). Trains click-timing (early vs late bias) and target reading.";
    case AdvScenarioId::PreciseTracking:  return "1 smooth continuous target on a compound sinusoidal path. Trains smoothness, RMS error & lead/lag.";
    case AdvScenarioId::ReactiveTracking: return "1 fast strafing target with sudden direction flips & stops. Trains reversal reaction latency.";
    case AdvScenarioId::SpeedSwitching:   return "4 low-HP targets. Rapidly snap and hold briefly to chain eliminations.";
    case AdvScenarioId::EvasiveSwitching: return "3 dodging mid-HP targets. Combines reactive tracking with fast target switching.";
    case AdvScenarioId::VerticalFlicks:   return "Alternating steep high/low & diagonal targets. Tests vertical control and gyro vertical scale.";
    case AdvScenarioId::MovementAiming:   return "Open strafe deck with a moving target. Tracks moving vs standing accuracy & counter-strafe speed.";
    case AdvScenarioId::BrushStroke:      return "1 round target glides around you in smooth, wavy paintbrush strokes (no snaps or instant turns). Keep the crosshair on it: time on target, hold streaks & RMS error.";
    default:                              return "";
    }
}

aa_skill_type_t adv_scenario_skill(AdvScenarioId id) {
    switch (id) {
    case AdvScenarioId::StaticClicking:   return AA_SKILL_STATIC_CLICKING;
    case AdvScenarioId::DynamicClicking:  return AA_SKILL_DYNAMIC_CLICKING;
    case AdvScenarioId::PreciseTracking:  return AA_SKILL_PRECISE_TRACKING;
    case AdvScenarioId::ReactiveTracking: return AA_SKILL_REACTIVE_TRACKING;
    case AdvScenarioId::SpeedSwitching:   return AA_SKILL_SPEED_SWITCHING;
    case AdvScenarioId::EvasiveSwitching: return AA_SKILL_EVASIVE_SWITCHING;
    case AdvScenarioId::VerticalFlicks:   return AA_SKILL_STATIC_CLICKING;
    case AdvScenarioId::MovementAiming:   return AA_SKILL_MOVEMENT_AIMING;
    case AdvScenarioId::BrushStroke:      return AA_SKILL_PRECISE_TRACKING;
    default:                              return AA_SKILL_STATIC_CLICKING;
    }
}

AdvScenarioId adv_scenario_for_summary(const aa_run_summary_t& summary) {
    for (int i = 0; i < kAdvScenarioCount; ++i) {
        const AdvScenarioId id = static_cast<AdvScenarioId>(i);
        if (std::strcmp(summary.settings.scenario_name, adv_scenario_name(id)) == 0) return id;
    }
    return adv_scenario_for_skill(summary.skill);
}

bool adv_scenario_is_tracking(AdvScenarioId id) {
    return id == AdvScenarioId::PreciseTracking || id == AdvScenarioId::ReactiveTracking ||
           id == AdvScenarioId::BrushStroke;
}

AdvScenarioId adv_scenario_for_skill(aa_skill_type_t skill) {
    switch (skill) {
    case AA_SKILL_STATIC_CLICKING:   return AdvScenarioId::StaticClicking;
    case AA_SKILL_DYNAMIC_CLICKING:  return AdvScenarioId::DynamicClicking;
    case AA_SKILL_PRECISE_TRACKING:  return AdvScenarioId::PreciseTracking;
    case AA_SKILL_REACTIVE_TRACKING: return AdvScenarioId::ReactiveTracking;
    case AA_SKILL_SPEED_SWITCHING:   return AdvScenarioId::SpeedSwitching;
    case AA_SKILL_EVASIVE_SWITCHING: return AdvScenarioId::EvasiveSwitching;
    case AA_SKILL_MOVEMENT_AIMING:   return AdvScenarioId::MovementAiming;
    default:                         return AdvScenarioId::StaticClicking;
    }
}

const char* adv_difficulty_name(AdvDifficulty d) {
    switch (d) {
    case AdvDifficulty::Easy: return "Easy";
    case AdvDifficulty::Hard: return "Hard";
    default:                  return "Standard";
    }
}

float adv_difficulty_scalar(AdvDifficulty d) {
    switch (d) {
    case AdvDifficulty::Easy: return 0.65f;
    case AdvDifficulty::Hard: return 1.45f;
    default:                  return 1.00f;
    }
}

static std::string current_iso_timestamp() {
    char ts[32] = "2026-11-30T00:00:00";
    const std::time_t now = std::time(nullptr);
    if (const std::tm* lt = std::localtime(&now)) {
        std::strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%S", lt);
    }
    return ts;
}

AdvancedTrainer::AdvancedTrainer() {
    aa_session_init(&session_);
}

Vec3 AdvancedTrainer::dir_from_angles(float yaw_deg, float pitch_deg) const {
    const float a = anchor_yaw_;
    const Vec3 f{-std::sin(a), std::cos(a), 0.0f};
    const Vec3 r{ std::cos(a), std::sin(a), 0.0f};
    const float y = yaw_deg * kDegToRad;
    const float p = pitch_deg * kDegToRad;
    return normalize(f * (std::cos(p) * std::cos(y)) + r * (std::cos(p) * std::sin(y)) + Vec3{0.0f, 0.0f, std::sin(p)});
}

void AdvancedTrainer::aim_angles(Vec3 aim_dir, float out_deg[2]) const {
    const float a = anchor_yaw_;
    const Vec3 f{-std::sin(a), std::cos(a), 0.0f};
    const Vec3 r{ std::cos(a), std::sin(a), 0.0f};
    out_deg[0] = std::atan2(dot(aim_dir, r), dot(aim_dir, f)) * kRadToDeg;
    out_deg[1] = dir_pitch_rad(aim_dir) * kRadToDeg;
}

void AdvancedTrainer::target_world_box(const AdvTarget& t, Vec3& center, Vec3& half, float& yaw_rad) const {
    const Vec3 dir = dir_from_angles(t.yaw_deg, t.pitch_deg);
    const float th = std::tan(0.5f * t.size_deg * kDegToRad);
    float d = cfg_.distance_m;
    if (t.pitch_deg < 0.0f) {
        const float drop = -std::sin(t.pitch_deg * kDegToRad);
        const float max_d = (anchor_eye_.z - 0.30f) / std::max(1e-3f, drop + th);
        d = std::clamp(std::min(d, max_d), 3.0f, cfg_.distance_m);
    }
    const float h = d * th;
    center = anchor_eye_ + dir * d;
    half = {h, 0.04f, h};
    const Vec3 to_eye = anchor_eye_ - center;
    yaw_rad = std::atan2(to_eye.x, -to_eye.y);
}

aa_target_event_t AdvancedTrainer::make_target_event(const AdvTarget& t, double sim_time_sec) const {
    aa_target_event_t ev{};
    ev.target_id = t.id;
    ev.time_sec = sim_time_sec;
    ev.yaw_deg = t.yaw_deg;
    ev.pitch_deg = t.pitch_deg;
    ev.vel_yaw_deg_s = t.vel_yaw;
    ev.vel_pitch_deg_s = t.vel_pitch;
    ev.width_deg = t.size_deg;
    ev.height_deg = t.size_deg;
    ev.visible = t.alive ? 1 : 0;
    ev.primary = t.is_primary ? 1 : 0;
    return ev;
}

void AdvancedTrainer::start(const AdvTrainerConfig& cfg, Vec3 anchor_eye, float anchor_yaw_rad,
                            const aa_settings_snapshot_t& settings_snap, double sim_time_sec) {
    cfg_ = cfg;
    cfg_.duration_s = std::clamp(cfg_.duration_s, 3.0f, 180.0f);
    cfg_.countdown_s = std::clamp(cfg_.countdown_s, 0.0f, 5.0f);
    anchor_eye_ = anchor_eye;
    anchor_yaw_ = anchor_yaw_rad;
    rng_.reseed(cfg_.seed);
    diff_level_ = adv_difficulty_scalar(cfg_.difficulty);
    elapsed_s_ = 0.0f;
    next_target_id_ = 1;
    last_cell_ = -1;
    vert_sign_ = 1;
    aim_on_target_ = false;
    adapt_timer_s_ = 0.0f;
    adapt_shots_ = 0;
    adapt_hits_ = 0;
    adapt_on_s_ = 0.0f;
    adapt_tot_s_ = 0.0f;
    targets_.clear();
    trail_.clear();
    brush_trail_.clear();
    brush_trail_clock_ = 0.0f;
    brush_streak_s_ = 0.0f;
    brush_best_streak_s_ = 0.0f;
    if (cfg_.scenario == AdvScenarioId::BrushStroke) {
        // Keep the whole +/-100 deg orbit inside the studio walls.
        cfg_.distance_m = std::clamp(cfg_.distance_m, 4.0f, 18.0f);
        cfg_.brush_size_deg = std::clamp(cfg_.brush_size_deg, 0.8f, 10.0f);
    }

    aa_settings_snapshot_t snap = settings_snap;
    std::snprintf(snap.scenario_name, sizeof(snap.scenario_name), "%s", adv_scenario_name(cfg_.scenario));
    std::snprintf(snap.difficulty_name, sizeof(snap.difficulty_name), "%s%s",
                  adv_difficulty_name(cfg_.difficulty), cfg_.adaptive_difficulty ? " (Adaptive)" : "");
    snap.seed = cfg_.seed;

    aa_run_begin(&live_run_, adv_scenario_skill(cfg_.scenario), &snap, sim_time_sec, cfg_.duration_s);
    live_metrics_ = {};

    if (cfg_.countdown_s > 0.01f) {
        phase_ = AdvPhase::Countdown;
        countdown_ = cfg_.countdown_s;
    } else {
        phase_ = AdvPhase::Running;
        countdown_ = 0.0f;
        spawn_initial_targets(sim_time_sec);
    }
}

void AdvancedTrainer::stop() {
    phase_ = AdvPhase::Idle;
    targets_.clear();
    trail_.clear();
    brush_trail_.clear();
    aim_on_target_ = false;
}

void AdvancedTrainer::dismiss() {
    if (phase_ == AdvPhase::Finished) phase_ = AdvPhase::Idle;
}

void AdvancedTrainer::spawn_initial_targets(double sim_time_sec) {
    targets_.clear();
    int count = 1;
    switch (cfg_.scenario) {
    case AdvScenarioId::StaticClicking:   count = 3; break;
    case AdvScenarioId::DynamicClicking:  count = 3; break;
    case AdvScenarioId::PreciseTracking:  count = 1; break;
    case AdvScenarioId::ReactiveTracking: count = 1; break;
    case AdvScenarioId::SpeedSwitching:   count = 4; break;
    case AdvScenarioId::EvasiveSwitching: count = 3; break;
    case AdvScenarioId::VerticalFlicks:   count = 1; break;
    case AdvScenarioId::MovementAiming:   count = 1; break;
    case AdvScenarioId::BrushStroke:      count = 1; break;
    default:                              count = 3; break;
    }
    targets_.resize(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        respawn_target(i, sim_time_sec);
    }
}

void AdvancedTrainer::respawn_target(int slot, double sim_time_sec) {
    if (slot < 0 || slot >= static_cast<int>(targets_.size())) return;
    AdvTarget& t = targets_[static_cast<size_t>(slot)];
    t = AdvTarget{};
    t.id = next_target_id_++;
    t.alive = true;
    const float sz_scale = 1.0f / std::sqrt(std::clamp(diff_level_, 0.4f, 2.5f));
    const float spd_scale = std::clamp(diff_level_, 0.45f, 2.2f);

    switch (cfg_.scenario) {
    case AdvScenarioId::StaticClicking: {
        // 5x3 grid, no overlap
        constexpr int kCols = 5, kRows = 3;
        std::vector<int> free_cells;
        for (int c = 0; c < kCols * kRows; ++c) {
            if (c == last_cell_) continue;
            bool used = false;
            for (int i = 0; i < static_cast<int>(targets_.size()); ++i) {
                if (i != slot && targets_[static_cast<size_t>(i)].alive && targets_[static_cast<size_t>(i)].cell == c) used = true;
            }
            if (!used) free_cells.push_back(c);
        }
        const int cell = free_cells.empty() ? 0 : free_cells[static_cast<size_t>(rng_.range_int(0, static_cast<int>(free_cells.size()) - 1))];
        t.cell = cell;
        t.size_deg = 2.0f * sz_scale;
        t.yaw_deg = static_cast<float>(cell % kCols - 2) * 8.5f;
        t.pitch_deg = cfg_.center_pitch_deg + static_cast<float>(cell / kCols - 1) * 5.8f;
        t.hp = t.max_hp = 1.0f;
        break;
    }
    case AdvScenarioId::DynamicClicking: {
        t.size_deg = 2.3f * sz_scale;
        t.yaw_deg = rng_.range(-16.0f, 16.0f);
        t.pitch_deg = cfg_.center_pitch_deg + rng_.range(-5.5f, 7.5f);
        const float ang = rng_.range(0.0f, 2.0f * kPi);
        const float spd = rng_.range(9.0f, 16.0f) * spd_scale;
        t.vel_yaw = std::cos(ang) * spd;
        t.vel_pitch = std::sin(ang) * spd * 0.55f;
        t.hp = t.max_hp = 1.0f;
        break;
    }
    case AdvScenarioId::PreciseTracking: {
        t.size_deg = 2.6f * sz_scale;
        t.yaw_deg = 0.0f;
        t.pitch_deg = cfg_.center_pitch_deg;
        t.speed_deg_s = 18.0f * spd_scale;
        t.hp = t.max_hp = 1e6f;
        t.is_tracking = true;
        t.is_primary = true;
        break;
    }
    case AdvScenarioId::ReactiveTracking: {
        t.size_deg = 2.8f * sz_scale;
        t.yaw_deg = 0.0f;
        t.pitch_deg = cfg_.center_pitch_deg + 1.0f;
        t.speed_deg_s = 26.0f * spd_scale;
        t.strafe_dir = rng_.uniform() < 0.5f ? -1.0f : 1.0f;
        t.vel_yaw = t.strafe_dir * t.speed_deg_s;
        t.move_timer = rng_.range(0.28f, 0.75f) / std::sqrt(spd_scale);
        t.hp = t.max_hp = 1e6f;
        t.is_tracking = true;
        t.is_primary = true;
        break;
    }
    case AdvScenarioId::SpeedSwitching: {
        t.size_deg = 2.5f * sz_scale;
        t.yaw_deg = rng_.range(-20.0f, 20.0f);
        t.pitch_deg = cfg_.center_pitch_deg + rng_.range(-5.0f, 8.0f);
        t.hp = t.max_hp = 35.0f;
        t.is_switching = true;
        break;
    }
    case AdvScenarioId::EvasiveSwitching: {
        t.size_deg = 2.5f * sz_scale;
        t.yaw_deg = rng_.range(-18.0f, 18.0f);
        t.pitch_deg = cfg_.center_pitch_deg + rng_.range(-4.5f, 7.5f);
        t.speed_deg_s = rng_.range(12.0f, 19.0f) * spd_scale;
        t.strafe_dir = rng_.uniform() < 0.5f ? -1.0f : 1.0f;
        t.vel_yaw = t.strafe_dir * t.speed_deg_s;
        t.vel_pitch = rng_.range(-4.0f, 4.0f) * spd_scale;
        t.move_timer = rng_.range(0.45f, 1.1f);
        t.hp = t.max_hp = 50.0f;
        t.is_switching = true;
        break;
    }
    case AdvScenarioId::VerticalFlicks: {
        t.size_deg = 2.1f * sz_scale;
        t.pitch_deg = cfg_.center_pitch_deg + static_cast<float>(vert_sign_) * rng_.range(9.5f, 14.0f);
        t.yaw_deg = rng_.range(-10.0f, 10.0f);
        vert_sign_ = -vert_sign_;
        t.hp = t.max_hp = 1.0f;
        t.is_primary = true;
        break;
    }
    case AdvScenarioId::MovementAiming: {
        t.size_deg = 2.7f * sz_scale;
        t.yaw_deg = rng_.range(-10.0f, 10.0f);
        t.pitch_deg = cfg_.center_pitch_deg;
        t.speed_deg_s = 14.0f * spd_scale;
        t.strafe_dir = rng_.uniform() < 0.5f ? -1.0f : 1.0f;
        t.vel_yaw = t.strafe_dir * t.speed_deg_s;
        t.move_timer = rng_.range(0.6f, 1.3f);
        t.hp = t.max_hp = 54.0f;
        t.is_switching = true;
        t.is_primary = true;
        break;
    }
    case AdvScenarioId::BrushStroke: {
        // Path is fixed for the whole run (difficulty scales its speed once, here) so adaptive
        // scaling never introduces a discontinuity; adaptive only resizes the target.
        bs_params_t bp{};
        bs_params_default(&bp);
        bp.peak_speed_deg_s = cfg_.brush_speed_deg_s * spd_scale;
        bp.min_speed_pct    = cfg_.brush_min_speed_pct;
        bp.yaw_amp_deg      = cfg_.brush_yaw_amp_deg;
        bp.pitch_amp_deg    = cfg_.brush_pitch_amp_deg;
        bp.center_pitch_deg = cfg_.center_pitch_deg;
        bp.smoothness       = cfg_.brush_smoothness;
        bp.seed             = cfg_.seed;
        bs_path_init(&brush_path_, &bp);
        bs_sample_t s{};
        bs_path_eval(&brush_path_, elapsed_s_, &s);
        t.size_deg = cfg_.brush_size_deg * sz_scale;
        t.yaw_deg = s.yaw_deg;
        t.pitch_deg = s.pitch_deg;
        t.vel_yaw = s.vel_yaw;
        t.vel_pitch = s.vel_pitch;
        t.speed_deg_s = brush_path_.params.peak_speed_deg_s;
        t.hp = t.max_hp = 1e6f;
        t.is_tracking = true;
        t.is_primary = true;
        break;
    }
    default:
        break;
    }

    const aa_target_event_t ev = make_target_event(t, sim_time_sec);
    aa_on_target_spawn(&live_run_, &ev);
}

void AdvancedTrainer::update_targets(float dt, double sim_time_sec) {
    const float spd_scale = std::clamp(diff_level_, 0.45f, 2.2f);
    for (auto& t : targets_) {
        if (!t.alive) continue;
        t.flash = std::max(0.0f, t.flash - dt);

        if (cfg_.scenario == AdvScenarioId::BrushStroke) {
            bs_sample_t s{};
            bs_path_eval(&brush_path_, elapsed_s_, &s);
            t.yaw_deg = s.yaw_deg;
            t.pitch_deg = s.pitch_deg;
            t.vel_yaw = s.vel_yaw;
            t.vel_pitch = s.vel_pitch;
            // Brush trail: sample the stroke every 40 ms, keep ~1.6 s
            for (auto& pt : brush_trail_) pt.age_s += dt;
            while (!brush_trail_.empty() && brush_trail_.front().age_s > 1.6f) brush_trail_.erase(brush_trail_.begin());
            brush_trail_clock_ += dt;
            if (brush_trail_clock_ >= 0.04f || brush_trail_.empty()) {
                brush_trail_clock_ = 0.0f;
                brush_trail_.push_back({t.yaw_deg, t.pitch_deg, 0.0f});
            }
        } else if (cfg_.scenario == AdvScenarioId::PreciseTracking) {
            const float amp_x = 18.0f;
            const float amp_y = 5.5f;
            const float w = (18.0f * spd_scale) / amp_x;
            const float next_yaw = amp_x * std::sin(w * elapsed_s_) + 4.5f * std::sin(0.63f * w * elapsed_s_);
            const float next_pit = cfg_.center_pitch_deg + amp_y * std::sin(1.42f * w * elapsed_s_ + 0.6f);
            t.vel_yaw   = (next_yaw - t.yaw_deg) / std::max(1e-4f, dt);
            t.vel_pitch = (next_pit - t.pitch_deg) / std::max(1e-4f, dt);
            t.yaw_deg   = next_yaw;
            t.pitch_deg = next_pit;
        } else if (cfg_.scenario == AdvScenarioId::ReactiveTracking) {
            t.move_timer -= dt;
            if (t.move_timer <= 0.0f) {
                t.strafe_dir = -t.strafe_dir;
                const float spd = rng_.range(18.0f, 34.0f) * spd_scale;
                t.vel_yaw = t.strafe_dir * spd;
                t.vel_pitch = rng_.range(-5.0f, 5.0f) * spd_scale;
                t.move_timer = rng_.range(0.26f, 0.80f) / std::sqrt(spd_scale);
            }
            t.yaw_deg += t.vel_yaw * dt;
            t.pitch_deg += t.vel_pitch * dt;
            if (t.yaw_deg > 22.0f) { t.yaw_deg = 22.0f; t.strafe_dir = -1.0f; t.vel_yaw = -std::fabs(t.vel_yaw); }
            if (t.yaw_deg < -22.0f) { t.yaw_deg = -22.0f; t.strafe_dir = 1.0f; t.vel_yaw = std::fabs(t.vel_yaw); }
            if (t.pitch_deg > cfg_.center_pitch_deg + 8.0f) { t.pitch_deg = cfg_.center_pitch_deg + 8.0f; t.vel_pitch = -std::fabs(t.vel_pitch); }
            if (t.pitch_deg < cfg_.center_pitch_deg - 5.0f) { t.pitch_deg = cfg_.center_pitch_deg - 5.0f; t.vel_pitch = std::fabs(t.vel_pitch); }
        } else if (cfg_.scenario == AdvScenarioId::DynamicClicking ||
                   cfg_.scenario == AdvScenarioId::EvasiveSwitching ||
                   cfg_.scenario == AdvScenarioId::MovementAiming) {
            if (cfg_.scenario != AdvScenarioId::DynamicClicking) {
                t.move_timer -= dt;
                if (t.move_timer <= 0.0f) {
                    t.strafe_dir = -t.strafe_dir;
                    t.vel_yaw = t.strafe_dir * t.speed_deg_s * rng_.range(0.8f, 1.25f);
                    t.move_timer = rng_.range(0.45f, 1.2f) / std::sqrt(spd_scale);
                }
            }
            t.yaw_deg += t.vel_yaw * dt;
            t.pitch_deg += t.vel_pitch * dt;
            if (t.yaw_deg > 21.0f)  { t.yaw_deg = 21.0f;  t.vel_yaw = -std::fabs(t.vel_yaw); t.strafe_dir = -1.0f; }
            if (t.yaw_deg < -21.0f) { t.yaw_deg = -21.0f; t.vel_yaw =  std::fabs(t.vel_yaw); t.strafe_dir =  1.0f; }
            if (t.pitch_deg > cfg_.center_pitch_deg + 9.0f) { t.pitch_deg = cfg_.center_pitch_deg + 9.0f; t.vel_pitch = -std::fabs(t.vel_pitch); }
            if (t.pitch_deg < cfg_.center_pitch_deg - 5.5f) { t.pitch_deg = cfg_.center_pitch_deg - 5.5f; t.vel_pitch =  std::fabs(t.vel_pitch); }
        }

        const aa_target_event_t ev = make_target_event(t, sim_time_sec);
        aa_on_target_update(&live_run_, &ev);
    }
}

void AdvancedTrainer::maybe_adapt_difficulty(float dt) {
    if (!cfg_.adaptive_difficulty) return;
    adapt_timer_s_ += dt;
    if (adapt_timer_s_ < 4.0f) return;

    const bool is_track = adv_scenario_is_tracking(cfg_.scenario);
    float success = 0.75f;
    bool have_data = false;
    if (is_track && adapt_tot_s_ > 1.0f) {
        success = adapt_on_s_ / adapt_tot_s_;
        have_data = true;
    } else if (!is_track && adapt_shots_ >= 3) {
        success = static_cast<float>(adapt_hits_) / static_cast<float>(adapt_shots_);
        have_data = true;
    }
    if (have_data) {
        diff_level_ = aa_adaptive_next_difficulty(diff_level_, success, 0.45f, 2.15f);
        // Apply live size scale to tracking targets immediately
        const float sz_scale = 1.0f / std::sqrt(std::clamp(diff_level_, 0.4f, 2.5f));
        for (auto& t : targets_) {
            if (t.is_tracking) {
                const float base = cfg_.scenario == AdvScenarioId::BrushStroke ? cfg_.brush_size_deg
                                 : cfg_.scenario == AdvScenarioId::PreciseTracking ? 2.6f : 2.8f;
                t.size_deg = base * sz_scale;
            }
        }
    }
    adapt_timer_s_ = 0.0f;
    adapt_shots_ = adapt_hits_ = 0;
    adapt_on_s_ = adapt_tot_s_ = 0.0f;
}

void AdvancedTrainer::step(float dt, double sim_time_sec, Vec3 eye, Vec3 aim_dir,
                           const float reticle_deg[2], float fov_deg, aa_input_device_t device,
                           float raw_in_x, float raw_in_y, float player_speed_mps, bool on_ground) {
    if (dt <= 0.0f || !active()) return;

    float aim[2] = {0.0f, 0.0f};
    aim_angles(aim_dir, aim);

    // Update crosshair trail (last ~0.55 s)
    for (auto& pt : trail_) pt.age_s += dt;
    trail_.erase(std::remove_if(trail_.begin(), trail_.end(),
                                [](const AdvTrailSample& s) { return s.age_s > 0.55f; }),
                 trail_.end());
    if (trail_.empty() || std::hypot(aim[0] - trail_.back().yaw_deg, aim[1] - trail_.back().pitch_deg) > 0.04f) {
        trail_.push_back({aim[0], aim[1], 0.0f});
        if (trail_.size() > 96) trail_.erase(trail_.begin());
    }

    if (phase_ == AdvPhase::Countdown) {
        countdown_ -= dt;
        if (countdown_ <= 0.0f) {
            phase_ = AdvPhase::Running;
            countdown_ = 0.0f;
            live_run_.start_time = sim_time_sec;
            live_run_.last_time = sim_time_sec;
            spawn_initial_targets(sim_time_sec);
        }
        return;
    }

    elapsed_s_ += dt;
    update_targets(dt, sim_time_sec);

    aa_frame_sample_t fs{};
    fs.time_sec = sim_time_sec;
    fs.aim_yaw_deg = aim[0];
    fs.aim_pitch_deg = aim[1];
    fs.reticle_yaw_deg = reticle_deg ? reticle_deg[0] : 0.0f;
    fs.reticle_pitch_deg = reticle_deg ? reticle_deg[1] : 0.0f;
    fs.fov_deg = fov_deg;
    fs.device = device;
    fs.raw_input_x = raw_in_x;
    fs.raw_input_y = raw_in_y;
    fs.player_speed_mps = player_speed_mps;
    fs.on_ground = on_ground ? 1 : 0;
    aa_on_frame(&live_run_, &fs);

    int on_idx = -1;
    raycast(eye, aim_dir, 1e6f, &on_idx);
    aim_on_target_ = (on_idx >= 0);
    if (cfg_.scenario == AdvScenarioId::BrushStroke) {
        brush_streak_s_ = aim_on_target_ ? brush_streak_s_ + dt : 0.0f;
        brush_best_streak_s_ = std::max(brush_best_streak_s_, brush_streak_s_);
    }
    adapt_tot_s_ += dt;
    if (aim_on_target_) adapt_on_s_ += dt;

    maybe_adapt_difficulty(dt);
    aa_run_live_metrics(&live_run_, &live_metrics_);

    if (elapsed_s_ >= cfg_.duration_s) {
        finish(sim_time_sec);
    }
}

float AdvancedTrainer::raycast(Vec3 eye, Vec3 dir_unit, float max_dist, int* out_index, float grow) const {
    float best = max_dist;
    int best_i = -1;
    for (int i = 0; i < static_cast<int>(targets_.size()); ++i) {
        const AdvTarget& t = targets_[static_cast<size_t>(i)];
        if (!t.alive) continue;
        Vec3 c{}, h{};
        float yaw = 0.0f;
        target_world_box(t, c, h, yaw);
        h = h + Vec3{grow, grow, grow};
        float hit_t = 0.0f;
        if (ray_yaw_box_intersect(eye, dir_unit, best, c, h, yaw, hit_t)) {
            if (cfg_.scenario == AdvScenarioId::BrushStroke) {
                // Round target: reject plate corners outside the inscribed circle.
                const Vec3 rel = eye + dir_unit * hit_t - c;
                const float lx = rel.x * std::cos(yaw) + rel.y * std::sin(yaw);
                if (lx * lx + rel.z * rel.z > h.x * h.x) continue;
            }
            best = hit_t;
            best_i = i;
        }
    }
    if (out_index) *out_index = best_i;
    return best_i >= 0 ? best : -1.0f;
}

AdvShotFeedback AdvancedTrainer::on_shot_pellets(double sim_time_sec, Vec3 eye,
                                                 const std::vector<Vec3>& dirs,
                                                 const std::vector<float>& world_max_dists,
                                                 int weapon_id, float pellet_damage, float player_speed_mps,
                                                 std::vector<float>* out_hit_dists,
                                                 std::vector<bool>* out_hit_flags) {
    AdvShotFeedback fb{};
    if (out_hit_dists) out_hit_dists->assign(dirs.size(), -1.0f);
    if (out_hit_flags) out_hit_flags->assign(dirs.size(), false);
    if (phase_ != AdvPhase::Running || dirs.empty()) return fb;

    const int pellets = static_cast<int>(dirs.size());
    int pellets_hit = 0;
    int first_hit_slot = -1;
    std::vector<int> killed_slots;

    for (size_t i = 0; i < dirs.size(); ++i) {
        const float max_d = (i < world_max_dists.size()) ? world_max_dists[i] : 180.0f;
        int idx = -1;
        const float d = raycast(eye, dirs[i], max_d, &idx);
        if (idx >= 0) {
            AdvTarget& t = targets_[static_cast<size_t>(idx)];
            pellets_hit++;
            if (out_hit_dists) (*out_hit_dists)[i] = d;
            if (out_hit_flags) (*out_hit_flags)[i] = true;
            if (first_hit_slot < 0) {
                first_hit_slot = idx;
                fb.distance = d;
                fb.target_id = t.id;
            }
            t.flash = 0.20f;
            const float dmg = t.is_tracking ? 0.0f : (t.max_hp <= 1.5f ? 1.0f : pellet_damage);
            fb.damage += dmg;
            if (!t.is_tracking) {
                t.hp -= dmg;
                if (t.hp <= 0.0f) {
                    t.alive = false;
                    fb.killed = true;
                    if (std::find(killed_slots.begin(), killed_slots.end(), idx) == killed_slots.end()) {
                        killed_slots.push_back(idx);
                    }
                }
            }
        }
    }

    fb.hit = (pellets_hit > 0);
    adapt_shots_++;
    if (fb.hit) adapt_hits_++;

    float aim[2] = {0.0f, 0.0f};
    aim_angles(dirs[0], aim);
    aa_shot_event_t se{};
    se.time_sec = sim_time_sec;
    se.aim_yaw_deg = aim[0];
    se.aim_pitch_deg = aim[1];
    se.weapon_id = weapon_id;
    se.pellets_fired = pellets;
    se.pellets_hit = pellets_hit;
    se.hit = fb.hit ? 1 : 0;
    se.killed = fb.killed ? 1 : 0;
    se.target_id = fb.target_id;
    se.zone = fb.hit ? AA_ZONE_UPPER : AA_ZONE_NONE;
    se.damage = fb.damage;
    se.player_speed_mps = player_speed_mps;
    aa_on_shot(&live_run_, &se);

    for (int slot : killed_slots) {
        const int old_id = targets_[static_cast<size_t>(slot)].id;
        last_cell_ = targets_[static_cast<size_t>(slot)].cell;
        aa_on_target_despawn(&live_run_, old_id, sim_time_sec, 1);
        respawn_target(slot, sim_time_sec);
    }
    return fb;
}

AdvShotFeedback AdvancedTrainer::on_bolt_hit(int index, float damage) {
    AdvShotFeedback fb{};
    if (phase_ != AdvPhase::Running || index < 0 || index >= static_cast<int>(targets_.size())) return fb;
    AdvTarget& t = targets_[static_cast<size_t>(index)];
    if (!t.alive) return fb;
    fb.hit = true;
    fb.target_id = t.id;
    fb.damage = t.is_tracking ? 0.0f : (t.max_hp <= 1.5f ? 1.0f : damage);
    t.flash = 0.20f;
    t.hp -= fb.damage;
    if (!t.is_tracking && t.hp <= 0.0f) {
        t.alive = false;
        fb.killed = true;
        bolt_kills_.push_back(index);
    }
    return fb;
}

void AdvancedTrainer::on_bolts_over(double sim_time_sec, const BoltPull& pull) {
    if (phase_ != AdvPhase::Running) return;
    adapt_shots_++;
    if (pull.hits > 0) adapt_hits_++;
    float aim[2] = {0.0f, 0.0f};
    aim_angles(pull.aim, aim);
    aa_shot_event_t se{};
    se.time_sec = sim_time_sec;
    se.aim_yaw_deg = aim[0];
    se.aim_pitch_deg = aim[1];
    se.weapon_id = pull.weapon;
    se.pellets_fired = pull.fired;
    se.pellets_hit = pull.hits;
    se.hit = pull.hits > 0 ? 1 : 0;
    se.killed = pull.killed ? 1 : 0;
    se.target_id = pull.target_id;
    se.zone = pull.hits > 0 ? AA_ZONE_UPPER : AA_ZONE_NONE;
    se.damage = pull.damage;
    se.player_speed_mps = pull.player_speed;
    aa_on_shot(&live_run_, &se);
}

void AdvancedTrainer::clear_killed(double sim_time_sec) {
    if (phase_ == AdvPhase::Running) {
        for (int slot : bolt_kills_) {
            last_cell_ = targets_[static_cast<size_t>(slot)].cell;
            aa_on_target_despawn(&live_run_, targets_[static_cast<size_t>(slot)].id, sim_time_sec, 1);
            respawn_target(slot, sim_time_sec);
        }
    }
    bolt_kills_.clear();
}

int AdvancedTrainer::live_score() const {
    const auto& m = live_metrics_;
    const bool is_track = adv_scenario_is_tracking(cfg_.scenario);
    if (is_track) {
        return static_cast<int>(std::lround(m.time_on_target_pct * 10.0f * (0.7f + 0.3f * diff_level_)));
    }
    return static_cast<int>(std::lround(static_cast<float>(m.kills) * m.accuracy_pct * (0.7f + 0.3f * diff_level_)));
}

float AdvancedTrainer::time_left() const {
    if (phase_ == AdvPhase::Running) return std::max(0.0f, cfg_.duration_s - elapsed_s_);
    if (phase_ == AdvPhase::Countdown) return cfg_.duration_s;
    return 0.0f;
}

void AdvancedTrainer::finish(double sim_time_sec) {
    phase_ = AdvPhase::Finished;
    aim_on_target_ = false;
    aa_run_live_metrics(&live_run_, &live_metrics_);
    const int score = live_score();
    const std::string ts = current_iso_timestamp();
    aa_run_finish(&live_run_, sim_time_sec, score, diff_level_, ts.c_str(), &last_summary_);
    if (const aa_replay_t* rep = aa_run_worst_replay(&live_run_)) {
        last_worst_replay_ = *rep;
    } else {
        last_worst_replay_ = {};
    }
    aa_session_add_run(&session_, &last_summary_);
    last_tip_count_ = aa_generate_recommendations(&last_summary_, &session_, last_tips_, AA_MAX_RECOMMENDATIONS);
    targets_.clear();
}

void AdvancedTrainer::record_external_run(const aa_run_summary_t& summary, const aa_replay_t* worst_replay) {
    if (!summary.valid) return;
    last_summary_ = summary;
    if (worst_replay && worst_replay->valid) last_worst_replay_ = *worst_replay;
    else last_worst_replay_ = {};
    aa_session_add_run(&session_, &last_summary_);
    last_tip_count_ = aa_generate_recommendations(&last_summary_, &session_, last_tips_, AA_MAX_RECOMMENDATIONS);
}

void AdvancedTrainer::start_auto_routine(Vec3 anchor_eye, float anchor_yaw_rad,
                                         const aa_settings_snapshot_t& settings_snap, double sim_time_sec) {
    aa_build_auto_routine(&session_, &routine_);
    routine_active_ = routine_.count > 0;
    routine_idx_ = 0;
    if (!routine_active_) return;
    AdvTrainerConfig c = cfg_;
    c.scenario = adv_scenario_for_skill(routine_.skills[0]);
    start(c, anchor_eye, anchor_yaw_rad, settings_snap, sim_time_sec);
}

bool AdvancedTrainer::has_next_routine_step() const {
    return routine_active_ && (routine_idx_ + 1 < routine_.count);
}

bool AdvancedTrainer::advance_auto_routine(Vec3 anchor_eye, float anchor_yaw_rad,
                                           const aa_settings_snapshot_t& settings_snap, double sim_time_sec) {
    if (!has_next_routine_step()) {
        routine_active_ = false;
        return false;
    }
    routine_idx_++;
    AdvTrainerConfig c = cfg_;
    c.scenario = adv_scenario_for_skill(routine_.skills[routine_idx_]);
    start(c, anchor_eye, anchor_yaw_rad, settings_snap, sim_time_sec);
    return true;
}

int AdvancedTrainer::personal_best(AdvScenarioId scen) const {
    const char* name = adv_scenario_name(scen);
    int best = -1;
    for (int i = 0; i < session_.count; ++i) {
        if (session_.runs[i].valid && std::strcmp(session_.runs[i].settings.scenario_name, name) == 0) {
            best = std::max(best, session_.runs[i].score);
        }
    }
    return best;
}

bool AdvancedTrainer::load_history_json(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) return false;
    std::ostringstream ss;
    ss << ifs.rdbuf();
    aa_session_init(&session_);
    const int n = aa_import_session_json(&session_, ss.str().c_str());
    if (n > 0) {
        last_summary_ = session_.runs[session_.count - 1];
        last_tip_count_ = aa_generate_recommendations(&last_summary_, &session_, last_tips_, AA_MAX_RECOMMENDATIONS);
    }
    return n > 0;
}

bool AdvancedTrainer::save_history_json(const std::string& path) const {
    std::vector<char> buf(512 * 1024);
    const int len = aa_export_session_json(&session_, buf.data(), buf.size());
    if (len <= 0) return false;
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;
    ofs.write(buf.data(), len);
    return ofs.good();
}

bool AdvancedTrainer::append_run_csv(const std::string& path, const aa_run_summary_t& summary) const {
    bool need_header = true;
    {
        std::ifstream in(path, std::ios::binary);
        if (in.is_open() && in.peek() != std::ifstream::traits_type::eof()) need_header = false;
    }
    std::ofstream ofs(path, std::ios::binary | std::ios::app);
    if (!ofs.is_open()) return false;
    char line[2048];
    if (need_header) {
        aa_export_csv_header(line, sizeof(line));
        ofs << line << '\n';
    }
    aa_export_run_csv_row(&summary, line, sizeof(line));
    ofs << line << '\n';
    return ofs.good();
}

void AdvancedTrainer::append_render_boxes(std::vector<RenderBox>& out) const {
    if (phase_ != AdvPhase::Running) return;

    // Movement Aiming: glowing strafe-deck side markers flanking the firing deck
    if (cfg_.scenario == AdvScenarioId::MovementAiming) {
        const float cs = std::cos(anchor_yaw_);
        const float sn = std::sin(anchor_yaw_);
        const Vec3 right{cs, sn, 0.0f};
        const Vec3 fwd{-sn, cs, 0.0f};
        for (float side : {-5.5f, 5.5f}) {
            RenderBox post{};
            post.center   = {anchor_eye_.x + right.x * side + fwd.x * 2.8f,
                             anchor_eye_.y + right.y * side + fwd.y * 2.8f,
                             0.75f};
            post.half     = {0.10f, 0.10f, 0.75f};
            post.yaw_rad  = anchor_yaw_;
            post.color    = {0.18f, 0.88f, 0.96f};
            post.emissive = 0.50f;
            out.push_back(post);
        }
    }

    if (cfg_.scenario == AdvScenarioId::BrushStroke) {
        append_brush_render_boxes(out);
        return;
    }

    for (const auto& t : targets_) {
        if (!t.alive) continue;
        RenderBox b{};
        target_world_box(t, b.center, b.half, b.yaw_rad);
        if (t.is_tracking) {
            b.color = aim_on_target_ ? Vec3{0.22f, 0.98f, 0.54f} : Vec3{0.98f, 0.28f, 0.68f};
        } else if (t.is_switching) {
            const float hp_frac = std::clamp(t.hp / std::max(1.0f, t.max_hp), 0.0f, 1.0f);
            b.color = Vec3{0.96f * (1.0f - hp_frac) + 0.24f * hp_frac, 0.72f * hp_frac + 0.26f, 0.96f * hp_frac + 0.18f};
        } else if (cfg_.scenario == AdvScenarioId::DynamicClicking) {
            b.color = {0.98f, 0.64f, 0.16f};
        } else if (cfg_.scenario == AdvScenarioId::VerticalFlicks) {
            b.color = {0.98f, 0.86f, 0.18f};
        } else {
            b.color = {0.16f, 0.88f, 0.98f};
        }
        b.emissive = 0.48f;
        const float f = std::clamp(t.flash / 0.20f, 0.0f, 1.0f);
        if (f > 0.0f) {
            b.color = b.color * (1.0f - f) + Vec3{1.0f, 1.0f, 1.0f} * f;
            b.emissive = 0.55f + 0.45f * f;
        }
        out.push_back(b);

        // Floating HP bar above multi-HP switching / movement targets
        if (t.is_switching && t.max_hp > 1.5f) {
            const float hp_frac = std::clamp(t.hp / std::max(1.0f, t.max_hp), 0.0f, 1.0f);
            const float full_w  = std::max(0.24f, b.half.x * 1.15f);
            const float bar_z   = b.center.z + b.half.z + 0.14f;
            const float c       = std::cos(b.yaw_rad);
            const float s       = std::sin(b.yaw_rad);

            RenderBox bg{};
            bg.center   = {b.center.x, b.center.y, bar_z};
            bg.half     = {full_w + 0.02f, 0.014f, 0.042f};
            bg.yaw_rad  = b.yaw_rad;
            bg.color    = {0.07f, 0.08f, 0.12f};
            bg.emissive = 0.15f;
            out.push_back(bg);

            RenderBox fg = bg;
            const float w  = full_w * hp_frac;
            const float lx = -full_w + w;
            fg.center   = {b.center.x + lx * c - (-0.024f) * s,
                           b.center.y + lx * s + (-0.024f) * c,
                           bar_z};
            fg.half     = {std::max(0.008f, w), 0.016f, 0.030f};
            fg.color    = Vec3{0.96f, 0.24f, 0.20f} * (1.0f - hp_frac) + Vec3{0.24f, 0.94f, 0.44f} * hp_frac;
            fg.emissive = 0.60f;
            out.push_back(fg);
        }
    }
}

void AdvancedTrainer::append_brush_render_boxes(std::vector<RenderBox>& out) const {
    if (targets_.empty() || !targets_[0].alive) return;
    const AdvTarget& t = targets_[0];
    const Vec3 on_col{0.22f, 0.98f, 0.54f};
    const Vec3 off_col{0.98f, 0.28f, 0.68f};
    const Vec3 col = aim_on_target_ ? on_col : off_col;

    // Faint fading "brush stroke" trail: small plates that shrink & dim with age (oldest first).
    if (cfg_.brush_trail) {
        const Vec3 bg{0.20f, 0.23f, 0.29f};
        for (const auto& pt : brush_trail_) {
            const float life = std::clamp(1.0f - pt.age_s / 1.6f, 0.0f, 1.0f);
            if (life <= 0.02f || pt.age_s < 0.08f) continue;
            AdvTarget ghost = t;
            ghost.yaw_deg = pt.yaw_deg;
            ghost.pitch_deg = pt.pitch_deg;
            ghost.size_deg = t.size_deg * (0.12f + 0.22f * life);
            RenderBox g{};
            target_world_box(ghost, g.center, g.half, g.yaw_rad);
            g.half.y *= 0.5f;
            g.center = g.center + normalize(g.center - anchor_eye_) * 0.10f; // sit just behind the target
            g.color = bg * (1.0f - 0.55f * life) + off_col * (0.55f * life);
            g.emissive = 0.10f + 0.25f * life;
            out.push_back(g);
        }
    }

    // Round target: a stack of horizontal slices approximating a disc of the plate's diameter.
    RenderBox b{};
    target_world_box(t, b.center, b.half, b.yaw_rad);
    const float r = b.half.x;
    const float flash = std::clamp(t.flash / 0.20f, 0.0f, 1.0f);
    constexpr int kSlices = 9;
    const float slice_h = r / static_cast<float>(kSlices);
    for (int i = 0; i < kSlices; ++i) {
        const float zc = -r + slice_h * (2.0f * static_cast<float>(i) + 1.0f);
        const float hw = r * std::sqrt(std::max(0.0f, 1.0f - (zc / r) * (zc / r)));
        RenderBox s = b;
        s.center = b.center + Vec3{0.0f, 0.0f, zc};
        s.half = {std::max(0.01f, hw), b.half.y, slice_h};
        s.color = col * (1.0f - flash) + Vec3{1.0f, 1.0f, 1.0f} * flash;
        s.emissive = 0.48f + 0.45f * flash;
        out.push_back(s);
    }
}

void AdvancedTrainer::seed_demo_history() {
    auto add_demo = [&](const char* ts, AdvScenarioId sc, const char* tag, aa_input_device_t dev,
                        const char* dev_str, float cm360, int score, float acc, float tp, float rt,
                        float tot, float rms, float lead, float hs, float rating,
                        const int oct_c[8], const int oct_ov[8], const int oct_un[8]) {
        aa_run_summary_t r{};
        r.valid = 1;
        std::snprintf(r.timestamp, sizeof(r.timestamp), "%s", ts);
        r.skill = adv_scenario_skill(sc);
        r.dominant_device = dev;
        r.score = score;
        r.difficulty_level = 1.0f;
        std::snprintf(r.settings.tag, sizeof(r.settings.tag), "%s", tag);
        std::snprintf(r.settings.scenario_name, sizeof(r.settings.scenario_name), "%s", adv_scenario_name(sc));
        std::snprintf(r.settings.difficulty_name, sizeof(r.settings.difficulty_name), "Standard");
        std::snprintf(r.settings.weapon, sizeof(r.settings.weapon), "battle");
        std::snprintf(r.settings.input_device, sizeof(r.settings.input_device), "%s", dev_str);
        r.settings.sens_cm_per_360 = cm360;
        r.settings.fov_deg = 75.0f;
        r.metrics.duration_s = 30.0f;
        r.metrics.shots = 42;
        r.metrics.hits = static_cast<int>(42.0f * acc / 100.0f + 0.5f);
        r.metrics.kills = (sc == AdvScenarioId::PreciseTracking || sc == AdvScenarioId::ReactiveTracking) ? 0 : std::max(1, r.metrics.hits / (sc == AdvScenarioId::EvasiveSwitching ? 2 : 1));
        r.metrics.engagements = 28;
        r.metrics.accuracy_pct = acc;
        r.metrics.first_shot_hit_pct = std::max(0.0f, acc - 4.5f);
        r.metrics.fitts_throughput_bps = tp;
        r.metrics.fitts_id_mean_bits = 3.15f;
        r.metrics.reaction_time_ms = rt;
        r.metrics.acquisition_time_ms = rt + 158.0f;
        r.metrics.ttk_ms = rt + 245.0f;
        r.metrics.time_on_target_pct = tot;
        r.metrics.rms_error_deg = rms;
        r.metrics.signed_lead_lag_deg = lead;
        r.metrics.reversal_reaction_ms = rt + 28.0f;
        r.metrics.reversals_measured = 14;
        r.metrics.headshot_pct = hs;
        r.metrics.smoothness_score = std::clamp(88.0f - rms * 7.0f, 45.0f, 95.0f);
        r.metrics.mean_submovements = 1.45f;
        r.metrics.mean_shot_error_deg = rms * 0.58f;
        r.metrics.stability_jitter_rms_deg = 0.18f;
        r.metrics.skill_rating = rating;

        int tot_oct = 0, tot_ov = 0, tot_un = 0;
        for (int o = 0; o < AA_MAX_OCTANTS; ++o) {
            r.metrics.octant_count[o] = oct_c[o];
            r.metrics.octant_overshoot[o] = oct_ov[o];
            r.metrics.octant_undershoot[o] = oct_un[o];
            const float ov_f = oct_c[o] > 0 ? static_cast<float>(oct_ov[o]) / static_cast<float>(oct_c[o]) : 0.0f;
            const float un_f = oct_c[o] > 0 ? static_cast<float>(oct_un[o]) / static_cast<float>(oct_c[o]) : 0.0f;
            r.metrics.octant_mean_err_deg[o] = rms * (0.65f + 0.9f * ov_f + 0.55f * un_f);
            tot_oct += oct_c[o];
            tot_ov += oct_ov[o];
            tot_un += oct_un[o];
        }
        r.metrics.overshoot_pct  = tot_oct > 0 ? (100.0f * static_cast<float>(tot_ov) / static_cast<float>(tot_oct)) : 0.0f;
        r.metrics.undershoot_pct = tot_oct > 0 ? (100.0f * static_cast<float>(tot_un) / static_cast<float>(tot_oct)) : 0.0f;

        // Realistic 36-bucket tracking error timeline (reversal spikes + settle)
        r.metrics.timeline_count = 36;
        for (int b = 0; b < 36; ++b) {
            const float phase = static_cast<float>(b) * 0.55f;
            const float spike = ((b % 9) == 4) ? (rms * 0.85f) : 0.0f;
            const float wave  = 0.35f * rms * std::sin(phase) + 0.20f * rms * std::cos(phase * 1.7f);
            r.metrics.tracking_err_timeline[b] = std::max(0.15f, rms * 0.82f + wave + spike);
        }
        aa_session_add_run(&session_, &r);
    };

    const int oct_a[8] = {6, 4, 3, 4, 6, 3, 3, 4};
    const int ov_a[8]  = {4, 2, 1, 1, 1, 0, 1, 2};
    const int un_a[8]  = {0, 1, 1, 2, 2, 1, 1, 0};

    const int oct_b[8] = {6, 5, 4, 4, 6, 4, 3, 5};
    const int ov_b[8]  = {3, 2, 1, 1, 1, 0, 0, 2};
    const int un_b[8]  = {1, 0, 1, 2, 1, 2, 1, 0};

    add_demo("2026-11-29T18:00:00", AdvScenarioId::StaticClicking,   "KBM 28cm FOV75", AA_DEV_KBM, "kbm", 28.0f, 1920, 81.5f, 4.4f, 215.0f,  0.0f, 1.80f,  0.00f, 44.0f, 68.0f, oct_a, ov_a, un_a);
    add_demo("2026-11-29T18:04:00", AdvScenarioId::DynamicClicking,  "KBM 28cm FOV75", AA_DEV_KBM, "kbm", 28.0f, 1650, 74.0f, 3.8f, 232.0f,  0.0f, 2.20f,  0.00f, 38.0f, 61.0f, oct_a, ov_a, un_a);
    add_demo("2026-11-29T18:08:00", AdvScenarioId::PreciseTracking,  "KBM 28cm FOV75", AA_DEV_KBM, "kbm", 28.0f,  680,  0.0f, 0.0f, 205.0f, 68.0f, 1.45f, -0.58f,  0.0f, 71.0f, oct_a, ov_a, un_a);
    add_demo("2026-11-29T18:12:00", AdvScenarioId::ReactiveTracking, "KBM 28cm FOV75", AA_DEV_KBM, "kbm", 28.0f,  540,  0.0f, 0.0f, 248.0f, 54.0f, 2.35f, -0.72f,  0.0f, 58.0f, oct_a, ov_a, un_a);
    add_demo("2026-11-29T18:16:00", AdvScenarioId::SpeedSwitching,   "KBM 28cm FOV75", AA_DEV_KBM, "kbm", 28.0f, 2240, 84.0f, 4.9f, 198.0f, 64.0f, 1.65f,  0.00f, 32.0f, 75.0f, oct_a, ov_a, un_a);
    add_demo("2026-11-29T18:20:00", AdvScenarioId::EvasiveSwitching, "KBM 28cm FOV75", AA_DEV_KBM, "kbm", 28.0f, 1780, 76.0f, 4.1f, 224.0f, 59.0f, 2.05f, -0.40f, 29.0f, 64.0f, oct_a, ov_a, un_a);
    // Gamepad + Gyro runs for device breakdown comparison
    add_demo("2026-11-29T19:00:00", AdvScenarioId::PreciseTracking,  "Gyro 4.0x FOV75", AA_DEV_GYRO, "gyro", 0.0f, 710,  0.0f, 0.0f, 210.0f, 71.5f, 1.32f, -0.30f,  0.0f, 74.0f, oct_b, ov_b, un_b);
    add_demo("2026-11-29T19:05:00", AdvScenarioId::StaticClicking,   "Gyro 4.0x FOV75", AA_DEV_GYRO, "gyro", 0.0f, 1740, 79.0f, 4.1f, 226.0f,  0.0f, 1.72f,  0.00f, 41.0f, 66.0f, oct_b, ov_b, un_b);
    // Second KBM settings snapshot (38 cm/360) showing measurable A/B improvement
    add_demo("2026-11-30T19:00:00", AdvScenarioId::StaticClicking,   "KBM 38cm FOV75", AA_DEV_KBM, "kbm", 38.0f, 2380, 91.0f, 5.2f, 196.0f,  0.0f, 1.20f,  0.00f, 58.0f, 82.0f, oct_b, ov_b, un_b);
    add_demo("2026-11-30T19:05:00", AdvScenarioId::PreciseTracking,  "KBM 38cm FOV75", AA_DEV_KBM, "kbm", 38.0f,  790,  0.0f, 0.0f, 188.0f, 79.0f, 0.98f, -0.22f,  0.0f, 84.0f, oct_b, ov_b, un_b);
    add_demo("2026-11-30T19:10:00", AdvScenarioId::ReactiveTracking, "KBM 38cm FOV75", AA_DEV_KBM, "kbm", 38.0f,  660,  0.0f, 0.0f, 212.0f, 66.0f, 1.68f, -0.35f,  0.0f, 72.0f, oct_b, ov_b, un_b);
    add_demo("2026-11-30T19:15:00", AdvScenarioId::EvasiveSwitching, "KBM 38cm FOV75", AA_DEV_KBM, "kbm", 38.0f, 2110, 84.5f, 4.8f, 202.0f, 69.0f, 1.50f, -0.38f, 41.0f, 77.0f, oct_b, ov_b, un_b);

    // Populate a rich synthetic worst-engagement replay (fast rightward flick -> overshoot -> miss -> micro-correct -> hit)
    last_worst_replay_ = {};
    last_worst_replay_.valid = 1;
    last_worst_replay_.octant = 0; // East / rightward
    last_worst_replay_.severity = 42.5f;
    last_worst_replay_.acquire_ms = 395.0f;
    last_worst_replay_.overshoot_deg = 2.45f;
    last_worst_replay_.shot_error_deg = 1.65f;
    last_worst_replay_.missed = 1;
    constexpr int kPts = 64;
    last_worst_replay_.count = kPts;
    for (int i = 0; i < kPts; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(kPts - 1);
        aa_replay_point_t& pt = last_worst_replay_.points[i];
        pt.rel_t = u * 0.72f;
        // Target drifts rightward then reverses slightly
        pt.tgt_yaw_deg   = 5.5f + 2.2f * std::sin(u * 2.8f);
        pt.tgt_pitch_deg = 3.2f + 0.9f * std::cos(u * 2.1f);
        pt.tgt_size_deg  = 2.4f;
        // Crosshair starts left at (-6.5, 1.8), flicks past target (overshoot), fires early miss, then corrects back & hits
        if (u < 0.22f) {
            const float k = u / 0.22f;
            pt.aim_yaw_deg   = -6.5f + 1.2f * k;
            pt.aim_pitch_deg = 1.8f + 0.2f * k;
        } else if (u < 0.56f) {
            const float k = (u - 0.22f) / 0.34f;
            const float ease = 1.0f - (1.0f - k) * (1.0f - k);
            pt.aim_yaw_deg   = -5.3f + (15.4f) * ease; // overshoots to +10.1 deg
            pt.aim_pitch_deg = 2.0f + 2.1f * ease + 0.45f * std::sin(k * kPi);
        } else {
            const float k = (u - 0.56f) / 0.44f;
            const float ease = k * k * (3.0f - 2.0f * k);
            pt.aim_yaw_deg   = 10.1f + (pt.tgt_yaw_deg - 10.1f) * ease;
            pt.aim_pitch_deg = 4.1f + (pt.tgt_pitch_deg - 4.1f) * ease;
        }
        pt.shot_fired = (i == 37 || i == 61) ? 1 : 0;
        pt.shot_hit   = (i == 61) ? 1 : 0;
    }

    last_summary_ = session_.runs[session_.count - 1];
    last_tip_count_ = aa_generate_recommendations(&last_summary_, &session_, last_tips_, AA_MAX_RECOMMENDATIONS);
}

} // namespace sb
