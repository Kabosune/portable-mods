#include "apex_course.h"

#include <algorithm>
#include <cmath>

namespace sb {

void ApexCourse::init(const ApexPlaygroundLayout& layout) {
    checkpoints_      = layout.course_checkpoints;
    grapple_anchors_  = layout.grapple_anchor_markers;
    playground_spawn_ = layout.main_spawn;
    course_spawn_     = layout.zone5_course_spawn;

    total_checkpoints = checkpoints_.size() > 1
                            ? static_cast<int>(checkpoints_.size()) - 1
                            : 0;
    best_time_sec     = 0.0f;
    best_stim_sec     = 0.0f;
    best_split_times_sec.clear();
    clear_bookmark();
    anim_time_sec_    = 0.0f;
    reset_run();
}

void ApexCourse::reset_run() {
    active              = false;
    finished            = false;
    current_checkpoint  = 0;
    run_time_sec        = 0.0f;
    peak_run_speed_mps  = 0.0f;
    air_time_sec        = 0.0f;
    ground_time_sec     = 0.0f;
    just_hit_checkpoint = false;
    just_finished       = false;
    stim_run            = false;
    split_times_sec.assign(static_cast<size_t>(std::max(0, total_checkpoints)), 0.0f);
}

bool ApexCourse::is_inside_checkpoint(const ApexCourseCheckpoint& cp, Vec3 feet) {
    const float dx = feet.x - cp.center.x;
    const float dy = feet.y - cp.center.y;
    const float r  = std::max(0.5f, cp.trigger_radius);
    if (dx * dx + dy * dy > r * r) {
        return false;
    }
    const float min_z = cp.center.z - 0.75f;
    const float max_z = cp.center.z + std::max(1.5f, cp.trigger_half_z * 2.0f);
    return feet.z >= min_z && feet.z <= max_z;
}

void ApexCourse::start_or_update(float dt, Vec3 player_feet_pos, float horiz_speed_mps, bool grounded, bool stim) {
    just_hit_checkpoint = false;
    just_finished       = false;

    const float safe_dt = (std::isfinite(dt) && dt > 0.0f) ? std::min(dt, 0.25f) : 0.0f;
    const float safe_spd = (std::isfinite(horiz_speed_mps) && horiz_speed_mps > 0.0f) ? horiz_speed_mps : 0.0f;
    anim_time_sec_ += safe_dt;

    if (total_checkpoints <= 0 || checkpoints_.size() < 2) {
        return;
    }

    if (!active) {
        // Crossing the Start Gate (index 0) begins (or restarts) a timed run cleanly.
        if (is_inside_checkpoint(checkpoints_[0], player_feet_pos)) {
            reset_run();
            active              = true;
            current_checkpoint  = 1;
            peak_run_speed_mps  = safe_spd;
            just_hit_checkpoint = true;
            stim_run            = stim;
        }
        return;
    }

    // Active run timing & telemetry
    run_time_sec += safe_dt;
    stim_run |= stim;
    if (safe_spd > peak_run_speed_mps) {
        peak_run_speed_mps = safe_spd;
    }
    if (grounded) {
        ground_time_sec += safe_dt;
    } else {
        air_time_sec += safe_dt;
    }

    // Check current target gate
    if (current_checkpoint >= 1 && current_checkpoint < static_cast<int>(checkpoints_.size())) {
        const ApexCourseCheckpoint& target = checkpoints_[static_cast<size_t>(current_checkpoint)];
        if (is_inside_checkpoint(target, player_feet_pos)) {
            const size_t split_idx = static_cast<size_t>(current_checkpoint - 1);
            if (split_idx < split_times_sec.size()) {
                split_times_sec[split_idx] = run_time_sec;
            }
            just_hit_checkpoint = true;

            if (current_checkpoint >= total_checkpoints) {
                active        = false;
                finished      = true;
                just_finished = true;
                if (stim_run) {
                    if (best_stim_sec <= 0.0f || run_time_sec < best_stim_sec) best_stim_sec = run_time_sec;
                } else if (best_time_sec <= 0.0f || run_time_sec < best_time_sec) {
                    best_time_sec        = run_time_sec;
                    best_split_times_sec = split_times_sec;
                }
            } else {
                ++current_checkpoint;
            }
        }
    }
}

void ApexCourse::set_bookmark(Vec3 pos, float yaw_rad, float pitch_rad) {
    if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) {
        return;
    }
    has_bookmark_   = true;
    bookmark_pos_   = pos;
    bookmark_yaw_   = std::isfinite(yaw_rad) ? yaw_rad : 0.0f;
    bookmark_pitch_ = std::isfinite(pitch_rad) ? pitch_rad : 0.0f;
}

