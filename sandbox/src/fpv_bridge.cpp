#include "fpv_bridge.h"

#include "gl_loader.h"

#if defined(__ANDROID__) || defined(SB_USE_GLES3)
#  define FPV_GL3_GLES
#  define FPV_VIDEO_GL3_LOG(...) SDL_Log(__VA_ARGS__)
#endif

#define FPV_RENDER_GL3_IMPLEMENTATION
#include "fpv_render_gl3.h"
#define FPV_VIDEO_GL3_IMPLEMENTATION
#include "fpv_video_gl3.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sb {

struct FpvBridge::GlState {
    fpv_gl3       ui{};
    fpv_video_gl3 video{};
};

static void fpv_log_cb(void*, fpv_log_level level, const char* msg) {
    if (level >= FPV_LOG_WARN) {
        SDL_Log("[libfpv] %s", msg);
    }
}

FpvBridge::~FpvBridge() {
    shutdown();
}

void SDLCALL FpvBridge::sdl_audio_callback(void*, SDL_AudioStream* stream, int additional, int) {
    static thread_local std::vector<float> pcm;
    const int frames = additional / static_cast<int>(2 * sizeof(float));
    if (frames <= 0) return;
    pcm.resize(static_cast<size_t>(frames) * 2);
    fpv_audio_read(pcm.data(), static_cast<uint32_t>(frames));
    SDL_PutAudioStreamData(stream, pcm.data(), frames * 2 * static_cast<int>(sizeof(float)));
}

int FpvBridge::sdl_scancode_to_fpv_key(SDL_Scancode k) {
    if (k >= SDL_SCANCODE_A && k <= SDL_SCANCODE_Z) return 'A' + static_cast<int>(k - SDL_SCANCODE_A);
    if (k >= SDL_SCANCODE_1 && k <= SDL_SCANCODE_9) return '1' + static_cast<int>(k - SDL_SCANCODE_1);
    if (k >= SDL_SCANCODE_F1 && k <= SDL_SCANCODE_F12) return FPV_KEY_F1 + static_cast<int>(k - SDL_SCANCODE_F1);
    switch (k) {
    case SDL_SCANCODE_0:         return '0';
    case SDL_SCANCODE_TAB:       return FPV_KEY_TAB;
    case SDL_SCANCODE_RETURN:    return FPV_KEY_ENTER;
    case SDL_SCANCODE_ESCAPE:    return FPV_KEY_ESCAPE;
    case SDL_SCANCODE_SPACE:     return FPV_KEY_SPACE;
    case SDL_SCANCODE_LEFT:      return FPV_KEY_LEFT;
    case SDL_SCANCODE_RIGHT:     return FPV_KEY_RIGHT;
    case SDL_SCANCODE_UP:        return FPV_KEY_UP;
    case SDL_SCANCODE_DOWN:      return FPV_KEY_DOWN;
    case SDL_SCANCODE_PAGEUP:    return FPV_KEY_PAGE_UP;
    case SDL_SCANCODE_PAGEDOWN:  return FPV_KEY_PAGE_DOWN;
    case SDL_SCANCODE_HOME:      return FPV_KEY_HOME;
    case SDL_SCANCODE_END:       return FPV_KEY_END;
    case SDL_SCANCODE_INSERT:    return FPV_KEY_INSERT;
    case SDL_SCANCODE_DELETE:    return FPV_KEY_DELETE;
    case SDL_SCANCODE_BACKSPACE: return FPV_KEY_BACKSPACE;
    case SDL_SCANCODE_LSHIFT:    return FPV_KEY_LSHIFT;
    case SDL_SCANCODE_RSHIFT:    return FPV_KEY_RSHIFT;
    case SDL_SCANCODE_LCTRL:     return FPV_KEY_LCTRL;
    case SDL_SCANCODE_RCTRL:     return FPV_KEY_RCTRL;
    case SDL_SCANCODE_LALT:      return FPV_KEY_LALT;
    case SDL_SCANCODE_RALT:      return FPV_KEY_RALT;
    default:                     return FPV_KEY_NONE;
    }
}

