#pragma once

// Headless Apex Obstacle Course timer, checkpoint tracker, practice bookmark
// quick-reset, and RenderBox visual generator (zero SDL/ImGui/OpenGL deps).

#include "gym_map.h"
#include "math_types.h"
#include "range_common.h"

#include <vector>

namespace sb {

class ApexCourse {
public:
    // Live run state (readable directly by HUD, audio cues, and headless tests)
    bool  active              = false;
    bool  finished            = false;
    int   current_checkpoint  = 0;     // Next checkpoint index to reach (0 = Start, 1..N = active target)
    int   total_checkpoints   = 0;     // Number of stages after Start Gate (checkpoints_.size() - 1)
    float run_time_sec        = 0.0f;
    float best_time_sec       = 0.0f;  // 0.0f until first completed run
    float best_stim_sec       = 0.0f;  // the same for runs with Stim, which never count as best_time_sec
    bool  stim_run            = false; // Stim was working at some point of this run
    float peak_run_speed_mps  = 0.0f;
    float air_time_sec        = 0.0f;
    float ground_time_sec     = 0.0f;
    bool  just_hit_checkpoint = false; // Single-tick edge flag for audio/HUD chime
    bool  just_finished       = false; // Single-tick edge flag when crossing Finish Gate

    // Cumulative split time (seconds from run start) for each cleared stage 1..total_checkpoints
    std::vector<float> split_times_sec;
    std::vector<float> best_split_times_sec;

    // Bind course geometry, spawns, checkpoints, and grapple anchor markers from GymMap::apex_playground.
    void init(const ApexPlaygroundLayout& layout);

    // Clear active run state while preserving personal best (best_time_sec) and custom bookmark.
    void reset_run();

    // Advance course timer and check checkpoint / start / finish gate crossings.
    void start_or_update(float dt, Vec3 player_feet_pos, float horiz_speed_mps, bool grounded, bool stim = false);

    // Practice Quick-Reset & Custom Bookmark
    void set_bookmark(Vec3 pos, float yaw_rad, float pitch_rad);
    bool has_bookmark() const { return has_bookmark_; }
    void clear_bookmark();

    // Priority: custom bookmark -> current course checkpoint (if active) -> Apex Playground main spawn.
    void get_reset_transform(Vec3& out_pos, float& out_yaw, float& out_pitch) const;

    // Emit dynamic RenderBox arches, active target beacon, finish pillars, grapple markers & bookmark pin.
    void append_render_boxes(std::vector<RenderBox>& out_boxes, const Vec3* viewer_pos = nullptr) const;

    // Read-only helpers for HUD & automated tests
    const std::vector<ApexCourseCheckpoint>& checkpoints() const { return checkpoints_; }
    const ApexCourseCheckpoint* active_target_checkpoint() const;
    const char* current_stage_name() const;
    Vec3  bookmark_pos() const { return bookmark_pos_; }
    float bookmark_yaw() const { return bookmark_yaw_; }
    float bookmark_pitch() const { return bookmark_pitch_; }

private:
    static bool is_inside_checkpoint(const ApexCourseCheckpoint& cp, Vec3 player_feet_pos);

    std::vector<ApexCourseCheckpoint> checkpoints_;
    std::vector<Vec3>                 grapple_anchors_;
    TeleportPoint                     playground_spawn_{"Apex Playground", {-48.0f, 110.0f, 0.05f}, 0.0f, -0.02f};
    TeleportPoint                     course_spawn_{"Zone 5: Apex Course Start", {61.0f, 111.0f, 5.70f}, 0.0f, -0.06f};

    bool  has_bookmark_   = false;
    Vec3  bookmark_pos_{};
    float bookmark_yaw_   = 0.0f;
    float bookmark_pitch_ = 0.0f;

    float anim_time_sec_  = 0.0f;
};

} // namespace sb
