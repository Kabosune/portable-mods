#include "sandbox_app.h"
#include "ascii_glyphs.h"

#if defined(__EMSCRIPTEN__)
#  include <emscripten/emscripten.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>

namespace sb {

void SDLCALL SandboxApp::weapon_audio_callback(void* userdata, SDL_AudioStream* stream, int additional, int) {
    auto* app = static_cast<SandboxApp*>(userdata);
    if (!app || !stream) return;
    static thread_local std::vector<float> pcm;
    const int frames = additional / static_cast<int>(WeaponAudioSynth::kChannels * sizeof(float));
    if (frames <= 0) return;
    pcm.resize(static_cast<size_t>(frames) * WeaponAudioSynth::kChannels);
    app->weapon_audio.render_stereo(pcm.data(), frames);
    app->web.audio.mix(pcm.data(), frames, WeaponAudioSynth::kSampleRate);
    app->rope.fx.sound.mix(pcm.data(), frames, WeaponAudioSynth::kSampleRate);
    app->gear.fx.sound.mix(pcm.data(), frames, WeaponAudioSynth::kSampleRate);
    app->movement.audio.mix(pcm.data(), frames, WeaponAudioSynth::kSampleRate);
    SDL_PutAudioStreamData(stream, pcm.data(), frames * WeaponAudioSynth::kChannels * static_cast<int>(sizeof(float)));
}

bool SandboxApp::init(const std::string& fpv_data_dir) {
    gym = GymMap::build();
    input.init();

    // Aiming Range strafe dummies (one per 10/25/50 m row by default) + drill CSV (same writable data dir as sandbox_settings.ini)
    dummies.rebuild();
    discs.reset();
    select_weapon(current_weapon);
    if (!data_dir.empty()) {
        const char back = data_dir.back();
        const std::string sep = (back == '/' || back == '\\') ? "" : "/";
        drill_csv_path   = data_dir + sep + "aim_drills.csv";
        adv_history_path = data_dir + sep + "aim_trainer_history.json";
        adv_csv_path     = data_dir + sep + "aim_trainer_runs.csv";
    }
    load_drill_bests_csv(drill_csv_path, drill_best);
    if (adv_trainer.load_history_json(adv_history_path)) {
        adv_trainer.last_io_status = "Loaded history from " + adv_history_path;
    }
    update_range_lane_visibility();

    // Initialize quake-movement, Pathfinder grapple, Apex traversal & Apex course
    gr_params = movement_grapple_defaults(gr_preset);
    gr_state_init(&gr_state, &gr_params);
    apex_traversal_cfg = ApexTraversalConfig{};
    apex_traversal_cfg.enabled = false;
    apex_traversal.reset();
    apex_course.init(gym.apex_playground);
    apply_tuning();
    set_qm_preset(kSandboxDefaultQmPreset);

    // Initialize weighty-aim with sandbox right-stick deadzone defaults (0.03 inner, 0.98 outer)
    wa_player_init(&wa_player);
    apply_sandbox_wa_defaults(wa_player.stick_cfg);
    apply_sandbox_gyro_defaults(wa_player.gyro_cfg);

    // Initialize free-aim (start on Weighty preset so dynamic reticle & weapon spring are live immediately)
    fa_profile_bank_init(&fa_bank);
    fa_profile_apply_preset(&fa_bank, FA_PRESET_WEIGHTY);
    fa_reset_state(&fa_state);
    fa_out = {};
    fa_out.show_reticle = fa_bank.cfg.reticle.show_hip;
    auto_fill_adv_settings_tag();
    range_disc_items.reserve(kMaxActiveDiscs + kMaxDiscBursts);
    range_boxes.reserve(256);

    // Initialize Jolt Physics world from unified gym mesh
    const TeleportPoint spawn = GymMap::get_teleport(TeleportId::HubSpawn);
    if (!physics.init(gym.static_mesh, spawn.position, gym.gear_town_index, gym.gear_course_index)) {
        return false;
    }
    teleport(TeleportId::HubSpawn);

    // Open procedural weapon & hit-confirm SDL3 audio stream (coexists safely with libfpv's stream)
    SDL_AudioSpec weapon_spec{SDL_AUDIO_F32, WeaponAudioSynth::kChannels, WeaponAudioSynth::kSampleRate};
    weapon_audio_stream = SDL_OpenAudioDeviceStream(
        SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &weapon_spec, weapon_audio_callback, this);
    if (weapon_audio_stream) {
        SDL_ResumeAudioStreamDevice(weapon_audio_stream);
    } else {
        SDL_Log("[sandbox] Weapon audio device unavailable (continuing silently): %s", SDL_GetError());
    }

#if SB_WITH_FPV
    // Initialize libfpv with exact same gym mesh
    if (!fpv.init(gym.static_mesh, gym.drone_spawn, fpv_data_dir)) {
        SDL_Log("[sandbox] Warning: libfpv failed to initialize; FPV mode will be unavailable");
    }
    fpv.set_pilot_position(player_char.feet_pos);
    fpv.set_active_mode(false, fpv_cam_view);
#else
    (void)fpv_data_dir;
#endif
    return true;
}

bool SandboxApp::init_headless() {
    gym = GymMap::build();
    input.gamepads_disabled = true;

    dummies.rebuild();
    discs.reset();
    select_weapon(current_weapon);
    update_range_lane_visibility();

    // Initialize quake-movement, Pathfinder grapple, Apex traversal & Apex course
    gr_params = movement_grapple_defaults(gr_preset);
    gr_state_init(&gr_state, &gr_params);
    apex_traversal_cfg = ApexTraversalConfig{};
    apex_traversal_cfg.enabled = false;
    apex_traversal.reset();
    apex_course.init(gym.apex_playground);
    apply_tuning();
    set_qm_preset(kSandboxDefaultQmPreset);

    // Initialize weighty-aim & free-aim
    wa_player_init(&wa_player);
    apply_sandbox_wa_defaults(wa_player.stick_cfg);
    apply_sandbox_gyro_defaults(wa_player.gyro_cfg);

    fa_profile_bank_init(&fa_bank);
    fa_profile_apply_preset(&fa_bank, FA_PRESET_WEIGHTY);
    fa_reset_state(&fa_state);
    fa_out = {};
    fa_out.show_reticle = fa_bank.cfg.reticle.show_hip;
    auto_fill_adv_settings_tag();
    range_disc_items.reserve(kMaxActiveDiscs + kMaxDiscBursts);
    range_boxes.reserve(256);

    const TeleportPoint spawn = GymMap::get_teleport(TeleportId::HubSpawn);
    if (!physics.init(gym.static_mesh, spawn.position, gym.gear_town_index, gym.gear_course_index)) {
        return false;
    }
    teleport(TeleportId::HubSpawn);
    return true;
}

void SandboxApp::init_gl() {
    renderer.init(gym.static_mesh);
#if SB_WITH_POGO
    pogo.use_model = renderer.has_player_model();
#endif
    fpv.init_gl_renderers();
}

void SandboxApp::shutdown() {
    toggle_csv_logging(false);
    if (weapon_audio_stream) {
        SDL_DestroyAudioStream(weapon_audio_stream);
        weapon_audio_stream = nullptr;
    }
    fpv.shutdown();
    parkour_view.shutdown();
    renderer.shutdown();
    physics.shutdown();
    input.shutdown();
}

void SandboxApp::sync_player_body() {
    // Parkour courses are built around the 1.80 m body; the others have a character of their own
    const bool own_character = pogo.active || swinging() || gear.active || wallride.active || course_active();
    physics.set_player_body(own_character ? PlayerBody{} : PlayerBody::of_height(player_height_m));
    const PlayerBody& body = physics.player_body();
    duel.player_scale = std::max(body.height, PlayerBody::kMinSolid) / PlayerBody{}.height;
    duel.player_width = body.radius / PlayerBody{}.radius;
}

void SandboxApp::set_movement_muted(bool muted) {
    movement.audio.set_muted(muted);
    web.audio.muted=muted;
    rope.fx.sound.set_muted(muted);
    gear.fx.sound.set_muted(muted);
}

void SandboxApp::reset_apex_subsystems() {
    move_result = {};
    movement.reset();
    apex_traversal.reset();
    last_traversal_result = {};
    gr_state_init(&gr_state, &active_gr_params());
    qm_stim_init(&stim);
    edge_latch.clear();
    touch.clear_crouch_toggle();
    input.release_crouch();
    crouch_release            = false;
    prev_tr_climbing          = false;
    prev_tr_mantling          = false;
    horiz_accel_mps2          = 0.0f;
    prev_horiz_speed          = 0.0f;
    air_since_land_sec        = 0.0f;
    time_since_jump_press_air = -1.0f;
    was_airborne_for_bhop     = false;
}

void SandboxApp::push_technique_toast(const char* label, const char* detail, uint32_t color_rgba) {
    if (!label || !label[0]) return;
    if (!technique_toasts.empty() && technique_toasts.back().label == label &&
        std::strcmp(label, "TAP STRAFE") == 0) {
        auto& back = technique_toasts.back();
        back.detail     = detail ? detail : "";
        back.time_left  = 2.2f;
        back.max_time   = 2.2f;
        back.color_rgba = color_rgba;
        return;
    }
    TechniqueToast t{};
    t.label      = label;
    t.detail     = detail ? detail : "";
    t.time_left  = 2.2f;
    t.max_time   = 2.2f;
    t.color_rgba = color_rgba;
    technique_toasts.push_back(std::move(t));
    if (technique_toasts.size() > 6) {
        technique_toasts.erase(technique_toasts.begin());
    }
}

void SandboxApp::push_timing_feedback(const char* text, float delta_ms, TimingGradeKind grade) {
    if (!text || !text[0]) return;
    timing_toast.text      = text;
    timing_toast.delta_ms  = delta_ms;
    timing_toast.grade     = grade;
    timing_toast.time_left = 2.2f;
    timing_toast.max_time  = 2.2f;
    timing_log.push_back({text, delta_ms, grade});
    if (timing_log.size() > 5) {
        timing_log.erase(timing_log.begin());
    }
}

void SandboxApp::set_qm_preset(qm_preset_id_t preset) {
    if (course_active()) return; // parkour is always Titanfall 2, a lesson has its own; the player's choice comes back on leaving
    qm_preset = preset;
    tuning.apply_movement(preset, qm_params);
    const float prev_pos[3] = {qm_state.pos[0], qm_state.pos[1], qm_state.pos[2]};
    qm_state_init(&qm_state, &qm_params);
    qm_state.pos[0] = prev_pos[0];
    qm_state.pos[1] = prev_pos[1];
    qm_state.pos[2] = prev_pos[2];

    apex_traversal_cfg.game_climb = preset == QM_PRESET_APEX_LEGENDS && apex_game_climb;
    if (apex_preset_active()) {
        apex_original_values       = (preset == QM_PRESET_APEX_CLASSIC);
        apex_traversal_cfg.enabled = true;
        show_apex_hud              = true;
        if (gr_preset != GR_PRESET_CUSTOM) {
            const float cooldown = gr_params.cooldown_scale; // the player's choice, not the movement's
            gr_params = movement_grapple_defaults(gr_preset);
            gr_params.cooldown_scale = cooldown;
        }
    } else {
        apex_traversal_cfg.enabled = false;
        show_apex_hud              = pilot_preset_active();
    }
    if (pilot_preset_active() && pilot_original_values != (preset == QM_PRESET_TITANFALL2_CLASSIC)) {
        pilot_original_values = (preset == QM_PRESET_TITANFALL2_CLASSIC);
        pilot_mantle_cfg      = pilot_mantle_defaults(pilot_original_values);
        tuning.apply_mantle(pilot_mantle_cfg, pilot_original_values);
    }
    reset_apex_subsystems();
}

void SandboxApp::apply_tuning() {
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        tuning.apply_gun(i, pilot.data[i]);
        WeaponStats& w = weapons[static_cast<int>(pilot_weapon(i))];
        w.data = &pilot.data[i];
        refresh_pilot_weapon(w);
    }
    for (int i = 0; i < GN_COUNT; ++i) tuning.apply_grenade(i, nades.data[i]);
    sl_cfg_smart_pistol(&smart.cfg, kInch);
    smart.cfg.damage = pilot.data[PG_SMART_PISTOL].damage_near;
    tuning.apply_lock(smart.cfg);
    asst_defaults(&assist.cfg, kInch);
    tuning.apply_assist(assist.cfg);
    tuning.apply_grapple(pilot_gr_params);
    tuning.apply_mantle(pilot_mantle_cfg, pilot_original_values);
    tuning.apply_stim(stim_cfg);
}

// Parkour moves by its own numbers: a change meanwhile goes to the player's movement that waits for its end
void SandboxApp::apply_tuned_movement(TunePage page) {
    if (page.part != TunePart::Movement) return;
    if (parkour.active) {
        if (page.index == parkour_saved.preset) tuning.apply_movement(parkour_saved.preset, parkour_saved.params);
    } else if (page.index == qm_preset) {
        tuning.apply_movement(qm_preset, qm_params);
    }
}

void SandboxApp::set_tune(TunePage page, int id, float v) {
    if (!tuning.set(page, id, v)) return;
    apply_tuning();
    apply_tuned_movement(page);
}

void SandboxApp::reset_tune(TunePage page, int id) {
    tuning.reset(page, id);
    apply_tuning();
    apply_tuned_movement(page);
}

void SandboxApp::reset_tune(TunePage page) {
    tuning.reset(page);
    apply_tuning();
    apply_tuned_movement(page);
}

// The pages and switches that the Titanfall 2 tab shows
static constexpr TunePage kTitanfallPages[] = {
    {TunePart::AllGuns, 0}, {TunePart::SmartPistol, 0}, {TunePart::AimAssist, 0}, {TunePart::Movement, QM_PRESET_TITANFALL2},
    {TunePart::Movement, QM_PRESET_TITANFALL2_CLASSIC}, {TunePart::Grapple, 0}, {TunePart::Mantle, 0}, {TunePart::Mantle, 1},
    {TunePart::Grenade, GN_FRAG}, {TunePart::Grenade, GN_ARC}, {TunePart::Grenade, GN_FIRESTAR},
    {TunePart::Grenade, GN_GRAVITY_STAR}, {TunePart::Grenade, GN_SMOKE}, {TunePart::Grenade, GN_SATCHEL},
    {TunePart::Stim, 0},
};

int SandboxApp::titanfall_changes() const {
    int n = 0;
    for (int g = 0; g < PG_GUN_COUNT; ++g) n += tuning.changed_count({TunePart::Gun, g});
    for (const TunePage& p : kTitanfallPages) n += tuning.changed_count(p);
    const SandboxSettings def{};
    n += pilot_gun_roll != def.pilot_gun_roll;
    n += assist.enabled != def.aim_assist;
    n += assist.strength != def.aim_assist_strength;
    n += assist.devices.changes(def.aim_assist_devices);
    n += (assist.override_on != def.aim_assist_override) + (assist.override_strength != def.aim_assist_override_strength);
    n += assist.overlay != def.aim_assist_overlay;
    n += sniper_assist != def.aim_assist_snipers;
    n += blasts.self_push != def.blast_self_push;
    n += blasts.self_damage != def.blast_self_damage;
    n += blasts.effects != def.blast_effects;
    n += blasts.armour.on != def.armoured_target;
    n += nades.on != def.grenades;
    n += unlimited_ammo != def.unlimited_ammo;
    n += assist.game_stick != def.game_stick_speeds;
    n += assist.stick.level != def.game_stick_level;
    n += pilot_camera_tilt != def.pilot_camera_tilt;
    n += movement_feedback != def.movement_feedback;
    n += pilot_slide_tilt != def.pilot_slide_tilt;
    n += !pilot_original_values && slide_any_direction != def.slide_any_direction; // not shown for the port, which has slides of its own
    n += slide_boost_classic != def.slide_boost_classic;
    n += wall_run_free_look != def.wall_run_free_look;
    n += wall_run_free_look && wall_run_look_back_speed != def.wall_run_look_back_speed; // hidden, and without effect, while that is off
    n += pilot_mantle_exact != def.pilot_mantle_exact;
    n += pilot_original_values != def.pilot_original_values;
    n += pilot_gr_params.cooldown_scale != def.pilot_grapple_recharge;
    n += (pilot_gr_params.hold_to_grapple != 0) != def.pilot_grapple_hold;
    n += grapple_enabled != def.grapple_enabled;
    n += static_cast<int>(pilot_skill) != def.pilot_skill;
    n += show_grapple_visuals != def.grapple_visuals;
    n += grapple_ring_thickness != def.grapple_ring_thickness;
    n += grapple_ring_size != def.grapple_ring_size;
    n += grapple_scenery_only != def.grapple_scenery_only;
    return n;
}

void SandboxApp::reset_titanfall() {
    for (int g = 0; g < PG_GUN_COUNT; ++g) tuning.reset({TunePart::Gun, g});
    for (const TunePage& p : kTitanfallPages) tuning.reset(p);
    const SandboxSettings def{};
    pilot_gun_roll     = def.pilot_gun_roll;
    assist.enabled     = def.aim_assist;
    assist.strength    = def.aim_assist_strength;
    assist.devices     = def.aim_assist_devices;
    assist.override_on       = def.aim_assist_override;
    assist.override_strength = def.aim_assist_override_strength;
    assist.overlay     = def.aim_assist_overlay;
    sniper_assist      = def.aim_assist_snipers;
    blasts.self_push   = def.blast_self_push;
    blasts.self_damage = def.blast_self_damage;
    blasts.effects     = def.blast_effects;
    blasts.armour.on   = def.armoured_target;
    nades.on           = def.grenades;
    set_unlimited_ammo(def.unlimited_ammo);
    assist.game_stick  = def.game_stick_speeds;
    assist.stick.level = def.game_stick_level;
    pilot_camera_tilt  = def.pilot_camera_tilt;
    movement_feedback = def.movement_feedback;
    move_result = {};
    pilot_slide_tilt   = def.pilot_slide_tilt;
    slide_any_direction = def.slide_any_direction;
    slide_boost_classic = def.slide_boost_classic;
    wall_run_free_look = def.wall_run_free_look;
    wall_run_look_back_speed = def.wall_run_look_back_speed;
    pilot_mantle_exact = def.pilot_mantle_exact;
    pilot_gr_params.cooldown_scale  = def.pilot_grapple_recharge;
    pilot_gr_params.hold_to_grapple = def.pilot_grapple_hold ? 1 : 0;
    grapple_enabled      = def.grapple_enabled;
    show_grapple_visuals = def.grapple_visuals;
    grapple_ring_thickness = def.grapple_ring_thickness;
    grapple_ring_size      = def.grapple_ring_size;
    grapple_scenery_only = def.grapple_scenery_only;
    set_pilot_skill(static_cast<PilotSkill>(def.pilot_skill));
    set_pilot_original_values(def.pilot_original_values);
    apply_tuning();
    if (pilot_preset_active() && !parkour.active) tuning.apply_movement(qm_preset, qm_params);
}

void SandboxApp::set_pilot_skill(PilotSkill skill) {
    if (skill == pilot_skill || skill < PilotSkill::Grapple || skill >= PilotSkill::Count) return;
    pilot_skill = skill;
    qm_stim_init(&stim);
    if (pilot_preset_active() && !parkour.active) gr_state_init(&gr_state, &active_gr_params()); // the speed the rope gave stays
}

// Our first port's values or the game's. Another movement in use stays in use
void SandboxApp::set_pilot_original_values(bool original) {
    if (original == pilot_original_values) return;
    if (pilot_preset_active()) {
        set_qm_preset(original ? QM_PRESET_TITANFALL2_CLASSIC : QM_PRESET_TITANFALL2);
        return;
    }
    pilot_original_values = original;
    pilot_mantle_cfg      = pilot_mantle_defaults(original);
    tuning.apply_mantle(pilot_mantle_cfg, original);
}

void SandboxApp::set_gr_preset(gr_preset_id_t preset) {
    gr_preset = preset;
    if (preset != GR_PRESET_CUSTOM) {
        gr_params = movement_grapple_defaults(preset);
    }
    gr_state_init(&gr_state, &active_gr_params());
}

void SandboxApp::enter_apex_zone(const TeleportPoint& tp) {
    // Leave the other modes first: parkour ignores preset changes and puts the player's own movement back
    leave_parkour();
    if (web.active) toggle_web_mode();
    if (rope.active) toggle_rope_mode();
    if (wallride.active) toggle_wall_ride_mode();
    if (gear.active) toggle_gear_mode();
    if (pogo.active) toggle_pogo_mode();
    if (fpv_mode) toggle_fpv_mode();
    if (!apex_preset_active()) set_qm_preset(apex_preset());
    last_teleport = TeleportId::ApexPlayground;
    clear_blasts();
    physics.teleport_player(tp.position);
    player_char = physics.query_character_state();
    qm_state_init(&qm_state, &qm_params);
    qm_state.pos[0] = player_char.feet_pos.x;
    qm_state.pos[1] = player_char.feet_pos.y;
    qm_state.pos[2] = player_char.feet_pos.z;
    cam_yaw_rad    = tp.yaw_rad;
    cam_pitch_rad  = tp.pitch_rad;
    smoothed_eye_h = player_char.eye_height;
    reset_apex_subsystems();
}

void SandboxApp::enter_apex_playground(bool start_course) {
    leave_parkour();
    if (pogo.active) toggle_pogo_mode();
    if (fpv_mode) toggle_fpv_mode();
    if (drill.active()) stop_drill();
    if (adv_trainer.active()) stop_adv_trainer();
    if (duel.active()) stop_duel();
    set_qm_preset(apex_preset());
    apex_course.init(gym.apex_playground);
    apex_course.reset_run();
    teleport(start_course ? TeleportId::ApexCourseStart : TeleportId::ApexPlayground);
}

void SandboxApp::enter_pilot_course(bool yard) {
    leave_parkour();
    if (pogo.active) toggle_pogo_mode();
    if (fpv_mode) toggle_fpv_mode();
    if (drill.active()) stop_drill();
    if (adv_trainer.active()) stop_adv_trainer();
    if (duel.active()) stop_duel();
    if (!pilot_preset_active()) set_qm_preset(pilot_preset());
    teleport(yard ? TeleportId::PilotYard : TeleportId::PilotCourse);
}

float SandboxApp::slide_roll_deg() const {
    return qm_state.slide_roll_deg * std::cos(cam_pitch_rad) * pilot_camera_tilt * pilot_slide_tilt;
}

CameraBasis SandboxApp::view_basis() const {
    const CameraBasis flat = camera_basis_from_yaw_pitch(cam_yaw_rad, cam_pitch_rad);
    const float roll_deg = (qm_state.view_roll_deg - qm_state.slide_roll_deg) * pilot_camera_tilt + slide_roll_deg() +
                           (pilot_gun_out() ? pilot.out.cam_roll_deg : 0.0f);
    return roll_deg == 0.0f ? flat : camera_basis_rolled(flat, roll_deg * kDegToRad);
}

bool SandboxApp::is_in_apex_context() const {
    if (course_active()) return false; // parkour's courses overlap the playground's coordinates
    return apex_practice_mode ||
           gym.apex_playground.contains(player_char.feet_pos) ||
           last_teleport == TeleportId::ApexPlayground ||
           last_teleport == TeleportId::ApexCourseStart;
}

void SandboxApp::perform_apex_quick_reset() {
    if (web.active) toggle_web_mode();
    else if (rope.active) toggle_rope_mode();
    if (wallride.active) toggle_wall_ride_mode();
    if (gear.active) toggle_gear_mode();
    Vec3 pos{};
    float yaw = 0.0f;
    float pitch = 0.0f;
    apex_course.get_reset_transform(pos, yaw, pitch);
    clear_blasts();
    physics.teleport_player(pos);
    player_char = physics.query_character_state();
    qm_state_init(&qm_state, &qm_params);
    qm_state.pos[0] = player_char.feet_pos.x;
    qm_state.pos[1] = player_char.feet_pos.y;
    qm_state.pos[2] = player_char.feet_pos.z;
    cam_yaw_rad     = yaw;
    cam_pitch_rad   = pitch;
    pilot.still();
    smoothed_eye_h  = player_char.eye_height;
    fa_reset_state(&fa_state);
    touch.clear_ads_toggle();
    fpv.set_pilot_position(player_char.feet_pos);
    if (!apex_course.has_bookmark() && !apex_course.active) {
        apex_course.reset_run();
    }
    reset_apex_subsystems();
    sim_accumulator = 0.0;
    last_on_ground  = player_char.on_ground;
}

void SandboxApp::teleport(TeleportId id) {
    leave_parkour();
    if (web.active) web.close();
    web.active = false;
    rope.active   = false; // Every teleport leaves the rope district
    gear.active   = false; // and the gear town
    wallride.active = false; // and the practice walls
    sync_player_body();
    clear_blasts();
    nades.refill();
    last_teleport = id;
    const TeleportPoint tp = GymMap::get_teleport(id);
    physics.teleport_player(tp.position);
    player_char = physics.query_character_state();

    qm_state_init(&qm_state, &qm_params);
    qm_state.pos[0] = player_char.feet_pos.x;
    qm_state.pos[1] = player_char.feet_pos.y;
    qm_state.pos[2] = player_char.feet_pos.z;

    cam_yaw_rad    = tp.yaw_rad;
    cam_pitch_rad  = tp.pitch_rad;
    pilot.still();
    pilot.refill_spare();
    smoothed_eye_h = player_char.eye_height;
    fa_reset_state(&fa_state);
    touch.clear_ads_toggle();
    fpv.set_pilot_position(player_char.feet_pos);
    if (id == TeleportId::ApexPlayground || id == TeleportId::ApexCourseStart) {
        apex_course.reset_run();
    }
    reset_apex_subsystems();
    sim_accumulator = 0.0;
    last_on_ground = player_char.on_ground;
}

void SandboxApp::wall_ride_go_to(int section) {
    if (!wallride.active) toggle_wall_ride_mode();
    wallride.go_to(physics, section);
    player_char   = physics.query_character_state();
    cam_yaw_rad   = wall_ride_station(wallride.station).yaw_rad;
    cam_pitch_rad = 0.0f;
}

void SandboxApp::reset_player() {
    if (wallride.active) {
        wall_ride_go_to(wallride.station);
        return;
    }
    if (parkour.active) {
        parkour_restart(false);
        return;
    }
    if (lesson.active) {
        if (lesson.trying()) lesson_reset_try();
        else lesson.clip_sec = 0.0f;
        return;
    }
    if (swinging()) {
        if (web.active) web.reset(physics, kRopeSpawn);
        else rope.respawn(physics);
        player_char   = physics.query_character_state();
        cam_yaw_rad   = web.active ? -.4f : 0.0f;
        cam_pitch_rad = web.active ? .25f : 0.0f;
        return;
    }
    if (gear.active) {
        gear.respawn(physics);
        player_char   = physics.query_character_state();
        cam_yaw_rad   = 0.0f;
        cam_pitch_rad = 0.0f;
        return;
    }
    teleport(last_teleport);
#if SB_WITH_POGO
    if (pogo.active) pogo.enter(physics, cam_yaw_rad);
#endif
}

// No wall can hold every movement (a grapple or a double jump off a tall block clears any of them),
// so whoever goes over the edge returns to a start in the part of the map they last stood in.
void SandboxApp::recover_fallen_player() {
    constexpr float kFallResetZ = -8.0f; // the lowest floor is at 0
    if (player_char.on_ground) last_ground_pos = player_char.feet_pos;
    if (fpv_mode || player_char.feet_pos.z > kFallResetZ || (pogo.active && pogo.tower.active)) return;
    const Vec3 p = last_ground_pos;

    // Allow for wall thickness and the character overhanging an outer edge.
    const auto& ap = gym.apex_playground;
    const auto& pilot = gym.pilot_course;
    if (pogo.active || web.active) {
        reset_player();
    } else if (p.x >= ap.min_x - 1.0f && p.x <= ap.max_x + 1.0f &&
               p.y >= ap.min_y - 1.0f && p.y <= ap.max_y + 1.0f) {
        if (apex_course.active) perform_apex_quick_reset();
        else teleport(TeleportId::ApexPlayground);
    } else if (p.y >= 100.0f && p.x >= pilot.min_x - 0.5f) {
        teleport(last_teleport == TeleportId::PilotCourse ? TeleportId::PilotCourse : TeleportId::PilotYard);
    } else if (p.y >= 100.0f) {
        teleport(TeleportId::FpvYard);
    } else {
        const Vec3 start = GymMap::get_teleport(last_teleport).position;
        teleport(start.y < 100.0f && !ap.contains(start) ? last_teleport : TeleportId::HubSpawn);
    }
    push_technique_toast("BACK ON THE MAP", "fell off the edge", 0xFF42DCFFu);
}

void SandboxApp::reset_aim_stats() {
    aim_stats.reset();
    last_hit_text.clear();
    last_hit_timer = 0.0f;
    for (auto& t : gym.targets) {
        t.hit_count = 0;
        t.hit_flash_timer = 0.0f;
    }
    dummies.reset_stats();
    discs.stats.reset();
    last_hit_dummy = -1;
    last_dummy_ttk_s = 0.0f;
}

void SandboxApp::reset_discs() {
    discs.reset();
}

void SandboxApp::reset_dummy() {
    dummies.rebuild();
    last_hit_dummy = -1;
    last_dummy_ttk_s = 0.0f;
    update_range_lane_visibility();
}

static bool weapon_supports_release_to_fire(WeaponId id) {
    return id == WeaponId::Shotgun || id == WeaponId::Sniper;
}

void SandboxApp::select_weapon(WeaponId id) {
    const int i = std::clamp(static_cast<int>(id), 0, kWeaponCount - 1);
    const int old_gun = weapon().gun;
    current_weapon = static_cast<WeaponId>(i);
    const int new_gun = weapon().gun;
    if (old_gun != new_gun) {
        float wait = 0.0f;
        if (old_gun >= 0) {
            // Give back the recoil still on the camera, then put the old gun away
            pg_state& old = pilot.st[old_gun];
            cam_pitch_rad -= old.cam_deg[0] * kDegToRad;
            cam_yaw_rad   += old.cam_deg[1] * kDegToRad;
            wait = pg_holster(&old);
        }
        if (new_gun >= 0) pg_deploy(&pilot.st[new_gun], wait);
        pilot.out = PilotGunRig{}.out;
        pilot.reload_asked = false;
        sl_clear(&smart.st);
        sl_clear(&archer.st);
        if (new_gun == PG_ARCHER && !blasts.armour.on) push_timing_feedback("The Archer only locks on to the armoured targets: switch them on in the Titanfall 2 tab, Explosions", 0.0f, TimingGradeKind::Neutral);
    }
    const WeaponStats& w = weapons[i];
    weapon_fire.auto_fire = w.auto_fire;
    weapon_fire.fire_rpm  = w.rpm;
    weapon_fire.reset();
    bolt.reset();
    recoil_debt_deg = 0.0f;
    touch.cancel_armed_fire();
    touch.clear_ads_toggle();
    touch.set_release_to_fire_weapon(weapon_supports_release_to_fire(current_weapon));
    touch.set_weapon_label(weapon_short_name(current_weapon));
}

void SandboxApp::set_unlimited_ammo(bool on) {
    if (on == unlimited_ammo) return;
    unlimited_ammo = on;
    // Both ways everything is full; a reload that was running is over. pg_step keeps it that way while it is on
    for (int i = 0; i < PG_GUN_COUNT; ++i) {
        pilot.st[i].data = &pilot.data[i];
        pg_refill(&pilot.st[i]);
    }
    nades.refill();
}

void SandboxApp::pick_weapon(WeaponId id) {
    select_weapon(id);
    weapon_strip_timer = 1.6f;
}

float SandboxApp::weapon_ads_zoom() const {
    const WeaponStats& w = weapon();
    return std::clamp(w.follow_fa_ads ? fa_bank.cfg.ads_zoom : w.ads_zoom, 1.0f, 8.0f);
}

float SandboxApp::weapon_ads_time() const {
    const WeaponStats& w = weapon();
    return std::clamp(w.follow_fa_ads ? fa_bank.cfg.ads_time : w.ads_time, 0.01f, 2.0f);
}

Vec3 SandboxApp::eye_position() const {
    return {player_char.feet_pos.x, player_char.feet_pos.y, player_char.feet_pos.z + smoothed_eye_h};
}

float SandboxApp::weapon_world_fovy(float amount) const {
    if (weapon().gun < 0) return ads_world_fovy(base_world_fovy_deg, weapon_ads_zoom(), amount);
    // mods/pilot-guns weapons blend the angle itself, not its tangent
    const float aimed = ads_world_fovy(base_world_fovy_deg, weapon_ads_zoom(), 1.0f);
    return base_world_fovy_deg + (aimed - base_world_fovy_deg) * amount;
}

std::array<float, 2> SandboxApp::aim_reticle_deg() const {
    std::array<float, 2> r{fa_out.reticle_deg[0], fa_out.reticle_deg[1]};
    if (pilot_gun_out()) {
        r[0] += pilot.out.gun_deg[1];
        r[1] += pilot.out.gun_deg[0];
    }
    return r;
}

Vec3 SandboxApp::current_shot_dir() const {
    const auto r = aim_reticle_deg();
    return shot_dir_at(r[0], r[1]);
}

Vec3 SandboxApp::shot_dir_at(float yaw_right_deg, float pitch_up_deg) const {
    const float reticle[2] = {yaw_right_deg, pitch_up_deg};
    const CameraBasis basis = view_basis();
    const float cf[3] = {basis.forward.x, basis.forward.y, basis.forward.z};
    const float cr[3] = {basis.right.x,   basis.right.y,   basis.right.z};
    const float cu[3] = {basis.up.x,      basis.up.y,      basis.up.z};
    float dir_arr[3] = {};
    fa_compute_shot_dir(cf, cr, cu, reticle, dir_arr);
    return {dir_arr[0], dir_arr[1], dir_arr[2]};
}

void SandboxApp::update_range_lane_visibility() {
    const bool drill_on = drill.active();
    const float dummy_row_y = dummies.farthest_row_y();
    const bool clear_for_dummy = dummies.cfg.enabled && range_clear_lane && dummy_row_y > 0.0f;
    for (auto& t : gym.targets) {
        // Drills: clear the whole range. Clear Lane: hide the moving box targets in front of / level with the farthest dummy row.
        t.hidden = drill_on || (clear_for_dummy && t.base_pos.y <= dummy_row_y + 1.0f);
    }
}

void SandboxApp::start_drill() {
    if (fpv_mode) {
        drill_status = "Switch to FPS mode (F) to run drills";
        return;
    }
    if (adv_trainer.active()) stop_adv_trainer();
    if (duel.active()) stop_duel();
    teleport(TeleportId::AimingRange);
    const Vec3 eye{player_char.feet_pos.x, player_char.feet_pos.y, player_char.feet_pos.z + physics.player_body().eye};
    drill.start(drill_cfg, eye, cam_yaw_rad);
    drill_summary_open = false;
    drill_input_time[0] = drill_input_time[1] = drill_input_time[2] = 0.0f;
    char buf[128];
    std::snprintf(buf, sizeof(buf), "Started %s (%s, seed %u)", drill_type_name(drill_cfg.type),
                  drill_difficulty_name(drill_cfg.difficulty), drill_cfg.seed);
    drill_status = buf;
    update_range_lane_visibility();
}

bool SandboxApp::drill_key(int scancode) {
    if (scancode != input.bindings.bookmark_save || fpv_mode || pogo.active || swinging() || course_active() || gear.active || wallride.active || is_in_apex_context()) return false;
    start_drill();
    return true;
}

void SandboxApp::stop_drill() {
    drill.stop();
    drill_summary_open = false;
    update_range_lane_visibility();
}

void SandboxApp::auto_fill_adv_settings_tag() {
    const float cm = mouse_cm_per_360(mouse_sens_deg_per_px, mouse_dpi);
    if (touch_controls_enabled) {
        std::snprintf(adv_settings_tag, sizeof(adv_settings_tag), "Touch %.0f FOV%.0f",
                      touch.look_sensitivity(), base_world_fovy_deg);
    } else if (gyro_aim_active()) {
        std::snprintf(adv_settings_tag, sizeof(adv_settings_tag), "Gyro %.1fx FOV%.0f",
                      wa_player.gyro_cfg.sensitivity, base_world_fovy_deg);
    } else if (input.has_gamepad()) {
        std::snprintf(adv_settings_tag, sizeof(adv_settings_tag), "Pad %.2fx FOV%.0f",
                      wa_player.stick_cfg.sensitivity, base_world_fovy_deg);
    } else {
        std::snprintf(adv_settings_tag, sizeof(adv_settings_tag), "KBM %.0fcm FOV%.0f",
                      cm, base_world_fovy_deg);
    }
}

