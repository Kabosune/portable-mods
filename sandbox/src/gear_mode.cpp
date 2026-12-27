#include "gear_mode.h"

#include "practice_town.h"
#include "renderer.h"
#include "rope_body.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sb {

namespace {

Vec3 to_vec(const float v[3]) { return {v[0], v[1], v[2]}; }

int raycast(const float origin[3], const float dir[3], float max_dist, mg_ray_hit_t* out, void* ctx) {
    const RaycastHit h = static_cast<const PhysicsWorld*>(ctx)->raycast_world(to_vec(origin), to_vec(dir), max_dist);
    if (!h.hit) return 0;
    out->distance_m = h.distance;
    const float p[3] = {h.point.x, h.point.y, h.point.z};
    const float n[3] = {h.normal.x, h.normal.y, h.normal.z};
    std::copy(p, p + 3, out->point);
    std::copy(n, n + 3, out->normal);
    return 1;
}

// With the training dummies: hooks bite them too
struct World {
    PhysicsWorld*      phys;
    const GearDummies* dummies;
};

int raycast_training(const float origin[3], const float dir[3], float max_dist, mg_ray_hit_t* out, void* ctx) {
    const World& w = *static_cast<const World*>(ctx);
    const int hit = raycast(origin, dir, max_dist, out, w.phys);
    float distance = 0.0f;
    Vec3  normal{};
    if (!w.dummies->raycast(to_vec(origin), to_vec(dir), hit ? out->distance_m : max_dist, distance, normal)) return hit;
    const Vec3  at = to_vec(origin) + to_vec(dir) * distance;
    const float p[3] = {at.x, at.y, at.z}, n[3] = {normal.x, normal.y, normal.z};
    out->distance_m = distance;
    std::copy(p, p + 3, out->point);
    std::copy(n, n + 3, out->normal);
    return 1;
}

int sees(const float from[3], const float to[3], void* ctx) { // In the local frame of the town
    const World& w = *static_cast<const World*>(ctx);
    const Vec3  way = to_vec(to) - to_vec(from);
    const float far = length(way);
    return far < 0.1f || !w.phys->raycast_world(w.dummies->origin + to_vec(from), way / far, far).hit;
}

} // namespace

static void add_boxes(MeshData& m, const std::vector<pt_box_t>& box, int n, Vec3 origin) {
    const Vec3 walls[5] = {{0.62f, 0.55f, 0.46f}, {0.50f, 0.54f, 0.58f}, {0.66f, 0.60f, 0.52f}, {0.46f, 0.50f, 0.48f}, {0.58f, 0.48f, 0.42f}};
    const Vec3 roof{0.48f, 0.24f, 0.20f}, stone{0.70f, 0.68f, 0.62f}, ground{0.34f, 0.38f, 0.32f}, start{0.30f, 0.36f, 0.44f}, lava{0.86f, 0.30f, 0.08f};
    for (int i = 0; i < n; ++i) {
        const pt_box_t& b = box[static_cast<size_t>(i)];
        const Vec3 wall = walls[b.shade];
        Vec3 color = wall;
        if (b.kind == PT_GROUND) color = ground;
        if (b.kind == PT_START) color = start;
        if (b.kind == PT_LAVA) color = lava;
        if (b.kind == PT_TRIM) color = roof;
        if (b.kind == PT_BRIDGE || b.kind == PT_FRAME) color = stone;
        if (b.kind == PT_MAST) color = wall * 0.75f;
        m.add_box(origin + to_vec(b.center), to_vec(b.half), color, b.kind == PT_TRIM ? 0.0f : 0.25f);
    }
}

void add_gear_town(MeshData& m) {
    std::vector<pt_box_t> box(PT_MAX_BOXES);
    const int n = pt_build(box.data());
    add_boxes(m, box, n, kGearTown);
}

void add_gear_course(MeshData& m) {
    std::vector<pt_box_t> box(PC_MAX_BOXES);
    const int n = pc_build(box.data());
    add_boxes(m, box, n, kGearCourse);
}

void GearMode::set_preset(mg_preset_id_t p) {
    preset = (p >= 0 && p < MG_PRESET_COUNT) ? p : MG_PRESET_FLOW;
    if (preset != MG_PRESET_CUSTOM) mg_params_defaults(preset, &params);
}

