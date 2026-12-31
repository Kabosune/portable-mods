#pragma once

#include "advanced_trainer.h"
#include "aim_drills.h"
#include "bolt_rig.h"
#include "apex_course.h"
#include "apex_traversal.h"
#include "control_helpers.h"
#include "duel_arena.h"
#include "fpv_bridge.h"
#include "free_aim.h"
#include "grapple_physics.h"
#include "gym_map.h"
#include "input_manager.h"
#include "math_types.h"
#include "parkour_mode.h"
#include "parkour_view.h"
#include "physics_world.h"
#include "pogo_mode.h"
#include "qm_physics.h"
#include "qm_stick.h"
#include "range_discs.h"
#include "range_dummy.h"
#include "renderer.h"
#include "gear_hints.h"
#include "gear_mode.h"
#include "rope_mode.h"
#include "web_mode.h"
#include "wall_ride_mode.h"
#include "sandbox_settings.h"
#include "touch_input_adapter.h"
#include "movement_audio.h"
#include "movement_feedback.h"
#include "movement_lesson.h"
#include "weapon_audio.h"
#include "weapons.h"
#include "pilot_gun_rig.h"
#include "aim_assist_rig.h"
#include "nade_rig.h"
#include "weighty_aim.h"

#include <SDL3/SDL.h>
#include <cstdio>
#include <array>
#include <string>
#include <vector>

namespace sb {

struct SandboxApp {
    // World & engine subsystems
    GymMap            gym;
    PhysicsWorld      physics;
    InputManager      input;
    TouchInputAdapter touch;
    Renderer          renderer;
    FpvBridge         fpv;
    WeaponAudioSynth  weapon_audio;
    SDL_AudioStream*  weapon_audio_stream = nullptr; // Carries weapon, rope and movement sounds
    MovementSounds    movement;
    void              set_movement_muted(bool muted);    // Includes the Rope Swing and Maneuver Gear sounds

    // Mode & UI state
    bool       fpv_mode                 = false;
    FpvCamView fpv_cam_view             = FpvCamView::Fpv;
    bool       ui_open                  = false;
    bool       show_hud                 = true;
    bool       ascii_mode               = false; // "ASCII mode :3" post-process (easter egg)
    bool       ascii_edges              = false; // ASCII mode: Sobel edge strokes
    bool       fullscreen               = false;
    bool       controller_bypasses_menu = true;
    bool       controller_ui_focus      = false; // Select/View: controller drives ImGui UI instead of gameplay
    bool       ads_toggle_mode          = false;
    bool       ads_toggled_on           = false;
#if defined(__ANDROID__)
    bool       touch_controls_enabled   = true;
    bool       mobile_ui_mode           = true;
    bool       hud_expanded             = false; // Compact HUD by default on Android/touch; 1-tap HUD pill expands
#else
    bool       touch_controls_enabled   = false;
    bool       mobile_ui_mode           = false;
    bool       hud_expanded             = true;  // Corner HUD panels on desktop; H key collapses/expands
#endif
    bool       imgui_touch_detected     = false; // Auto-detected via touchscreen input on menus (desktop/web/Android)
    float      ui_layout_scale          = 1.0f;
    TeleportId last_teleport            = TeleportId::HubSpawn;
    int        active_ui_tab            = 0;     // Currently selected Tuning Panel tab
    int        requested_ui_tab         = -1; // -1 = none, 0=Sandbox, 1=Quake Move, 2=Weighty Aim, 3=Free-Aim, 4=FPV, 5=Trainer, 6=Pogo Action, 7=Apex & Grapple, 8=Rope Swing, 9=Parkour, 10=Maneuver Gear, 11=Web Swing, 12=Wall Ride, 20=Titanfall 2
    int        linked_ui_tab            = -1; // tab a button in the menu asked for; opens on the next frame
    int        titanfall_page           = 0;  // page of the Titanfall 2 tab (TitanfallPage), the gun it shows, and its switches. Not saved
    int        titanfall_gun            = PG_R201;
    bool       titanfall_only_changed   = false;
    bool       titanfall_ask_reset      = false;
    bool       ask_reset_everything     = false; // "Reset Everything" at the top of the menu was pressed: it asks first
    bool       touch_ui_active() const { return mobile_ui_mode || touch_controls_enabled || imgui_touch_detected; }
    std::string ui_scroll_to;                 // CLI --ui-scroll-to: "gyro" / "flick" keeps that section on screen
    bool       ui_gyro_advanced_open    = false; // CLI --ui-gyro-advanced: force gyro Advanced + Diagnostics open
    bool       fullscreen_persisted     = true;  // last fullscreen choice written to the ini (F11 persistence)
    int        gyro_mode_persisted      = 0;     // last Gyro Mode written to the ini
    bool       phone_gyro_enabled       = false; // Phone Gyro Aim opt-in for the device's own gyro (touch play)
    bool       phone_gyro_persisted     = false;
    bool       flick_persisted          = false; // last Flick Stick on/off written to the ini

    // Writable storage & local settings INI persistence + high-contrast reticle config
    std::string   data_dir;
    std::string   settings_path = "sandbox_settings.ini";
    std::string   settings_status;
    ReticleConfig reticle{};