aa_settings_snapshot_t SandboxApp::build_adv_settings_snapshot() const {
    aa_settings_snapshot_t snap{};
    if (adv_settings_tag[0] != '\0') {
        std::snprintf(snap.tag, sizeof(snap.tag), "%s", adv_settings_tag);
    } else {
        std::snprintf(snap.tag, sizeof(snap.tag), "KBM %.0fcm FOV%.0f",
                      mouse_cm_per_360(mouse_sens_deg_per_px, mouse_dpi), base_world_fovy_deg);
    }
    std::snprintf(snap.scenario_name, sizeof(snap.scenario_name), "%s", adv_scenario_name(adv_trainer_cfg.scenario));
    std::snprintf(snap.difficulty_name, sizeof(snap.difficulty_name), "%s%s",
                  adv_difficulty_name(adv_trainer_cfg.difficulty),
                  adv_trainer_cfg.adaptive_difficulty ? " (Adaptive)" : "");
    std::snprintf(snap.weapon, sizeof(snap.weapon), "%s", weapon_key(current_weapon));
    const char* dev_str = adv_bot_enabled ? "bot"
        : (gyro_aim_active()) ? "gyro"
        : touch_controls_enabled ? "touch"
        : input.has_gamepad() ? "gamepad" : "kbm";
    std::snprintf(snap.input_device, sizeof(snap.input_device), "%s", dev_str);
    std::snprintf(snap.curve, sizeof(snap.curve), "%s", wa_curve_name(wa_player.stick_cfg.curve));
    snap.sens_cm_per_360 = mouse_cm_per_360(mouse_sens_deg_per_px, mouse_dpi);
    snap.stick_sens      = wa_player.stick_cfg.sensitivity;
    snap.gyro_sens       = wa_player.gyro_cfg.sensitivity;
    snap.fov_deg         = base_world_fovy_deg;
    snap.free_aim_active = (!fa_force_original_aim && fa_bank.cfg.preset != FA_PRESET_CLASSIC) ? 1 : 0;
    snap.seed            = adv_trainer_cfg.seed;
    return snap;
}

void SandboxApp::start_adv_trainer() {
    if (fpv_mode) {
        adv_trainer.last_io_status = "Switch to FPS mode (F) to run Advanced Trainer";
        return;
    }
    if (drill.active()) stop_drill();
    if (duel.active()) stop_duel();
    teleport(TeleportId::AdvancedTrainer);
    const Vec3 eye{player_char.feet_pos.x, player_char.feet_pos.y, player_char.feet_pos.z + physics.player_body().eye};
    adv_trainer.start(adv_trainer_cfg, eye, cam_yaw_rad, build_adv_settings_snapshot(), range_sim_time);
    adv_report_open    = false;
    adv_trends_open    = false;
    adv_finish_handled = false;
    char buf[128];
    std::snprintf(buf, sizeof(buf), "Started %s (%s%s, seed %u)",
                  adv_scenario_name(adv_trainer_cfg.scenario),
                  adv_difficulty_name(adv_trainer_cfg.difficulty),
                  adv_trainer_cfg.adaptive_difficulty ? " Adaptive" : "",
                  adv_trainer_cfg.seed);
    adv_trainer.last_io_status = buf;
}

void SandboxApp::start_adv_auto_routine() {
    if (fpv_mode) {
        adv_trainer.last_io_status = "Switch to FPS mode (F) to run Auto-Routine";
        return;
    }
    if (drill.active()) stop_drill();
    if (duel.active()) stop_duel();
    teleport(TeleportId::AdvancedTrainer);
    const Vec3 eye{player_char.feet_pos.x, player_char.feet_pos.y, player_char.feet_pos.z + physics.player_body().eye};
    adv_trainer.start_auto_routine(eye, cam_yaw_rad, build_adv_settings_snapshot(), range_sim_time);
    adv_trainer_cfg.scenario = adv_trainer.config().scenario;
    adv_report_open    = false;
    adv_trends_open    = false;
    adv_finish_handled = false;
    adv_trainer.last_io_status = "Auto-Routine launched (weakest skills queued)";
}

void SandboxApp::advance_adv_auto_routine() {
    if (fpv_mode) return;
    if (drill.active()) stop_drill();
    teleport(TeleportId::AdvancedTrainer);
    const Vec3 eye{player_char.feet_pos.x, player_char.feet_pos.y, player_char.feet_pos.z + physics.player_body().eye};
    if (adv_trainer.advance_auto_routine(eye, cam_yaw_rad, build_adv_settings_snapshot(), range_sim_time)) {
        adv_trainer_cfg.scenario = adv_trainer.config().scenario;
        adv_report_open    = false;
        adv_trends_open    = false;
        adv_finish_handled = false;
    }
}

void SandboxApp::stop_adv_trainer() {
    adv_trainer.stop();
    adv_trainer.cancel_routine();
    adv_finish_handled = false;
}

void SandboxApp::finish_adv_trainer_run() {
    adv_finish_handled = true;
    if (adv_persist_to_disk) {
        const bool ok_json = adv_trainer.save_history_json(adv_history_path);
        const bool ok_csv  = adv_trainer.append_run_csv(adv_csv_path, adv_trainer.last_summary());
        if (ok_json && ok_csv) {
            adv_trainer.last_io_status = "Saved to " + adv_history_path + " & " + adv_csv_path;
            sync_persistent_storage();
        } else {
            adv_trainer.last_io_status = "Warning: could not save trainer history/CSV";
        }
    } else {
        adv_trainer.last_io_status = "Run complete (deterministic smoke mode)";
    }
    adv_report_open = true;
}

void SandboxApp::start_duel() {
    if (fpv_mode) {
        duel_status = "Switch to FPS mode (F) to start a 1v1 Duel";
        return;
    }
    if (drill.active()) stop_drill();
    if (adv_trainer.active()) stop_adv_trainer();
    teleport(TeleportId::DuelArena);
    aa_settings_snapshot_t snap = build_adv_settings_snapshot();
    if (duel_player_bot) {
        std::snprintf(snap.input_device, sizeof(snap.input_device), "bot");
    }
    duel.start_match(duel_cfg, gym.duel_arena, snap, range_sim_time);
    duel_summary_open   = false;
    duel_finish_handled = false;
    adv_report_open     = false;
    adv_trends_open     = false;
    ui_open             = false;
    duel_damage_flash   = 0.0f;
    duel_damage_indicators.clear();
    char buf[128];
    std::snprintf(buf, sizeof(buf), "1v1 Duel started vs %s Bot (%s, First to %d)",
                  duel_difficulty_name(duel_cfg.difficulty),
                  weapon_name(duel_cfg.bot_weapon),
                  duel_cfg.first_to_rounds);
    duel_status = buf;
}

void SandboxApp::stop_duel() {
    duel.stop_match();
    duel_finish_handled = false;
    duel_damage_flash   = 0.0f;
    duel_damage_indicators.clear();
}

void SandboxApp::finish_duel_match() {
    duel_finish_handled = true;
    const aa_run_summary_t& sum = duel.last_summary();
    if (sum.valid) {
        adv_trainer.record_external_run(sum, &duel.last_worst_replay());
        duel_tip_count = aa_generate_recommendations(&sum, &adv_trainer.session(), duel_tips, AA_MAX_RECOMMENDATIONS);
        if (adv_persist_to_disk) {
            const bool ok_json = adv_trainer.save_history_json(adv_history_path);
            const bool ok_csv  = adv_trainer.append_run_csv(adv_csv_path, sum);
            if (ok_json && ok_csv) {
                duel_status = "Match logged to " + adv_history_path + " & " + adv_csv_path;
                sync_persistent_storage();
            } else {
                duel_status = "Warning: could not persist duel history/CSV";
            }
        } else {
            duel_status = "Match complete (deterministic smoke mode)";
        }
    }
    duel_summary_open = true;
}

DrillSettingsSnapshot SandboxApp::drill_settings_snapshot() const {
    auto f2s = [](float v, int prec) {
        char b[32];
        std::snprintf(b, sizeof(b), "%.*f", prec, static_cast<double>(v));
        return std::string(b);
    };
    // Dominant aim input device during the run (+gyro when gyro aim is enabled and a gyro is present)
    const char* dev_names[3] = {"kbm", "gamepad", "touch"};
    int dev = -1;
    float best_t = 0.0f;
    for (int i = 0; i < 3; ++i) {
        if (drill_input_time[i] > best_t) {
            best_t = drill_input_time[i];
            dev = i;
        }
    }
    std::string device = dev >= 0 ? dev_names[dev] : (input.has_gamepad() ? "gamepad" : (touch_controls_enabled ? "touch" : "kbm"));
    if (gyro_aim_active()) device += "+gyro";
    if (range_bot != RangeBot::Off) device = "bot"; // scripted --range-bot capture, not a human run

    const auto& sc = wa_player.stick_cfg;
    const auto& gc = wa_player.gyro_cfg;
    return {
        {"input_device", device},
        {"gamepad", input.has_gamepad() ? input.gamepad_name() : std::string("none")},
        {"move_preset", qm_preset_name(qm_preset)},
        {"aim_preset", fa_preset_name(fa_bank.cfg.preset)},
        {"world_fovy_deg", f2s(base_world_fovy_deg, 1)},
        {"weapon", weapon_key(current_weapon)},
        {"weapon_damage", f2s(weapon().damage, 1)},
        {"weapon_pellets", std::to_string(weapon().pellet_count)},
        {"weapon_ads_zoom", f2s(weapon_ads_zoom(), 2)},
        {"zoom_sens_mode", "focal_length_0pct"},
        {"mouse_sens_deg_per_px", f2s(mouse_sens_deg_per_px, 4)},
        {"mouse_dpi", f2s(mouse_dpi, 0)},
        {"mouse_cm_per_360", f2s(mouse_cm_per_360(mouse_sens_deg_per_px, mouse_dpi), 1)},
        {"mouse_invert_y", mouse_invert_y ? "1" : "0"},
        {"wa_curve", wa_curve_name(sc.curve)},
        {"wa_sensitivity", f2s(sc.sensitivity, 3)},
        {"wa_vertical_sens", f2s(sc.vertical_sens, 3)},
        {"wa_ads_sensitivity", f2s(sc.ads_sensitivity, 3)},
        {"wa_full_stick_deg_per_sec", f2s(full_stick_deg_per_sec, 1)},
        {"wa_inner_deadzone", f2s(sc.inner_deadzone, 3)},
        {"wa_outer_deadzone", f2s(sc.outer_deadzone, 3)},
        {"gyro_mode", wa_gyro_mode_name(gc.mode)},
        {"gyro_space", wa_gyro_space_name(gc.space)},
        {"gyro_sensitivity", f2s(gc.sensitivity, 3)},
        {"touch_controls", touch_controls_enabled ? "1" : "0"},
        {"touch_preset", touch_fps_preset_name(touch.fps_preset())},
        {"touch_look_sens", f2s(touch.look_sensitivity(), 1)},
        {"fire_rpm", f2s(weapon_fire.fire_rpm, 0)},
        {"physics_tick_hz", std::to_string(physics_tick_hz)},
    };
}

void SandboxApp::finish_drill_run() {
    DrillSummary& s = drill.summary_mut();
    const int t = static_cast<int>(s.type);
    const int d = static_cast<int>(s.difficulty);
    s.previous_best = drill_best[t][d];
    s.new_best = (s.previous_best < 0) || (s.score > s.previous_best);
    if (s.new_best) drill_best[t][d] = s.score;

    char ts[32] = "unknown";
    const std::time_t now = std::time(nullptr);
    if (const std::tm* lt = std::localtime(&now)) {
        std::strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%S", lt);
    }
    if (append_drill_csv(drill_csv_path, s, ts, drill_settings_snapshot())) {
        drill_status = "Run logged to " + drill_csv_path;
        sync_persistent_storage();
    } else {
        drill_status = "Could not write " + drill_csv_path;
    }
    drill_summary_open = true;
    update_range_lane_visibility();
}

void SandboxApp::set_fpv_launch_pad(int pad_index) {
    Vec3 pad = gym.drone_spawn; // 0: FPV Yard Launch Pad (default)
    switch (pad_index) {
    case 1: pad = {  0.0f,  -6.0f, 0.14f}; break; // Hub Plaza
    case 2: pad = {-18.0f, -18.0f, 0.14f}; break; // Movement Wing Runway
    case 3: pad = {  0.0f,  18.0f, 0.14f}; break; // Aiming Range Lane
    default: pad = gym.drone_spawn; break;
    }
    fpv.set_spawn_pos(pad);
    fpv.reset_drone();
}

void SandboxApp::set_drone_spawn_at_player() {
    const CameraBasis basis = camera_basis_from_yaw_pitch(cam_yaw_rad, 0.0f);
    Vec3 horiz_fwd{basis.forward.x, basis.forward.y, 0.0f};
    if (length_sq(horiz_fwd) < 1e-4f) horiz_fwd = {0.0f, 1.0f, 0.0f};
    horiz_fwd = normalize(horiz_fwd);
    Vec3 target = player_char.feet_pos + horiz_fwd * 2.0f;
    target.z = player_char.feet_pos.z + 0.14f;
    fpv.set_spawn_pos(target);
    fpv.reset_drone();
}

void SandboxApp::toggle_web_mode() {
    if (!web.active) {
        leave_parkour();
        if (wallride.active) toggle_wall_ride_mode();
        if (gear.active) toggle_gear_mode();
        if (rope.active) toggle_rope_mode();
        if (pogo.active) toggle_pogo_mode();
        if (fpv_mode) toggle_fpv_mode();
        if (drill.active()) stop_drill();
        if (adv_trainer.active()) stop_adv_trainer();
        if (duel.active()) stop_duel();
        web.return_feet = player_char.feet_pos;
        web.return_yaw = cam_yaw_rad;
        web.return_pitch = cam_pitch_rad;
        web.active = true;
        web.reset(physics, kRopeSpawn);
        cam_yaw_rad = -.4f;
        cam_pitch_rad = .25f;
        touch.clear_ads_toggle();
    } else {
        web.active = false;
        web.close();
        physics.teleport_player(web.return_feet);
        cam_yaw_rad = web.return_yaw;
        cam_pitch_rad = web.return_pitch;
    }
    sync_swing_player();
}

void SandboxApp::open_gear(bool course, bool classic) {
    if (gear.active && gear.classic != classic) toggle_gear_mode();
    gear.set_classic(classic);
    gear.course = course;
    gear.dummies.stop(); // Free flight, or the course
    if (gear.active) reset_player();
    else toggle_gear_mode(classic);
}

void SandboxApp::train_gear(bool start, bool classic, bool carts, bool walkers, bool chase) {
    if (gear.active && gear.classic != classic) toggle_gear_mode();
    if (!gear.active) toggle_gear_mode(classic);
    gear.train(physics, start, carts, walkers, chase);
    player_char   = physics.query_character_state();
    cam_yaw_rad   = 0.0f;
    cam_pitch_rad = 0.0f;
}

void SandboxApp::toggle_gear_mode(bool classic) {
    if (!gear.active) {
        leave_parkour();
        if (web.active) toggle_web_mode();
        if (rope.active) toggle_rope_mode();
        if (wallride.active) toggle_wall_ride_mode();
        if (pogo.active) toggle_pogo_mode();
        if (fpv_mode) toggle_fpv_mode();
        if (drill.active()) stop_drill();
        if (adv_trainer.active()) stop_adv_trainer();
        if (duel.active()) stop_duel();
        gear.return_feet  = player_char.feet_pos;
        gear.return_yaw   = cam_yaw_rad;
        gear.return_pitch = cam_pitch_rad;
        gear.active = true;
        gear.set_classic(classic);
        sync_player_body(); // The gear's own body, before it stands on the roof
        gear.enter(physics);
        cam_yaw_rad = cam_pitch_rad = 0.0f;
        touch.clear_ads_toggle();
    } else {
        // Back to FPS exactly where the player left it
        gear.end_flow();
        gear.active = false;
        gear_left_crouch = !gear.classic;
        if (gear.flow_save) {
            gear.flow_save = false;
            flush_settings_autosave();
        }
        physics.teleport_player(gear.return_feet);
        cam_yaw_rad   = gear.return_yaw;
        cam_pitch_rad = gear.return_pitch;
    }
    sync_player_body();
    player_char = physics.query_character_state();
    qm_state_init(&qm_state, &qm_params);
    qm_state.pos[0] = player_char.feet_pos.x;
    qm_state.pos[1] = player_char.feet_pos.y;
    qm_state.pos[2] = player_char.feet_pos.z;
    smoothed_eye_h  = player_char.eye_height;
    last_on_ground  = player_char.on_ground;
    sim_accumulator = 0.0;
    ads_toggled_on  = false;
    host_ads        = {};
    ads_amount      = 0.0f;
    fa_reset_state(&fa_state);
    reset_apex_subsystems();
}

void SandboxApp::toggle_rope_mode() {
    if (web.active) toggle_web_mode();
    if (!rope.active) {
        leave_parkour();
        if (wallride.active) toggle_wall_ride_mode();
        if (gear.active) toggle_gear_mode();
        if (pogo.active) toggle_pogo_mode();
        if (fpv_mode) toggle_fpv_mode();
        if (drill.active()) stop_drill();
        if (adv_trainer.active()) stop_adv_trainer();
        if (duel.active()) stop_duel();
        rope.return_feet  = player_char.feet_pos;
        rope.return_yaw   = cam_yaw_rad;
        rope.return_pitch = cam_pitch_rad;
        rope.enter(physics);
        cam_yaw_rad = cam_pitch_rad = 0.0f;
        touch.clear_ads_toggle();
    } else {
        // Back to FPS exactly where the player left it
        rope.active = false;
        physics.teleport_player(rope.return_feet);
        cam_yaw_rad   = rope.return_yaw;
        cam_pitch_rad = rope.return_pitch;
    }
    sync_swing_player();
}

void SandboxApp::sync_swing_player() {
    sync_player_body();
    player_char = physics.query_character_state();
    qm_state_init(&qm_state, &qm_params);
    qm_state.pos[0] = player_char.feet_pos.x;
    qm_state.pos[1] = player_char.feet_pos.y;
    qm_state.pos[2] = player_char.feet_pos.z;
    smoothed_eye_h  = player_char.eye_height;
    last_on_ground  = player_char.on_ground;
    sim_accumulator = 0.0;
    ads_toggled_on  = false;
    host_ads        = {};
    ads_amount      = 0.0f;
    fa_reset_state(&fa_state);
    reset_apex_subsystems();
}

void SandboxApp::toggle_wall_ride_mode() {
    if (!wallride.active) {
        leave_parkour();
        if (web.active) toggle_web_mode();
        if (rope.active) toggle_rope_mode();
        if (gear.active) toggle_gear_mode();
        if (pogo.active) toggle_pogo_mode();
        if (fpv_mode) toggle_fpv_mode();
        if (drill.active()) stop_drill();
        if (adv_trainer.active()) stop_adv_trainer();
        if (duel.active()) stop_duel();
        wallride.return_feet  = player_char.feet_pos;
        wallride.return_yaw   = cam_yaw_rad;
        wallride.return_pitch = cam_pitch_rad;
        wallride.enter(physics);
        cam_yaw_rad   = wall_ride_station(wallride.station).yaw_rad;
        cam_pitch_rad = 0.0f;
        touch.clear_ads_toggle();
    } else {
        // Back to FPS exactly where the player left it
        wallride.active = false;
        physics.teleport_player(wallride.return_feet);
        cam_yaw_rad   = wallride.return_yaw;
        cam_pitch_rad = wallride.return_pitch;
    }
    sync_player_body();
    player_char = physics.query_character_state();
    qm_state_init(&qm_state, &qm_params);
    qm_state.pos[0] = player_char.feet_pos.x;
    qm_state.pos[1] = player_char.feet_pos.y;
    qm_state.pos[2] = player_char.feet_pos.z;
    smoothed_eye_h  = player_char.eye_height;
    last_on_ground  = player_char.on_ground;
    sim_accumulator = 0.0;
    ads_toggled_on  = false;
    host_ads        = {};
    ads_amount      = 0.0f;
    fa_reset_state(&fa_state);
    reset_apex_subsystems();
}

#if SB_WITH_POGO
void SandboxApp::toggle_pogo_mode() {
    leave_parkour();
    if (web.active) toggle_web_mode();
    else if (rope.active) toggle_rope_mode();
    if (wallride.active) toggle_wall_ride_mode();
    if (gear.active) toggle_gear_mode();
    if (fpv_mode) toggle_fpv_mode();
    reset_apex_subsystems();
    if (!pogo.active) {
        pogo.enter(physics, cam_yaw_rad);
        sync_player_body();
        touch.clear_ads_toggle();
        ads_toggled_on = false;
        return;
    }
    // Back to FPS at the current spot, looking where the orbit camera looked
    pogo.active   = false;
    pogo.tower.active = false;
    pogo.spar = {};
    sync_player_body();
    player_char   = physics.query_character_state();
    cam_yaw_rad   = pogo.fps_yaw_rad();
    cam_pitch_rad = 0.0f;
    qm_state_init(&qm_state, &qm_params);
    qm_state.pos[0] = player_char.feet_pos.x;
    qm_state.pos[1] = player_char.feet_pos.y;
    qm_state.pos[2] = player_char.feet_pos.z;
    smoothed_eye_h  = player_char.eye_height;
    fa_reset_state(&fa_state);
}

#endif
void SandboxApp::toggle_fpv_mode() {
    if (!fpv.is_ready()) return;
    leave_parkour();
    if (web.active) toggle_web_mode();
    else if (rope.active) toggle_rope_mode();
    if (wallride.active) toggle_wall_ride_mode();
    if (gear.active) toggle_gear_mode();
    if (!fpv_mode && pogo.active) toggle_pogo_mode();
    fpv_mode = !fpv_mode;
    reset_apex_subsystems();
    if (!fpv_mode) {
        fpv.release_all_keys();
    }
    fpv.set_pilot_position(player_char.feet_pos);
    fpv.set_active_mode(fpv_mode, fpv_cam_view);
    if (fpv_mode) {
        // Freeze FPS locomotion timers cleanly on transition
        qm_state.vel[0] = qm_state.vel[1] = qm_state.vel[2] = 0.0f;
        qm_state.sliding = 0;
        qm_state.dash_timer = 0.0f;
        qm_state.wall_coyote_timer = 0.0f;
        touch.clear_ads_toggle();
    }
}

void SandboxApp::toggle_csv_logging(bool enable) {
    if (enable && !fa_csv_file) {
        if (!data_dir.empty()) {
            const char back = data_dir.back();
            fa_csv_path = data_dir + ((back == '/' || back == '\\') ? "" : "/") + "telemetry_free_aim.csv";
        } else {
            fa_csv_path = "telemetry_free_aim.csv";
        }
        fa_csv_file = std::fopen(fa_csv_path.c_str(), "w");
        if (fa_csv_file) {
            char hdr[512];
            if (fa_format_telemetry_csv_header(hdr, sizeof(hdr)) > 0) {
                std::fprintf(fa_csv_file, "%s\n", hdr);
                std::fflush(fa_csv_file);
            }
            fa_csv_logging = true;
        }
    } else if (!enable && fa_csv_file) {
        std::fclose(fa_csv_file);
        fa_csv_file = nullptr;
        fa_csv_logging = false;
    }
}

void SandboxApp::set_audio_paused(bool paused) {
    if (weapon_audio_stream) {
        if (paused) {
            SDL_PauseAudioStreamDevice(weapon_audio_stream);
            movement.audio.silence(); // Nothing left over plays on return
        } else {
            SDL_ResumeAudioStreamDevice(weapon_audio_stream);
        }
    }
    fpv.set_audio_paused(paused);
}

void SandboxApp::resume_audio_on_gesture() {
#if defined(__EMSCRIPTEN__)
    EM_ASM({
        try {
            var sdl = Module && Module['SDL3'];
            if (sdl && sdl.audioContext && sdl.audioContext.state === 'suspended') {
                sdl.audioContext.resume();
            }
        } catch (e) {}
    });
#endif
    if (weapon_audio_stream) {
        SDL_ResumeAudioStreamDevice(weapon_audio_stream);
    }
}

void SandboxApp::sync_persistent_storage() {
#if defined(__EMSCRIPTEN__)
    EM_ASM({
        try {
            if (window.__sbPersistMounted && typeof FS !== 'undefined' && FS.syncfs) {
                FS.syncfs(false, function(err) {
                    if (err) console.warn('[sandbox] IDBFS flush error:', err);
                });
            }
        } catch (e) {}
    });
#endif
}

bool SandboxApp::reload_persistent_data() {
    parkour.load(data_dir + "parkour.txt");
    const bool loaded = load_settings(false);
    load_drill_bests_csv(drill_csv_path, drill_best);
    if (adv_trainer.load_history_json(adv_history_path)) {
        adv_trainer.last_io_status = "Loaded history from " + adv_history_path;
    }
    return loaded;
}

void SandboxApp::on_enter_background() {
    if (parkour.active && parkour.phase == ParkourPhase::Running) ui_open = true;
    touch.clear_all();
    touch.clear_ads_toggle();
    input.clear_transient_state();
    edge_latch.clear();
    fpv.release_all_keys();
    set_audio_paused(true);
}

void SandboxApp::on_enter_foreground() {
    touch.clear_all();
    input.clear_transient_state();
    edge_latch.clear();
    set_audio_paused(false);
}

SandboxSettings SandboxApp::capture_settings() const {
    SandboxSettings s{};
    s.auto_fire                = weapons[0].auto_fire; // legacy keys mirror the Auto Rifle
    s.fire_rpm                 = weapons[0].rpm;
    s.gun_audio_volume         = weapon_audio.volume();
    s.gun_audio_muted          = weapon_audio.muted();
    s.hit_confirm_sound        = weapon_audio.hit_confirm_enabled();
    s.slide_boost_classic      = slide_boost_classic;
    s.controller_lurch         = controller_lurch;
    s.player_height_m          = player_height_m;
    s.movement_volume          = movement.audio.volume();
    s.movement_muted           = movement.audio.muted();
    s.hip_fire_spread          = hip_fire_spread;
    s.weapon_recoil_enabled    = weapon_recoil_enabled;
    s.pilot_gun_roll           = pilot_gun_roll;
    s.aim_assist               = assist.enabled;
    s.aim_assist_strength      = assist.strength;
    s.aim_assist_devices       = assist.devices;
    s.aim_assist_override      = assist.override_on;
    s.aim_assist_override_strength = assist.override_strength;
    s.aim_assist_overlay       = assist.overlay;
    s.aim_assist_snipers       = sniper_assist;
    s.blast_self_push          = blasts.self_push;
    s.blast_self_damage        = blasts.self_damage;
    s.blast_effects            = blasts.effects;
    s.armoured_target          = blasts.armour.on;
    s.grenades                 = nades.on;
    s.unlimited_ammo           = unlimited_ammo;
    s.grenade_selected         = nades.kind;
    s.game_stick_speeds        = assist.game_stick;
    s.game_stick_level         = assist.stick.level;
    s.tuning                   = tuning;
    s.qm_speed_scale           = qm_speed_scale;
    s.apex_game_climb          = apex_game_climb;
    s.fullscreen               = fullscreen;
    s.base_world_fovy_deg      = base_world_fovy_deg;
    s.viewmodel_fovy_deg       = viewmodel_fovy_deg;
    s.ads_vm_offset_x          = ads_vm_offset[0];
    s.ads_vm_offset_y          = ads_vm_offset[1];
    s.ads_vm_offset_z          = ads_vm_offset[2];
    s.mouse_sens_deg_per_px    = mouse_sens_deg_per_px;
    s.mouse_dpi                = mouse_dpi;
    s.mouse_invert_y           = mouse_invert_y;
    s.swap_sticks              = input.swap_sticks;
    s.steam_desktop_hint_dismissed = steam_desktop_hint_dismissed;
    s.show_hud                 = show_hud;
    s.ascii_mode               = ascii_mode;
    s.ascii_edges              = ascii_edges;
    s.ads_toggle_mode          = ads_toggle_mode;
    s.controller_bypasses_menu = controller_bypasses_menu;
    s.touch_fps_preset         = static_cast<int>(touch.fps_preset());
    s.touch_look_sens          = touch.look_sensitivity();
    s.touch_scale              = touch.controls_scale();
    s.touch_opacity            = touch.opacity();
    s.touch_left_handed        = touch.left_handed();
    s.touch_crouch_toggle      = touch.crouch_toggle();
    s.touch_ads_toggle         = touch.ads_toggle();
    s.touch_fire_drag_aim      = touch.fire_drag_aim();
    s.touch_one_tap_ads_fire   = touch.one_tap_ads_fire();
    s.touch_left_fire_button   = touch.left_fire_button();
    s.touch_release_to_fire    = touch.release_to_fire();
    s.touch_floating_stick     = touch.floating_stick();
    s.touch_layout             = touch.layout_overrides();
    {
        const TouchLookAccel& la = touch.look_accel();
        s.touch_look_accel      = la.enabled;
        s.touch_accel_threshold = la.threshold;
        s.touch_accel_amount    = la.amount;
        s.touch_accel_exponent  = la.exponent;
        s.touch_accel_max       = la.max_mult;
        s.touch_accel_vertical  = la.vertical;
        s.touch_edge_turn       = la.edge_turn;
        s.touch_edge_rate       = la.edge_rate_deg;
    }
    {
        const tpa_cfg_t& tc = input.trackpad().cfg;
        s.trackpad_aim          = tc.enabled != 0;
        s.trackpad_sens_x       = tc.sens_x;
        s.trackpad_sens_y       = tc.sens_y;
        s.trackpad_accel        = trackpad_accel_on;
        s.trackpad_accel_amount = trackpad_accel_amount;
        s.trackpad_inertia      = tc.inertia != 0;
        s.trackpad_friction     = tc.friction;
        s.trackpad_area         = static_cast<int>(tc.single_pad_area);
        s.trackpad_pad          = static_cast<int>(tc.multi_pad);
    }

    s.wa_curve                  = static_cast<int>(wa_player.stick_cfg.curve);
    s.wa_inner_deadzone         = wa_player.stick_cfg.inner_deadzone;
    s.wa_outer_deadzone         = wa_player.stick_cfg.outer_deadzone;
    s.wa_sensitivity            = wa_player.stick_cfg.sensitivity;
    s.wa_vertical_sens          = wa_player.stick_cfg.vertical_sens;
    s.wa_ads_sensitivity        = wa_player.stick_cfg.ads_sensitivity;
    s.wa_anti_deadzone          = wa_player.stick_cfg.anti_deadzone;
    s.wa_full_stick_deg_per_sec = full_stick_deg_per_sec;
    s.wa_gyro_mode              = static_cast<int>(wa_player.gyro_cfg.mode);
    s.phone_gyro_enabled        = phone_gyro_enabled;
    s.wa_gyro_space             = static_cast<int>(wa_player.gyro_cfg.space);
    s.wa_gyro_invert_pitch      = wa_player.gyro_cfg.invert_y != 0;
    s.wa_gyro_invert_yaw        = wa_player.gyro_cfg.invert_yaw != 0;
    s.wa_gyro_invert_roll       = wa_player.gyro_cfg.invert_roll != 0;
    s.wa_gyro_sensitivity       = wa_player.gyro_cfg.sensitivity;
    s.wa_gyro_vertical          = wa_player.gyro_cfg.vertical;
    s.wa_gyro_auto_calibrate    = wa_player.gyro_cfg.auto_calibrate != 0;
    s.wa_gyro_pause_with_stick  = wa_player.gyro_cfg.pause_with_stick != 0;
    s.wa_gyro_button_mode       = static_cast<int>(wa_player.gyro_cfg.button_mode);
    s.wa_gyro_button            = wa_gyro_button;
    s.wa_gyro_invert_x          = wa_player.gyro_cfg.invert_x != 0;
    s.wa_gyro_smoothing         = wa_player.gyro_cfg.smoothing;
    s.wa_gyro_tightening        = wa_player.gyro_cfg.tightening;
    s.wa_gyro_accel_preset      = static_cast<int>(wa_player.gyro_cfg.accel_preset);
    s.wa_gyro_sens_fast         = wa_player.gyro_cfg.sensitivity_fast;
    s.wa_gyro_accel_start       = wa_player.gyro_cfg.accel_start;
    s.wa_gyro_accel_full        = wa_player.gyro_cfg.accel_threshold;
    s.wa_gyro_player_relax      = wa_player.gyro_cfg.player_relax;
    s.wa_gyro_calib_prompted    = gyro_calib_prompted;
    s.wa_flick_enabled          = wa_player.flick_cfg.enabled != 0;
    s.wa_flick_threshold        = wa_player.flick_cfg.threshold;
    s.wa_flick_time             = wa_player.flick_cfg.flick_time;
    s.wa_flick_turn_smooth      = wa_player.flick_cfg.turn_smooth;
    s.wa_flick_snap             = static_cast<int>(wa_player.flick_cfg.snap);

    s.qm_preset       = static_cast<int>(qm_preset);
    s.apex_original_values = apex_original_values;
    s.apex_easy_bounce     = apex_easy_bounce;
    s.tower_best = pogo.tower.best;
    s.pogo_preset     = static_cast<int>(pogo.preset);
    s.pogo_quirks     = pogo.quirk_mask();
    s.web = web.settings;
    s.web_vehicle=web.vehicle; s.web_female=web.female; s.web_camera=web.camera;
    s.rope_preset     = static_cast<int>(rope.preset);
    s.rope_params     = rope.params;
    s.wallride_config = wallride.config;
    s.wallride_host   = wallride.host;
    s.rope_fx_camera  = rope.fx.camera_strength;
    s.rope_fx_wind    = rope.fx.wind_lines;
    s.rope_fx_volume  = rope.fx.sound.volume();
    s.rope_anim       = static_cast<int>(rope.body.style);
    s.rope_fx_line    = rope.fx.show_line;
    s.rope_fx_dust    = rope.fx.show_dust;
    s.rope_fx_marker  = rope.show_marker;
    const GearSetup mg = gear.setup(true); // The gear_ values have always been those of what is Classic now
    s.gear_preset     = mg.preset;
    s.gear_params     = mg.params;
    s.gear_markers    = mg.show_markers;
    s.gear_touch_easy = mg.touch_easy;
    s.gear_auto       = mg.auto_hooks;
    s.gear_auto_look  = mg.auto_look;
    s.gear_hook_steer = mg.hook_steer;
    s.gear_fall_brake = mg.fall_brake;
    s.gear_cable_bounce = mg.cable_bounce;
    s.gear_air_control = mg.air_control;
    s.gear_cable_control = mg.cable_control;
    s.gear_cables_pass = mg.cables_pass;
    s.gear_hooks_let_go = mg.hooks_let_go;
    s.gear_course_best[0] = mg.course_best[0];
    s.gear_course_best[1] = mg.course_best[1];
    std::copy(&mg.dummies_best[0][0], &mg.dummies_best[0][0] + 2 * MG_PRESET_COUNT, &s.gear_dummies_best[0][0]);
    s.gear_hit_pause  = mg.hit_pause;
    s.gear_release_cue = mg.release_cue;
    s.gear_anim       = mg.style;
    s.gear_fx_camera  = mg.camera_strength;
    s.gear_fx_wind    = mg.wind_lines;
    s.gear_fx_smoke   = mg.smoke;
    s.gear_fx_marks   = mg.cable_marks;
    s.gear_fx_volume  = gear.fx.sound.volume();
    s.maneuver        = gear.setup(false);
    s.maneuver_moves  = gear.moves;
    s.physics_tick_hz = physics_tick_hz;
    s.fa_preset       = static_cast<int>(fa_bank.cfg.preset);
    s.fa_force_original_aim = fa_force_original_aim;

    s.fpv_audio_volume = fpv.audio_volume;
    s.fpv_audio_muted  = fpv.audio_muted;

    s.reticle_style             = static_cast<int>(reticle.style);
    s.reticle_arm_size          = reticle.arm_size;
    s.reticle_gap               = reticle.gap;
    s.reticle_thickness         = reticle.thickness;
    s.reticle_dot_size          = reticle.dot_size;
    s.reticle_outline           = reticle.outline;
    s.reticle_outline_thickness = reticle.outline_thickness;
    s.reticle_color[0]          = reticle.color[0];
    s.reticle_color[1]          = reticle.color[1];
    s.reticle_color[2]          = reticle.color[2];
    s.reticle_opacity           = reticle.opacity;
    s.shot_ready_indicator      = reticle.shot_ready_indicator;

    s.range_dummy_enabled  = dummies.cfg.enabled;
    s.range_dummy_pattern  = static_cast<int>(dummies.cfg.pattern);
    s.range_dummy_speed    = dummies.cfg.max_speed_mps;
    s.range_dummy_jitter   = dummies.cfg.jitter;
    s.range_dummy_rows     = dummies.row_mask;
    s.range_dummy_per_row  = dummies.per_row;
    s.range_dummy_respawn_s = dummies.cfg.respawn_s;
    s.range_dummy_crouch   = dummies.cfg.crouch;
    s.range_dummy_jump     = dummies.cfg.jump;
    s.range_dummy_hp       = dummies.cfg.hp_enabled;
    s.range_dummy_seed     = static_cast<int>(dummies.cfg.seed);
    s.range_clear_lane     = range_clear_lane;
    s.range_discs_enabled       = discs.cfg.enabled;
    s.range_disc_speed          = discs.cfg.launch_speed;
    s.range_disc_angle_deg      = discs.cfg.launch_angle_deg;
    s.range_disc_gravity        = discs.cfg.gravity;
    s.range_disc_radius         = discs.cfg.radius;
    s.range_disc_interval_s     = discs.cfg.launch_interval_s;
    s.range_disc_relaunch_s     = discs.cfg.relaunch_delay_s;
    s.range_disc_angle_spread   = discs.cfg.angle_spread_deg;
    s.range_disc_speed_spread   = discs.cfg.speed_spread;
    s.range_disc_heading_spread = discs.cfg.heading_spread_deg;
    s.range_disc_max_in_flight  = discs.cfg.max_in_flight;
    s.disc_continuous_launch    = discs.cfg.continuous_launch;
    s.range_disc_interval_jitter = discs.cfg.interval_jitter_s;
    s.range_disc_launchers      = static_cast<int>(discs.cfg.launchers);
    s.range_disc_hp             = discs.cfg.max_hp;
    s.drill_type           = static_cast<int>(drill_cfg.type);
    s.drill_difficulty     = static_cast<int>(drill_cfg.difficulty);
    s.drill_seed           = static_cast<int>(drill_cfg.seed);
    s.drill_grid_alive     = drill_cfg.grid_alive;
    s.drill_duration_s     = drill_cfg.duration_s;

    s.weapon_selected = static_cast<int>(current_weapon);
    for (int i = 0; i < kEditableWeaponCount; ++i) {
        s.weapon_damage[i]   = weapons[i].damage;
        s.weapon_auto[i]     = weapons[i].auto_fire;
        s.weapon_rpm[i]      = weapons[i].rpm;
        s.weapon_ads_zoom[i] = weapons[i].ads_zoom;
        s.weapon_ads_time[i] = weapons[i].ads_time;
    }

    s.pilot_camera_tilt         = pilot_camera_tilt;
    s.movement_feedback         = movement_feedback;
    s.pilot_slide_tilt          = pilot_slide_tilt;
    s.pilot_original_values     = pilot_original_values;
    s.pilot_mantle_exact        = pilot_mantle_exact;
    s.slide_any_direction       = slide_any_direction;
    s.wall_run_free_look        = wall_run_free_look;
    s.wall_run_look_back_speed  = wall_run_look_back_speed;
    s.apex_hud_enabled          = show_apex_hud;
    s.apex_practice_mode        = apex_practice_mode;
    s.apex_slowmo_scale         = slowmo_scale;
    s.apex_traversal_enabled    = apex_traversal_cfg.enabled;
    s.apex_tr_max_rise          = apex_traversal_cfg.qt.max_rise;
    s.apex_tr_climb_speed       = apex_traversal_cfg.qt.climb_speed;
    s.apex_tr_pull_sec          = apex_traversal_cfg.qt.pull_sec;
    s.apex_tr_window_sec        = apex_traversal_cfg.qt.window_sec;
    s.apex_tr_boost_speed       = apex_traversal_cfg.qt.boost_speed;
    s.apex_tr_glide_speed       = apex_traversal_cfg.qt.glide_speed;
    s.apex_tr_launch_z          = apex_traversal_cfg.qt.launch_z;
    s.apex_superglide_assist_ms = apex_traversal_cfg.superglide_assist_ms;
    s.apex_mantle_jump_horiz    = apex_traversal_cfg.mantle_jump_horiz_speed;
    s.apex_mantle_jump_up       = apex_traversal_cfg.mantle_jump_up_speed;
    s.apex_auto_mantle          = apex_traversal_cfg.auto_mantle_on_forward;
    s.apex_course_best_sec      = apex_course.best_time_sec;
    s.apex_course_best_stim_sec = apex_course.best_stim_sec;

    s.grapple_enabled           = grapple_enabled;
    s.grapple_visuals           = show_grapple_visuals;
    s.grapple_ring_thickness    = grapple_ring_thickness;
    s.grapple_ring_size         = grapple_ring_size;
    s.grapple_scenery_only      = grapple_scenery_only;
    s.grapple_extra             = grapple_extra;
    s.pilot_skill               = static_cast<int>(pilot_skill);
    s.pilot_grapple_recharge    = pilot_gr_params.cooldown_scale;
    s.pilot_grapple_hold        = pilot_gr_params.hold_to_grapple != 0;
    s.grapple_custom_r5         = gr_preset == GR_PRESET_CUSTOM && gr_params.solver == GR_SOLVER_R5;
    s.grapple_preset            = static_cast<int>(gr_preset);
    s.grapple_max_length_m      = gr_params.max_length_m;
    s.grapple_instant_attach    = gr_params.instant_attach != 0;
    s.grapple_hold_to_grapple   = gr_params.hold_to_grapple != 0;
    s.grapple_detach_lurch      = gr_params.grapple_detach_grants_lurch != 0;
    s.grapple_debug_vectors     = show_grapple_debug_vectors;
    s.grapple_cooldown_scale    = gr_params.cooldown_scale;
    s.grapple_pull_accel        = gr_params.pull_accel;
    s.grapple_steer_accel       = gr_params.steer_accel;
    s.grapple_pull_delay        = gr_params.pull_delay_sec;
    s.grapple_swing_pull        = gr_params.swing_pull_scale;
    s.grapple_break_angle_deg   = gr_params.break_angle_deg;
    s.grapple_jump_assist_ms    = gr_params.grapple_jump_assist_sec * 1000.0f;

    s.bindings                  = input.bindings;
    if (parkour.active) keep_player_movement(s);
    keep_lesson_settings(s);
    return s;
}