GearSetup GearMode::setup(bool of_classic) const {
    if (of_classic != classic) return parked_;
    GearSetup s;
    s.preset          = static_cast<int>(preset);
    s.params          = params;
    s.touch_easy      = touch_easy;
    s.show_markers    = show_markers;
    s.first_person    = first_person;
    s.auto_hooks      = auto_hooks;
    s.cables_pass     = cables_pass;
    s.hooks_let_go    = hooks_let_go;
    s.release_cue     = release_cue;
    s.smoke           = fx.show_smoke;
    s.cable_marks     = fx.cable_marks;
    s.course          = course;
    s.auto_look       = auto_look;
    s.hook_steer      = hook_steer;
    s.air_control     = air_control;
    s.cable_control   = cable_control;
    s.fall_brake      = fall_brake;
    s.cable_bounce    = cable_bounce;
    s.camera_strength = fx.camera_strength;
    s.wind_lines      = fx.wind_lines;
    s.style           = static_cast<int>(style);
    s.hit_pause       = dummies.hit_pause;
    std::copy(course_best, course_best + 2, s.course_best);
    std::copy(&dummies.best[0][0], &dummies.best[0][0] + 2 * MG_PRESET_COUNT, &s.dummies_best[0][0]);
    std::copy(&dummies.best_carts[0][0], &dummies.best_carts[0][0] + 2 * MG_PRESET_COUNT, &s.carts_best[0][0]);
    std::copy(&dummies.best_aimed[0][0][0], &dummies.best_aimed[0][0][0] + 4 * MG_PRESET_COUNT, &s.aimed_best[0][0][0]);
    std::copy(&dummies.best_walkers[0][0][0], &dummies.best_walkers[0][0][0] + 4 * MG_PRESET_COUNT, &s.walkers_best[0][0][0]);
    s.flow = flow_on;
    std::copy(&dummies.best_chase[0][0][0], &dummies.best_chase[0][0][0] + 4 * MG_PRESET_COUNT, &s.chase_best[0][0][0]);
    std::copy(&flow_best[0][0][0], &flow_best[0][0][0] + 6 * MG_PRESET_COUNT, &s.flow_best[0][0][0]);
    return s;
}

void GearMode::use_setup(bool of_classic, const GearSetup& s) {
    if (of_classic != classic) {
        parked_ = s;
        return;
    }
    params             = s.params;
    set_preset(static_cast<mg_preset_id_t>(s.preset));
    touch_easy         = s.touch_easy;
    show_markers       = s.show_markers;
    first_person       = s.first_person;
    auto_hooks         = s.auto_hooks;
    cables_pass        = s.cables_pass;
    hooks_let_go       = s.hooks_let_go;
    release_cue        = s.release_cue;
    fx.show_smoke      = s.smoke;
    fx.cable_marks     = s.cable_marks;
    course             = s.course;
    auto_look          = s.auto_look;
    hook_steer         = s.hook_steer;
    air_control        = s.air_control;
    cable_control      = s.cable_control;
    fall_brake         = s.fall_brake;
    cable_bounce       = s.cable_bounce;
    fx.camera_strength = s.camera_strength;
    fx.wind_lines      = s.wind_lines;
    style              = static_cast<ga_style_t>(std::clamp(s.style, 0, 2));
    dummies.hit_pause  = s.hit_pause;
    std::copy(s.course_best, s.course_best + 2, course_best);
    std::copy(&s.dummies_best[0][0], &s.dummies_best[0][0] + 2 * MG_PRESET_COUNT, &dummies.best[0][0]);
    std::copy(&s.carts_best[0][0], &s.carts_best[0][0] + 2 * MG_PRESET_COUNT, &dummies.best_carts[0][0]);
    std::copy(&s.aimed_best[0][0][0], &s.aimed_best[0][0][0] + 4 * MG_PRESET_COUNT, &dummies.best_aimed[0][0][0]);
    std::copy(&s.walkers_best[0][0][0], &s.walkers_best[0][0][0] + 4 * MG_PRESET_COUNT, &dummies.best_walkers[0][0][0]);
    flow_on = s.flow;
    std::copy(&s.chase_best[0][0][0], &s.chase_best[0][0][0] + 4 * MG_PRESET_COUNT, &dummies.best_chase[0][0][0]);
    std::copy(&s.flow_best[0][0][0], &s.flow_best[0][0][0] + 6 * MG_PRESET_COUNT, &flow_best[0][0][0]);
}

void GearMode::set_classic(bool on) {
    if (on == classic) return;
    const GearSetup mine = setup(classic), other = parked_;
    classic = on;
    use_setup(on, other);
    parked_ = mine;
}

void GearMode::copy_from_classic() {
    GearSetup s = setup(true);
    const GearSetup own = setup(false);
    s.course       = own.course;
    s.first_person = own.first_person;
    std::copy(own.course_best, own.course_best + 2, s.course_best);
    std::copy(&own.dummies_best[0][0], &own.dummies_best[0][0] + 2 * MG_PRESET_COUNT, &s.dummies_best[0][0]);
    std::copy(&own.carts_best[0][0], &own.carts_best[0][0] + 2 * MG_PRESET_COUNT, &s.carts_best[0][0]);
    std::copy(&own.aimed_best[0][0][0], &own.aimed_best[0][0][0] + 4 * MG_PRESET_COUNT, &s.aimed_best[0][0][0]);
    std::copy(&own.walkers_best[0][0][0], &own.walkers_best[0][0][0] + 4 * MG_PRESET_COUNT, &s.walkers_best[0][0][0]);
    s.flow = own.flow;
    std::copy(&own.chase_best[0][0][0], &own.chase_best[0][0][0] + 4 * MG_PRESET_COUNT, &s.chase_best[0][0][0]);
    std::copy(&own.flow_best[0][0][0], &own.flow_best[0][0][0] + 6 * MG_PRESET_COUNT, &s.flow_best[0][0][0]);
    use_setup(false, s);
}

void GearMode::toggle_auto() {
    auto_hooks = !auto_hooks;
    say(auto_hooks ? "Automatic hooks on" : "Automatic hooks off");
}

