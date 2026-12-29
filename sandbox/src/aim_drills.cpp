#include "aim_drills.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace sb {

namespace {
constexpr int kGridCols = 5;
constexpr int kGridRows = 3;

const char* difficulty_key(DrillDifficulty d) {
    switch (d) {
    case DrillDifficulty::Easy: return "easy";
    case DrillDifficulty::Hard: return "hard";
    default:                    return "standard";
    }
}

std::string csv_escape(const std::string& v) {
    if (v.find_first_of(",\"\n\r") == std::string::npos) return v;
    std::string out = "\"";
    for (char c : v) {
        if (c == '"') out += "\"\"";
        else if (c == '\n' || c == '\r') out += ' ';
        else out += c;
    }
    out += '"';
    return out;
}

std::vector<std::string> split_simple(const std::string& line) {
    std::vector<std::string> cols;
    std::string cur;
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quoted) {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; ++i; }
            else if (c == '"') quoted = false;
            else cur += c;
        } else if (c == '"') {
            quoted = true;
        } else if (c == ',') {
            cols.push_back(cur);
            cur.clear();
        } else if (c != '\r' && c != '\n') {
            cur += c;
        }
    }
    cols.push_back(cur);
    return cols;
}

std::string fmt_f(float v, int prec) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.*f", prec, static_cast<double>(v));
    return buf;
}
} // namespace

const char* drill_type_name(DrillType t) {
    switch (t) {
    case DrillType::StaticGrid:     return "Static Grid";
    case DrillType::SmoothTrack:    return "Smooth Track";
    case DrillType::VerticalLadder: return "Vertical Ladder";
    default:                        return "?";
    }
}

const char* drill_type_key(DrillType t) {
    switch (t) {
    case DrillType::SmoothTrack:    return "track";
    case DrillType::VerticalLadder: return "ladder";
    default:                        return "grid";
    }
}

const char* drill_difficulty_name(DrillDifficulty d) {
    switch (d) {
    case DrillDifficulty::Easy: return "Easy";
    case DrillDifficulty::Hard: return "Hard";
    default:                    return "Standard";
    }
}

DrillPreset drill_preset(DrillType type, DrillDifficulty diff) {
    const int d = std::clamp(static_cast<int>(diff), 0, 2);
    switch (type) {
    case DrillType::SmoothTrack: {
        static const DrillPreset p[3] = {{4.0f, 22.0f, 20.0f}, {3.0f, 26.0f, 35.0f}, {2.0f, 30.0f, 55.0f}};
        return p[d];
    }
    case DrillType::VerticalLadder: {
        static const DrillPreset p[3] = {{3.5f, 10.0f, 0.0f}, {2.5f, 16.0f, 0.0f}, {1.5f, 22.0f, 0.0f}};
        return p[d];
    }
    case DrillType::StaticGrid:
    default: {
        static const DrillPreset p[3] = {{4.0f, 10.0f, 0.0f}, {2.5f, 12.0f, 0.0f}, {1.5f, 15.0f, 0.0f}};
        return p[d];
    }
    }
}

float DrillMetrics::mean_ttt_ms() const {
    if (ttt_s.empty()) return 0.0f;
    double s = 0.0;
    for (float v : ttt_s) s += v;
    return static_cast<float>(1000.0 * s / static_cast<double>(ttt_s.size()));
}

float DrillMetrics::mean_ttk_ms() const {
    if (ttk_s.empty()) return 0.0f;
    double s = 0.0;
    for (float v : ttk_s) s += v;
    return static_cast<float>(1000.0 * s / static_cast<double>(ttk_s.size()));
}

int drill_score(DrillType type, const DrillMetrics& m) {
    if (type == DrillType::SmoothTrack) {
        return static_cast<int>(std::lround(m.on_target_pct() * 10.0f));
    }
    return static_cast<int>(std::lround(static_cast<float>(m.kills) * m.accuracy_pct()));
}