    // Camera & FOV settings (world FOV is kept strictly separate from viewmodel FOV)
    float base_world_fovy_deg = 75.0f; // Vertical FOV (~107 deg horizontal at 16:9)
    float current_world_fovy  = 75.0f;
    float viewmodel_fovy_deg  = 54.0f;
    // Editable ADS viewmodel position offset (meters: [0]=Right/Left, [1]=Up/Down, [2]=Forward/Back)
    float ads_vm_offset[3]    = {kDefaultAdsVmOffsetX, kDefaultAdsVmOffsetY, kDefaultAdsVmOffsetZ};
    float cam_yaw_rad         = 0.0f;  // qm_physics convention: 0 = +Y, +CCW
    float cam_pitch_rad       = 0.0f;  // +up, clamped to [-89, +89] deg

    // Player physical state (Z-up meters)
    CharacterMoveResult  player_char{};
    float                smoothed_eye_h = PhysicsWorld::kStandEyeHeight;
    float                player_height_m = PlayerBody::kDefaultHeight; // First-person modes; Pogo, Rope Swing and Maneuver Gear keep their own body
    void                 sync_player_body(); // Applies it as soon as there is headroom
    WeaponFireController weapon_fire{};
    // Weapons: per-weapon stats (editable), selection, host-owned ADS, camera recoil & spread
    struct WeaponTable {
        WeaponStats w[kWeaponCount];
        WeaponTable() { for (int i = 0; i < kWeaponCount; ++i) w[i] = weapon_defaults(static_cast<WeaponId>(i)); }
        WeaponStats&       operator[](int i)       { return w[i]; }
        const WeaponStats& operator[](int i) const { return w[i]; }
    }                    weapons;
    PilotGunRig          pilot;                      // live state of the mods/pilot-guns weapons
    AimAssistRig         assist;                     // aim assist: settings and live state
    SmartLockRig         smart;                      // the Smart Pistol's locks
    Tuning               tuning;                     // every number the player changed; use set_tune, not this, to change one
    WeaponId             current_weapon     = pilot_weapon(PG_CAR);
    bool                 hip_fire_spread    = false; // OFF by default: single-shot weapons fire dead-center from hip
    float                pilot_gun_roll        = 0.5f; // share of the mods/pilot-guns recoil roll shown on the view: 1 = as in the game, 0 = level
    bool                 weapon_recoil_enabled = true; // ON by default: suppresses firing recoil kickback for all guns when OFF
    HostAds              host_ads{};
    bool                 force_ads_hold     = false; // CLI --ads-hold (scripted ADS captures)
    float                ads_amount         = 0.0f;  // host ADS 0..1 (drives FOV, viewmodel, scope, ADS sens)
    float                recoil_debt_deg    = 0.0f;  // camera pitch kick still to recover
    RangeRng             spread_rng{0xC0FFEEu};
    bool                 prev_gp_dpad_up = false;
    bool                 prev_gp_dpad_right = false;
    bool                 prev_gp_dpad_left  = false;
    float                recoil_kick        = 0.0f;
    float                recoil_vel         = 0.0f;
    float                recoil_roll_deg    = 0.0f;
    float                muzzle_flash_timer = 0.0f;
    float                muzzle_flash_angle = 0.0f;
    uint32_t             shot_visual_seq    = 0u;
    float                hit_marker_timer   = 0.0f;
    bool                 hit_marker_was_target = false;
    std::string          last_hit_text;
    float                last_hit_timer     = 0.0f;
    AimStats             aim_stats{};

    // Fixed-timestep physics clock, menu router & edge-input latch
    int             physics_tick_hz  = 120;
    double          sim_accumulator  = 0.0;
    double          sim_time_sec     = 0.0;
    float           fps_smoothed     = 60.0f;
    InputEdgeLatch          edge_latch{};
    MenuInputRouter         menu_router{};
    ControllerUiFocusRouter ui_focus_router{};

    // 1. quake-movement state
    qm_preset_id_t qm_preset      = kSandboxDefaultQmPreset;
    qm_params_t    qm_params{};
    bool           controller_lurch = false; // A flick of the controller's move stick lurches like a fresh key press
    qm_stick_press_t move_stick_press{};
    bool           slide_boost_classic = false; // Each game's own cooldown; off = every fresh slide boosts
    qm_state_t     qm_state{};
    float          qm_speed_scale = 1.0f; // saved

    // 1b. Grapple, Apex Traversal & Apex Course state
    bool                grapple_enabled = true;                     // the player's Grapple switch; see grapple_active()
    bool                grapple_scenery_only = false;               // on: the hook passes enemies and targets
    bool                grapple_extra   = false;                    // Pathfinder grapple on movements that have none of their own
    gr_preset_id_t      gr_preset       = GR_PRESET_APEX_PLAYGROUND;
    gr_params_t         gr_params{};                                // Pathfinder grapple
    gr_params_t         pilot_gr_params = pilot_grapple_defaults(); // used instead of gr_params by the Titanfall 2 preset
    gr_state_t          gr_state{};
    PilotSkill          pilot_skill = PilotSkill::Grapple;          // Titanfall 2 movement only; see set_pilot_skill()
    StimSettings        stim_cfg{};
    qm_stim_state_t     stim{};
    bool                apex_original_values = false; // Apex option: first port's estimated values instead of game data
    bool                apex_easy_bounce     = false; // Apex option: wall bounce off any wall in reach, without a climb first
    bool                apex_game_climb = true;       // Apex option: the game's climb, mantle and superglide rules
    ApexTraversalConfig apex_traversal_cfg{};
    ApexTraversal       apex_traversal{};
    ApexTraversalConfig pilot_mantle_cfg = pilot_mantle_defaults(); // used instead of apex_traversal_cfg by the Titanfall 2 preset
    float               pilot_camera_tilt = 1.0f;                   // 0 = level camera, 1 = full lean
    float               pilot_slide_tilt  = 1.0f;                   // slide share of the lean, on top of pilot_camera_tilt
    bool                pilot_original_values = false;              // Titanfall 2 option: our first port's movement instead of the game's
    bool                pilot_mantle_exact = false;                 // Near a wall top: the game's rule (off = wall run unless facing the wall)
    float               wall_run_look_back_speed = 1.0f;            // With it: share of the speed while looking straight back, 0.1 .. 1
    bool                slide_any_direction = false;                // Titanfall 2 and Apex: crouch while running slides backwards and sideways too
    bool                wall_run_free_look = false;                 // Look anywhere during a wall run without slowing down
    TraversalStepResult last_traversal_result{};
    ApexCourse          apex_course{};