void SandboxApp::apply_settings(const SandboxSettings& s, bool apply_fullscreen) {
    // Loading while parkour runs (the browser reads its storage late) changes the player's values, not the mode's
    const int in_lesson = lesson.active ? lesson.index : -1;
    if (in_lesson >= 0) leave_lesson();
    lesson.clip_speed     = std::clamp(s.lesson_clip_speed, kLessonSpeeds[0], 1.0f);
    lesson.practice_speed = std::clamp(s.lesson_practice_speed, kLessonSpeeds[0], 1.0f);
    lesson.ghost          = std::clamp(s.lesson_ghost, 0, static_cast<int>(LessonGhost::Count) - 1);
    lesson.done_bits      = s.lessons_done;
    const bool in_parkour = parkour.active;
    if (in_parkour) {
        parkour.active = false;
        restore_player_movement();
    }
    for (int i = 0; i < kEditableWeaponCount; ++i) {
        weapons[i].damage    = std::clamp(s.weapon_damage[i], 1.0f, 500.0f);
        weapons[i].auto_fire = s.weapon_auto[i];
        weapons[i].rpm       = std::clamp(s.weapon_rpm[i], 60.0f, 1500.0f);
        weapons[i].ads_zoom  = std::clamp(s.weapon_ads_zoom[i], 1.0f, 8.0f);
        weapons[i].ads_time  = std::clamp(s.weapon_ads_time[i], 0.01f, 2.0f);
    }
    tuning = s.tuning; // before the preset and the weapon, which use it
    apply_tuning();
    // Legacy auto_fire / fire_rpm keys are the Auto Rifle (equal to weapon[0] whenever both are present)
    weapons[0].auto_fire = s.auto_fire;
    weapons[0].rpm       = std::clamp(s.fire_rpm, 60.0f, 1500.0f);
    select_weapon(static_cast<WeaponId>(std::clamp(s.weapon_selected, 0, kWeaponCount - 1)));
    weapon_audio.set_volume(s.gun_audio_volume);
    weapon_audio.set_muted(s.gun_audio_muted);
    weapon_audio.set_hit_confirm_enabled(s.hit_confirm_sound);
    slide_boost_classic = s.slide_boost_classic;
    controller_lurch    = s.controller_lurch;
    player_height_m = PlayerBody::of_height(s.player_height_m).height;
    movement.audio.set_volume(s.movement_volume);
    set_movement_muted(s.movement_muted);
    hip_fire_spread       = s.hip_fire_spread;
    weapon_recoil_enabled = s.weapon_recoil_enabled;
    pilot_gun_roll        = std::clamp(s.pilot_gun_roll, 0.0f, 1.0f);
    assist.enabled        = s.aim_assist;
    assist.strength       = std::clamp(s.aim_assist_strength, 0.0f, ASST_MAX_STRENGTH);
    assist.devices        = s.aim_assist_devices;
    for (float& v : assist.devices.strength) v = std::clamp(v, 0.0f, 1.0f);
    assist.override_on       = s.aim_assist_override;
    assist.override_strength = std::clamp(s.aim_assist_override_strength, 0.0f, ASST_MAX_STRENGTH);
    assist.overlay        = s.aim_assist_overlay;
    sniper_assist         = s.aim_assist_snipers;
    blasts.self_push      = std::clamp(s.blast_self_push, 0.0f, 3.0f);
    blasts.self_damage    = s.blast_self_damage;
    blasts.effects        = std::clamp(s.blast_effects, 0.0f, 1.0f);
    blasts.armour.on      = s.armoured_target;
    nades.on              = s.grenades;
    set_unlimited_ammo(s.unlimited_ammo);
    if (nades.kind != std::clamp(s.grenade_selected, 0, GN_COUNT - 1)) nades.put_away();
    nades.kind = nades.hand.kind = std::clamp(s.grenade_selected, 0, GN_COUNT - 1);
    assist.game_stick     = s.game_stick_speeds;
    assist.stick.level    = std::clamp(s.game_stick_level, 0, LS_LEVELS - 1);
    qm_speed_scale        = std::clamp(s.qm_speed_scale, 0.5f, 2.0f);
    if (!weapon_recoil_enabled) {
        recoil_debt_deg = 0.0f;
        recoil_kick     = 0.0f;
        recoil_vel      = 0.0f;
        recoil_roll_deg = 0.0f;
    }

    if (apply_fullscreen) {
        fullscreen = s.fullscreen;
    }
    base_world_fovy_deg      = std::clamp(s.base_world_fovy_deg, 50.0f, 110.0f);
    current_world_fovy       = base_world_fovy_deg;
    viewmodel_fovy_deg       = std::clamp(s.viewmodel_fovy_deg, 35.0f, 90.0f);
    ads_vm_offset[0]         = std::clamp(s.ads_vm_offset_x, kAdsVmOffsetMinX, kAdsVmOffsetMaxX);
    ads_vm_offset[1]         = std::clamp(s.ads_vm_offset_y, kAdsVmOffsetMinY, kAdsVmOffsetMaxY);
    ads_vm_offset[2]         = std::clamp(s.ads_vm_offset_z, kAdsVmOffsetMinZ, kAdsVmOffsetMaxZ);
    mouse_sens_deg_per_px    = std::clamp(s.mouse_sens_deg_per_px, kMouseSensMin, kMouseSensMax);
    mouse_dpi                = std::clamp(s.mouse_dpi, 50.0f, 32000.0f);
    mouse_invert_y           = s.mouse_invert_y;
    input.swap_sticks        = s.swap_sticks;
    steam_desktop_hint_dismissed = s.steam_desktop_hint_dismissed;
    show_hud                 = s.show_hud;
    ascii_mode               = s.ascii_mode;
    ascii_edges              = s.ascii_edges;
    ads_toggle_mode          = s.ads_toggle_mode;
    controller_bypasses_menu = s.controller_bypasses_menu;
    touch.set_fps_preset(static_cast<TouchFpsPreset>(std::clamp(s.touch_fps_preset, 0, 1)));
    touch.set_look_sensitivity(s.touch_look_sens);
    touch.set_controls_scale(s.touch_scale);
    touch.set_opacity(s.touch_opacity);
    touch.set_left_handed(s.touch_left_handed);
    touch.set_crouch_toggle(s.touch_crouch_toggle);
    touch.set_ads_toggle(s.touch_ads_toggle);
    touch.set_fire_drag_aim(s.touch_fire_drag_aim);
    touch.set_one_tap_ads_fire(s.touch_one_tap_ads_fire);
    touch.set_left_fire_button(s.touch_left_fire_button);
    touch.set_release_to_fire(s.touch_release_to_fire);
    touch.set_floating_stick(s.touch_floating_stick);
    touch.set_layout_overrides(s.touch_layout);
    {
        TouchLookAccel la;
        la.enabled       = s.touch_look_accel;
        la.threshold     = s.touch_accel_threshold;
        la.amount        = s.touch_accel_amount;
        la.exponent      = s.touch_accel_exponent;
        la.max_mult      = s.touch_accel_max;
        la.vertical      = s.touch_accel_vertical;
        la.edge_turn     = s.touch_edge_turn;
        la.edge_rate_deg = s.touch_edge_rate;
        touch.set_look_accel(la);
    }
    {
        tpa_cfg_t& tc        = input.trackpad().cfg;
        tc.enabled           = s.trackpad_aim ? 1 : 0;
        tc.sens_x            = std::clamp(s.trackpad_sens_x, 20.0f, 600.0f);
        tc.sens_y            = std::clamp(s.trackpad_sens_y, 20.0f, 600.0f);
        trackpad_accel_on     = s.trackpad_accel;
        trackpad_accel_amount = std::clamp(s.trackpad_accel_amount, 0.005f, 0.5f);
        tc.accel.accel       = trackpad_accel_on ? trackpad_accel_amount : 0.0f;
        tc.inertia           = s.trackpad_inertia ? 1 : 0;
        tc.friction          = std::clamp(s.trackpad_friction, 0.5f, 10.0f);
        tc.single_pad_area   = static_cast<tpa_area_t>(std::clamp(s.trackpad_area, 0, TPA_AREA_COUNT - 1));
        tc.multi_pad         = static_cast<tpa_pad_pick_t>(std::clamp(s.trackpad_pad, 0, TPA_PAD_COUNT - 1));
    }

    wa_select_curve(&wa_player.stick_cfg, static_cast<wa_curve_t>(std::clamp(s.wa_curve, 0, WA_CURVE_COUNT - 1)));
    wa_player.stick_cfg.inner_deadzone = std::clamp(s.wa_inner_deadzone, 0.0f, 0.40f);
    wa_player.stick_cfg.outer_deadzone = std::clamp(s.wa_outer_deadzone, 0.10f, 1.00f);
    if (wa_player.stick_cfg.outer_deadzone < wa_player.stick_cfg.inner_deadzone + 0.05f) {
        wa_player.stick_cfg.outer_deadzone = std::min(1.0f, wa_player.stick_cfg.inner_deadzone + 0.05f);
    }
    wa_player.stick_cfg.sensitivity   = std::clamp(s.wa_sensitivity, 0.25f, 2.50f);
    wa_player.stick_cfg.vertical_sens = std::clamp(s.wa_vertical_sens, 0.25f, 2.00f);
    wa_player.stick_cfg.ads_sensitivity = std::clamp(s.wa_ads_sensitivity, 0.10f, 2.00f);
    wa_player.stick_cfg.anti_deadzone   = std::clamp(s.wa_anti_deadzone, 0.0f, 0.40f);
    full_stick_deg_per_sec            = std::clamp(s.wa_full_stick_deg_per_sec, 60.0f, 450.0f);
    wa_player.gyro_cfg.mode           = static_cast<wa_gyro_mode_t>(std::clamp(s.wa_gyro_mode, 0, WA_GYRO_COUNT - 1));
    phone_gyro_enabled                = s.phone_gyro_enabled;
    wa_player.gyro_cfg.space          = static_cast<wa_gyro_space_t>(std::clamp(s.wa_gyro_space, 0, WA_GYRO_SPACE_COUNT - 1));
    wa_player.gyro_cfg.invert_y       = s.wa_gyro_invert_pitch ? 1 : 0;
    wa_player.gyro_cfg.invert_yaw     = s.wa_gyro_invert_yaw ? 1 : 0;
    wa_player.gyro_cfg.invert_roll    = s.wa_gyro_invert_roll ? 1 : 0;
    wa_player.gyro_cfg.sensitivity    = std::clamp(s.wa_gyro_sensitivity, 0.0f, 20.0f);
    wa_player.gyro_cfg.vertical       = std::clamp(s.wa_gyro_vertical, 0.0f, 2.0f);
    wa_player.gyro_cfg.auto_calibrate = s.wa_gyro_auto_calibrate ? 1 : 0;
    wa_player.gyro_cfg.pause_with_stick = s.wa_gyro_pause_with_stick ? 1 : 0;
    wa_player.gyro_cfg.button_mode    = static_cast<wa_gyro_button_mode_t>(std::clamp(s.wa_gyro_button_mode, 0, WA_GYRO_BUTTON_COUNT - 1));
    wa_gyro_button                    = std::clamp(s.wa_gyro_button, 0, static_cast<int>(GyroButton::Count) - 1);
    wa_player.gyro_cfg.invert_x       = s.wa_gyro_invert_x ? 1 : 0;
    wa_player.gyro_cfg.smoothing      = std::clamp(s.wa_gyro_smoothing, 0.0f, 30.0f);
    wa_player.gyro_cfg.tightening     = std::clamp(s.wa_gyro_tightening, 0.0f, 30.0f);
    wa_player.gyro_cfg.accel_preset   = static_cast<wa_gyro_accel_preset_t>(std::clamp(s.wa_gyro_accel_preset, 0, WA_GYRO_ACCEL_COUNT - 1));
    wa_player.gyro_cfg.sensitivity_fast = s.wa_gyro_sens_fast;
    wa_player.gyro_cfg.accel_start    = s.wa_gyro_accel_start;
    wa_player.gyro_cfg.accel_threshold = s.wa_gyro_accel_full;
    wa_gyro_sanitize_accel(&wa_player.gyro_cfg);
    wa_player.gyro_cfg.player_relax   = std::clamp(s.wa_gyro_player_relax, 1.0f, 2.0f);
    gyro_calib_prompted               = s.wa_gyro_calib_prompted;
    wa_player.flick_cfg.enabled       = s.wa_flick_enabled ? 1 : 0;
    wa_player.flick_cfg.threshold     = std::clamp(s.wa_flick_threshold, 0.5f, 1.0f);
    wa_player.flick_cfg.flick_time    = std::clamp(s.wa_flick_time, 0.0f, 0.5f);
    wa_player.flick_cfg.turn_smooth   = std::clamp(s.wa_flick_turn_smooth, 0.0f, 0.5f);
    wa_player.flick_cfg.snap          = static_cast<wa_flick_snap_t>(std::clamp(s.wa_flick_snap, 0, WA_FLICK_SNAP_COUNT - 1));
    wa_flick_state_init(&wa_player.flick_state);

    apex_original_values = s.apex_original_values;
    apex_easy_bounce     = s.apex_easy_bounce;
    apex_game_climb      = s.apex_game_climb;
    if (pilot_original_values != s.pilot_original_values) {
        pilot_original_values = s.pilot_original_values;
        pilot_mantle_cfg      = pilot_mantle_defaults(pilot_original_values);
        tuning.apply_mantle(pilot_mantle_cfg, pilot_original_values);
    }
    pilot_mantle_exact = s.pilot_mantle_exact;
    slide_any_direction = s.slide_any_direction;
    wall_run_free_look = s.wall_run_free_look;
    wall_run_look_back_speed = std::clamp(s.wall_run_look_back_speed, 0.1f, 1.0f);
    set_qm_preset(static_cast<qm_preset_id_t>(std::clamp(s.qm_preset, 0, QM_PRESET_COUNT - 1)));
    pogo.tower.best = s.tower_best;
    pogo.set_preset(static_cast<pa_preset_id_t>(std::clamp(s.pogo_preset, 0, PA_PRESET_COUNT - 1)));
    pogo.apply_quirk_mask(std::clamp(s.pogo_quirks, 0, 255));
    web.settings = s.web;
    web.vehicle=s.web_vehicle; web.female=s.web_female; web.camera=s.web_camera;
    rope.params = s.rope_params;
    wallride.config = s.wallride_config;
    wallride.host   = s.wallride_host;
    rope.fx.camera_strength = s.rope_fx_camera;
    rope.fx.wind_lines      = s.rope_fx_wind;
    rope.fx.sound.set_volume(s.rope_fx_volume);
    rope.body.style   = static_cast<ra_style_t>(std::clamp(s.rope_anim, 0, 2));
    rope.fx.show_line = s.rope_fx_line;
    rope.fx.show_dust = s.rope_fx_dust;
    rope.show_marker  = s.rope_fx_marker;
    rope.set_preset(static_cast<rs_preset_id_t>(std::clamp(s.rope_preset, 0, RS_PRESET_COUNT - 1)));
    GearSetup mg = gear.setup(true); // Classic. Course and view stay as they are
    mg.preset          = std::clamp(s.gear_preset, 0, MG_PRESET_COUNT - 1);
    mg.params          = s.gear_params;
    mg.show_markers    = s.gear_markers;
    mg.touch_easy      = s.gear_touch_easy;
    mg.auto_hooks      = s.gear_auto;
    mg.auto_look       = s.gear_auto_look;
    mg.hook_steer      = s.gear_hook_steer;
    mg.fall_brake      = s.gear_fall_brake;
    mg.cable_bounce    = s.gear_cable_bounce;
    mg.air_control     = s.gear_air_control;
    mg.cable_control   = s.gear_cable_control;
    mg.cables_pass     = s.gear_cables_pass;
    mg.hooks_let_go    = s.gear_hooks_let_go;
    mg.release_cue     = s.gear_release_cue;
    mg.style           = std::clamp(s.gear_anim, 0, 2);
    mg.camera_strength = s.gear_fx_camera;
    mg.wind_lines      = s.gear_fx_wind;
    mg.smoke           = s.gear_fx_smoke;
    mg.cable_marks     = s.gear_fx_marks;
    mg.course_best[0]  = s.gear_course_best[0];
    mg.course_best[1]  = s.gear_course_best[1];
    std::copy(&s.gear_dummies_best[0][0], &s.gear_dummies_best[0][0] + 2 * MG_PRESET_COUNT, &mg.dummies_best[0][0]);
    mg.hit_pause       = s.gear_hit_pause;
    gear.use_setup(true, mg);
    GearSetup now = s.maneuver; // Maneuver Gear
    now.course       = gear.setup(false).course;
    now.first_person = gear.setup(false).first_person;
    gear.use_setup(false, now);
    gear.moves = s.maneuver_moves;
    gear.fx.sound.set_volume(s.gear_fx_volume);
    physics_tick_hz = (s.physics_tick_hz == 60 || s.physics_tick_hz == 240) ? s.physics_tick_hz : 120;
    fa_profile_apply_preset(&fa_bank, static_cast<fa_preset_t>(std::clamp(s.fa_preset, 0, FA_PRESET_COUNT - 1)));
    fa_force_original_aim = s.fa_force_original_aim;

    fpv.set_audio_volume(s.fpv_audio_volume);
    fpv.set_muted(s.fpv_audio_muted);

    reticle.style             = static_cast<ReticleStyle>(std::clamp(s.reticle_style, 0, static_cast<int>(ReticleStyle::Count) - 1));
    reticle.arm_size          = std::clamp(s.reticle_arm_size, 2.0f, 32.0f);
    reticle.gap               = std::clamp(s.reticle_gap, 0.0f, 100.0f);
    reticle.thickness         = std::clamp(s.reticle_thickness, 1.0f, 6.0f);
    reticle.dot_size          = std::clamp(s.reticle_dot_size, 0.0f, 8.0f);
    reticle.outline           = s.reticle_outline;
    reticle.outline_thickness = std::clamp(s.reticle_outline_thickness, 0.5f, 4.0f);
    reticle.color[0]          = std::clamp(s.reticle_color[0], 0.0f, 1.0f);
    reticle.color[1]          = std::clamp(s.reticle_color[1], 0.0f, 1.0f);
    reticle.color[2]          = std::clamp(s.reticle_color[2], 0.0f, 1.0f);
    reticle.opacity           = std::clamp(s.reticle_opacity, 0.10f, 1.00f);
    reticle.shot_ready_indicator = s.shot_ready_indicator;

    const int rows = std::clamp(s.range_dummy_rows, 0, 7);
    const int per  = std::clamp(s.range_dummy_per_row, 1, kDummyMaxPerRow);
    const bool layout_changed = dummies.cfg.seed != static_cast<uint32_t>(std::max(0, s.range_dummy_seed)) ||
                                dummies.row_mask != rows || dummies.per_row != per ||
                                range_clear_lane != s.range_clear_lane;
    dummies.cfg.enabled       = s.range_dummy_enabled;
    dummies.cfg.pattern       = static_cast<DummyPattern>(std::clamp(s.range_dummy_pattern, 0, static_cast<int>(DummyPattern::Count) - 1));
    dummies.cfg.max_speed_mps = std::clamp(s.range_dummy_speed, 0.5f, 9.0f);
    dummies.cfg.jitter        = std::clamp(s.range_dummy_jitter, 0.0f, 1.0f);
    dummies.cfg.respawn_s     = std::clamp(s.range_dummy_respawn_s, 0.0f, 10.0f);
    dummies.cfg.crouch        = s.range_dummy_crouch;
    dummies.cfg.jump          = s.range_dummy_jump;
    dummies.cfg.hp_enabled    = s.range_dummy_hp;
    dummies.cfg.seed          = static_cast<uint32_t>(std::max(0, s.range_dummy_seed));
    dummies.row_mask          = rows;
    dummies.per_row           = per;
    range_clear_lane          = s.range_clear_lane;
    if (layout_changed) reset_dummy();
    else dummies.sync_config();
    discs.cfg.enabled            = s.range_discs_enabled;
    discs.cfg.launch_speed       = std::clamp(s.range_disc_speed, kDiscMinLaunchSpeed, kDiscMaxLaunchSpeed);
    discs.cfg.launch_angle_deg   = std::clamp(s.range_disc_angle_deg, 15.0f, 80.0f);
    discs.cfg.gravity            = std::clamp(s.range_disc_gravity, kDiscMinGravity, kDiscMaxGravity);
    discs.cfg.radius             = std::clamp(s.range_disc_radius, kDiscMinRadius, kDiscMaxRadius);
    discs.cfg.launch_interval_s  = std::clamp(s.range_disc_interval_s, 0.2f, 10.0f);
    discs.cfg.relaunch_delay_s   = std::clamp(s.range_disc_relaunch_s, 0.0f, 5.0f);
    discs.cfg.angle_spread_deg   = std::clamp(s.range_disc_angle_spread, 0.0f, 20.0f);
    discs.cfg.speed_spread       = std::clamp(s.range_disc_speed_spread, 0.0f, 5.0f);
    discs.cfg.heading_spread_deg = std::clamp(s.range_disc_heading_spread, 0.0f, 25.0f);
    discs.cfg.max_in_flight      = std::clamp(s.range_disc_max_in_flight, 0, kMaxActiveDiscs);
    discs.cfg.continuous_launch  = s.disc_continuous_launch;
    discs.cfg.interval_jitter_s  = std::clamp(s.range_disc_interval_jitter, 0.0f, 5.0f);
    discs.cfg.launchers          = static_cast<DiscLaunchers>(std::clamp(s.range_disc_launchers, 0, static_cast<int>(DiscLaunchers::Count) - 1));
    discs.cfg.max_hp             = std::clamp(s.range_disc_hp, kDiscMinHp, kDiscMaxHp);
    drill_cfg.type       = static_cast<DrillType>(std::clamp(s.drill_type, 0, static_cast<int>(DrillType::Count) - 1));
    drill_cfg.difficulty = static_cast<DrillDifficulty>(std::clamp(s.drill_difficulty, 0, static_cast<int>(DrillDifficulty::Count) - 1));
    drill_cfg.seed       = static_cast<uint32_t>(std::max(0, s.drill_seed));
    drill_cfg.grid_alive = std::clamp(s.drill_grid_alive, 1, 5);
    drill_cfg.duration_s = std::clamp(s.drill_duration_s, 5.0f, 120.0f);
    update_range_lane_visibility();

    // Restore Apex traversal, Pathfinder grapple, HUD/Practice & Bindings after set_qm_preset()
    pilot_camera_tilt                         = std::clamp(s.pilot_camera_tilt, 0.0f, 1.0f);
    movement_feedback                         = s.movement_feedback;
    move_result = {};
    pilot_slide_tilt                          = std::clamp(s.pilot_slide_tilt, 0.0f, 1.0f);
    show_apex_hud                             = s.apex_hud_enabled;
    apex_practice_mode                        = s.apex_practice_mode;
    slowmo_scale                              = std::clamp(s.apex_slowmo_scale, 0.10f, 1.0f);
    apex_traversal_cfg.enabled                = s.apex_traversal_enabled;
    apex_traversal_cfg.qt.max_rise            = std::clamp(s.apex_tr_max_rise, 0.5f, 6.0f);
    apex_traversal_cfg.qt.climb_speed         = std::clamp(s.apex_tr_climb_speed, 1.0f, 12.0f);
    apex_traversal_cfg.qt.pull_sec            = std::clamp(s.apex_tr_pull_sec, 0.05f, 1.0f);
    apex_traversal_cfg.qt.window_sec          = std::clamp(s.apex_tr_window_sec, 0.02f, 0.50f);
    apex_traversal_cfg.qt.boost_speed         = std::clamp(s.apex_tr_boost_speed, 4.0f, 25.0f);
    apex_traversal_cfg.qt.glide_speed         = std::clamp(s.apex_tr_glide_speed, 4.0f, 28.0f);
    apex_traversal_cfg.qt.launch_z            = std::clamp(s.apex_tr_launch_z, 0.0f, 12.0f);
    apex_traversal_cfg.superglide_assist_ms   = std::clamp(s.apex_superglide_assist_ms, 0.0f, 80.0f);
    apex_traversal_cfg.mantle_jump_horiz_speed = std::clamp(s.apex_mantle_jump_horiz, 4.0f, 25.0f);
    apex_traversal_cfg.mantle_jump_up_speed   = std::clamp(s.apex_mantle_jump_up, 2.0f, 18.0f);
    apex_traversal_cfg.auto_mantle_on_forward = s.apex_auto_mantle;
    apex_course.best_time_sec                 = std::max(0.0f, s.apex_course_best_sec);
    apex_course.best_stim_sec                 = std::max(0.0f, s.apex_course_best_stim_sec);

    grapple_enabled = s.grapple_enabled;
    show_grapple_visuals = s.grapple_visuals;
    grapple_ring_thickness = std::clamp(s.grapple_ring_thickness, kGrappleRingMin, kGrappleRingMaxThickness);
    grapple_ring_size      = std::clamp(s.grapple_ring_size, kGrappleRingMin, kGrappleRingMaxSize);
    grapple_scenery_only = s.grapple_scenery_only;
    grapple_extra   = s.grapple_extra;
    pilot_gr_params = pilot_grapple_defaults();
    pilot_gr_params.cooldown_scale  = std::clamp(s.pilot_grapple_recharge, 0.0f, 2.0f);
    pilot_gr_params.hold_to_grapple = s.pilot_grapple_hold ? 1 : 0;
    tuning.apply_grapple(pilot_gr_params);
    pilot_skill = static_cast<PilotSkill>(std::clamp(s.pilot_skill, 0, static_cast<int>(PilotSkill::Count) - 1));
    tuning.apply_stim(stim_cfg);
    qm_stim_init(&stim);
    gr_preset = static_cast<gr_preset_id_t>(std::clamp(s.grapple_preset, 0, static_cast<int>(GR_PRESET_CUSTOM)));
    gr_params = gr_preset == GR_PRESET_CUSTOM ? grapple_defaults(GR_PRESET_APEX_PLAYGROUND)
                                               : movement_grapple_defaults(gr_preset);
    if (gr_preset == GR_PRESET_CUSTOM && s.grapple_custom_r5) gr_params_r5(&gr_params);
    gr_params.instant_attach              = s.grapple_instant_attach ? 1 : 0;
    gr_params.hold_to_grapple             = s.grapple_hold_to_grapple ? 1 : 0;
    gr_params.grapple_detach_grants_lurch = s.grapple_detach_lurch ? 1 : 0;
    gr_params.cooldown_scale              = std::clamp(s.grapple_cooldown_scale, 0.0f, 2.0f);
    if (gr_preset == GR_PRESET_CUSTOM || gr_params.solver != GR_SOLVER_R5) { // older files hold the pull of the rope that Apex had before
        gr_params.max_length_m    = std::clamp(s.grapple_max_length_m, 6.0f, 60.0f);
        gr_params.pull_accel      = std::clamp(s.grapple_pull_accel, 5.0f, 80.0f);
        gr_params.steer_accel     = std::clamp(s.grapple_steer_accel, 0.0f, 60.0f);
        gr_params.break_angle_deg = std::clamp(s.grapple_break_angle_deg, 45.0f, 180.0f);
        if (s.grapple_pull_delay >= 0.0f) gr_params.pull_delay_sec   = std::clamp(s.grapple_pull_delay, 0.0f, 0.5f);
        if (s.grapple_swing_pull >= 0.0f) gr_params.swing_pull_scale = std::clamp(s.grapple_swing_pull, 0.1f, 1.5f);
    }
    gr_params.grapple_jump_assist_sec     = std::clamp(s.grapple_jump_assist_ms, 0.0f, 120.0f) * 0.001f;
    show_grapple_debug_vectors            = s.grapple_debug_vectors;
    gr_state_init(&gr_state, &active_gr_params());

    input.bindings = s.bindings;
    if (in_parkour) {
        stash_player_movement();
        parkour.active = true;
        force_parkour_movement();
        gr_state_init(&gr_state, &active_gr_params());
    }
    if (in_lesson >= 0) enter_lesson(in_lesson);
}

bool SandboxApp::save_settings() {
    const SandboxSettings s = capture_settings();
    if (save_sandbox_settings_file(settings_path, s)) {
        settings_status = "Saved to " + settings_path;
        fullscreen_persisted = s.fullscreen;
        mark_player_prefs_persisted();
        reset_settings_autosave();
        sync_persistent_storage();
        return true;
    }
    settings_status = "Failed to save " + settings_path;
    return false;
}

std::string SandboxApp::autosave_ini() const {
    SandboxSettings s = capture_settings();
    s.fullscreen = fullscreen_persisted; // never persist a one-run --windowed / --fullscreen override
    return serialize_sandbox_settings_ini(s);
}

void SandboxApp::reset_settings_autosave() {
    autosave_saved_ini_      = autosave_ini();
    autosave_dirty_since_ms_ = 0;
}

bool SandboxApp::flush_settings_autosave() {
    if (!settings_autosave) return false;
    autosave_dirty_since_ms_ = 0;
    const std::string ini = autosave_ini();
    if (ini == autosave_saved_ini_) return false;
    SandboxSettings s = capture_settings();
    s.fullscreen = fullscreen_persisted;
    autosave_saved_ini_ = ini; // also on failure: don't retry every frame on a read-only location
    if (!save_sandbox_settings_file(settings_path, s)) {
        settings_status = "Auto-save failed: " + settings_path;
        return false;
    }
    settings_status = "Auto-saved to " + settings_path;
    mark_player_prefs_persisted();
    sync_persistent_storage();
    return true;
}

void SandboxApp::tick_settings_autosave(bool ui_item_active) {
    if (!settings_autosave) return;
    const bool ui_now = ui_open || touch_editor.active;
    const bool closed = autosave_prev_ui_open_ && !ui_now;
    autosave_prev_ui_open_ = ui_now;
    if (closed) {
        flush_settings_autosave();
        return;
    }
    if (!ui_now) return;
    const uint64_t now = SDL_GetTicks();
    if (ui_item_active) { // dragging a slider / typing: wait for the release
        autosave_dirty_since_ms_ = 0;
        return;
    }
    if (autosave_dirty_since_ms_ != 0) {
        if (now - autosave_dirty_since_ms_ >= 600) flush_settings_autosave();
        return;
    }
    if (now - autosave_last_poll_ms_ < 250) return;
    autosave_last_poll_ms_ = now;
    if (autosave_ini() != autosave_saved_ini_) autosave_dirty_since_ms_ = now;
}