// ---------------------------------------------------------------------------
// DrillSession
// ---------------------------------------------------------------------------
void DrillSession::start(const DrillConfig& cfg, Vec3 anchor_eye, float anchor_yaw_rad) {
    cfg_ = cfg;
    cfg_.grid_alive = std::clamp(cfg_.grid_alive, 1, 5);
    cfg_.duration_s = std::max(1.0f, cfg_.duration_s);
    cfg_.countdown_s = std::max(0.0f, cfg_.countdown_s);
    cfg_.distance_m = std::clamp(cfg_.distance_m, 4.0f, 40.0f);
    preset_ = drill_preset(cfg_.type, cfg_.difficulty);
    rng_.reseed(static_cast<uint64_t>(cfg_.seed) * 0x100000001B3ull + static_cast<uint64_t>(cfg_.type) * 7919ull +
                static_cast<uint64_t>(cfg_.difficulty));
    anchor_eye_ = anchor_eye;
    anchor_yaw_ = anchor_yaw_rad;
    time_ = 0.0f;
    countdown_ = cfg_.countdown_s;
    metrics_ = DrillMetrics{};
    summary_ = DrillSummary{};
    targets_.clear();
    aim_on_target_ = false;
    have_last_aim_ = false;
    last_aim_[0] = last_aim_[1] = 0.0f;
    aim_sample_age_ = 0.0f;
    last_aim_speed_ = 0.0f;
    spawn_count_ = 0;
    ladder_sign_ = 1;
    last_cell_ = -1;

    phase_ = DrillPhase::Countdown;
    if (countdown_ <= 0.0f) {
        phase_ = DrillPhase::Running;
    }
    if (phase_ == DrillPhase::Running) {
        // Spawn immediately (no countdown)
        countdown_ = 0.0f;
        const int n = (cfg_.type == DrillType::StaticGrid) ? cfg_.grid_alive : 1;
        targets_.resize(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            if (cfg_.type == DrillType::StaticGrid) spawn_grid_target(i);
            else if (cfg_.type == DrillType::VerticalLadder) spawn_ladder_target(i);
        }
        if (cfg_.type == DrillType::SmoothTrack) {
            DrillTarget& t = targets_[0];
            t = DrillTarget{};
            t.alive = true;
            t.size_deg = preset_.target_deg;
            t.pitch_deg = cfg_.center_pitch_deg;
            spawn_count_ = 1;
        }
    }
}

void DrillSession::stop() {
    phase_ = DrillPhase::Idle;
    targets_.clear();
    aim_on_target_ = false;
}

void DrillSession::dismiss() {
    if (phase_ == DrillPhase::Finished) phase_ = DrillPhase::Idle;
}

float DrillSession::time_left() const {
    if (phase_ == DrillPhase::Running) return std::max(0.0f, cfg_.duration_s - time_);
    if (phase_ == DrillPhase::Countdown) return cfg_.duration_s;
    return 0.0f;
}

Vec3 DrillSession::dir_from_angles(float yaw_deg, float pitch_deg) const {
    const float a = anchor_yaw_;
    const Vec3 f{-std::sin(a), std::cos(a), 0.0f};
    const Vec3 r{std::cos(a), std::sin(a), 0.0f};
    const float y = yaw_deg * kDegToRad;
    const float p = pitch_deg * kDegToRad;
    return normalize(f * (std::cos(p) * std::cos(y)) + r * (std::cos(p) * std::sin(y)) + Vec3{0.0f, 0.0f, std::sin(p)});
}

void DrillSession::aim_angles(Vec3 aim_dir, float out_deg[2]) const {
    const float a = anchor_yaw_;
    const Vec3 f{-std::sin(a), std::cos(a), 0.0f};
    const Vec3 r{std::cos(a), std::sin(a), 0.0f};
    out_deg[0] = std::atan2(dot(aim_dir, r), dot(aim_dir, f)) * kRadToDeg;
    out_deg[1] = dir_pitch_rad(aim_dir) * kRadToDeg;
}

void DrillSession::target_world_box(const DrillTarget& t, Vec3& center, Vec3& half, float& yaw_rad) const {
    const Vec3 dir = dir_from_angles(t.yaw_deg, t.pitch_deg);
    const float th = std::tan(0.5f * t.size_deg * kDegToRad);
    float d = cfg_.distance_m;
    if (t.pitch_deg < 0.0f) {
        // Pull low targets closer so the whole plate stays above the floor (angular size is preserved)
        const float drop = -std::sin(t.pitch_deg * kDegToRad);
        const float max_d = (anchor_eye_.z - 0.25f) / std::max(1e-3f, drop + th);
        d = std::clamp(std::min(d, max_d), 2.5f, cfg_.distance_m);
    }
    const float h = d * th;
    center = anchor_eye_ + dir * d;
    half = {h, 0.025f, h};
    const Vec3 to_eye = anchor_eye_ - center;
    yaw_rad = std::atan2(to_eye.x, -to_eye.y);
}