void GearMode::enter(PhysicsWorld& phys) {
    active = true;
    dummies.stop(); // The town begins as free flight
    top_speed_seen = 0.0f;
    caught = timed = best_chain = 0;
    slash_was_ = both_was_ = hook_was_[0] = hook_was_[1] = true; // Whatever was held before is not a press here
    pad_wait[0] = pad_wait[1] = true;
    respawn(phys);
}

void GearMode::respawn(PhysicsWorld& phys) {
    pc_restart(&run);
    run_auto = false;
    end_flow();
    if (dummies.on) dummies.start();
    if (dummies.chase) traffic.restart(); // Every round begins alike
    put_at(phys, course ? kGearCourse + to_vec(pc_spots[0].pos) + Vec3{0.0f, 0.0f, 0.05f} : kGearSpawn);
}

void GearMode::train(PhysicsWorld& phys, bool start, bool carts, bool walkers, bool chase) {
    dummies.origin = kGearTown;
    if (start) {
        course = false;
        dummies.chase = chase && !classic; // Classic stays as it was
        dummies.walkers = walkers && !classic && !chase;
        dummies.carts = dummies.chase || (carts && !classic && !walkers);
        dummies.start();
    } else {
        dummies.stop();
    }
    respawn(phys);
    if (start) {
        say(dummies.chase ? "Hook a car: carts do not see you behind one. Jump off beside a cart and slash its plate" : dummies.walkers ? "Slash a glowing knee to bring one down, then the plate on its back" : dummies.carts ? "Hit the glowing plate on each back. Yellow light: it turns to you. Green: go" : "Hit the glowing plate on each back. Fly fast");
        note_timer = 5.0f;
    }
}

void GearMode::put_at(PhysicsWorld& phys, Vec3 where) {
    phys.teleport_player(where);
    const CharacterMoveResult c = phys.query_character_state();
    mg_state_init(&state);
    gm_state_init(&rush);
    gm_camera_init(&cine);
    rush_events = 0;
    feet     = c.feet_pos;
    on_floor = c.on_ground;
    reel_was_ = gas_was_ = false;
    if (params.rehook) both_was_ = hook_was_[0] = hook_was_[1] = false;
    state.both_was         = both_was_; // Otherwise a button held through this has to be pressed anew
    state.hook[0].was_held = hook_was_[0];
    state.hook[1].was_held = hook_was_[1];
    wall_lost_ = trail_ = {};
    view_speed_ = 0.0f;
    arm_ = 1.0f;
    bot_goal_ = 0;
    in_lava_ = false;
    for (Mark& m : marks) m = {};
    ga_cut(&anim);
    fx.reset();
    dummies.cut();
    gt_reset(&release);
    gf_cut(&flow);
    timed_age = 9.0f;
}

void GearMode::end_flow() {
    if (flow_new_) flow_save = true;
    flow_new_ = flow_auto = false;
    gf_reset(&flow);
    flow_level_age = flow_best_age = flow_end_age = 9.0f;
}

void GearMode::step_flow(int hits, float dt) {
    if (!flow_shown() || autopilot) {
        if (flow.combo > 0.0f) end_flow();
        return;
    }
    if (flow_preset_ != static_cast<int>(preset) || std::memcmp(&flow_params_, &params, sizeof(params)) != 0) { // Other flight settings: another run
        end_flow();
        flow_preset_ = static_cast<int>(preset);
        flow_params_ = params;
    }
    flow_auto = auto_hooks || (flow_auto && flow.combo > 0.0f);
    int& best = flow_record();
    flow.best = best;
    gf_step(&params, &flow, &state, &rush, hits, dt);
    if (flow.best > best) {
        best      = flow.best;
        flow_new_ = true;
    }
    flow_events |= flow.events;
    if (flow.events & GF_EVENT_LEVEL) {
        flow_level_age = 0.0f;
        fx.sound.play(RopeSound::Kind::Flow, static_cast<float>(gf_combo(&flow)) / GF_COMBO_MAX);
    }
    if (flow.events & GF_EVENT_BEST) flow_best_age = 0.0f;
    if (flow.events & GF_EVENT_END) {
        flow_end_age = 0.0f;
        flow_save    = flow_save || flow_new_;
        flow_new_    = false;
    }
}

void GearMode::say(const char* text) {
    note       = text;
    note_timer = 1.2f;
}

void GearMode::step_course(PhysicsWorld& phys, float dt, float& cam_yaw_rad) {
    run_auto = run_auto || auto_hooks;
    run.best = course_best[run_auto];
    const Vec3  local = feet - kGearCourse;
    const float at[3] = {local.x, local.y, in_lava_ ? PC_LAVA : local.z};
    in_lava_ = false;
    const int   what  = pc_update(&run, at, on_floor, dt);
    if (what & PC_FELL) {
        const pc_spot_t& spot = pc_spots[run.at];
        put_at(phys, kGearCourse + to_vec(spot.pos) + Vec3{0.0f, 0.0f, 0.05f});
        cam_yaw_rad = spot.yaw;
    } else if (what & PC_FINISHED) {
        if (what & PC_BEST) course_best[run_auto] = run.best;
        char text[64];
        std::snprintf(text, sizeof(text), what & PC_BEST ? "Finished in %.1f s, your best" : "Finished in %.1f s", run.time);
        say(text);
        note_timer = 4.0f;
    } else if (what & PC_REACHED) {
        say(pc_spots[run.at].name);
    }
}

