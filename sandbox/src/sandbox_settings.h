#pragma once

#include "aim_assist_rig.h"
#include "control_helpers.h"
#include "free_aim.h"
#include "grapple_physics.h"
#include "qm_physics.h"
#include "qm_traversal.h"
#include "gear_setup.h"
#include "rope_swing.h"
#include "../../mods/web-swing-inbox/core/web_swing.h"
#include "wall_ride_mode.h"
#include "touch_input_adapter.h"
#include "tuning.h"
#include "trackpad_aim.h"
#include "weapons.h"
#include "weighty_aim.h"

#include <string>

namespace sb {

// Default ADS viewmodel offset from the exact iron-sight line (meters: +X right, +Y up, +Z forward).
// Lowering Y by 6.5 cm drops the receiver/sights cleanly below the reticle for an unobstructed sight picture.
constexpr float kDefaultAdsVmOffsetX =  0.0f;
constexpr float kDefaultAdsVmOffsetY = -0.065f;
constexpr float kDefaultAdsVmOffsetZ =  0.0f;
constexpr float kAdsVmOffsetMinX     = -0.15f;
constexpr float kAdsVmOffsetMaxX     =  0.15f;
constexpr float kAdsVmOffsetMinY     = -0.15f;
constexpr float kAdsVmOffsetMaxY     =  0.10f;
constexpr float kAdsVmOffsetMinZ     = -0.15f;
constexpr float kAdsVmOffsetMaxZ     =  0.15f;

// Serializable subset of sandbox preferences saved to plain-text INI (`sandbox_settings.ini`).
// Movement a player starts with, until they pick (and save) another preset.
constexpr qm_preset_id_t kSandboxDefaultQmPreset = QM_PRESET_TITANFALL2;

// What the grapple button does with Titanfall 2 movement. A new skill gets its entry before Count and a key and a name below.
enum class PilotSkill : int { Grapple = 0, Stim, Count };
const char* pilot_skill_key(PilotSkill skill);  // settings file, --skill and ?skill=
const char* pilot_skill_name(PilotSkill skill); // on screen
bool pilot_skill_from_key(const char* key, PilotSkill& out);

// How far the look of the grapple's aim ring can be changed
inline constexpr float kGrappleRingMin = 0.25f, kGrappleRingMaxThickness = 4.0f, kGrappleRingMaxSize = 2.0f;

struct SandboxSettings {
    // Movement lessons
    float lesson_clip_speed     = 1.0f;
    float lesson_practice_speed = 0.25f;
    int   lesson_ghost          = 0; // LessonGhost
    int   lessons_done          = 0; // one bit per lesson

    // Weapon & Audio
    bool  auto_fire            = true;   // legacy keys = Auto Rifle fire mode / RPM (kept for old ini files)
    float fire_rpm             = 600.0f;
    bool  hip_fire_spread      = false;  // OFF by default: single-shot weapons fire dead-center from hip (shotgun keeps pellet cone)
    float pilot_gun_roll        = 0.5f;  // share of the mods/pilot-guns recoil roll shown on the view: 1 = as in the game, 0 = level
    bool  aim_assist            = true;  // every device (mods/aim-assist)
    float aim_assist_strength   = 1.0f;  // 0 .. ASST_MAX_STRENGTH, 1 = normal
    bool  aim_assist_override   = false; // one strength for every device that is on, instead of its own
    float aim_assist_override_strength = 1.0f; // 0 .. ASST_MAX_STRENGTH
    AssistDevices aim_assist_devices;    // stick and touch on, the others off
    bool  aim_assist_overlay    = false; // draws the assist area and the current target
    bool  game_stick_speeds     = false; // look stick at Titanfall 2's turn speeds
    int   game_stick_level      = LS_DEFAULT_LEVEL; // 0 .. LS_LEVELS - 1
    bool  aim_assist_snipers    = false; // the stick's assist also with the weapons that have none in the game
    float blast_self_push       = 1.5f;  // push of the player's own blasts: 0 .. 3
    bool  blast_self_damage     = true;  // in the duel; nothing else uses the player's health
    float blast_effects         = 1.0f;  // flashes and screen shake: 0 .. 1
    bool  armoured_target       = true;  // the two beside the Aiming Range
    bool  grenades              = true;
    bool  unlimited_ammo        = false; // guns, launchers and grenades: nothing runs out or reloads
    int   grenade_selected      = 0;     // gn_kind
    Tuning tuning;                       // changed numbers of guns, locks, assist, movement, grapple and mantle (tune_ keys)
    bool  weapon_recoil_enabled = true;  // ON by default: suppresses firing recoil kickback for all guns when OFF
    float gun_audio_volume     = 0.70f;
    bool  gun_audio_muted      = false;
    bool  hit_confirm_sound    = true;
    bool  controller_lurch     = false;  // stick flicks lurch like key presses
    bool  slide_boost_classic  = false;  // false = no cooldown between slide boosts
    float player_height_m      = 1.60f;  // feet to top of head
    float movement_volume      = 0.70f;
    bool  movement_muted       = false;

