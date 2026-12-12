#include "pogo_mode.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>

namespace sb {

void PogoMode::set_preset(pa_preset_id_t p) {
    preset = (p >= 0 && p < PA_PRESET_COUNT) ? p : PA_PRESET_PROTOTYPE;
    pa_preset_defaults(preset, &params);
}

// PT1 encodes a base preset and the four tower overrides in native core units.
void PogoMode::export_tune(char (&code)[96]) const {
    std::snprintf(code,sizeof(code),"PT1-%d-%.3f-%.3f-%.3f-%.3f",int(preset),
                  params.gravity,params.pogo_velocity,params.dash_speed,params.air_control);
}

bool PogoMode::load_tune(const char* code) {
    int id;
    float gravity,bounce,dash,air;
    char extra;
    if (std::sscanf(code,"PT1-%1d-%f-%f-%f-%f%c",&id,&gravity,&bounce,&dash,&air,&extra)!=5 ||
        !(id>=0 && id<PA_PRESET_COUNT && gravity>=5 && gravity<=60 && bounce>=1 &&
          bounce<=60 && dash>=1 && dash<=100 && air>=0 && air<=3)) return false;
    set_preset(static_cast<pa_preset_id_t>(id));
    params.gravity = gravity;
    params.pogo_velocity = bounce;
    params.dash_speed = dash;
    params.air_control = air;
    return true;
}

// Preview a held strike through the same fixed step as gameplay.
float PogoMode::bounce_height(float speed) const {
    auto p = params;
    p.pogo_velocity = speed;
    pa_state_t sim{};
    pa_state_init(&sim,&p,0,0);
    pa_hit_t hit{};
    hit.damageable = 1;
    pa_input_t in{};
    in.dt = 1.f/std::clamp(tick_hz,30,240);
    in.held = PA_BTN_ATTACK;
    in.hits = &hit;
    in.hit_count = 1;
    float h = 0;
    for (int i=0; i<2000; ++i) {
        pa_output_t out{};
        pa_step(&p,&in,&sim,&out);
        if (out.move_vel[1]<=0) break;
        h += out.move_vel[1]*in.dt;
        in.hit_count = 0;
    }
    return h;
}

void PogoMode::note(const char* text) {
    last_event       = text;
    last_event_timer = 1.2f;
}

void PogoMode::enter(PhysicsWorld& phys, float fps_yaw_rad) {
    spar = {};
    tower.active = false;
    const CharacterMoveResult cr = phys.query_character_state();
    feet     = cr.feet_pos;
    on_floor = cr.on_ground;
    // Core camera yaw (deg) matches the sandbox FPS yaw convention; face along the view.
    const float yaw_deg = fps_yaw_rad * kRadToDeg;
    pa_state_init(&state, &params, fps_yaw_rad + kPi, yaw_deg);
    state.cam_pitch_deg = -15.0f;
    std::memset(&last_out, 0, sizeof(last_out));
    prev_held_ = latch_pressed_ = latch_released_ = 0;
    accum_          = 0.0f;
    time_scale      = 1.0f;
    pogo_total      = 0;
    hit_total       = 0;
    combo_last      = 0;
    hitstop_total   = 0;
    peak_height     = 0.0f;
    entry_floor_z   = feet.z;
    world_hit_window_ = false;
    window_open_prev_ = false;
    spawn_posts(phys);
    active = true;
    note("Pogo Action");
}

void PogoMode::spawn_posts(PhysicsWorld& phys) {
    posts.clear();
    int id = 0;
    const Vec3 base = feet;
    // Ground "enemies" in a ring (damageable, 3 hp, respawn)
    for (int i = 0; i < 6; ++i) {
        const float a = static_cast<float>(i) * (2.0f * kPi / 6.0f) + 0.3f;
        Vec3 c{base.x + std::cos(a) * 7.0f, base.y + std::sin(a) * 7.0f, base.z + 3.0f};
        const RaycastHit hit = phys.raycast_world(c, {0.0f, 0.0f, -1.0f}, 12.0f);
        const float floor_z = hit.hit ? hit.point.z : base.z;
        PogoPost p{};
        p.id     = id++;
        p.half   = {0.45f, 0.45f, 0.8f};
        p.center = {c.x, c.y, floor_z + p.half.z};
        posts.push_back(p);
    }
    // Floating "lanterns" climbing in a spiral: chain pogos upward
    for (int i = 0; i < 5; ++i) {
        const float a = static_cast<float>(i) * 0.9f - 0.6f;
        PogoPost p{};
        p.id       = id++;
        p.floating = true;
        p.half     = {0.4f, 0.4f, 0.4f};
        p.hp = p.max_hp = 99;
        p.center   = {base.x + std::cos(a) * 4.5f, base.y + std::sin(a) * 4.5f, base.z + 3.0f + 3.5f * static_cast<float>(i)};
        posts.push_back(p);
    }
}

void PogoMode::start_tower(bool timed, bool hard) {
    spar = {};
    tower.hard = hard;
    tower.active = true;
    tower.timed = timed && !hard;
    tower.started = false;
    tower.elapsed = tower.phase = 0;
    tower.gate = tower.longest = 0;
    posts.clear();
    tower.build([&](Vec3 center) {
        PogoPost p{};
        p.center = center;
        p.id = static_cast<int>(posts.size());
        p.floating = true;
        p.half = {0.7f,0.7f,0.8f};
        posts.push_back(p);
    });
    retry();
}

void PogoMode::start_spar() {
    // Share isolated camera and controls with the tower, with a separate floor.
    tower.active=true;
    tower.hard=tower.timed=tower.started=false;
    tower.gate=tower.streak=0;
    tower.elapsed=0;
    tower.shelves.clear();
    spar={};
    spar.active=true;
    PogoPost target{};
    target.center=spar.core;
    target.half={.85f,.85f,1};
    target.floating=true;
    posts.assign(1,target);
    retry();
    feet={0,-4,0};
    note("Lock on and dodge");
}

void PogoMode::retry() {
    tower.strikes=0;
    tower.ferry=tower.dashed=false;
    feet = tower.checkpoint(tower.gate);
    on_floor = true;
    tower.streak = 0;
    camera_lift = 0;
    tower.riding = -1;
    pa_state_init(&state, &params, kPi, 0);
    state.cam_pitch_deg = -19;
    last_out = {};
    latch_pressed_ = latch_released_ = 0;
    slash_timer = combo_timer_fx = pogo_fx = land_fx = model_tilt = 0;
    for (auto& p : posts) p.hit_this_window = false;
    note("Hold Jump + Attack");
}

bool PogoMode::in_reach(const PogoPost& p) const {
    float pos[3], center[3], half[3];
    pogo_to_yup(feet,pos);
    pa_attack_box(&params,&state,pos,center,half);
    const Vec3 d = p.center - pogo_to_zup(center);
    float c = std::cos(state.facing_rad), s = std::sin(state.facing_rad);
    float r = std::max(p.half.x,p.half.y);
    return std::abs(d.x*c+d.y*s)<=half[0]+r && std::abs(d.z)<=half[1]+p.half.z &&
           std::abs(d.x*s-d.y*c)<=half[2]+r;
}

void PogoMode::step(PhysicsWorld& phys, const PogoFrameInput& in, float real_dt) {
    if (!active || !(real_dt > 0.0f)) return;

    if (tower.active && !spar.active && !tower.finished()) {
        if (in.held || in.move_x || in.move_y) tower.started = true;
        if (tower.started) tower.elapsed += real_dt;
    }
    // Edges are latched per rendered frame and consumed by the next physics tick
    uint32_t pressed = 0, released = 0;
    pa_button_edges(prev_held_, in.held, &pressed, &released);
    prev_held_ = in.held;
    latch_pressed_  |= pressed;
    latch_released_ |= released;

    // Hit-stop runs on real time; the engine time scale drives the physics clock and camera
    time_scale = pa_hitstop_update(&params, &state, real_dt);
    const float scaled_dt = real_dt * time_scale;

    const float fixed_dt = 1.0f / static_cast<float>(std::clamp(tick_hz, 30, 240));
    accum_ = std::min(accum_ + scaled_dt, fixed_dt * 8.0f);
    while (accum_ >= fixed_dt) {
        physics_tick(phys, fixed_dt, in);
        accum_ -= fixed_dt;
    }

    pa_camera_input_t ci{};
    ci.dt            = scaled_dt;
    ci.move[0]       = in.move_x;
    ci.move[1]       = in.move_y;
    ci.look_stick[0] = in.look_x;
    ci.look_stick[1] = in.look_y;
    ci.mouse_px[0]   = in.mouse_dx;
    ci.mouse_px[1]   = in.mouse_dy;
    ci.sprint_held   = (in.held & PA_BTN_SPRINT) ? 1 : 0;
    pogo_to_yup(feet, ci.pos);
    auto camera_params = params;
    if (tower.active) {
        camera_params.turn_max = 0;
        camera_params.pitch_neutral_low_deg = -24;
        camera_params.pitch_neutral_high_deg = -14;
    }
    pa_camera_step(&camera_params, &ci, &state);
    if (tower.active) {
        // Look farther down the chain near the apex. Blend away on manual orbit.
        float lift = std::clamp(.6f-state.vel[1]*.045f,-.3f,1.45f);
        if (state.locked || state.manual_timer>0) lift = 0;
        camera_lift += (lift-camera_lift)*std::min(1.f,real_dt*6);
    }

    // Visual timers and target respawn (real time)
    slash_timer      = std::max(0.0f, slash_timer - real_dt);
    combo_timer_fx   = std::max(0.0f, combo_timer_fx - real_dt);
    pogo_fx          = std::max(0.0f, pogo_fx - real_dt);
    land_fx          = std::max(0.0f, land_fx - real_dt);
    {
        // Lean into the airborne strike and dashes, upright otherwise.
        float want = 0.0f;
        if (!on_floor && slash_timer > 0.0f) want = 0.45f;
        else if (state.dashing) want = 0.3f;
        model_tilt += (want - model_tilt) * std::min(1.0f, real_dt * 14.0f);
    }
    last_event_timer = std::max(0.0f, last_event_timer - real_dt);
    for (auto& p : posts) {
        p.flash = std::max(0.0f, p.flash - real_dt);
        if (p.hp <= 0) {
            p.respawn -= real_dt;
            if (p.respawn <= 0.0f) p.hp = p.max_hp;
        }
    }
    peak_height = std::max(peak_height, feet.z - entry_floor_z);
}

void PogoMode::physics_tick(PhysicsWorld& phys, float dt, const PogoFrameInput& in) {
    if (tower.active && tower.finished()) return;
    if (spar.active) {
        if (spar.over()) return;
        spar.tick(feet,state.dashing,dt);
        posts.front().center=spar.core;
        if (spar.over()) return;
    }
    // In the tower a held attack renews on descent, including on touch.
    if (tower.active && !on_floor && state.vel[1] <= 0 && (in.held & PA_BTN_ATTACK))
        state.attack_timer = dt*2;
    // 1. Hitbox contacts while the normal-attack window is open (body_entered: once per body per window)
    pa_hit_t hits[16];
    int      hit_count = 0;
    const bool window_open = state.attack_timer > 0.0f;
    if (!window_open) {
        world_hit_window_ = false;
        for (auto& p : posts) p.hit_this_window = false;
    } else {
        for (auto& p : posts) {
            if (p.hp <= 0 || p.hit_this_window || hit_count >= 15) continue;
            if (spar.active && (spar.flash>0 || (!on_floor && state.vel[1]>0))) continue;
            if (tower.active && tower.hard) {
                Vec3 d=p.center-feet;
                if (on_floor || state.vel[1]>0 || p.id!=tower.gate*6+tower.strikes ||
                    (tower.strikes>=3 && !tower.ferry) || tower.strikes>=6 ||
                    d.x*d.x+d.y*d.y>4.f) continue;
            }
            if (in_reach(p)) {
                p.hit_this_window = true;
                pa_hit_t h{};
                h.damageable = 1;
                hits[hit_count++] = h;
                if (!p.floating) {
                    p.hp -= 1;
                    if (p.hp <= 0) p.respawn = 3.0f;
                }
                p.flash = 0.12f;
                hit_total++;
            }
        }
        // Static world (floor below or wall ahead inside the box) counts as one body
        if (!tower.active && !world_hit_window_) {
            float feet_y[3], c_y[3], half[3];
            pogo_to_yup(feet, feet_y);
            pa_attack_box(&params, &state, feet_y, c_y, half);
            const float f = state.facing_rad;
            const Vec3 az{std::sin(f), -std::cos(f), 0.0f};
            const float below = half[1] - params.attack_box_offset[1];
            const RaycastHit down  = phys.raycast_world(feet + Vec3{0, 0, 0.1f}, {0.0f, 0.0f, -1.0f}, below + 0.1f);
            const RaycastHit ahead = phys.raycast_world(feet + Vec3{0, 0, 0.9f}, az, params.attack_box_offset[2] + half[2]);
            if (down.hit || ahead.hit) {
                world_hit_window_ = true;
                hits[hit_count++] = pa_hit_t{0, 0};
            }
        }
    }
    window_open_prev_ = window_open;

    // 2. Lock-on candidates: live posts
    pa_target_t targets[32];
    int target_count = 0;
    for (const auto& p : posts) {
        if (p.hp <= 0 || target_count >= 32) continue;
        targets[target_count].id = p.id;
        pogo_to_yup(p.center - Vec3{0.0f, 0.0f, p.half.z}, targets[target_count].pos);
        target_count++;
    }

    // 3. Core step
    pa_input_t pin{};
    pin.dt       = dt;
    pin.move[0]  = in.move_x;
    pin.move[1]  = in.move_y;
    pin.held     = in.held;
    pin.pressed  = latch_pressed_;
    pin.released = latch_released_;
    latch_pressed_ = latch_released_ = 0;
    pin.on_floor = on_floor ? 1 : 0;
    pogo_to_yup(feet, pin.pos);
    pin.hits         = hit_count > 0 ? hits : nullptr;
    pin.hit_count    = hit_count;
    pin.targets      = targets;
    pin.target_count = target_count;
    pa_step(&params, &pin, &state, &last_out);

    if (tower.active && tower.hard) {
        if ((last_out.events & PA_EV_DASH) && tower.strikes==6) tower.dashed=true;
        if (last_out.events & PA_EV_POGO) ++tower.strikes;
    }

    // 4. Host move-and-slide (Jolt CharacterVirtual), then write the slid velocity back
    const Vec3 v = pogo_to_zup(last_out.move_vel);
    CharacterMoveResult res{};
    if (spar.active) {
        if (last_out.events & PA_EV_HIT_CONFIRM)
            spar.strike(last_out.events & PA_EV_POGO ? 3 : 1);
        else if ((last_out.events & PA_EV_COMBO_STEP) && in_reach(posts.front())) {
            spar.strike(last_out.combo_step==3 ? 3 : 1);
        }
        res.velocity=v;
        res.feet_pos=feet+v*dt;
        Spar::contain(res.feet_pos);
        res.on_ground=res.feet_pos.z<=0;
        if (res.on_ground) res.feet_pos.z=res.velocity.z=0;
    } else if (tower.active) {
        res.feet_pos = feet;
        res.velocity = v;
        int prior = tower.gate;
        tower.move(res.feet_pos,res.velocity,res.on_ground,dt);
        if (tower.gate != prior) note("Beacon saved");
        if (tower.hard && tower.strikes && tower.riding==tower.gate*2) {
            // Returning to the departure pad starts a fresh flight.
            tower.strikes=0;
            tower.ferry=tower.dashed=false;
        }
        float cutoff=tower.checkpoint(tower.gate).z-5;
        if (tower.hard && tower.strikes) cutoff+=3*tower.strikes+(tower.ferry ? 3 : 0);
        if (res.feet_pos.z < cutoff) {
            retry();
            return;
        }
    } else res = phys.step_character(v, dt, false, last_out.move_vel[1] > 0.0f);
    feet     = res.feet_pos;
    if (res.on_ground && !on_floor) land_fx = 0.2f;
    on_floor = res.on_ground;
    float slid[3];
    pogo_to_yup(res.velocity, slid);
    pa_apply_move_result(&state, &last_out, slid);

    // 5. Events -> visuals / telemetry
    const uint32_t ev = last_out.events;
    if (ev & PA_EV_POGO) {
        if (tower.active) {
            tower.burst = feet;
            ++tower.streak;
            tower.longest = std::max(tower.longest,tower.streak);
        }
        pogo_total += last_out.pogo_count;
        pogo_fx = 0.4f;
        note(last_out.pogo_count > 1 ? "POGO x2" : "POGO");
    }
    if (ev & PA_EV_HITSTOP) hitstop_total += last_out.hitstop_requests;
    if (ev & PA_EV_ATTACK) slash_timer = params.attack_window + 0.08f;
    if (ev & PA_EV_COMBO_STEP) {
        combo_last     = last_out.combo_step;
        combo_timer_fx = 0.25f;
        static const char* kCombo[] = {"", "COMBO 1", "COMBO 2", "COMBO 3"};
        note(kCombo[std::clamp(combo_last, 0, 3)]);
    }
    if (ev & PA_EV_DASH) note("DASH");
    if (ev & PA_EV_SPRINT_BURST) note("SPRINT BURST");
    if (ev & PA_EV_AIR_STALL) note("AIR STALL");
    if (ev & PA_EV_LOCK_ON) note("LOCK ON");
    if (ev & PA_EV_LOCK_OFF) note("LOCK OFF");
}

ActorPose PogoMode::actor_pose() const {
    ActorPose a{};
    a.visible = active && use_model;
    a.feet    = feet;
    a.yaw_rad = state.facing_rad + kPi;
    a.pitch_rad = model_tilt;
    // Squash on landing, stretch on a pogo bounce (volume roughly kept).
    const float squash = land_fx > 0.0f ? 0.16f * std::sin(kPi * land_fx / 0.2f) : 0.0f;
    const float stretch = pogo_fx > 0.0f ? 0.1f * (pogo_fx / 0.4f) : 0.0f;
    const float sz = 1.0f - squash + stretch;
    const float sxy = 1.0f / std::sqrt(std::max(0.5f, sz));
    a.scale = {sxy, sxy, sz};
    a.emissive = pogo_fx > 0.0f ? 0.35f * (pogo_fx / 0.4f) : (state.dashing ? 0.15f : 0.0f);
    return a;
}

void PogoMode::append_render_boxes(std::vector<RenderBox>& out) const {
    if (!active) return;
    const float f = state.facing_rad;
    const Vec3 fwd{std::sin(f), -std::cos(f), 0.0f};
    const float yaw = f + kPi; // RenderBox yaw: local +Y rotated CCW around +Z

    const Vec3 ink{.075f,.065f,.16f}, jade{.17f,1,.88f}, gold{1,.64f,.16f};
    auto box = [&](Vec3 pos, Vec3 size, Vec3 color, float light=0, float angle=0) {
        out.push_back({pos,size,angle,color,light});
    };
    if (spar.active) {
        Vec3 hot{1,.18f,.09f}, cold{.22f,.55f,1};
        box(feet,{150,150,150},{.13f,.04f,.07f});
        box({0,0,-.4f},{11,11,.4f},{.17f,.11f,.14f});
        for (int i=-10;i<=10;i+=2) {
            float v=float(i);
            for (int side : {-1,1}) {
                box({v,side*10.6f,.5f},{.12f,.12f,.5f},hot,1);
                box({side*10.6f,v,.5f},{.12f,.12f,.5f},hot,1);
            }
            box({0,v,.01f},{10,.016f,.01f},{.4f,.2f,.21f});
            box({v,0,.01f},{.016f,10,.01f},{.4f,.2f,.21f});
        }
        auto ring=[&](Vec3 center,float r,Vec3 color) {
            for (int i=0;i<48;++i) {
                float a=i*kPi/24;
                box({center.x+r*std::cos(a),center.y+r*std::sin(a),.06f},
                    {.055f,r*.066f,.025f},color,1,a);
            }
        };
        ring(feet,.52f,spar.grace>0 ? hot : jade);
        if (spar.phase==Spar::Aim) {
            auto d=spar.direction;
            box(spar.core+d*5-Vec3{0,0,.92f},{5,1.55f,.02f},hot,.7f,std::atan2(d.y,d.x));
        }
        if (spar.phase==Spar::Charge || spar.phase==Spar::Pulse) {
            ring(spar.core,6,hot);
            ring(spar.core,spar.phase==Spar::Pulse ? 5.7f : 6*(1-spar.left/.85f),gold);
        }
        if (spar.shell) {
            Vec3 color=spar.flash>0 ? Vec3{1,1,1} : spar.phase==Spar::Recover ? jade :
                       spar.phase==Spar::Orbit ? cold : hot;
            box(spar.core,{.52f,.52f,.52f},color,1,spar.spin);
            for (int i=0;i<4;++i) {
                float a=i*kPi/2+spar.spin;
                Vec3 offset{std::cos(a),std::sin(a),0};
                box(spar.core+offset*(.8f+spar.flash*3),{.14f,.35f,.55f},ink,0,a);
                box(spar.core+offset*(.96f+spar.flash*3),{.04f,.33f,.11f},color,1,a);
            }
            if (state.locked) ring(spar.core,1.15f,gold);
        }
    } else if (tower.active) {
        // Inward-visible sky shell, distant tiled spires and lit clerestories.
        box(feet,{180,180,180},ink);
        for (int i=-3; i<(tower.hard ? 39 : 15); ++i) {
            float y = i*8.f;
            if (std::abs(y-feet.y)>58) continue;
            for (int side : {-1,1}) {
                Vec3 crown{side*(20.f+9.f*std::cos(i*4.f+side)),y,y*.52f+16*std::sin(i*2.f+side)};
                box(crown-Vec3{0,0,40},{2,2,40},ink);
                box(crown,{3,3,.42f},ink);
                box(crown+Vec3{0,0,2},{1,1,2},ink);
                box(crown+Vec3{0,0,5},{.14f,.14f,2},ink);
                box(crown-Vec3{0,0,1},{2.01f,2.01f,.09f},gold,.8f);
            }
        }
        if (tower.hard && tower.finished()) {
            for (int i=0;i<40;++i) {
                float a=i*kPi/20;
                box(tower.checkpoint(TowerRun::crown)+Vec3{5*std::cos(a),5*std::sin(a),3+2*std::cos(8*a)},
                    {.08f,.08f,.7f},i%2 ? jade : gold,1,a);
            }
        }
        float shadow = -100;
        for (const auto& s : tower.shelves) {
            float r = s.radius;
            Vec3 trim = s.gate==(tower.hard ? TowerRun::crown : TowerRun::summit) ? gold : jade;
            box(s.top-Vec3{0,0,.27f},{r,r,.27f},{.29f,.29f,.47f});
            box(s.top-Vec3{0,0,.24f},{r+.02f,r+.02f,.055f},trim,1);
            for (int j=1;j<=3;++j) {
                float w = r*(1-j*.21f);
                box(s.top-Vec3{0,0,j*.92f},{w,w,.48f},ink);
            }
            if (s.gate>=0) {
                for (float x : {-r,r}) {
                    box(s.top+Vec3{x,0,2.4f},{.18f,.18f,2.4f},ink);
                    box(s.top+Vec3{x,0,4},{.23f,.23f,.36f},trim,1);
                }
                box(s.top+Vec3{0,0,5},{r+.75f,.38f,.17f},ink);
                box(s.top+Vec3{0,0,4.8f},{r,.15f,.04f},trim,1);
            }
            if (s.under(feet) && feet.z>=s.top.z) shadow=std::max(shadow,s.top.z);
        }
        if (shadow>-100) for (int j=0;j<3;++j)
            box({feet.x,feet.y,shadow+.018f},{.39f,.24f,.01f},ink,0,j*kPi/3);
        if (pogo_fx>0) {
            float t=1-pogo_fx/.4f;
            for (int j=0;j<16;++j) {
                float a=j*kPi/8;
                Vec3 d{std::cos(a),std::sin(a),0};
                box(tower.burst+d*(.45f+2*t),{.04f,.22f,.04f},jade,1,a);
                box(tower.burst+d*(t*(1+j%3))+Vec3{0,0,t*(5+j%4-6*t)},
                    Vec3{.08f,.08f,.14f}*(1-t),gold,1,a);
            }
        }
    }
    // Character body + nose (shows facing): placeholder when the host has no player model
    if (!use_model) {
        RenderBox body{};
        body.center   = feet + Vec3{0.0f, 0.0f, 0.9f};
        body.half     = {0.3f, 0.3f, 0.9f};
        body.yaw_rad  = yaw;
        body.color    = state.dashing ? Vec3{0.55f, 0.85f, 1.0f} : Vec3{0.18f, 0.72f, 0.66f};
        body.emissive = pogo_fx > 0.0f ? 0.6f * (pogo_fx / 0.4f) : 0.0f;
        if (tower.active) {
            // Capped travelling cloak with a trailing gold sash.
            body.half = {.29f,.24f,.54f};
            body.center.z -= .17f;
            body.color = {.12f,.55f,.6f};
            box(feet+Vec3{0,0,1.51f},{.29f,.27f,.29f},ink,0,yaw);
            box(feet+Vec3{0,0,1.25f},{.34f,.31f,.07f},gold,.75f,yaw);
            box(feet+Vec3{0,0,1.18f}-fwd*.47f,{.11f,.32f,.045f},gold,.8f,yaw);
            for (float sign : {-1.f,1.f})
                box(feet+Vec3{0,0,.13f}+Vec3{std::cos(f),std::sin(f),0}*(sign*.16f),
                    {.11f,.19f,.13f},ink,0,yaw);
        }
        out.push_back(body);
        RenderBox nose{};
        nose.center  = feet + Vec3{0.0f, 0.0f, 1.45f} + fwd * 0.33f;
        nose.half    = {0.12f, 0.12f, 0.08f};
        nose.yaw_rad = yaw;
        nose.color   = {0.95f, 0.92f, 0.85f};
        out.push_back(nose);
    }

    // Normal-attack slash (pogo hitbox window) and combo slash
    if (show_slash && (slash_timer > 0.0f || combo_timer_fx > 0.0f)) {
        RenderBox s{};
        const bool combo = combo_timer_fx > 0.0f;
        s.center   = feet + Vec3{0.0f, 0.0f, combo ? 1.0f : 0.5f} + fwd * 1.25f;
        s.half     = combo ? Vec3{1.3f, 0.06f, 0.05f} : Vec3{1.1f, 0.06f, 0.6f};
        s.yaw_rad  = yaw;
        s.color    = combo ? Vec3{1.0f, 0.55f, 0.25f} : Vec3{0.95f, 0.95f, 1.0f};
        s.emissive = 0.9f;
        out.push_back(s);
    }

    // Targets
    if (spar.active) return;
    for (const auto& p : posts) {
        if (p.hp <= 0) continue;
        RenderBox b{};
        b.center = p.center;
        b.half   = p.half;
        b.color  = p.floating ? Vec3{0.98f, 0.72f, 0.22f} : Vec3{0.78f, 0.22f, 0.24f};
        if (!p.floating) {
            const float k = static_cast<float>(p.hp) / static_cast<float>(std::max(1, p.max_hp));
            b.color = b.color * (0.55f + 0.45f * k);
        }
        b.emissive = p.flash > 0.0f ? 1.0f : (p.floating ? 0.25f : 0.0f);
        if (p.flash > 0.0f) b.color = {1.0f, 1.0f, 1.0f};
        if (tower.active) {
            bool ready = !on_floor && in_reach(p) && !p.hit_this_window;
            Vec3 light = ready ? jade : (p.id%7>=4 ? Vec3{1,.29f,.47f} : gold);
            if (tower.hard) {
                int next=tower.gate*6+tower.strikes;
                if (p.id<next && p.flash<=0) continue;
                ready = ready && p.id==next && state.vel[1]<=0;
                light = p.id==next ? (ready ? jade : gold) : Vec3{.36f,.28f,.55f};
            }
            b.color = p.flash>0 ? Vec3{1,1,1} : light;
            b.emissive = 1;
            b.yaw_rad = kPi/4;
            for (float z : {-.83f,.83f})
                box(p.center+Vec3{0,0,z},{.78f,.78f,.08f},ink,0,b.yaw_rad);
            box(p.center-Vec3{0,0,1.12f},{.09f,.09f,.23f},light,1);
            if (ready) for (int i=0;i<8;++i) {
                float a = i*kPi/4;
                box(p.center+Vec3{std::cos(a),std::sin(a),.98f},{.065f,.39f,.05f},jade,1,a);
            }
        }
        out.push_back(b);
        if (state.locked && state.lock_id == p.id) {
            RenderBox m{};
            m.center   = p.center + Vec3{0.0f, 0.0f, p.half.z + 0.45f};
            m.half     = {0.12f, 0.12f, 0.12f};
            m.yaw_rad  = 0.785f;
            m.color    = {1.0f, 0.95f, 0.3f};
            m.emissive = 1.0f;
            out.push_back(m);
        }
    }
}

void PogoMode::camera(const PhysicsWorld& phys, Vec3& eye, Vec3& right, Vec3& up, Vec3& forward, float& fovy) const {
    float pos_y[3], pivot_y[3], cam_y[3], fwd_y[3];
    pogo_to_yup(feet, pos_y);
    pa_camera_pose(&params, &state, pos_y, pivot_y, cam_y, fwd_y);
    const Vec3 pivot = pogo_to_zup(pivot_y);
    Vec3 cam = pogo_to_zup(cam_y);

    // Spring-arm collision: pull the camera in front of the first world hit
    const Vec3 arm = cam - pivot;
    const float arm_len = length(arm);
    if (tower.active) {
        cam = pivot + arm*1.35f;
        cam.z += camera_lift;
        if (tower.impulse) cam.z += 0.12f*std::sin(pogo_fx*36)*pogo_fx/0.4f;
    } else if (arm_len > 1e-3f) {
        const Vec3 dir = arm * (1.0f / arm_len);
        const RaycastHit hit = phys.raycast_world(pivot, dir, arm_len);
        if (hit.hit) cam = pivot + dir * std::max(0.3f, hit.distance - 0.2f);
    }

    float r_y[3], u_y[3], b_y[3];
    pa_camera_basis(state.cam_yaw_deg, state.cam_pitch_deg, r_y, u_y, b_y);
    Vec3 r = pogo_to_zup(r_y);
    Vec3 u = pogo_to_zup(u_y);
    forward = -pogo_to_zup(b_y);
    // Strafe tilt: roll around the view axis (camera local Z), as the prototype rotates the camera node
    const float roll = state.cam_roll_deg * kDegToRad;
    const float cr = std::cos(roll), sr = std::sin(roll);
    right = r * cr + u * sr;
    up    = u * cr - r * sr;
    eye   = cam;
    fovy  = state.cam_fov_deg;
}

} // namespace sb