// Around the town, with both hooks held and pressed again when a cable has ended: as simple as a player can be
void GearMode::bot(GearFrameInput& in, float dt, float& cam_yaw_rad, float& cam_pitch_rad) {
    static constexpr float kCourse[8][2] = {{0, 200}, {-90, 270}, {-196, 180}, {-196, -160}, {-90, -270}, {90, -270}, {190, -120}, {60, 0}};
    const float dx = kGearTown.x + kCourse[bot_goal_][0] - feet.x, dy = kGearTown.y + kCourse[bot_goal_][1] - feet.y;
    if (std::hypot(dx, dy) < 45.0f) bot_goal_ = (bot_goal_ + 1) % 8;
    const float turn = std::remainder(std::atan2(-dx, dy) - cam_yaw_rad, 2.0f * kPi);
    cam_yaw_rad += turn * std::min(1.0f, 4.0f * dt);
    const float pitch = feet.z < 18.0f ? 0.25f : (feet.z > 70.0f ? -0.2f : 0.05f);
    cam_pitch_rad += (pitch - cam_pitch_rad) * std::min(1.0f, 3.0f * dt);
    in = {};
    in.move_y = 1.0f;
    in.reel_held = true;
    for (int k = 0; k < 2; ++k) in.hook[k] = state.hook[k].wants || !hook_was_[k];
    in.gas_held = state.hook[0].phase != MG_HOOK_ATTACHED && state.hook[1].phase != MG_HOOK_ATTACHED;
    in.jump_pressed = on_floor;
}