    // Display & Camera
    bool  fullscreen           = true;   // desktop launches borderless fullscreen; F11 choice persists (no-op on Android)
    float base_world_fovy_deg  = 75.0f;
    float viewmodel_fovy_deg   = 54.0f;
    float ads_vm_offset_x      = kDefaultAdsVmOffsetX; // ADS viewmodel Right/Left offset (m)
    float ads_vm_offset_y      = kDefaultAdsVmOffsetY; // ADS viewmodel Up/Down offset (m)
    float ads_vm_offset_z      = kDefaultAdsVmOffsetZ; // ADS viewmodel Forward/Back offset (m)
    float mouse_sens_deg_per_px = 0.06f; // degrees per mouse count (legacy key, still the source of truth)
    float mouse_dpi             = 800.0f;
    bool  mouse_invert_y        = false;
    bool  swap_sticks           = false; // controller: left stick looks, right stick moves (fallback for odd browser layouts)
    bool  steam_desktop_hint_dismissed = false; // web: player dismissed the "Steam Input looks set to Desktop" hint
    bool  show_hud             = true;
    bool  ascii_mode           = false;  // easter egg: render the 3D scene as ASCII glyphs (bottom of the Sandbox tab)
    bool  ascii_edges          = false;  // ASCII mode sub-option: / \ | _ - strokes on luminance edges (shown only with ASCII mode)
    bool  ads_toggle_mode      = false;

    // Controls
    bool  controller_bypasses_menu = true;
    // Touch controls (mods/touch-controls via TouchInputAdapter)
    int   touch_fps_preset         = 0;      // 0 = Two-Thumb, 1 = Claw (FPV always uses Mode-2)
    float touch_look_sens          = 140.0f; // deg of yaw per full short-side swipe (40..400)
    float touch_scale              = 1.0f;   // 0.7 .. 1.5
    float touch_opacity            = 0.75f;  // 0.25 .. 1.0
    bool  touch_left_handed        = false;
    bool  touch_crouch_toggle      = true;   // Touch Crouch: tap on / tap off (false = hold)
    bool  touch_ads_toggle         = true;   // Touch ADS defaults to Toggle (false = Hold + drag-to-aim)
    bool  touch_fire_drag_aim      = true;   // Dragging primary Fire button also aims
    bool  touch_one_tap_ads_fire   = false;  // Primary Fire also holds ADS while firing
    bool  touch_left_fire_button   = false;  // Optional left-side hipfire button (Two-Thumb)
    bool  touch_release_to_fire    = true;   // Shotgun / Sniper arm on press + drag-aim, fire on release
    bool  touch_floating_stick     = true;   // Dynamic floating vs fixed left move joystick
    TouchLayoutOverrides touch_layout{};     // Per-control custom layout overrides (normalized pos, scale, opacity)
    // Touch look acceleration (sb::TouchLookAccel / tc_look_cfg_t accel_*; speeds in screen-heights/s)
    bool  touch_look_accel         = true;
    float touch_accel_threshold    = 1.5f;   // 0..6 sh/s: slower drags keep gain 1
    float touch_accel_amount       = 0.12f;  // 0.01..1
    float touch_accel_exponent     = 1.5f;   // 0.5..3
    float touch_accel_max          = 2.5f;   // 1..5 x
    float touch_accel_vertical     = 0.5f;   // 0..1 share of the extra gain on pitch
    bool  touch_edge_turn          = false;
    float touch_edge_rate          = 180.0f; // 30..540 deg/s