    // Apex Movement HUD, Practice Mode, Slow-Mo & Rebinding state
    bool  show_apex_hud              = false;
    bool  movement_feedback          = true;
    MovementFeedback move_result{};
    bool  apex_practice_mode         = false;
    bool  slowmo_active              = false;
    float slowmo_scale               = 0.5f; // 0.25f, 0.5f, 0.75f, 1.0f
    bool  show_grapple_visuals       = true;  // aiming ring, range and look-angle arc; the rope always shows
    float grapple_ring_thickness     = 1.0f;  // the look of that ring only, never what the hook catches
    float grapple_ring_size          = 1.0f;
    bool  crouch_release             = false; // stand up after the next physics step (see step_frame_impl)
    bool  show_grapple_debug_vectors = false;
    int   rebind_action_id           = -1;   // -1 = idle; >=0 = waiting for next keydown in Bindings UI

    // Apex Technique Detection & Timing Feedback telemetry
    struct TechniqueToast {
        std::string label;
        std::string detail;
        float       time_left  = 0.0f;
        float       max_time   = 2.2f;
        uint32_t    color_rgba = 0xFFFFFFFFu;
    };
    enum class TimingGradeKind : int {
        Neutral = 0,
        Perfect,
        Good,
        Early,
        Late,
        Warn,
    };
    struct TimingToast {
        std::string     text;
        float           delta_ms  = 0.0f;
        TimingGradeKind grade     = TimingGradeKind::Neutral;
        float           time_left = 0.0f;
        float           max_time  = 2.2f;
    };
    struct TimingLogEntry {
        std::string     label;
        float           delta_ms = 0.0f;
        TimingGradeKind grade    = TimingGradeKind::Neutral;
    };
    float                       horiz_accel_mps2          = 0.0f;
    float                       prev_horiz_speed          = 0.0f;
    bool                        last_on_ground            = true;
    float                       air_since_land_sec        = 0.0f;
    float                       time_since_jump_press_air = -1.0f;
    bool                        was_airborne_for_bhop     = false;
    bool                        prev_tr_climbing          = false;
    bool                        prev_tr_mantling          = false;
    std::vector<TechniqueToast> technique_toasts;
    TimingToast                 timing_toast{};
    std::vector<TimingLogEntry> timing_log;
    std::vector<OrientedBeam>   grapple_beams;

    // Pogo Action: third-person pogo-bounce platformer mode (mods/pogo-action)
    PogoMode pogo;

    // Parkour: Titanfall 2 movement on generated courses (mods/parkour-gen, parkour_app.cpp)
    ParkourMode parkour;
    ParkourView parkour_view;
    struct PlayerMovement {
        qm_preset_id_t      preset = kSandboxDefaultQmPreset;
        qm_params_t         params{};
        float               speed_scale     = 1.0f;
        bool                grapple_enabled = true;
        bool                grapple_extra   = false;
        gr_params_t         pilot_grapple{};
        ApexTraversalConfig pilot_mantle{};
        ApexTraversalConfig apex_traversal{};
        bool                practice     = false;
        bool                slowmo       = false;
        bool                original_aim = true;
    };
    PlayerMovement parkour_saved;                  // the player's own movement while parkour runs
    Vec3  parkour_return_feet{};
    float parkour_return_look[2] = {0.0f, 0.0f};
    bool  parkour_wait_release   = false;          // ignore jump until it is let go
    bool  parkour_menu_was_open  = false;
    bool  parkour_pad_back = false, parkour_pad_retry = false, parkour_pad_new = false;

    // Movement lessons: ghosts and demos on the real movement, and tries at the same place (lesson_app.cpp)
    LessonMode      lesson;
    MeshData        lesson_ghosts;
    gr_state_t      lesson_grapple{};             // the player's rope and Stim before the lesson
    qm_stim_state_t lesson_stim{};
    bool            lesson_menu_was_open = false;
    bool course_active() const { return parkour.active || lesson.active; } // modes with a movement and rules of their own, and no weapons

    // Wall Ride: first-person wall riding on its own practice walls (mods/wall-ride)
    WallRideMode wallride;
    bool         wallride_hop_held = false;

    // Rope Swing: third-person line swinging mode (mods/rope-swing)
    RopeMode rope;
    WebMode web;
    bool swinging() const { return rope.active || web.active; }
    void toggle_web_mode();
    void sync_swing_player();
    MeshData rope_character_; // Rebuilt per frame; kept for its memory