void GearMode::step(PhysicsWorld& phys, const GearFrameInput& fin, float dt, float& cam_yaw_rad, float cam_pitch_rad) {
    if (!(dt > 0.0f)) return;
    const float whole = dt;
    dt = dummies.flight_time(dt); // The same, but for a blink after a good hit
    World world{&phys, &dummies};
    const mg_raycast_fn_t ray = dummies.on ? &raycast_training : &raycast;
    void* const ray_ctx = dummies.on ? static_cast<void*>(&world) : static_cast<void*>(&phys);
    GearFrameInput use = fin;
    if (autopilot) bot(use, dt, cam_yaw_rad, cam_pitch_rad);

    mg_params_t p = params;
    if (use.touch && touch_easy) { // Two thumbs cannot hold two hooks, steer, look, reel and burn gas at once
        p.hook_mode = MG_HOOKS_EITHER;
        p.auto_reel = 1;
    }

    // With little aim help the hooks must land where the crosshair points, not beside it
    float aim_yaw = cam_yaw_rad, aim_pitch = cam_pitch_rad;
    if (p.aim_assist < 0.3f && !first_person && !auto_hooks) {
        const CameraBasis basis = camera_basis_from_yaw_pitch(cam_yaw_rad, cam_pitch_rad);
        Vec3 eye{};
        float fovy = 0.0f;
        camera(basis.forward, 90.0f, eye, fovy);
        const RaycastHit hit = phys.raycast_world(eye + basis.forward * 6.0f, basis.forward, p.cable_reach);
        const Vec3 to = normalize(eye + basis.forward * (6.0f + (hit.hit ? hit.distance : p.cable_reach)) - feet - Vec3{0.0f, 0.0f, MG_BODY_HEIGHT});
        aim_yaw   = std::atan2(-to.x, to.y);
        aim_pitch = std::asin(std::clamp(to.z, -1.0f, 1.0f));
    }

    events = hook_events[0] = hook_events[1] = rush_events = flow_events = 0;
    traffic.origin = kGearTown;
    traffic.chase  = dummies.chase;
    traffic.on     = !classic && !course && (dummies.on ? dummies.chase : moves.tow_on != 0); // The clocks of the course and the other rounds run without it
    dummies.machine_aim = !classic && moves.seek_on;
    // Split long frames so the character sweep stays short; the core splits further on its own.
    const int   parts = std::max(1, static_cast<int>(std::ceil(dt * 120.0f - 0.01f)));
    const float h     = dt / static_cast<float>(parts);
    for (int i = 0; i < parts; ++i) {
        mg_input_t in{};
        in.dt_sec = h;
        in.pos[0] = feet.x;
        in.pos[1] = feet.y;
        in.pos[2] = feet.z;
        std::copy(state.vel, state.vel + 3, in.vel);
        in.wish_forward  = use.move_y;
        in.wish_right    = use.move_x;
        in.cam_yaw_rad   = aim_yaw;
        in.cam_pitch_rad = aim_pitch;
        for (int k = 0; k < 2; ++k) {
            in.hook_held[k]    = use.hook[k];
            in.hook_pressed[k] = use.hook[k] && !hook_was_[k] && i == 0;
        }
        in.both_held    = use.both;
        in.both_pressed = use.both && !both_was_ && i == 0;
        in.auto_hooks   = auto_hooks;
        in.auto_look    = auto_look;
        in.hook_steer   = hook_steer;
        in.fall_brake   = fall_brake;
        in.cable_bounce = cable_bounce;
        in.air_control_extra   = air_control - 1.0f;
        in.cable_control_extra = cable_control - 1.0f;
        in.cable_blocking = !cables_pass;
        in.auto_release   = hooks_let_go || autopilot; // The bot never lets go
        in.reel_held    = use.reel_held;
        in.gas_held     = use.gas_held;
        in.gas_pressed  = use.gas_held && !gas_was_ && i == 0;
        in.jump_pressed = use.jump_pressed && i == 0;
        in.crouch_held  = use.crouch_held;
        in.looking      = use.looking;
        in.on_ground    = on_floor ? 1 : 0;
        in.raycast      = ray;
        in.raycast_ctx  = ray_ctx;
        // Walls that only the capsule touched still count as walls to the core
        in.wall_speed = length(wall_lost_);
        if (in.wall_speed > 0.3f) {
            in.wall_normal[0] = wall_lost_.x / in.wall_speed;
            in.wall_normal[1] = wall_lost_.y / in.wall_speed;
        } else {
            in.wall_speed = 0.0f;
        }
        if (!classic) {
            traffic.place();
            gm_traffic_t vehicles = dummies.on ? dummies.holds() : traffic.view();
            rush.under = 0;
            if (dummies.chase) { // Carts and cars side by side: what is under the crosshair wins
                mixed_.assign(vehicles.vehicle, vehicles.vehicle + vehicles.count);
                mixed_.insert(mixed_.end(), traffic.list.begin(), traffic.list.end());
                vehicles = {mixed_.data(), static_cast<int>(mixed_.size())};
                const CameraBasis basis = camera_basis_from_yaw_pitch(cam_yaw_rad, cam_pitch_rad);
                Vec3  eye{};
                float fovy = 0.0f;
                camera(basis.forward, 90.0f, eye, fovy);
                eye = eye + basis.forward * std::max(0.0f, dot(feet + Vec3{0.0f, 0.0f, MG_BODY_HEIGHT} - eye, basis.forward)); // Not what is behind the player
                const float from[3] = {eye.x, eye.y, eye.z}, way[3] = {basis.forward.x, basis.forward.y, basis.forward.z};
                rush.under = gm_under(&vehicles, from, way);
            }
            gm_params_t now = moves;
            if (dummies.on) now.tow_on = 1; // Machines can always be hooked. They hold and never tow
            gm_step(&now, &p, &in, use.jump_held, &vehicles, &rush, &state, &state);
            rush_events |= rush.events;
            best_chain = std::max(best_chain, rush.chain);
        } else {
            mg_step(&p, &in, &state, &state);
        }
        cam_yaw_rad += state.camera_yaw_delta_rad;
        aim_yaw     += state.camera_yaw_delta_rad;

        // Jolt owns the real collision: move by the core's step, then keep what the capsule lost.
        Vec3 want           = to_vec(state.move_delta) / h;
        if (dummies.on) want = want + dummies.lead(feet + Vec3{0.0f, 0.0f, MG_BODY_HEIGHT}, state, h);
        if (traffic.on) {
            traffic.drive(h);
            want = want + traffic.shove(feet, state.vel, h);
        }
        const bool airborne = !state.on_ground;
        const CharacterMoveResult moved = phys.step_character(want, h, use.crouch_held && !airborne, airborne, airborne);
        feet     = moved.feet_pos;
        in_lava_ = in_lava_ || (course && pc_in_lava(feet.z - kGearCourse.z)); // Also between two frames
        on_floor = moved.on_ground && !(airborne && state.vel[2] > 0.5f);
        const Vec3  blocked = moved.velocity - want;
        const float size    = length(blocked);
        wall_lost_ = {};
        if (size > 0.01f) { // `want` is the average over the step: only take away what still goes into the surface
            const Vec3  out  = blocked / size;
            const float left = std::clamp(-dot(to_vec(state.vel), out), 0.0f, size);
            state.vel[0] += out.x * left;
            state.vel[1] += out.y * left;
            state.vel[2] += out.z * left;
            if (airborne) wall_lost_ = Vec3{out.x, out.y, 0.0f} * left;
        }

        const int hits = dummies.hits;
        if (dummies.on) {
            const bool        left_start = length(feet - kGearSpawn) > 4.0f;
            const std::string text = dummies.step(use.slash && !slash_was_ && i == 0, feet + Vec3{0.0f, 0.0f, MG_BODY_HEIGHT}, state, left_start, params, preset, auto_hooks, !autopilot, h, sees, &world, rush.towed_by != 0);
            if (!text.empty()) {
                say(text.c_str());
                note_timer = dummies.run.done ? 6.0f : 1.8f;
            }
        }

        if (!classic) step_flow(dummies.hits - hits, h);

        if (release_cue) {
            gt_params_t g;
            gt_params_default(&g);
            if (gt_step(&g, &p, &release, &state, auto_hooks || autopilot, h)) {
                ++timed;
                timed_age   = 0.0f;
                timed_side_ = (state.hook[1].events & MG_HOOK_RELEASED) != 0;
                fx.sound.play(RopeSound::Kind::Timed, 0.0f);
                fx.sound.play(RopeSound::Kind::Timed, 1.0f);
            }
        }

        events |= state.events;
        for (int k = 0; k < 2; ++k) {
            hook_events[k] |= state.hook[k].events;
            if (state.hook[k].events & MG_HOOK_CAUGHT) ++caught;
            if ((state.hook[k].events & MG_HOOK_RELEASED) && state.hook[k].release == MG_RELEASE_BLOCKED) say("Cable blocked");
            if ((state.hook[k].events & MG_HOOK_MISSED) && state.hook[!k].phase != MG_HOOK_READY && params.hook_spread > 0.0f && !auto_hooks) say("No second spot here");
        }
    }
    hook_was_[0] = use.hook[0];
    hook_was_[1] = use.hook[1];
    both_was_    = use.both;
    gas_was_     = use.gas_held;
    slash_was_   = use.slash;
    if (events & MG_EVENT_WALL_KICK) say("Wall kick");
    if (events & MG_EVENT_GAS_EMPTY) say("Out of gas");
    if (rush_events & GM_EVENT_EDGE) say("Over the edge");
    static constexpr const char* kTowed = "Towed: jump to leave with the speed";
    if (rush_events & GM_EVENT_TOW) say(kTowed);
    if ((rush_events & GM_EVENT_TAP_BOOST) && note == kTowed) note_timer = 0.0f; // It was a tap: off the vehicle again

    step_marks(dt);
    timed_age += dt;
    for (float* age : {&flow_level_age, &flow_best_age, &flow_end_age}) *age = std::min(9.0f, *age + dt);
    note_timer     = std::max(0.0f, note_timer - dt);
    top_speed_seen = std::max(top_speed_seen, state.speed);
    view_speed_   += (state.speed - view_speed_) * (1.0f - std::exp(-3.0f * dt));
    gm_camera_step(&moves, &p, &state, hook_events[0] | hook_events[1], cam_yaw_rad, dt, &cine);
    trail_         = trail_ + (to_vec(state.vel) * -0.022f - trail_) * (1.0f - std::exp(-7.0f * dt));

    // Camera arm: how much of it is free
    {
        const CameraBasis basis = camera_basis_from_yaw_pitch(cam_yaw_rad, cam_pitch_rad);
        const float was = arm_;
        arm_ = 1.0f;
        Vec3 eye{};
        float fovy = 0.0f;
        camera(basis.forward, 90.0f, eye, fovy);
        const Vec3 pivot = feet + Vec3{0.0f, 0.0f, 1.7f};
        const Vec3 to = eye - pivot;
        const float len = std::max(0.1f, length(to));
        const RaycastHit hit = phys.raycast_world(pivot, to / len, len + 0.3f);
        const float open = dummies.open_view(pivot, to / len, hit.hit ? hit.distance : len + 0.3f); // Nor into a walker
        const float free_share = open < len + 0.3f ? std::clamp((open - 0.3f) / len, 0.08f, 1.0f) : 1.0f;
        arm_ = free_share < was ? free_share : was + (free_share - was) * (1.0f - std::exp(-5.0f * dt));
    }

    // The body and the effects read a copy with the events of the whole frame; nothing here goes back into the movement
    mg_state_t seen = state;
    seen.events = events;
    for (int k = 0; k < 2; ++k) seen.hook[k].events = hook_events[k];
    const bool launched = (rush_events & (GM_EVENT_TAP_BOOST | GM_EVENT_EDGE)) != 0;
    anim.tricks    = !classic && moves.trick_on;
    anim.over_edge = (rush_events & GM_EVENT_EDGE) != 0;
    if (launched && !(anim.tricks && style == GA_STYLE_FULL)) seen.events |= MG_EVENT_JUMPED; // Looks like a jump
    if (style != GA_STYLE_OFF) {
        if (dummies.began()) ga_slash(&anim);
        ga_near_t around;
        ga_look_around(ray, ray_ctx, &seen, &around);
        ga_step(style, &p, &seen, &around, cam_yaw_rad, dt, &anim);
    } else if (anim.ready) {
        ga_cut(&anim);
    }
    if (launched) seen.events |= MG_EVENT_JUMPED; // And sounds like one
    Vec3 hip[2], back;
    outlets(cam_yaw_rad, hip, back);
    fx.cable_life = style == GA_STYLE_OFF ? 0.0f : style == GA_STYLE_CALM ? 0.4f : 1.0f;
    fx.step(seen, hip, back, p.top_speed, dt);
    if (dummies.on) {
        const Vec3 vel = to_vec(state.vel);
        const bool body_swings = !first_person && style != GA_STYLE_OFF && anim.ready;
        const float yaw = !first_person && length(Vec3{vel.x, vel.y, 0.0f}) > 1.0f ? dir_yaw_rad(vel) : cam_yaw_rad;
        dummies.animate(feet + Vec3{0.0f, 0.0f, MG_BODY_HEIGHT}, yaw, body_swings ? &anim : nullptr, fx.sound, whole);
    }

    if (course) {
        step_course(phys, dt, cam_yaw_rad);
    } else if (feet.z < -25.0f) { // Fell off the edge of the town
        if (dummies.on) put_at(phys, kGearSpawn); // The round and its clock go on
        else {
            const gf_state_t kept = flow; // The flow run goes on: there is time to save it
            const bool with_auto = flow_auto, unsaved = flow_new_;
            respawn(phys);
            flow      = kept;
            flow_auto = with_auto;
            flow_new_ = unsaved;
            gf_cut(&flow);
        }
        cam_yaw_rad = 0.0f;
    }
}