void ApexCourse::clear_bookmark() {
    has_bookmark_   = false;
    bookmark_pos_   = {};
    bookmark_yaw_   = 0.0f;
    bookmark_pitch_ = 0.0f;
}

void ApexCourse::get_reset_transform(Vec3& out_pos, float& out_yaw, float& out_pitch) const {
    if (has_bookmark_) {
        out_pos   = bookmark_pos_;
        out_yaw   = bookmark_yaw_;
        out_pitch = bookmark_pitch_;
        return;
    }

    if (active && !checkpoints_.empty()) {
        // Place the player cleanly at the last cleared checkpoint (or course start deck for stage 1)
        const int cleared_idx = std::clamp(current_checkpoint - 1, 0, static_cast<int>(checkpoints_.size()) - 1);
        if (cleared_idx == 0) {
            out_pos   = course_spawn_.position;
            out_yaw   = course_spawn_.yaw_rad;
            out_pitch = course_spawn_.pitch_rad;
            return;
        }
        const ApexCourseCheckpoint& cp = checkpoints_[static_cast<size_t>(cleared_idx)];
        out_pos   = {cp.center.x, cp.center.y, cp.center.z + 0.05f};
        out_yaw   = cp.yaw_rad;
        out_pitch = -0.02f;
        return;
    }

    out_pos   = playground_spawn_.position;
    out_yaw   = playground_spawn_.yaw_rad;
    out_pitch = playground_spawn_.pitch_rad;
}

const ApexCourseCheckpoint* ApexCourse::active_target_checkpoint() const {
    if (checkpoints_.empty()) {
        return nullptr;
    }
    if (!active) {
        return &checkpoints_[0];
    }
    if (current_checkpoint >= 0 && current_checkpoint < static_cast<int>(checkpoints_.size())) {
        return &checkpoints_[static_cast<size_t>(current_checkpoint)];
    }
    return nullptr;
}

const char* ApexCourse::current_stage_name() const {
    if (finished) {
        return "Course Complete";
    }
    const ApexCourseCheckpoint* cp = active_target_checkpoint();
    return (cp && cp->name) ? cp->name : "Apex Playground";
}