    // Maneuver Gear: third-person two-hook flying mode (mods/maneuver-gear). and Maneuver Gear Classic
    GearMode gear;
    MeshData gear_character_;
    bool     prev_gp_dpad_down = false;
    bool     gear_left_crouch  = false; // B or R3 is still down from Maneuver Gear: no crouch until it is let go

    // 2. weighty-aim state
    wa_player_t wa_player{};
    bool        wa_force_original_aim  = false;
    int         wa_gyro_button         = 0;     // sb::GyroButton binding for gyro_cfg.button_mode
    bool        gyro_calib_prompted    = false; // first-play gyro calibration prompt already answered
    float       full_stick_deg_per_sec = 180.0f;
    float       mouse_sens_deg_per_px  = 0.06f; // degrees per mouse count (Mouse section)
    float       mouse_dpi              = 800.0f;
    bool        mouse_invert_y         = false;
    bool        ui_scroll_mouse_once   = false; // "Mouse settings" shortcut scrolls the Sandbox tab once
    float       last_look_stick_mag    = 0.0f;
    float       last_raw_stick[2]      = {0.0f, 0.0f};
    float       last_wa_stick_out[2]   = {0.0f, 0.0f};
    float       last_gyro_out_deg[2]   = {0.0f, 0.0f};
    float       last_flick_yaw_deg     = 0.0f;  // Flick Stick yaw delta applied this frame (+ = right)
    bool        demo_stick_active      = false;
    float       demo_stick[2]          = {0.0f, 0.0f};

    // 3. free-aim state
    fa_profile_bank_t fa_bank{};
    fa_state_t        fa_state{};
    fa_output_t       fa_out{};
    bool              fa_force_original_aim = true;  // Default ON (saved); L1 toggles it in play
    fa_toggle_button_t fa_toggle_btn{};               // L1 rising-edge tracker
    float             fa_toggle_toast_timer = 0.0f;   // HUD toast after an L1 toggle (s)
    float             gyro_toggle_toast_timer = 0.0f; // Gyro ON/OFF notice after a Toggle-mode flip (s)
    int               gyro_toggle_toast_prev  = -1;   // last seen toggle state (-1 = not in Toggle mode)

    // Controller trackpad aim (mods/trackpad-aim; live cfg in input.trackpad().cfg)
    bool              trackpad_accel_on     = true;
    float             trackpad_accel_amount = TPA_ACCEL_RECOMMENDED;
    float             last_trackpad_deg[2]  = {0.0f, 0.0f};
    bool              fa_debug_ellipse      = false;
    bool              fa_scripted_look      = false;
    bool              fa_csv_logging        = false;
    std::FILE*        fa_csv_file           = nullptr;
    std::string       fa_csv_path;

    // Hitscan tracers
    std::vector<TracerBeam> tracers;
    BoltRig                 bolts; // shots of mods/pilot-guns still in the air
    BlastRig                blasts;                      // explosions and what they do (sandbox_blasts.cpp)
    NadeRig                 nades;                       // grenades (sandbox_nades.cpp)
    SmartLockRig            archer;                      // the Archer's lock on an armoured target
    bool                    nade_key_pressed = false;    // latched by the throw key until the next frame
    int                     nade_key_step    = 0;        // the same for the key that changes the grenade
    bool                    prev_pad_throw   = false;
    int                     blast_mode_seen  = -1;       // what was being played last frame
    std::vector<RenderPuff> blast_puffs;
    float nade_drop_shown = 0.0f;                        // the gun moves out of the way of the throwing arm
    bool  sniper_assist = false;                         // stick aim assist with the weapons that have none in the game
    bool  weapon_assist_off() const { return !sniper_assist && weapon_no_stick_assist(weapon()); }
    std::vector<Victim> victims() const;                 // everyone a blast can reach
    void  explode(Vec3 at, const prj_blast& b, const BlastSource& src, Vec3 color);
    void  add_bolt_beams(std::vector<OrientedBeam>& out) const;
    void  add_blast_visuals(Vec3 eye, std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams, std::vector<RenderPuff>& puffs) const;
    void  throw_nade(float fuse_left, float fly_sec);
    int   shot_mode() const;                             // 0 range, 1 drill, 2 duel, 3 trainer
    bool  unlimited_ammo = false;                        // the player's switch: set_unlimited_ammo changes it
    bool  ammo_unlimited() const { return unlimited_ammo && shot_mode() == 0; } // drills, trainer and duel keep their limits, or their best scores would be worth nothing
    void  set_unlimited_ammo(bool on);
    bool  nades_usable() const;                          // a grenade can be thrown here and now
    bool  nade_key(int scancode, bool back);             // a key went down: true if it threw or changed the grenade
    bool  drill_key(int scancode);                       // the same for the key that starts or restarts a drill
    void  select_nade(int kind);
    int   set_off_satchels();                            // returns how many there are
    void  clear_blasts();                                // everything that burns, flies or pushes is gone
    struct FadingBeam { OrientedBeam beam; float left_sec, total_sec; };
    std::vector<FadingBeam> shot_beams;