void GearMode::outlets(float cam_yaw_rad, Vec3 hip[2], Vec3& back) const {
    const Vec3 body = feet + Vec3{0.0f, 0.0f, MG_BODY_HEIGHT};
    if (!first_person && style != GA_STYLE_OFF && anim.ready) {
        hip[0] = to_vec(anim.hip[0]);
        hip[1] = to_vec(anim.hip[1]);
        back   = to_vec(anim.back);
        return;
    }
    const Vec3  vel = to_vec(state.vel);
    const float yaw = !first_person && length(Vec3{vel.x, vel.y, 0.0f}) > 1.0f ? dir_yaw_rad(vel) : cam_yaw_rad;
    const Vec3  side{std::cos(yaw), std::sin(yaw), 0.0f}, ahead{-std::sin(yaw), std::cos(yaw), 0.0f};
    for (int k = 0; k < 2; ++k) {
        const float s = k ? 1.0f : -1.0f;
        hip[k] = first_person ? body + side * (0.32f * s) - Vec3{0.0f, 0.0f, 0.15f} : body + side * (0.2f * s);
    }
    back = body - ahead * 0.2f;
}

void GearMode::append_visuals(std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams, std::vector<RenderProp>& props, MeshData& character, float cam_yaw_rad) const {
    character.vertices.clear();
    character.indices.clear();
    if (!active) return;
    const Vec3 vel  = to_vec(state.vel);
    const Vec3 body = feet + Vec3{0.0f, 0.0f, MG_BODY_HEIGHT};
    Vec3 hip[2], back;
    outlets(cam_yaw_rad, hip, back);
    if (!first_person && style != GA_STYLE_OFF && anim.ready) {
        courier_part_t part[COURIER_PARTS];
        int n = courier_parts(&anim.courier, &anim.body, part);
        for (int i = 0; i < n; ++i) add_courier_part(character, part[i]);
        n = ga_gear_parts(&anim, part);
        for (int i = 0; i < n; ++i) add_courier_part(character, part[i]);
        n = dummies.on ? ga_blade_parts(&anim, part) : 0;
        for (int i = 0; i < n; ++i) add_courier_part(character, part[i]);
    } else if (!first_person) { // A simple figure that leans into the flight
        const float yaw = length(Vec3{vel.x, vel.y, 0.0f}) > 1.0f ? dir_yaw_rad(vel) : cam_yaw_rad;
        const Vec3 side{std::cos(yaw), std::sin(yaw), 0.0f};
        const Vec3 suit{0.24f, 0.30f, 0.26f}, skin{0.92f, 0.70f, 0.52f}, strap{0.42f, 0.28f, 0.18f};
        const Vec3 up = normalize(Vec3{0.0f, 0.0f, 1.0f} + (on_floor ? Vec3{} : vel * (0.9f / (25.0f + length(vel)))));
        boxes.push_back({body + up * 0.72f, {0.13f, 0.14f, 0.15f}, yaw, skin, 0.1f});
        beams.push_back({body, body + up * 0.52f, 0.18f, suit, 0.1f});
        for (int k = 0; k < 2; ++k) {
            const float s = k ? 1.0f : -1.0f;
            beams.push_back({body + side * (0.11f * s), body + side * (0.13f * s) - up * 0.95f, 0.075f, strap, 0.1f});
            beams.push_back({body + side * (0.24f * s) + up * 0.45f, body + side * (0.42f * s) + up * 0.05f, 0.055f, suit, 0.1f});
        }
    }
    fx.draw(state, hip, boxes, beams);
    if (traffic.on) traffic.draw(feet, rush.aim_vehicle, boxes);
    dummies.draw(body, props, boxes, beams);
    if (timed_age < 0.22f) { // A small star at the gear that let go
        const float t = timed_age / 0.22f, in = 0.10f + 0.35f * t, out = in + 0.30f * (1.0f - t);
        const CameraBasis view = camera_basis_from_yaw_pitch(cam_yaw_rad, 0.0f);
        for (int k = 0; k < 6; ++k) {
            const float a = kPi / 3.0f * static_cast<float>(k) + 0.3f;
            const Vec3  d = view.right * std::cos(a) + Vec3{0.0f, 0.0f, 1.0f} * std::sin(a);
            beams.push_back({hip[timed_side_] + d * in, hip[timed_side_] + d * out, 0.028f * (1.0f - t) + 0.006f, {0.80f, 1.0f, 0.72f}, 1.0f});
        }
    }
    if (course && run.at < PC_SPOTS - 1) { // Over the next platform
        const pc_spot_t& next = pc_spots[run.at + 1];
        boxes.push_back({kGearCourse + to_vec(next.pos) + Vec3{0.0f, 0.0f, 2.6f}, {0.3f, 0.3f, 0.3f}, 0.785f, {1.0f, 0.85f, 0.35f}, 1.0f});
    }
    if (on_machine_ && show_markers) { // Four corners round the machine a hook would go to
        for (const gm_vehicle_t& v : dummies.held()) {
            if (v.id != rush.aim_vehicle) continue;
            const Vec3  mid{v.pos[0], v.pos[1], v.pos[2] + v.half[2]}, to = normalize(mid - body + Vec3{1e-3f, 0.0f, 0.0f});
            const Vec3  side = normalize(Vec3{to.y, -to.x, 0.0f} + Vec3{1e-4f, 0.0f, 0.0f}), up = cross(side, to);
            const float far = length(mid - body), w = 1.25f * v.round, t = 1.25f * v.half[2], thick = 0.03f + 0.0022f * far;
            for (const float a : {-1.0f, 1.0f}) for (const float b : {-1.0f, 1.0f}) {
                const Vec3 corner = mid + side * (a * w) + up * (b * t);
                beams.push_back({corner, corner - side * (a * 0.45f * w), thick, {0.95f, 0.97f, 1.0f}, 1.0f});
                beams.push_back({corner, corner - up * (b * 0.45f * t), thick, {0.95f, 0.97f, 1.0f}, 1.0f});
            }
        }
    }
    for (int k = 0; k < 4 && show_markers; ++k) {
        if (!marks[k].on) continue;
        const float size = (0.12f + 0.006f * length(marks[k].at - body)) * (k < 2 ? 1.0f : 0.7f) * (on_machine_ ? 1.5f : 1.0f); // About the same size on screen
        boxes.push_back({marks[k].at, {size, size, size}, 0.785f, k < 2 ? kGearHookColor[k] : Vec3{0.95f, 0.95f, 0.95f}, 1.0f});
    }
}