    // Controller trackpad aim (mods/trackpad-aim: DualSense / DS4 touchpad, Steam Deck trackpads)
    bool  trackpad_aim             = true;
    float trackpad_sens_x          = TPA_DEFAULT_SENS;      // deg per pad height of swipe (20..600)
    float trackpad_sens_y          = TPA_DEFAULT_SENS;
    bool  trackpad_accel           = true;
    float trackpad_accel_amount    = TPA_ACCEL_RECOMMENDED; // 0.005..0.5
    bool  trackpad_inertia         = false;                 // trackball: flicks keep rolling
    float trackpad_friction        = TPA_INERTIA_FRICTION;  // 0.5..10 /s
    int   trackpad_area            = static_cast<int>(TPA_AREA_WHOLE); // single-pad device: whole / right half
    int   trackpad_pad             = static_cast<int>(TPA_PAD_RIGHT);  // multi-pad device: right / left pad

    // weighty-aim key stick/gyro preferences (sandbox defaults: 0.03 inner, 0.98 outer)
    int   wa_curve                  = static_cast<int>(WA_CURVE_BALANCED);
    float wa_inner_deadzone         = kSandboxWaInnerDeadzone;
    float wa_outer_deadzone         = kSandboxWaOuterDeadzone;
    float wa_sensitivity            = 1.0f;
    float wa_vertical_sens          = 0.80f;
    float wa_ads_sensitivity        = 0.75f;  // controller look-stick multiplier while ADS / scoped (weighty-aim)
    float wa_anti_deadzone          = 0.0f;   // output step just past the inner deadzone, 0..0.40 (0 = off)
    float wa_full_stick_deg_per_sec = 180.0f;
    int   wa_gyro_mode              = static_cast<int>(kSandboxDefaultGyroMode); // Always On: controller gyro aims out of the box
    bool  phone_gyro_enabled        = false; // Phone Gyro Aim: lets the device's own gyro drive aim (touch play)
    int   wa_gyro_space             = static_cast<int>(kSandboxDefaultGyroSpace); // Local on Android, Player on desktop
    bool  wa_gyro_invert_pitch      = false;
    bool  wa_gyro_invert_yaw        = false;
    bool  wa_gyro_invert_roll       = false;
    float wa_gyro_sensitivity       = 2.5f;
    // Full gyro settings set (defaults mirror wa_gyro_cfg_defaults(); missing keys keep these)
    float wa_gyro_vertical          = 0.75f;  // pitch share of horizontal, 0..2
    bool  wa_gyro_auto_calibrate    = true;
    bool  wa_gyro_pause_with_stick  = false;
    int   wa_gyro_button_mode       = static_cast<int>(WA_GYRO_BUTTON_TOGGLE);
    int   wa_gyro_button            = 0;      // sb::GyroButton (0 = Right Shoulder / R1)
    bool  wa_gyro_invert_x          = false;
    float wa_gyro_smoothing         = 3.0f;   // deg/s
    float wa_gyro_tightening        = 2.5f;   // deg/s
    int   wa_gyro_accel_preset      = static_cast<int>(WA_GYRO_ACCEL_NONE); // None/Low/Standard/High/Custom
    float wa_gyro_sens_fast         = 5.0f;   // Custom fast sensitivity (2x default slow)
    float wa_gyro_accel_start       = 0.0f;   // Custom Start At, deg/s
    float wa_gyro_accel_full        = 75.0f;  // Custom Full At, deg/s (kept > start)
    float wa_gyro_player_relax      = 1.41f;  // Player-space relax factor 1..2
    bool  wa_gyro_calib_prompted    = false;  // first-play "calibrate your gyro" prompt already shown
    // Flick Stick (defaults mirror wa_flick_cfg_defaults(); missing keys keep these)
    bool  wa_flick_enabled          = false;  // right stick = flick stick (default OFF)
    float wa_flick_threshold        = 0.9f;   // stick deflection that starts a flick, 0.5..1
    float wa_flick_time             = 0.1f;   // seconds per flick (ease-out), 0..0.5
    float wa_flick_turn_smooth      = 0.1f;   // turn smoothing threshold, rad per 60 Hz frame, 0..0.5
    int   wa_flick_snap             = static_cast<int>(WA_FLICK_SNAP_NONE); // None / 4-Way / 8-Way