bool FpvBridge::init(const MeshData& gym_mesh, Vec3 spawn_pos, const std::string& data_dir) {
    shutdown();
    spawn_pos_ = spawn_pos;

    fpv_global_config cfg{};
    fpv_global_config_defaults(&cfg);

    std::string chosen_dir = data_dir;
    if (chosen_dir.empty()) {
#if defined(__ANDROID__)
        if (const char* internal = SDL_GetAndroidInternalStoragePath(); internal && internal[0] != '\0') {
            chosen_dir = std::string(internal) + "/libfpv_data";
        } else {
            SDL_Log("[fpv] No writable Android data directory available for libfpv");
            return false;
        }
#else
        char shared_dir[1024] = {};
        if (fpv_shared_data_dir(shared_dir, sizeof(shared_dir)) == FPV_OK) {
            chosen_dir = shared_dir;
        } else {
            chosen_dir = "libfpv_data";
        }
#endif
    }

    // Match canonical sandbox space: Z-up right-handed meters (+X right, +Z up, +Y forward)
    cfg.data_dir               = chosen_dir.c_str();
    cfg.coords.right           = FPV_AXIS_POS_X;
    cfg.coords.up              = FPV_AXIS_POS_Z;
    cfg.coords.forward         = FPV_AXIS_POS_Y;
    cfg.coords.units_per_meter = 1.0f;
    cfg.timing                 = FPV_TIMING_THREAD;
    cfg.flags                  = FPV_INIT_NO_DEVICE_INPUT | FPV_INIT_VIDEO_FEED;
    cfg.log                    = fpv_log_cb;
    cfg.log_level              = FPV_LOG_WARN;
    cfg.host_name              = "portable-mods Testing Sandbox";
    cfg.host_build             = "1.0.0";
    cfg.host_url               = "https://github.com/Kabosune/portable-mods";

    const fpv_result r = fpv_global_init(&cfg);
    if (r != FPV_OK && r != FPV_ERROR_ALREADY_INITIALIZED) {
        SDL_Log("[fpv] fpv_global_init failed: %s", fpv_last_error());
        return false;
    }
    initialized_ = true;

    // Feed the exact same Testing Gym triangles into libfpv static collision
    fpv_mesh mesh{};
    mesh.positions      = gym_mesh.vertices.empty() ? nullptr : gym_mesh.vertices[0].pos;
    mesh.vertex_count   = static_cast<uint32_t>(gym_mesh.vertices.size());
    mesh.vertex_stride  = sizeof(GymVertex);
    mesh.indices        = gym_mesh.indices.data();
    mesh.triangle_count = static_cast<uint32_t>(gym_mesh.indices.size() / 3);
    mesh.material       = 0;
    if (fpv_static_surfaces_load(&mesh, 1) != FPV_OK) {
        SDL_Log("[fpv] fpv_static_surfaces_load failed: %s", fpv_last_error());
    }

    preset_names_.clear();
    const uint32_t pcount = fpv_preset_count();
    for (uint32_t i = 0; i < pcount; ++i) {
        const char* name = fpv_preset_name(i);
        if (name) preset_names_.emplace_back(name);
    }

    fpv_drone_desc desc{};
    fpv_drone_desc_defaults(&desc);
    desc.position[0]       = spawn_pos_.x;
    desc.position[1]       = spawn_pos_.y;
    desc.position[2]       = spawn_pos_.z;
    desc.pilot_position[0] = spawn_pos_.x - 6.0f;
    desc.pilot_position[1] = spawn_pos_.y - 4.0f;
    desc.pilot_position[2] = 0.0f;

    if (fpv_drone_create(&desc, &drone_) != FPV_OK) {
        SDL_Log("[fpv] fpv_drone_create failed: %s", fpv_last_error());
        return false;
    }

    const float home[3] = {spawn_pos_.x, spawn_pos_.y, spawn_pos_.z};
    fpv_gps_set_home(home);

    fpv_audio_configure(48000, 2);
    fpv_audio_set_volume(audio_muted ? 0.0f : audio_volume);
    fpv_audio_set_beep_volume(audio_muted ? 0.0f : beep_volume);

    SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 48000};
    audio_stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, sdl_audio_callback, nullptr);
    if (audio_stream_) {
        SDL_ResumeAudioStreamDevice(audio_stream_);
    } else {
        SDL_Log("[fpv] Audio device unavailable (continuing silently): %s", SDL_GetError());
    }

    std::memset(&frame_, 0, sizeof(frame_));
    frame_.struct_size = sizeof(frame_);
    fpv_drone_tick(drone_, 0.0f, &frame_);
    return true;
}

void FpvBridge::init_gl_renderers() {
    if (gl_) return;
    gl_ = new GlState{};
    gl_ready_ = fpv_gl3_init(&gl_->ui) != 0;
    video_ready_ = fpv_video_gl3_init(&gl_->video) != 0;
    if (!gl_ready_) {
        SDL_Log("[fpv] fpv_gl3_init failed");
    }
    if (!video_ready_) {
        SDL_Log("[fpv] fpv_video_gl3_init failed (falling back to plain OSD)");
    }
}