void GearMode::step_marks(float dt) {
    const mg_hook_t* h = state.hook;
    Mark want[4];
    const bool one = h[0].aim_shared || h[1].aim_shared; // One place for the two
    for (int k = 0; k < 2; ++k) {
        if (h[k].phase != MG_HOOK_READY) continue;
        if (h[k].aim_valid && !one) want[k] = {to_vec(h[k].aim_point), true};
        if (h[k].aim_valid && one && !h[k].aim_shared) want[2] = {to_vec(h[k].aim_point), true};
    }
    if (h[0].phase == MG_HOOK_READY && h[1].phase == MG_HOOK_READY && (h[0].solo_valid || h[1].solo_valid)) {
        want[2] = {to_vec(h[h[0].solo_valid ? 0 : 1].solo_point), true};
        want[3] = {to_vec(h[1].solo_point), h[0].solo_valid && h[1].solo_valid && length(to_vec(h[1].solo_point) - want[2].at) > 0.5f};
    }
    const bool machine = dummies.on && rush.aim_vehicle && (dummies.chase ? rush.aim_vehicle < CH_CAR_ID : dummies.machine_aim); // In the chase the corners tell a cart from a car, which glows
    if ((traffic.on || dummies.carts || dummies.walkers || machine) && rush.aim_vehicle) { // A vehicle or a machine in the crosshair comes before any wall
        const Vec3 spot{rush.aim_spot[0], rush.aim_spot[1], rush.aim_spot[2]};
        const Vec3 to = spot - feet;
        const Vec3 side = normalize(Vec3{to.y, -to.x, 0.0f} + Vec3{1e-3f, 0.0f, 0.0f}); // Left mark left, right mark right
        want[2] = want[3] = {};
        for (int k = 0; k < 2; ++k) if (h[k].phase == MG_HOOK_READY) want[k] = {spot + (machine ? side : Vec3{1.0f, 0.0f, 0.0f}) * (k ? 0.4f : -0.4f), true};
    }
    const bool jumps = machine != on_machine_; // At once, so that it is seen
    on_machine_ = machine;
    const float ease = params.hook_spread > 0.0f && !jumps ? 1.0f - std::exp(-dt / 0.05f) : 1.0f;
    for (int k = 0; k < 4; ++k) {
        if (want[k].on && marks[k].on) want[k].at = marks[k].at + (want[k].at - marks[k].at) * ease; // Slides over to a new place
        marks[k] = want[k];
    }
}