void DrillSession::spawn_grid_target(int slot) {
    std::vector<int> free_cells;
    for (int c = 0; c < kGridCols * kGridRows; ++c) {
        if (c == last_cell_) continue;
        bool used = false;
        for (int i = 0; i < static_cast<int>(targets_.size()); ++i) {
            if (i != slot && targets_[static_cast<size_t>(i)].alive && targets_[static_cast<size_t>(i)].cell == c) used = true;
        }
        if (!used) free_cells.push_back(c);
    }
    const int cell = free_cells.empty() ? 0 : free_cells[static_cast<size_t>(rng_.range_int(0, static_cast<int>(free_cells.size()) - 1))];
    const int col = cell % kGridCols;
    const int row = cell / kGridCols;
    DrillTarget& t = targets_[static_cast<size_t>(slot)];
    t = DrillTarget{};
    t.alive = true;
    t.cell = cell;
    t.size_deg = preset_.target_deg;
    t.yaw_deg = static_cast<float>(col - kGridCols / 2) * preset_.spacing_deg;
    t.pitch_deg = cfg_.center_pitch_deg + static_cast<float>(row - kGridRows / 2) * preset_.spacing_deg * 0.7f;
    t.spawn_time = time_;
    t.start_aim[0] = last_aim_[0];
    t.start_aim[1] = last_aim_[1];
    spawn_count_++;
}

void DrillSession::spawn_ladder_target(int slot) {
    DrillTarget& t = targets_[static_cast<size_t>(slot)];
    t = DrillTarget{};
    t.alive = true;
    t.size_deg = preset_.target_deg;
    const float gap = preset_.spacing_deg;
    t.pitch_deg = cfg_.center_pitch_deg + static_cast<float>(ladder_sign_) * 0.5f * gap * rng_.range(0.85f, 1.15f);
    t.yaw_deg = rng_.range(-0.5f, 0.5f) * gap * 0.6f;
    ladder_sign_ = -ladder_sign_;
    t.spawn_time = time_;
    t.start_aim[0] = last_aim_[0];
    t.start_aim[1] = last_aim_[1];
    spawn_count_++;
}

void DrillSession::rebaseline_engagements() {
    for (auto& t : targets_) {
        if (!t.alive) continue;
        t.start_aim[0] = last_aim_[0];
        t.start_aim[1] = last_aim_[1];
        t.overshoot = false;
        t.undershoot = false;
    }
}

void DrillSession::track_engagement(DrillTarget& t, const float aim[2], float aim_speed_deg_s) {
    const float ox = wrap_deg(t.yaw_deg - t.start_aim[0]);
    const float oy = t.pitch_deg - t.start_aim[1];
    const float L = std::sqrt(ox * ox + oy * oy);
    const float r = 0.5f * t.size_deg;
    if (L < r * 1.5f) return; // started on/next to the target
    const float ux = ox / L;
    const float uy = oy / L;
    const float cx = wrap_deg(aim[0] - t.start_aim[0]);
    const float cy = aim[1] - t.start_aim[1];
    const float along = cx * ux + cy * uy;
    const float px = cx - ux * along;
    const float py = cy - uy * along;
    const float perp = std::sqrt(px * px + py * py);
    if (!t.overshoot && along > L + r && perp < std::max(2.0f * r, 0.35f * L)) {
        t.overshoot = true;
    }
    if (!t.undershoot && !t.reached && !t.overshoot && along > 0.25f * L && along < L - r && aim_speed_deg_s < 15.0f) {
        t.undershoot = true;
    }
}

void DrillSession::kill_target(int idx) {
    DrillTarget& t = targets_[static_cast<size_t>(idx)];
    const float ttk = time_ - t.spawn_time;
    metrics_.kills++;
    metrics_.ttk_s.push_back(ttk);
    if (!t.reached) {
        metrics_.ttt_s.push_back(ttk); // flick-shot between sim steps: on-target and kill are simultaneous
    }
    const float ox = std::fabs(wrap_deg(t.yaw_deg - t.start_aim[0]));
    const float oy = std::fabs(t.pitch_deg - t.start_aim[1]);
    const bool horizontal = ox >= oy;
    if (t.overshoot) (horizontal ? metrics_.overshoot_h : metrics_.overshoot_v)++;
    if (t.undershoot) (horizontal ? metrics_.undershoot_h : metrics_.undershoot_v)++;

    if (cfg_.type == DrillType::StaticGrid) {
        last_cell_ = t.cell;
        spawn_grid_target(idx);
    } else if (cfg_.type == DrillType::VerticalLadder) {
        spawn_ladder_target(idx);
    }
    rebaseline_engagements();
}