    // Aiming Range: human-proportioned strafe dummy + timed drill mode (both stepped on a fixed sim clock)
    enum class RangeBot : int { Off = 0, DummyHead, DummyBody, Drill, Discs };
    DummySquad             dummies;                     // strafe dummies spread across the 10/25/50 m rows
    bool                   range_clear_lane    = true;  // hide the moving box targets in front of / level with the farthest dummy row
    DiscThrower            discs;                       // clay discs on gravity arcs, high above the dummy lanes
    std::vector<RenderDisc> range_disc_items;
    int                    range_bot_shot_limit = -1;   // --range-bot-shots N: scripted bot stops after N shots (-1 = no limit)
    int                    range_bot_shots      = 0;    // shots fired while the range bot drives the trigger
    BoltCycleTracker       bolt{};                      // sniper bolt cycle over the fire interval + ready cue
    int                    last_hit_dummy      = -1;
    float                  last_dummy_ttk_s    = 0.0f;
    DrillSession           drill;
    DrillConfig            drill_cfg{};
    int                    drill_best[static_cast<int>(DrillType::Count)][static_cast<int>(DrillDifficulty::Count)] = {};
    std::string            drill_csv_path      = "aim_drills.csv";
    std::string            drill_status;
    bool                   drill_summary_open  = false;
    RangeBot               range_bot           = RangeBot::Off; // scripted aim for smoke captures (--range-bot)
    float                  range_sim_accum     = 0.0f;
    double                 range_sim_time      = 0.0;
    std::vector<RenderBox> range_boxes;
    bool                   hit_marker_headshot = false;
    float                  drill_input_time[3] = {0.0f, 0.0f, 0.0f}; // kbm / gamepad / touch aim activity during a run

    // Phase 3: Advanced Aim Trainer (separate South Studio Wing + mods/aim-analytics)
    AdvancedTrainer        adv_trainer;
    AdvTrainerConfig       adv_trainer_cfg{};
    char                   adv_settings_tag[48]  = "";
    std::string            adv_history_path      = "aim_trainer_history.json";
    std::string            adv_csv_path          = "aim_trainer_runs.csv";
    bool                   adv_persist_to_disk   = true;
    bool                   adv_report_open       = false;
    bool                   adv_trends_open       = false;
    bool                   adv_bot_enabled       = false;
    bool                   adv_finish_handled    = false;

    // Phase 4: 1v1 Duel Arena vs Humanlike Bot
    struct DamageIndicator {
        Vec3  source_pos{};
        float time_left = 0.0f;
        float max_time  = 0.85f;
        float damage    = 0.0f;
        bool  headshot  = false;
    };
    DuelArena                    duel;
    DuelConfig                   duel_cfg{};
    bool                         duel_summary_open      = false;
    bool                         weapon_list_open       = false; // all weapons by group, to pick with one tap
    float                        weapon_strip_timer     = 0.0f;  // the group of the weapon just picked stays on screen this long
    float                        dpad_hold_sec          = 0.0f;  // D-pad left or right held: goes through the groups
    bool                         duel_finish_handled    = false;
    bool                         duel_player_bot        = false; // CLI --duel-player-bot for automated captures
    float                        duel_damage_flash      = 0.0f;  // 0..1 screen crimson flash intensity
    std::vector<DamageIndicator> duel_damage_indicators;
    aa_recommendation_t          duel_tips[AA_MAX_RECOMMENDATIONS]{};
    int                          duel_tip_count         = 0;
    std::string                  duel_status;

    bool init(const std::string& fpv_data_dir);
    bool init_headless();
    void init_gl();
    void shutdown();