bool SandboxApp::persist_player_prefs() {
    // Keep every other saved value as it is on disk (or defaults on a fresh install) and only
    // record the player's quick choices, so they stick without an explicit Save. The fullscreen
    // key keeps the last *player* choice, never a one-run --windowed / --fullscreen override.
    PlayerQuickPrefs p{};
    p.fullscreen       = fullscreen_persisted;
    p.wa_gyro_mode     = static_cast<int>(wa_player.gyro_cfg.mode);
    p.wa_flick_enabled = wa_player.flick_cfg.enabled != 0;
    p.phone_gyro       = phone_gyro_enabled;
    if (!save_player_quick_prefs(settings_path, p)) return false;
    mark_player_prefs_persisted();
    sync_persistent_storage();
    return true;
}

bool SandboxApp::persist_fullscreen_choice() {
    const bool prev = fullscreen_persisted;
    fullscreen_persisted = fullscreen;
    if (persist_player_prefs()) return true;
    fullscreen_persisted = prev;
    return false;
}

void SandboxApp::persist_player_prefs_if_changed() {
    if (static_cast<int>(wa_player.gyro_cfg.mode) != gyro_mode_persisted ||
        (wa_player.flick_cfg.enabled != 0) != flick_persisted || phone_gyro_enabled != phone_gyro_persisted) {
        if (!persist_player_prefs()) {
            mark_player_prefs_persisted(); // don't retry every frame on a read-only location
        }
    }
}

void SandboxApp::mark_player_prefs_persisted() {
    gyro_mode_persisted = static_cast<int>(wa_player.gyro_cfg.mode);
    flick_persisted     = wa_player.flick_cfg.enabled != 0;
    phone_gyro_persisted = phone_gyro_enabled;
}

// True once per player for each name. The marker lives outside the settings file: the main and test sites share that file,
// and a build that does not know a key drops it. On the web, localStorage also survives another open tab
// writing its own copy of /persist back.
static bool claim_migration(const std::string& data_dir, const char* name, const char* value) {
#if defined(__EMSCRIPTEN__)
    (void)data_dir;
    return EM_ASM_INT({
        try {
            const key = 'sb_' + UTF8ToString($0);
            const value = UTF8ToString($1);
            if (localStorage.getItem(key) === value) return 0;
            localStorage.setItem(key, value);
            return 1;
        } catch (e) {
            return 0;
        }
    }, name, value) != 0;
#else
    const std::string path = data_dir + name + ".txt";
    if (std::ifstream(path).good()) return false;
    std::ofstream out(path, std::ios::trunc);
    out << value << "\n";
    out.flush();
    return out.good(); // a read-only folder must not repeat this on every start
#endif
}

void SandboxApp::migrate_default_movement() {
    if (!claim_migration(data_dir, "default_movement", "titanfall2")) return;
    SandboxSettings s{};
    if (!load_sandbox_settings_file(settings_path, s)) return; // new player: Titanfall 2 is already the default
    s.qm_preset              = QM_PRESET_TITANFALL2;
    s.apex_hud_enabled       = true;
    s.apex_traversal_enabled = false; // Apex climbing; the pilot has its own mantle
    s.grapple_enabled        = true;
    if (save_sandbox_settings_file(settings_path, s)) sync_persistent_storage();
}

void SandboxApp::migrate_grapple_cooldown() {
    if (!claim_migration(data_dir, "default_grapple_cooldown", "none")) return;
    SandboxSettings s{};
    if (!load_sandbox_settings_file(settings_path, s)) return; // new player: no cooldown is already the default
    bool changed = false;
    for (float* scale : {&s.pilot_grapple_recharge, &s.grapple_cooldown_scale}) {
        if (std::fabs(*scale - 1.0f) > 1e-3f) continue; // the player's own value
        *scale  = 0.0f;
        changed = true;
    }
    if (changed && save_sandbox_settings_file(settings_path, s)) sync_persistent_storage();
}

void SandboxApp::migrate_pilot_gun_roll() {
    if (!claim_migration(data_dir, "default_pilot_gun_roll", "half")) return;
    SandboxSettings s{};
    if (!load_sandbox_settings_file(settings_path, s)) return; // new player: half is already the default
    if (std::fabs(s.pilot_gun_roll - 1.0f) > 1e-3f) return;    // the player's own value, or none saved
    s.pilot_gun_roll = SandboxSettings{}.pilot_gun_roll;
    if (save_sandbox_settings_file(settings_path, s)) sync_persistent_storage();
}

void SandboxApp::migrate_drill_key() {
    if (!claim_migration(data_dir, "default_drill_key", "j")) return;
    SandboxSettings s{};
    if (!load_sandbox_settings_file(settings_path, s)) return; // new player: J is already the default
    if (s.bindings.move_old_default_keys() && save_sandbox_settings_file(settings_path, s)) sync_persistent_storage();
}

bool SandboxApp::load_settings(bool apply_fullscreen) {
    SandboxSettings s = capture_settings();
    if (load_sandbox_settings_file(settings_path, s)) {
        apply_settings(s, apply_fullscreen);
        mark_player_prefs_persisted();
        reset_settings_autosave();
        settings_status = "Loaded " + settings_path;
        return true;
    }
    settings_status = "No settings file found";
    return false;
}

void SandboxApp::set_keyboard_layout(KeyboardLayout layout, bool notify_web) {
    input.bindings.apply_keyboard_layout(layout);
    rebind_action_id = -1;
#if defined(__EMSCRIPTEN__)
    if (notify_web) {
        EM_ASM({
            if (window.onSandboxKeyboardLayout) {
                window.onSandboxKeyboardLayout($0 !== 0);
            }
        }, input.bindings.is_esdf() ? 1 : 0);
    }
#else
    (void)notify_web;
#endif
}

void SandboxApp::reset_all_defaults() {
    leave_parkour();
    SandboxSettings def{};
    { // Records are no settings: they stay
        const SandboxSettings now = capture_settings();
        def.tower_best = now.tower_best;
        std::copy(std::begin(now.gear_course_best), std::end(now.gear_course_best), std::begin(def.gear_course_best));
        std::copy(&now.gear_dummies_best[0][0], &now.gear_dummies_best[0][0] + 2 * MG_PRESET_COUNT, &def.gear_dummies_best[0][0]);
        std::copy(std::begin(now.maneuver.course_best), std::end(now.maneuver.course_best), std::begin(def.maneuver.course_best));
        std::copy(&now.maneuver.dummies_best[0][0], &now.maneuver.dummies_best[0][0] + 2 * MG_PRESET_COUNT, &def.maneuver.dummies_best[0][0]);
        std::copy(&now.maneuver.flow_best[0][0][0], &now.maneuver.flow_best[0][0][0] + 6 * MG_PRESET_COUNT, &def.maneuver.flow_best[0][0][0]);
        def.apex_course_best_sec = now.apex_course_best_sec;
        def.apex_course_best_stim_sec = now.apex_course_best_stim_sec;
    }
#if defined(__EMSCRIPTEN__)
    if (touch_controls_enabled) {
        def.phone_gyro_enabled = true;
    }
#endif
    wa_player_init(&wa_player);
    apply_sandbox_wa_defaults(wa_player.stick_cfg);
    apply_sandbox_gyro_defaults(wa_player.gyro_cfg);
    wa_force_original_aim = false;
    fa_profile_bank_init(&fa_bank);
    fa_profile_apply_preset(&fa_bank, FA_PRESET_WEIGHTY);
    fa_reset_state(&fa_state);
    qm_speed_scale = 1.0f;
    ads_toggled_on = false;
    slowmo_active  = false;
    rebind_action_id = -1;
    technique_toasts.clear();
    timing_log.clear();
    timing_toast = {};
    weapon_fire.reset();
    input.reset_bindings();
    apply_settings(def, true);
    set_keyboard_layout(input.bindings.keyboard_layout, true);
    // What the menu shows but no file keeps
    hud_expanded     = !touch_controls_enabled;
    adv_trainer_cfg  = {};
    duel_cfg         = {};
    adv_settings_tag[0] = '\0';
    fa_debug_ellipse = fa_scripted_look = false;
    titanfall_only_changed = titanfall_ask_reset = false;
    if (fpv.rates_scale != 1.0f) fpv.apply_rates_scale(1.0f, false);
    fpv.rates_scale             = 1.0f;
    fpv.ui_angle_mode           = true;
    fpv.show_osd                = true;
    fpv.use_gamepad_rc          = true;
    fpv.camera_tilt_offset_deg  = 0.0f;
    fpv.set_beep_volume(0.50f);
    settings_status = "Reset all settings to defaults";
}

void SandboxApp::step_fps_aim(const InputFrame& in, float dt_sec, bool active_gameplay,
                              float touch_look_dx_deg, float touch_look_dy_deg) {
    const float raw_x = demo_stick_active ? demo_stick[0] : (active_gameplay ? in.look_stick_x : input.raw_right_stick_x());
    const float raw_y = demo_stick_active ? demo_stick[1] : (active_gameplay ? in.look_stick_y : input.raw_right_stick_y());
    const float raw_stick_mag = std::hypot(raw_x, raw_y);
    last_raw_stick[0]   = raw_x;
    last_raw_stick[1]   = raw_y;
    last_look_stick_mag = raw_stick_mag;

    if (!active_gameplay) {
        // Keep World Vertical FOV preview, gyro calibration & stick curve visualizer alive while paused in menu
        current_world_fovy = weapon_world_fovy(ads_amount);
        wa_gyro_menu_tick(&wa_player.gyro_cfg, &wa_player.gyro_state, &in.sensor, dt_sec);
        last_flick_yaw_deg = 0.0f;
        assist.reset();
        wa_stick_state_t preview_st = wa_player.stick_state;
        wa_process_stick(&wa_player.stick_cfg, &preview_st, raw_x, raw_y, dt_sec,
                         wa_force_original_aim ? 1 : 0, last_wa_stick_out);
        return;
    }

    const bool aiming_now = (ads_toggle_mode ? ads_toggled_on : in.ads_held) || in.touch_ads_held || force_ads_hold;

    // Host-owned ADS (independent of free-aim): true optical magnification blended in tan space.
    pilot.aiming = aiming_now;
    if (pilot_gun_out()) {
        // The gun owns the zoom (it cannot aim while being swapped in); this is where it will be after its step this frame
        const pg_gun* g = &pilot.data[weapon().gun];
        const bool zooming = aiming_now && pilot_state().swap_sec <= 0.0f;
        host_ads.blend = pilot_state().zoom;
        host_ads.step(zooming, dt_sec, zooming ? g->zoom_in_sec : g->zoom_out_sec);
    } else {
        host_ads.step(aiming_now, dt_sec, weapon_ads_time());
    }
    ads_amount = host_ads.amount();
    current_world_fovy = weapon_world_fovy(ads_amount);

    // Natural focal-length (0% monitor-distance) zoom sensitivity using live mid-transition FOV:
    //   k = tan(current_world_fovy / 2) / tan(base_world_fovy_deg / 2)   (== 1/M at full zoom).
    // Applied to mouse, right stick (weighty-aim), gyro, and touch look; NEVER to Flick Stick.
    // When free-aim is active, divides out free-aim's internal ads_sens so net look scale is always exact k.
    const bool  fa_active   = !fa_force_original_aim && fa_bank.cfg.preset != FA_PRESET_CLASSIC;
    const float fa_ads_next = fa_predict_ads_amount(fa_state.ads_blend, aiming_now, dt_sec, fa_bank.cfg.ads_time);
    const float look_scale  = natural_zoom_look_scale(current_world_fovy, base_world_fovy_deg,
                                                      fa_active, fa_bank.cfg.ads_sens, fa_ads_next);

    // 0. Flick Stick (optional): absolute-angle yaw flicks/turns — intentionally NOT scaled by zoom.
    const bool flick_on = wa_player.flick_cfg.enabled != 0 && !wa_force_original_aim;
    last_flick_yaw_deg = wa_process_flick(&wa_player.flick_cfg, &wa_player.flick_state,
                                          raw_x, raw_y, dt_sec, wa_force_original_aim ? 1 : 0);

    // 1. weighty-aim stick response & look acceleration (fed a centred stick in flick mode so it decays),
    //    times weighty-aim's controller ADS Sensitivity (100% at hip -> ads_sensitivity at full ADS).
    //    That multiplier stacks on the zoom-sens look_scale below; mouse / touch / gyro / Flick Stick skip it.
    //    While aim assist holds a target, look acceleration is off: it would race past the slowdown.
    wa_stick_cfg_t stick_cfg = wa_player.stick_cfg;
    if (assist.out.target >= 0) stick_cfg.boost_mode = WA_BOOST_OFF;
    float stick_rate[2] = {0.0f, 0.0f};
    wa_process_stick_ads(
        &stick_cfg,
        &wa_player.stick_state,
        flick_on ? 0.0f : raw_x,
        flick_on ? 0.0f : raw_y,
        ads_amount,
        dt_sec,
        wa_force_original_aim ? 1 : 0,
        stick_rate);
    last_wa_stick_out[0] = stick_rate[0];
    last_wa_stick_out[1] = stick_rate[1];

    // Optional repeatable scripted look pattern for A/B free-aim tuning
    float stick_deg[2] = {
        stick_rate[0] * full_stick_deg_per_sec * dt_sec,
        stick_rate[1] * full_stick_deg_per_sec * dt_sec,
    };
    float stick_defl = flick_on ? 0.0f : raw_stick_mag;
    float stick_extra_deg[2] = {0.0f, 0.0f};
    if (assist.game_stick) {
        // Titanfall 2's own speeds in place of weighty-aim's
        ls_step(&assist.stick, &assist.stick_st, flick_on ? 0.0f : raw_x, flick_on ? 0.0f : raw_y, dt_sec,
                aiming_now && (weapon().gun < 0 || pilot_state().swap_sec <= 0.0f), assist.out.target >= 0, stick_deg, stick_extra_deg);
        for (int i = 0; i < 2; ++i) stick_rate[i] = stick_deg[i];
    }
    if (fa_scripted_look) {
        const float s = fa_scripted_input_sample(static_cast<float>(sim_time_sec));
        stick_deg[0] = s * full_stick_deg_per_sec * dt_sec;
        stick_deg[1] = 0.0f;
        stick_defl   = std::fabs(s);
        stick_extra_deg[0] = stick_extra_deg[1] = 0.0f;
    }

    // 2. weighty-aim GyroWiki gyro pipeline (degrees/frame directly; never passes through stick curve)
    const int stick_moving = flick_on ? wa_flick_is_flicking(&wa_player.flick_state)
                                      : ((raw_stick_mag > 0.15f) ? 1 : 0);
    if (!gyro_aim_active()) {
        // Gyro Mode off, no gyro, or only a phone gyro without the Phone Gyro Aim opt-in: no gyro look at all
        wa_gyro_menu_tick(&wa_player.gyro_cfg, &wa_player.gyro_state, &in.sensor, dt_sec);
        last_gyro_out_deg[0] = 0.0f;
        last_gyro_out_deg[1] = 0.0f;
    } else {
        wa_process_gyro(
            &wa_player.gyro_cfg,
            &wa_player.gyro_state,
            &in.sensor,
            aiming_now ? 1 : 0,
            stick_moving,
            (gyro_button_held(in, wa_gyro_button) || in.touch_gyro_held) ? 1 : 0,
            dt_sec,
            wa_force_original_aim ? 1 : 0,
            last_gyro_out_deg);
    }
    if (!gyro_calib_prompted && wa_player.gyro_state.calibrated) gyro_calib_prompted = true;

    // 3. Raw mouse + touch look delta -> degrees (+yaw right, +pitch up; SDL mouse_dy is +down so negate)
    const float mouse_y_sign = mouse_invert_y ? 1.0f : -1.0f;
    float mouse_deg[2] = {
        (in.mouse_dx * mouse_sens_deg_per_px + touch_look_dx_deg) * look_scale,
        (in.mouse_dy * mouse_y_sign * mouse_sens_deg_per_px + touch_look_dy_deg) * look_scale,
    };

    // 3b. Aim assist changes what the stick and the other devices do, each by its own switch. Without assist their turns
    //     stay exactly as they are.
    stick_deg[0] *= look_scale;
    stick_deg[1] *= look_scale;
    asst_pointer pointers[ASST_DEVICE_COUNT] = {};
    const float  touch_look[2] = {touch_look_dx_deg - last_trackpad_deg[0], touch_look_dy_deg - last_trackpad_deg[1]}; // they arrive as one
    const float  mouse_look[2] = {in.mouse_dx * mouse_sens_deg_per_px, in.mouse_dy * mouse_y_sign * mouse_sens_deg_per_px};
    for (int i = 0; i < 2; ++i) {
        pointers[ASST_TOUCH].deg[i]    = touch_look[i] * look_scale;
        pointers[ASST_MOUSE].deg[i]    = mouse_look[i] * look_scale;
        pointers[ASST_TRACKPAD].deg[i] = last_trackpad_deg[i] * look_scale;
        pointers[ASST_GYRO].deg[i]     = last_gyro_out_deg[i] * look_scale;
    }
    for (asst_pointer& p : pointers) p.move = std::hypot(in.move_forward, in.move_right);
    pointers[ASST_TOUCH].held    = assist.touch_held;
    pointers[ASST_TOUCH].turning = assist.touch_edge;
    pointers[ASST_TRACKPAD].held = input.trackpad().out.any_down;
    const bool stick_live = std::hypot(stick_rate[0], stick_rate[1]) > 0.0f; // past the deadzone
    step_aim_assist(in, dt_sec, stick_live ? std::min(1.0f, raw_stick_mag) : 0.0f, pointers, last_flick_yaw_deg, fa_scripted_look,
                    aiming_now, stick_deg);
    for (int i = 0; i < 2; ++i)
        for (int d = ASST_TOUCH; d <= ASST_TRACKPAD; ++d) mouse_deg[i] -= pointers[d].deg[i] - assist.out.pointer_deg[d][i];
    // The extra speed at a full push goes around the slowdown, as in the game
    for (int i = 0; i < 2; ++i) stick_deg[i] += stick_extra_deg[i] * look_scale;

    // An Arc Grenade close by makes turning heavy for a moment
    if (const float slow = blasts.player_shock.strength() * blasts.player_shock.shock.turn; slow > 0.0f)
        for (int i = 0; i < 2; ++i) stick_deg[i] *= 1.0f - slow, mouse_deg[i] *= 1.0f - slow, assist.out.pointer_deg[ASST_GYRO][i] *= 1.0f - slow;

    // 4. Feed free-aim with fov_scale = tan(cur/2)/tan(hip/2) so ellipse & reticle stay screen-space consistent
    fa_input_t fin{};
    fin.stick_deg[0]           = stick_deg[0];
    fin.stick_deg[1]           = stick_deg[1];
    fin.mouse_deg[0]           = mouse_deg[0];
    fin.mouse_deg[1]           = mouse_deg[1];
    fin.gyro_deg[0]            = assist.out.pointer_deg[ASST_GYRO][0];
    fin.gyro_deg[1]            = assist.out.pointer_deg[ASST_GYRO][1];
    fin.stick_deflection       = stick_defl;
    fin.full_stick_deg_per_sec = assist.game_stick ? ls_speed_of(assist.stick.level, 0)->yaw : full_stick_deg_per_sec;
    fin.dt_sec                 = dt_sec;
    fin.aiming                 = aiming_now ? 1 : 0;
    fin.gameplay_active        = 1;
    fin.move_fraction          = std::clamp(qm_state.horiz_speed / std::max(1.0f, qm_params.max_speed), 0.0f, 1.0f);
    fin.fov_scale              = zs_focal_scale(current_world_fovy, base_world_fovy_deg);

    fa_step(&fa_bank.cfg, &fa_state, &fin, fa_force_original_aim ? 1 : 0, &fa_out);


    // Bridge angle signs: free_aim +yaw = right, qm_physics +cam_yaw_rad = left (CCW around +Z)
    cam_yaw_rad   -= fa_out.cam_delta_deg[0] * kDegToRad;
    cam_pitch_rad += fa_out.cam_delta_deg[1] * kDegToRad;
    // Flick Stick turns the camera directly (a 90-180 deg flick would only slam free-aim's
    // reticle into its deadzone edge); it is a relative delta so gyro/mouse still add on top.
    cam_yaw_rad   -= last_flick_yaw_deg * kDegToRad;
    // So does the turn aim assist adds: through free-aim it would push the reticle off the target it follows
    cam_yaw_rad   -= assist.out.turn_deg[0] * kDegToRad;
    cam_pitch_rad += assist.out.turn_deg[1] * kDegToRad;
    cam_pitch_rad  = std::clamp(cam_pitch_rad, -89.0f * kDegToRad, 89.0f * kDegToRad);

    // Optional CSV telemetry logging
    if (fa_csv_logging && fa_csv_file) {
        const float in_deg[2] = {
            stick_deg[0] + mouse_deg[0] + last_gyro_out_deg[0] + last_flick_yaw_deg,
            stick_deg[1] + mouse_deg[1] + last_gyro_out_deg[1],
        };
        const float cam_deg[2] = {-cam_yaw_rad * kRadToDeg, cam_pitch_rad * kRadToDeg};
        char row[512];
        if (fa_format_telemetry_csv_row(
                row, sizeof(row), static_cast<float>(sim_time_sec), dt_sec,
                &fa_bank.cfg, &fa_state, in_deg, &fa_out, cam_deg, current_world_fovy) > 0) {
            std::fprintf(fa_csv_file, "%s\n", row);
        }
    }
}

// Grapple direction away from a wall (cosine) that ends a wall run. Tuned.
constexpr float kReelLeaveWallDot = 0.15f;

void SandboxApp::step_movement_sounds(float dt_sec, bool audible) {
    const qm_state_t& q = qm_state;
    const bool ran = qm_stepped_; // Otherwise a grapple swing or a climb moved the player
    MoveSoundInput m{};
    m.dt        = dt_sec;
    m.on_ground = player_char.on_ground;
    m.speed     = q.horiz_speed * std::clamp(qm_speed_scale, 0.25f, 3.0f);
    m.vel_z     = q.vel[2];
    if (ran) {
        m.jumped           = q.jumped != 0;
        m.air_jumped       = q.air_jumped != 0;
        m.slide_jumped     = q.slide_jumped != 0;
        m.wall_jumped      = q.wall_jumped != 0 || q.wall_bounced != 0;
        m.boosted          = q.dash_jumped != 0;
        m.dashed           = q.dashed != 0;
        m.tap_strafed      = q.tap_strafed != 0;
        m.wall_run_started = q.wall_run_started != 0;
        m.wall_running     = q.wall_running != 0;
        m.sliding          = q.sliding != 0;
        m.slide_boosted    = q.slide_started != 0 && q.slide_boost_given > 0.0f;
        // The wall is opposite its normal; camera right is (cos, sin) of the yaw
        if (q.wall_running) m.wall_pan = -(q.wall_normal[0] * std::cos(cam_yaw_rad) + q.wall_normal[1] * std::sin(cam_yaw_rad));
    }
    m.climbing = apex_traversal.is_climbing();
    m.mantling = apex_traversal.is_mantling();
    const TraversalTechnique technique = last_traversal_result.technique;
    if (active_traversal_cfg().enabled || apex_traversal.is_active()) {
        m.boosted |= technique == TraversalTechnique::Superglide || technique == TraversalTechnique::LedgeBoost ||
                     technique == TraversalTechnique::MantleJump;
    }
    if (grapple_active()) {
        m.grapple_fired    = gr_state.just_fired != 0;
        m.grapple_attached = gr_state.just_attached != 0;
        m.grapple_released = gr_state.just_detached != 0;
        m.grapple_shooting = gr_state.phase == GR_SHOOTING;
        m.grapple_pulling  = gr_is_attached(&gr_state) != 0;
        m.rope_length      = gr_state.live_rope_len_m;
        m.boosted         |= gr_state.grapple_jumped != 0;
    }
    m.stim_started = stim.started != 0;
    m.stim_ended   = stim.ended != 0;
    m.stim_ready   = stim.ready != 0;
    m.stim_denied  = stim.denied != 0;
    movement.step(m, audible);
}

void SandboxApp::step_stim(bool pressed, float dt_sec) {
    if (!stim_chosen()) {
        qm_stim_init(&stim); // another movement or skill: nothing goes on in the background
        return;
    }
    // The module counts a pilot's 100 health; the duel can have another amount
    const float unit = duel.config().player_max_hp / 100.0f;
    duel.heal_player(unit * qm_stim_step(&stim_cfg, &stim, dt_sec, pressed ? 1 : 0, duel.player_missing_hp() / unit));
    if (stim.started) push_technique_toast("STIM", "", 0xFFB4F078u);
}