void DrillSession::finish() {
    phase_ = DrillPhase::Finished;
    aim_on_target_ = false;
    summary_ = DrillSummary{};
    summary_.valid = true;
    summary_.type = cfg_.type;
    summary_.difficulty = cfg_.difficulty;
    summary_.seed = cfg_.seed;
    summary_.duration_s = time_;
    summary_.preset = preset_;
    summary_.metrics = metrics_;
    summary_.score = drill_score(cfg_.type, metrics_);
    targets_.clear();
}

void DrillSession::step(float dt, Vec3 eye, Vec3 aim_dir) {
    if (dt <= 0.0f || !active()) return;
    float aim[2] = {0.0f, 0.0f};
    aim_angles(aim_dir, aim);
    // Aim updates once per rendered frame while the drill steps at a fixed rate, so measure angular
    // speed between *distinct* aim samples (repeated samples within 50 ms keep the previous speed).
    float aim_speed = 0.0f;
    if (have_last_aim_) {
        const float dx = wrap_deg(aim[0] - last_aim_[0]);
        const float dy = aim[1] - last_aim_[1];
        const float dist = std::sqrt(dx * dx + dy * dy);
        aim_sample_age_ += dt;
        if (dist > 1e-6f) {
            last_aim_speed_ = dist / aim_sample_age_;
            aim_sample_age_ = 0.0f;
        } else if (aim_sample_age_ > 0.05f) {
            last_aim_speed_ = 0.0f;
        }
        aim_speed = last_aim_speed_;
    }

    if (phase_ == DrillPhase::Countdown) {
        countdown_ -= dt;
        last_aim_[0] = aim[0];
        last_aim_[1] = aim[1];
        have_last_aim_ = true;
        if (countdown_ <= 0.0f) {
            DrillConfig c = cfg_;
            c.countdown_s = 0.0f;
            const Vec3 eye0 = anchor_eye_;
            const float yaw0 = anchor_yaw_;
            const DrillConfig keep = cfg_;
            start(c, eye0, yaw0);
            cfg_.countdown_s = keep.countdown_s;
            last_aim_[0] = aim[0];
            last_aim_[1] = aim[1];
            have_last_aim_ = true;
            for (auto& t : targets_) {
                t.start_aim[0] = aim[0];
                t.start_aim[1] = aim[1];
            }
        }
        return;
    }

    time_ += dt;
    metrics_.elapsed_s = time_;

    if (cfg_.type == DrillType::SmoothTrack && !targets_.empty()) {
        const float A = preset_.spacing_deg;
        const float w = preset_.track_speed_deg_s / std::max(1.0f, A); // peak angular speed = A * w
        const float B = std::min(6.0f, A * 0.25f);
        DrillTarget& t = targets_[0];
        t.yaw_deg = A * std::sin(w * time_);
        t.pitch_deg = cfg_.center_pitch_deg + B * std::sin(2.0f * w * time_ + 0.7f);
    }

    int on_idx = -1;
    raycast(eye, aim_dir, 1e6f, &on_idx);
    aim_on_target_ = on_idx >= 0;
    if (aim_on_target_) {
        metrics_.on_target_s += dt;
        DrillTarget& t = targets_[static_cast<size_t>(on_idx)];
        if (!t.reached) {
            t.reached = true;
            metrics_.ttt_s.push_back(time_ - t.spawn_time);
        }
    }

    if (cfg_.type != DrillType::SmoothTrack) {
        for (auto& t : targets_) {
            if (t.alive) track_engagement(t, aim, aim_speed);
        }
    }
    for (auto& t : targets_) t.flash = std::max(0.0f, t.flash - dt);

    last_aim_[0] = aim[0];
    last_aim_[1] = aim[1];
    have_last_aim_ = true;

    if (time_ >= cfg_.duration_s) finish();
}

float DrillSession::raycast(Vec3 eye, Vec3 dir_unit, float max_dist, int* out_index, float grow) const {
    float best = max_dist;
    int best_i = -1;
    for (int i = 0; i < static_cast<int>(targets_.size()); ++i) {
        const DrillTarget& t = targets_[static_cast<size_t>(i)];
        if (!t.alive) continue;
        Vec3 c{}, h{};
        float yaw = 0.0f;
        target_world_box(t, c, h, yaw);
        h = h + Vec3{grow, grow, grow};
        float hit_t = 0.0f;
        if (ray_yaw_box_intersect(eye, dir_unit, best, c, h, yaw, hit_t)) {
            best = hit_t;
            best_i = i;
        }
    }
    if (out_index) *out_index = best_i;
    return best_i >= 0 ? best : -1.0f;
}