void GearMode::camera(Vec3 forward, float base_fovy, Vec3& eye, float& fovy) const {
    const float rush = std::clamp(view_speed_ / 70.0f, 0.0f, 1.0f);
    fovy = std::min(112.0f, base_fovy + 18.0f * rush);
    if (first_person) {
        eye = feet + Vec3{0.0f, 0.0f, PhysicsWorld::kStandEyeHeight} + fx.camera_offset() * 0.5f + dummies.shake() * (0.5f * fx.camera_strength);
        return;
    }
    const Vec3 pivot = feet + Vec3{0.0f, 0.0f, 1.7f} + fx.camera_offset() + dummies.shake() * fx.camera_strength;
    if (cinematic()) {
        const float level = std::max(1e-4f, std::hypot(forward.x, forward.y));
        const Vec3  right{forward.y / level, -forward.x / level, 0.0f};
        const Vec3  up  = cross(right, forward);
        const Vec3  out = forward * (cine.back - 5.2f) + right * cine.side + up * cine.up + Vec3{0.0f, 0.0f, 0.75f};
        fovy = std::min(112.0f, base_fovy * cine.fov_scale);
        eye  = pivot + out * arm_;
        return;
    }
    const Vec3 arm   = forward * -(5.2f + 1.6f * rush) + Vec3{0.0f, 0.0f, 0.75f} + trail_;
    eye = pivot + arm * arm_;
}

} // namespace sb