    // Active presets & physics rate
    int   qm_preset       = static_cast<int>(kSandboxDefaultQmPreset);
    float pilot_camera_tilt = 1.0f; // Titanfall 2 wall-run / slide camera lean, 0..1
    bool  movement_feedback = true;
    float pilot_slide_tilt  = 1.0f; // slide share of that lean, 0..1
    bool  pilot_original_values = false; // Titanfall 2: our first port's movement instead of the game's
    bool  pilot_mantle_exact = false;    // Titanfall 2 near a wall top: the game's rule; off = wall run first
    float wall_run_look_back_speed = 1.0f; // with it: share of the run's speed while looking straight back; ours, not the game's
    bool  slide_any_direction = false;   // Titanfall 2 and Apex: slides start in any direction; off = like the games
    bool  wall_run_free_look = false;    // look anywhere during a wall run; off = like the game
    float tower_best = 0;
    int   pogo_preset     = 0;   // mods/pogo-action preset (0 = Prototype, 1 = Fixed)
    int   pogo_quirks     = 255; // quirk toggles as bits (Prototype = all on)
    webs::Settings web;
    bool web_vehicle=true, web_camera=true, web_female=false;
    int   rope_preset     = 0;   // mods/rope-swing preset (rs_preset_id_t)
    rs_params_t rope_params = [] { rs_params_t p; rs_params_defaults(RS_PRESET_RELAXED, &p); return p; }();
    float rope_fx_camera = 0.5f;
    float rope_fx_wind   = 0.5f;
    float rope_fx_volume = 0.5f;
    int   rope_anim      = 2;    // ra_style_t: 0 off, 1 calm, 2 full
    bool  rope_fx_line   = true;
    bool  rope_fx_dust   = true;
    bool  rope_fx_marker = true;
    WRConfig     wallride_config = wr_defaults(); // mods/wall-ride
    WallRideHost wallride_host;                   // Walking and flying in Wall Ride mode
    // gear_*: Maneuver Gear Classic. Files from when it was the only one hold its values, so they stay with it
    int   gear_preset     = 0;   // mods/maneuver-gear preset (mg_preset_id_t)
    mg_params_t gear_params = [] { mg_params_t p; mg_params_defaults(MG_PRESET_FLOW, &p); return p; }();
    bool  gear_markers    = true;
    bool  gear_touch_easy = true;
    bool  gear_auto       = false; // automatic hooks, with any preset
    float gear_auto_look  = MG_AUTO_LOOK;
    bool  gear_cables_pass = true; // cables pass through buildings, with any preset
    bool  gear_hooks_let_go = false; // cables end by themselves past the hook, with any preset. Older files have gear_auto_release, which is left unread
    float gear_course_best[2] = {}; // s, by hand and with automatic hooks; 0 = none yet
    float gear_dummies_best[2][MG_PRESET_COUNT] = {}; // s, the same for the training dummies, for each preset
    bool  gear_release_cue = true; // a sound and a flash for a well-timed release
    bool  gear_hit_pause = true; // a blink of slow motion on a good hit
    float gear_air_control = 1.0f;   // times the steering of any preset, free
    float gear_cable_control = 1.0f; // and hooked
    float gear_fall_brake = 0.0f; // hooks take away a share of the fall, with any preset
    float gear_cable_bounce = 0.0f; // cables stretch and spring back, with any preset
    float gear_hook_steer = 0.0f; // hooks bend momentum toward look and stick, with any preset
    int   gear_anim       = 2;    // ga_style_t: 0 off, 1 calm, 2 full
    bool  gear_fx_smoke   = true;
    bool  gear_fx_marks   = true;
    float gear_fx_camera  = 0.5f;
    float gear_fx_wind    = 0.5f;
    float gear_fx_volume  = 0.5f;
    GearSetup   maneuver;       // Maneuver Gear: its own values of all that, saved as maneuver_*
    gm_params_t maneuver_moves = [] { gm_params_t p; gm_params_defaults(&p); return p; }(); // and of its tap boost, rush and camera
    int   physics_tick_hz = 120;
    int   fa_preset       = static_cast<int>(FA_PRESET_WEIGHTY);
    bool  fa_force_original_aim = true; // free-aim Force Original Aim (bypass free-aim; L1 toggles in play)

    // FPV audio preferences
    float fpv_audio_volume = 0.65f;
    bool  fpv_audio_muted  = false;

    // High-contrast reticle appearance
    int   reticle_style             = static_cast<int>(ReticleStyle::Dot);
    float reticle_arm_size          = 10.0f;
    float reticle_gap               = 4.0f;
    float reticle_thickness         = 2.4f;
    float reticle_dot_size          = 1.6f;
    bool  reticle_outline           = true;
    float reticle_outline_thickness = 1.6f;
    float reticle_color[3]          = {0.16f, 1.00f, 0.37f};
    float reticle_opacity           = 0.95f;
    bool  shot_ready_indicator      = true;   // Shotgun / Sniper reticle cycle ring & fire-ready flash