int DrillSession::on_shot(Vec3 eye, Vec3 dir_unit, float world_max_dist) {
    if (phase_ != DrillPhase::Running) return -1;
    metrics_.shots++;
    metrics_.pellets_fired++;
    int idx = -1;
    raycast(eye, dir_unit, world_max_dist, &idx);
    if (idx >= 0) {
        metrics_.hits++;
        metrics_.pellets_hit++;
        targets_[static_cast<size_t>(idx)].flash = 0.2f;
        if (cfg_.type != DrillType::SmoothTrack) kill_target(idx);
    }
    return idx;
}

void DrillSession::on_bolts_fired(int bolts) {
    if (phase_ != DrillPhase::Running) return;
    metrics_.shots++;
    metrics_.pellets_fired += bolts;
}

void DrillSession::on_bolt_hit(int index, bool first_of_pull) {
    if (phase_ != DrillPhase::Running || index < 0 || index >= static_cast<int>(targets_.size())) return;
    metrics_.pellets_hit++;
    if (first_of_pull) metrics_.hits++;
    targets_[static_cast<size_t>(index)].flash = 0.2f;
    if (cfg_.type != DrillType::SmoothTrack) kill_target(index);
}

int DrillSession::on_shot_pellets(Vec3 eye, const std::vector<Vec3>& dirs, const std::vector<float>& world_max_dists,
                                  std::vector<float>* out_hit_dists, std::vector<int>* out_hit_indices) {
    if (out_hit_dists)   out_hit_dists->assign(dirs.size(), -1.0f);
    if (out_hit_indices) out_hit_indices->assign(dirs.size(), -1);
    if (phase_ != DrillPhase::Running || dirs.empty()) return 0;
    metrics_.shots++;
    metrics_.pellets_fired += static_cast<int>(dirs.size());

    int pellets_hit = 0;
    std::vector<int> targets_to_kill;
    for (size_t i = 0; i < dirs.size(); ++i) {
        const float max_d = (i < world_max_dists.size()) ? world_max_dists[i] : 180.0f;
        int idx = -1;
        const float d = raycast(eye, dirs[i], max_d, &idx);
        if (idx >= 0) {
            pellets_hit++;
            metrics_.pellets_hit++;
            targets_[static_cast<size_t>(idx)].flash = 0.2f;
            if (out_hit_dists)   (*out_hit_dists)[i] = d;
            if (out_hit_indices) (*out_hit_indices)[i] = idx;
            if (cfg_.type != DrillType::SmoothTrack) {
                if (std::find(targets_to_kill.begin(), targets_to_kill.end(), idx) == targets_to_kill.end()) {
                    targets_to_kill.push_back(idx);
                }
            }
        }
    }
    if (pellets_hit > 0) metrics_.hits++;
    for (int idx : targets_to_kill) kill_target(idx);
    return pellets_hit;
}

void DrillSession::append_render_boxes(std::vector<RenderBox>& out) const {
    if (phase_ != DrillPhase::Running) return;
    for (const auto& t : targets_) {
        if (!t.alive) continue;
        RenderBox b{};
        target_world_box(t, b.center, b.half, b.yaw_rad);
        switch (cfg_.type) {
        case DrillType::SmoothTrack:
            b.color = aim_on_target_ ? Vec3{0.25f, 1.0f, 0.45f} : Vec3{0.98f, 0.30f, 0.78f};
            break;
        case DrillType::VerticalLadder:
            b.color = {0.99f, 0.80f, 0.16f};
            break;
        default:
            b.color = {0.16f, 0.86f, 0.98f};
            break;
        }
        b.emissive = 0.45f;
        const float f = std::clamp(t.flash / 0.2f, 0.0f, 1.0f);
        if (f > 0.0f) {
            b.color = b.color * (1.0f - f) + Vec3{1.0f, 1.0f, 1.0f} * f;
            b.emissive = 0.45f + 0.5f * f;
        }
        out.push_back(b);
    }
}

// ---------------------------------------------------------------------------
// CSV
// ---------------------------------------------------------------------------
static const char* kDrillCsvFixedCols =
    "timestamp,drill,difficulty,seed,duration_s,target_deg,spacing_deg,track_speed_deg_s,"
    "shots,hits,accuracy_pct,pellets_fired,pellets_hit,pellet_hit_pct,kills,mean_ttt_ms,mean_ttk_ms,overshoot_h,overshoot_v,undershoot_h,undershoot_v,"
    "on_target_pct,score,new_best";