void SandboxApp::step_fps_physics(const InputFrame& in, const LatchedSubstepEdges& sub, float dt_sec) {
    qm_stepped_ = false;
    qm_params.slide_no_cooldown = slide_boost_classic || course_active() ? 0 : 1; // The player's choice, whatever preset is loaded; parkour and lessons keep the game's
    if (qm_preset == QM_PRESET_APEX_LEGENDS) {
        // Easy: the original port's reach and wait, from any wall contact instead of out of a climb
        const bool easy = apex_easy_bounce && !lesson.active;
        qm_params.wall_bounce_facing_loss = easy ? 0.0f : 0.80f;
        qm_params.wall_bounce_probe_dist  = easy ? 0.90f : 0.4318f; // 17 u
        qm_params.wall_bounce_cooldown    = easy ? 0.35f : 0.0f;
    }
    qm_params.slide_any_direction = slide_any_direction && !course_active() ? 1 : 0;
    qm_params.wall_run_free_look = wall_run_free_look && !course_active() ? 1 : 0;
    qm_params.wall_run_look_back_speed = wall_run_look_back_speed;
    pilot_mantle_cfg.wall_run_first = pilot_mantle_cfg.pilot_rules && !pilot_mantle_exact;
    const float sc = std::clamp(qm_speed_scale, 0.25f, 3.0f);
    bool sprint_held = in.sprint_held ||
        (input.bindings.auto_sprint_apex && (apex_preset_active() || pilot_preset_active()) &&
         in.move_forward > 0.1f && !in.crouch_held);
    const bool apex_rules = qm_preset == QM_PRESET_APEX_LEGENDS;
    if (apex_rules && std::hypot(in.move_forward, in.move_right) < 0.8f) sprint_held = false; // needs a nearly full stick
    // Firing or aiming a mods/pilot-guns weapon ends the sprint
    const bool gun_out = pilot_gun_out();
    pilot.sprint_asked = gun_out && sprint_held && player_char.on_ground && in.move_forward > 0.1f &&
                         (apex_preset_active() || pilot_preset_active());
    if (gun_out && pilot.out.blocks_sprint) sprint_held = false;

    // Stim: the movement below runs on a faster copy of the values while it works
    step_stim(sub.grapple_pressed, dt_sec);
    qm_params_t stim_params;
    const bool boosted = qm_stim_speed(&stim_cfg, &stim) > 1.0f;
    if (boosted) {
        stim_params = qm_params;
        qm_stim_apply(&stim_cfg, &stim, &stim_params);
    }
    const qm_params_t& move_params = boosted ? stim_params : qm_params;

    // Sync solver position with Jolt CharacterVirtual
    qm_state.pos[0] = player_char.feet_pos.x;
    qm_state.pos[1] = player_char.feet_pos.y;
    qm_state.pos[2] = player_char.feet_pos.z;

    const Vec3 blast_push = std::exchange(blasts.push, Vec3{}); // a rope, a climb or a mantle just swallows it
    const bool was_on_ground = player_char.on_ground;
    if (!last_on_ground && was_on_ground) {
        air_since_land_sec    = 0.0f;
        was_airborne_for_bhop = true;
    } else if (was_on_ground) {
        air_since_land_sec += dt_sec;
    } else {
        air_since_land_sec = 0.0f;
    }
    if (!was_on_ground && sub.jump_pressed) {
        time_since_jump_press_air = 0.0f;
    } else if (!was_on_ground && time_since_jump_press_air >= 0.0f) {
        time_since_jump_press_air += dt_sec;
        if (time_since_jump_press_air > 0.35f) time_since_jump_press_air = -1.0f;
    }

    auto finish_substep_telemetry = [&](bool update_course) {
        const float cur_spd = qm_state.horiz_speed * sc;
        const float raw_acc = (cur_spd - prev_horiz_speed) / std::max(1e-5f, dt_sec);
        horiz_accel_mps2    = horiz_accel_mps2 * 0.75f + raw_acc * 0.25f;
        prev_horiz_speed    = cur_spd;
        last_on_ground      = player_char.on_ground;

        const float eye_alpha = 1.0f - std::exp(-dt_sec * 16.0f);
        smoothed_eye_h += (player_char.eye_height - smoothed_eye_h) * eye_alpha;
        fpv.set_pilot_position(player_char.feet_pos);

        if (update_course && !course_active() && (gym.apex_playground.contains(player_char.feet_pos) || apex_course.active)) {
            apex_course.start_or_update(dt_sec, player_char.feet_pos, cur_spd, player_char.on_ground, qm_stim_active(&stim) != 0);
            if (apex_course.just_hit_checkpoint) {
                weapon_audio.trigger_hit_confirm();
            }
            if (apex_course.just_finished) {
                weapon_audio.trigger_headshot_confirm();
                char detail[64];
                std::snprintf(detail, sizeof(detail), apex_course.stim_run ? "%.2fs with Stim" : "%.2fs", apex_course.run_time_sec);
                push_technique_toast("COURSE FINISH", detail, 0xFF56F090u);
            }
        }
    };

    // -----------------------------------------------------------------------
    // Step A: Classic rope moves the player itself. Current Pathfinder and Pilot only
    // change velocity, so normal movement below keeps running.
    // -----------------------------------------------------------------------
    gr_params_t gp = active_gr_params();
    if (qm_preset != QM_PRESET_APEX_LEGENDS && gp.solver == GR_SOLVER_R5) {
        // Extra grapple and Classic keep the old rope, including its own
        // launch, damping and speed limits. Carry only player controls.
        gp = grapple_defaults(gr_preset);
        gp.cooldown_scale = gr_params.cooldown_scale;
        gp.grapple_jump_assist_sec = gr_params.grapple_jump_assist_sec;
        gp.instant_attach = gr_params.instant_attach;
        gp.hold_to_grapple = gr_params.hold_to_grapple;
        gp.grapple_detach_grants_lurch = gr_params.grapple_detach_grants_lurch;
        if (gr_preset == GR_PRESET_CUSTOM) {
            gp.max_length_m = gr_params.max_length_m;
            gp.pull_delay_sec = gr_params.pull_delay_sec;
            gp.pull_accel = gr_params.pull_accel;
            gp.steer_accel = gr_params.steer_accel;
            gp.break_angle_deg = gr_params.break_angle_deg;
            gp.swing_pull_scale = gr_params.swing_pull_scale;
        }
    }
    const bool pathfinder = grapple_active() && gp.solver == GR_SOLVER_R5;
    const bool reel = grapple_active() && gp.solver == GR_SOLVER_REEL;
    if (grapple_active()) {
        gr_input_t gr_in{};
        gr_in.dt_sec          = dt_sec;
        gr_in.pos[0]          = player_char.feet_pos.x;
        gr_in.pos[1]          = player_char.feet_pos.y;
        gr_in.pos[2]          = player_char.feet_pos.z;
        gr_in.vel[0]          = qm_state.vel[0];
        gr_in.vel[1]          = qm_state.vel[1];
        gr_in.vel[2]          = qm_state.vel[2];
        gr_in.wish_forward    = in.move_forward;
        gr_in.wish_right      = in.move_right;
        gr_in.cam_yaw_rad     = cam_yaw_rad;
        gr_in.cam_pitch_rad   = cam_pitch_rad;
        gr_in.eye_height_m    = smoothed_eye_h;
        gr_in.qm_gravity      = qm_params.gravity;
        gr_in.qm_jump_speed   = qm_params.jump_speed;
        gr_in.on_ground       = player_char.on_ground ? 1 : 0;
        gr_in.grapple_pressed = sub.grapple_pressed ? 1 : 0;
        if (reel) {
            // Seams on a wall can count as ground, and hands are busy during a mantle
            if (qm_state.wall_running) gr_in.on_ground = 0;
            if (apex_traversal.is_mantling()) gr_in.grapple_pressed = 0;
            gr_in.wall_running = qm_state.wall_running;
        }
        gr_in.grapple_held    = in.grapple_held ? 1 : 0;
        gr_in.jump_grace      = pathfinder && qm_state.coyote_timer > dt_sec;
        gr_in.jump_pressed    = sub.jump_pressed ? 1 : 0;
        gr_in.crouch_pressed  = sub.crouch_pressed ? 1 : 0;
        gr_in.crouch_held     = in.crouch_held ? 1 : 0;
        gr_in.safety_abort    = 0;
        gr_in.raycast         = &SandboxApp::grapple_ray;
        gr_in.raycast_ctx     = this;
        gr_in.target          = &SandboxApp::grapple_target_pose;
        gr_in.target_ctx      = this;

        gr_step(&gp, &gr_in, &gr_state, &gr_state);
        pull_grapple_target();

        if (gr_state.request_lurch_window != 0 && qm_params.tap_strafe_enabled != 0) {
            qm_state.tap_strafe_timer = qm_params.tap_strafe_window_sec;
        }
        if (gr_state.just_attached) {
            qm_state.wall_coyote_timer = 0.0f; // On the rope a jump is a double jump again
            if (gr_state.last_jump_grade == GR_JUMP_EARLY) {
                char msg[64];
                std::snprintf(msg, sizeof(msg), "GRAPPLE JUMP EARLY (%+.0f ms)", gr_state.last_jump_delta_ms);
                push_timing_feedback(msg, gr_state.last_jump_delta_ms, TimingGradeKind::Early);
            }
        }
        if (gr_state.grapple_jumped) {
            char det[48];
            std::snprintf(det, sizeof(det), "%.1f m/s", qm_horiz_speed(gr_state.vel) * sc);
            push_technique_toast("GRAPPLE JUMP", det, 0xFF60F0B8u);

            TimingGradeKind gk = TimingGradeKind::Good;
            if (gr_state.last_jump_grade == GR_JUMP_PERFECT)     gk = TimingGradeKind::Perfect;
            else if (gr_state.last_jump_grade == GR_JUMP_EARLY)  gk = TimingGradeKind::Early;
            else if (gr_state.last_jump_grade == GR_JUMP_LATE)   gk = TimingGradeKind::Late;
            char msg[64];
            std::snprintf(msg, sizeof(msg), "%s GRAPPLE JUMP (%+.0f ms)",
                          gr_jump_grade_name(gr_state.last_jump_grade), gr_state.last_jump_delta_ms);
            push_timing_feedback(msg, gr_state.last_jump_delta_ms, gk);
        }
        if (gr_state.just_detached) {
            const float launch_spd = qm_horiz_speed(gr_state.vel) * sc;
            if (launch_spd >= 12.0f || gr_state.peak_launch_speed_mps >= (pathfinder ? 12.0f : 13.0f)) {
                char det[48];
                std::snprintf(det, sizeof(det), "%.1f m/s", pathfinder ? launch_spd : std::max(launch_spd, gr_state.peak_launch_speed_mps));
                push_technique_toast(reel ? "GRAPPLE" : "SLINGSHOT", det, 0xFF42DCFFu);
            }
            if (gr_state.vel_modified && !reel) {
                qm_state.vel[0] = gr_state.vel[0];
                qm_state.vel[1] = gr_state.vel[1];
                qm_state.vel[2] = gr_state.vel[2];
                qm_state.sliding           = 0;
                qm_state.coyote_timer      = 0.0f;
                qm_state.jump_buffer_timer = 0.0f;
            }
        }

        if (reel || pathfinder) {
            if (gr_state.vel_modified) std::copy_n(gr_state.vel, 3, qm_state.vel);
        } else if (gr_is_attached(&gr_state)) {
            apex_traversal.reset();
            last_traversal_result = {};
            prev_tr_climbing = false;
            prev_tr_mantling = false;

            qm_state.vel[0] = gr_state.vel[0];
            qm_state.vel[1] = gr_state.vel[1];
            qm_state.vel[2] = gr_state.vel[2];
            qm_state.gravity_owed      = 0.0f; // the rope has its own gravity
            qm_state.sliding           = 0;
            qm_state.coyote_timer      = 0.0f;
            qm_state.jump_buffer_timer = 0.0f;
            qm_state.slide_cooldown    = std::max(0.0f, qm_state.slide_cooldown - dt_sec);
            qm_state.wall_bounce_timer = std::max(0.0f, qm_state.wall_bounce_timer - dt_sec);
            qm_state.tap_strafe_timer  = std::max(0.0f, qm_state.tap_strafe_timer - dt_sec);

            const Vec3 desired_vel = {qm_state.vel[0] * sc, qm_state.vel[1] * sc, qm_state.vel[2]};
            player_char = physics.step_character(desired_vel, dt_sec, in.crouch_held, true, true);

            qm_state.pos[0] = player_char.feet_pos.x;
            qm_state.pos[1] = player_char.feet_pos.y;
            qm_state.pos[2] = player_char.feet_pos.z;
            qm_state.vel[0] = player_char.velocity.x / sc;
            qm_state.vel[1] = player_char.velocity.y / sc;
            qm_state.vel[2] = player_char.velocity.z;
            qm_state.horiz_speed = qm_horiz_speed(qm_state.vel);
            if (qm_state.horiz_speed > qm_state.peak_speed) {
                qm_state.peak_speed = qm_state.horiz_speed;
            }
            finish_substep_telemetry(true);
            return;
        }
    } else if (gr_state.phase != GR_IDLE) {
        gr_state_init(&gr_state, &gp);
    }

    // -----------------------------------------------------------------------
    // Step B: Apex Traversal (Wall Climb, Mantle, Ledge Boost, Mantle Jump, Superglide)
    // -----------------------------------------------------------------------
    const ApexTraversalConfig& traversal_cfg = active_traversal_cfg();
    if (!(pathfinder && gr_is_attached(&gr_state)) && (traversal_cfg.enabled || apex_traversal.is_active())) {
        TraversalInput tr_in{};
        tr_in.wish_forward     = in.move_forward;
        tr_in.wish_right       = in.move_right;
        tr_in.cam_yaw_rad      = cam_yaw_rad;
        tr_in.sprint_held      = sprint_held;
        tr_in.jump_held        = in.jump_held;
        tr_in.jump_pressed     = sub.jump_pressed;
        tr_in.crouch_held      = in.crouch_held;
        tr_in.crouch_pressed   = sub.crouch_pressed;
        tr_in.boost_pressed    = sub.boost_pressed;
        tr_in.cancel_pressed   = false;
        tr_in.on_ground        = player_char.on_ground;
        tr_in.auto_mantle_hint = grapple_active() && (gr_state.post_detach_mantle_timer > 0.0f);

        const TraversalStepResult tr_res = apex_traversal.step(
            dt_sec, traversal_cfg, physics, qm_state, move_params, tr_in);
        last_traversal_result = tr_res;

        const bool now_climb  = apex_traversal.is_climbing();
        const bool now_mantle = apex_traversal.is_mantling();
        if (now_climb && !prev_tr_climbing) {
            push_technique_toast("CLIMB", "", 0xFF72C4FFu);
        }
        if (now_mantle && !prev_tr_mantling) {
            if (reel) gr_cancel(&gp, &gr_state);
            push_technique_toast("MANTLE", "", 0xFFA2D8FFu);
        }
        prev_tr_climbing = now_climb;
        prev_tr_mantling = now_mantle;

        if (tr_res.technique == TraversalTechnique::Superglide) {
            char det[48];
            std::snprintf(det, sizeof(det), "%.1f m/s", tr_res.launch_speed_mps * sc);
            push_technique_toast("SUPERGLIDE", det, 0xFFFFD84Cu);
        } else if (tr_res.technique == TraversalTechnique::LedgeBoost) {
            char det[48];
            std::snprintf(det, sizeof(det), "%.1f m/s", tr_res.launch_speed_mps * sc);
            push_technique_toast("LEDGE BOOST", det, 0xFF66F08Cu);
        } else if (tr_res.technique == TraversalTechnique::MantleJump) {
            char det[48];
            std::snprintf(det, sizeof(det), "%.1f m/s", tr_res.launch_speed_mps * sc);
            push_technique_toast("MANTLE JUMP", det, 0xFFD47AFFu);
        }

        if (tr_res.sg_grade != SuperglideGrade::None) {
            TimingGradeKind gk = TimingGradeKind::Warn;
            if (tr_res.sg_grade == SuperglideGrade::HitStrict)        gk = TimingGradeKind::Perfect;
            else if (tr_res.sg_grade == SuperglideGrade::HitAssisted) gk = TimingGradeKind::Good;
            else if (tr_res.sg_grade == SuperglideGrade::EarlyCrouch) gk = TimingGradeKind::Early;
            else if (tr_res.sg_grade == SuperglideGrade::LateCrouch)  gk = TimingGradeKind::Late;
            char msg[80];
            if (tr_res.sg_grade == SuperglideGrade::HitStrict) {
                std::snprintf(msg, sizeof(msg), "SUPERGLIDE! STRICT (+%.1f ms)", tr_res.sg_delta_ms);
            } else if (tr_res.sg_grade == SuperglideGrade::HitAssisted) {
                std::snprintf(msg, sizeof(msg), "SUPERGLIDE (ASSIST +%.0f ms)", tr_res.sg_delta_ms);
            } else if (tr_res.sg_grade == SuperglideGrade::SameTick || tr_res.sg_grade == SuperglideGrade::NoSprint) {
                std::snprintf(msg, sizeof(msg), "%s", superglide_grade_name(tr_res.sg_grade));
            } else {
                std::snprintf(msg, sizeof(msg), "%s (%+.0f ms)", superglide_grade_name(tr_res.sg_grade), tr_res.sg_delta_ms);
            }
            push_timing_feedback(msg, tr_res.sg_delta_ms, gk);
        }

        if (tr_res.active) {
            player_char = physics.query_character_state();
            finish_substep_telemetry(true);
            return;
        }
        if (tr_res.handoff_to_qm) {
            if (tr_res.landed_on_top) {
                player_char = physics.query_character_state();
                qm_state.pos[0] = player_char.feet_pos.x;
                qm_state.pos[1] = player_char.feet_pos.y;
                qm_state.pos[2] = player_char.feet_pos.z;
                finish_substep_telemetry(true);
                return;
            }
            blasts.push = blast_push; // the next step takes it
            // Per AIR_MOVEMENT.md: run qm_step with on_ground=0, jump_pressed=0, crouch_pressed=0, move_press=-1
            qm_input_t qin{};
            qin.dt_sec          = dt_sec;
            qin.wish_forward    = in.move_forward;
            qin.wish_right      = in.move_right;
            qin.cam_yaw_rad     = cam_yaw_rad;
            qin.cam_pitch_rad   = cam_pitch_rad;
            qin.jump_held       = in.jump_held ? 1 : 0;
            qin.jump_pressed    = 0;
            qin.crouch_held     = in.crouch_held ? 1 : 0;
            qin.crouch_pressed  = 0;
            qin.dash_pressed    = 0;
            qin.on_ground       = 0;
            qin.slope_normal[2] = 1.0f;
            qin.wall_probe      = &PhysicsWorld::qm_wall_probe_callback;
            qin.wall_probe_ctx  = &physics;
            qin.move_press      = -1;
            qm_step(&move_params, &qin, &qm_state, &qm_state);
            qm_stepped_ = true;

            const Vec3 desired_vel = {qm_state.vel[0] * sc, qm_state.vel[1] * sc, qm_state.vel[2]};
            player_char = physics.step_character(desired_vel, dt_sec, in.crouch_held, true, true);
            qm_state.pos[0] = player_char.feet_pos.x;
            qm_state.pos[1] = player_char.feet_pos.y;
            qm_state.pos[2] = player_char.feet_pos.z;
            qm_state.vel[0] = player_char.velocity.x / sc;
            qm_state.vel[1] = player_char.velocity.y / sc;
            qm_state.vel[2] = player_char.velocity.z;
            qm_state.horiz_speed = qm_horiz_speed(qm_state.vel);
            if (qm_state.horiz_speed > qm_state.peak_speed) {
                qm_state.peak_speed = qm_state.horiz_speed;
            }
            finish_substep_telemetry(true);
            return;
        }
    }

    // -----------------------------------------------------------------------
    // Step C: Normal qm_step + Jolt CharacterVirtual
    // -----------------------------------------------------------------------
    float wish_fwd = in.move_forward;
    float wish_rgt = in.move_right;
    int move_press = 0;
    if (sub.tap_strafe_w_pulse) {
        wish_fwd   = 1.0f;
        move_press = +1;
    } else if (sub.digital_move_press) {
        if (std::fabs(wish_fwd) < 1e-4f && std::fabs(wish_rgt) < 1e-4f) {
            wish_fwd = sub.digital_wish_fwd;
            wish_rgt = sub.digital_wish_rgt;
        }
        move_press = +1;
    } else if (in.analog_move_active) {
        move_press = -1;
    } else {
        move_press = 0;
    }

    if ((qm_params.ground_free_decel > 0.0f || apex_rules) && player_char.on_ground) {
        // Titanfall 2 and Apex walk faster on a half pushed stick than its share: length L counts as L * (2 - L)
        float curve = 2.0f - std::min(std::hypot(wish_fwd, wish_rgt), 1.0f);
        if (apex_rules && sprint_held) { // Apex: a sprinting stick is full from 0.8 on
            const float len = std::clamp(std::hypot(wish_fwd, wish_rgt), 1e-3f, 1.0f), full = std::min(1.0f, 1.25f * len);
            curve = full * (2.0f - full) / len;
        }
        wish_fwd *= curve;
        wish_rgt *= curve;
    }
    qm_input_t qin{};
    if (gun_out && player_char.on_ground && !qm_state.sliding) { // aiming slows the feet, never the air or a slide
        wish_fwd *= pilot.out.move_scale;
        wish_rgt *= pilot.out.move_scale;
    }
    if (const float slow = blasts.player_shock.strength() * blasts.player_shock.shock.walk; slow > 0.0f && player_char.on_ground && !qm_state.sliding) {
        wish_fwd *= 1.0f - slow;
        wish_rgt *= 1.0f - slow;
    }
    qin.dt_sec          = dt_sec;
    qin.wish_forward    = wish_fwd;
    qin.wish_right      = wish_rgt;
    qin.cam_yaw_rad     = cam_yaw_rad;
    qin.cam_pitch_rad   = cam_pitch_rad;
    qin.jump_held       = in.jump_held ? 1 : 0;
    qin.jump_pressed    = sub.jump_pressed ? 1 : 0;
    // Keep crouch locomotion consistent while physically trapped under a low tunnel ceiling
    qin.crouch_held     = (in.crouch_held || player_char.crouching) ? 1 : 0;
    if (detailed_slide_active() && qm_state.sliding) {
        // The slide itself keeps the capsule low; the solver needs the real button to see a release
        qin.crouch_held = in.crouch_held ? 1 : 0;
    }
    qin.sprint_held     = sprint_held ? 1 : 0;
    // The hook owns its release press. Parkour keeps its existing movement rules.
    qin.crouch_pressed  = sub.crouch_pressed && !parkour.active &&
                          !(grapple_active() && (gr_is_attached(&gr_state) || gr_state.just_detached)) ? 1 : 0;
    qin.dash_pressed    = sub.dash_pressed ? 1 : 0;
    qin.on_ground       = player_char.on_ground ? 1 : 0;
    if (qm_state.wall_running && player_char.on_ground) {
        // Trim and seams on a wall can register as ground contact; only a floor below ends the run
        const Vec3 above = player_char.feet_pos + Vec3{0.0f, 0.0f, 0.25f};
        const RaycastHit floor = physics.raycast_world(above, {0.0f, 0.0f, -1.0f}, 0.45f);
        qin.on_ground = (floor.hit && floor.normal.z > 0.65f) ? 1 : 0;
    }
    qin.slope_normal[0] = player_char.slope_normal.x;
    qin.slope_normal[1] = player_char.slope_normal.y;
    qin.slope_normal[2] = player_char.slope_normal.z;
    qin.wall_probe      = &PhysicsWorld::qm_wall_probe_callback;
    qin.wall_probe_ctx  = &physics;
    qin.move_press      = move_press;

    qm_params_t reel_params;
    const bool pulling = pathfinder && gr_is_attached(&gr_state) && gr_state.delay_completed;
    const bool reeling = pulling || (reel && gr_is_reeling(&gp, &gr_state));
    if (reeling) {
        reel_params = qm_params;
        reel_params.gravity *= gr_state.gravity_frac;
        reel_params.air_wish_cap  = gp.reel_air_speed;
        reel_params.air_accel_abs = pulling ? gp.steer_accel : gp.reel_air_accel;
        // A hook along the same wall keeps the run going; one out in the open pulls the player off it
        const Vec3 pull = normalize(Vec3{gr_state.pull_target[0], gr_state.pull_target[1], gr_state.pull_target[2]} - eye_position());
        if (qm_state.wall_running &&
            pull.x * qm_state.wall_normal[0] + pull.y * qm_state.wall_normal[1] > kReelLeaveWallDot) {
            qin.leave_wall = 1;
        }
    }
    if (pathfinder && gr_state.just_attached && gr_state.release_ground) {
        qm_state.coyote_timer = move_params.coyote_time_sec + gp.grapple_jump_assist_sec + dt_sec;
    }
    if ((reel || pathfinder) && gr_state.release_ground) qin.on_ground = 0;
    if (reel && gr_state.just_detached && gr_state.last_detach_reason == GR_DETACH_ARRIVAL) {
        qin.leave_wall = 1; // or the wall run would eat the hop that carries the player over the edge
    }
    // Blasts and pulls. They change the velocity after the player's own jump and steps of this tick, so neither eats the other
    const bool pushed = length_sq(blast_push) > 1e-4f, sliding_feet = blasts.slide_sec > 0.0f;
    if (qm_state.wall_running && blast_push.x * qm_state.wall_normal[0] + blast_push.y * qm_state.wall_normal[1] > 1.0f) qin.leave_wall = 1;
    if (sliding_feet) {
        if (!reeling) reel_params = move_params;
        reel_params.friction          *= 0.1f;
        reel_params.ground_decel      *= 0.1f;
        reel_params.ground_free_decel *= 0.1f;
        blasts.slide_sec = std::max(0.0f, blasts.slide_sec - dt_sec);
    }
    const bool feedback = movement_feedback_active();
    const float before_move = feedback ? qm_horiz_speed(qm_state.vel) : 0.0f;
    // R5 adds the jump to the upward speed left from hook contact. Ordinary
    // Apex jumps already carry falling velocity through the grace window.
    const bool hook_jump = pathfinder && gr_state.grapple_jumped;
    if (hook_jump) {
        if (!reeling && !sliding_feet) reel_params = move_params;
        reel_params.jump_speed = gp.grapple_jump_frac * move_params.jump_speed +
            std::max(0.0f, qm_state.vel[2] - qm_state.gravity_owed - 0.5f * dt_sec * reel_params.gravity);
    }
    qm_step(reeling || sliding_feet || hook_jump ? &reel_params : &move_params, &qin, &qm_state, &qm_state);
    const bool reported = feedback && move_result.record(qm_state, qin.on_ground && in.crouch_held,
                                                         before_move, sc, move_params.land_hop_sec);
    if (qm_state.crouch_kicked) crouch_release = true; // first contact can precede the toggle's wall context
    qm_stepped_ = true;
    bool lifted = false;
    if (pushed || !blasts.pulls.empty()) {
        float vel[3] = {qm_state.vel[0] * sc, qm_state.vel[1] * sc, qm_state.vel[2]};
        if (pushed) {
            const float push[3] = {blast_push.x, blast_push.y, blast_push.z};
            prj_push(vel, push, BlastRig::kTopSpeed);
        }
        const float mid[3] = {player_char.feet_pos.x, player_char.feet_pos.y,
                              player_char.feet_pos.z + 0.5f * (player_char.crouching ? physics.player_body().crouch : physics.player_body().height)};
        for (const BlastRig::Pull& pull : blasts.pulls) {
            const float at[3] = {pull.at.x, pull.at.y, pull.at.z};
            prj_pull_step(&pull.pull, at, mid, vel, dt_sec);
        }
        lifted = player_char.on_ground && vel[2] - qm_state.vel[2] > std::max(0.25f, pushed ? 0.0f : qm_params.gravity * dt_sec);
        if (lifted) {
            qm_state.sliding      = 0;
            qm_state.coyote_timer = 0.0f; // or a jump right after would replace the push
        }
        qm_state.vel[0] = vel[0] / sc;
        qm_state.vel[1] = vel[1] / sc;
        qm_state.vel[2] = vel[2];
        qm_state.horiz_speed = qm_horiz_speed(qm_state.vel);
    }

    // Apply optional adapter-level speed_scale without mutating qm_params presets
    const Vec3 desired_vel = {
        qm_state.vel[0] * sc,
        qm_state.vel[1] * sc,
        qm_state.vel[2],
    };

    const bool want_crouch   = in.crouch_held || (qm_state.sliding != 0);
    const bool jumping_up    = lifted || (qm_state.jumped != 0) || (qm_state.wall_bounced != 0) ||
                               qm_state.wall_running != 0 || qm_state.wall_jumped != 0 || qm_state.air_jumped != 0 ||
                               (grapple_active() && (gr_state.grapple_jumped != 0 || gr_state.release_ground != 0));
    const bool disable_stick = jumping_up || (qm_state.sliding != 0 && qm_horiz_speed(qm_state.vel) > 6.0f && !detailed_slide_active());
    player_char = physics.step_character(desired_vel, dt_sec, want_crouch, jumping_up, disable_stick);

    // Sync clipped velocity back from Jolt (unscaled horizontally) so hitting walls kills into-wall velocity
    qm_state.pos[0] = player_char.feet_pos.x;
    qm_state.pos[1] = player_char.feet_pos.y;
    qm_state.pos[2] = player_char.feet_pos.z;
    qm_state.vel[0] = player_char.velocity.x / sc;
    qm_state.vel[1] = player_char.velocity.y / sc;
    qm_state.vel[2] = player_char.velocity.z;
    qm_state.horiz_speed = qm_horiz_speed(qm_state.vel);
    if (qm_state.horiz_speed > qm_state.peak_speed) {
        qm_state.peak_speed = qm_state.horiz_speed;
    }

    // Technique detection & bhop timing feedback
    if (qm_state.slide_jumped) {
        char det[48];
        std::snprintf(det, sizeof(det), "%.1f m/s", qm_state.horiz_speed * sc);
        if (!reported) push_technique_toast("SLIDE JUMP", det, 0xFF5CE698u);
        was_airborne_for_bhop = false;
        time_since_jump_press_air = -1.0f;
    } else if (qm_state.jumped && was_airborne_for_bhop && was_on_ground && air_since_land_sec <= 0.14f) {
        if (qm_state.horiz_speed > qm_params.max_speed * 0.98f) {
            char det[48];
            std::snprintf(det, sizeof(det), "%.1f m/s", qm_state.horiz_speed * sc);
            if (!reported) push_technique_toast("BHOP", det, 0xFF70E8FFu);
        }
        float bhop_delta_ms = air_since_land_sec * 1000.0f;
        TimingGradeKind gk = TimingGradeKind::Perfect;
        if (time_since_jump_press_air >= 0.0f && time_since_jump_press_air <= qm_params.jump_buffer_sec + 0.02f) {
            bhop_delta_ms = -time_since_jump_press_air * 1000.0f;
            gk = (std::fabs(bhop_delta_ms) <= 25.0f) ? TimingGradeKind::Perfect : TimingGradeKind::Good;
        } else if (bhop_delta_ms <= 18.0f) {
            gk = TimingGradeKind::Perfect;
        } else if (bhop_delta_ms <= 45.0f) {
            gk = TimingGradeKind::Good;
        } else {
            gk = TimingGradeKind::Late;
        }
        if (!reported && (show_apex_hud || apex_practice_mode)) {
            char msg[64];
            std::snprintf(msg, sizeof(msg), "BHOP (%+.0f ms)", bhop_delta_ms);
            push_timing_feedback(msg, bhop_delta_ms, gk);
        }
        was_airborne_for_bhop = false;
        time_since_jump_press_air = -1.0f;
    }
    if (qm_state.tap_strafed) {
        char det[48];
        std::snprintf(det, sizeof(det), "%.1f m/s", qm_state.horiz_speed * sc);
        push_technique_toast("TAP STRAFE", det, 0xFF56D8FFu);
    }
    if (qm_state.wall_run_started && !reported) {
        char det[48] = "";
        if (qm_state.wall_run_count > 1) std::snprintf(det, sizeof(det), "x%d", qm_state.wall_run_count);
        push_technique_toast("WALL RUN", det, 0xFF5CB8FFu);
    }
    if (qm_state.wall_jumped && !reported) {
        char det[48];
        std::snprintf(det, sizeof(det), "%.1f m/s", qm_state.horiz_speed * sc);
        push_technique_toast("WALL JUMP", det, 0xFFFFB454u);
    }
    if (qm_state.air_jumped) {
        push_technique_toast("DOUBLE JUMP", "", 0xFFB8F07Cu);
    }
    if (qm_state.wall_bounced) {
        char det[48];
        std::snprintf(det, sizeof(det), "%.1f m/s", qm_state.horiz_speed * sc);
        push_technique_toast("WALL BOUNCE", det, 0xFFFF984Cu);
    }
    if (!player_char.on_ground) {
        was_airborne_for_bhop = true;
    }

    finish_substep_telemetry(true);
}

// One frame of the mods/pilot-guns weapon in hand. Returns the shots fired.
std::vector<AimTarget> SandboxApp::aim_targets(bool armour) const {
    std::vector<AimTarget> out;
    if (fpv_mode || pogo.active || rope.active || gear.active || drill.active() || adv_trainer.active()) return out;
    // Crouched, the game's collision box is 47 of its 72 units high
    const auto height = [](float crouch) { return kDummyStandHeight * (1.0f - std::clamp(crouch, 0.0f, 1.0f) * (25.0f / 72.0f)); };
    if (duel.active()) {
        if (duel.bot_alive()) {
            out.push_back({kDuelBotTargetId, duel.bot_feet_pos(), duel.bot_velocity(), duel.bot_zone_aim_point(DummyZone::UpperBody),
                           duel.bot_zone_aim_point(DummyZone::Head), height(duel.bot_crouch_amount()), duel.config().bot_max_hp});
        }
    } else {
        for (size_t i = 0; i < dummies.dummies.size(); ++i) {
            const StrafeDummy& d = dummies.dummies[i];
            if (!d.active()) continue;
            out.push_back({static_cast<int>(i), d.feet_pos(), d.velocity(), d.zone_aim_point(DummyZone::UpperBody),
                           d.zone_aim_point(DummyZone::Head), height(d.crouch_amount()), d.cfg.max_hp});
        }
        for (int i = 0; armour && i < ArmourTargets::kCount; ++i) {
            const ArmourTarget* t = blasts.armour.standing(i);
            if (!t) continue;
            AimTarget a{kArmourTargetId + i, t->feet(), t->velocity(), t->middle(), t->eyes(), ArmourTarget::kHeight, ArmourTarget::kMaxHp};
            a.half_width = ArmourTarget::kHalfWidth;
            a.chest_radius = 0.9f; // its body and its head, as built in armour_target.cpp
            a.head_radius = 0.45f;
            out.push_back(a);
        }
    }
    const Vec3 eye = eye_position();
    const auto clear = [&](Vec3 p) {
        const Vec3 d = p - eye;
        const float dist = length(d);
        if (dist <= 1e-3f || physics.raycast_world(eye, d * (1.0f / dist), dist).hit) return false;
        for (const LiveNade& l : nades.live) { // nobody sees through Electric Smoke
            if (!l.now.smoking) continue;
            const Vec3 c = Vec3{l.now.at[0], l.now.at[1], l.now.at[2] + 0.35f * l.now.smoke_m} - eye;
            const Vec3 near_point = d * (std::clamp(dot(c, d) / (dist * dist), 0.0f, 1.0f));
            if (length_sq(near_point - c) < l.now.smoke_m * l.now.smoke_m) return false;
        }
        return true;
    };
    for (AimTarget& t : out) {
        t.center_clear = clear(t.center());
        t.chest_clear  = clear(t.chest);
    }
    return out;
}

// Aim assist: changes the look stick's turn, and those of the other devices in assist.out.pointer_deg; assist.out.turn_deg is added to the camera by the caller.
void SandboxApp::step_aim_assist(const InputFrame& in, float dt, float look, const asst_pointer pointers[ASST_DEVICE_COUNT], float flick_deg,
                                 bool blocked, bool aiming, float stick_deg[2]) {
    asst_cfg cfg = assist.cfg;
    if (assist.game_stick) {
        cfg.cutoff_hip_deg = ls_speed_of(assist.stick.level, 0)->cutoff_deg;
        cfg.cutoff_aim_deg = ls_speed_of(assist.stick.level, 1)->cutoff_deg;
    }
    cfg.strength = !assist.enabled ? 0.0f : assist.override_on ? assist.override_strength : assist.strength;
    for (int d = 0; d < ASST_DEVICE_COUNT; ++d) cfg.device_strength[d] = !assist.devices.on[d] ? 0.0f : assist.override_on ? 1.0f : assist.devices.strength[d];
    if (weapon_assist_off()) cfg.device_strength[ASST_STICK] = 0.0f; // as in the game
    if (wa_player.flick_cfg.enabled != 0 && !wa_force_original_aim) cfg.device_strength[ASST_STICK] = 0.0f; // the stick flicks instead of aiming
    assist.targets = aim_targets(true);

    std::vector<asst_target> targets;
    for (const AimTarget& t : assist.targets) {
        const Vec3 c = t.center();
        targets.push_back({t.id, t.center_clear ? 1 : 0, {c.x, c.y, c.z},
                           t.radius(),
                           {t.velocity.x, t.velocity.y, t.velocity.z}, {t.chest.x, t.chest.y, t.chest.z}, t.chest_radius,
                           {t.head.x, t.head.y, t.head.z}, t.head_radius});
    }

    const Vec3 eye = eye_position(), fwd = current_shot_dir(), right = camera_basis_from_yaw_pitch(cam_yaw_rad, cam_pitch_rad).right;
    asst_input ai{};
    ai.dt_sec = dt;
    ai.eye[0] = eye.x;       ai.eye[1] = eye.y;       ai.eye[2] = eye.z;
    ai.forward[0] = fwd.x;   ai.forward[1] = fwd.y;   ai.forward[2] = fwd.z;
    ai.right[0] = right.x;   ai.right[1] = right.y;   ai.right[2] = right.z;
    ai.world_up[2] = 1.0f;
    for (int i = 0; i < 3; ++i) ai.velocity[i] = qm_state.vel[i] * qm_speed_scale;
    ai.view_pitch_deg = cam_pitch_rad * kRadToDeg - (pilot_gun_out() ? pilot_state().cam_deg[0] : recoil_debt_deg);
    ai.fovy_deg    = current_world_fovy;
    ai.aiming      = aiming && (weapon().gun < 0 || pilot_state().swap_sec <= 0.0f);
    ai.zoom        = host_ads.blend;
    ai.pull_from   = weapon_pull_from(weapon());
    ai.pull_to     = weapon_pull_to(weapon());
    ai.pull_class  = weapon_pull_class(weapon());
    ai.airborne    = !player_char.on_ground;
    ai.wallrunning = qm_state.wall_running;
    ai.stick_deg[0] = stick_deg[0];
    ai.stick_deg[1] = stick_deg[1];
    ai.look = look;
    ai.move = std::hypot(in.left_stick_x, in.left_stick_y);
    // What moves without assist pauses the stick's. Gyro, touch and Flick Stick turn the view by an angle: count it as a
    // mouse would at the sandbox's default sensitivity
    float loose[2] = {std::fabs(flick_deg), 0.0f}, most = 0.0f;
    for (int d = ASST_TOUCH; d < ASST_DEVICE_COUNT; ++d) {
        ai.pointer[d] = pointers[d];
        const float turn = std::max(std::fabs(pointers[d].deg[0]), std::fabs(pointers[d].deg[1]));
        if (pointers[d].held || turn > std::max(most, 5.0f * dt)) assist.last_used = d;
        most = std::max(most, turn);
        if (asst_device_on(&cfg, d)) continue;
        for (int i = 0; i < 2; ++i) loose[i] += std::fabs(pointers[d].deg[i]);
        if (d == ASST_MOUSE) ai.pointer_counts = std::max(std::fabs(in.mouse_dx), std::fabs(in.mouse_dy));
    }
    if (look > 0.05f || flick_deg != 0.0f) assist.last_used = ASST_STICK;
    ai.pointer_counts = std::max(ai.pointer_counts, std::max(loose[0], loose[1]) / SandboxSettings{}.mouse_sens_deg_per_px);
    ai.blocked = blocked || fpv_mode || pogo.active || rope.active || gear.active;
    asst_step(&cfg, &assist.st, &ai, targets.data(), static_cast<int>(targets.size()), &assist.out);
    stick_deg[0] = assist.out.stick_deg[0];
    stick_deg[1] = assist.out.stick_deg[1];
}

int SandboxApp::step_pilot_gun(float dt, const InputFrame& in, bool active) {
    const bool pad_reload = in.gp_west && static_cast<GyroButton>(wa_gyro_button) != GyroButton::West;
    pg_input gi{};
    gi.dt_sec = dt;
    if (active && !nades.busy()) { // one hand for the grenade
        gi.fire_held      = in.fire_held;
        gi.fire_pressed   = in.fire_pressed;
        gi.aim_held       = pilot.aiming;
        gi.reload_pressed = pilot.reload_asked || (pad_reload && !pilot.prev_pad_reload);
        gi.sprinting      = pilot.sprint_asked;
    }
    pilot.prev_pad_reload = pad_reload;
    pilot.reload_asked    = false;
    gi.crouched    = player_char.crouching;
    gi.airborne    = !player_char.on_ground;
    gi.wallrunning = qm_state.wall_running;
    gi.speed_mps   = qm_state.horiz_speed * qm_speed_scale;
    gi.unlimited   = ammo_unlimited();
    gi.recoil_off  = !weapon_recoil_enabled;
    gi.roll_cut    = 1.0f - pilot_gun_roll;
    for (int i = 0; i < PG_GUN_COUNT; ++i) pilot.st[i].data = &pilot.data[i];
    pg_state& st = pilot.st[weapon().gun];
    // A menu lets go of the trigger, but that is no shot
    const bool panel = ui_open || adv_report_open || adv_trends_open || duel_summary_open || weapon_list_open || touch_editor.active;
    if (!active || (panel && !pilot.panel_open)) st.charge = 0.0f;
    pilot.panel_open = panel;
    const float charge_before = st.charge;
    const pg_gun& g = pilot.data[weapon().gun];
    const float reload_before = pilot.out.reload_frac;

    // Smart Pistol: one pull fires every lock it has
    const bool smart_out = smart_pistol_out();
    if (smart_out) {
        smart.targets = aim_targets();
        std::vector<sl_target> targets;
        for (const AimTarget& t : smart.targets) {
            const Vec3 c = t.center();
            targets.push_back({t.id, t.chest_clear ? 1 : 0, 0, t.max_hp, {t.chest.x, t.chest.y, t.chest.z}, {c.x, c.y, c.z},
                               {kTargetHalfWidth, kTargetHalfWidth, 0.5f * t.height}});
        }
        const Vec3 eye = eye_position(), fwd = current_shot_dir();
        const CameraBasis b = view_basis();
        sl_input li{};
        li.dt_sec = dt;
        li.view = {{eye.x, eye.y, eye.z}, {fwd.x, fwd.y, fwd.z}, {b.right.x, b.right.y, b.right.z}, {b.up.x, b.up.y, b.up.z}};
        li.searching = active && st.swap_sec <= 0.0f && st.reload_left_sec <= 0.0f && st.ammo > 0;
        li.trigger_waiting = gi.fire_held;
        const int ev = sl_step(&smart.cfg, &smart.st, &li, targets.data(), static_cast<int>(targets.size()));
        if (ev) weapon_audio.trigger_bolt_ready((ev & SL_EV_FULL) ? 2.0f : 1.4f); // placeholder sound
        gi.volley = sl_shots(&smart.cfg, &smart.st);
    }
    if (g.needs_lock) {
        step_archer_lock(dt, active && gi.aim_held && st.swap_sec <= 0.0f && st.reload_left_sec <= 0.0f && st.ammo > 0);
        gi.locked = sl_shots(&archer.cfg, &archer.st) > 0;
    }
    pg_step(&st, &gi, &pilot.out);

    // Shots are aimed from the camera as it was at the start of the frame; the recoil lands on it after
    for (int i = 0; i < pilot.out.shot_count; ++i) {
        const pg_shot& shot = pilot.out.shots[i];
        const Vec3* at = nullptr;
        if (smart_out) {
            if (shot.burst_index == 0) sl_begin_burst(&smart.cfg, &smart.st);
            const int id = sl_burst_target(&smart.st, shot.burst_index);
            for (const AimTarget& t : smart.targets) if (id >= 0 && t.id == id) at = &t.chest;
        }
        if (pilot.data[weapon().gun].bolt_speed_u > 0.0f) fire_bolts(shot, std::max(0.0f, dt - shot.time_sec));
        else fire_hitscan(&shot, at);
        if (g.needs_lock) sl_clear(&archer.st); // every rocket needs a lock of its own
        if (smart_out && smart.st.burst_count > 0 && shot.burst_index + 1 >= smart.st.burst_count) sl_clear(&smart.st);
    }
    cam_pitch_rad = std::clamp(cam_pitch_rad + pilot.out.cam_delta_deg[0] * kDegToRad, -89.0f * kDegToRad, 89.0f * kDegToRad);
    cam_yaw_rad  -= pilot.out.cam_delta_deg[1] * kDegToRad;

    // Placeholder reload sounds: magazine out, magazine in, ready
    if (pilot.out.events & PG_EV_RELOAD_START) weapon_audio.trigger_bolt_mech(1);
    if (g.reload_round_sec <= 0.0f && reload_before >= 0.0f && reload_before < 0.55f && pilot.out.reload_frac >= 0.55f) weapon_audio.trigger_bolt_mech(3);
    if (pilot.out.events & PG_EV_RELOAD_DONE) weapon_audio.trigger_bolt_ready();
    if (pilot.out.events & PG_EV_ROUND_IN) weapon_audio.trigger_bolt_mech(3);
    if (pilot.out.events & PG_EV_OVERHEAT) weapon_audio.trigger_bolt_ready(0.5f);
    // Charging: a rising tick at each quarter, the last one when it is full
    const int step = static_cast<int>(st.charge * 4.0f + 1e-3f);
    if (g.charge_sec > 0.0f && st.charge > charge_before && step > static_cast<int>(charge_before * 4.0f + 1e-3f))
        weapon_audio.trigger_bolt_ready(0.8f + 0.3f * static_cast<float>(step));
    return pilot.out.shot_count;
}

Vec3 SandboxApp::muzzle_position() const {
    const CameraBasis b = view_basis();
    return eye_position() + b.forward * 0.45f + b.right * (0.14f * (1.0f - ads_amount)) - b.up * 0.10f;
}

void SandboxApp::show_shot(const WeaponStats& w, bool pilot_shot) {
    // Damped spring recoil kick + subtle roll & brief muzzle flash
    shot_visual_seq++;
    if (weapon_recoil_enabled) {
        const EffectiveWeaponRecoil rec = effective_weapon_recoil(w, true, ads_amount);
        const float vk = rec.viewmodel_kick;
        recoil_vel         = std::min(recoil_vel + 16.5f * vk, 22.0f * vk);
        recoil_kick        = std::min(1.15f * vk, recoil_kick + 0.35f * vk);
        if (rec.pitch_deg > 0.0f || rec.yaw_deg > 0.0f) {
            cam_pitch_rad = std::clamp(cam_pitch_rad + rec.pitch_deg * kDegToRad, -89.0f * kDegToRad, 89.0f * kDegToRad);
            recoil_debt_deg += rec.pitch_deg;
            cam_yaw_rad += spread_rng.range(-rec.yaw_deg, rec.yaw_deg) * kDegToRad;
        }
        const float roll_sign = (shot_visual_seq & 1u) ? 1.0f : -1.0f;
        if (!pilot_shot) recoil_roll_deg = roll_sign * (1.1f + 0.4f * static_cast<float>(shot_visual_seq % 3u));
    } else {
        recoil_debt_deg = 0.0f;
        recoil_kick     = 0.0f;
        recoil_vel      = 0.0f;
        recoil_roll_deg = 0.0f;
    }
    muzzle_flash_timer = 0.045f;
    muzzle_flash_angle = static_cast<float>(shot_visual_seq) * 1.17f;

    // Synthesize distinct per-weapon gunshot audio
    const pg_gun* g = w.gun >= 0 ? weapon_gun(w) : nullptr;
    if (g && g->gun_class == PG_CLASS_LAUNCHER) weapon_audio.trigger_launch(w.audio_pitch, 0.9f);
    else if (w.is_shotgun || (g && g->gun_class == PG_CLASS_SHOTGUN)) weapon_audio.trigger_shotgun_blast();
    else              weapon_audio.trigger_gunshot(w.audio_pitch, w.audio_length);
}

