#pragma once

#ifndef SB_WITH_FPV
#  define SB_WITH_FPV 1
#endif

#include "control_helpers.h"
#include "gym_map.h"
#include "input_manager.h"
#include "math_types.h"
#include "renderer.h"
#if SB_WITH_FPV
#  include "libfpv.h"
#endif

#include <SDL3/SDL.h>
#include <set>
#include <string>
#include <vector>

namespace sb {

enum class FpvCamView {
    Fpv = 0,
    Chase = 1,
    Los = 2
};

#if SB_WITH_FPV

class FpvBridge {
public:
    FpvBridge() = default;
    ~FpvBridge();

    bool init(const MeshData& gym_mesh, Vec3 spawn_pos, const std::string& data_dir);
    void init_gl_renderers();
    void shutdown();

    bool is_ready() const { return initialized_ && drone_ != nullptr; }

    void reset_drone();
    void set_spawn_pos(Vec3 pos);
    Vec3 spawn_pos() const { return spawn_pos_; }
    void set_pilot_position(Vec3 feet_pos);
    void set_active_mode(bool fpv_active, FpvCamView view);

    // Input forwarding into libfpv (always releases held keys on KEY_UP to prevent stuck keys)
    void handle_sdl_event(const SDL_Event& e, bool fpv_active, bool allow_new_presses);
    void release_all_keys();
    // touch_rc: optional Mode-2 gimbals from mods/touch-controls (used when no physical gamepad drives RC)
    void apply_host_controls(const InputFrame& in, bool fpv_active, bool has_gamepad, float dt_sec,
                             const FpvGamepadInput* touch_rc = nullptr);

    // Toggle arm cleanly in either gamepad RC mode or libfpv keyboard mode (synthetic Enter pulse)
    void trigger_arm_toggle(bool has_gamepad);

    // Per-frame tick & presentation
    void tick(float dt_sec);
    void render_fpv_video_and_osd(GLuint scene_tex, int scene_w, int scene_h, int fb_w, int fb_h, int win_w, int win_h, bool fpv_active, FpvCamView view);
    void render_libfpv_overlay(float dt_sec, int fb_w, int fb_h, int win_w, int win_h, float ui_scale);

    bool overlay_is_open() const;
    bool overlay_wants_input() const;
    void set_overlay_open(bool open);

    // Camera / audio / Betaflight CLI controls exposed to the Tuning Panel
    void set_audio_volume(float vol);
    void set_beep_volume(float vol);
    void set_muted(bool muted);
    void set_audio_paused(bool paused);
    void apply_rates_scale(float rate_scale, bool save_to_eeprom = false);
    void select_preset(int index);

    const fpv_frame&          frame() const { return frame_; }
    const std::vector<std::string>& preset_names() const { return preset_names_; }
    int                       current_preset_index() const { return current_preset_idx_; }
    DroneRenderParams         drone_render_params(bool visible) const;
    Mat4                      active_view_matrix(FpvCamView view, Vec3& out_eye, float& out_fovy, float& out_near) const;

    // Public UI-adjustable settings
    FpvGamepadRcMapper gp_rc{};
    bool               ui_angle_mode          = true;
    bool               show_osd               = true;
    float              camera_tilt_offset_deg = 0.0f; // Extra tilt offset (-25..+35 deg) on top of preset uptilt
    float              rates_scale            = 1.0f;
    float              audio_volume           = 0.65f;
    float              beep_volume            = 0.50f;
    bool               audio_muted            = false;
    bool               use_gamepad_rc         = true;
    std::string        last_cli_status;

private:
    static void SDLCALL sdl_audio_callback(void* userdata, SDL_AudioStream* stream, int additional, int total);
    static int  sdl_scancode_to_fpv_key(SDL_Scancode sc);

    bool             initialized_             = false;
    bool             gl_ready_                = false;
    bool             video_ready_             = false;
    bool             host_channels_active_     = false;
    KeyPulseTimer    kb_enter_pulse_{};
    KeyPulseTimer    kb_turtle_pulse_{};
    fpv_drone*       drone_                   = nullptr;
    fpv_frame        frame_{};
    Vec3             spawn_pos_{38.0f, -6.0f, 0.14f};
    double           prop_angles_[4]          = {0, 0, 0, 0};
    SDL_AudioStream* audio_stream_            = nullptr;
    std::set<int>    held_fpv_keys_;

    std::vector<std::string> preset_names_;
    int                      current_preset_idx_ = 0;

    struct GlState;
    GlState* gl_ = nullptr;
};

#else // !SB_WITH_FPV

// Compile-time no-op stub when SANDBOX_WITH_FPV=OFF (e.g. Emscripten web build).
class FpvBridge {
public:
    FpvBridge() = default;
    ~FpvBridge() = default;

    bool init(const MeshData&, Vec3, const std::string&) { return false; }
    void init_gl_renderers() {}
    void shutdown() {}

    bool is_ready() const { return false; }

    void reset_drone() {}
    void set_spawn_pos(Vec3 pos) { spawn_pos_ = pos; }
    Vec3 spawn_pos() const { return spawn_pos_; }
    void set_pilot_position(Vec3) {}
    void set_active_mode(bool, FpvCamView) {}

    void handle_sdl_event(const SDL_Event&, bool, bool) {}
    void release_all_keys() {}
    void apply_host_controls(const InputFrame&, bool, bool, float, const FpvGamepadInput* = nullptr) {}
    void trigger_arm_toggle(bool) {}

    void tick(float) {}
    void render_fpv_video_and_osd(GLuint, int, int, int, int, int, int, bool, FpvCamView) {}
    void render_libfpv_overlay(float, int, int, int, int, float) {}

    bool overlay_is_open() const { return false; }
    bool overlay_wants_input() const { return false; }
    void set_overlay_open(bool) {}

    void set_audio_volume(float vol) { audio_volume = vol; }
    void set_beep_volume(float vol) { beep_volume = vol; }
    void set_muted(bool muted) { audio_muted = muted; }
    void set_audio_paused(bool) {}
    void apply_rates_scale(float, bool = false) {}
    void select_preset(int) {}

    const std::vector<std::string>& preset_names() const { return preset_names_; }
    int current_preset_index() const { return 0; }
    DroneRenderParams drone_render_params(bool) const { return {}; }
    Mat4 active_view_matrix(FpvCamView, Vec3&, float&, float&) const { return mat4_identity(); }

    FpvGamepadRcMapper gp_rc{};
    bool               ui_angle_mode          = true;
    bool               show_osd               = true;
    float              camera_tilt_offset_deg = 0.0f;
    float              rates_scale            = 1.0f;
    float              audio_volume           = 0.65f;
    float              beep_volume            = 0.50f;
    bool               audio_muted            = false;
    bool               use_gamepad_rc         = true;
    std::string        last_cli_status;

private:
    Vec3                     spawn_pos_{38.0f, -6.0f, 0.14f};
    std::vector<std::string> preset_names_;
};

#endif // SB_WITH_FPV

} // namespace sb
