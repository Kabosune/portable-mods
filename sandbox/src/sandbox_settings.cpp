#include "sandbox_settings.h"

#include "gear_flow.h"
#include "range_discs.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace sb {

const char* pilot_skill_key(PilotSkill skill) { return skill == PilotSkill::Stim ? "stim" : "grapple"; }
const char* pilot_skill_name(PilotSkill skill) { return skill == PilotSkill::Stim ? "Stim" : "Grapple"; }

bool pilot_skill_from_key(const char* key, PilotSkill& out) {
    for (int i = 0; key && i < static_cast<int>(PilotSkill::Count); ++i) {
        const auto skill = static_cast<PilotSkill>(i);
        if (std::string(key) != pilot_skill_key(skill)) continue;
        out = skill;
        return true;
    }
    return false;
}

static std::string trim_ws(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) a++;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) b--;
    return s.substr(a, b - a);
}

// Maneuver Gear's switches and sliders that are not part of a preset
struct GearFlag { const char* key; bool GearSetup::*field; };
struct GearValue { const char* key; float GearSetup::*field; float most; };
static constexpr GearFlag kGearFlags[] = {
    {"maneuver_markers", &GearSetup::show_markers}, {"maneuver_touch_easy", &GearSetup::touch_easy}, {"maneuver_auto", &GearSetup::auto_hooks},
    {"maneuver_cables_pass", &GearSetup::cables_pass}, {"maneuver_hooks_let_go", &GearSetup::hooks_let_go}, {"maneuver_release_cue", &GearSetup::release_cue},
    {"maneuver_fx_smoke", &GearSetup::smoke}, {"maneuver_fx_marks", &GearSetup::cable_marks}, {"maneuver_hit_pause", &GearSetup::hit_pause},
    {"maneuver_flow", &GearSetup::flow},
};
static constexpr GearValue kGearValues[] = {
    {"maneuver_auto_look", &GearSetup::auto_look, 1.0f}, {"maneuver_hook_steer", &GearSetup::hook_steer, 1.0f}, {"maneuver_fall_brake", &GearSetup::fall_brake, 1.0f},
    {"maneuver_cable_bounce", &GearSetup::cable_bounce, 1.0f}, {"maneuver_air_control", &GearSetup::air_control, MG_CONTROL_MAX},
    {"maneuver_cable_control", &GearSetup::cable_control, MG_CONTROL_MAX}, {"maneuver_fx_camera", &GearSetup::camera_strength, 1.0f},
    {"maneuver_fx_wind", &GearSetup::wind_lines, 1.0f},
};

static bool parse_assist_device(const std::string& key, const std::string& val, AssistDevices& out);
static bool parse_bool(const std::string& val, bool fallback) {
    if (val == "1" || val == "true" || val == "TRUE" || val == "on" || val == "ON") return true;
    if (val == "0" || val == "false" || val == "FALSE" || val == "off" || val == "OFF") return false;
    return fallback;
}