void FpvBridge::shutdown() {
    release_all_keys();
    if (audio_stream_) {
        SDL_DestroyAudioStream(audio_stream_);
        audio_stream_ = nullptr;
    }
    if (drone_) {
        fpv_drone_delete(drone_);
        drone_ = nullptr;
    }
    if (initialized_) {
        fpv_static_surfaces_clear();
        fpv_global_terminate();
        initialized_ = false;
    }
    if (gl_) {
        if (video_ready_) fpv_video_gl3_shutdown(&gl_->video);
        if (gl_ready_) fpv_gl3_shutdown(&gl_->ui);
        delete gl_;
        gl_ = nullptr;
        gl_ready_ = false;
        video_ready_ = false;
    }
}

void FpvBridge::set_spawn_pos(Vec3 pos) {
    spawn_pos_ = pos;
    if (initialized_) {
        const float home[3] = {spawn_pos_.x, spawn_pos_.y, spawn_pos_.z};
        fpv_gps_set_home(home);
    }
}

void FpvBridge::reset_drone() {
    if (!drone_) return;

    // 1. Release all held flight keys & reset gamepad RC latch switches to disarmed/idle
    release_all_keys();
    gp_rc.reset_switches();

    // 2. If host RC channels are active, immediately push disarmed + idle-throttle channels
    if (host_channels_active_) {
        float ch[FPV_CHANNEL_COUNT] = {};
        ch[0] = 0.0f;
        ch[1] = 0.0f;
        ch[2] = -1.0f; // Idle throttle
        ch[3] = 0.0f;
        ch[4] = -1.0f; // Disarmed (AUX1)
        ch[5] = ui_angle_mode ? 1.0f : -1.0f;
        ch[6] = -1.0f; // Beeper off
        ch[7] = -1.0f; // Turtle off
        ch[8] = 1.0f;  // Air mode
        ch[9] = show_osd ? -1.0f : 1.0f;
        fpv_input_set_channels(ch, FPV_CHANNEL_COUNT);
    } else {
        // In libfpv's built-in keyboard mode, disarm & clear turtle if currently latched.
        // Hold synthetic pulses >= 25 ms so libfpv's 1 kHz sim thread reliably polls m_keys.
        if ((frame_.flags & FPV_DRONE_ARMED) != 0 || frame_.channels[4] > 0.0f) {
            fpv_input_key(FPV_KEY_ENTER, 1);
            kb_enter_pulse_.trigger();
        }
        if ((frame_.flags & FPV_DRONE_TURTLE) != 0 || frame_.channels[7] > 0.0f) {
            fpv_input_key('T', 1);
            kb_turtle_pulse_.trigger();
        }
    }

    // 3. Repair props/battery/motors and teleport upright with zero linear & angular velocity
    fpv_drone_repair(drone_);
    const float pos[3] = {spawn_pos_.x, spawn_pos_.y, spawn_pos_.z};
    const float rot[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    fpv_drone_reset(drone_, pos, rot);

    for (int i = 0; i < 4; ++i) {
        prop_angles_[i] = 0.0;
    }

    // 4. Refresh presentation snapshot immediately so UI and camera reflect the launch pad pose
    frame_.struct_size = sizeof(frame_);
    fpv_drone_tick(drone_, 0.0f, &frame_);
}

void FpvBridge::set_pilot_position(Vec3 feet_pos) {
    if (!drone_) return;
    const float p[3] = {feet_pos.x, feet_pos.y, feet_pos.z};
    fpv_drone_set_pilot_position(drone_, p);
}

void FpvBridge::set_active_mode(bool fpv_active, FpvCamView view) {
    if (!initialized_) return;
    if (!fpv_active) {
        fpv_set_view(FPV_VIEW_PILOT);
    } else {
        fpv_set_view(view == FpvCamView::Fpv ? FPV_VIEW_FPV
                   : view == FpvCamView::Chase ? FPV_VIEW_CHASE
                   : FPV_VIEW_LOS);
    }
}

void FpvBridge::release_all_keys() {
    if (!initialized_) {
        held_fpv_keys_.clear();
        kb_enter_pulse_.clear();
        kb_turtle_pulse_.clear();
        return;
    }
    for (int k : held_fpv_keys_) {
        fpv_input_key(k, 0);
    }
    held_fpv_keys_.clear();
    if (kb_enter_pulse_.active) {
        fpv_input_key(FPV_KEY_ENTER, 0);
        kb_enter_pulse_.clear();
    }
    if (kb_turtle_pulse_.active) {
        fpv_input_key('T', 0);
        kb_turtle_pulse_.clear();
    }
}

void FpvBridge::handle_sdl_event(const SDL_Event& e, bool fpv_active, bool allow_new_presses) {
    if (!initialized_) return;

    // Always forward KEY_UP releases regardless of UI/mode state so libfpv never keeps a key stuck held.
    if (e.type == SDL_EVENT_KEY_UP) {
        const int k = sdl_scancode_to_fpv_key(e.key.scancode);
        if (k != FPV_KEY_NONE) {
            fpv_input_key(k, 0);
            held_fpv_keys_.erase(k);
            if (k == FPV_KEY_ENTER) kb_enter_pulse_.clear();
            if (k == 'T')           kb_turtle_pulse_.clear();
        }
        return;
    }

    const bool ov_open = fpv_overlay_is_open() != 0;
    if (!allow_new_presses || (!fpv_active && !ov_open)) return;

    switch (e.type) {
    case SDL_EVENT_KEY_DOWN: {
        const int k = sdl_scancode_to_fpv_key(e.key.scancode);
        if (k != FPV_KEY_NONE && !e.key.repeat) {
            fpv_input_key(k, 1);
            held_fpv_keys_.insert(k);
        }
        break;
    }
    case SDL_EVENT_TEXT_INPUT:
        if (ov_open) fpv_overlay_text(e.text.text);
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (ov_open) fpv_overlay_mouse_move(e.motion.x, e.motion.y);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (ov_open) {
            const int b = (e.button.button == SDL_BUTTON_LEFT) ? 0
                        : (e.button.button == SDL_BUTTON_RIGHT) ? 1 : 2;
            fpv_overlay_mouse_button(b, e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? 1 : 0);
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (ov_open) fpv_overlay_mouse_wheel(e.wheel.x, e.wheel.y);
        break;
    default:
        break;
    }
}

void FpvBridge::trigger_arm_toggle(bool has_gamepad) {
    if (!initialized_) return;
    if (use_gamepad_rc && has_gamepad) {
        gp_rc.armed = !gp_rc.armed;
    } else {
        // Use libfpv's built-in keyboard arm toggle (Enter sets m_kbThrottle = 0 / -1.0 idle cleanly)
        if (host_channels_active_) {
            fpv_input_clear_channels();
            host_channels_active_ = false;
        }
        fpv_input_key(FPV_KEY_ENTER, 1);
        kb_enter_pulse_.trigger();
    }
}

void FpvBridge::apply_host_controls(const InputFrame& in, bool fpv_active, bool has_gamepad, float dt_sec,
                                    const FpvGamepadInput* touch_rc) {
    if (!initialized_) return;

    // Hold synthetic Enter / Turtle pulses for >= 25 ms (and past the triggering frame) so
    // libfpv's 1 kHz sim thread reliably observes the key-down before key-up (0) is emitted.
    if (kb_enter_pulse_.advance(dt_sec)) {
        fpv_input_key(FPV_KEY_ENTER, 0);
    }
    if (kb_turtle_pulse_.advance(dt_sec)) {
        fpv_input_key('T', 0);
    }

    if (fpv_active && touch_rc && !has_gamepad) {
        // mods/touch-controls Mode-2 gimbals: non-centering throttle + self-centering yaw/pitch/roll,
        // momentary ARM edge toggles the shared arm switch (never desyncs from gamepad arming).
        float ch[FPV_CHANNEL_COUNT] = {};
        gp_rc.map_channels(*touch_rc, ui_angle_mode, show_osd, ch);
        fpv_input_set_channels(ch, FPV_CHANNEL_COUNT);
        host_channels_active_ = true;
    } else if (fpv_active && use_gamepad_rc && has_gamepad) {
        // Continuously inject Mode-2 gamepad channels whenever gamepad RC is enabled and connected.
        // Never clear channels when sticks return to center; center throttle maps to -1.0 idle.
        FpvGamepadInput gp{};
        gp.left_x     = in.left_stick_x;
        gp.left_y     = in.left_stick_y;
        gp.right_x    = in.look_stick_x;
        gp.right_y    = in.look_stick_y;
        gp.btn_arm    = in.gp_south;
        gp.btn_beeper = in.gp_east;
        gp.btn_turtle = in.gp_north;

        float ch[FPV_CHANNEL_COUNT] = {};
        gp_rc.map_channels(gp, ui_angle_mode, show_osd, ch);
        fpv_input_set_channels(ch, FPV_CHANNEL_COUNT);
        host_channels_active_ = true;
    } else {
        // Keyboard mode (or FPS mode): let libfpv's built-in auto-hover keyboard controller own flight
        // cleanly (Enter arm, W/S auto-hover throttle, A/D yaw, Arrow keys pitch/roll, T turtle, B beeper).
        if (host_channels_active_) {
            fpv_input_clear_channels();
            host_channels_active_ = false;
        }
    }
}

void FpvBridge::tick(float dt_sec) {
    if (!drone_) return;
    frame_.struct_size = sizeof(frame_);
    fpv_drone_tick(drone_, dt_sec, &frame_);
    for (int i = 0; i < 4; ++i) {
        prop_angles_[i] += (frame_.motors[i].rpm / 60.0) * (2.0 * kPi) * dt_sec * frame_.motors[i].spin_direction;
    }
}

void FpvBridge::render_fpv_video_and_osd(
    GLuint scene_tex, int scene_w, int scene_h, int fb_w, int fb_h, int win_w, int win_h,
    bool fpv_active, FpvCamView view) {
    if (!gl_ || !fpv_active) return;

    const bool osd_allowed = show_osd && !(frame_.flags & FPV_DRONE_OSD_DISABLED);
    if (view == FpvCamView::Fpv && video_ready_) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        fpv_video_gl3_draw(&gl_->video, &gl_->ui, &frame_, scene_tex, scene_w, scene_h, fb_w, fb_h, osd_allowed ? 1 : 0);
    } else if (view == FpvCamView::Fpv && gl_ready_ && osd_allowed) {
        fpv_gl3_render(&gl_->ui,
                       fpv_osd_draw_data(&frame_, static_cast<float>(win_w), static_cast<float>(win_h),
                                         FPV_OSD_STYLE_ANALOG),
                       fb_w, fb_h);
    }
}

void FpvBridge::render_libfpv_overlay(float dt_sec, int fb_w, int fb_h, int win_w, int win_h, float ui_scale) {
    if (!gl_ || !gl_ready_ || !initialized_) return;
    fpv_overlay_set_display(static_cast<float>(win_w), static_cast<float>(win_h), ui_scale > 0.0f ? ui_scale : 1.0f);
    fpv_gl3_render(&gl_->ui, fpv_overlay_render(dt_sec), fb_w, fb_h);
}

bool FpvBridge::overlay_is_open() const {
    return initialized_ && fpv_overlay_is_open() != 0;
}

bool FpvBridge::overlay_wants_input() const {
    return initialized_ && fpv_overlay_wants_input() != 0;
}

void FpvBridge::set_overlay_open(bool open) {
    if (!initialized_) return;
    if (open) release_all_keys();
    fpv_overlay_set_open(open ? 1 : 0);
}

void FpvBridge::set_audio_volume(float vol) {
    audio_volume = std::clamp(vol, 0.0f, 2.0f);
    if (initialized_) fpv_audio_set_volume(audio_muted ? 0.0f : audio_volume);
}

void FpvBridge::set_beep_volume(float vol) {
    beep_volume = std::clamp(vol, 0.0f, 2.0f);
    if (initialized_) fpv_audio_set_beep_volume(audio_muted ? 0.0f : beep_volume);
}

void FpvBridge::set_muted(bool muted) {
    audio_muted = muted;
    if (initialized_) {
        fpv_audio_set_volume(audio_muted ? 0.0f : audio_volume);
        fpv_audio_set_beep_volume(audio_muted ? 0.0f : beep_volume);
    }
}

void FpvBridge::set_audio_paused(bool paused) {
    if (!audio_stream_) return;
    if (paused) {
        SDL_PauseAudioStreamDevice(audio_stream_);
    } else {
        SDL_ResumeAudioStreamDevice(audio_stream_);
    }
}

void FpvBridge::apply_rates_scale(float scale, bool save_to_eeprom) {
    rates_scale = std::clamp(scale, 0.25f, 2.0f);
    if (!initialized_) return;

    // Detect active Betaflight rates_type so ACTUAL rates (default: rc_rate=7 -> 70 deg/s, srate=67 -> 670 deg/s)
    // are scaled accurately without 10x overscaling, and only persist to EEPROM when explicitly requested.
    bool is_actual = true;
    char* query_out = nullptr;
    if (fpv_cli_exec("get rates_type\n", &query_out) == FPV_OK && query_out) {
        if (std::strstr(query_out, "BETAFLIGHT") != nullptr) {
            is_actual = false;
        }
    }
    if (query_out) fpv_free(query_out);

    char cmd[320];
    if (is_actual) {
        const int rc_rate = std::clamp(static_cast<int>(std::lround(7.0f  * rates_scale)), 1, 25);
        const int srate   = std::clamp(static_cast<int>(std::lround(67.0f * rates_scale)), 20, 120);
        std::snprintf(cmd, sizeof(cmd),
                      "set roll_rc_rate = %d\nset pitch_rc_rate = %d\nset yaw_rc_rate = %d\n"
                      "set roll_srate = %d\nset pitch_srate = %d\nset yaw_srate = %d\n%s",
                      rc_rate, rc_rate, rc_rate, srate, srate, srate,
                      save_to_eeprom ? "save\n" : "");
    } else {
        const int rc_rate = std::clamp(static_cast<int>(std::lround(100.0f * rates_scale)), 30, 200);
        const int srate   = std::clamp(static_cast<int>(std::lround(70.0f  * rates_scale)), 20, 90);
        std::snprintf(cmd, sizeof(cmd),
                      "set roll_rc_rate = %d\nset pitch_rc_rate = %d\nset yaw_rc_rate = %d\n"
                      "set roll_srate = %d\nset pitch_srate = %d\nset yaw_srate = %d\n%s",
                      rc_rate, rc_rate, rc_rate, srate, srate, srate,
                      save_to_eeprom ? "save\n" : "");
    }

    char* out = nullptr;
    const fpv_result r = fpv_cli_exec(cmd, &out);
    if (r == FPV_OK) {
        last_cli_status = save_to_eeprom
            ? "Rates applied & saved to EEPROM"
            : "Rates applied (session only)";
    } else {
        last_cli_status = std::string("CLI: ") + fpv_result_string(r);
    }
    if (out) fpv_free(out);
}

void FpvBridge::select_preset(int index) {
    if (!drone_ || index < 0 || index >= static_cast<int>(preset_names_.size())) return;
    if (fpv_drone_set_preset(drone_, preset_names_[index].c_str()) == FPV_OK) {
        current_preset_idx_ = index;
    }
}

DroneRenderParams FpvBridge::drone_render_params(bool visible) const {
    DroneRenderParams p{};
    p.visible = visible && (drone_ != nullptr);
    p.position = {frame_.position[0], frame_.position[1], frame_.position[2]};
    for (int i = 0; i < 4; ++i) {
        p.rotation_quat[i]  = frame_.rotation[i];
        p.motor_pos[i]      = {frame_.motors[i].position[0], frame_.motors[i].position[1], frame_.motors[i].position[2]};
        p.prop_angle_rad[i] = static_cast<float>(prop_angles_[i]);
        p.prop_broken[i]    = (frame_.motors[i].flags & FPV_MOTOR_PROP_BROKEN) != 0;
    }
    return p;
}

Mat4 FpvBridge::active_view_matrix(FpvCamView view, Vec3& out_eye, float& out_fovy, float& out_near) const {
    const fpv_camera& c = (view == FpvCamView::Fpv)   ? frame_.camera
                        : (view == FpvCamView::Chase) ? frame_.chase_camera
                                                      : frame_.los_camera;
    out_eye  = {c.position[0], c.position[1], c.position[2]};
    out_fovy = c.fov_y_degrees > 10.0f ? c.fov_y_degrees : 95.0f;
    out_near = std::max(0.02f, c.near_plane);

    Vec3 r{c.right[0],   c.right[1],   c.right[2]};
    Vec3 u{c.up[0],      c.up[1],      c.up[2]};
    Vec3 f{c.forward[0], c.forward[1], c.forward[2]};

    // Smooth relative camera tilt offset (0 deg = preset native uptilt, zero discontinuity)
    if (view == FpvCamView::Fpv && std::fabs(camera_tilt_offset_deg) > 0.01f) {
        const float tilt_rad = camera_tilt_offset_deg * kDegToRad;
        const float ct = std::cos(tilt_rad);
        const float st = std::sin(tilt_rad);
        const Vec3 nf = normalize(f * ct + u * st);
        const Vec3 nu = normalize(cross(r, nf));
        f = nf;
        u = nu;
    }

    return mat4_view_from_basis(out_eye, r, u, f);
}

} // namespace sb
