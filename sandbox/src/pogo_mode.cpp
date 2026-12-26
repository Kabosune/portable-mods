#include "pogo_mode.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>

namespace sb {

namespace {
constexpr Vec3 mist{.66f,.84f,1}, mint{.17f,1,.88f}, amber{1,.64f,.16f}, scarlet{1,.15f,.09f};
}

void PogoMode::burst(Vec3 origin, Vec3 color, int count, float spread, float rise, float duration) {
    for (int i=0;i<count;++i) {
        float angle=(next_spark_%360)*2.4f;
        float speed=spread*(.7f+.1f*(i%5));
        Vec3 v{speed*std::cos(angle),speed*std::sin(angle),rise*(.8f+.2f*(i%3))};
        Spark& s=sparks_[next_spark_++ % std::size(sparks_)];
        s={origin+Vec3{0,0,.08f},v,color,duration,duration,rise>3 ? 3.f : 1.f};
    }
}

void PogoMode::reset_effects() {
    lead_={};
    trail_delay_=0;
    for (auto& s:sparks_) s.life=0;
    burst(feet,mint,12,1.6f,4,.46f);
}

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
    recovery=slash_timer=pogo_fx=0;
    down=false;
    swings=0;
    spar = {};
    motion={};
    tower.active = false;
    const CharacterMoveResult cr = phys.query_character_state();
    feet     = cr.feet_pos;
    reset_effects();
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
    recovery=slash_timer=pogo_fx=0;
    down=false;
    swings=0;
    spar = {};
    motion={};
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
    prev_held_=0;
    accum_=0;
    swings=hit_total=pogo_total=0;
    retry();
}

void PogoMode::start_spar(int room) {
    // Share isolated camera and controls with the tower, with a separate floor.
    tower.active=true;
    tower.hard=tower.timed=tower.started=false;
    tower.gate=tower.streak=tower.longest=0;
    tower.phase=0;
    tower.elapsed=0;
    tower.shelves.clear();
    spar={};
    motion={};
    spar.active=true;
    spar.room=room;
    spar.shell=spar.capacity=room==3 ? 36 : room==2 ? 7 : room==1 ? 5 : 18;
    if (spar.workshop()) spar.core.y=7;
    if (room==3) shortcut=true;
    PogoPost target{};
    target.center=spar.core;
    target.half={.85f,.85f,1};
    target.floating=true;
    posts.assign(1,target);
    prev_held_=0;
    accum_=0;
    swings=hit_total=pogo_total=0;
    retry();
    note("Lock on and dodge");
}

void PogoMode::retry() {
    recovery=0;
    down=false;
    world_hit_window_=false;
    motion.clip=PlayerMotion::Idle;
    motion.time=0;
    tower.strikes=0;
    tower.ferry=tower.dashed=false;
    feet = spar.active ? Vec3{0,spar.workshop() ? -8.f : -4.f,0} : tower.checkpoint(tower.gate);
    reset_effects();
    on_floor = true;
    tower.streak = 0;
    camera_lift = 0;
    tower.riding = -1;
    pa_state_init(&state, &params, kPi, 0);
    state.cam_pitch_deg = -19;
    last_out = {};
    latch_pressed_ = latch_released_ = 0;
    slash_timer = pogo_fx = 0;
    for (auto& p : posts) p.hit_this_window = false;
    note("Tap attack on descent");
}