    // Aiming Range strafe dummy & drill mode
    bool  range_dummy_enabled  = true;
    int   range_dummy_pattern  = 1;      // 0 Static, 1 Strafe ADAD, 2 Random Walk
    float range_dummy_speed    = 5.0f;   // m/s
    float range_dummy_jitter   = 0.35f;  // 0..1
    int   range_dummy_rows     = 7;      // bitmask: 1 = 10 m, 2 = 25 m, 4 = 50 m
    int   range_dummy_per_row  = 1;      // 1..3
    float range_dummy_respawn_s = 1.2f;
    bool  range_dummy_crouch   = false;
    bool  range_dummy_jump     = false;
    bool  range_dummy_hp       = true;
    int   range_dummy_seed     = 1234;
    bool  range_clear_lane     = true;
    // Aiming Range clay discs (defaults = range_discs.h kDiscDefault* constants)
    bool  range_discs_enabled        = true;
    float range_disc_speed           = 14.5f;  // m/s
    float range_disc_angle_deg       = 50.0f;
    float range_disc_gravity         = 9.81f;
    float range_disc_radius          = 0.36f;  // m (~8-9% larger default)
    float range_disc_interval_s      = 3.5f;   // per launcher (each launcher runs its own timer)
    float range_disc_interval_jitter = 1.5f;   // +/- s per throw
    float range_disc_relaunch_s      = 0.6f;
    float range_disc_angle_spread    = 6.0f;   // +/- deg
    float range_disc_speed_spread    = 1.2f;   // +/- m/s
    float range_disc_heading_spread  = 8.0f;   // +/- deg
    int   range_disc_max_in_flight   = 0;      // 0 = Auto (one per active launcher, or 32 when continuous), else 1..32
    bool  disc_continuous_launch     = false;  // Launch on schedule even while a launcher's previous disc is still active
    int   range_disc_launchers       = 2;      // 0 near, 1 far, 2 all (close+mid+far), 3 mid
    float range_disc_hp              = 75.0f;  // Disc HP (kDiscDefaultHp; own value, not the dummies' HP)
    int   drill_type           = 0;      // 0 Static Grid, 1 Smooth Track, 2 Vertical Ladder
    int   drill_difficulty     = 1;      // 0 Easy, 1 Standard, 2 Hard
    int   drill_seed           = 1337;
    int   drill_grid_alive     = 3;
    float drill_duration_s     = 30.0f;

    // Weapons (index = sb::WeaponId: 0 Auto Rifle, 1 Battle Rifle, 2 Sniper, 3 Shotgun, then mods/pilot-guns, whose numbers are fixed)
    int   weapon_selected      = static_cast<int>(pilot_weapon(PG_CAR));
    float weapon_damage[kEditableWeaponCount]   = {18.0f, 36.0f, 75.0f, 15.12f};
    bool  weapon_auto[kEditableWeaponCount]     = {true, false, false, false};
    float weapon_rpm[kEditableWeaponCount]      = {600.0f, 650.0f, 60.0f, 84.0f};
    float weapon_ads_zoom[kEditableWeaponCount] = {1.3f, 2.0f, 5.0f, 1.25f};
    float weapon_ads_time[kEditableWeaponCount] = {0.18f, 0.22f, 0.30f, 0.22f};

    // Apex Legends traversal, Pathfinder grapple, HUD / Practice Mode & Bindings
    bool  apex_hud_enabled           = true;  // movement HUD: on with the default Titanfall 2 preset
    bool  apex_practice_mode         = false;
    float apex_slowmo_scale          = 0.50f;
    bool  apex_traversal_enabled     = false;
    float apex_tr_max_rise           = 3.0f;
    float apex_tr_climb_speed        = 4.0f;
    float apex_tr_pull_sec           = 0.30f;
    float apex_tr_window_sec         = 0.15f;
    float apex_tr_boost_speed        = 10.0f;
    float apex_tr_glide_speed        = 13.0f;
    float apex_tr_launch_z           = 4.0f;
    float apex_superglide_assist_ms  = 0.0f;
    float apex_mantle_jump_horiz     = 11.5f;
    float apex_mantle_jump_up        = 9.2f;
    bool  apex_auto_mantle           = true;
    bool  apex_game_climb            = true;
    float qm_speed_scale             = 1.0f;
    bool  apex_original_values       = false; // first port's estimated values instead of game data
    bool  apex_easy_bounce           = false; // wall bounce without a climb first