void ApexCourse::append_render_boxes(std::vector<RenderBox>& out_boxes, const Vec3* viewer_pos) const {
    const float pulse = 0.5f + 0.5f * std::sin(anim_time_sec_ * 4.5f);

    // 1. Course Checkpoint Arches & Active Target Beacon
    const int n = static_cast<int>(checkpoints_.size());
    for (int i = 0; i < n; ++i) {
        const ApexCourseCheckpoint& cp = checkpoints_[static_cast<size_t>(i)];
        const bool is_start  = (i == 0);
        const bool is_finish = (i == n - 1 && n > 1);
        const bool is_target = (active && i == current_checkpoint) || (!active && !finished && is_start);
        const bool is_done   = (finished) || (active && i < current_checkpoint);

        Vec3  color{0.32f, 0.62f, 0.80f};
        float emis = 0.25f;
        if (is_target) {
            color = is_start ? Vec3{0.18f, 0.96f, 0.72f}
                             : (is_finish ? Vec3{0.35f, 1.00f, 0.32f} : Vec3{1.00f, 0.78f, 0.14f});
            emis  = 0.70f + 0.28f * pulse;
        } else if (is_done) {
            color = {0.22f, 0.82f, 0.40f};
            emis  = 0.35f;
        } else if (is_finish) {
            color = {0.26f, 0.90f, 0.42f};
            emis  = 0.50f;
        }

        const float cs = std::cos(cp.yaw_rad);
        const float sn = std::sin(cp.yaw_rad);
        auto local_to_world = [&](float lx, float ly, float lz) -> Vec3 {
            return {
                cp.center.x + lx * cs - ly * sn,
                cp.center.y + lx * sn + ly * cs,
                cp.center.z + lz,
            };
        };

        const float post_t = is_finish ? 0.26f : 0.20f;
        const float half_w = cp.gate_width * 0.5f + post_t;
        const float h      = cp.gate_height;

        // Left & right gate pillars
        out_boxes.push_back({local_to_world(-half_w, 0.0f, h * 0.5f), {post_t, post_t, h * 0.5f}, cp.yaw_rad, color, emis});
        out_boxes.push_back({local_to_world( half_w, 0.0f, h * 0.5f), {post_t, post_t, h * 0.5f}, cp.yaw_rad, color, emis});

        // Top crossbar (segmented alternating gold/lime finish banner for the Finish Gate!)
        if (is_finish) {
            const int segs = 6;
            const float total_w = (half_w + post_t) * 2.0f;
            const float seg_w   = total_w / static_cast<float>(segs);
            for (int s = 0; s < segs; ++s) {
                const float lx = -total_w * 0.5f + (static_cast<float>(s) + 0.5f) * seg_w;
                const Vec3 seg_col = (s % 2 == 0) ? Vec3{0.26f, 0.96f, 0.40f} : Vec3{1.00f, 0.86f, 0.18f};
                out_boxes.push_back({local_to_world(lx, 0.0f, h + post_t),
                                     {seg_w * 0.48f, post_t, post_t * 1.15f},
                                     cp.yaw_rad, seg_col, std::max(emis, 0.65f)});
            }
        } else {
            out_boxes.push_back({local_to_world(0.0f, 0.0f, h + post_t),
                                 {half_w + post_t, post_t, post_t},
                                 cp.yaw_rad, color, emis});
        }

        // Low glowing threshold strip along the floor/deck
        out_boxes.push_back({local_to_world(0.0f, 0.0f, 0.04f),
                             {half_w - post_t, 0.14f, 0.04f},
                             cp.yaw_rad, color, emis * 0.85f});

        // Active target highlight beacon floating above the next gate
        if (is_target) {
            const float bob = 0.35f * std::sin(anim_time_sec_ * 3.2f);
            const float beacon_yaw = cp.yaw_rad + anim_time_sec_ * 1.8f;
            out_boxes.push_back({local_to_world(0.0f, 0.0f, h + 1.35f + bob),
                                 {0.42f, 0.42f, 0.42f},
                                 beacon_yaw, color, 0.95f});
            out_boxes.push_back({local_to_world(0.0f, 0.0f, h + 2.35f + bob),
                                 {0.18f, 0.18f, 0.55f},
                                 -beacon_yaw, Vec3{1.0f, 0.96f, 0.65f}, 0.92f});
        }
    }

    // 2. Grapple Anchor Accent Markers (crisp cyan/teal rotating rings/diamonds)
    const Vec3 grapple_col{0.16f, 0.92f, 1.00f};
    const float ring_yaw = anim_time_sec_ * 0.9f;
    const float ring_emis = 0.68f + 0.22f * pulse;
    for (const Vec3& a : grapple_anchors_) {
        // Horizontal cross-ring highlight around each prime grapple anchor
        out_boxes.push_back({a, {0.55f, 0.07f, 0.07f}, ring_yaw, grapple_col, ring_emis});
        out_boxes.push_back({a, {0.07f, 0.55f, 0.07f}, ring_yaw, grapple_col, ring_emis});
        out_boxes.push_back({a, {0.14f, 0.14f, 0.14f}, ring_yaw + kPi * 0.25f, Vec3{0.85f, 1.0f, 1.0f}, 0.90f});
    }

    // 3. Practice Bookmark Indicator (bright violet ground frame + vertical pin when viewed from afar)
    if (has_bookmark_) {
        const Vec3 bm_col{0.76f, 0.34f, 1.00f};
        const float bm_yaw = bookmark_yaw_;
        out_boxes.push_back({{bookmark_pos_.x, bookmark_pos_.y, bookmark_pos_.z + 0.04f},
                             {0.55f, 0.55f, 0.04f}, bm_yaw, bm_col, 0.78f});
        bool hide_pin = false;
        if (viewer_pos) {
            const float dx = viewer_pos->x - bookmark_pos_.x;
            const float dy = viewer_pos->y - bookmark_pos_.y;
            hide_pin = (dx * dx + dy * dy) < (1.6f * 1.6f);
        }
        if (!hide_pin) {
            out_boxes.push_back({{bookmark_pos_.x, bookmark_pos_.y, bookmark_pos_.z + 0.95f},
                                 {0.06f, 0.06f, 0.90f}, bm_yaw + anim_time_sec_ * 1.4f, bm_col, 0.88f});
        }
    }
}

} // namespace sb