void SandboxApp::fire_hitscan(const pg_shot* pilot_shot, const Vec3* at) {
    const Vec3 eye = eye_position();
    const WeaponStats& w = weapon();
    // Hip-fire cone shrinks to the ADS cone as the host ADS blend rises.
    // Single-shot weapons fire dead-center (0 deg) when hip_fire_spread is OFF; Pump Shotgun keeps its pellet cone.
    const float eff_hip_spread = (w.pellet_count > 1 || hip_fire_spread) ? w.hip_spread_deg : 0.0f;
    // A mods/pilot-guns shot already has its recoil and spread in its direction.
    const float spread = pilot_shot ? 0.0f : eff_hip_spread + (w.ads_spread_deg - eff_hip_spread) * ads_amount;
    const Vec3 base_dir = at ? normalize(*at - eye) : pilot_shot
        ? shot_dir_at(fa_out.reticle_deg[0] + pilot_shot->offset_deg[1], fa_out.reticle_deg[1] + pilot_shot->offset_deg[0])
        : current_shot_dir();
    const pg_gun* blast = pilot_shot && weapon_gun(w)->cone_scale > 0.0f ? weapon_gun(w) : nullptr;
    const float max_dist = blast ? pg_cone_range_m(blast) : 180.0f;
    std::vector<bool> squarely;
    std::vector<Vec3> blast_rays;
    if (blast) blast_rays = blast_dirs(eye, base_dir, *blast, pilot_shot->spread_deg, squarely);
    const int pellets = blast ? static_cast<int>(blast_rays.size()) : std::max(1, w.pellet_count);
    // The weapon as it counts for one pellet: a target that a cone blast only grazes takes less
    WeaponStats grazing = w;
    if (blast) grazing.extra_range_m = blast->cone_graze_u * PG_METERS_PER_UNIT;
    auto pellet_weapon = [&](int p) -> const WeaponStats& { return blast && !squarely[static_cast<size_t>(p)] ? grazing : w; };
    const Vec3 muzzle_world = muzzle_position();

    std::vector<Vec3> pellet_dirs(static_cast<size_t>(pellets));
    std::vector<RaycastHit> world_hits(static_cast<size_t>(pellets));
    std::vector<float> world_dists(static_cast<size_t>(pellets));
    for (int p = 0; p < pellets; ++p) {
        pellet_dirs[static_cast<size_t>(p)] = blast ? blast_rays[static_cast<size_t>(p)] : apply_spread(base_dir, spread, spread_rng);
        world_hits[static_cast<size_t>(p)] = physics.raycast_hitscan(eye, pellet_dirs[static_cast<size_t>(p)], max_dist, gym.targets);
        world_dists[static_cast<size_t>(p)] = world_hits[static_cast<size_t>(p)].hit ? world_hits[static_cast<size_t>(p)].distance : max_dist;
    }

    if (blast) { // The pellets you see are only for show, as in the game
        for (int i = 0; i < 8; ++i) {
            const Vec3 dir = apply_spread(base_dir, 2.0f * pg_cone_half_deg(blast, pilot_shot->spread_deg), spread_rng);
            const RaycastHit wall = physics.raycast_world(eye, dir, 180.0f);
            tracers.push_back({muzzle_world, eye + dir * (wall.hit ? wall.distance : 180.0f), false, 0.12f, 0.12f});
        }
    }
    if (pilot_shot && weapon_gun(w)->charge_sec > 0.0f)
        shot_beams.push_back({{muzzle_world, eye + pellet_dirs[0] * world_dists[0], 0.05f, {1.0f, 0.55f, 0.18f}, 1.0f}, 0.22f, 0.22f});

    int   pellets_hit_total = 0;
    int   pellets_hit_dummy = 0;
    int   pellets_head      = 0;
    float dummy_total_dmg   = 0.0f;
    float dummy_first_dist  = 0.0f;
    bool  dummy_any_killed  = false;
    float dummy_kill_ttk    = 0.0f;
    DummyZone dummy_best_zone = DummyZone::LowerLimbs;
    int   last_classic_id   = -1;
    float last_classic_dist = 0.0f;
    // Clay discs: pellets are collected first, then each disc takes the sum of its pellets once per trigger pull
    struct DiscPellet { int index; float damage; float dist; Vec3 point; };
    std::vector<DiscPellet> disc_pellets;
    int   disc_pellets_hit  = 0;
    int   armour_hits       = 0; // the armoured targets: a hit there is no practice, so it stays out of the statistics
    struct ArmourHit { bool hit; float damage, dist; };
    std::array<ArmourHit, ArmourTargets::kCount> armour_hit{};
    bool  disc_any_broke    = false;
    DiscDamageResult disc_fb{};
    bool  any_world_hit     = false;
    float first_world_dist  = max_dist;
    AdvShotFeedback adv_fb{};
    DuelPlayerShotFeedback duel_fb{};

    if (drill.active()) {
        std::vector<float> d_dists;
        std::vector<int>   d_indices;
        if (pellets == 1) {
            const float dd = drill.raycast(eye, pellet_dirs[0], world_dists[0]);
            const int idx = drill.on_shot(eye, pellet_dirs[0], world_dists[0]);
            const bool hit_d = idx >= 0;
            if (hit_d) pellets_hit_total = 1;
            const float near_d = (hit_d && dd >= 0.0f) ? dd : world_dists[0];
            const Vec3 end_pt = (hit_d || world_hits[0].hit) ? (eye + pellet_dirs[0] * near_d) : (eye + pellet_dirs[0] * max_dist);
            tracers.push_back({muzzle_world, end_pt, hit_d, 0.12f, 0.12f});
        } else {
            pellets_hit_total = drill.on_shot_pellets(eye, pellet_dirs, world_dists, &d_dists, &d_indices);
            for (int p = 0; p < pellets; ++p) {
                const bool hit_d = d_indices[static_cast<size_t>(p)] >= 0;
                const float near_d = (hit_d && d_dists[static_cast<size_t>(p)] >= 0.0f)
                    ? d_dists[static_cast<size_t>(p)] : world_dists[static_cast<size_t>(p)];
                const Vec3 end_pt = (hit_d || world_hits[static_cast<size_t>(p)].hit)
                    ? (eye + pellet_dirs[static_cast<size_t>(p)] * near_d) : (eye + pellet_dirs[static_cast<size_t>(p)] * max_dist);
                tracers.push_back({muzzle_world, end_pt, hit_d, 0.11f, 0.11f});
            }
        }
    } else if (duel.active()) {
        std::vector<float> b_dists;
        std::vector<bool>  b_hits;
        const float player_spd = qm_state.horiz_speed * qm_speed_scale;
        duel_fb = duel.on_player_shot_pellets(
            range_sim_time, eye, pellet_dirs, world_dists,
            static_cast<int>(current_weapon), pellet_weapon(0), player_spd, &b_dists, &b_hits);
        for (int p = 0; p < pellets; ++p) {
            const bool hit_b = (static_cast<size_t>(p) < b_hits.size()) && b_hits[static_cast<size_t>(p)];
            if (hit_b) pellets_hit_total++;
            const float near_d = (hit_b && static_cast<size_t>(p) < b_dists.size() && b_dists[static_cast<size_t>(p)] >= 0.0f)
                ? b_dists[static_cast<size_t>(p)] : world_dists[static_cast<size_t>(p)];
            const Vec3 end_pt = (hit_b || world_hits[static_cast<size_t>(p)].hit)
                ? (eye + pellet_dirs[static_cast<size_t>(p)] * near_d) : (eye + pellet_dirs[static_cast<size_t>(p)] * max_dist);
            tracers.push_back({muzzle_world, end_pt, hit_b, 0.12f, 0.12f, false});
        }
    } else if (adv_trainer.active()) {
        std::vector<float> a_dists;
        std::vector<bool>  a_hits;
        const float dmg_nom = weapon_damage_at_distance(w, adv_trainer.config().distance_m);
        const float player_spd = qm_state.horiz_speed * qm_speed_scale;
        adv_fb = adv_trainer.on_shot_pellets(
            range_sim_time, eye, pellet_dirs, world_dists,
            static_cast<int>(current_weapon), dmg_nom, player_spd, &a_dists, &a_hits);
        for (int p = 0; p < pellets; ++p) {
            const bool hit_a = (static_cast<size_t>(p) < a_hits.size()) && a_hits[static_cast<size_t>(p)];
            if (hit_a) pellets_hit_total++;
            const float near_d = (hit_a && static_cast<size_t>(p) < a_dists.size() && a_dists[static_cast<size_t>(p)] >= 0.0f)
                ? a_dists[static_cast<size_t>(p)] : world_dists[static_cast<size_t>(p)];
            const Vec3 end_pt = (hit_a || world_hits[static_cast<size_t>(p)].hit)
                ? (eye + pellet_dirs[static_cast<size_t>(p)] * near_d) : (eye + pellet_dirs[static_cast<size_t>(p)] * max_dist);
            tracers.push_back({muzzle_world, end_pt, hit_a, 0.12f, 0.12f});
        }
    } else {
        for (int p = 0; p < pellets; ++p) {
            const Vec3& dir = pellet_dirs[static_cast<size_t>(p)];
            RaycastHit hit = world_hits[static_cast<size_t>(p)];
            float nearest = world_dists[static_cast<size_t>(p)];
            int hit_dummy_idx = -1;
            const DummyHit dhit = dummies.raycast(eye, dir, nearest, &hit_dummy_idx);
            bool tracer_target = false;
            // Clay discs fly in their own air space; still take whichever is nearer along the ray
            const DiscHit disc_hit = discs_active()
                ? discs.raycast(eye, dir, (dhit.hit && hit_dummy_idx >= 0) ? dhit.distance : nearest) : DiscHit{};

            int armour_i = 0;
            const float armour_at = blasts.armour.raycast(eye, dir, disc_hit.hit ? disc_hit.distance : (dhit.hit && hit_dummy_idx >= 0) ? dhit.distance : nearest, &armour_i);

            if (armour_at >= 0.0f) {
                armour_hits++;
                ArmourHit& on = armour_hit[static_cast<size_t>(armour_i)];
                on.hit = true;
                on.dist = armour_at;
                if (weapon_gun(w) && w.gun >= 0) on.damage += pg_armour_damage(weapon_gun(w), armour_at);
                tracers.push_back({muzzle_world, eye + dir * armour_at, true, 0.12f, 0.12f});
                continue;
            } else if (disc_hit.hit) {
                // Same per-weapon damage as against a dummy's body (weapon falloff x the dummies' upper-body multiplier)
                nearest = disc_hit.distance;
                tracer_target = true;
                pellets_hit_total++;
                disc_pellets_hit++;
                disc_pellets.push_back({disc_hit.index,
                                        weapon_damage_at_distance(pellet_weapon(p), disc_hit.distance) *
                                            weapon_zone_mult(pellet_weapon(p), false, disc_hit.distance, dummies.cfg.upper_mult),
                                        disc_hit.distance, disc_hit.point});
                const Vec3 end_pt = eye + dir * nearest;
                tracers.push_back({muzzle_world, end_pt, true, 0.12f, 0.12f});
                continue;
            } else if (dhit.hit && hit_dummy_idx >= 0) {
                nearest = dhit.distance;
                hit.target_id = -1;
                tracer_target = true;
                pellets_hit_total++;
                pellets_hit_dummy++;
                last_hit_dummy = hit_dummy_idx;
                if (pellets_hit_dummy == 1) dummy_first_dist = dhit.distance;
                StrafeDummy& dummy = dummies.dummies[static_cast<size_t>(hit_dummy_idx)];
                const float dmg_at_dist = dummy_base_damage(pellet_weapon(p), dummy, dhit.zone, dhit.distance);
                const DummyShotResult r = dummy.apply_hit(dhit, dmg_at_dist, static_cast<int>(current_weapon));
                dummy_total_dmg += r.damage;
                if (static_cast<int>(r.zone) < static_cast<int>(dummy_best_zone)) dummy_best_zone = r.zone;
                if (r.zone == DummyZone::Head) pellets_head++;
                if (r.killed) {
                    dummy_any_killed = true;
                    dummy_kill_ttk = r.ttk_s;
                    last_dummy_ttk_s = r.ttk_s;
                }
            } else if (hit.target_id >= 0) {
                tracer_target = true;
                pellets_hit_total++;
                last_classic_id = hit.target_id;
                last_classic_dist = hit.distance;
                for (auto& t : gym.targets) {
                    if (t.id == hit.target_id) {
                        t.hit_flash_timer = 0.22f;
                        t.hit_count++;
                        break;
                    }
                }
            } else if (hit.hit) {
                if (!any_world_hit) first_world_dist = hit.distance;
                any_world_hit = true;
            }

            const bool any_h = dhit.hit || hit.hit;
            const Vec3 end_pt = any_h ? (eye + dir * nearest) : (eye + dir * max_dist);
            tracers.push_back({muzzle_world, end_pt, tracer_target, 0.12f, 0.12f});
        }

        // Apply disc damage: one hit per disc per trigger pull, highest index first (a break removes the disc)
        if (!disc_pellets.empty()) {
            std::sort(disc_pellets.begin(), disc_pellets.end(),
                      [](const DiscPellet& a, const DiscPellet& b) { return a.index > b.index; });
            for (size_t i = 0; i < disc_pellets.size();) {
                const int idx = disc_pellets[i].index;
                float dmg = 0.0f;
                Vec3 point = disc_pellets[i].point;
                float best = disc_pellets[i].dist;
                for (; i < disc_pellets.size() && disc_pellets[i].index == idx; ++i) {
                    dmg += disc_pellets[i].damage;
                    if (disc_pellets[i].dist < best) {
                        best = disc_pellets[i].dist;
                        point = disc_pellets[i].point;
                    }
                }
                const DiscDamageResult r = discs.damage_disc(idx, dmg, eye, point);
                if (!r.valid) continue;
                if (r.broke) disc_any_broke = true;
                // Toast reports the break if any disc broke, otherwise the most damaged disc
                if (!disc_fb.valid || (r.broke && !disc_fb.broke) || (r.broke == disc_fb.broke && r.damage > disc_fb.damage)) {
                    disc_fb = r;
                }
            }
        }
    }

    show_shot(w, pilot_shot != nullptr);

    // Stats count a trigger pull once (hit = any pellet hit), and also track per-pellet hit %
    const bool hit_target = pellets_hit_total > 0;
    if (hit_target || (armour_hits == 0 && !aimed_at_armour(base_dir))) aim_stats.record_shot(hit_target, pellets, pellets_hit_total);
    hit_marker_headshot = false;
    for (int i = 0; i < ArmourTargets::kCount; ++i)
        if (const ArmourHit& on = armour_hit[static_cast<size_t>(i)]; on.hit) hit_armour(i, on.damage, w, on.dist);
    if (disc_any_broke) weapon_audio.trigger_disc_break(); // even when a pellet also hit a dummy

    if (pellets_hit_dummy > 0) {
        const bool head = pellets_head > 0;
        if (head) weapon_audio.trigger_headshot_confirm();
        else      weapon_audio.trigger_hit_confirm();
        hit_marker_timer = head ? 0.32f : 0.22f;
        hit_marker_was_target = true;
        hit_marker_headshot = head;
        const StrafeDummy& dummy = dummies.dummies[static_cast<size_t>(std::max(0, last_hit_dummy))];
        char buf[192];
        if (pellets > 1) {
            if (dummy_any_killed) {
                std::snprintf(buf, sizeof(buf), "%sKILL  %d/%d pellets (%d head)  -%.0f HP (%.1fm)  TTK %.0f ms",
                              head ? "HEADSHOT " : "", pellets_hit_dummy, pellets, pellets_head,
                              dummy_total_dmg, dummy_first_dist, dummy_kill_ttk * 1000.0f);
            } else if (dummy.cfg.hp_enabled) {
                std::snprintf(buf, sizeof(buf), "%s%d/%d pellets (%d head, %.1fm)  -%.0f HP  (%.0f left)",
                              head ? "HEADSHOT! " : "", pellets_hit_dummy, pellets, pellets_head,
                              dummy_first_dist, dummy_total_dmg, dummy.hp());
            } else {
                std::snprintf(buf, sizeof(buf), "%s%d/%d pellets (%d head, %.1fm)",
                              head ? "HEADSHOT! " : "", pellets_hit_dummy, pellets, pellets_head, dummy_first_dist);
            }
        } else {
            if (dummy_any_killed) {
                std::snprintf(buf, sizeof(buf), "%sKILL  Dummy %s (%.1fm)  TTK %.0f ms  [%s]",
                              head ? "HEADSHOT " : "", dummy_zone_name(dummy_best_zone), dummy_first_dist,
                              dummy_kill_ttk * 1000.0f, weapon_name(current_weapon));
            } else if (dummy.cfg.hp_enabled) {
                std::snprintf(buf, sizeof(buf), "%sDummy %s (%.1fm)  -%.0f HP  (%.0f left)",
                              head ? "HEADSHOT! " : "", dummy_zone_name(dummy_best_zone), dummy_first_dist,
                              dummy_total_dmg, dummy.hp());
            } else {
                std::snprintf(buf, sizeof(buf), "%sDummy %s (%.1fm)", head ? "HEADSHOT! " : "",
                              dummy_zone_name(dummy_best_zone), dummy_first_dist);
            }
        }
        last_hit_text = buf;
        last_hit_timer = 3.2f;
    } else if (disc_fb.valid) {
        weapon_audio.trigger_hit_confirm();
        hit_marker_timer = 0.22f;
        hit_marker_was_target = true;
        const DiscStats& dst = discs.stats;
        char pel[32] = "";
        if (pellets > 1) std::snprintf(pel, sizeof(pel), "  %d/%d pellets", disc_pellets_hit, pellets);
        char buf[192];
        if (disc_fb.broke) {
            std::snprintf(buf, sizeof(buf), "DISC BREAK  %.1fm  air %.2fs  (%d hit%s)%s  |  Broken %d/%d (%.0f%%)  streak %d",
                          disc_fb.distance, disc_fb.air_s, disc_fb.hits, disc_fb.hits == 1 ? "" : "s", pel,
                          dst.breaks, dst.breaks + dst.misses, dst.break_pct(), dst.streak);
        } else {
            std::snprintf(buf, sizeof(buf), "Disc (%.1fm)  -%.0f HP  (%.0f left)%s",
                          disc_fb.distance, disc_fb.damage, disc_fb.hp_left, pel);
        }
        last_hit_text = buf;
        last_hit_timer = 3.2f;
    } else if (drill.active() && hit_target) {
        weapon_audio.trigger_hit_confirm();
        hit_marker_timer = 0.22f;
        hit_marker_was_target = true;
    } else if (duel_fb.hit) {
        const bool head = duel_fb.head_pellets > 0;
        if (head || duel_fb.killed) weapon_audio.trigger_headshot_confirm();
        else                        weapon_audio.trigger_hit_confirm();
        hit_marker_timer = (head || duel_fb.killed) ? 0.30f : 0.22f;
        hit_marker_was_target = true;
        hit_marker_headshot = head;
        char buf[192];
        if (duel_fb.killed) {
            std::snprintf(buf, sizeof(buf), "%sELIMINATED BOT (%s, %.1fm)  -%.0f HP",
                          head ? "HEADSHOT " : "", dummy_zone_name(duel_fb.best_zone), duel_fb.first_dist, duel_fb.damage);
        } else {
            std::snprintf(buf, sizeof(buf), "%sBot %s (%.1fm)  -%.0f HP  (%.0f left)",
                          head ? "HEADSHOT! " : "", dummy_zone_name(duel_fb.best_zone), duel_fb.first_dist,
                          duel_fb.damage, duel.bot_hp());
        }
        last_hit_text = buf;
        last_hit_timer = 3.2f;
    } else if (adv_trainer.active() && adv_fb.hit) {
        if (adv_fb.killed) {
            weapon_audio.trigger_headshot_confirm();
            hit_marker_timer = 0.28f;
            hit_marker_was_target = true;
            hit_marker_headshot = true;
        } else {
            weapon_audio.trigger_hit_confirm();
            hit_marker_timer = 0.20f;
            hit_marker_was_target = true;
        }
    } else if (last_classic_id >= 0) {
        weapon_audio.trigger_hit_confirm();
        hit_marker_timer = 0.22f;
        hit_marker_was_target = true;
        for (const auto& t : gym.targets) {
            if (t.id == last_classic_id) {
                char buf[160];
                if (pellets > 1) {
                    std::snprintf(buf, sizeof(buf), "HIT: %s (%d/%d pellets, %.1fm)", t.label.c_str(), pellets_hit_total, pellets, last_classic_dist);
                } else {
                    std::snprintf(buf, sizeof(buf), "HIT: %s (%.1fm, hits=%d)", t.label.c_str(), last_classic_dist, t.hit_count);
                }
                last_hit_text = buf;
                last_hit_timer = 3.2f;
                break;
            }
        }
    } else if (any_world_hit && armour_hits == 0) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "World hit (%.1fm)", first_world_dist);
        last_hit_text = buf;
        last_hit_timer = 2.0f;
    }
}

void SandboxApp::step_range_sim(float dt, const InputFrame& in, float touch_look_dx, float touch_look_dy, bool gameplay_active) {
    // Track which device is driving aim during a drill run (snapshot column for A/B comparisons)
    if (drill.phase() == DrillPhase::Running) {
        if (std::fabs(in.mouse_dx) + std::fabs(in.mouse_dy) > 0.0f) drill_input_time[0] += dt;
        const bool gyro_live = gyro_aim_active() &&
                               (std::fabs(last_gyro_out_deg[0]) + std::fabs(last_gyro_out_deg[1]) > 1e-4f);
        if (std::hypot(in.look_stick_x, in.look_stick_y) > 0.15f || (gyro_live && input.has_gamepad())) drill_input_time[1] += dt;
        if (std::fabs(touch_look_dx) + std::fabs(touch_look_dy) > 0.0f || (gyro_live && !input.has_gamepad())) drill_input_time[2] += dt;
    }

    constexpr float kRangeDt = 1.0f / 120.0f;
    range_sim_accum = std::min(range_sim_accum + dt, kRangeDt * 12.0f);
    const Vec3 eye = eye_position();
    const Vec3 aim = current_shot_dir();

    // Determine dominant input device for AdvancedTrainer analytics sample
    const bool gyro_live = gyro_aim_active() &&
                           (std::fabs(last_gyro_out_deg[0]) + std::fabs(last_gyro_out_deg[1]) > 1e-4f);
    aa_input_device_t adv_dev = AA_DEV_KBM;
    if (adv_bot_enabled) {
        adv_dev = AA_DEV_BOT;
    } else if (gyro_live) {
        adv_dev = AA_DEV_GYRO;
    } else if (std::fabs(touch_look_dx) + std::fabs(touch_look_dy) > 0.0f) {
        adv_dev = AA_DEV_TOUCH;
    } else if (std::hypot(in.look_stick_x, in.look_stick_y) > 0.15f) {
        adv_dev = AA_DEV_GAMEPAD;
    } else if (std::fabs(in.mouse_dx) + std::fabs(in.mouse_dy) > 0.0f) {
        adv_dev = AA_DEV_KBM;
    } else if (touch_controls_enabled) {
        adv_dev = AA_DEV_TOUCH;
    } else if (input.has_gamepad()) {
        adv_dev = AA_DEV_GAMEPAD;
    }
    const float adv_raw_x = in.mouse_dx + touch_look_dx + last_wa_stick_out[0] * 10.0f + last_gyro_out_deg[0];
    const float adv_raw_y = in.mouse_dy + touch_look_dy + last_wa_stick_out[1] * 10.0f + last_gyro_out_deg[1];
    const float adv_spd   = qm_state.horiz_speed * qm_speed_scale;

    while (range_sim_accum >= kRangeDt) {
        range_sim_time += kRangeDt;
        if (!drill.active()) dummies.step(kRangeDt, eye);
        if (shot_mode() == 0) blasts.armour.step(kRangeDt);
        if (discs_active()) discs.step(kRangeDt);
        // Drills, Advanced Trainer & Duel Arena pause while gameplay input is locked (menu open without controller bypass, FPV mode)
        if (gameplay_active) {
            drill.step(kRangeDt, eye, aim);
            adv_trainer.step(kRangeDt, range_sim_time, eye, aim, aim_reticle_deg().data(),
                             current_world_fovy, adv_dev, adv_raw_x, adv_raw_y, adv_spd, player_char.on_ground);
            if (duel.active()) {
                DuelStepEvents dev{};
                duel.step(kRangeDt, range_sim_time, &physics, player_char.feet_pos, eye, aim,
                          cam_yaw_rad, player_char.crouching, aim_reticle_deg().data(), current_world_fovy,
                          duel_player_bot ? AA_DEV_BOT : adv_dev, adv_raw_x, adv_raw_y, adv_spd,
                          player_char.on_ground, dev);
                if (dev.respawn_player || dev.round_ended) {
                    clear_blasts();
                    nades.refill();
                }
                if (dev.respawn_player) {
                    move_result = {};
                    physics.teleport_player(dev.respawn_pos);
                    pilot.refill_spare();
                    qm_stim_init(&stim);
                    movement.reset();
                    touch.clear_crouch_toggle();
                    input.release_crouch();
                    player_char = physics.query_character_state();
                    qm_state_init(&qm_state, &qm_params);
                    qm_state.pos[0] = player_char.feet_pos.x;
                    qm_state.pos[1] = player_char.feet_pos.y;
                    qm_state.pos[2] = player_char.feet_pos.z;
                    cam_yaw_rad = dev.respawn_yaw_rad;
                    cam_pitch_rad = -0.02f;
                    pilot.still();
                    smoothed_eye_h = player_char.eye_height;
                    fa_reset_state(&fa_state);
                    duel_damage_flash = 0.0f;
                    duel_damage_indicators.clear();
                }
                for (const auto& bs : dev.bot_shots) {
                    tracers.push_back({bs.muzzle_pos, bs.hit_point, bs.hit_player, 0.16f, 0.16f, true});
                    if (bs.is_first_pellet) {
                        const WeaponStats bw = weapon_defaults(bs.weapon);
                        if (bw.is_shotgun) weapon_audio.trigger_shotgun_blast();
                        else               weapon_audio.trigger_gunshot(bw.audio_pitch * 0.92f, bw.audio_length * 0.85f);
                    }
                }
                for (const auto& pd : dev.player_damage) {
                    const bool head = (pd.zone == DummyZone::Head);
                    qm_stim_damaged(&stim);
                    if (pd.killed) qm_stim_stop(&stim);
                    weapon_audio.trigger_player_damaged(head);
                    duel_damage_flash = std::min(1.0f, std::max(duel_damage_flash, head ? 0.92f : 0.65f));
                    duel_damage_indicators.push_back({pd.source_pos, 0.90f, 0.90f, pd.damage, head});
                    if (duel_damage_indicators.size() > 8) {
                        duel_damage_indicators.erase(duel_damage_indicators.begin());
                    }
                }
            }
        }
        range_sim_accum -= kRangeDt;
    }
}

void SandboxApp::rebuild_range_render_items(bool drill_was_active) {
    if (drill.phase() == DrillPhase::Finished && !drill_summary_open) {
        finish_drill_run();
    }
    if (adv_trainer.phase() == AdvPhase::Finished && !adv_finish_handled) {
        finish_adv_trainer_run();
    }
    if (duel.match_over() && !duel_finish_handled) {
        finish_duel_match();
    }
    if (drill_was_active != drill.active()) update_range_lane_visibility();

    const Vec3 eye = eye_position();
    range_boxes.clear();
    range_disc_items.clear();
    if (!drill.active()) dummies.append_render_boxes(range_boxes);
    if (discs_active()) discs.append_render(range_disc_items, range_boxes, eye);
    drill.append_render_boxes(range_boxes);
    adv_trainer.append_render_boxes(range_boxes);
    duel.append_render_boxes(range_boxes);
    apex_course.append_render_boxes(range_boxes, &player_char.feet_pos);
}

void SandboxApp::build_grapple_visuals(
    Vec3 eye,
    const CameraBasis& basis,
    std::vector<RenderBox>& extra_boxes,
    std::vector<OrientedBeam>& out_beams) const {
    out_beams.clear();
    if (!grapple_active()) return;

    if (gr_state.phase != GR_IDLE) {
        const float break_deg = active_gr_params().break_angle_deg; // 180: looking away never breaks the rope
        const Vec3 start = eye + basis.right * (-0.25f) - basis.up * 0.20f + basis.forward * 0.28f;
        float at[3] = {gr_state.hook_pos[0], gr_state.hook_pos[1], gr_state.hook_pos[2]};
        gr_target_t held{};
        // Targets move on after the player's last step: draw the hook where the target is drawn
        if (gr_state.target_id && gr_is_attached(&gr_state) && grapple_target_pose(gr_state.target_id, &held, const_cast<SandboxApp*>(this)))
            gr_target_point(&gr_state, &held, at);
        const Vec3 hook{at[0], at[1], at[2]};
        const bool near_break = gr_is_attached(&gr_state) && break_deg < 180.0f &&
                                (gr_state.look_angle_deg >= break_deg - 12.0f);
        const float break_t = near_break
            ? std::clamp((gr_state.look_angle_deg - (break_deg - 12.0f)) / 12.0f, 0.0f, 1.0f)
            : 0.0f;
        const Vec3 base_col = (gr_state.phase == GR_RETRACTING)
            ? Vec3{0.72f, 0.80f, 0.90f}
            : Vec3{0.26f, 0.94f, 1.00f};
        const Vec3 warn_col{1.00f, 0.26f, 0.12f};
        const Vec3 rope_col = base_col * (1.0f - break_t) + warn_col * break_t;
        const float rope_r  = gr_is_attached(&gr_state) ? 0.024f : 0.018f;

        if (gr_is_attached(&gr_state)) {
            out_beams.push_back({start, hook, rope_r, rope_col, 0.92f});
            // Glowing anchor diamond marker at anchor_pos
            extra_boxes.push_back({hook, {0.14f, 0.14f, 0.14f}, 0.785398f, rope_col, 1.0f});
        } else {
            // Subtle curved segments while shooting / retracting
            constexpr int kSegs = 6;
            const float sag = (gr_state.phase == GR_SHOOTING) ? 0.12f : 0.22f;
            Vec3 prev = start;
            for (int i = 1; i <= kSegs; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(kSegs);
                Vec3 p = start * (1.0f - t) + hook * t;
                p.z -= std::sin(t * kPi) * sag;
                out_beams.push_back({prev, p, rope_r, rope_col, 0.85f});
                prev = p;
            }
            extra_boxes.push_back({hook, {0.09f, 0.09f, 0.09f}, 0.785398f, {0.95f, 0.98f, 1.0f}, 1.0f});
        }
    }

    if (show_grapple_debug_vectors) {
        const Vec3 chest{player_char.feet_pos.x, player_char.feet_pos.y, player_char.feet_pos.z + 1.05f};
        const Vec3 vel{qm_state.vel[0], qm_state.vel[1], qm_state.vel[2]};
        if (length(vel) > 0.2f) {
            out_beams.push_back({chest, chest + vel * 0.22f, 0.022f, {0.25f, 1.0f, 0.45f}, 0.95f});
        }
        if (gr_is_attached(&gr_state)) {
            const Vec3 target{gr_state.pull_target[0], gr_state.pull_target[1], gr_state.pull_target[2]};
            const Vec3 to_t = target - chest;
            const float d = length(to_t);
            if (d > 0.1f) {
                out_beams.push_back({chest, chest + (to_t / d) * std::min(d, 3.0f), 0.022f, {1.0f, 0.82f, 0.22f}, 0.95f});
            }
        }
    }
}

void SandboxApp::apply_range_bot(float dt, InputFrame& in) {
    if (range_bot == RangeBot::Off || fpv_mode) return;
    const Vec3 eye = eye_position();
    Vec3 target{};
    bool have = false;
    float tol_deg = 0.15f;
    Vec3 target_vel{};
    if (range_bot == RangeBot::Drill) {
        if (drill.phase() == DrillPhase::Running) {
            float aim_deg[2] = {0.0f, 0.0f};
            drill.aim_angles(current_shot_dir(), aim_deg);
            float best = 1e9f;
            for (const auto& t : drill.targets()) {
                if (!t.alive) continue;
                const float dx = wrap_deg(t.yaw_deg - aim_deg[0]);
                const float dy = t.pitch_deg - aim_deg[1];
                const float d2 = dx * dx + dy * dy;
                if (d2 < best) {
                    best = d2;
                    Vec3 c{}, h{};
                    float yaw = 0.0f;
                    drill.target_world_box(t, c, h, yaw);
                    target = c;
                    tol_deg = 0.3f * t.size_deg;
                    have = true;
                }
            }
        }
    } else if (range_bot == RangeBot::Discs) {
        // Nearest airborne clay disc to the crosshair (scripted captures: tracks, fires, breaks)
        const Vec3 aim_now = current_shot_dir();
        float best_dot = -2.0f;
        for (const auto& d : discs.discs()) {
            if (d.age < 0.35f) continue; // let it clear the launcher first
            const float dp = dot(normalize(d.pos - eye), aim_now);
            if (dp > best_dot) {
                best_dot = dp;
                target = d.pos;
                tol_deg = 0.6f * std::atan2(discs.cfg.radius, std::max(1.0f, length(d.pos - eye))) * kRadToDeg;
                have = true;
            }
        }
    } else if (!drill.active()) {
        // Nearest active dummy to the crosshair
        const Vec3 aim_now = current_shot_dir();
        float best_dot = -2.0f;
        for (const auto& d : dummies.dummies) {
            if (!d.active()) continue;
            const Vec3 p = d.zone_aim_point(range_bot == RangeBot::DummyHead ? DummyZone::Head : DummyZone::UpperBody);
            const float dp = dot(normalize(p - eye), aim_now);
            if (dp > best_dot) {
                best_dot = dp;
                target = p;
                have = true;
                target_vel = d.velocity();
            }
        }
    }
    in.fire_held = false;
    in.fire_pressed = false;
    if (!have) return;

    // Bolts take time and drop: aim where the target will be
    const float bolt_speed = weapon().gun >= 0 ? weapon_gun(weapon())->bolt_speed_u * PG_METERS_PER_UNIT : 0.0f;
    if (bolt_speed > 0.0f) {
        const float t = length(target - eye) / bolt_speed;
        target = target + target_vel * t + Vec3{0.0f, 0.0f, 0.5f * weapon_gun(weapon())->bolt_fall_u * PG_METERS_PER_UNIT * t * t};
    }

    // Human-ish capped turn rate so drill time-to-target metrics are non-trivial
    const Vec3 want = normalize(target - eye);
    const float max_step = (range_bot == RangeBot::Drill ? 420.0f : 900.0f) * kDegToRad * dt;
    const float dyaw = wrap_deg((dir_yaw_rad(want) - cam_yaw_rad) * kRadToDeg) * kDegToRad;
    const float dpitch = dir_pitch_rad(want) - cam_pitch_rad;
    cam_yaw_rad += std::clamp(dyaw, -max_step, max_step);
    cam_pitch_rad += std::clamp(dpitch, -max_step, max_step);

    const Vec3 shot = current_shot_dir();
    const float err_deg = std::acos(std::clamp(dot(shot, want), -1.0f, 1.0f)) * kRadToDeg;
    in.fire_held = err_deg < tol_deg && (range_bot_shot_limit < 0 || range_bot_shots < range_bot_shot_limit);
    if (weapon().gun >= 0 && weapon_gun(weapon())->charge_sec > 0.0f) // charge first, let go on the target
        in.fire_held = (range_bot_shot_limit < 0 || range_bot_shots < range_bot_shot_limit) && !(in.fire_held && pilot.out.charge_frac >= 1.0f);
    in.fire_pressed = in.fire_held;
}