    bool  grapple_enabled            = true;  // ini key grapple_switch; the older key grapple_enabled is only read
    bool  grapple_scenery_only       = false; // on: the hook passes enemies and targets
    bool  grapple_extra              = false; // Pathfinder grapple on movements that have none of their own
    int   pilot_skill                = 0;     // Titanfall 2 skill, a PilotSkill; ini key pilot_skill holds its name
    float pilot_grapple_recharge     = 0.0f;  // Titanfall 2 grapple recharge time scale: 0 = unlimited uses, 1 = as in the game
    bool  pilot_grapple_hold         = false;
    bool  grapple_custom_r5         = false; // distinguish new custom pulls from saved rope profiles
    int   grapple_preset             = static_cast<int>(GR_PRESET_APEX_PLAYGROUND);
    float grapple_max_length_m       = 21.6f;
    bool  grapple_instant_attach     = false;
    bool  grapple_hold_to_grapple    = false;
    bool  grapple_detach_lurch       = false;
    bool  grapple_visuals            = true;  // Aiming ring, range, look-angle arc (never the rope)
    float grapple_ring_thickness     = 1.0f;  // 2 = as thick as the ring once was
    float grapple_ring_size          = 1.0f;
    bool  grapple_debug_vectors      = false;
    float grapple_cooldown_scale     = 0.0f;  // 0 = no cooldown, 1 = as in the game
    float grapple_pull_accel         = 34.0f;
    float grapple_steer_accel        = 20.0f;
    float grapple_break_angle_deg    = 90.0f;
    float grapple_jump_assist_ms     = 0.0f;
    float grapple_pull_delay         = -1.0f; // below 0: the grapple preset's own
    float grapple_swing_pull         = -1.0f;

    float apex_course_best_sec       = 0.0f;
    float apex_course_best_stim_sec  = 0.0f;  // runs in which Stim was used

    ControlBindings bindings{};
};

// Settings file revision (ini key settings_rev). Rev 1 = no key. Rev 2 changed two defaults:
// sniper damage 60 -> 75 and Disc HP 50 -> 75. Loading a rev-1 ini moves a value that still equals the
// old default to the new one (it was never a player choice); anything saved by rev 2+ is kept as-is.
// Rev 3: disc size 0.30 -> 0.32 m and independent launcher timers (per-launcher interval 1.2 -> 3.5 s,
// Max discs in flight 1 -> Auto); old defaults move the same way.
// Rev 4: disc size 0.32 -> 0.33 m.
// Rev 5: shotgun damage per pellet 12 -> 16.8.
// Rev 6: disc size 0.33 -> 0.36 m (~8-9% larger default).
// Rev 7: full stick speed 210 -> 180 deg/s, gyro button mode Always On -> Toggle (ON, R1).
// Rev 8: editable ADS weapon position offset (default Y = -6.5 cm for a much lower, clearer sight picture).
// Rev 9: revert sniper bolt cadence back to 1.0 s (60 RPM).
// Rev 10: hip-fire spread toggle (default OFF for single-shot weapons; Pump Shotgun keeps pellet cone).
// Rev 11: trackpad aim default sensitivity 120 -> 100 deg/pad.
// Rev 12: default reticle Crosshair+Dot -> Dot; shotgun +20% RPM (70 -> 84) and -10% damage (16.8 -> 15.12/pellet).
// Rev 13: default reticle Center Dot Size 2.5 -> 1.6 px; Firing Range Clear Lane default OFF -> ON.
// Rev 14: Apex Legends traversal, Pathfinder grapple, practice mode, HUD toggles & ControlBindings.
// Rev 15: Movement Feedback default OFF -> ON.
constexpr int kSandboxSettingsRevision = 15;

// Serialize/deserialize to/from plain-text INI string or file path.
std::string serialize_sandbox_settings_ini(const SandboxSettings& s);
bool        deserialize_sandbox_settings_ini(const std::string& text, SandboxSettings& out);

bool save_sandbox_settings_file(const std::string& path, const SandboxSettings& s);
bool load_sandbox_settings_file(const std::string& path, SandboxSettings& out);

// Player choices that are remembered without pressing Save Settings: they are rewritten in the
// ini the moment they change, keeping every other saved value (defaults on a fresh install).
struct PlayerQuickPrefs {
    bool fullscreen       = true;
    int  wa_gyro_mode     = static_cast<int>(kSandboxDefaultGyroMode); // wa_gyro_mode_t: Off / Always On / While Aiming
    bool wa_flick_enabled = false;
    bool phone_gyro       = false;
};
bool save_player_quick_prefs(const std::string& path, const PlayerQuickPrefs& p);

} // namespace sb