    void teleport(TeleportId id);
    void reset_player();
    void reset_aim_stats();
    void reset_dummy();
    void select_weapon(WeaponId id);
    void pick_weapon(WeaponId id); // the same, and shows its group for a moment
    // mods/pilot-guns: true while one of its guns is out in the normal first-person mode
    bool pilot_gun_out() const { return weapon().gun >= 0 && !fpv_mode && !pogo.active && !swinging() && !gear.active && !wallride.active && !course_active(); }
    const pg_state& pilot_state() const { return pilot.st[std::max(0, weapon().gun)]; }
    // The free-aim reticle plus the part of the recoil that turns the gun: {yaw right, pitch up} degrees
    std::array<float, 2> aim_reticle_deg() const;
    bool smart_pistol_out() const { return pilot_gun_out() && weapon().gun == PG_SMART_PISTOL; }
    std::vector<AimTarget> aim_targets(bool armour = false) const; // everyone who can be aimed at now: the dummies, or the duel bot. armour: the armoured targets too
    float weapon_world_fovy(float amount) const; // vertical FOV with the weapon in hand, 0 = hip .. 1 = aimed
    const WeaponStats& weapon() const { return weapons[static_cast<int>(current_weapon)]; }
    // Effective ADS zoom / time for the current weapon (auto rifle follows the free-aim profile)
    float weapon_ads_zoom() const;
    float weapon_ads_time() const;
    // Live focal-length zoom sensitivity scale k = tan(current_fovy/2) / tan(hip_fovy/2)
    float zoom_sens_scale() const { return zs_focal_scale(current_world_fovy, base_world_fovy_deg); }
    bool  scope_view_active() const { return weapon().scoped && ads_amount > 0.85f && !fpv_mode; }
    void start_drill();
    void stop_drill();
    void start_adv_trainer();
    void start_adv_auto_routine();
    void advance_adv_auto_routine();
    void stop_adv_trainer();
    void start_duel();
    void stop_duel();
    void finish_duel_match();
    void auto_fill_adv_settings_tag();
    aa_settings_snapshot_t build_adv_settings_snapshot() const;
    void update_range_lane_visibility();
    // Gyro drives aim this frame: Gyro Mode on and a controller gyro (or the opted-in phone gyro) present
    bool gyro_aim_active() const {
        return gyro_aim_allowed(static_cast<int>(wa_player.gyro_cfg.mode), input.has_controller_gyro(),
                                input.has_device_gyro(), phone_gyro_enabled);
    }
    // Clay discs run in the free Aiming Range only (not during drills, the Advanced Trainer or the Duel Arena)
    bool discs_active() const { return discs.cfg.enabled && !drill.active() && !adv_trainer.active() && !duel.active(); }
    void reset_discs();
    Vec3 eye_position() const;
    Vec3 current_shot_dir() const;
    DrillSettingsSnapshot drill_settings_snapshot() const;
    void set_fpv_launch_pad(int pad_index);
    void set_drone_spawn_at_player();
    void set_qm_preset(qm_preset_id_t preset);
    // The player's numbers (tuning.h). Safe at any moment; a movement value only reaches the player while its preset is in use
    void set_tune(TunePage page, int id, float v);
    void reset_tune(TunePage page, int id);
    void reset_tune(TunePage page);
    void apply_tuned_movement(TunePage page);
    void apply_tuning(); // all of them except movement, which set_qm_preset applies
    int  titanfall_changes() const; // how many values of the Titanfall 2 tab differ from their defaults
    void set_pilot_original_values(bool original);
    void reset_titanfall(); // everything on the Titanfall 2 tab
    void set_gr_preset(gr_preset_id_t preset);
    void enter_apex_playground(bool start_course = false);
    void enter_apex_zone(const TeleportPoint& tp); // Tuning Panel zone buttons
    bool is_in_apex_context() const;
    void enter_pilot_course(bool yard = false);
    bool pilot_preset_active() const { return qm_preset == QM_PRESET_TITANFALL2 || qm_preset == QM_PRESET_TITANFALL2_CLASSIC; }
    bool movement_feedback_active() const {
        return movement_feedback && qm_preset == QM_PRESET_TITANFALL2 && show_hud && !lesson.active &&
               !course_active() && !pogo.active && !swinging() && !gear.active && !wallride.active && !fpv_mode &&
               !ui_open && !adv_report_open && !adv_trends_open && !duel_summary_open && !weapon_list_open && !touch_editor.active;
    }
    // The Titanfall 2 preset with the chosen movement values
    qm_preset_id_t pilot_preset() const { return pilot_original_values ? QM_PRESET_TITANFALL2_CLASSIC : QM_PRESET_TITANFALL2; }
    bool apex_preset_active() const { return qm_preset == QM_PRESET_APEX_LEGENDS || qm_preset == QM_PRESET_APEX_CLASSIC; }
    // The Apex preset with the chosen movement values
    qm_preset_id_t apex_preset() const { return apex_original_values ? QM_PRESET_APEX_CLASSIC : QM_PRESET_APEX_LEGENDS; }
    // Touch: these presets use a small HUD card in the free top corner, away from the move stick
    bool movement_touch_card() const { return touch_controls_enabled && (pilot_preset_active() || apex_preset_active()); }
    // Movements with a grapple of their own: the pilot's in Titanfall 2, Pathfinder's in both Apex presets
    bool grapple_in_preset() const { return pilot_preset_active() || apex_preset_active(); }
    // Drills and the trainer keep their targets to themselves, and so do the parkour courses: a hook there would change results
    bool grapple_takes_targets() const { return !grapple_scenery_only && !course_active() && (shot_mode() == 0 || shot_mode() == 2); }
    bool grapple_active() const { return grapple_enabled && !stim_chosen() && (grapple_in_preset() || grapple_extra); }
    // Stim is a skill of the pilot. Parkour always has its own grapple rules, whatever is chosen
    bool stim_chosen() const { return pilot_skill == PilotSkill::Stim && pilot_preset_active() && !course_active(); }
    bool skill_button_active() const { return grapple_active() || stim_chosen(); } // the grapple button does something
    const char* skill_button_name() const { return pilot_skill_name(stim_chosen() ? PilotSkill::Stim : PilotSkill::Grapple); }
    void set_pilot_skill(PilotSkill skill); // puts the other skill away, whatever it is doing
    const gr_params_t& active_gr_params() const { return pilot_preset_active() ? pilot_gr_params : gr_params; }
    // The game's values, except that every grapple in the sandbox starts without a cooldown (scale 1 = the game's)
    static gr_params_t grapple_defaults(gr_preset_id_t preset) {
        gr_params_t p{};
        gr_params_defaults(preset, &p);
        p.cooldown_scale = 0.0f;
        return p;
    }
    gr_params_t movement_grapple_defaults(gr_preset_id_t preset) const {
        auto p = grapple_defaults(preset);
        if (qm_preset == QM_PRESET_APEX_LEGENDS &&
            (preset == GR_PRESET_APEX_AUTHENTIC || preset == GR_PRESET_APEX_PLAYGROUND))
            gr_params_r5(&p);
        return p;
    }
    static gr_params_t pilot_grapple_defaults() { return grapple_defaults(GR_PRESET_TITANFALL2); }
    bool detailed_slide_active() const { return pilot_preset_active() || qm_preset == QM_PRESET_APEX_LEGENDS; }
    const ApexTraversalConfig& active_traversal_cfg() const {
        return pilot_preset_active() ? pilot_mantle_cfg : apex_traversal_cfg;
    }
    CameraBasis view_basis() const; // FPS camera including the wall-run / slide lean
    float       slide_roll_deg() const; // slide part of that lean as shown
    void perform_apex_quick_reset();
    void recover_fallen_player(); // call once per frame: off the map, back to a start near where the player last stood
    Vec3 last_ground_pos{};
    void reset_apex_subsystems();
    void push_technique_toast(const char* label, const char* detail, uint32_t color_rgba);
    void push_timing_feedback(const char* text, float delta_ms, TimingGradeKind grade);
    void toggle_fpv_mode();
#if SB_WITH_POGO
    void toggle_pogo_mode();
#else
    void toggle_pogo_mode() {}
#endif
    void enter_lesson(int index);
    void leave_lesson();
    void lesson_go_to(int page);
    void leave_other_modes();
    void enter_parkour();
    void leave_parkour();
    void parkour_restart(bool new_seed);
    void parkour_play();
    void stash_player_movement();
    void restore_player_movement();
    void keep_player_movement(SandboxSettings& s) const;
    void force_parkour_movement();
    void place_player(Vec3 feet, float yaw, float pitch);
    void toggle_rope_mode();
    void toggle_wall_ride_mode();
    void wall_ride_go_to(int section);
    void toggle_gear_mode(bool classic = false); // Leaves it, or enters Maneuver Gear or the archived Classic
    void train_gear(bool start, bool classic = false, bool carts = false, bool walkers = false, bool chase = false); // The training dummies, the moving carts, the tall walkers or the chase by car in the town, or free flight again
    void open_gear(bool course, bool classic = false); // Into the mode, in the town or at the start of its obstacle course
    void toggle_csv_logging(bool enable);
    void set_audio_paused(bool paused);
    void resume_audio_on_gesture();
    void sync_persistent_storage();
    bool reload_persistent_data();
    void on_enter_background();
    void on_enter_foreground();