void SandboxApp::apply_adv_bot(float dt, InputFrame& in) {
    if (!adv_bot_enabled || fpv_mode || !adv_trainer.active()) return;
    if (adv_trainer.phase() != AdvPhase::Running) {
        in.fire_held = false;
        in.fire_pressed = false;
        return;
    }

    const Vec3 eye = eye_position();
    float aim_deg[2] = {0.0f, 0.0f};
    adv_trainer.aim_angles(current_shot_dir(), aim_deg);

    const AdvTarget* chosen = nullptr;
    float best_d2 = 1e9f;
    for (const auto& t : adv_trainer.targets()) {
        if (!t.alive) continue;
        const float dx = wrap_deg(t.yaw_deg - aim_deg[0]);
        const float dy = t.pitch_deg - aim_deg[1];
        const float d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            best_d2 = d2;
            chosen = &t;
        }
    }
    in.fire_held = false;
    in.fire_pressed = false;
    if (!chosen) return;

    Vec3 c{}, h{};
    float yaw = 0.0f;
    adv_trainer.target_world_box(*chosen, c, h, yaw);

    // Subtle human-like oscillation so bot captures show realistic curved trails, replays & non-zero RMS error
    const float t_sec = static_cast<float>(sim_time_sec);
    const float sway_yaw_rad   = (0.38f * std::sin(t_sec * 6.3f) + 0.18f * std::cos(t_sec * 11.1f)) * kDegToRad;
    const float sway_pitch_rad = (0.24f * std::cos(t_sec * 5.7f)) * kDegToRad;

    const Vec3 want = normalize(c - eye);
    const float max_step = 290.0f * kDegToRad * dt;
    const float dyaw   = wrap_deg((dir_yaw_rad(want) + sway_yaw_rad - cam_yaw_rad) * kRadToDeg) * kDegToRad;
    const float dpitch = (dir_pitch_rad(want) + sway_pitch_rad) - cam_pitch_rad;
    cam_yaw_rad   += std::clamp(dyaw, -max_step, max_step);
    cam_pitch_rad  = std::clamp(cam_pitch_rad + std::clamp(dpitch, -max_step, max_step),
                                -89.0f * kDegToRad, 89.0f * kDegToRad);

    if (adv_trainer.config().scenario == AdvScenarioId::MovementAiming) {
        in.move_right = (std::sin(t_sec * 2.2f) >= 0.0f) ? 1.0f : -1.0f;
    }

    if (!chosen->is_tracking) {
        const Vec3 shot = current_shot_dir();
        const float err_deg = std::acos(std::clamp(dot(shot, want), -1.0f, 1.0f)) * kRadToDeg;
        const float tol_deg = std::max(0.40f, 0.46f * chosen->size_deg);
        in.fire_held = err_deg < tol_deg;
        in.fire_pressed = in.fire_held;
    }
}

void SandboxApp::apply_duel_player_bot(float dt, InputFrame& in) {
    if (!duel_player_bot || fpv_mode || !duel.active()) return;
    in.fire_held = false;
    in.fire_pressed = false;
    if (!duel.fighting() || !duel.bot_alive()) return;

    const Vec3 eye = eye_position();
    const Vec3 target = duel.bot_zone_aim_point((static_cast<int>(sim_time_sec * 2.0) % 3 == 0)
                                                    ? DummyZone::Head : DummyZone::UpperBody);
    const Vec3 delta = target - eye;
    const float dist = std::max(0.5f, length(delta));
    const Vec3 want = delta / dist;
    const float t_sec = static_cast<float>(sim_time_sec);

    // Move forward slightly into the center lane & ADAD strafe for realistic duel exchanges
    if (dist > 14.0f) in.move_forward = 0.75f;
    else if (dist < 8.0f) in.move_forward = -0.5f;
    in.move_right = (std::sin(t_sec * 2.4f) >= 0.0f) ? 0.85f : -0.85f;

    const float sway_y = 0.55f * std::sin(t_sec * 5.2f) * kDegToRad;
    const float sway_p = 0.35f * std::cos(t_sec * 4.7f) * kDegToRad;
    const float max_step = 280.0f * kDegToRad * dt;
    const float dyaw = wrap_deg((dir_yaw_rad(want) + sway_y - cam_yaw_rad) * kRadToDeg) * kDegToRad;
    const float dpitch = (dir_pitch_rad(want) + sway_p) - cam_pitch_rad;
    cam_yaw_rad += std::clamp(dyaw, -max_step, max_step);
    cam_pitch_rad = std::clamp(cam_pitch_rad + std::clamp(dpitch, -max_step, max_step),
                               -89.0f * kDegToRad, 89.0f * kDegToRad);

    // Fire only when LOS to bot is unobstructed and aim is close
    const RaycastHit wh = physics.raycast_world(eye, want, dist - 0.15f);
    if (!wh.hit) {
        const Vec3 shot = current_shot_dir();
        const float err_deg = std::acos(std::clamp(dot(shot, want), -1.0f, 1.0f)) * kRadToDeg;
        if (err_deg < 3.2f) {
            in.fire_held = true;
            in.fire_pressed = (static_cast<int>(sim_time_sec * 10.0) % 2 == 0);
        }
    }
}

void SandboxApp::enter_touch_layout_editor() {
    touch_controls_enabled       = true;
    touch_editor                 = TouchLayoutEditorState{};
    touch_editor.active          = true;
    touch_editor.snapshot        = touch.layout_overrides();
    touch_editor.selected        = TouchControlSlot::Count;
    ui_open                      = false;
    adv_report_open              = false;
    adv_trends_open              = false;
    duel_summary_open            = false;
    controller_ui_focus          = false;
    fpv.release_all_keys();
    touch.clear_all();
    touch.set_ui_open(false);
    touch.set_layout_edit_mode(true);
    input.clear_transient_state();
    edge_latch.clear();
}

void SandboxApp::exit_touch_layout_editor(bool save) {
    if (!touch_editor.active) return;
    if (save) {
        save_settings();
    } else {
        touch.set_layout_overrides(touch_editor.snapshot);
    }
    touch_editor.active   = false;
    touch_editor.dragging = false;
    touch_editor.pinching = false;
    touch_editor.selected = TouchControlSlot::Count;
    touch_editor.pinch_fingers[0] = {};
    touch_editor.pinch_fingers[1] = {};
    touch.set_layout_edit_mode(false);
    touch.clear_all();
    input.clear_transient_state();
    edge_latch.clear();
}

void SandboxApp::handle_touch_editor_finger_event(
    uint32_t sdl_type, int64_t finger_id, float nx, float ny, int win_w, int win_h) {
    if (!touch_editor.active) return;
    auto in_inspector = [&](float fx, float fy) {
        const float px = fx * static_cast<float>(std::max(1, win_w));
        const float py = fy * static_cast<float>(std::max(1, win_h));
        return px >= touch_editor.inspector_rect[0] && px <= touch_editor.inspector_rect[2] &&
               py >= touch_editor.inspector_rect[1] && py <= touch_editor.inspector_rect[3];
    };

    auto finger_dist = [&]() -> float {
        const auto& a = touch_editor.pinch_fingers[0];
        const auto& b = touch_editor.pinch_fingers[1];
        if (!a.used || !b.used) return 0.0f;
        return tc_ss_distance(&touch.ctx(), a.nx, a.ny, b.nx, b.ny);
    };

    if (sdl_type == SDL_EVENT_FINGER_DOWN) {
        if (in_inspector(nx, ny)) return;
        int slot = -1;
        for (int i = 0; i < 2; ++i) {
            if (touch_editor.pinch_fingers[i].used && touch_editor.pinch_fingers[i].id == finger_id) {
                slot = i;
                break;
            }
        }
        if (slot < 0) {
            for (int i = 0; i < 2; ++i) {
                if (!touch_editor.pinch_fingers[i].used) {
                    slot = i;
                    break;
                }
            }
        }
        if (slot >= 0) {
            touch_editor.pinch_fingers[slot] = {true, finger_id, nx, ny};
            if (touch_editor.pinch_fingers[0].used && touch_editor.pinch_fingers[1].used &&
                touch_editor.selected != TouchControlSlot::Count) {
                const float d0 = finger_dist();
                if (d0 > 0.02f) {
                    const int sidx = static_cast<int>(touch_editor.selected);
                    const auto& cur = touch.layout_overrides().slots[sidx];
                    touch_editor.pinching     = true;
                    touch_editor.dragging     = false;
                    touch_editor.pinch_dist0  = d0;
                    touch_editor.pinch_scale0 = cur.customized ? cur.scale : 1.0f;
                }
            }
        }
    } else if (sdl_type == SDL_EVENT_FINGER_MOTION) {
        bool updated = false;
        for (int i = 0; i < 2; ++i) {
            if (touch_editor.pinch_fingers[i].used && touch_editor.pinch_fingers[i].id == finger_id) {
                touch_editor.pinch_fingers[i].nx = nx;
                touch_editor.pinch_fingers[i].ny = ny;
                updated = true;
            }
        }
        if (updated && touch_editor.pinching && touch_editor.selected != TouchControlSlot::Count &&
            touch_editor.pinch_dist0 > 0.02f) {
            const float d = finger_dist();
            if (d > 0.01f) {
                const int sidx = static_cast<int>(touch_editor.selected);
                TouchControlOverride ov = touch.layout_overrides().slots[sidx];
                if (!ov.customized) {
                    ov = TouchControlOverride{};
                    ov.customized = true;
                }
                ov.scale = touch_editor.pinch_scale0 * (d / touch_editor.pinch_dist0);
                touch.set_control_override(touch_editor.selected, ov);
            }
        }
    } else if (sdl_type == SDL_EVENT_FINGER_UP || sdl_type == SDL_EVENT_FINGER_CANCELED) {
        for (int i = 0; i < 2; ++i) {
            if (touch_editor.pinch_fingers[i].used && touch_editor.pinch_fingers[i].id == finger_id) {
                touch_editor.pinch_fingers[i] = {};
            }
        }
        if (!touch_editor.pinch_fingers[0].used || !touch_editor.pinch_fingers[1].used) {
            touch_editor.pinching = false;
        }
    }
}

void SandboxApp::step_frame(float real_dt_sec, bool window_focused) {
    step_frame_impl(real_dt_sec, window_focused, nullptr);
}

void SandboxApp::step_frame(const InputFrame& scripted_in, float real_dt_sec, bool window_focused) {
    step_frame_impl(real_dt_sec, window_focused, &scripted_in);
}