static float parse_float(const std::string& val, float fallback, float lo, float hi) {
    char* end = nullptr;
    const float v = std::strtof(val.c_str(), &end);
    if (!end || end == val.c_str() || !std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}

static int parse_int(const std::string& val, int fallback, int lo, int hi) {
    char* end = nullptr;
    const long v = std::strtol(val.c_str(), &end, 10);
    if (!end || end == val.c_str()) return fallback;
    return static_cast<int>(std::clamp<long>(v, static_cast<long>(lo), static_cast<long>(hi)));
}

static bool parse_assist_device(const std::string& key, const std::string& val, AssistDevices& out) {
    for (int d = 0; d < ASST_DEVICE_COUNT; ++d) {
        const std::string name = std::string("aim_assist_") + assist_device_key(d);
        if (key == name) out.on[d] = parse_bool(val, out.on[d]);
        else if (key == name + "_strength") out.strength[d] = parse_float(val, out.strength[d], 0.0f, 1.0f);
        else continue;
        return true;
    }
    return false;
}

std::string serialize_sandbox_settings_ini(const SandboxSettings& s) {
    std::ostringstream oss;
    oss << "# portable-mods Testing Sandbox local settings (gitignored)\n";
    oss << "settings_rev=" << kSandboxSettingsRevision << "\n\n";

    oss << "[weapon]\n";
    oss << "auto_fire=" << (s.auto_fire ? 1 : 0) << "\n";
    oss << "fire_rpm=" << s.fire_rpm << "\n";
    oss << "hip_fire_spread=" << (s.hip_fire_spread ? 1 : 0) << "\n";
    oss << "weapon_recoil_enabled=" << (s.weapon_recoil_enabled ? 1 : 0) << "\n";
    oss << "pilot_gun_roll=" << s.pilot_gun_roll << "\n";
    oss << "aim_assist=" << (s.aim_assist ? 1 : 0) << "\n";
    oss << "aim_assist_strength=" << s.aim_assist_strength << "\n";
    for (int d = 0; d < ASST_DEVICE_COUNT; ++d) {
        oss << "aim_assist_" << assist_device_key(d) << "=" << (s.aim_assist_devices.on[d] ? 1 : 0) << "\n";
        oss << "aim_assist_" << assist_device_key(d) << "_strength=" << s.aim_assist_devices.strength[d] << "\n";
    }
    oss << "aim_assist_override=" << (s.aim_assist_override ? 1 : 0) << "\n";
    oss << "aim_assist_override_strength=" << s.aim_assist_override_strength << "\n";
    oss << "aim_assist_overlay=" << (s.aim_assist_overlay ? 1 : 0) << "\n";
    oss << "aim_assist_snipers=" << (s.aim_assist_snipers ? 1 : 0) << "\n";
    oss << "blast_self_push=" << s.blast_self_push << "\n";
    oss << "blast_self_damage=" << (s.blast_self_damage ? 1 : 0) << "\n";
    oss << "blast_effects=" << s.blast_effects << "\n";
    oss << "armoured_target=" << (s.armoured_target ? 1 : 0) << "\n";
    oss << "grenades=" << (s.grenades ? 1 : 0) << "\n";
    oss << "unlimited_ammo=" << (s.unlimited_ammo ? 1 : 0) << "\n";
    oss << "grenade_selected=" << gn_get(s.grenade_selected)->key << "\n";
    oss << "game_stick_speeds=" << (s.game_stick_speeds ? 1 : 0) << "\n";
    oss << "game_stick_level=" << s.game_stick_level << "\n";
    oss << "gun_audio_volume=" << s.gun_audio_volume << "\n";
    oss << "gun_audio_muted=" << (s.gun_audio_muted ? 1 : 0) << "\n";
    oss << "controller_lurch=" << (s.controller_lurch ? 1 : 0) << "\n";
    oss << "slide_boost_classic=" << (s.slide_boost_classic ? 1 : 0) << "\n";
    oss << "player_height_m=" << s.player_height_m << "\n";
    oss << "movement_volume=" << s.movement_volume << "\nmovement_muted=" << (s.movement_muted ? 1 : 0) << "\n";
    oss << "hit_confirm_sound=" << (s.hit_confirm_sound ? 1 : 0) << "\n\n";

    oss << "[display]\n";
    oss << "fullscreen=" << (s.fullscreen ? 1 : 0) << "\n";
    oss << "base_world_fovy_deg=" << s.base_world_fovy_deg << "\n";
    oss << "viewmodel_fovy_deg=" << s.viewmodel_fovy_deg << "\n";
    oss << "ads_vm_offset_x=" << s.ads_vm_offset_x << "\n";
    oss << "ads_vm_offset_y=" << s.ads_vm_offset_y << "\n";
    oss << "ads_vm_offset_z=" << s.ads_vm_offset_z << "\n";
    oss << "mouse_sens_deg_per_px=" << s.mouse_sens_deg_per_px << "\n";
    oss << "show_hud=" << (s.show_hud ? 1 : 0) << "\n";
    oss << "ascii_mode=" << (s.ascii_mode ? 1 : 0) << "\n";
    oss << "ascii_edges=" << (s.ascii_edges ? 1 : 0) << "\n";
    oss << "ads_toggle_mode=" << (s.ads_toggle_mode ? 1 : 0) << "\n\n";

    oss << "[controls]\n";
    oss << "controller_bypasses_menu=" << (s.controller_bypasses_menu ? 1 : 0) << "\n";
    oss << "swap_sticks=" << (s.swap_sticks ? 1 : 0) << "\n";
    oss << "steam_desktop_hint_dismissed=" << (s.steam_desktop_hint_dismissed ? 1 : 0) << "\n";
    oss << "touch_fps_preset=" << s.touch_fps_preset << "\n";
    oss << "touch_look_sens=" << s.touch_look_sens << "\n";
    oss << "touch_scale=" << s.touch_scale << "\n";
    oss << "touch_opacity=" << s.touch_opacity << "\n";
    oss << "touch_left_handed=" << (s.touch_left_handed ? 1 : 0) << "\n";
    oss << "touch_crouch_toggle=" << (s.touch_crouch_toggle ? 1 : 0) << "\n";
    oss << "touch_ads_toggle=" << (s.touch_ads_toggle ? 1 : 0) << "\n";
    oss << "touch_fire_drag_aim=" << (s.touch_fire_drag_aim ? 1 : 0) << "\n";
    oss << "touch_one_tap_ads_fire=" << (s.touch_one_tap_ads_fire ? 1 : 0) << "\n";
    oss << "touch_left_fire_button=" << (s.touch_left_fire_button ? 1 : 0) << "\n";
    oss << "touch_release_to_fire=" << (s.touch_release_to_fire ? 1 : 0) << "\n";
    oss << "touch_floating_stick=" << (s.touch_floating_stick ? 1 : 0) << "\n";
    oss << "touch_look_accel=" << (s.touch_look_accel ? 1 : 0) << "\n";
    oss << "touch_accel_threshold=" << s.touch_accel_threshold << "\n";
    oss << "touch_accel_amount=" << s.touch_accel_amount << "\n";
    oss << "touch_accel_exponent=" << s.touch_accel_exponent << "\n";
    oss << "touch_accel_max=" << s.touch_accel_max << "\n";
    oss << "touch_accel_vertical=" << s.touch_accel_vertical << "\n";
    oss << "touch_edge_turn=" << (s.touch_edge_turn ? 1 : 0) << "\n";
    oss << "touch_edge_rate=" << s.touch_edge_rate << "\n\n";

    if (s.touch_layout.any_customized()) {
        oss << "[touch_layout]\n";
        for (int i = 0; i < kTouchControlSlotCount; ++i) {
            const auto slot = static_cast<TouchControlSlot>(i);
            TouchControlOverride ov = s.touch_layout.slots[i];
            if (!ov.customized) continue;
            ov.clamp_for(slot);
            char buf[96];
            std::snprintf(buf, sizeof(buf), "%d,%.4f,%.4f,%.3f,%.3f",
                          ov.has_pos ? 1 : 0, ov.nx, ov.ny, ov.scale, ov.opacity);
            oss << "touch_ctrl_" << touch_control_slot_key(slot) << "=" << buf << "\n";
        }
        oss << "\n";
    }

    oss << "[trackpad_aim]\n";
    oss << "trackpad_aim=" << (s.trackpad_aim ? 1 : 0) << "\n";
    oss << "trackpad_sens_x=" << s.trackpad_sens_x << "\n";
    oss << "trackpad_sens_y=" << s.trackpad_sens_y << "\n";
    oss << "trackpad_accel=" << (s.trackpad_accel ? 1 : 0) << "\n";
    oss << "trackpad_accel_amount=" << s.trackpad_accel_amount << "\n";
    oss << "trackpad_inertia=" << (s.trackpad_inertia ? 1 : 0) << "\n";
    oss << "trackpad_friction=" << s.trackpad_friction << "\n";
    oss << "trackpad_area=" << s.trackpad_area << "\n";
    oss << "trackpad_pad=" << s.trackpad_pad << "\n\n";

    oss << "[weighty_aim]\n";
    oss << "wa_curve=" << s.wa_curve << "\n";
    oss << "wa_inner_deadzone=" << s.wa_inner_deadzone << "\n";
    oss << "wa_outer_deadzone=" << s.wa_outer_deadzone << "\n";
    oss << "wa_sensitivity=" << s.wa_sensitivity << "\n";
    oss << "wa_vertical_sens=" << s.wa_vertical_sens << "\n";
    oss << "wa_ads_sensitivity=" << s.wa_ads_sensitivity << "\n";
    oss << "wa_anti_deadzone=" << s.wa_anti_deadzone << "\n";
    oss << "wa_full_stick_deg_per_sec=" << s.wa_full_stick_deg_per_sec << "\n";
    oss << "wa_gyro_mode=" << s.wa_gyro_mode << "\n";
    oss << "phone_gyro=" << (s.phone_gyro_enabled ? 1 : 0) << "\n";
    oss << "wa_gyro_space=" << s.wa_gyro_space << "\n";
    oss << "wa_gyro_invert_pitch=" << (s.wa_gyro_invert_pitch ? 1 : 0) << "\n";
    oss << "wa_gyro_invert_yaw=" << (s.wa_gyro_invert_yaw ? 1 : 0) << "\n";
    oss << "wa_gyro_invert_roll=" << (s.wa_gyro_invert_roll ? 1 : 0) << "\n";
    oss << "wa_gyro_sensitivity=" << s.wa_gyro_sensitivity << "\n";
    oss << "wa_gyro_vertical=" << s.wa_gyro_vertical << "\n";
    oss << "wa_gyro_auto_calibrate=" << (s.wa_gyro_auto_calibrate ? 1 : 0) << "\n";
    oss << "wa_gyro_pause_with_stick=" << (s.wa_gyro_pause_with_stick ? 1 : 0) << "\n";
    oss << "wa_gyro_button_mode=" << s.wa_gyro_button_mode << "\n";
    oss << "wa_gyro_button=" << s.wa_gyro_button << "\n";
    oss << "wa_gyro_invert_x=" << (s.wa_gyro_invert_x ? 1 : 0) << "\n";
    oss << "wa_gyro_smoothing=" << s.wa_gyro_smoothing << "\n";
    oss << "wa_gyro_tightening=" << s.wa_gyro_tightening << "\n";
    oss << "wa_gyro_accel_preset=" << s.wa_gyro_accel_preset << "\n";
    oss << "wa_gyro_sens_fast=" << s.wa_gyro_sens_fast << "\n";
    oss << "wa_gyro_accel_start=" << s.wa_gyro_accel_start << "\n";
    oss << "wa_gyro_accel_full=" << s.wa_gyro_accel_full << "\n";
    oss << "wa_gyro_player_relax=" << s.wa_gyro_player_relax << "\n";
    oss << "wa_gyro_calib_prompted=" << (s.wa_gyro_calib_prompted ? 1 : 0) << "\n";
    oss << "wa_flick_enabled=" << (s.wa_flick_enabled ? 1 : 0) << "\n";
    oss << "wa_flick_threshold=" << s.wa_flick_threshold << "\n";
    oss << "wa_flick_time=" << s.wa_flick_time << "\n";
    oss << "wa_flick_turn_smooth=" << s.wa_flick_turn_smooth << "\n";
    oss << "wa_flick_snap=" << s.wa_flick_snap << "\n\n";

    oss << "[presets]\n";
    oss << "qm_preset=" << s.qm_preset << "\n";
    oss << "pilot_camera_tilt=" << s.pilot_camera_tilt << "\n";
    oss << "movement_feedback=" << (s.movement_feedback ? 1 : 0) << "\n";
    oss << "pilot_slide_tilt=" << s.pilot_slide_tilt << "\n";
    oss << "pilot_original_values=" << (s.pilot_original_values ? 1 : 0) << "\n";
    oss << "pilot_mantle_exact=" << (s.pilot_mantle_exact ? 1 : 0) << "\n";
    oss << "wall_run_look_back_speed=" << s.wall_run_look_back_speed << "\n";
    oss << "slide_any_direction=" << (s.slide_any_direction ? 1 : 0) << "\n";
    oss << "wall_run_free_look=" << (s.wall_run_free_look ? 1 : 0) << "\n";
    oss << "tower_best=" << s.tower_best << "\n";
    oss << "pogo_preset=" << s.pogo_preset << "\n";
    oss << "pogo_quirks=" << s.pogo_quirks << "\n";
    oss << "web_vehicle=" << s.web_vehicle << "\nweb_camera=" << s.web_camera
        << "\nweb_female=" << s.web_female << "\n";
    for (const auto& c : webs::controls) oss << c.key << "=" << s.web.*c.field << "\n";
    oss << "rope_preset=" << s.rope_preset << "\n";
    oss << "rope_anim=" << s.rope_anim << "\nrope_fx_line=" << (s.rope_fx_line ? 1 : 0) << "\nrope_fx_dust=" << (s.rope_fx_dust ? 1 : 0)
        << "\nrope_fx_marker=" << (s.rope_fx_marker ? 1 : 0) << "\n";
    oss << "rope_fx_camera=" << s.rope_fx_camera << "\nrope_fx_wind=" << s.rope_fx_wind << "\nrope_fx_volume=" << s.rope_fx_volume << "\n";
    {
        int n = 0;
        const rs_setting_t* all = rs_settings(&n);
        for (int i = 0; i < n; ++i) oss << "rope_" << all[i].key << "=" << rs_setting_get(&s.rope_params, &all[i]) << "\n";
    }
    {
        int n = 0;
        const WRSetting* all = wr_settings(&n);
        for (int i = 0; i < n; ++i) oss << "wallride_" << all[i].key << "=" << wr_setting_get(&s.wallride_config, &all[i]) << "\n";
        for (const WallRideHostSetting& row : wall_ride_host_settings()) oss << "wallride_host_" << row.key << "=" << s.wallride_host.*row.value << "\n";
    }
    oss << "gear_preset=" << s.gear_preset << "\ngear_markers=" << (s.gear_markers ? 1 : 0) << "\ngear_touch_easy=" << (s.gear_touch_easy ? 1 : 0)
        << "\ngear_auto=" << (s.gear_auto ? 1 : 0) << "\ngear_auto_look=" << s.gear_auto_look
        << "\ngear_hook_steer=" << s.gear_hook_steer << "\ngear_air_control=" << s.gear_air_control << "\ngear_cable_control=" << s.gear_cable_control << "\ngear_fall_brake=" << s.gear_fall_brake << "\ngear_cable_bounce=" << s.gear_cable_bounce << "\ngear_cables_pass=" << (s.gear_cables_pass ? 1 : 0) << "\ngear_hooks_let_go=" << (s.gear_hooks_let_go ? 1 : 0)
        << "\ngear_course_best=" << s.gear_course_best[0] << "\ngear_course_best_auto=" << s.gear_course_best[1] << "\n";
    for (int i = 0; i < 2 * MG_PRESET_COUNT; ++i) {
        const float t = s.gear_dummies_best[i / MG_PRESET_COUNT][i % MG_PRESET_COUNT];
        if (t > 0.0f) oss << (i < MG_PRESET_COUNT ? "gear_dummies_best_" : "gear_dummies_best_auto_") << mg_preset_name(static_cast<mg_preset_id_t>(i % MG_PRESET_COUNT)) << "=" << t << "\n";
    }
    oss << "gear_release_cue=" << (s.gear_release_cue ? 1 : 0) << "\n";
    oss << "gear_hit_pause=" << (s.gear_hit_pause ? 1 : 0) << "\n";
    oss << "gear_anim=" << s.gear_anim << "\ngear_fx_smoke=" << (s.gear_fx_smoke ? 1 : 0) << "\ngear_fx_marks=" << (s.gear_fx_marks ? 1 : 0) << "\ngear_fx_camera=" << s.gear_fx_camera
        << "\ngear_fx_wind=" << s.gear_fx_wind << "\ngear_fx_volume=" << s.gear_fx_volume << "\n";
    {
        int n = 0;
        const mg_setting_t* all = mg_settings(&n);
        for (int i = 0; i < n; ++i) oss << "gear_" << all[i].key << "=" << mg_setting_get(&s.gear_params, &all[i]) << "\n";
    }
    { // Maneuver Gear
        int n = 0;
        oss << "maneuver_preset=" << s.maneuver.preset << "\nmaneuver_anim=" << s.maneuver.style << "\n";
        for (const GearFlag& f : kGearFlags) oss << f.key << "=" << (s.maneuver.*f.field ? 1 : 0) << "\n";
        for (const GearValue& f : kGearValues) oss << f.key << "=" << s.maneuver.*f.field << "\n";
        oss << "maneuver_course_best=" << s.maneuver.course_best[0] << "\nmaneuver_course_best_auto=" << s.maneuver.course_best[1] << "\n";
        for (int i = 0; i < 2 * MG_PRESET_COUNT; ++i) {
            const float t = s.maneuver.dummies_best[i / MG_PRESET_COUNT][i % MG_PRESET_COUNT];
            if (t > 0.0f) oss << (i < MG_PRESET_COUNT ? "maneuver_dummies_best_" : "maneuver_dummies_best_auto_") << mg_preset_name(static_cast<mg_preset_id_t>(i % MG_PRESET_COUNT)) << "=" << t << "\n";
            for (int carts = 0; carts < 2; ++carts) {
                const float a = s.maneuver.aimed_best[carts][i / MG_PRESET_COUNT][i % MG_PRESET_COUNT];
                if (a > 0.0f) oss << (carts ? "maneuver_carts_aimed_" : "maneuver_dummies_aimed_") << (i < MG_PRESET_COUNT ? "hand_" : "auto_") << mg_preset_name(static_cast<mg_preset_id_t>(i % MG_PRESET_COUNT)) << "=" << a << "\n";
            }
            for (int aim = 0; aim < 2; ++aim) {
                const float w = s.maneuver.walkers_best[aim][i / MG_PRESET_COUNT][i % MG_PRESET_COUNT];
                if (w > 0.0f) oss << (aim ? "maneuver_walkers8_aimed_" : "maneuver_walkers8_plain_") << (i < MG_PRESET_COUNT ? "hand_" : "auto_") << mg_preset_name(static_cast<mg_preset_id_t>(i % MG_PRESET_COUNT)) << "=" << w << "\n";
                const float h = s.maneuver.chase_best[aim][i / MG_PRESET_COUNT][i % MG_PRESET_COUNT];
                if (h > 0.0f) oss << (aim ? "maneuver_chase_aimed_" : "maneuver_chase_plain_") << (i < MG_PRESET_COUNT ? "hand_" : "auto_") << mg_preset_name(static_cast<mg_preset_id_t>(i % MG_PRESET_COUNT)) << "=" << h << "\n";
            }
            for (int rounds = 0; rounds < 3; ++rounds) {
                const int f = s.maneuver.flow_best[rounds][i / MG_PRESET_COUNT][i % MG_PRESET_COUNT];
                if (f > 0) oss << (rounds == 2 ? "maneuver_flow_chase_" : rounds ? "maneuver_flow_rounds_" : "maneuver_flow_town_") << (i < MG_PRESET_COUNT ? "hand_" : "auto_") << mg_preset_name(static_cast<mg_preset_id_t>(i % MG_PRESET_COUNT)) << "=" << f << "\n";
            }
            const float c = s.maneuver.carts_best[i / MG_PRESET_COUNT][i % MG_PRESET_COUNT];
            if (c > 0.0f) oss << (i < MG_PRESET_COUNT ? "maneuver_carts_best_" : "maneuver_carts_best_auto_") << mg_preset_name(static_cast<mg_preset_id_t>(i % MG_PRESET_COUNT)) << "=" << c << "\n";
        }
        const mg_setting_t* gear = mg_settings(&n);
        for (int i = 0; i < n; ++i) oss << "maneuver_flight_" << gear[i].key << "=" << mg_setting_get(&s.maneuver.params, &gear[i]) << "\n";
        const gm_setting_t* own = gm_settings(&n);
        for (int i = 0; i < n; ++i) oss << "maneuver_" << own[i].key << "=" << gm_setting_get(&s.maneuver_moves, &own[i]) << "\n";
    }
    oss << "physics_tick_hz=" << s.physics_tick_hz << "\n";
    oss << "fa_preset=" << s.fa_preset << "\n";
    oss << "fa_force_original_aim=" << (s.fa_force_original_aim ? 1 : 0) << "\n";
    oss << "fpv_audio_volume=" << s.fpv_audio_volume << "\n";
    oss << "fpv_audio_muted=" << (s.fpv_audio_muted ? 1 : 0) << "\n\n";

    oss << "[reticle]\n";
    oss << "reticle_style=" << s.reticle_style << "\n";
    oss << "reticle_arm_size=" << s.reticle_arm_size << "\n";
    oss << "reticle_gap=" << s.reticle_gap << "\n";
    oss << "reticle_thickness=" << s.reticle_thickness << "\n";
    oss << "reticle_dot_size=" << s.reticle_dot_size << "\n";
    oss << "reticle_outline=" << (s.reticle_outline ? 1 : 0) << "\n";
    oss << "reticle_outline_thickness=" << s.reticle_outline_thickness << "\n";
    oss << "reticle_color_r=" << s.reticle_color[0] << "\n";
    oss << "reticle_color_g=" << s.reticle_color[1] << "\n";
    oss << "reticle_color_b=" << s.reticle_color[2] << "\n";
    oss << "reticle_opacity=" << s.reticle_opacity << "\n";
    oss << "shot_ready_indicator=" << (s.shot_ready_indicator ? 1 : 0) << "\n\n";

    oss << "[aim_range]\n";
    oss << "range_dummy_enabled=" << (s.range_dummy_enabled ? 1 : 0) << "\n";
    oss << "range_dummy_pattern=" << s.range_dummy_pattern << "\n";
    oss << "range_dummy_speed=" << s.range_dummy_speed << "\n";
    oss << "range_dummy_jitter=" << s.range_dummy_jitter << "\n";
    oss << "range_dummy_rows=" << s.range_dummy_rows << "\n";
    oss << "range_dummy_per_row=" << s.range_dummy_per_row << "\n";
    oss << "range_dummy_respawn_s=" << s.range_dummy_respawn_s << "\n";
    oss << "range_dummy_crouch=" << (s.range_dummy_crouch ? 1 : 0) << "\n";
    oss << "range_dummy_jump=" << (s.range_dummy_jump ? 1 : 0) << "\n";
    oss << "range_dummy_hp=" << (s.range_dummy_hp ? 1 : 0) << "\n";
    oss << "range_dummy_seed=" << s.range_dummy_seed << "\n";
    oss << "range_clear_lane=" << (s.range_clear_lane ? 1 : 0) << "\n";
    oss << "range_discs_enabled=" << (s.range_discs_enabled ? 1 : 0) << "\n";
    oss << "range_disc_speed=" << s.range_disc_speed << "\n";
    oss << "range_disc_angle_deg=" << s.range_disc_angle_deg << "\n";
    oss << "range_disc_gravity=" << s.range_disc_gravity << "\n";
    oss << "range_disc_radius=" << s.range_disc_radius << "\n";
    oss << "range_disc_interval_s=" << s.range_disc_interval_s << "\n";
    oss << "range_disc_relaunch_s=" << s.range_disc_relaunch_s << "\n";
    oss << "range_disc_angle_spread=" << s.range_disc_angle_spread << "\n";
    oss << "range_disc_speed_spread=" << s.range_disc_speed_spread << "\n";
    oss << "range_disc_heading_spread=" << s.range_disc_heading_spread << "\n";
    oss << "range_disc_max_in_flight=" << s.range_disc_max_in_flight << "\n";
    oss << "disc_continuous_launch=" << (s.disc_continuous_launch ? 1 : 0) << "\n";
    oss << "range_disc_interval_jitter=" << s.range_disc_interval_jitter << "\n";
    oss << "range_disc_launchers=" << s.range_disc_launchers << "\n";
    oss << "range_disc_hp=" << s.range_disc_hp << "\n";
    oss << "drill_type=" << s.drill_type << "\n";
    oss << "drill_difficulty=" << s.drill_difficulty << "\n";
    oss << "drill_seed=" << s.drill_seed << "\n";
    oss << "drill_grid_alive=" << s.drill_grid_alive << "\n";
    oss << "drill_duration_s=" << s.drill_duration_s << "\n\n";

    oss << "[mouse]\n";
    oss << "mouse_dpi=" << s.mouse_dpi << "\n";
    oss << "mouse_invert_y=" << (s.mouse_invert_y ? 1 : 0) << "\n\n";

    oss << "[weapons]\n";
    oss << "weapon_selected=" << s.weapon_selected << "\n";
    for (int i = 0; i < kEditableWeaponCount; ++i) {
        const std::string k = weapon_key(static_cast<WeaponId>(i));
        oss << k << "_damage=" << s.weapon_damage[i] << "\n";
        if (i != 0) { // Auto Rifle fire mode / RPM stay in the legacy [weapon] auto_fire / fire_rpm keys
            oss << k << "_auto_fire=" << (s.weapon_auto[i] ? 1 : 0) << "\n";
            oss << k << "_rpm=" << s.weapon_rpm[i] << "\n";
        }
        oss << k << "_ads_zoom=" << s.weapon_ads_zoom[i] << "\n";
        oss << k << "_ads_time=" << s.weapon_ads_time[i] << "\n";
    }
    oss << "\n[apex]\n";
    oss << "apex_hud_enabled=" << (s.apex_hud_enabled ? 1 : 0) << "\n";
    oss << "apex_practice_mode=" << (s.apex_practice_mode ? 1 : 0) << "\n";
    oss << "apex_slowmo_scale=" << s.apex_slowmo_scale << "\n";
    oss << "apex_traversal_enabled=" << (s.apex_traversal_enabled ? 1 : 0) << "\n";
    oss << "apex_tr_max_rise=" << s.apex_tr_max_rise << "\n";
    oss << "apex_tr_climb_speed=" << s.apex_tr_climb_speed << "\n";
    oss << "apex_tr_pull_sec=" << s.apex_tr_pull_sec << "\n";
    oss << "apex_tr_window_sec=" << s.apex_tr_window_sec << "\n";
    oss << "apex_tr_boost_speed=" << s.apex_tr_boost_speed << "\n";
    oss << "apex_tr_glide_speed=" << s.apex_tr_glide_speed << "\n";
    oss << "apex_tr_launch_z=" << s.apex_tr_launch_z << "\n";
    oss << "apex_superglide_assist_ms=" << s.apex_superglide_assist_ms << "\n";
    oss << "apex_mantle_jump_horiz=" << s.apex_mantle_jump_horiz << "\n";
    oss << "apex_mantle_jump_up=" << s.apex_mantle_jump_up << "\n";
    oss << "apex_original_values=" << (s.apex_original_values ? 1 : 0) << "\n";
    oss << "apex_easy_bounce=" << (s.apex_easy_bounce ? 1 : 0) << "\n";
    oss << "apex_auto_mantle=" << (s.apex_auto_mantle ? 1 : 0) << "\n";
    oss << "apex_game_climb=" << (s.apex_game_climb ? 1 : 0) << "\n";
    oss << "qm_speed_scale=" << s.qm_speed_scale << "\n";
    oss << "apex_course_best_sec=" << s.apex_course_best_sec << "\n";
    oss << "apex_course_best_stim_sec=" << s.apex_course_best_stim_sec << "\n\n";

    oss << "[lessons]\n";
    oss << "lesson_clip_speed=" << s.lesson_clip_speed << "\n";
    oss << "lesson_practice_speed=" << s.lesson_practice_speed << "\n";
    oss << "lesson_ghost=" << s.lesson_ghost << "\n";
    oss << "lessons_done=" << s.lessons_done << "\n";
    oss << "[grapple]\n";
    oss << "grapple_switch=" << (s.grapple_enabled ? 1 : 0) << "\n";
    oss << "grapple_visuals=" << (s.grapple_visuals ? 1 : 0) << "\n";
    oss << "grapple_ring_thickness=" << s.grapple_ring_thickness << "\n";
    oss << "grapple_ring_size=" << s.grapple_ring_size << "\n";
    oss << "grapple_scenery_only=" << (s.grapple_scenery_only ? 1 : 0) << "\n";
    oss << "grapple_extra=" << (s.grapple_extra ? 1 : 0) << "\n";
    oss << "pilot_skill=" << pilot_skill_key(static_cast<PilotSkill>(s.pilot_skill)) << "\n";
    oss << "pilot_grapple_recharge=" << s.pilot_grapple_recharge << "\n";
    oss << "pilot_grapple_hold=" << (s.pilot_grapple_hold ? 1 : 0) << "\n";
    oss << "grapple_preset=" << s.grapple_preset << "\n";
    oss << "grapple_max_length_m=" << s.grapple_max_length_m << "\n";
    oss << "grapple_custom_r5=" << (s.grapple_custom_r5 ? 1 : 0) << "\n";
    oss << "grapple_instant_attach=" << (s.grapple_instant_attach ? 1 : 0) << "\n";
    oss << "grapple_hold_to_grapple=" << (s.grapple_hold_to_grapple ? 1 : 0) << "\n";
    oss << "grapple_detach_lurch=" << (s.grapple_detach_lurch ? 1 : 0) << "\n";
    oss << "grapple_debug_vectors=" << (s.grapple_debug_vectors ? 1 : 0) << "\n";
    oss << "grapple_cooldown_scale=" << s.grapple_cooldown_scale << "\n";
    oss << "grapple_pull_accel=" << s.grapple_pull_accel << "\n";
    oss << "grapple_steer_accel=" << s.grapple_steer_accel << "\n";
    oss << "grapple_break_angle_deg=" << s.grapple_break_angle_deg << "\n";
    oss << "grapple_jump_assist_ms=" << s.grapple_jump_assist_ms << "\n";
    if (s.grapple_pull_delay >= 0.0f) oss << "grapple_pull_delay=" << s.grapple_pull_delay << "\n";
    if (s.grapple_swing_pull >= 0.0f) oss << "grapple_swing_pull=" << s.grapple_swing_pull << "\n";
    oss << "\n[tuning]\n";
    s.tuning.write(oss);
    oss << "\n";

    oss << "[bindings]\n";
    oss << "bind_keyboard_layout=" << static_cast<int>(s.bindings.keyboard_layout) << "\n";
    oss << "bind_move_forward=" << s.bindings.move_forward << "\n";
    oss << "bind_move_back=" << s.bindings.move_back << "\n";
    oss << "bind_move_left=" << s.bindings.move_left << "\n";
    oss << "bind_move_right=" << s.bindings.move_right << "\n";
    oss << "bind_jump=" << s.bindings.jump << "\n";
    oss << "bind_crouch=" << s.bindings.crouch << "\n";
    oss << "bind_crouch_alt=" << s.bindings.crouch_alt << "\n";
    oss << "bind_sprint=" << s.bindings.sprint << "\n";
    oss << "bind_grapple=" << s.bindings.grapple << "\n";
    oss << "bind_grapple_alt=" << s.bindings.grapple_alt << "\n";
    oss << "bind_ledge_boost=" << s.bindings.ledge_boost << "\n";
    oss << "bind_quick_reset=" << s.bindings.quick_reset << "\n";
    oss << "bind_slowmo_toggle=" << s.bindings.slowmo_toggle << "\n";
    oss << "bind_bookmark_save=" << s.bindings.bookmark_save << "\n";
    oss << "bind_wheel_up=" << static_cast<int>(s.bindings.wheel_up) << "\n";
    oss << "bind_wheel_down=" << static_cast<int>(s.bindings.wheel_down) << "\n";
    oss << "bind_mouse4_grapple=" << (s.bindings.mouse4_grapple ? 1 : 0) << "\n";
    oss << "bind_pad_jump=" << s.bindings.pad_jump << "\n";
    oss << "bind_pad_crouch=" << s.bindings.pad_crouch << "\n";
    oss << "bind_pad_crouch_alt=" << s.bindings.pad_crouch_alt << "\n";
    oss << "bind_pad_sprint=" << s.bindings.pad_sprint << "\n";
    oss << "bind_pad_grapple=" << s.bindings.pad_grapple << "\n";
    oss << "bind_pad_ledge_boost=" << s.bindings.pad_ledge_boost << "\n";
    oss << "bind_pad_quick_reset=" << s.bindings.pad_quick_reset << "\n";
    oss << "bind_pad_slowmo=" << s.bindings.pad_slowmo << "\n";
    oss << "bind_crouch_toggle=" << (s.bindings.crouch_toggle ? 1 : 0) << "\n";
    oss << "bind_crouch_alt_toggle=" << (s.bindings.crouch_alt_toggle ? 1 : 0) << "\n";
    oss << "bind_pad_crouch_toggle=" << (s.bindings.pad_crouch_toggle ? 1 : 0) << "\n";
    oss << "bind_pad_crouch_alt_toggle=" << (s.bindings.pad_crouch_alt_toggle ? 1 : 0) << "\n";
    oss << "bind_auto_sprint_apex=" << (s.bindings.auto_sprint_apex ? 1 : 0) << "\n";
    return oss.str();
}

// Per-control touch layout override keys: touch_ctrl_<slot>=<has_pos>,<nx>,<ny>,<scale>,<opacity>
static bool parse_touch_layout_key(const std::string& key, const std::string& val, SandboxSettings& s) {
    static const std::string kPrefix = "touch_ctrl_";
    if (key.compare(0, kPrefix.size(), kPrefix) != 0) return false;
    TouchControlSlot slot = TouchControlSlot::Count;
    if (!touch_control_slot_from_key(key.c_str() + kPrefix.size(), slot)) return false;

    int has_pos = 0;
    float nx = 0.5f, ny = 0.5f, sc = 1.0f, op = 1.0f;
    if (std::sscanf(val.c_str(), "%d,%f,%f,%f,%f", &has_pos, &nx, &ny, &sc, &op) != 5) {
        return false;
    }
    TouchControlOverride ov{};
    ov.customized = true;
    ov.has_pos    = (has_pos != 0);
    ov.nx         = nx;
    ov.ny         = ny;
    ov.scale      = sc;
    ov.opacity    = op;
    ov.clamp_for(slot);
    s.touch_layout.slots[static_cast<int>(slot)] = ov;
    return true;
}

// Per-weapon keys: <auto|battle|sniper|shotgun>_<damage|auto_fire|rpm|ads_zoom|ads_time>
// Legacy *_ads_sens keys are accepted without error and ignored (zoom sensitivity is automatic focal-length).
static bool parse_weapon_key(const std::string& key, const std::string& val, SandboxSettings& s) {
    for (int i = 0; i < kEditableWeaponCount; ++i) {
        const std::string p = std::string(weapon_key(static_cast<WeaponId>(i))) + "_";
        if (key.compare(0, p.size(), p) != 0) continue;
        const std::string f = key.substr(p.size());
        if (f == "damage")         s.weapon_damage[i] = parse_float(val, s.weapon_damage[i], 1.0f, 500.0f);
        else if (f == "auto_fire") s.weapon_auto[i] = parse_bool(val, s.weapon_auto[i]);
        else if (f == "rpm")       s.weapon_rpm[i] = parse_float(val, s.weapon_rpm[i], 60.0f, 1500.0f);
        else if (f == "ads_zoom")  s.weapon_ads_zoom[i] = parse_float(val, s.weapon_ads_zoom[i], 1.0f, 8.0f);
        else if (f == "ads_time")  s.weapon_ads_time[i] = parse_float(val, s.weapon_ads_time[i], 0.01f, 2.0f);
        else if (f == "ads_sens")  { (void)val; /* legacy key ignored */ }
        else return false;
        if (i == 0) {
            s.auto_fire = s.weapon_auto[0];
            s.fire_rpm  = s.weapon_rpm[0];
        }
        return true;
    }
    return false;
}

bool deserialize_sandbox_settings_ini(const std::string& text, SandboxSettings& out) {
    SandboxSettings s = out; // Start from current/defaults so missing keys preserve defaults
    s.tuning = Tuning{}; // only changed values are written: a value without a line is at its default
    s.grapple_pull_delay = s.grapple_swing_pull = -1.0f;
    std::istringstream iss(text);
    std::string line;
    int parsed_keys = 0;
    bool saw_gyro_mode = false;
    int  settings_rev = 1; // files written before settings_rev existed
    bool saw_phone_gyro = false;
    bool saw_qm_preset = false;
    bool saw_movement_hud = false;
    bool saw_grapple_switch = false;
    int  old_grapple_enabled = -1;

    while (std::getline(iss, line)) {
        // Strip inline comments
        const size_t hash_pos = line.find('#');
        if (hash_pos != std::string::npos) line.resize(hash_pos);
        const size_t semi_pos = line.find(';');
        if (semi_pos != std::string::npos) line.resize(semi_pos);

        line = trim_ws(line);
        if (line.empty() || line[0] == '[') continue;

        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;

        const std::string key = trim_ws(line.substr(0, eq));
        const std::string val = trim_ws(line.substr(eq + 1));
        if (key.empty() || val.empty()) continue;

        if (s.tuning.read(key, val))                 { parsed_keys++; }
        else if (key == "auto_fire")                 { s.auto_fire = parse_bool(val, s.auto_fire); s.weapon_auto[0] = s.auto_fire; parsed_keys++; }
        else if (key == "fire_rpm")                  { s.fire_rpm = parse_float(val, s.fire_rpm, 60.0f, 1500.0f); s.weapon_rpm[0] = s.fire_rpm; parsed_keys++; }
        else if (key == "hip_fire_spread")           { s.hip_fire_spread = parse_bool(val, s.hip_fire_spread); parsed_keys++; }
        else if (key == "aim_assist")                { s.aim_assist = parse_bool(val, s.aim_assist); parsed_keys++; }
        else if (key == "aim_assist_strength")       { s.aim_assist_strength = parse_float(val, s.aim_assist_strength, 0.0f, ASST_MAX_STRENGTH); parsed_keys++; }
        else if (key == "aim_assist_override")       { s.aim_assist_override = parse_bool(val, s.aim_assist_override); parsed_keys++; }
        else if (key == "aim_assist_override_strength") { s.aim_assist_override_strength = parse_float(val, s.aim_assist_override_strength, 0.0f, ASST_MAX_STRENGTH); parsed_keys++; }
        else if (parse_assist_device(key, val, s.aim_assist_devices)) { parsed_keys++; }
        else if (key == "aim_assist_overlay")        { s.aim_assist_overlay = parse_bool(val, s.aim_assist_overlay); parsed_keys++; }
        else if (key == "aim_assist_snipers")        { s.aim_assist_snipers = parse_bool(val, s.aim_assist_snipers); parsed_keys++; }
        else if (key == "blast_self_push")           { s.blast_self_push = parse_float(val, s.blast_self_push, 0.0f, 3.0f); parsed_keys++; }
        else if (key == "blast_self_damage")         { s.blast_self_damage = parse_bool(val, s.blast_self_damage); parsed_keys++; }
        else if (key == "blast_effects")             { s.blast_effects = parse_float(val, s.blast_effects, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "armoured_target")           { s.armoured_target = parse_bool(val, s.armoured_target); parsed_keys++; }
        else if (key == "grenades")                  { s.grenades = parse_bool(val, s.grenades); parsed_keys++; }
        else if (key == "unlimited_ammo")          { s.unlimited_ammo = parse_bool(val, s.unlimited_ammo); parsed_keys++; }
        else if (key == "grenade_selected")          { if (const int k = gn_from_key(val.c_str()); k >= 0) s.grenade_selected = k; parsed_keys++; }
        else if (key == "game_stick_speeds")         { s.game_stick_speeds = parse_bool(val, s.game_stick_speeds); parsed_keys++; }
        else if (key == "game_stick_level")          { s.game_stick_level = parse_int(val, s.game_stick_level, 0, LS_LEVELS - 1); parsed_keys++; }
        else if (key == "pilot_gun_roll")            { s.pilot_gun_roll = parse_float(val, s.pilot_gun_roll, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "weapon_recoil_enabled")     { s.weapon_recoil_enabled = parse_bool(val, s.weapon_recoil_enabled); parsed_keys++; }
        else if (key == "gun_audio_volume")          { s.gun_audio_volume = parse_float(val, s.gun_audio_volume, 0.0f, 1.5f); parsed_keys++; }
        else if (key == "controller_lurch")          { s.controller_lurch = parse_bool(val, s.controller_lurch); parsed_keys++; }
        else if (key == "slide_boost_classic")       { s.slide_boost_classic = parse_bool(val, s.slide_boost_classic); parsed_keys++; }
        else if (key == "player_height_m")           { s.player_height_m = parse_float(val, s.player_height_m, 0.0f, 4.0f); parsed_keys++; }
        else if (key == "movement_volume")           { s.movement_volume = parse_float(val, s.movement_volume, 0.0f, 1.5f); parsed_keys++; }
        else if (key == "movement_muted")            { s.movement_muted = parse_bool(val, s.movement_muted); parsed_keys++; }
        else if (key == "gun_audio_muted")           { s.gun_audio_muted = parse_bool(val, s.gun_audio_muted); parsed_keys++; }
        else if (key == "hit_confirm_sound")         { s.hit_confirm_sound = parse_bool(val, s.hit_confirm_sound); parsed_keys++; }
        else if (key == "fullscreen")                { s.fullscreen = parse_bool(val, s.fullscreen); parsed_keys++; }
        else if (key == "base_world_fovy_deg")       { s.base_world_fovy_deg = parse_float(val, s.base_world_fovy_deg, 50.0f, 110.0f); parsed_keys++; }
        else if (key == "viewmodel_fovy_deg")        { s.viewmodel_fovy_deg = parse_float(val, s.viewmodel_fovy_deg, 35.0f, 90.0f); parsed_keys++; }
        else if (key == "ads_vm_offset_x")           { s.ads_vm_offset_x = parse_float(val, s.ads_vm_offset_x, kAdsVmOffsetMinX, kAdsVmOffsetMaxX); parsed_keys++; }
        else if (key == "ads_vm_offset_y")           { s.ads_vm_offset_y = parse_float(val, s.ads_vm_offset_y, kAdsVmOffsetMinY, kAdsVmOffsetMaxY); parsed_keys++; }
        else if (key == "ads_vm_offset_z")           { s.ads_vm_offset_z = parse_float(val, s.ads_vm_offset_z, kAdsVmOffsetMinZ, kAdsVmOffsetMaxZ); parsed_keys++; }
        else if (key == "mouse_sens_deg_per_px")     { s.mouse_sens_deg_per_px = parse_float(val, s.mouse_sens_deg_per_px, kMouseSensMin, kMouseSensMax); parsed_keys++; }
        else if (key == "show_hud")                  { s.show_hud = parse_bool(val, s.show_hud); parsed_keys++; }
        else if (key == "ascii_mode")                { s.ascii_mode = parse_bool(val, s.ascii_mode); parsed_keys++; }
        else if (key == "ascii_edges")               { s.ascii_edges = parse_bool(val, s.ascii_edges); parsed_keys++; }
        else if (key == "ads_toggle_mode")           { s.ads_toggle_mode = parse_bool(val, s.ads_toggle_mode); parsed_keys++; }
        else if (key == "controller_bypasses_menu")  { s.controller_bypasses_menu = parse_bool(val, s.controller_bypasses_menu); parsed_keys++; }
        else if (key == "touch_look_sens")           { s.touch_look_sens = parse_float(val, s.touch_look_sens, 40.0f, 400.0f); parsed_keys++; }
        else if (key == "touch_fps_preset")          { s.touch_fps_preset = parse_int(val, s.touch_fps_preset, 0, 1); parsed_keys++; }
        else if (key == "touch_scale")               { s.touch_scale = parse_float(val, s.touch_scale, 0.7f, 1.5f); parsed_keys++; }
        else if (key == "touch_opacity")             { s.touch_opacity = parse_float(val, s.touch_opacity, 0.25f, 1.0f); parsed_keys++; }
        else if (key == "touch_left_handed")         { s.touch_left_handed = parse_bool(val, s.touch_left_handed); parsed_keys++; }
        else if (key == "touch_crouch_toggle")       { s.touch_crouch_toggle = parse_bool(val, s.touch_crouch_toggle); parsed_keys++; }
        else if (key == "touch_ads_toggle")          { s.touch_ads_toggle = parse_bool(val, s.touch_ads_toggle); parsed_keys++; }
        else if (key == "touch_fire_drag_aim")       { s.touch_fire_drag_aim = parse_bool(val, s.touch_fire_drag_aim); parsed_keys++; }
        else if (key == "touch_one_tap_ads_fire")    { s.touch_one_tap_ads_fire = parse_bool(val, s.touch_one_tap_ads_fire); parsed_keys++; }
        else if (key == "touch_left_fire_button")    { s.touch_left_fire_button = parse_bool(val, s.touch_left_fire_button); parsed_keys++; }
        else if (key == "touch_auto_sprint_lock")    { (void)val; parsed_keys++; /* legacy key ignored: walk-forward lock removed */ }
        else if (key == "touch_release_to_fire")     { s.touch_release_to_fire = parse_bool(val, s.touch_release_to_fire); parsed_keys++; }
        else if (key == "touch_floating_stick")      { s.touch_floating_stick = parse_bool(val, s.touch_floating_stick); parsed_keys++; }
        else if (parse_touch_layout_key(key, val, s)) { parsed_keys++; }
        else if (key == "touch_look_accel")          { s.touch_look_accel = parse_bool(val, s.touch_look_accel); parsed_keys++; }
        else if (key == "touch_accel_threshold")     { s.touch_accel_threshold = parse_float(val, s.touch_accel_threshold, 0.0f, 6.0f); parsed_keys++; }
        else if (key == "touch_accel_amount")        { s.touch_accel_amount = parse_float(val, s.touch_accel_amount, 0.01f, 1.0f); parsed_keys++; }
        else if (key == "touch_accel_exponent")      { s.touch_accel_exponent = parse_float(val, s.touch_accel_exponent, 0.5f, 3.0f); parsed_keys++; }
        else if (key == "touch_accel_max")           { s.touch_accel_max = parse_float(val, s.touch_accel_max, 1.0f, 5.0f); parsed_keys++; }
        else if (key == "touch_accel_vertical")      { s.touch_accel_vertical = parse_float(val, s.touch_accel_vertical, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "touch_edge_turn")           { s.touch_edge_turn = parse_bool(val, s.touch_edge_turn); parsed_keys++; }
        else if (key == "touch_edge_rate")           { s.touch_edge_rate = parse_float(val, s.touch_edge_rate, 30.0f, 540.0f); parsed_keys++; }
        else if (key == "trackpad_aim")              { s.trackpad_aim = parse_bool(val, s.trackpad_aim); parsed_keys++; }
        else if (key == "trackpad_sens_x")           { s.trackpad_sens_x = parse_float(val, s.trackpad_sens_x, 20.0f, 600.0f); parsed_keys++; }
        else if (key == "trackpad_sens_y")           { s.trackpad_sens_y = parse_float(val, s.trackpad_sens_y, 20.0f, 600.0f); parsed_keys++; }
        else if (key == "trackpad_accel")            { s.trackpad_accel = parse_bool(val, s.trackpad_accel); parsed_keys++; }
        else if (key == "trackpad_accel_amount")     { s.trackpad_accel_amount = parse_float(val, s.trackpad_accel_amount, 0.005f, 0.5f); parsed_keys++; }
        else if (key == "trackpad_inertia")          { s.trackpad_inertia = parse_bool(val, s.trackpad_inertia); parsed_keys++; }
        else if (key == "trackpad_friction")         { s.trackpad_friction = parse_float(val, s.trackpad_friction, 0.5f, 10.0f); parsed_keys++; }
        else if (key == "trackpad_area")             { s.trackpad_area = parse_int(val, s.trackpad_area, 0, TPA_AREA_COUNT - 1); parsed_keys++; }
        else if (key == "trackpad_pad")              { s.trackpad_pad = parse_int(val, s.trackpad_pad, 0, TPA_PAD_COUNT - 1); parsed_keys++; }
        if (key == "wa_curve")                       { s.wa_curve = parse_int(val, s.wa_curve, 0, WA_CURVE_COUNT - 1); parsed_keys++; }
        else if (key == "wa_inner_deadzone")         { s.wa_inner_deadzone = parse_float(val, s.wa_inner_deadzone, 0.0f, 0.40f); parsed_keys++; }
        else if (key == "wa_outer_deadzone")         { s.wa_outer_deadzone = parse_float(val, s.wa_outer_deadzone, 0.10f, 1.00f); parsed_keys++; }
        else if (key == "wa_sensitivity")            { s.wa_sensitivity = parse_float(val, s.wa_sensitivity, 0.25f, 2.50f); parsed_keys++; }
        else if (key == "wa_vertical_sens")          { s.wa_vertical_sens = parse_float(val, s.wa_vertical_sens, 0.25f, 2.00f); parsed_keys++; }
        else if (key == "wa_ads_sensitivity")        { s.wa_ads_sensitivity = parse_float(val, s.wa_ads_sensitivity, 0.10f, 2.00f); parsed_keys++; }
        else if (key == "wa_anti_deadzone")          { s.wa_anti_deadzone = parse_float(val, s.wa_anti_deadzone, 0.0f, 0.40f); parsed_keys++; }
        else if (key == "wa_full_stick_deg_per_sec") { s.wa_full_stick_deg_per_sec = parse_float(val, s.wa_full_stick_deg_per_sec, 60.0f, 450.0f); parsed_keys++; }
        else if (key == "wa_gyro_mode")              { s.wa_gyro_mode = parse_int(val, s.wa_gyro_mode, 0, WA_GYRO_COUNT - 1); saw_gyro_mode = true; parsed_keys++; }
        else if (key == "phone_gyro")                { s.phone_gyro_enabled = parse_bool(val, s.phone_gyro_enabled); saw_phone_gyro = true; parsed_keys++; }
        else if (key == "wa_gyro_space")             { s.wa_gyro_space = parse_int(val, s.wa_gyro_space, 0, WA_GYRO_SPACE_COUNT - 1); parsed_keys++; }
        else if (key == "wa_gyro_invert_pitch")      { s.wa_gyro_invert_pitch = parse_bool(val, s.wa_gyro_invert_pitch); parsed_keys++; }
        else if (key == "wa_gyro_invert_yaw")        { s.wa_gyro_invert_yaw = parse_bool(val, s.wa_gyro_invert_yaw); parsed_keys++; }
        else if (key == "wa_gyro_invert_roll")       { s.wa_gyro_invert_roll = parse_bool(val, s.wa_gyro_invert_roll); parsed_keys++; }
        else if (key == "wa_gyro_sensitivity")       { s.wa_gyro_sensitivity = parse_float(val, s.wa_gyro_sensitivity, 0.0f, 20.0f); parsed_keys++; }
        else if (key == "wa_gyro_vertical")          { s.wa_gyro_vertical = parse_float(val, s.wa_gyro_vertical, 0.0f, 2.0f); parsed_keys++; }
        else if (key == "wa_gyro_auto_calibrate")    { s.wa_gyro_auto_calibrate = parse_bool(val, s.wa_gyro_auto_calibrate); parsed_keys++; }
        else if (key == "wa_gyro_pause_with_stick")  { s.wa_gyro_pause_with_stick = parse_bool(val, s.wa_gyro_pause_with_stick); parsed_keys++; }
        else if (key == "wa_gyro_button_mode")       { s.wa_gyro_button_mode = parse_int(val, s.wa_gyro_button_mode, 0, WA_GYRO_BUTTON_COUNT - 1); parsed_keys++; }
        else if (key == "wa_gyro_button")            { s.wa_gyro_button = parse_int(val, s.wa_gyro_button, 0, static_cast<int>(GyroButton::Count) - 1); parsed_keys++; }
        else if (key == "wa_gyro_invert_x")          { s.wa_gyro_invert_x = parse_bool(val, s.wa_gyro_invert_x); parsed_keys++; }
        else if (key == "wa_gyro_smoothing")         { s.wa_gyro_smoothing = parse_float(val, s.wa_gyro_smoothing, 0.0f, 30.0f); parsed_keys++; }
        else if (key == "wa_gyro_tightening")        { s.wa_gyro_tightening = parse_float(val, s.wa_gyro_tightening, 0.0f, 30.0f); parsed_keys++; }
        else if (key == "wa_gyro_accel_preset")      { s.wa_gyro_accel_preset = parse_int(val, s.wa_gyro_accel_preset, 0, WA_GYRO_ACCEL_COUNT - 1); parsed_keys++; }
        else if (key == "wa_gyro_sens_fast")         { s.wa_gyro_sens_fast = parse_float(val, s.wa_gyro_sens_fast, 0.0f, 40.0f); parsed_keys++; }
        else if (key == "wa_gyro_accel_start")       { s.wa_gyro_accel_start = parse_float(val, s.wa_gyro_accel_start, 0.0f, 495.0f); parsed_keys++; }
        else if (key == "wa_gyro_accel_full")        { s.wa_gyro_accel_full = parse_float(val, s.wa_gyro_accel_full, 5.0f, 500.0f); parsed_keys++; }
        else if (key == "wa_gyro_player_relax")      { s.wa_gyro_player_relax = parse_float(val, s.wa_gyro_player_relax, 1.0f, 2.0f); parsed_keys++; }
        else if (key == "wa_gyro_calib_prompted")    { s.wa_gyro_calib_prompted = parse_bool(val, s.wa_gyro_calib_prompted); parsed_keys++; }
        else if (key == "wa_flick_enabled")          { s.wa_flick_enabled = parse_bool(val, s.wa_flick_enabled); parsed_keys++; }
        else if (key == "wa_flick_threshold")        { s.wa_flick_threshold = parse_float(val, s.wa_flick_threshold, 0.5f, 1.0f); parsed_keys++; }
        else if (key == "wa_flick_time")             { s.wa_flick_time = parse_float(val, s.wa_flick_time, 0.0f, 0.5f); parsed_keys++; }
        else if (key == "wa_flick_turn_smooth")      { s.wa_flick_turn_smooth = parse_float(val, s.wa_flick_turn_smooth, 0.0f, 0.5f); parsed_keys++; }
        else if (key == "wa_flick_snap")             { s.wa_flick_snap = parse_int(val, s.wa_flick_snap, 0, WA_FLICK_SNAP_COUNT - 1); parsed_keys++; }
        else if (key == "qm_preset")                 { s.qm_preset = parse_int(val, s.qm_preset, 0, QM_PRESET_COUNT - 1); saw_qm_preset = true; parsed_keys++; }
        else if (key == "tower_best") { s.tower_best = parse_float(val,0,0,86400); parsed_keys++; }
        else if (key == "pogo_preset")               { s.pogo_preset = parse_int(val, s.pogo_preset, 0, 1); parsed_keys++; }
        else if (key == "web_vehicle") { s.web_vehicle = parse_bool(val,s.web_vehicle); ++parsed_keys; }
        else if (key == "web_camera") { s.web_camera = parse_bool(val,s.web_camera); ++parsed_keys; }
        else if (key == "web_female") { s.web_female = parse_bool(val,s.web_female); ++parsed_keys; }
        else if (key.rfind("web_", 0) == 0) {
            for (const auto& c : webs::controls) {
                if (key != c.key) continue;
                float& value = s.web.*c.field;
                value = parse_float(val, value, c.low, c.high);
                ++parsed_keys;
                break;
            }
        }
        else if (key == "rope_preset")               { s.rope_preset = parse_int(val, s.rope_preset, 0, RS_PRESET_COUNT - 1); parsed_keys++; }
        else if (key == "rope_anim")                 { s.rope_anim = parse_int(val, s.rope_anim, 0, 2); parsed_keys++; }
        else if (key == "rope_fx_line")              { s.rope_fx_line = parse_int(val, s.rope_fx_line, 0, 1) != 0; parsed_keys++; }
        else if (key == "rope_fx_dust")              { s.rope_fx_dust = parse_int(val, s.rope_fx_dust, 0, 1) != 0; parsed_keys++; }
        else if (key == "rope_fx_marker")            { s.rope_fx_marker = parse_int(val, s.rope_fx_marker, 0, 1) != 0; parsed_keys++; }
        else if (key == "rope_fx_camera")            { s.rope_fx_camera = parse_float(val, s.rope_fx_camera, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "rope_fx_wind")              { s.rope_fx_wind = parse_float(val, s.rope_fx_wind, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "rope_fx_volume")            { s.rope_fx_volume = parse_float(val, s.rope_fx_volume, 0.0f, 1.0f); parsed_keys++; }
        else if (key.rfind("rope_", 0) == 0) {
            int n = 0;
            const rs_setting_t* all = rs_settings(&n);
            for (int i = 0; i < n; ++i) {
                if (key.compare(5, std::string::npos, all[i].key) != 0) continue;
                rs_setting_set(&s.rope_params, &all[i], parse_float(val, rs_setting_get(&s.rope_params, &all[i]),
                                                                    all[i].min_value, all[i].max_value));
                parsed_keys++;
            }
        }
        if (key.rfind("wallride_host_", 0) == 0) {
            for (const WallRideHostSetting& row : wall_ride_host_settings()) {
                if (key.compare(14, std::string::npos, row.key) != 0) continue;
                s.wallride_host.*row.value = parse_float(val, s.wallride_host.*row.value, row.min_value, row.max_value);
                parsed_keys++;
            }
        }
        else if (key.rfind("wallride_", 0) == 0) {
            int n = 0;
            const WRSetting* all = wr_settings(&n);
            for (int i = 0; i < n; ++i) {
                if (key.compare(9, std::string::npos, all[i].key) != 0) continue;
                wr_setting_set(&s.wallride_config, &all[i], parse_float(val, wr_setting_get(&s.wallride_config, &all[i]),
                                                                       all[i].min_value, all[i].max_value));
                parsed_keys++;
            }
        }
        else if (key == "gear_preset")               { s.gear_preset = parse_int(val, s.gear_preset, 0, MG_PRESET_COUNT - 1); parsed_keys++; }
        else if (key == "gear_markers")              { s.gear_markers = parse_int(val, s.gear_markers, 0, 1) != 0; parsed_keys++; }
        else if (key == "gear_touch_easy")           { s.gear_touch_easy = parse_int(val, s.gear_touch_easy, 0, 1) != 0; parsed_keys++; }
        else if (key == "gear_auto")                 { s.gear_auto = parse_int(val, s.gear_auto, 0, 1) != 0; parsed_keys++; }
        else if (key == "gear_auto_look")            { s.gear_auto_look = parse_float(val, s.gear_auto_look, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "gear_cables_pass")          { s.gear_cables_pass = parse_int(val, s.gear_cables_pass, 0, 1) != 0; parsed_keys++; }
        else if (key == "gear_hooks_let_go")         { s.gear_hooks_let_go = parse_int(val, s.gear_hooks_let_go, 0, 1) != 0; parsed_keys++; }
        else if (key == "gear_course_best")          { s.gear_course_best[0] = parse_float(val, s.gear_course_best[0], 0.0f, 36000.0f); parsed_keys++; }
        else if (key == "gear_course_best_auto")     { s.gear_course_best[1] = parse_float(val, s.gear_course_best[1], 0.0f, 36000.0f); parsed_keys++; }
        else if (key == "gear_release_cue")          { s.gear_release_cue = parse_int(val, s.gear_release_cue, 0, 1) != 0; parsed_keys++; }
        else if (key == "gear_hit_pause")            { s.gear_hit_pause = parse_int(val, s.gear_hit_pause, 0, 1) != 0; parsed_keys++; }
        else if (key.rfind("gear_dummies_best_", 0) == 0) {
            const bool with_auto = key.rfind("gear_dummies_best_auto_", 0) == 0;
            for (int i = 0; i < MG_PRESET_COUNT; ++i) {
                if (key.compare(with_auto ? 23 : 18, std::string::npos, mg_preset_name(static_cast<mg_preset_id_t>(i))) != 0) continue;
                float& best = s.gear_dummies_best[with_auto][i];
                best = parse_float(val, best, 0.0f, 36000.0f);
                parsed_keys++;
            }
        }
        else if (key == "gear_air_control")          { s.gear_air_control = parse_float(val, s.gear_air_control, 0.0f, MG_CONTROL_MAX); parsed_keys++; }
        else if (key == "gear_cable_control")        { s.gear_cable_control = parse_float(val, s.gear_cable_control, 0.0f, MG_CONTROL_MAX); parsed_keys++; }
        else if (key == "gear_fall_brake")           { s.gear_fall_brake = parse_float(val, s.gear_fall_brake, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "gear_cable_bounce")         { s.gear_cable_bounce = parse_float(val, s.gear_cable_bounce, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "gear_hook_steer")           { s.gear_hook_steer = parse_float(val, s.gear_hook_steer, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "gear_anim")                 { s.gear_anim = parse_int(val, s.gear_anim, 0, 2); parsed_keys++; }
        else if (key == "gear_fx_smoke")             { s.gear_fx_smoke = parse_int(val, s.gear_fx_smoke, 0, 1) != 0; parsed_keys++; }
        else if (key == "gear_fx_marks")             { s.gear_fx_marks = parse_int(val, s.gear_fx_marks, 0, 1) != 0; parsed_keys++; }
        else if (key == "gear_fx_camera")            { s.gear_fx_camera = parse_float(val, s.gear_fx_camera, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "gear_fx_wind")              { s.gear_fx_wind = parse_float(val, s.gear_fx_wind, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "gear_fx_volume")            { s.gear_fx_volume = parse_float(val, s.gear_fx_volume, 0.0f, 1.0f); parsed_keys++; }
        else if (key.rfind("gear_", 0) == 0) {
            int n = 0;
            const mg_setting_t* all = mg_settings(&n);
            if (key == "gear_top_speed") mg_params_defaults(MG_PRESET_GLIDE, &s.gear_params); // The first one: what an older file leaves out stays as it was then
            for (int i = 0; i < n; ++i) {
                if (key.compare(5, std::string::npos, all[i].key) != 0) continue;
                mg_setting_set(&s.gear_params, &all[i], parse_float(val, mg_setting_get(&s.gear_params, &all[i]),
                                                                    all[i].min_value, all[i].max_value));
                parsed_keys++;
            }
        }
        else if (key == "maneuver_preset")                 { s.maneuver.preset = parse_int(val, s.maneuver.preset, 0, MG_PRESET_COUNT - 1); parsed_keys++; }
        else if (key == "maneuver_anim")                   { s.maneuver.style = parse_int(val, s.maneuver.style, 0, 2); parsed_keys++; }
        else if (key == "maneuver_course_best")      { s.maneuver.course_best[0] = parse_float(val, s.maneuver.course_best[0], 0.0f, 36000.0f); parsed_keys++; }
        else if (key == "maneuver_course_best_auto") { s.maneuver.course_best[1] = parse_float(val, s.maneuver.course_best[1], 0.0f, 36000.0f); parsed_keys++; }
        else if (key.rfind("maneuver_dummies_best_", 0) == 0) {
            const bool with_auto = key.rfind("maneuver_dummies_best_auto_", 0) == 0;
            for (int i = 0; i < MG_PRESET_COUNT; ++i) {
                if (key.compare(with_auto ? 27 : 22, std::string::npos, mg_preset_name(static_cast<mg_preset_id_t>(i))) != 0) continue;
                float& best = s.maneuver.dummies_best[with_auto][i];
                best = parse_float(val, best, 0.0f, 36000.0f);
                parsed_keys++;
            }
        }
        else if (key.rfind("maneuver_carts_best_", 0) == 0) {
            const bool with_auto = key.rfind("maneuver_carts_best_auto_", 0) == 0;
            for (int i = 0; i < MG_PRESET_COUNT; ++i) {
                if (key.compare(with_auto ? 25 : 20, std::string::npos, mg_preset_name(static_cast<mg_preset_id_t>(i))) != 0) continue;
                float& best = s.maneuver.carts_best[with_auto][i];
                best = parse_float(val, best, 0.0f, 36000.0f);
                parsed_keys++;
            }
        }
        else if (key.rfind("maneuver_carts_aimed_", 0) == 0 || key.rfind("maneuver_dummies_aimed_", 0) == 0) {
            const bool   carts = key[9] == 'c';
            const size_t at = carts ? 21 : 23;
            for (int i = 0; i < 2 * MG_PRESET_COUNT; ++i) {
                if (key.substr(at) != std::string(i < MG_PRESET_COUNT ? "hand_" : "auto_") + mg_preset_name(static_cast<mg_preset_id_t>(i % MG_PRESET_COUNT))) continue;
                float& best = s.maneuver.aimed_best[carts][i / MG_PRESET_COUNT][i % MG_PRESET_COUNT];
                best = parse_float(val, best, 0.0f, 36000.0f);
                parsed_keys++;
            }
        }
        else if (key.rfind("maneuver_walkers8_aimed_", 0) == 0 || key.rfind("maneuver_walkers8_plain_", 0) == 0) { // Without the 8: times against four of them, no longer read
            for (int i = 0; i < 2 * MG_PRESET_COUNT; ++i) {
                if (key.substr(24) != std::string(i < MG_PRESET_COUNT ? "hand_" : "auto_") + mg_preset_name(static_cast<mg_preset_id_t>(i % MG_PRESET_COUNT))) continue;
                float& best = s.maneuver.walkers_best[key[18] == 'a'][i / MG_PRESET_COUNT][i % MG_PRESET_COUNT];
                best = parse_float(val, best, 0.0f, 36000.0f);
                parsed_keys++;
            }
        }
        else if (key.rfind("maneuver_chase_aimed_", 0) == 0 || key.rfind("maneuver_chase_plain_", 0) == 0) {
            for (int i = 0; i < 2 * MG_PRESET_COUNT; ++i) {
                if (key.substr(21) != std::string(i < MG_PRESET_COUNT ? "hand_" : "auto_") + mg_preset_name(static_cast<mg_preset_id_t>(i % MG_PRESET_COUNT))) continue;
                float& best = s.maneuver.chase_best[key[15] == 'a'][i / MG_PRESET_COUNT][i % MG_PRESET_COUNT];
                best = parse_float(val, best, 0.0f, 36000.0f);
                parsed_keys++;
            }
        }
        else if (key.rfind("maneuver_flow_town_", 0) == 0 || key.rfind("maneuver_flow_rounds_", 0) == 0 || key.rfind("maneuver_flow_chase_", 0) == 0) {
            const int    rounds = key[14] == 'c' ? 2 : key[14] == 'r' ? 1 : 0;
            const size_t at = rounds == 2 ? 20 : rounds ? 21 : 19;
            for (int i = 0; i < 2 * MG_PRESET_COUNT; ++i) {
                if (key.substr(at) != std::string(i < MG_PRESET_COUNT ? "hand_" : "auto_") + mg_preset_name(static_cast<mg_preset_id_t>(i % MG_PRESET_COUNT))) continue;
                int& best = s.maneuver.flow_best[rounds][i / MG_PRESET_COUNT][i % MG_PRESET_COUNT];
                best = parse_int(val, best, 0, GF_SCORE_MAX);
                parsed_keys++;
            }
        }
        else if (key.rfind("maneuver_", 0) == 0) {
            int n = 0;
            for (const GearFlag& f : kGearFlags) if (key == f.key) { s.maneuver.*f.field = parse_int(val, s.maneuver.*f.field, 0, 1) != 0; parsed_keys++; }
            for (const GearValue& f : kGearValues) if (key == f.key) { s.maneuver.*f.field = parse_float(val, s.maneuver.*f.field, 0.0f, f.most); parsed_keys++; }
            const mg_setting_t* gear = mg_settings(&n);
            for (int i = 0; i < n; ++i) {
                if (key.rfind("maneuver_flight_", 0) != 0 || key.compare(16, std::string::npos, gear[i].key) != 0) continue;
                mg_setting_set(&s.maneuver.params, &gear[i], parse_float(val, mg_setting_get(&s.maneuver.params, &gear[i]), gear[i].min_value, gear[i].max_value));
                parsed_keys++;
            }
            const gm_setting_t* own = gm_settings(&n);
            for (int i = 0; i < n; ++i) {
                if (key.compare(9, std::string::npos, own[i].key) != 0) continue;
                gm_setting_set(&s.maneuver_moves, &own[i], parse_float(val, gm_setting_get(&s.maneuver_moves, &own[i]), own[i].min_value, own[i].max_value));
                parsed_keys++;
            }
        }
        else if (key == "pogo_quirks")               { s.pogo_quirks = parse_int(val, s.pogo_quirks, 0, 255); parsed_keys++; }
        else if (key == "pilot_camera_tilt")         { s.pilot_camera_tilt = parse_float(val, s.pilot_camera_tilt, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "movement_feedback")         { s.movement_feedback = parse_bool(val, s.movement_feedback); parsed_keys++; }
        else if (key == "pilot_slide_tilt")          { s.pilot_slide_tilt = parse_float(val, s.pilot_slide_tilt, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "physics_tick_hz") {
            const int hz = parse_int(val, s.physics_tick_hz, 60, 240);
            s.physics_tick_hz = (hz <= 90) ? 60 : (hz >= 180 ? 240 : 120);
            parsed_keys++;
        }
        else if (key == "fa_preset")                 { s.fa_preset = parse_int(val, s.fa_preset, 0, FA_PRESET_COUNT - 1); parsed_keys++; }
        else if (key == "fa_force_original_aim")     { s.fa_force_original_aim = parse_bool(val, s.fa_force_original_aim); parsed_keys++; }
        else if (key == "fpv_audio_volume")          { s.fpv_audio_volume = parse_float(val, s.fpv_audio_volume, 0.0f, 1.5f); parsed_keys++; }
        else if (key == "fpv_audio_muted")           { s.fpv_audio_muted = parse_bool(val, s.fpv_audio_muted); parsed_keys++; }
        else if (key == "reticle_style")             { s.reticle_style = parse_int(val, s.reticle_style, 0, static_cast<int>(ReticleStyle::Count) - 1); parsed_keys++; }
        else if (key == "reticle_arm_size")          { s.reticle_arm_size = parse_float(val, s.reticle_arm_size, 2.0f, 32.0f); parsed_keys++; }
        else if (key == "reticle_gap")               { s.reticle_gap = parse_float(val, s.reticle_gap, 0.0f, 100.0f); parsed_keys++; }
        else if (key == "reticle_thickness")         { s.reticle_thickness = parse_float(val, s.reticle_thickness, 1.0f, 6.0f); parsed_keys++; }
        else if (key == "reticle_dot_size")          { s.reticle_dot_size = parse_float(val, s.reticle_dot_size, 0.0f, 8.0f); parsed_keys++; }
        else if (key == "reticle_outline")           { s.reticle_outline = parse_bool(val, s.reticle_outline); parsed_keys++; }
        else if (key == "reticle_outline_thickness") { s.reticle_outline_thickness = parse_float(val, s.reticle_outline_thickness, 0.5f, 4.0f); parsed_keys++; }
        else if (key == "reticle_color_r")           { s.reticle_color[0] = parse_float(val, s.reticle_color[0], 0.0f, 1.0f); parsed_keys++; }
        else if (key == "reticle_color_g")           { s.reticle_color[1] = parse_float(val, s.reticle_color[1], 0.0f, 1.0f); parsed_keys++; }
        else if (key == "reticle_color_b")           { s.reticle_color[2] = parse_float(val, s.reticle_color[2], 0.0f, 1.0f); parsed_keys++; }
        else if (key == "reticle_opacity")           { s.reticle_opacity = parse_float(val, s.reticle_opacity, 0.10f, 1.00f); parsed_keys++; }
        else if (key == "shot_ready_indicator")      { s.shot_ready_indicator = parse_bool(val, s.shot_ready_indicator); parsed_keys++; }

        if (key == "range_dummy_enabled")            { s.range_dummy_enabled = parse_bool(val, s.range_dummy_enabled); parsed_keys++; }
        else if (key == "range_dummy_pattern")       { s.range_dummy_pattern = parse_int(val, s.range_dummy_pattern, 0, 2); parsed_keys++; }
        else if (key == "range_dummy_speed")         { s.range_dummy_speed = parse_float(val, s.range_dummy_speed, 0.5f, 9.0f); parsed_keys++; }
        else if (key == "range_dummy_jitter")        { s.range_dummy_jitter = parse_float(val, s.range_dummy_jitter, 0.0f, 1.0f); parsed_keys++; }
        else if (key == "range_dummy_rows")          { s.range_dummy_rows = parse_int(val, s.range_dummy_rows, 0, 7); parsed_keys++; }
        else if (key == "range_dummy_per_row")       { s.range_dummy_per_row = parse_int(val, s.range_dummy_per_row, 1, 3); parsed_keys++; }
        else if (key == "range_dummy_respawn_s")     { s.range_dummy_respawn_s = parse_float(val, s.range_dummy_respawn_s, 0.0f, 10.0f); parsed_keys++; }
        else if (key == "mouse_dpi")                 { s.mouse_dpi = parse_float(val, s.mouse_dpi, 50.0f, 32000.0f); parsed_keys++; }
        else if (key == "mouse_ads_mult")            { (void)val; parsed_keys++; /* legacy key ignored */ }
        else if (key == "mouse_invert_y")            { s.mouse_invert_y = parse_bool(val, s.mouse_invert_y); parsed_keys++; }
        else if (key == "swap_sticks")               { s.swap_sticks = parse_bool(val, s.swap_sticks); parsed_keys++; }
        else if (key == "steam_desktop_hint_dismissed") { s.steam_desktop_hint_dismissed = parse_bool(val, s.steam_desktop_hint_dismissed); parsed_keys++; }
        else if (key == "weapon_selected")           { s.weapon_selected = parse_int(val, s.weapon_selected, 0, kWeaponCount - 1); parsed_keys++; }
        else if (key == "settings_rev")              { settings_rev = parse_int(val, 1, 1, 1000); }
        else if (parse_weapon_key(key, val, s))      { parsed_keys++; }
        else if (key == "range_dummy_crouch")        { s.range_dummy_crouch = parse_bool(val, s.range_dummy_crouch); parsed_keys++; }
        else if (key == "range_dummy_jump")          { s.range_dummy_jump = parse_bool(val, s.range_dummy_jump); parsed_keys++; }
        else if (key == "range_dummy_hp")            { s.range_dummy_hp = parse_bool(val, s.range_dummy_hp); parsed_keys++; }
        else if (key == "range_dummy_seed")          { s.range_dummy_seed = parse_int(val, s.range_dummy_seed, 0, 999999); parsed_keys++; }
        else if (key == "range_clear_lane")          { s.range_clear_lane = parse_bool(val, s.range_clear_lane); parsed_keys++; }
        else if (key == "range_discs_enabled")       { s.range_discs_enabled = parse_bool(val, s.range_discs_enabled); parsed_keys++; }
        else if (key == "range_disc_speed")          { s.range_disc_speed = parse_float(val, s.range_disc_speed, kDiscMinLaunchSpeed, kDiscMaxLaunchSpeed); parsed_keys++; }
        else if (key == "range_disc_angle_deg")      { s.range_disc_angle_deg = parse_float(val, s.range_disc_angle_deg, 15.0f, 80.0f); parsed_keys++; }
        else if (key == "range_disc_gravity")        { s.range_disc_gravity = parse_float(val, s.range_disc_gravity, kDiscMinGravity, kDiscMaxGravity); parsed_keys++; }
        else if (key == "range_disc_radius")         { s.range_disc_radius = parse_float(val, s.range_disc_radius, kDiscMinRadius, kDiscMaxRadius); parsed_keys++; }
        else if (key == "range_disc_interval_s")     { s.range_disc_interval_s = parse_float(val, s.range_disc_interval_s, 0.2f, 10.0f); parsed_keys++; }
        else if (key == "range_disc_relaunch_s")     { s.range_disc_relaunch_s = parse_float(val, s.range_disc_relaunch_s, 0.0f, 5.0f); parsed_keys++; }
        else if (key == "range_disc_angle_spread")   { s.range_disc_angle_spread = parse_float(val, s.range_disc_angle_spread, 0.0f, 20.0f); parsed_keys++; }
        else if (key == "range_disc_speed_spread")   { s.range_disc_speed_spread = parse_float(val, s.range_disc_speed_spread, 0.0f, 5.0f); parsed_keys++; }
        else if (key == "range_disc_heading_spread") { s.range_disc_heading_spread = parse_float(val, s.range_disc_heading_spread, 0.0f, 25.0f); parsed_keys++; }
        else if (key == "range_disc_max_in_flight")  { s.range_disc_max_in_flight = parse_int(val, s.range_disc_max_in_flight, 0, kMaxActiveDiscs); parsed_keys++; }
        else if (key == "disc_continuous_launch")    { s.disc_continuous_launch = parse_bool(val, s.disc_continuous_launch); parsed_keys++; }
        else if (key == "range_disc_interval_jitter") { s.range_disc_interval_jitter = parse_float(val, s.range_disc_interval_jitter, 0.0f, 5.0f); parsed_keys++; }
        else if (key == "range_disc_alternate")      { parsed_keys++; /* legacy: launchers now run independent timers */ }
        else if (key == "range_disc_launchers")      { s.range_disc_launchers = parse_int(val, s.range_disc_launchers, 0, 3); parsed_keys++; }
        else if (key == "range_disc_hp")             { s.range_disc_hp = parse_float(val, s.range_disc_hp, 1.0f, 300.0f); parsed_keys++; }
        else if (key == "drill_type")                { s.drill_type = parse_int(val, s.drill_type, 0, 2); parsed_keys++; }
        else if (key == "drill_difficulty")          { s.drill_difficulty = parse_int(val, s.drill_difficulty, 0, 2); parsed_keys++; }
        else if (key == "drill_seed")                { s.drill_seed = parse_int(val, s.drill_seed, 0, 999999); parsed_keys++; }
        else if (key == "drill_grid_alive")          { s.drill_grid_alive = parse_int(val, s.drill_grid_alive, 1, 5); parsed_keys++; }
        else if (key == "drill_duration_s")          { s.drill_duration_s = parse_float(val, s.drill_duration_s, 5.0f, 120.0f); parsed_keys++; }
        else if (key == "apex_hud_enabled")          { s.apex_hud_enabled = parse_bool(val, s.apex_hud_enabled); saw_movement_hud = true; parsed_keys++; }
        else if (key == "apex_practice_mode")        { s.apex_practice_mode = parse_bool(val, s.apex_practice_mode); parsed_keys++; }
        else if (key == "apex_slowmo_scale")         { s.apex_slowmo_scale = parse_float(val, s.apex_slowmo_scale, 0.10f, 1.0f); parsed_keys++; }
        else if (key == "apex_traversal_enabled")    { s.apex_traversal_enabled = parse_bool(val, s.apex_traversal_enabled); parsed_keys++; }
        else if (key == "apex_tr_max_rise")          { s.apex_tr_max_rise = parse_float(val, s.apex_tr_max_rise, 0.5f, 6.0f); parsed_keys++; }
        else if (key == "apex_tr_climb_speed")       { s.apex_tr_climb_speed = parse_float(val, s.apex_tr_climb_speed, 1.0f, 12.0f); parsed_keys++; }
        else if (key == "apex_tr_pull_sec")          { s.apex_tr_pull_sec = parse_float(val, s.apex_tr_pull_sec, 0.05f, 1.0f); parsed_keys++; }
        else if (key == "apex_tr_window_sec")        { s.apex_tr_window_sec = parse_float(val, s.apex_tr_window_sec, 0.02f, 0.50f); parsed_keys++; }
        else if (key == "apex_tr_boost_speed")       { s.apex_tr_boost_speed = parse_float(val, s.apex_tr_boost_speed, 4.0f, 25.0f); parsed_keys++; }
        else if (key == "apex_tr_glide_speed")       { s.apex_tr_glide_speed = parse_float(val, s.apex_tr_glide_speed, 4.0f, 28.0f); parsed_keys++; }
        else if (key == "apex_tr_launch_z")          { s.apex_tr_launch_z = parse_float(val, s.apex_tr_launch_z, 0.0f, 12.0f); parsed_keys++; }
        else if (key == "apex_superglide_assist_ms") { s.apex_superglide_assist_ms = parse_float(val, s.apex_superglide_assist_ms, 0.0f, 80.0f); parsed_keys++; }
        else if (key == "apex_mantle_jump_horiz")    { s.apex_mantle_jump_horiz = parse_float(val, s.apex_mantle_jump_horiz, 4.0f, 25.0f); parsed_keys++; }
        else if (key == "apex_mantle_jump_up")       { s.apex_mantle_jump_up = parse_float(val, s.apex_mantle_jump_up, 2.0f, 18.0f); parsed_keys++; }
        else if (key == "pilot_original_values")     { s.pilot_original_values = parse_bool(val, s.pilot_original_values); parsed_keys++; }
        else if (key == "pilot_mantle_exact")        { s.pilot_mantle_exact = parse_bool(val, s.pilot_mantle_exact); parsed_keys++; }
        else if (key == "wall_run_look_back_speed")  { s.wall_run_look_back_speed = parse_float(val, s.wall_run_look_back_speed, 0.1f, 1.0f); parsed_keys++; }
        else if (key == "slide_any_direction")       { s.slide_any_direction = parse_bool(val, s.slide_any_direction); parsed_keys++; }
        else if (key == "wall_run_free_look")        { s.wall_run_free_look = parse_bool(val, s.wall_run_free_look); parsed_keys++; }
        else if (key == "apex_original_values")      { s.apex_original_values = parse_bool(val, s.apex_original_values); parsed_keys++; }
        else if (key == "apex_easy_bounce")          { s.apex_easy_bounce = parse_bool(val, s.apex_easy_bounce); parsed_keys++; }
        else if (key == "apex_game_climb")           { s.apex_game_climb = parse_bool(val, s.apex_game_climb); parsed_keys++; }
        else if (key == "qm_speed_scale")            { s.qm_speed_scale = parse_float(val, s.qm_speed_scale, 0.5f, 2.0f); parsed_keys++; }
        else if (key == "apex_auto_mantle")          { s.apex_auto_mantle = parse_bool(val, s.apex_auto_mantle); parsed_keys++; }
        else if (key == "apex_course_best_sec")      { s.apex_course_best_sec = parse_float(val, s.apex_course_best_sec, 0.0f, 86400.0f); parsed_keys++; }
        else if (key == "apex_course_best_stim_sec") { s.apex_course_best_stim_sec = parse_float(val, s.apex_course_best_stim_sec, 0.0f, 86400.0f); parsed_keys++; }
        else if (key == "pilot_skill")               { if (PilotSkill k{}; pilot_skill_from_key(val.c_str(), k)) { s.pilot_skill = static_cast<int>(k); } parsed_keys++; }
        else if (key == "grapple_switch")            { s.grapple_enabled = parse_bool(val, s.grapple_enabled); saw_grapple_switch = true; parsed_keys++; }
        else if (key == "grapple_enabled")           { old_grapple_enabled = parse_bool(val, false) ? 1 : 0; parsed_keys++; }
        else if (key == "grapple_visuals")           { s.grapple_visuals = parse_bool(val, s.grapple_visuals); parsed_keys++; }
        else if (key == "grapple_ring_thickness")    { s.grapple_ring_thickness = parse_float(val, s.grapple_ring_thickness, kGrappleRingMin, kGrappleRingMaxThickness); parsed_keys++; }
        else if (key == "lesson_clip_speed")         { s.lesson_clip_speed = parse_float(val, s.lesson_clip_speed, 0.25f, 1.0f); parsed_keys++; }
        else if (key == "lesson_practice_speed")     { s.lesson_practice_speed = parse_float(val, s.lesson_practice_speed, 0.25f, 1.0f); parsed_keys++; }
        else if (key == "lesson_ghost")              { s.lesson_ghost = parse_int(val, s.lesson_ghost, 0, 2); parsed_keys++; }
        else if (key == "lessons_done")              { s.lessons_done = parse_int(val, s.lessons_done, 0, 0x7fffffff); parsed_keys++; }
        else if (key == "grapple_ring_size")         { s.grapple_ring_size = parse_float(val, s.grapple_ring_size, kGrappleRingMin, kGrappleRingMaxSize); parsed_keys++; }
        else if (key == "grapple_scenery_only")      { s.grapple_scenery_only = parse_bool(val, s.grapple_scenery_only); parsed_keys++; }
        else if (key == "grapple_extra")             { s.grapple_extra = parse_bool(val, s.grapple_extra); parsed_keys++; }
        else if (key == "pilot_grapple_recharge")    { s.pilot_grapple_recharge = parse_float(val, s.pilot_grapple_recharge, 0.0f, 2.0f); parsed_keys++; }
        else if (key == "pilot_grapple_hold")        { s.pilot_grapple_hold = parse_bool(val, s.pilot_grapple_hold); parsed_keys++; }
        else if (key == "grapple_preset")            { s.grapple_preset = parse_int(val, s.grapple_preset, 0, GR_PRESET_CUSTOM); parsed_keys++; }
        else if (key == "grapple_max_length_m")      { s.grapple_max_length_m = parse_float(val, s.grapple_max_length_m, 6.0f, 60.0f); parsed_keys++; }
        else if (key == "grapple_custom_r5")         { s.grapple_custom_r5 = parse_bool(val, s.grapple_custom_r5); parsed_keys++; }
        else if (key == "grapple_instant_attach")    { s.grapple_instant_attach = parse_bool(val, s.grapple_instant_attach); parsed_keys++; }
        else if (key == "grapple_hold_to_grapple")   { s.grapple_hold_to_grapple = parse_bool(val, s.grapple_hold_to_grapple); parsed_keys++; }
        else if (key == "grapple_detach_lurch")      { s.grapple_detach_lurch = parse_bool(val, s.grapple_detach_lurch); parsed_keys++; }
        else if (key == "grapple_debug_vectors")     { s.grapple_debug_vectors = parse_bool(val, s.grapple_debug_vectors); parsed_keys++; }
        else if (key == "grapple_cooldown_scale")    { s.grapple_cooldown_scale = parse_float(val, s.grapple_cooldown_scale, 0.0f, 2.0f); parsed_keys++; }
        else if (key == "grapple_pull_accel")        { s.grapple_pull_accel = parse_float(val, s.grapple_pull_accel, 5.0f, 80.0f); parsed_keys++; }
        else if (key == "grapple_steer_accel")       { s.grapple_steer_accel = parse_float(val, s.grapple_steer_accel, 0.0f, 60.0f); parsed_keys++; }
        else if (key == "grapple_break_angle_deg")   { s.grapple_break_angle_deg = parse_float(val, s.grapple_break_angle_deg, 45.0f, 180.0f); parsed_keys++; }
        else if (key == "grapple_pull_delay")        { s.grapple_pull_delay = parse_float(val, s.grapple_pull_delay, 0.0f, 0.5f); parsed_keys++; }
        else if (key == "grapple_swing_pull")        { s.grapple_swing_pull = parse_float(val, s.grapple_swing_pull, 0.1f, 1.5f); parsed_keys++; }
        else if (key == "grapple_jump_assist_ms")    { s.grapple_jump_assist_ms = parse_float(val, s.grapple_jump_assist_ms, 0.0f, 120.0f); parsed_keys++; }

        if (key == "bind_keyboard_layout")           { s.bindings.keyboard_layout = static_cast<KeyboardLayout>(parse_int(val, static_cast<int>(s.bindings.keyboard_layout), 0, static_cast<int>(KeyboardLayout::Count) - 1)); parsed_keys++; }
        else if (key == "bind_move_forward")         { s.bindings.move_forward = parse_int(val, s.bindings.move_forward, 0, 511); parsed_keys++; }
        else if (key == "bind_move_back")            { s.bindings.move_back = parse_int(val, s.bindings.move_back, 0, 511); parsed_keys++; }
        else if (key == "bind_move_left")            { s.bindings.move_left = parse_int(val, s.bindings.move_left, 0, 511); parsed_keys++; }
        else if (key == "bind_move_right")           { s.bindings.move_right = parse_int(val, s.bindings.move_right, 0, 511); parsed_keys++; }
        else if (key == "bind_jump")                 { s.bindings.jump = parse_int(val, s.bindings.jump, 0, 511); parsed_keys++; }
        else if (key == "bind_crouch")               { s.bindings.crouch = parse_int(val, s.bindings.crouch, 0, 511); parsed_keys++; }
        else if (key == "bind_crouch_alt")           { s.bindings.crouch_alt = parse_int(val, s.bindings.crouch_alt, 0, 511); parsed_keys++; }
        else if (key == "bind_sprint")               { s.bindings.sprint = parse_int(val, s.bindings.sprint, 0, 511); parsed_keys++; }
        else if (key == "bind_grapple")              { s.bindings.grapple = parse_int(val, s.bindings.grapple, 0, 511); parsed_keys++; }
        else if (key == "bind_grapple_alt")          { s.bindings.grapple_alt = parse_int(val, s.bindings.grapple_alt, 0, 511); parsed_keys++; }
        else if (key == "bind_ledge_boost")          { s.bindings.ledge_boost = parse_int(val, s.bindings.ledge_boost, 0, 511); parsed_keys++; }
        else if (key == "bind_quick_reset")          { s.bindings.quick_reset = parse_int(val, s.bindings.quick_reset, 0, 511); parsed_keys++; }
        else if (key == "bind_slowmo_toggle")        { s.bindings.slowmo_toggle = parse_int(val, s.bindings.slowmo_toggle, 0, 511); parsed_keys++; }
        else if (key == "bind_bookmark_save")        { s.bindings.bookmark_save = parse_int(val, s.bindings.bookmark_save, 0, 511); parsed_keys++; }
        else if (key == "bind_wheel_up")             { s.bindings.wheel_up = static_cast<WheelAction>(parse_int(val, static_cast<int>(s.bindings.wheel_up), 0, static_cast<int>(WheelAction::Count) - 1)); parsed_keys++; }
        else if (key == "bind_wheel_down")           { s.bindings.wheel_down = static_cast<WheelAction>(parse_int(val, static_cast<int>(s.bindings.wheel_down), 0, static_cast<int>(WheelAction::Count) - 1)); parsed_keys++; }
        else if (key == "bind_mouse4_grapple")       { s.bindings.mouse4_grapple = parse_bool(val, s.bindings.mouse4_grapple); parsed_keys++; }
        else if (key == "bind_pad_jump")             { s.bindings.pad_jump = parse_int(val, s.bindings.pad_jump, 0, 25); parsed_keys++; }
        else if (key == "bind_pad_crouch")           { s.bindings.pad_crouch = parse_int(val, s.bindings.pad_crouch, 0, 25); parsed_keys++; }
        else if (key == "bind_pad_crouch_alt")       { s.bindings.pad_crouch_alt = parse_int(val, s.bindings.pad_crouch_alt, 0, 25); parsed_keys++; }
        else if (key == "bind_pad_sprint")           { s.bindings.pad_sprint = parse_int(val, s.bindings.pad_sprint, 0, 25); parsed_keys++; }
        else if (key == "bind_pad_grapple")          { s.bindings.pad_grapple = parse_int(val, s.bindings.pad_grapple, 0, 25); parsed_keys++; }
        else if (key == "bind_pad_ledge_boost")      { s.bindings.pad_ledge_boost = parse_int(val, s.bindings.pad_ledge_boost, 0, 25); parsed_keys++; }
        else if (key == "bind_pad_quick_reset")      { s.bindings.pad_quick_reset = parse_int(val, s.bindings.pad_quick_reset, 0, 25); parsed_keys++; }
        else if (key == "bind_crouch_toggle")        { s.bindings.crouch_toggle = parse_bool(val, s.bindings.crouch_toggle); parsed_keys++; }
        else if (key == "bind_crouch_alt_toggle")    { s.bindings.crouch_alt_toggle = parse_bool(val, s.bindings.crouch_alt_toggle); parsed_keys++; }
        else if (key == "bind_pad_crouch_toggle")    { s.bindings.pad_crouch_toggle = parse_bool(val, s.bindings.pad_crouch_toggle); parsed_keys++; }
        else if (key == "bind_pad_crouch_alt_toggle"){ s.bindings.pad_crouch_alt_toggle = parse_bool(val, s.bindings.pad_crouch_alt_toggle); parsed_keys++; }
        else if (key == "bind_pad_slowmo")           { s.bindings.pad_slowmo = parse_int(val, s.bindings.pad_slowmo, 0, 25); parsed_keys++; }
        else if (key == "bind_auto_sprint_apex")     { s.bindings.auto_sprint_apex = parse_bool(val, s.bindings.auto_sprint_apex); parsed_keys++; }
    }

    if (s.wa_outer_deadzone < s.wa_inner_deadzone + 0.05f) {
        s.wa_outer_deadzone = std::min(1.0f, s.wa_inner_deadzone + 0.05f);
    }

    // Rev 1 -> 2 default changes: a saved value equal to the old default was never a player choice
    if (settings_rev < 2) {
        const int sniper = static_cast<int>(WeaponId::Sniper);
        if (std::fabs(s.weapon_damage[sniper] - 60.0f) < 1e-3f) s.weapon_damage[sniper] = 75.0f;
        if (std::fabs(s.range_disc_hp - 50.0f) < 1e-3f) s.range_disc_hp = 75.0f;
    }
    if (settings_rev < 3) {
        if (std::fabs(s.range_disc_radius - 0.30f) < 1e-3f) s.range_disc_radius = 0.32f;
        if (std::fabs(s.range_disc_interval_s - 1.2f) < 1e-3f) s.range_disc_interval_s = 3.5f;
        if (s.range_disc_max_in_flight == 1) s.range_disc_max_in_flight = 0; // old default -> Auto
    }
    if (settings_rev < 4) {
        if (std::fabs(s.range_disc_radius - 0.32f) < 1e-3f) s.range_disc_radius = 0.33f;
    }
    if (settings_rev < 5) {
        const int sg = static_cast<int>(WeaponId::Shotgun);
        if (std::fabs(s.weapon_damage[sg] - 12.0f) < 1e-3f) s.weapon_damage[sg] = 16.8f;
    }
    if (settings_rev < 6) {
        if (std::fabs(s.range_disc_radius - 0.33f) < 1e-3f) s.range_disc_radius = 0.36f;
    }
    if (settings_rev < 7) {
        if (std::fabs(s.wa_full_stick_deg_per_sec - 210.0f) < 1e-3f) s.wa_full_stick_deg_per_sec = 180.0f;
        if (s.wa_gyro_button_mode == static_cast<int>(WA_GYRO_BUTTON_ALWAYS_ON)) {
            s.wa_gyro_button_mode = static_cast<int>(WA_GYRO_BUTTON_TOGGLE);
        }
    }
    if (settings_rev < 9) {
        const int sn = static_cast<int>(WeaponId::Sniper);
        if (std::fabs(s.weapon_rpm[sn] - 75.0f) < 1e-3f) s.weapon_rpm[sn] = 60.0f;
    }
    if (settings_rev < 11) {
        // Trackpad aim default sensitivity 120 -> 100 deg per pad height
        if (std::fabs(s.trackpad_sens_x - 120.0f) < 1e-3f) s.trackpad_sens_x = TPA_DEFAULT_SENS;
        if (std::fabs(s.trackpad_sens_y - 120.0f) < 1e-3f) s.trackpad_sens_y = TPA_DEFAULT_SENS;
    }
    if (settings_rev < 12) {
        // Default reticle style Crosshair+Dot -> Dot; shotgun +20% RPM (70 -> 84) & -10% damage (16.8 -> 15.12/pellet)
        if (s.reticle_style == static_cast<int>(ReticleStyle::CrosshairDot)) {
            s.reticle_style = static_cast<int>(ReticleStyle::Dot);
        }
        const int sg = static_cast<int>(WeaponId::Shotgun);
        if (std::fabs(s.weapon_damage[sg] - 16.8f) < 1e-3f) s.weapon_damage[sg] = 15.12f;
        if (std::fabs(s.weapon_rpm[sg] - 70.0f) < 1e-3f)    s.weapon_rpm[sg]    = 84.0f;
    }
    if (settings_rev < 13) {
        // Default reticle Center Dot Size 2.5 -> 1.6 px; Firing Range Clear Lane default OFF -> ON
        if (std::fabs(s.reticle_dot_size - 2.5f) < 1e-3f) s.reticle_dot_size = 1.6f;
        if (!s.range_clear_lane) s.range_clear_lane = true;
    }
    if (settings_rev < 15) s.movement_feedback = true; // was off by default

    // Before phone_gyro existed, Gyro Mode alone switched the phone's gyro on: an older ini that saved a
    // non-Off mode keeps phone gyro on. (An ini that saved Off keeps everything off.)
    if (saw_gyro_mode && !saw_phone_gyro && s.wa_gyro_mode != static_cast<int>(WA_GYRO_OFF)) s.phone_gyro_enabled = true;

    // A file from before the movement HUD existed keeps its own preset, so it must not pick up the HUD that
    // comes with the default preset.
    if (saw_qm_preset && !saw_movement_hud) {
        s.apex_hud_enabled = s.qm_preset == QM_PRESET_APEX_LEGENDS || s.qm_preset == QM_PRESET_APEX_CLASSIC ||
                             s.qm_preset == QM_PRESET_TITANFALL2 || s.qm_preset == QM_PRESET_TITANFALL2_CLASSIC;
    }

    // The older key followed the movement preset: off was a choice only in Apex, and on only elsewhere.
    if (!saw_grapple_switch && old_grapple_enabled >= 0) {
        const bool apex = s.qm_preset == QM_PRESET_APEX_LEGENDS || s.qm_preset == QM_PRESET_APEX_CLASSIC;
        s.grapple_enabled = !apex || old_grapple_enabled == 1;
        s.grapple_extra   = !apex && old_grapple_enabled == 1 && s.qm_preset != QM_PRESET_TITANFALL2;
    }

    out = s;
    return parsed_keys > 0;
}

bool save_sandbox_settings_file(const std::string& path, const SandboxSettings& s) {
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;
    const std::string data = serialize_sandbox_settings_ini(s);
    ofs.write(data.data(), static_cast<std::streamsize>(data.size()));
    return ofs.good();
}

bool save_player_quick_prefs(const std::string& path, const PlayerQuickPrefs& p) {
    SandboxSettings s{};
    (void)load_sandbox_settings_file(path, s);
    s.fullscreen       = p.fullscreen;
    s.wa_gyro_mode     = std::clamp(p.wa_gyro_mode, 0, WA_GYRO_COUNT - 1);
    s.wa_flick_enabled = p.wa_flick_enabled;
    s.phone_gyro_enabled = p.phone_gyro;
    return save_sandbox_settings_file(path, s);
}

bool load_sandbox_settings_file(const std::string& path, SandboxSettings& out) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) return false;
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return deserialize_sandbox_settings_ini(ss.str(), out);
}

} // namespace sb