    // Interactive Touch Layout Editor state (position, scale, opacity, pinch-to-resize, snapshot)
    struct TouchLayoutEditorState {
        bool                 active           = false;
        TouchLayoutOverrides snapshot{};
        TouchControlSlot     selected         = TouchControlSlot::Count;
        bool                 dragging         = false;
        float                drag_off_nx      = 0.0f;
        float                drag_off_ny      = 0.0f;
        bool                 inspector_bottom = false;
        float                inspector_rect[4] = {0.0f, 0.0f, 0.0f, 0.0f}; // x0, y0, x1, y1 (window px)

        struct PinchFinger {
            bool    used = false;
            int64_t id   = 0;
            float   nx   = 0.0f;
            float   ny   = 0.0f;
        };
        PinchFinger pinch_fingers[2]{};
        bool        pinching     = false;
        float       pinch_dist0  = 0.0f;
        float       pinch_scale0 = 1.0f;
    };
    TouchLayoutEditorState touch_editor{};

    std::string autosave_saved_ini_;            // serialized settings as last written / loaded
    uint64_t    autosave_dirty_since_ms_ = 0;   // first unsaved, released change (0 = none pending)
    uint64_t    autosave_last_poll_ms_   = 0;
    bool        autosave_prev_ui_open_   = false;
    std::string autosave_ini() const;           // capture_settings() as autosave would write it

    // Local INI settings persistence
    SandboxSettings capture_settings() const;
    void            apply_settings(const SandboxSettings& s, bool apply_fullscreen = true);
    bool            save_settings();
    bool            persist_fullscreen_choice(); // rewrite only the ini's fullscreen key (F11 / checkbox)
    bool            persist_player_prefs();      // rewrite fullscreen / gyro mode / flick on-off keys
    void            persist_player_prefs_if_changed(); // write gyro mode / flick when the player changed them
    void            mark_player_prefs_persisted();     // current gyro mode / flick count as already saved
    bool            load_settings(bool apply_fullscreen = true);
    void            migrate_default_movement(); // once per player, before loading: existing saves move to Titanfall 2
    void            migrate_drill_key();        // once per player, before loading: drills and bookmarks move to J, ESDF grapple alt to B
    void            migrate_pilot_gun_roll();   // once per player, before loading: the old default recoil roll (1) becomes 0.5
    void            migrate_grapple_cooldown(); // once per player, before loading: the old default cooldown (1) becomes none
    void            reset_all_defaults();
    void            set_keyboard_layout(KeyboardLayout layout, bool notify_web = true);

    // Auto-save: every setting is written to the ini when the Tuning Panel closes and shortly
    // (debounced) after a slider / edit is released while it is open, so changes survive a refresh
    // without pressing Save Settings. Off for scripted runs (smoke tests, CLI overrides).
    bool            settings_autosave = false;
    // Web: Steam Input Desktop-layout hint (shell.html detects it; dismissal persists in settings).
    bool            steam_desktop_hint_dismissed = false;
    bool            steam_desktop_suspected      = false; // this session only, shown under Controller
    void            reset_settings_autosave();        // current values count as saved
    void            tick_settings_autosave(bool ui_item_active); // once per frame, after the UI pass
    bool            flush_settings_autosave();        // write now if anything changed (menu close / background)

    // Touch Layout Editor lifecycle
    void enter_touch_layout_editor();
    void exit_touch_layout_editor(bool save);
    void handle_touch_editor_finger_event(uint32_t sdl_type, int64_t finger_id, float nx, float ny, int win_w, int win_h);