bool PogoMode::in_reach(const PogoPost& p) const {
    if (state.attack_timer>0 && (!tower.active || spar.active)) {
        Vec3 d=p.center-feet;
        if (down) return d.z<=.55f && d.z>=-2.4f-p.half.z && Spar::distance(d)<=2.18f;
        Vec3 aim{std::sin(swing_yaw),-std::cos(swing_yaw),0};
        return d.x*aim.x+d.y*aim.y>=-.05f && Spar::distance(d)<3.1f &&
               std::abs(d.z-.9f)<1+p.half.z;
    }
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
    for (auto& s:sparks_) if (s.life>0) {
        s.life-=scaled_dt;
        s.pos=s.pos+s.velocity*scaled_dt;
        s.velocity.z-=9*scaled_dt;
    }

    const float fixed_dt = 1.0f / static_cast<float>(std::clamp(tick_hz, 30, 240));
    accum_ = std::min(accum_ + scaled_dt, fixed_dt * 8.0f);
    while (accum_ >= fixed_dt) {
        accum_ -= fixed_dt;
        physics_tick(phys, fixed_dt, in);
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
        camera_params.pitch_neutral_low_deg = -24;
        camera_params.pitch_neutral_high_deg = -14;
    }
    pa_camera_step(&camera_params, &ci, &state);
    // Lead in world space so reversing or releasing the stick doesn't snap the frame.
    Vec3 target{state.vel[0],-state.vel[2],0};
    target=target*std::min(.11f,1.35f/std::max(.01f,length(target)));
    if (state.locked || state.manual_timer>0 || state.dashing) target={};
    if (state.locked) state.turn_speed=0;
    lead_=lead_+(target-lead_)*(1-std::exp(-7*scaled_dt));
    // The range camera pivots at ankle height. Looking up at a close target
    // would put the end of the isolated arena's spring arm below the floor.
    if (spar.active) state.cam_pitch_deg=std::min(state.cam_pitch_deg,-16.f);
    if (tower.active) {
        // Look farther down the chain near the apex. Blend away on manual orbit.
        float lift = std::clamp(.6f-state.vel[1]*.045f,-.3f,1.45f);
        if (state.locked || state.manual_timer>0) lift = 0;
        camera_lift += (lift-camera_lift)*(1-std::exp(-6*scaled_dt));
    }

    // Visual timers and target respawn (real time)
    slash_timer      = std::max(0.0f, slash_timer - real_dt);
    pogo_fx          = std::max(0.0f, pogo_fx - real_dt);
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
    const bool grounded=on_floor;
    const float impact=-state.vel[1];
    if (tower.active && tower.finished()) return;
    if (spar.active) {
        if (spar.over()) return;
        int life=spar.life;
        auto phase=spar.phase;
        spar.tick(feet,state.dashing,dt);
        spar.channel(on_floor && !state.dashing && (in.held&PA_BTN_DIVE) &&
                     !(in.held&(PA_BTN_ATTACK|PA_BTN_COMBO|PA_BTN_DASH|PA_BTN_JUMP)) &&
                     std::hypot(in.move_x,in.move_y)<.1f,dt);
        posts.front().center=spar.core;
        if (life!=spar.life)
            burst(feet+Vec3{0,0,.6f},life<spar.life ? mint : scarlet,
                  spar.life ? 10 : 24,life<spar.life ? 1.f : 4.f,4,spar.life ? .34f : .68f);
        if (phase!=spar.phase && (spar.phase==Spar::Aim || spar.phase==Spar::Charge || spar.phase==Spar::Mark))
            burst(spar.phase==Spar::Mark ? spar.mark : spar.core,amber,8,2,4,.28f);
        if (spar.over()) return;
    }
    // Latch direction for the entire swing, including hit-stop.
    recovery=std::max(0.f,recovery-dt);
    bool slash=(latch_pressed_&(PA_BTN_ATTACK|PA_BTN_COMBO)) && recovery<=0;
    if (slash) {
        ++swings;
        recovery=.32f;
        down=!on_floor && ((latch_pressed_&PA_BTN_ATTACK) || (in.held&PA_BTN_DIVE));
        swing_yaw=state.facing_rad;
        state.attack_timer=.16f;
        slash_timer=.19f;
        world_hit_window_=false;
        for (auto& p:posts) p.hit_this_window=false;
    }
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
            if (down && world_hit_window_) continue;
            if (spar.active && (!spar.shell || spar.flash>0)) continue;
            if (tower.active && !spar.active && (!down || state.vel[1]>0)) continue;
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
                burst(p.center,amber,8,4,2,.26f);
                hit_total++;
                if (down) { world_hit_window_=true; break; }
            }
        }
        // Static world (floor below or wall ahead inside the box) counts as one body
        if (!tower.active && down && !hit_count && !world_hit_window_) {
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
    if (down && (in.held & PA_BTN_COMBO)) pin.held |= PA_BTN_ATTACK;
    // Tower routes use held jump with separate, single-tap strikes.
    if (tower.active && !spar.active && (in.held & PA_BTN_JUMP) && state.pogo_boosting)
        pin.held |= PA_BTN_ATTACK;
    pin.pressed  = latch_pressed_ & ~(PA_BTN_ATTACK|PA_BTN_COMBO);
    pin.released = latch_released_;
    latch_pressed_ = latch_released_ = 0;
    pin.on_floor = on_floor ? 1 : 0;
    pogo_to_yup(feet, pin.pos);
    pin.hits         = hit_count > 0 ? hits : nullptr;
    pin.hit_count    = hit_count;
    pin.targets      = targets;
    pin.target_count = target_count;
    auto rules=params;
    rules.quirk_pogo_double_on_damage=0;
    if (!down && hit_count) pin.hit_count=0;
    pa_step(&rules, &pin, &state, &last_out);
    // A tap entirely between ticks releases on the first rising tick.
    if ((last_out.events & PA_EV_JUMP) && !(pin.held & PA_BTN_JUMP))
        latch_released_ |= PA_BTN_JUMP;
    if (!down && hit_count) last_out.events|=PA_EV_HIT_CONFIRM;
    if (slash) last_out.events|=PA_EV_ATTACK;

    if (tower.active && tower.hard) {
        if ((last_out.events & PA_EV_DASH) && tower.strikes==6) tower.dashed=true;
        if (last_out.events & PA_EV_POGO) ++tower.strikes;
    }

    // 4. Host move-and-slide (Jolt CharacterVirtual), then write the slid velocity back
    const Vec3 v = pogo_to_zup(last_out.move_vel);
    CharacterMoveResult res{};
    if (spar.active) {
        if (last_out.events & PA_EV_HIT_CONFIRM) {
            spar.strike(last_out.events & PA_EV_POGO ? 3 : 1);
            if (!spar.shell) burst(spar.core,amber,20,5,4,.56f);
        }
        if (spar.room==3 && !spar.shell) medal=true;
        res.velocity=v;
        res.feet_pos=feet+v*dt;
        Spar::contain(res.feet_pos);
        bool floor=true;
        if (spar.workshop()) {
            auto& q=res.feet_pos;
            float edge=spar.room==2 ? 5.5f : 4.f;
            if (on_floor && spar.room==2 && std::abs(feet.y)<1.6f)
                q.x+=3*(std::sin(spar.spin)-std::sin(spar.spin-2*dt));
            floor=q.y<=-edge || q.y>=edge ||
                (spar.room==2 && std::abs(q.x-3*std::sin(spar.spin))<1.6f && std::abs(q.y)<1.6f);
            if (q.z<-3) { start_spar(spar.room); return; }
            if (on_floor && q.y>9 && std::abs(q.x)<2 && !spar.shell) {
                start_spar(spar.room+1);
                return;
            }
            if (shortcut && spar.room==1 && q.x<-8 && q.y<-7) { start_spar(3); return; }
        }
        res.on_ground=floor && res.feet_pos.z<=0 && feet.z>=0;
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
            prev_held_=0;
    accum_=0;
    swings=hit_total=pogo_total=0;
    retry();
            return;
        }
    } else res = phys.step_character(v, dt, false, last_out.move_vel[1] > 0.0f);
    feet     = res.feet_pos;
    on_floor = res.on_ground;
    float slid[3];
    pogo_to_yup(res.velocity, slid);
    pa_apply_move_result(&state, &last_out, slid);

    // 5. Events -> visuals / telemetry
    const uint32_t ev = last_out.events;
    if (ev & PA_EV_JUMP) burst(feet-v*dt,mist,7,2,.9f,.2f);
    if (!grounded && on_floor && impact>2) burst(feet,mist,9,3,1.4f,.29f);
    if ((ev & PA_EV_POGO) && (!tower.active || spar.active)) burst(feet,mint,12,4,2,.32f);
    if (ev & (PA_EV_DASH|PA_EV_SPRINT_BURST|PA_EV_AIR_STALL)) burst(feet,mint,7,2,4,.24f);
    trail_delay_-=dt;
    if (trail_delay_<=0) {
        if (state.dashing) {
            burst(feet+Vec3{0,0,.55f},mint,3,1,4,.18f);
            trail_delay_=.025f;
        } else if (!on_floor && v.z < -9) {
            burst(feet+Vec3{0,0,1},mist,2,2,4,.14f);
            trail_delay_=.07f;
        } else if (on_floor && std::hypot(v.x,v.y)>3) {
            burst(feet,mist,3,1.3f,1.2f,.21f);
            trail_delay_=.13f;
        }
    }
    sound_events |= ev & ~(prev_events_ & PA_EV_DIVE);
    prev_events_ = ev;
    if (on_floor && !pin.on_floor) sound_land = std::max(sound_land, -last_out.move_vel[1]);
    // Consume one confirmed contact per physics tick, even under the double-pogo quirk.
    // Anticipate the apex by a few frames so Dive reaches its strike pose on descent.
    bool request=(ev & PA_EV_DIVE) || (down && state.attack_timer>0);
    motion.tick(dt,on_floor,request,(ev & PA_EV_POGO) && (ev & PA_EV_HIT_CONFIRM),ev & PA_EV_DASH);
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
    a.motion = motion;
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
    for (const auto& s:sparks_) if (s.life>0) {
        float r=.055f*s.life/s.duration;
        box(s.pos,{r,r,r*s.stretch},s.color,.85f,s.life*8);
    }
    if (spar.active) {
        Vec3 hot{1,.18f,.09f}, cold{.22f,.55f,1};
        if (spar.room) {
            Vec3 ember=spar.room==1 ? gold : spar.room==2 ? jade : Vec3{1,.32f,.58f};
            Vec3 sky=spar.room==1 ? Vec3{.24f,.075f,.055f} : spar.room==2 ?
                Vec3{.025f,.14f,.18f} : Vec3{.095f,.045f,.17f};
            box(feet,{150,150,150},sky);
            box({0,0,-6},{50,50,.3f},ember,.55f);
            for (int i=0;i<28;++i) {
                float a=i*kPi/14;
                Vec3 axis{std::cos(a),std::sin(a),0};
                float h=7.f+(i*7)%11;
                Vec3 base=axis*(25.f+i%4);
                box(base+Vec3{0,0,h-6},{1,1,h},ink,0,a);
                box(base-axis*1.02f+Vec3{0,0,h-6},{.04f,.16f,h-.4f},ember,.8f,a);
                for (int j=0;j<3;++j)
                    box(base+Vec3{0,0,h-5+j*1.3f},{1.15f,1.15f,.09f},ember,.3f,a);
                float z=std::fmod(spar.spin+i*3.f,13.f)-3;
                box(axis*(3.f+i%9)+Vec3{0,0,z},{.035f,.035f,.09f},ember,1);
            }
            for (int side:{-1,1}) {
                float y=spar.room==2 ? 8.f : spar.workshop() ? 7.25f : 5.25f;
                box({0,side*y,-.45f},{10.5f,10.5f-y,.45f},ink);
                for (int i=-10;i<=10;i+=2)
                    box({float(i),side*y,.005f},{.014f,10.5f-y,.01f},sky,.4f);
                box({0,side*(2*y-10.5f),.03f},{10.5f,.06f,.03f},ember,.8f);
                if (spar.workshop()) box({side*2.f,10,2},{.22f,.22f,2},spar.shell ? hot : jade,1);
            }
            if (spar.workshop()) {
                box({0,10,4},{2.2f,.23f,.18f},spar.shell ? hot : jade,1);
                if (spar.room==2) box({3*std::sin(spar.spin),0,-.25f},{1.6f,1.6f,.25f},jade,.6f);
                if (shortcut && spar.room==1) box({-9,-8.5f,.05f},{1,1.5f,.05f},gold,1);
            }
        } else {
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
        }
        auto ring=[&](Vec3 center,float r,Vec3 color) {
            for (int i=0;i<48;++i) {
                float a=i*kPi/24;
                box({center.x+r*std::cos(a),center.y+r*std::sin(a),.06f},
                    {.055f,r*.066f,.025f},color,1,a);
            }
        };
        ring(feet,.52f,spar.grace>0 ? hot : jade);
        if (spar.focus>0) ring(feet,1.5f-spar.focus,jade);
        if (medal) box(feet+Vec3{0,0,2.2f},{.12f,.12f,.15f},gold,1,spar.spin);
        if (spar.phase==Spar::Mark || spar.phase==Spar::Fall) {
            ring(spar.mark,3.5f,hot);
            if (spar.phase==Spar::Fall) box(spar.mark+Vec3{0,0,5},{2.5f,2.5f,5},hot,1);
            else ring(spar.mark,3.5f*spar.left/.64f,gold);
        }
        if (spar.shell && spar.phase==Spar::Aim) {
            auto d=spar.direction;
            box(spar.core+d*5-Vec3{0,0,.92f},{5,1.55f,.02f},hot,.7f,std::atan2(d.y,d.x));
        }
        if (spar.shell && (spar.phase==Spar::Charge || spar.phase==Spar::Pulse)) {
            ring(spar.core,spar.radius(),hot);
            ring(spar.core,spar.phase==Spar::Pulse ? spar.radius()-.3f : spar.radius()*(1-spar.left/(spar.fierce() ? .64f : .85f)),gold);
        }
        if (spar.shell) {
            Vec3 color=spar.flash>0 ? Vec3{1,1,1} : spar.phase==Spar::Recover ? jade :
                       spar.phase==Spar::Orbit ? cold : hot;
            if (spar.room) {
                // Suspended bronze mantle with a swinging clapper and split crown.
                for (int i=0;i<12;++i) {
                    float a=i*kPi/6+spar.spin*.3f;
                    Vec3 n{std::cos(a),std::sin(a),0};
                    box(spar.core+n*.69f,{.11f,.18f,.59f},i%3 ? ink : gold,.2f,a);
                    box(spar.core+n*.87f-Vec3{0,0,.5f},{.15f,.23f,.11f},color,1,a);
                    if (spar.room==3 && i%2==0)
                        box(spar.core+n*(spar.fierce() ? 1.28f : .56f)+Vec3{0,0,.8f+.2f*std::sin(spar.spin+i)},
                            {.09f,.13f,.45f},spar.fierce() ? hot : gold,1,a);
                }
                box(spar.core+Vec3{.27f*std::sin(spar.spin*3),0,-.75f},{.2f,.2f,.2f},gold,1);
                box(spar.core+Vec3{0,0,.6f},{.5f,.5f,.1f},color,1,spar.spin);
            } else {
            box(spar.core,{.52f,.52f,.52f},color,1,spar.spin);
            for (int i=0;i<4;++i) {
                float a=i*kPi/2+spar.spin;
                Vec3 offset{std::cos(a),std::sin(a),0};
                box(spar.core+offset*(.8f+spar.flash*3),{.14f,.35f,.55f},ink,0,a);
                box(spar.core+offset*(.96f+spar.flash*3),{.04f,.33f,.11f},color,1,a);
            }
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

    if (show_slash && slash_timer>0) {
        for (int i=-7;i<=7;++i) {
            float a=swing_yaw+i*.17f;
            float r=down ? 1.35f : 2.3f;
            box(feet+Vec3{r*std::sin(a),-r*std::cos(a),down ? -1.f : .85f+i*.055f},
                {.09f*r,.045f,.018f+slash_timer*(8-std::abs(i))*.06f},
                i<4 ? jade : Vec3{1,1,1},1,a);
        }
        if (down) box(feet-Vec3{0,0,1},{.06f,.06f,1},gold,1);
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
    Vec3 cam = pogo_to_zup(cam_y)+lead_;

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