std::string drill_csv_header(const DrillSettingsSnapshot& snap) {
    std::string h = kDrillCsvFixedCols;
    for (const auto& kv : snap) {
        h += ',';
        h += csv_escape(kv.first);
    }
    return h;
}

std::string drill_csv_row(const DrillSummary& s, const std::string& timestamp, const DrillSettingsSnapshot& snap) {
    const DrillMetrics& m = s.metrics;
    std::ostringstream o;
    o << csv_escape(timestamp) << ',' << drill_type_key(s.type) << ',' << difficulty_key(s.difficulty) << ',' << s.seed
      << ',' << fmt_f(s.duration_s, 2) << ',' << fmt_f(s.preset.target_deg, 2) << ',' << fmt_f(s.preset.spacing_deg, 2)
      << ',' << fmt_f(s.preset.track_speed_deg_s, 1) << ',' << m.shots << ',' << m.hits << ','
      << fmt_f(m.accuracy_pct(), 2) << ',' << m.pellets_fired << ',' << m.pellets_hit << ','
      << fmt_f(m.pellet_hit_pct(), 2) << ',' << m.kills << ',' << fmt_f(m.mean_ttt_ms(), 1) << ','
      << fmt_f(m.mean_ttk_ms(), 1) << ',' << m.overshoot_h << ',' << m.overshoot_v << ',' << m.undershoot_h << ','
      << m.undershoot_v << ',' << fmt_f(m.on_target_pct(), 2) << ',' << s.score << ',' << (s.new_best ? 1 : 0);
    for (const auto& kv : snap) {
        o << ',' << csv_escape(kv.second);
    }
    return o.str();
}

bool append_drill_csv(const std::string& path, const DrillSummary& s, const std::string& timestamp,
                      const DrillSettingsSnapshot& snap) {
    // Write a header for a new file, or a fresh header when the column set changed (older runs keep
    // their own header above them; load_drill_bests_csv re-reads column positions at every header).
    const std::string header = drill_csv_header(snap);
    bool need_header = true;
    {
        std::ifstream in(path, std::ios::binary);
        std::string line, last_header;
        while (in.is_open() && std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("timestamp,", 0) == 0) last_header = line;
        }
        need_header = (last_header != header);
    }
    std::ofstream out(path, std::ios::binary | std::ios::app);
    if (!out.is_open()) return false;
    if (need_header) out << header << '\n';
    out << drill_csv_row(s, timestamp, snap) << '\n';
    return out.good();
}

void load_drill_bests_csv(const std::string& path,
                          int out_best[static_cast<int>(DrillType::Count)][static_cast<int>(DrillDifficulty::Count)]) {
    for (int t = 0; t < static_cast<int>(DrillType::Count); ++t)
        for (int d = 0; d < static_cast<int>(DrillDifficulty::Count); ++d) out_best[t][d] = -1;

    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return;
    std::string line;
    int col_drill = -1, col_diff = -1, col_score = -1;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        const auto cols = split_simple(line);
        if (cols.empty()) continue;
        if (cols[0] == "timestamp") {
            col_drill = col_diff = col_score = -1;
            for (int i = 0; i < static_cast<int>(cols.size()); ++i) {
                if (cols[static_cast<size_t>(i)] == "drill") col_drill = i;
                else if (cols[static_cast<size_t>(i)] == "difficulty") col_diff = i;
                else if (cols[static_cast<size_t>(i)] == "score") col_score = i;
            }
            continue;
        }
        const int need = std::max(col_drill, std::max(col_diff, col_score));
        if (col_drill < 0 || col_diff < 0 || col_score < 0 || need >= static_cast<int>(cols.size())) continue;
        int t = -1, d = -1;
        for (int i = 0; i < static_cast<int>(DrillType::Count); ++i)
            if (cols[static_cast<size_t>(col_drill)] == drill_type_key(static_cast<DrillType>(i))) t = i;
        for (int i = 0; i < static_cast<int>(DrillDifficulty::Count); ++i)
            if (cols[static_cast<size_t>(col_diff)] == difficulty_key(static_cast<DrillDifficulty>(i))) d = i;
        if (t < 0 || d < 0) continue;
        const int score = std::atoi(cols[static_cast<size_t>(col_score)].c_str());
        out_best[t][d] = std::max(out_best[t][d], score);
    }
}

} // namespace sb