    void step_frame(float real_dt_sec, bool window_focused);
    void step_frame(const InputFrame& scripted_in, float real_dt_sec, bool window_focused = true);
    void render(int fb_w, int fb_h, int win_w, int win_h, float ui_scale, float frame_dt);

private:
    static void SDLCALL weapon_audio_callback(void* userdata, SDL_AudioStream* stream, int additional, int total);
    void step_frame_impl(float real_dt_sec, bool window_focused, const InputFrame* scripted_in);
    void step_fps_aim(const InputFrame& in, float dt_sec, bool active_gameplay, float touch_look_dx_deg = 0.0f, float touch_look_dy_deg = 0.0f);
    void step_fps_physics(const InputFrame& in, const LatchedSubstepEdges& sub, float dt_sec);
    void step_parkour(InputFrame in, float dt, bool window_focused, bool gameplay_active, float touch_look_dx, float touch_look_dy);
    void render_parkour(Vec3& eye, Mat4& view, Mat4& proj, float aspect, unsigned framebuffer, int fb_w, int fb_h);
    void force_lesson_movement();
    void lesson_place();
    void lesson_reset_try();
    void lesson_step(const InputFrame& in, const LatchedSubstepEdges& sub, LessonRun& run);
    void record_lesson_demos();
    void step_lesson(InputFrame in, float dt, bool window_focused, bool gameplay_active, float touch_look_dx, float touch_look_dy);
    void render_lesson(Vec3& eye, Mat4& view, Mat4& proj, float aspect, unsigned framebuffer, int fb_w, int fb_h);
    void keep_lesson_settings(SandboxSettings& s) const;
    void step_movement_sounds(float dt_sec, bool audible); // After each step_fps_physics
    void step_stim(bool pressed, float dt_sec);
    bool qm_stepped_ = false; // qm_step ran in this substep, so its event flags are fresh
    void build_grapple_visuals(Vec3 eye, const CameraBasis& basis, std::vector<RenderBox>& extra_boxes, std::vector<OrientedBeam>& out_beams) const;
    void step_aim_assist(const InputFrame& in, float dt, float look, const asst_pointer pointers[ASST_DEVICE_COUNT], float flick_deg, bool blocked, bool aiming, float stick_deg[2]);
    void fire_hitscan(const pg_shot* pilot_shot = nullptr, const Vec3* at = nullptr); // at: a locked shot goes to this point
    int  step_pilot_gun(float dt, const InputFrame& in, bool active);
    void show_shot(const WeaponStats& w, bool pilot_shot); // recoil of the drawn gun, muzzle flash and sound
    Vec3 muzzle_position() const;
    // sandbox_grapple.cpp
    static int grapple_ray(const float from[3], const float dir[3], float max_dist, gr_raycast_hit_t* out, void* user);
    static int grapple_target_pose(int id, gr_target_t* out, void* user);
    void pull_grapple_target();
    // sandbox_blasts.cpp
    bool clear_line(Vec3 a, Vec3 b) const;
    void push_player(Vec3 dv);
    int  blast(Vec3 at, const prj_blast& b, const BlastSource& src);
    void shock_near(Vec3 at, const gn_type& g);
    void step_blasts(float dt);
    bool holder(int kind, int index, Vec3& feet, float& yaw) const;
    Holding hold_on(const ShotTarget& t, Vec3 at) const;
    bool carry(const Holding& h, float pos[3]) const;
    bool touch_things(const prj_sweep& s, ShotTarget& t, float& at, Vec3& normal) const;
    void land_launcher(FlyingBolt& b, Vec3 at);
    void zap_near(const FlyingBolt& b, const pg_gun& g);
    void fly_launcher(FlyingBolt& b, float dt);
    // sandbox_nades.cpp
    void step_nades(float dt, const InputFrame& in, bool active);
    void fly_nade(LiveNade& l, float dt);
    void show_nade_hit(const char* name, const DummyShotResult& r);
    void step_archer_lock(float dt, bool searching);
    // sandbox_bolts.cpp
    ShotTarget find_shot_target(Vec3 from, Vec3 dir, float max_dist, float grow) const; // grow: targets are this much larger, walls are not
    void find_body(Vec3 from, Vec3 dir, float max_dist, float grow, ShotTarget& t) const;
    ShotTarget find_bolt_target(const prj_sweep& s) const;
    void book_kill(BoltPull& pull, bool in_duel);
    bool aimed_at_armour(Vec3 dir) const;
    void hit_armour(int index, float damage, const WeaponStats& w, float flown);
    std::vector<Vec3> blast_dirs(Vec3 eye, Vec3 dir, const pg_gun& g, float spread_deg, std::vector<bool>& squarely) const;
    void fire_bolts(const pg_shot& shot, float fly_sec); // fly_sec: what is left of the frame after the shot
    void step_bolts(float dt);
    void fly_bolt(FlyingBolt& b, float dt);
    void land_bolt(const FlyingBolt& b, const ShotTarget& t);
    void count_pull(BoltPull& p);
    void sweep_up_bolts();
    Vec3 shot_dir_at(float yaw_right_deg, float pitch_up_deg) const;
    void step_range_sim(float dt, const InputFrame& in, float touch_look_dx, float touch_look_dy, bool gameplay_active);
    void rebuild_range_render_items(bool drill_was_active);
    void apply_range_bot(float dt, InputFrame& in);
    void apply_adv_bot(float dt, InputFrame& in);
    void apply_duel_player_bot(float dt, InputFrame& in);
    void finish_drill_run();
    void finish_adv_trainer_run();
};

} // namespace sb