void SandboxApp::step_frame_impl(float real_dt_sec, bool window_focused, const InputFrame* scripted_in) {
    const float dt = std::clamp(real_dt_sec, 0.0001f, 0.1f);
    sim_time_sec += dt;
    sync_player_body();
    if (real_dt_sec > 0.0001f) {
        fps_smoothed = fps_smoothed * 0.92f + (1.0f / real_dt_sec) * 0.08f;
    }

    // Another mode or exercise: nothing that burns, flies or pushes comes along
    const int mode_now = shot_mode() + 4 * (fpv_mode ? 1 : pogo.active ? 2 : rope.active ? 3 : web.active ? 4 : gear.active ? 5 : wallride.active ? 6 : parkour.active ? 7 : lesson.active ? 8 : 0);
    if (mode_now != blast_mode_seen) {
        move_result = {};
        clear_blasts();
        nades.refill();
        blast_mode_seen = mode_now;
        if (gr_state.target_id) gr_cancel(&active_gr_params(), &gr_state);
    }

    // Sync touch adapter mode / UI gate (mods/touch-controls presets: FPS Two-Thumb/Claw, FPV Mode-2)
    bool modal_ui_open = ui_open || adv_report_open || adv_trends_open || duel_summary_open || weapon_list_open || touch_editor.active;
    if (!modal_ui_open) {
        controller_ui_focus = false;
    }
    touch.set_pogo_mode(pogo.active, fpv.is_ready(),pogo.tower.active && pogo.tower.hard);
    touch.set_parkour_mode(course_active(), parkour.has_result());
    touch.set_rope_mode(swinging());
    touch.set_wall_ride_mode(wallride.active);
    touch.set_gear_mode(gear.active, gear.state.hook[0].wants != 0, gear.state.hook[1].wants != 0, gear.auto_hooks, gear.dummies.on, gear.kick_ready());
    touch.set_fpv_mode(fpv_mode);
    touch.set_layout_edit_mode(touch_editor.active);
    touch.set_ui_open(ui_open || adv_report_open || adv_trends_open || duel_summary_open || weapon_list_open);
    touch.set_overlay_open(fpv.overlay_is_open());
    touch.set_hud_expanded(hud_expanded);
    touch.set_weapon_label(weapon_short_name(current_weapon));
    touch.set_release_to_fire_weapon(weapon_supports_release_to_fire(current_weapon));
    {
        // Contextual Dash: show only when enabled in Quake Move and actually usable (not mid-dash and has stamina)
        const bool dash_usable = !fpv_mode && qm_params.dash_enabled != 0 &&
                                 qm_state.dash_timer <= 0.0f &&
                                 (qm_state.stamina + 1e-4f >= qm_params.dash_stamina_cost);
        touch.set_dash_available(dash_usable);
        touch.set_grapple_available(!fpv_mode && !pogo.active && skill_button_active());
        char skill[24];
        if (!stim_chosen()) std::snprintf(skill, sizeof(skill), "Grapple");
        else if (qm_stim_active(&stim)) std::snprintf(skill, sizeof(skill), "Stim %.0fs", std::ceil(stim.speed_left));
        else if (stim.recharge_left > 0.0f) std::snprintf(skill, sizeof(skill), "Wait %.0fs", std::ceil(stim.recharge_left));
        else std::snprintf(skill, sizeof(skill), "Stim");
        touch.set_grapple_label(skill);
        {
            char label[24];
            const int have = gn_hand_count(&nades.hand, nades.kind);
            static constexpr const char* kShort[GN_COUNT] = {"Frag", "Arc", "Fire", "Gravity", "Smoke", "Satchel"};
            if (ammo_unlimited()) std::snprintf(label, sizeof(label), "%s", kShort[nades.kind]);
            else               std::snprintf(label, sizeof(label), "%s %d", kShort[nades.kind], have);
            touch.set_grenades(nades_usable(), label, nades_usable() && nades.satchels() > 0);
        }
        touch.set_reload_available(!ammo_unlimited() && pilot_gun_out() && !weapon_gun(weapon())->no_magazine && weapon_gun(weapon())->refill_per_sec <= 0.0f);
    }
    {
        const bool show_gyro_pill = !pogo.active && !fpv_mode && gyro_aim_active() &&
                                    wa_player.gyro_cfg.button_mode != WA_GYRO_BUTTON_ALWAYS_ON;
        const bool gyro_toggle_on = (wa_player.gyro_cfg.button_mode == WA_GYRO_BUTTON_TOGGLE)
                                        ? (wa_gyro_toggle_active(&wa_player.gyro_state) != 0)
                                        : true;
        const char* gyro_lbl = (wa_player.gyro_cfg.button_mode == WA_GYRO_BUTTON_TOGGLE)
                                   ? (gyro_toggle_on ? "Gyro ON" : "Gyro OFF")
                                   : "Gyro";
#if SB_WITH_POGO
        if (pogo.active)
            touch.set_gyro_pill(true, true, pogo.spar.active ? "Again" : pogo.tower.active ? "Retry" : "Tower");
        else
#endif
        touch.set_gyro_pill(show_gyro_pill, gyro_toggle_on, gyro_lbl);
        // Gyro ON/OFF notice pops up on each Toggle-mode flip, then fades (see toggle_toast_step)
        const bool toggle_mode = !fpv_mode && gyro_aim_active() &&
                                 wa_player.gyro_cfg.button_mode == WA_GYRO_BUTTON_TOGGLE;
        toggle_toast_step(gyro_toggle_toast_prev, toggle_mode ? (gyro_toggle_on ? 1 : 0) : -1,
                          gyro_toggle_toast_timer, dt);
    }
    TouchFrameOutput touch_out{};
    if (touch_controls_enabled) {
        touch_out = touch.sample_and_consume(dt);
        if (touch_out.toggle_menu_pressed) {
            if (fpv.overlay_is_open()) {
                fpv.set_overlay_open(false);
            } else if (weapon_list_open) {
                weapon_list_open = false;
            } else {
                ui_open = !ui_open;
                if (ui_open) fpv.release_all_keys();
            }
            modal_ui_open = ui_open || adv_report_open || adv_trends_open || duel_summary_open || weapon_list_open;
            if (!modal_ui_open) controller_ui_focus = false;
            touch.set_ui_open(modal_ui_open);
            touch.set_overlay_open(fpv.overlay_is_open());
        }
        if (touch_out.toggle_mode_pressed) {
            if (web.active) toggle_web_mode();
            else if (rope.active) toggle_rope_mode();
            else if (gear.active) toggle_gear_mode();
            else if (wallride.active) toggle_wall_ride_mode();
            else if (fpv_mode || ((pogo.active || !SB_WITH_POGO) && fpv.is_ready())) toggle_fpv_mode();
            else toggle_pogo_mode();
            touch.set_rope_mode(swinging());
            touch.set_wall_ride_mode(wallride.active);
            touch.set_gear_mode(gear.active, false, false, gear.auto_hooks, gear.dummies.on);
            touch.set_pogo_mode(pogo.active, fpv.is_ready());
            touch.set_fpv_mode(fpv_mode);
            touch_out = {}; // Discard actions from the old layout.
        }
        if (touch_out.toggle_hud_pressed) {
            hud_expanded = !hud_expanded;
            touch.set_hud_expanded(hud_expanded);
        }
        if (touch_out.reset_pressed) {
#if SB_WITH_POGO
            if (pogo.active && pogo.tower.active && pogo.tower.hard) pogo.start_spar();
            else if (pogo.active) pogo.start_tower(false,true);
            else
#endif
            if (fpv_mode) {
                fpv.reset_drone();
                touch.reset_latched(); // Throttle back to idle after a drone reset
            } else {
                reset_player();
            }
        }
        if (touch_out.view_pressed && web.active) web.switchCamera = true;
        if (touch_out.view_pressed && wallride.active) wall_ride_go_to(wallride.station + 1);
        if (touch_out.view_pressed && rope.active) rope.first_person = !rope.first_person;
        if (touch_out.view_pressed && gear.active) gear.first_person = !gear.first_person;
        if (touch_out.gear_auto_pressed && gear.active) gear.toggle_auto();
        if (touch_out.fpv_cam_pressed && fpv_mode) {
            const int next_v = (static_cast<int>(fpv_cam_view) + 1) % 3;
            fpv_cam_view = static_cast<FpvCamView>(next_v);
            fpv.set_active_mode(true, fpv_cam_view);
        }
        if (touch_out.fpv_flight_mode_pressed && fpv_mode) {
            fpv.ui_angle_mode = !fpv.ui_angle_mode; // Angle <-> Acro
        }
    }

    // Evaluate Select/View (SDL_GAMEPAD_BUTTON_BACK) controller-to-UI focus toggle first
    {
        const bool back_held = input.is_back_held();
        const ControllerUiFocusResult focus_res = ui_focus_router.evaluate(
            window_focused, modal_ui_open, fpv.overlay_wants_input(), controller_ui_focus, back_held);
        if (focus_res.open_tuning_panel) {
            ui_open = true;
            fpv.release_all_keys();
            modal_ui_open = true;
        }
        controller_ui_focus = focus_res.controller_ui_focus;
    }

    // Evaluate menu bypass policy + gamepad Start-button rising-edge toggle
    // When controller_ui_focus or touch_editor is active, gameplay gamepad input is paused.
    const bool start_held = input.is_start_held();
    const bool effective_bypass = controller_bypasses_menu && !controller_ui_focus && !touch_editor.active;
    const MenuRoutingResult routing = menu_router.evaluate(
        window_focused, modal_ui_open, fpv.overlay_wants_input(),
        effective_bypass, start_held);
    if (routing.toggle_ui) {
        if (touch_editor.active) {
            exit_touch_layout_editor(false);
        } else if (fpv.overlay_is_open()) {
            fpv.set_overlay_open(false);
        } else if (!ui_open && (adv_report_open || adv_trends_open || duel_summary_open || weapon_list_open)) {
            adv_report_open   = false;
            adv_trends_open   = false;
            duel_summary_open = false;
            weapon_list_open  = false;
        } else {
            ui_open = !ui_open;
            if (ui_open) fpv.release_all_keys();
        }
        modal_ui_open = ui_open || adv_report_open || adv_trends_open || duel_summary_open || weapon_list_open || touch_editor.active;
        if (!modal_ui_open) {
            controller_ui_focus = false;
        }
    }

    const bool up = input.is_button_held(SDL_GAMEPAD_BUTTON_DPAD_UP);
    if (routing.allow_gamepad && !modal_ui_open && !fpv_mode && !course_active() && up && !prev_gp_dpad_up) {
        // L3 + Up starts Rope Swing; Up leaves it, and otherwise switches Pogo as before
        if (web.active) toggle_web_mode();
        else if (gear.active) toggle_gear_mode();
        else if (wallride.active) toggle_wall_ride_mode();
        else if (rope.active || (!pogo.active && input.is_button_held(SDL_GAMEPAD_BUTTON_LEFT_STICK))) toggle_rope_mode();
        else toggle_pogo_mode();
        touch_out = {};
    }
    prev_gp_dpad_up = up;
    const bool dpad_down = input.is_button_held(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    if (routing.allow_gamepad && !modal_ui_open && !fpv_mode && !pogo.active && !course_active() && !gear.active && dpad_down && !prev_gp_dpad_down &&
        input.is_button_held(SDL_GAMEPAD_BUTTON_LEFT_STICK)) { // L3 + Down starts Maneuver Gear
        toggle_gear_mode();
        touch_out = {};
    }
    prev_gp_dpad_down = dpad_down;

    InputFrame in{};
    if (scripted_in) {
        in = *scripted_in;
    } else {
        const bool own_crouch = pogo.active || swinging() || gear.active || wallride.active || fpv_mode; // these use the buttons their own way
        const bool tap_only   = qm_state.wall_running || apex_traversal.is_active() || gr_is_attached(&gr_state);
        input.set_crouch_context(!own_crouch, tap_only);
        input.reserve_key(nades_usable() ? ControlBindings::kThrowKey : 0);
        in = input.sample(routing.allow_kbm, routing.allow_gamepad);
        // A toggled crouch ends with a jump, as on touch. One that lets go of a wall, ledge or rope is only a tap.
        if (in.crouch_toggled_on) crouch_release = tap_only;
        else if (input.crouch_latched() && in.jump_pressed) crouch_release = true;
        gear_left_crouch = gear_left_crouch && in.crouch_held && !in.key_crouch_held;
        if (gear_left_crouch) in.crouch_held = in.crouch_pressed = false; // Still the gas or the cable of Maneuver Gear
        input.consume_mouse_delta();
    }

    // Controller trackpad aim (mods/trackpad-aim): relative "trackpad as mouse" look in degrees, merged with
    // touch look below. While a finger is on a pad (or a trackball flick is coasting), OS-mouse motion is
    // dropped so a pad the OS ALSO drives as a pointer (Linux hid-playstation, Deck lizard mode) never
    // double-applies. Pads Steam Input maps to the mouse are not reported by SDL, so they use the mouse path.
    {
        tpa_cfg_t& tcfg = input.trackpad().cfg;
        tcfg.accel.accel = trackpad_accel_on ? trackpad_accel_amount : 0.0f;
        const tpa_output_t* tp = tpa_update(&input.trackpad(), dt);
        if (tcfg.enabled && (tp->any_down || tp->rolling)) {
            in.mouse_dx = 0.0f;
            in.mouse_dy = 0.0f;
        }
        const bool use_tp = routing.allow_gamepad && !fpv_mode;
        last_trackpad_deg[0] = use_tp ? tp->dx : 0.0f;
        last_trackpad_deg[1] = use_tp ? tp->dy : 0.0f;
    }

    // L1 (left shoulder) toggles free-aim Force Original Aim in play, with a HUD toast. Reads the raw button so
    // a press begun in a menu never toggles on resume; skipped while L1 is the Gyro Button or fires the grapple.
    {
        const bool l1_free = static_cast<GyroButton>(wa_gyro_button) != GyroButton::LeftShoulder &&
                             !(skill_button_active() && input.bindings.pad_grapple == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
        int force = fa_force_original_aim ? 1 : 0;
        if (fa_toggle_button_step(&fa_toggle_btn, input.is_button_held(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) ? 1 : 0,
                                  (routing.allow_gamepad && !pogo.active && !swinging() && !course_active() && !gear.active && !wallride.active && !fpv_mode && l1_free) ? 1 : 0, &force)) {
            fa_force_original_aim = force != 0;
            fa_toggle_toast_timer = kToggleToastTotalS;
        }
        fa_toggle_toast_timer = std::max(0.0f, fa_toggle_toast_timer - dt);
    }

    // Merge touch overlay gameplay inputs cleanly (same gating as direct screen interaction)
    const bool allow_touch_gameplay = touch_controls_enabled && routing.allow_kbm;
    float touch_look_dx = 0.0f;
    float touch_look_dy = 0.0f;
    if (!modal_ui_open && nades_usable()) { // the throw key (G) and Y / Triangle
        const bool* keys = routing.allow_kbm && !scripted_in ? SDL_GetKeyboardState(nullptr) : nullptr;
        const bool key = keys && keys[ControlBindings::kThrowKey];
        const bool pad = routing.allow_gamepad && in.gp_north && static_cast<GyroButton>(wa_gyro_button) != GyroButton::North;
        in.nade_held    = in.nade_held || key || pad;
        in.nade_pressed = in.nade_pressed || nade_key_pressed || (pad && !prev_pad_throw);
        if (nade_key_step != 0) in.nade_step = nade_key_step;
    }
    prev_pad_throw   = in.gp_north;
    nade_key_pressed = false;
    nade_key_step    = 0;
    FpvGamepadInput touch_rc{};
    bool touch_rc_active = false;
    if (allow_touch_gameplay) {
        if (!fpv_mode) {
            bool swapped_weapon = false;
            if (touch_out.weapon_next_pressed) {
                weapon_list_open = true; // with this many weapons, a list is quicker than one after the other
                swapped_weapon = true;
            } else if (touch_out.weapon_prev_pressed) {
                pick_weapon(step_weapon(current_weapon, -1));
                swapped_weapon = true;
            }
            if (touch_out.reload_pressed) pilot.reload_asked = true;
            in.nade_held    = in.nade_held    || touch_out.throw_held;
            in.nade_pressed = in.nade_pressed || touch_out.throw_pressed;
            in.nade_set_off = in.nade_set_off || touch_out.set_off_pressed;
            in.move_right   = std::clamp(in.move_right + touch_out.move_x, -1.0f, 1.0f);
            in.move_forward = std::clamp(in.move_forward + touch_out.move_y, -1.0f, 1.0f);
            in.jump_held      = in.jump_held      || touch_out.jump_held;
            in.jump_pressed   = in.jump_pressed   || touch_out.jump_pressed;
            in.crouch_held    = in.crouch_held    || touch_out.crouch_held;
            in.crouch_pressed = in.crouch_pressed || touch_out.crouch_pressed;
            // Crouched on a wall: the tap that stands up is a new press, and lets go
            if (touch_out.crouch_tapped_off && qm_state.wall_running && qm_params.wall_run_crouch_hold) in.crouch_pressed = true;
            // Latched touch crouch ends with a jump. A tap that lets go of a wall, ledge or rope is only a tap.
            if (touch_out.crouch_pressed) {
                crouch_release = qm_state.wall_running || apex_traversal.is_active() || gr_is_attached(&gr_state);
            } else if (in.jump_pressed) {
                crouch_release = true;
            }
            in.dash_pressed   = in.dash_pressed   || touch_out.dash_pressed;
            in.grapple_held    = in.grapple_held    || touch_out.grapple_held;
            in.grapple_pressed = in.grapple_pressed || touch_out.grapple_pressed;
            if (!swapped_weapon) {
                in.fire_held    = in.fire_held    || touch_out.fire_held;
                in.fire_pressed = in.fire_pressed || touch_out.fire_pressed;
            }
            // Touch ADS (Toggle by default, or Hold) is owned directly by mods/touch-controls
            in.touch_ads_held  = touch_out.ads_held;
            in.touch_gyro_held = touch_out.gyro_held;
            touch_look_dx = touch_out.look_dx_deg;
            touch_look_dy = touch_out.look_dy_deg;
        } else if (!input.has_gamepad()) {
            // Mode-2 gimbals from mods/touch-controls (non-centering throttle, momentary ARM edge)
            touch_rc.left_x          = touch_out.fpv_yaw;
            touch_rc.left_y          = touch_out.fpv_throttle;
            touch_rc.right_x         = touch_out.fpv_roll;
            touch_rc.right_y         = touch_out.fpv_pitch;
            touch_rc.btn_arm         = touch_out.fpv_arm_pressed;
            touch_rc.pre_conditioned = true;
            touch_rc_active          = true;
        }
    }

    const bool touch_plays = allow_touch_gameplay && !fpv_mode;
    assist.touch_held = touch_plays && (touch_out.look_active || std::hypot(touch_out.move_x, touch_out.move_y) > assist.cfg.min_move);
    assist.touch_edge = touch_plays && touch_out.look_edge != 0;

    // Trackpad look rides the touch-look path (degrees, zoom-scaled, fed to free-aim as pointer input)
    touch_look_dx += last_trackpad_deg[0];
    touch_look_dy += last_trackpad_deg[1];

    // Handle ADS toggle mode uniformly for both RMB, touch ADS, and controller L2 rising edges
    if (should_toggle_ads(ads_toggle_mode, fpv_mode, routing, in.kbm_ads_pressed, in.gp_ads_pressed)) {
        ads_toggled_on = !ads_toggled_on;
    }

    // Damped spring decay for viewmodel recoil + muzzle flash + visual timers
    {
        constexpr float kRecoilOmega = 24.0f;
        constexpr float kRecoilZeta  = 0.78f;
        const float acc = -kRecoilOmega * kRecoilOmega * recoil_kick - 2.0f * kRecoilZeta * kRecoilOmega * recoil_vel;
        recoil_vel  += acc * dt;
        recoil_kick += recoil_vel * dt;
        if (recoil_kick < 0.0f) {
            recoil_kick = 0.0f;
            if (recoil_vel < 0.0f) recoil_vel = 0.0f;
        }
        recoil_roll_deg *= std::exp(-dt * 18.0f);
    }
    muzzle_flash_timer = std::max(0.0f, muzzle_flash_timer - dt);
    hit_marker_timer   = std::max(0.0f, hit_marker_timer - dt);
    if (last_hit_timer > 0.0f) {
        last_hit_timer = std::max(0.0f, last_hit_timer - dt);
        if (last_hit_timer <= 0.0f) last_hit_text.clear();
    }
    duel_damage_flash  = std::max(0.0f, duel_damage_flash - dt * 2.2f);
    for (auto& di : duel_damage_indicators) di.time_left -= dt;
    duel_damage_indicators.erase(
        std::remove_if(duel_damage_indicators.begin(), duel_damage_indicators.end(),
                       [](const DamageIndicator& d) { return d.time_left <= 0.0f; }),
        duel_damage_indicators.end());
    for (auto& tr : tracers) tr.time_left -= dt;
    tracers.erase(std::remove_if(tracers.begin(), tracers.end(),
                                 [](const TracerBeam& b) { return b.time_left <= 0.0f; }),
                  tracers.end());

    for (FadingBeam& b : shot_beams) b.left_sec -= dt;
    std::erase_if(shot_beams, [](const FadingBeam& b) { return b.left_sec <= 0.0f; });

    // Decay Apex technique pills & timing feedback toast on real frame dt (so slow-mo keeps HUD snappy)
    if (movement_feedback_active()) move_result.advance(dt);
    else move_result = {};
    for (auto& tt : technique_toasts) tt.time_left -= dt;
    technique_toasts.erase(
        std::remove_if(technique_toasts.begin(), technique_toasts.end(),
                       [](const TechniqueToast& t) { return t.time_left <= 0.0f; }),
        technique_toasts.end());
    if (timing_toast.time_left > 0.0f) {
        timing_toast.time_left = std::max(0.0f, timing_toast.time_left - dt);
    }

    // Update moving Aiming Range targets continuously to Frame N+1 (paused during Touch Layout Editor)
    if (!touch_editor.active) {
        gym.update_targets(static_cast<float>(sim_time_sec), dt);
    }

    // Weapons: D-pad Right / Left cycle (rising edge); keep the fire controller in sync with live stat edits before firing
    {
        const bool r_now = routing.allow_gamepad && input.is_button_held(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
        const bool l_now = routing.allow_gamepad && input.is_button_held(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        const bool r_new = r_now && !prev_gp_dpad_right;
        if (wallride.active && !modal_ui_open) {
            if (r_new) wall_ride_go_to(wallride.station + 1);
            if (l_now && !prev_gp_dpad_left) wall_ride_go_to(wallride.station - 1);
        } else if (r_new && !modal_ui_open && !pogo.active && !swinging() && !course_active() && !gear.active && !fpv_mode &&
                   input.is_button_held(SDL_GAMEPAD_BUTTON_LEFT_STICK)) { // L3 + Right starts Wall Ride
            toggle_wall_ride_mode();
            prev_gp_dpad_right = true;
        }
        // Y with left or right changes the grenade
        const bool pad_nades = routing.allow_gamepad && !modal_ui_open && nades_usable() && in.gp_north && static_cast<GyroButton>(wa_gyro_button) != GyroButton::North;
        if (pad_nades) {
            if (r_new) in.nade_step = 1;
            if (l_now && !prev_gp_dpad_left) in.nade_step = -1;
        } else if (!modal_ui_open && !pogo.active && !rope.active && !gear.active && !wallride.active && !course_active() &&
            !fpv_mode && in.gp_lb && r_now && !prev_gp_dpad_right) {
            if (web.active) web.switchEquip = true;
            else toggle_web_mode();
        } else if (!pogo.active && !swinging() && !course_active() && !gear.active && !wallride.active && !fpv_mode && r_now && !prev_gp_dpad_right) {
            pick_weapon(step_weapon(current_weapon, 1));
        }
        if (gear.active && !modal_ui_open && r_now && !prev_gp_dpad_right) gear.toggle_auto();
        if (!pad_nades && !pogo.active && !swinging() && !course_active() && !gear.active && !wallride.active && !fpv_mode && l_now && !prev_gp_dpad_left) {
            pick_weapon(step_weapon(current_weapon, -1));
        }
        // Held, it goes on from group to group
        const int held = !pogo.active && !swinging() && !course_active() && !gear.active && !wallride.active && !fpv_mode && !in.gp_lb && !pad_nades ? static_cast<int>(r_now) - static_cast<int>(l_now) : 0;
        dpad_hold_sec = held != 0 ? dpad_hold_sec + dt : 0.0f;
        if (dpad_hold_sec >= 0.40f) {
            dpad_hold_sec -= 0.35f;
            pick_weapon(step_weapon_group(current_weapon, held));
        }
        weapon_strip_timer = std::max(0.0f, weapon_strip_timer - dt);
#if SB_WITH_POGO
        if (pogo.active && l_now && !prev_gp_dpad_left) {
            if (in.gp_lb) pogo.start_tower(false,true);
            else if (pogo.tower.active) pogo.enter(physics,cam_yaw_rad);
            else pogo.start_tower(false);
        }
        if (pogo.active && r_now && !prev_gp_dpad_right) {
            if (in.gp_lb) pogo.start_spar();
            else pogo.start_tower(true);
        }
#endif
        prev_gp_dpad_right = r_now;
        prev_gp_dpad_left  = l_now;
        weapon_fire.auto_fire = weapon().auto_fire;
        weapon_fire.fire_rpm  = weapon().rpm;
    }

    const bool drill_was_active = drill.active();

#if SB_WITH_POGO
    if (pogo.active && !fpv_mode) {
        // Pogo Action: map inputs to pogo actions (WASD: E/Q/T/Ctrl; ESDF: R/W/Y/Z/Ctrl)
        const bool kbm = routing.allow_kbm;
        const bool gp  = routing.allow_gamepad;
        const bool esdf = input.bindings.is_esdf();
        int num_keys = 0;
        const bool* keys = kbm ? SDL_GetKeyboardState(&num_keys) : nullptr;
        auto key_held = [&](int sc) -> bool { return keys && sc > 0 && sc < num_keys && keys[sc]; };
        SDL_MouseButtonFlags mb = 0;
        if (kbm && !touch_controls_enabled) mb = SDL_GetMouseState(nullptr, nullptr);
        uint32_t held = 0;
        if (in.jump_held || (allow_touch_gameplay && touch_out.jump_pressed)) held |= PA_BTN_JUMP;
        if (key_held(input.bindings.sprint) || (gp && in.right_trigger > 0.35f) ||
            (allow_touch_gameplay && touch_out.sprint_held)) held |= PA_BTN_SPRINT;
        if (key_held(esdf ? SDL_SCANCODE_R : SDL_SCANCODE_E) || (gp && in.gp_rb) ||
            (allow_touch_gameplay && touch_out.dash_pressed))
            held |= PA_BTN_DASH;
        if (key_held(esdf ? SDL_SCANCODE_W : SDL_SCANCODE_Q) || (gp && in.left_trigger > 0.35f) ||
            (allow_touch_gameplay && (touch_out.crouch_held || touch_out.crouch_pressed)))
            held |= PA_BTN_DIVE;
        if ((mb & SDL_BUTTON_RMASK) || (gp && in.gp_north) || (allow_touch_gameplay && (touch_out.fire_held || touch_out.fire_pressed)))
            held |= PA_BTN_ATTACK;
        if ((mb & SDL_BUTTON_LMASK) || (gp && in.gp_west) ||
            (allow_touch_gameplay && touch_out.ads_pressed)) held |= PA_BTN_COMBO;
        if (key_held(esdf ? SDL_SCANCODE_Y : SDL_SCANCODE_T) || key_held(SDL_SCANCODE_LCTRL) ||
            (esdf && key_held(SDL_SCANCODE_Z)) || (mb & SDL_BUTTON_MMASK) || (gp && in.gp_lb) ||
            (allow_touch_gameplay && touch_out.lock_held))
            held |= PA_BTN_LOCK_ON;

        PogoFrameInput pin{};
        pin.move_x   = in.move_right;
        pin.move_y   = in.move_forward;
        pin.held     = held;
        pin.look_x   = gp ? in.look_stick_x : 0.0f;
        pin.look_y   = gp ? in.look_stick_y : 0.0f;
        pin.mouse_dx = kbm ? in.mouse_dx : 0.0f;
        pin.mouse_dy = kbm ? in.mouse_dy : 0.0f;
        // Touch and trackpad deltas are degrees (+up), mouse deltas are pixels (+down).
        if (pogo.params.mouse_deg_per_px > 0.0f) {
            pin.mouse_dx += touch_look_dx / pogo.params.mouse_deg_per_px;
            pin.mouse_dy -= touch_look_dy / pogo.params.mouse_deg_per_px;
        }
        const bool retry = gp && input.is_button_held(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        if ((retry && !pogo.retry_down) || (allow_touch_gameplay && touch_out.gyro_pressed)) {
            if (pogo.spar.active) pogo.start_spar(pogo.spar.room);
            else if (!pogo.tower.active || pogo.tower.finished())
                pogo.start_tower(pogo.tower.active && pogo.tower.timed,pogo.tower.active && pogo.tower.hard);
            else pogo.retry();
        }
        pogo.retry_down = retry;
        int previous = pogo.pogo_total;
        auto before=pogo.spar;
        int swings=pogo.swings;
        pogo.step(physics, pin, dt);
        if (pogo.spar.active && before.life!=pogo.spar.life)
            weapon_audio.trigger_headshot_confirm(before.life>pogo.spar.life ? .13f : .94f);
        else if (pogo.spar.active && before.shell!=pogo.spar.shell)
            weapon_audio.trigger_headshot_confirm(pogo.spar.shell ? .54f : 1.f);
        else if (pogo.spar.active && before.phase!=pogo.spar.phase && pogo.spar.phase!=Spar::Orbit)
            weapon_audio.trigger_headshot_confirm(pogo.spar.phase==Spar::Recover ? .72f : .21f);
        else if (swings!=pogo.swings) weapon_audio.trigger_headshot_confirm(.29f);
        movement.pogo(pogo.sound_events, pogo.sound_land, (kbm || gp || allow_touch_gameplay) && window_focused);
        pogo.sound_events = 0;
        pogo.sound_land   = 0.0f;
        if (pogo.tower.active && previous != pogo.pogo_total) {
            constexpr float notes[] = {.25f,.281f,.315f,.375f,.42f,.5f,.562f,.63f};
            weapon_audio.trigger_headshot_confirm(notes[std::clamp(pogo.tower.streak-1,0,7)]);
        }
        player_char = physics.query_character_state();
        edge_latch.clear();
        step_range_sim(dt, in, 0.0f, 0.0f, false);
    } else
#endif
    if (wallride.active && !fpv_mode) {
        // Wall Ride: look through the normal aim path, then let mods/wall-ride move the player
        const bool playing = routing.allow_kbm || routing.allow_gamepad;
        InputFrame look = in;
        look.ads_held = look.touch_ads_held = false;
        ads_toggled_on = false;
        step_fps_aim(look, dt, playing, touch_look_dx, touch_look_dy);

        WallRideFrameInput win{};
        win.move_x       = in.move_right;
        win.move_y       = in.move_forward;
        win.jump_held    = in.jump_held;
        win.jump_pressed = in.jump_pressed;
        win.hop_pressed  = in.fire_held && !wallride_hop_held;
        win.drop_held    = in.crouch_held;
        wallride_hop_held = in.fire_held;
        // An open menu pauses the ride, unless a controller is live-testing settings
        if (!modal_ui_open || (routing.allow_gamepad && input.has_gamepad())) {
            wallride.step(physics, win, dt, cam_yaw_rad, movement.audio);
        }
        player_char = physics.query_character_state();
        edge_latch.clear();
        step_range_sim(dt, in, 0.0f, 0.0f, false);
    } else if (parkour.active && !fpv_mode) {
        step_parkour(in, dt, window_focused, routing.allow_kbm || routing.allow_gamepad, touch_look_dx, touch_look_dy);
    } else if (lesson.active && !fpv_mode) {
        step_lesson(in, dt, window_focused, routing.allow_kbm || routing.allow_gamepad, touch_look_dx, touch_look_dy);
    } else if (swinging() && !fpv_mode) {
        const bool playing = routing.allow_kbm || routing.allow_gamepad;
        InputFrame look = in;
        look.ads_held = look.touch_ads_held = false; // The aim buttons swing here
        ads_toggled_on = false;
        step_fps_aim(look, dt, playing, touch_look_dx, touch_look_dy);

        RopeFrameInput rin{};
        rin.move_x       = in.move_right;
        rin.move_y       = in.move_forward;
        rin.jump_held    = in.jump_held;
        rin.jump_pressed = in.jump_pressed;
        rin.swing_held   = in.fire_held || in.ads_held || in.grapple_held || in.touch_ads_held;
        rin.looking      = std::fabs(in.mouse_dx) + std::fabs(in.mouse_dy) > 0.5f || last_look_stick_mag > 0.12f ||
                           std::fabs(touch_look_dx) + std::fabs(touch_look_dy) > 0.05f;
        // An open menu pauses the flight, unless a controller is live-testing settings
        if (web.active) {
            if (!modal_ui_open || (routing.allow_gamepad && input.has_gamepad()))
                web.step(physics, dt, camera_basis_from_yaw_pitch(cam_yaw_rad,cam_pitch_rad),
                         rin.move_x, rin.move_y, in.fire_held || in.fire_pressed, rin.jump_pressed || rin.jump_held);
        } else if (rope.autopilot || !modal_ui_open || (routing.allow_gamepad && input.has_gamepad())) {
            rope.step(physics, rin, dt, cam_yaw_rad, cam_pitch_rad);
        }
        player_char = physics.query_character_state();
        edge_latch.clear();
        step_range_sim(dt, in, 0.0f, 0.0f, false);
    } else if (gear.active && !fpv_mode) {
        // Maneuver Gear: look through the normal aim path, then let mods/maneuver-gear move the player
        const bool playing = routing.allow_kbm || routing.allow_gamepad;
        InputFrame look = in;
        look.ads_held = look.touch_ads_held = false; // The aim buttons are hooks here
        ads_toggled_on = false;
        step_fps_aim(look, dt, playing, touch_look_dx, touch_look_dy);

        const bool* keys = routing.allow_kbm ? SDL_GetKeyboardState(nullptr) : nullptr;
        auto key = [&](int k) { return keys && keys[k]; };
        const GearKeys gk = gear_keys(input.bindings.keyboard_layout);
        GearFrameInput gin{};
        gin.move_x       = in.move_right;
        gin.move_y       = in.move_forward;
        gin.hook[0]      = in.fire_held || key(gk.left);
        gin.hook[1]      = in.ads_held || in.touch_ads_held || key(gk.right);
        gear.trigger[0] = in.left_trigger > (gear.trigger[0] ? 0.28f : 0.35f);
        gear.trigger[1] = in.right_trigger > (gear.trigger[1] ? 0.36f : 0.45f);
        if (gear.trigger[0] || gear.trigger[1]) { // On a pad left is left: LT also counts as ads, RT as fire
            gin.hook[0] = gear.trigger[0];
            gin.hook[1] = gear.trigger[1];
        }
        gin.both         = key(gk.both) || in.gp_north || (allow_touch_gameplay && touch_out.hooks_both_held) ||
                           (routing.allow_kbm && (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_MMASK) != 0);
        gin.reel_held    = in.jump_held || in.gp_rb;
        const bool pad[2] = {in.gp_east, in.gp_west};
        for (int i = 0; i < 2; ++i) gear.pad_wait[i] = !routing.allow_gamepad || (gear.pad_wait[i] && pad[i]);
        const bool pad_gas = gear.classic ? in.gp_west : in.gp_east && !gear.pad_wait[0];
        gin.gas_held     = key(input.bindings.sprint) || in.gp_lb || pad_gas || (allow_touch_gameplay && touch_out.sprint_held);
        gin.jump_pressed = in.jump_pressed;
        gin.jump_held    = in.jump_held;
        gin.crouch_held  = in.crouch_held;
        if (!gear.classic) // B is gas here, so only R3 of the controller's crouch buttons
            gin.crouch_held = in.key_crouch_held || (allow_touch_gameplay && touch_out.crouch_held) || (routing.allow_gamepad && input.is_button_held(SDL_GAMEPAD_BUTTON_RIGHT_STICK));
        gin.looking      = std::fabs(in.mouse_dx) + std::fabs(in.mouse_dy) > 0.5f || last_look_stick_mag > 0.12f ||
                           std::fabs(touch_look_dx) + std::fabs(touch_look_dy) > 0.05f;
        gin.slash        = key(gk.slash) || (allow_touch_gameplay && touch_out.slash_held) || (!gear.classic && in.gp_west && !gear.pad_wait[1]) ||
                           (gear.classic && routing.allow_gamepad && (input.is_button_held(SDL_GAMEPAD_BUTTON_LEFT_STICK) || input.is_button_held(SDL_GAMEPAD_BUTTON_DPAD_LEFT)));
#if !defined(__EMSCRIPTEN__) // A browser goes back and forward with these
        gin.slash = gin.slash || (routing.allow_kbm && (SDL_GetMouseState(nullptr, nullptr) & (SDL_BUTTON_X1MASK | SDL_BUTTON_X2MASK)) != 0);
#endif
        gin.touch        = touch_controls_enabled && !input.has_gamepad();
        // An open menu pauses the flight, unless a controller is live-testing settings
        if (gear.autopilot || !modal_ui_open || (routing.allow_gamepad && input.has_gamepad())) {
            gear.step(physics, gin, dt, cam_yaw_rad, cam_pitch_rad);
        }
        if (gear.flow_save) { // The run is over, so nobody notices the moment it takes
            gear.flow_save = false;
            flush_settings_autosave();
        }
        player_char = physics.query_character_state();
        edge_latch.clear();
        step_range_sim(dt, in, 0.0f, 0.0f, false);
    } else if (!fpv_mode) {
        const bool active_fps = routing.allow_kbm || routing.allow_gamepad;

        // 1. Advance aim and camera recoil recovery to Frame N+1
        step_fps_aim(in, dt, active_fps, touch_look_dx, touch_look_dy);
        if (recoil_debt_deg > 1e-4f) {
            const float back = recoil_debt_deg * (1.0f - std::exp(-std::max(0.1f, weapon().recoil_recover_hz) * dt));
            recoil_debt_deg -= back;
            cam_pitch_rad = std::clamp(cam_pitch_rad - back * kDegToRad, -89.0f * kDegToRad, 89.0f * kDegToRad);
        } else {
            recoil_debt_deg = 0.0f;
        }

        // Scripted bots that strafe during physics ticks set move inputs before fixed-step movement
        if (adv_bot_enabled && adv_trainer.active() && adv_trainer.phase() == AdvPhase::Running &&
            adv_trainer.config().scenario == AdvScenarioId::MovementAiming) {
            in.move_right = (std::sin(static_cast<float>(sim_time_sec) * 2.2f) >= 0.0f) ? 1.0f : -1.0f;
        }
        if (duel_player_bot && duel.active() && duel.fighting() && duel.bot_alive()) {
            const float dist = std::max(0.5f, length(duel.bot_zone_aim_point(DummyZone::UpperBody) - eye_position()));
            if (dist > 14.0f) in.move_forward = 0.75f;
            else if (dist < 8.0f) in.move_forward = -0.5f;
            in.move_right = (std::sin(static_cast<float>(sim_time_sec) * 2.4f) >= 0.0f) ? 0.85f : -0.85f;
        }

        // 2. Apex Practice Mode hotkeys (Quick Reset R, Bookmark J, Slow-Mo T)
        bool did_quick_reset = false;
        if (active_fps && is_in_apex_context()) {
            if (in.slowmo_toggle_pressed) {
                slowmo_active = !slowmo_active;
                char msg[64];
                std::snprintf(msg, sizeof(msg), slowmo_active ? "SLOW-MO ON (%.2fx)" : "SLOW-MO OFF (1.00x)", slowmo_scale);
                push_timing_feedback(msg, 0.0f, TimingGradeKind::Neutral);
            }
            if (in.bookmark_save_pressed) {
                apex_course.set_bookmark(player_char.feet_pos, cam_yaw_rad, cam_pitch_rad);
                push_timing_feedback("Practice Bookmark Saved", 0.0f, TimingGradeKind::Good);
                weapon_audio.trigger_bolt_ready();
            }
            if (in.quick_reset_pressed) {
                perform_apex_quick_reset();
                did_quick_reset = true;
            }
        }

        // 2b. Advance player movement physics to Frame N+1 so eye_position() matches the rendered frame
        // Latch rising-edge presses so 0-substep frames (when render FPS > physics tick Hz) never drop inputs
        // Controller Lurch: the pad's own stick only (the touch stick has its own path), and never over held keys
        int move_presses = in.digital_move_press_count;
        if (!controller_lurch || !active_fps) {
            move_stick_press = {};
        } else if (qm_stick_press_step(&move_stick_press, in.left_stick_x, in.left_stick_y, dt) && in.analog_move_active) {
            ++move_presses;
        }
        if (active_fps && !did_quick_reset) {
            edge_latch.accumulate_extended(
                in.jump_pressed,
                in.crouch_pressed,
                in.dash_pressed,
                in.grapple_pressed,
                in.boost_pressed,
                false,
                false,
                false,
                in.tap_strafe_w_pulses,
                move_presses,
                in.jump_before_crouch_this_frame,
                in.move_forward,
                in.move_right);
        } else {
            edge_latch.clear();
        }

        if (!did_quick_reset) {
            const double effective_dt = static_cast<double>(dt) *
                (slowmo_active ? static_cast<double>(std::clamp(slowmo_scale, 0.10f, 1.0f)) : 1.0);
            const double fixed_dt_d = 1.0 / static_cast<double>(std::clamp(physics_tick_hz, 60, 240));
            const float  fixed_dt   = static_cast<float>(fixed_dt_d);
            sim_accumulator = std::min(sim_accumulator + effective_dt, fixed_dt_d * 8.0);
            const bool stepped = sim_accumulator + 1e-7 >= fixed_dt_d;
            while (sim_accumulator + 1e-7 >= fixed_dt_d) {
                InputFrame sub_in = in;
                LatchedSubstepEdges sub{};
                if (active_fps) {
                    sub = edge_latch.consume_substep();
                    sub_in.jump_pressed    = sub.jump_pressed;
                    sub_in.crouch_pressed  = sub.crouch_pressed;
                    sub_in.dash_pressed    = sub.dash_pressed;
                    sub_in.grapple_pressed = sub.grapple_pressed;
                    sub_in.boost_pressed   = sub.boost_pressed;
                } else {
                    sub_in.move_forward = sub_in.move_right = 0.0f;
                    sub_in.jump_held = sub_in.jump_pressed = false;
                    sub_in.crouch_held = sub_in.crouch_pressed = false;
                    sub_in.dash_pressed = false;
                    sub_in.grapple_held = sub_in.grapple_pressed = false;
                    sub_in.boost_pressed = false;
                }
                step_fps_physics(sub_in, sub, fixed_dt);
                step_movement_sounds(fixed_dt, active_fps && window_focused);
                sim_accumulator = std::max(0.0, sim_accumulator - fixed_dt_d);
            }
            if (stepped && (crouch_release || apex_traversal.is_active())) {
                touch.clear_crouch_toggle();
                if (!qm_state.sliding) input.release_crouch(); // the slide of a superglide goes on
                crouch_release = false;
            }
        }
        recover_fallen_player();

        // 3. Advance range simulation (discs, dummies, drill, trainer, duel) to Frame N+1 before hitscan firing
        step_range_sim(dt, in, touch_look_dx, touch_look_dy, active_fps);

        // 4. Optional scripted bots aim at Frame N+1 targets from Frame N+1 eye_position(), then resolve weapon firing
        apply_range_bot(dt, in);
        apply_adv_bot(dt, in);
        apply_duel_player_bot(dt, in);

        int shots = 0;
        step_bolts(dt);
        if (shot_mode() == 2 && !duel.fighting() && !nades.live.empty()) nades.clear(); // a grenade ended the round
        step_nades(dt, in, active_fps && !modal_ui_open);
        step_blasts(dt);
        nade_drop_shown += (nades.drop() - nade_drop_shown) * (1.0f - std::exp(-14.0f * dt));
        if (weapon().gun >= 0) {
            shots = step_pilot_gun(dt, in, active_fps);
        } else {
            const bool free_hand = !nades.busy();
            shots = weapon_fire.update(dt, active_fps, in.fire_held && free_hand, in.fire_pressed && free_hand);
            for (int s = 0; s < shots; ++s) {
                fire_hitscan();
            }
        }
        if (range_bot != RangeBot::Off) range_bot_shots += shots;

        // Manual-cycle feedback (Sniper bolt / Shotgun pump): read-only view of the cooldown (ready on exact frame next shot is allowed)
        if (weapon().has_cycle_feedback()) {
            const pg_gun* gun_bolt = weapon().gun >= 0 ? weapon_gun(weapon()) : nullptr;
            const float bolt_sec = gun_bolt ? 1.0f / gun_bolt->fire_rate_per_sec + gun_bolt->rechamber_sec : 0.0f;
            const BoltCycleTracker::Events bev = gun_bolt
                ? bolt.update(pilot.out.bolt_frac < 0.0f ? 0.0f : (1.0f - pilot.out.bolt_frac) * bolt_sec, bolt_sec, dt)
                : bolt.update(weapon_fire.cooldown_sec, weapon_fire.shot_interval_sec(), dt);
            if (weapon().bolt_action) {
                if (bev.ready) {
                    weapon_audio.trigger_bolt_ready();
                } else if (bev.phase_changed) {
                    if (bev.phase == BoltPhase::Lift)      weapon_audio.trigger_bolt_mech(1);
                    else if (bev.phase == BoltPhase::Pull) weapon_audio.trigger_bolt_mech(2);
                    else if (bev.phase == BoltPhase::Push) weapon_audio.trigger_bolt_mech(3);
                }
            } else if (bev.ready) {
                // Crisp ready click when the shotgun pump locks back forward
                weapon_audio.trigger_bolt_ready();
            }
        } else if (bolt.cycling || bolt.ready_cue_s > 0.0f) {
            bolt.reset();
        }
    } else {
        edge_latch.clear();
        step_range_sim(dt, in, touch_look_dx, touch_look_dy, false);
    }

    // Movement loops run only while the player is really playing the normal mode or a parkour run
    movement.frame(dt, !pogo.active && !swinging() && !gear.active && !wallride.active && !fpv_mode && window_focused &&
                           (!parkour.active || (parkour.in_run() && !ui_open)) &&
                           (!lesson.active || (lesson.running && !ui_open)) &&
                           (routing.allow_kbm || routing.allow_gamepad));

    // 5. Rebuild range render geometry from post-shot Frame N+1 state (broken discs disappear & shards spawn same frame)
    rebuild_range_render_items(drill_was_active);

    // Update FPV host channel / keyboard arm & reset pulses every frame (gamepad bypasses menu when enabled!)
    const bool allow_fpv_rc = fpv_mode && (routing.allow_gamepad || allow_touch_gameplay);
    fpv.apply_host_controls(in, allow_fpv_rc, input.has_gamepad(), dt, touch_rc_active ? &touch_rc : nullptr);

    // Tick libfpv every frame so drone state/audio/preview stay live even when standing beside it in FPS mode
    fpv.set_active_mode(fpv_mode, fpv_cam_view);
    fpv.tick(dt);
}

void SandboxApp::render(int fb_w, int fb_h, int win_w, int win_h, float ui_scale, float frame_dt) {
    if (fb_w <= 0 || fb_h <= 0) return;

    // ASCII mode renders the scene off-screen, then draws it as glyphs; when off the FPS path stays direct.
    const bool ascii = ascii_mode;
#if SB_WITH_FPV
    renderer.ensure_fbo(fb_w, fb_h);
#else
    if (ascii) renderer.ensure_fbo(fb_w, fb_h);
#endif
    // Cell size scales with the OS/browser content scale (ui_scale = display scale / pixel density)
    const float content_scale = ui_scale * (win_w > 0 ? static_cast<float>(fb_w) / static_cast<float>(win_w) : 1.0f);
    const int ascii_cell = asc_cell_px(content_scale);
    const float aspect = static_cast<float>(fb_w) / static_cast<float>(fb_h);

    Mat4 view{};
    Mat4 proj{};
    Vec3 eye{};

#if SB_WITH_POGO
    if (pogo.active && !fpv_mode) {
        Vec3 right{}, up{}, fwd{};
        float fovy = 85.0f;
        pogo.camera(physics, eye, right, up, fwd, fovy);
        view = mat4_view_from_basis(eye, right, up, fwd);
        proj = mat4_perspective(fovy, aspect, 0.08f, 450.0f);
        std::vector<RenderBox> boxes;
        if (!pogo.tower.active) boxes = range_boxes;
        pogo.append_render_boxes(boxes);
        renderer.actor = pogo.actor_pose();
        glBindFramebuffer(GL_FRAMEBUFFER, ascii ? renderer.fbo_handle() : 0);
        if (pogo.tower.active)
            renderer.render_world(view,proj,eye,{},{},{},fb_w,fb_h,&boxes,nullptr,true);
        else renderer.render_world(view, proj, eye, gym.targets, tracers, fpv.drone_render_params(true), fb_w, fb_h, &boxes,
                                   &range_disc_items);
        renderer.actor.visible = false;
        if (ascii) renderer.render_ascii_to_screen(fb_w, fb_h, ascii_cell, ascii_edges);
    } else
#endif
    if (parkour.active && !fpv_mode) {
        render_parkour(eye, view, proj, aspect, ascii ? renderer.fbo_handle() : 0, fb_w, fb_h);
    } else if (lesson.active && !fpv_mode) {
        render_lesson(eye, view, proj, aspect, ascii ? renderer.fbo_handle() : 0, fb_w, fb_h);
        if (ascii) renderer.render_ascii_to_screen(fb_w, fb_h, ascii_cell, ascii_edges);
    } else if (web.active && !fpv_mode) {
        const auto b = camera_basis_from_yaw_pitch(cam_yaw_rad, cam_pitch_rad);
        eye = web.eye;
        std::vector<RenderBox> boxes;
        std::vector<OrientedBeam> beams;
        for (auto& line:web.lines) beams.push_back({line.a,line.b,line.width,line.color,.9f});
        for (auto& dust:web.dust) {
            float r=dust.size*dust.life/.34f;
            boxes.push_back({dust.p,{r,r,r},dust.life*11,Vec3{1,.94f,.86f}*dust.shade,.15f});
        }
        if (web.vehicle) {
            Vec3 c=web.car;
            boxes.push_back({c+Vec3{0,0,-.17f},{1,2.2f,.42f},0,{.91f,.29f,.06f},.05f});
            boxes.push_back({c+Vec3{0,-.15f,.54f},{.92f,1.25f,.31f},0,{.08f,.22f,.31f},.08f});
            for (float side:{-1.f,1.f}) for (float end:{-1.f,1.f}) {
                boxes.push_back({c+Vec3{side*.89f,end*1.42f,-.51f},{.17f,.36f,.36f},0,{.045f,.045f,.05f},0});
                boxes.push_back({c+Vec3{side*.7f,end*2.21f,0},{.21f,.025f,.11f},0,end>0?Vec3{1,1,.7f}:Vec3{1,.08f,.02f},1});
            }
        }
        view = mat4_view_from_basis(eye,b.right,b.up,b.forward);
        proj = mat4_perspective(web.fov,aspect,.08f,450.f);
        web.actor.mesh(web.character);
        renderer.moving_mesh=&web.character;
        glBindFramebuffer(GL_FRAMEBUFFER, ascii ? renderer.fbo_handle() : 0);
        renderer.render_world(view,proj,eye,{},{},{},fb_w,fb_h,&boxes,nullptr,false,&beams);
        renderer.moving_mesh=nullptr;
        if (ascii) renderer.render_ascii_to_screen(fb_w,fb_h,ascii_cell,ascii_edges);
        // ImGui consumes logical window coordinates and scales to the framebuffer.
        web.paint(win_w,win_h);
    } else if (wallride.active && !fpv_mode) {
        const CameraBasis basis = camera_basis_rolled(camera_basis_from_yaw_pitch(cam_yaw_rad, cam_pitch_rad), wallride.lean);
        eye  = wallride.feet + Vec3{0.0f, 0.0f, PhysicsWorld::kStandEyeHeight};
        view = mat4_view_from_basis(eye, basis.right, basis.up, basis.forward);
        proj = mat4_perspective(base_world_fovy_deg, aspect, 0.08f, 450.0f);
        glBindFramebuffer(GL_FRAMEBUFFER, ascii ? renderer.fbo_handle() : 0);
        renderer.render_world(view, proj, eye, {}, {}, {}, fb_w, fb_h, nullptr, nullptr, false, nullptr);
        if (ascii) renderer.render_ascii_to_screen(fb_w, fb_h, ascii_cell, ascii_edges);
    } else if (rope.active && !fpv_mode) {
        const CameraBasis basis = camera_basis_from_yaw_pitch(cam_yaw_rad, cam_pitch_rad);
        float fovy = base_world_fovy_deg;
        rope.camera(physics, basis.forward, basis.right, base_world_fovy_deg, eye, fovy);
        view = mat4_view_from_basis(eye, basis.right, basis.up, basis.forward);
        proj = mat4_perspective(fovy, aspect, 0.08f, 450.0f);
        std::vector<RenderBox>    boxes;
        std::vector<OrientedBeam> beams;
        rope.append_visuals(boxes, beams, rope_character_, cam_yaw_rad);
        renderer.moving_mesh = &rope_character_;
        glBindFramebuffer(GL_FRAMEBUFFER, ascii ? renderer.fbo_handle() : 0);
        renderer.render_world(view, proj, eye, {}, {}, {}, fb_w, fb_h, &boxes, nullptr, false, &beams);
        renderer.moving_mesh = nullptr;
        if (ascii) renderer.render_ascii_to_screen(fb_w, fb_h, ascii_cell, ascii_edges);
    } else if (gear.active && !fpv_mode) {
        const CameraBasis basis = camera_basis_from_yaw_pitch(cam_yaw_rad, cam_pitch_rad);
        float fovy = base_world_fovy_deg;
        gear.camera(basis.forward, base_world_fovy_deg, eye, fovy);
        view = mat4_view_from_basis(eye, basis.right, basis.up, basis.forward);
        proj = mat4_perspective(fovy, aspect, 0.08f, 450.0f);
        std::vector<RenderBox>    boxes;
        std::vector<OrientedBeam> beams;
        std::vector<RenderProp>   props;
        gear.append_visuals(boxes, beams, props, gear_character_, cam_yaw_rad);
        if (!props.empty() && !renderer.has_props()) { // The first time
            std::vector<MeshData> parts(kDummyMeshes);
            for (int i = 0; i < kDummyMeshes; ++i) build_dummy_mesh(i, parts[static_cast<size_t>(i)]);
            renderer.load_props(parts);
        }
        renderer.props = &props;
        renderer.moving_mesh = &gear_character_;
        glBindFramebuffer(GL_FRAMEBUFFER, ascii ? renderer.fbo_handle() : 0);
        renderer.render_world(view, proj, eye, {}, {}, {}, fb_w, fb_h, &boxes, nullptr, false, &beams);
        renderer.moving_mesh = nullptr;
        renderer.props = nullptr;
        if (ascii) renderer.render_ascii_to_screen(fb_w, fb_h, ascii_cell, ascii_edges);
    } else if (!fpv_mode) {
        eye = {
            player_char.feet_pos.x,
            player_char.feet_pos.y,
            player_char.feet_pos.z + smoothed_eye_h,
        };
        CameraBasis basis = view_basis();
        if (const float shake = blasts.shake * blasts.shake * blasts.effects; shake > 1e-4f) {
            // Only the picture moves, never the aim. Kept small, so nothing leaves the crosshair by much
            const float t = 31.0f * blasts.clock;
            basis = camera_basis_rolled(basis, 0.022f * shake * std::sin(1.3f * t));
            eye = eye + basis.right * (0.030f * shake * std::sin(t)) + basis.up * (0.030f * shake * std::sin(1.7f * t + 1.0f));
        }
        view = mat4_view_from_basis(eye, basis.right, basis.up, basis.forward);
        // A tiny player's eye is closer to the floor and walls than the usual near plane
        const PlayerBody& body = physics.player_body();
        const float near_z = std::clamp(std::min(0.4f * body.crouch_eye, 0.4f * (body.radius + 0.02f)), 0.005f, 0.08f);
        proj = mat4_perspective(current_world_fovy, aspect, near_z, 450.0f);

        std::vector<RenderBox> fps_boxes = range_boxes;
        build_grapple_visuals(eye, basis, fps_boxes, grapple_beams);
        add_bolt_beams(grapple_beams);
        blast_puffs.clear();
        add_blast_visuals(eye, fps_boxes, grapple_beams, blast_puffs);
        renderer.puffs = blast_puffs.empty() ? nullptr : &blast_puffs;

        glBindFramebuffer(GL_FRAMEBUFFER, ascii ? renderer.fbo_handle() : 0);
        renderer.render_world(view, proj, eye, gym.targets, tracers, fpv.drone_render_params(true), fb_w, fb_h, &fps_boxes,
                              &range_disc_items, false, &grapple_beams);
        renderer.puffs = nullptr;

        // Separate depth-cleared weapon viewmodel pass using independent viewmodel FOV
        // ADS: the weapon follows the free-aim reticle exactly. Its sight line (rear sight -> front post / scope
        // axis) is placed on the ray through the reticle *as drawn on screen* (world-FOV reticle converted into
        // the viewmodel FOV), so the sights sit on the reticle wherever it has drifted and the shot goes where
        // the sights point. At the hip only the orientation follows the reticle.
        const WeaponStats& vw = weapon();
        const float sight_local[3] = {0.0f, vw.sight_y, vw.sight_z};
        const float vm_tan_scale = std::tan(0.5f * viewmodel_fovy_deg * kDegToRad) /
                                   std::tan(0.5f * std::max(1.0f, current_world_fovy) * kDegToRad);
        float pos_off[3] = {0, 0, 0};
        float rot_deg[2] = {0, 0};
        // A mods/pilot-guns weapon also turns with its share of the recoil, and stays level when the camera rolls.
        float vm_reticle[2] = {fa_out.reticle_deg[0], fa_out.reticle_deg[1]};
        const float gun_drop = std::max(vw.gun >= 0 ? pilot.drop(vw.gun) : 0.0f, nade_drop_shown);
        if (vw.gun >= 0) {
            vm_reticle[0] += pilot.out.model_deg[1];
            vm_reticle[1] += pilot.out.model_deg[0];
        }
        fa_compute_ads_sight_pose(vm_reticle, vm_tan_scale, ads_amount, sight_local,
                                  -kViewmodelHipBase[2] - vw.sight_z, kViewmodelHipBase, pos_off, rot_deg);
        // Apply editable ADS weapon position offset (+X right, +Y up, +Z forward -> -Z camera space),
        // blended smoothly with ads_amount so hip pose stays untouched and sniper scope overlay stays clean.
        pos_off[0] += ads_vm_offset[0] * ads_amount;
        pos_off[1] += ads_vm_offset[1] * ads_amount;
        pos_off[2] -= ads_vm_offset[2] * ads_amount;
        pos_off[1] -= 0.20f * gun_drop;

        ViewmodelRenderParams vm{};
        vm.pos_offset_cam     = {pos_off[0], pos_off[1], pos_off[2]};
        vm.rot_yaw_deg        = rot_deg[0];
        vm.rot_pitch_deg      = rot_deg[1] - 35.0f * gun_drop;
        vm.ads_amount         = ads_amount;
        vm.weapon             = vw.gun >= 0 ? kEditableWeaponCount + (vw.gun == PG_CHARGE_RIFLE ? PG_CLASS_COUNT : static_cast<int>(pg_gun_get(vw.gun)->gun_class)) : static_cast<int>(current_weapon);
        if (vw.gun >= 0) vm.glow = std::max(pilot.out.charge_frac, pilot.out.heat_frac * pilot.out.heat_frac);
        vm.turn_bolt          = vw.bolt_action;
        vm.tint               = vw.gun;
        vm.muzzle_z           = weapon().muzzle_z;
        vm.recoil_kick        = recoil_kick;
        vm.recoil_roll_deg    = recoil_roll_deg;
        vm.view_roll_deg      = vw.gun >= 0 ? pilot.out.model_deg[2] : 0.0f;
        vm.muzzle_flash       = std::clamp(muzzle_flash_timer / 0.045f, 0.0f, 1.0f);
        vm.muzzle_flash_angle = muzzle_flash_angle;
        vm.viewmodel_fovy_deg = viewmodel_fovy_deg;
        if (weapon().has_cycle_feedback()) {
            const BoltPose bp = bolt_cycle_pose(bolt.cycling ? bolt.progress : 1.0f);
            vm.bolt_lift        = bp.lift;
            vm.bolt_travel      = bp.travel;
            vm.bolt_ready_glint = bolt.ready_cue();
        }
        // Fully scoped sniper: the scope overlay replaces the viewmodel (drawn by the HUD)
        if (!scope_view_active()) renderer.render_viewmodel(vm, fb_w, fb_h);
        if (ascii) renderer.render_ascii_to_screen(fb_w, fb_h, ascii_cell, ascii_edges);
    } else {
        float fpv_fovy = 95.0f;
        float fpv_near = 0.03f;
        view = fpv.active_view_matrix(fpv_cam_view, eye, fpv_fovy, fpv_near);
        proj = mat4_perspective(fpv_fovy, aspect, fpv_near, 450.0f);

        const bool draw_drone = (fpv_cam_view != FpvCamView::Fpv);
        glBindFramebuffer(GL_FRAMEBUFFER, renderer.fbo_handle());
        renderer.render_world(view, proj, eye, gym.targets, tracers, fpv.drone_render_params(draw_drone), fb_w, fb_h, &range_boxes,
                              &range_disc_items);

        if (fpv_cam_view == FpvCamView::Fpv) {
            fpv.render_fpv_video_and_osd(renderer.fbo_color_tex(), fb_w, fb_h, fb_w, fb_h, win_w, win_h, true, fpv_cam_view);
        } else if (ascii) {
            renderer.render_ascii_to_screen(fb_w, fb_h, ascii_cell, ascii_edges);
        } else {
            renderer.blit_fbo_to_screen(fb_w, fb_h);
        }
    }

    // Draw libfpv's own F8 overlay (no-op when closed)
    fpv.render_libfpv_overlay(frame_dt, fb_w, fb_h, win_w, win_h, ui_scale);
}

} // namespace sb
