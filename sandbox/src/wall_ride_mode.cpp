#include "wall_ride_mode.h"

#include "movement_audio.h"
#include "physics_world.h"

#include <algorithm>
#include <cmath>

namespace sb {

namespace {

constexpr Vec3  kArea{-1500.0f, 0.0f, 0.0f};
constexpr float kChest  = 0.9f;
constexpr float kRadius = PhysicsWorld::kPlayerRadius;

Vec3 flat(Vec3 v) { return {v.x, v.y, 0.0f}; }
Vec3 toward(Vec3 from, Vec3 to, float step) {
    const Vec3  d = to - from;
    const float l = length(d);
    return l <= step ? to : from + d * (step / l);
}
constexpr Vec3 at(float x, float y, float z = 0.05f) { return {kArea.x + x, kArea.y + y, z}; }

constexpr WallRideStation kStations[kWallRideStations] = {
    {"1  Long wall", "Jump beside the wall, hold Jump to ride, let go to jump off", at(1.0f, 0.0f), 0.0f, at(2.5f, 6.0f, 9.2f)},
    {"2  Outside corners", "Ride round the block without letting go", at(39.0f, 0.0f), 0.0f, at(48.0f, 6.0f, 9.2f)},
    {"3  Inside corners", "Ride into the corner and carry on along the next wall", at(91.0f, 0.0f), 0.0f, at(86.0f, 26.0f, 9.2f)},
    {"4  Curved wall", "24 sides on the near tower, 8 on the far one", at(119.5f, 0.0f), 0.0f, at(127.5f, 14.0f, 9.2f)},
    {"5  Facing walls", "Jump from wall to wall without touching the floor", at(160.0f, 0.0f), 0.0f, at(160.0f, 4.0f, 9.2f)},
    {"6  Wall to ledge", "Ride, jump off the wall and land on the green ledge", at(201.0f, 0.0f), 0.0f, at(196.0f, 18.0f, 6.0f)},
    {"7  Narrow gap", "Climb: jump back and forth between two close walls", at(230.0f, 0.0f), 0.0f, at(230.0f, 5.0f, 14.5f)},
};

} // namespace

const WallRideStation& wall_ride_station(int i) { return kStations[std::clamp(i, 0, kWallRideStations - 1)]; }

const std::vector<WallRideHostSetting>& wall_ride_host_settings() {
    static const std::vector<WallRideHostSetting> rows{
        {"move_speed", "Run speed", "m/s", "Speed on the floor, and what air steering aims for.", &WallRideHost::move_speed, 1.0f, 15.0f},
        {"jump_height", "Floor jump height", "m", "Height of a normal jump.", &WallRideHost::jump_height, 0.2f, 4.0f},
        {"gravity", "Gravity", "m/s2", "How fast you fall. Off while riding.", &WallRideHost::gravity, 1.0f, 30.0f},
        {"air_accel", "Air steering", "m/s2", "How fast you can change direction in the air.", &WallRideHost::air_accel, 0.0f, 60.0f},
        {"air_drag", "Air slowdown", "m/s2", "Speed lost in the air above twice the run speed.", &WallRideHost::air_drag, 0.0f, 30.0f},
        {"ground_accel", "Floor grip", "m/s2", "How fast you start and stop on the floor.", &WallRideHost::ground_accel, 5.0f, 200.0f},
        {"attach_delay", "Catch delay", "s", "Time in the air before a wall is caught, so a jump beside it gains some height.", &WallRideHost::attach_delay, 0.0f, 0.5f},
        {"lean", "Camera lean", "deg", "How far the view tilts away from the wall. 0 is off.", &WallRideHost::lean_deg, 0.0f, 20.0f},
    };
    return rows;
}

void add_wall_ride_area(MeshData& m) {
    const Vec3 floor{0.34f, 0.37f, 0.42f}, wall{0.30f, 0.52f, 0.62f}, band{0.94f, 0.72f, 0.24f}, pad{0.88f, 0.90f, 0.94f};
    const Vec3 ledge{0.30f, 0.68f, 0.38f};
    // Walls touch the floor and have a flush band at the top, so nothing sticks out to catch a rider
    const auto block = [&](float x0, float x1, float y0, float y1, float top, Vec3 col) {
        const Vec3 half{(x1 - x0) * 0.5f, (y1 - y0) * 0.5f, 0.0f};
        const auto part = [&](float z0, float z1, Vec3 c, float grid) {
            m.add_box(at((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f), {half.x, half.y, (z1 - z0) * 0.5f}, c, grid);
        };
        part(0.0f, top - 0.6f, col, 1.0f);
        part(top - 0.6f, top, band, 0.0f);
    };
    const auto tower = [&](float x, float y, float radius, int sides, Vec3 col) {
        const float half_side = radius * std::tan(kPi / static_cast<float>(sides));
        for (int i = 0; i < sides; ++i) {
            const float a = static_cast<float>(i) * 2.0f * kPi / static_cast<float>(sides);
            for (int top = 0; top < 2; ++top) {
                const float z0 = top ? 7.4f : 0.0f, z1 = top ? 8.0f : 7.4f;
                m.add_box(at(x + (radius - 0.3f) * std::cos(a), y + (radius - 0.3f) * std::sin(a), (z0 + z1) * 0.5f),
                          {0.3f, half_side, (z1 - z0) * 0.5f}, top ? band : col, top ? 0.0f : 1.0f, a);
            }
        }
    };

    m.add_box(at(115.0f, 28.0f, -0.5f), {145.0f, 48.0f, 0.5f}, floor, 0.5f);
    for (const WallRideStation& s : kStations) m.add_box({s.spawn.x, s.spawn.y, 0.01f}, {1.5f, 1.5f, 0.01f}, pad, 0.0f);

    block(2.0f, 3.0f, 3.0f, 68.0f, 8.0f, wall);                 // 1: 65 m straight
    block(40.0f, 56.0f, 3.0f, 19.0f, 8.0f, wall);               // 2: four outside corners
    block(92.0f, 93.0f, 3.0f, 26.0f, 8.0f, wall);               // 3: right side, end and left side of a court
    block(79.0f, 93.0f, 26.0f, 27.0f, 8.0f, wall * 0.88f);
    block(79.0f, 80.0f, 3.0f, 26.0f, 8.0f, wall);
    tower(127.5f, 14.0f, 7.5f, 24, wall);                       // 4
    tower(127.5f, 42.0f, 7.5f, 8, wall);
    for (int i = 0; i < 4; ++i) {                               // 5: right, left, right, left
        const float y = 3.0f + 14.0f * static_cast<float>(i);
        if (i % 2 == 0) block(162.2f, 163.2f, y, y + 16.0f, 8.0f, wall);
        else            block(156.8f, 157.8f, y, y + 16.0f, 8.0f, wall * 0.88f);
    }
    block(202.0f, 203.0f, 3.0f, 30.0f, 8.0f, wall);             // 6
    m.add_box(at(196.0f, 21.0f, 1.0f), {3.0f, 9.0f, 1.0f}, ledge, 1.0f);
    block(231.6f, 232.6f, 3.0f, 40.0f, 14.0f, wall);            // 7
    block(227.4f, 228.4f, 3.0f, 40.0f, 14.0f, wall * 0.88f);
}

void WallRideMode::enter(PhysicsWorld& phys) {
    active = true;
    top_speed = 0.0f;
    attaches = turns = jumps = drops = 0;
    respawn(phys);
}

void WallRideMode::go_to(PhysicsWorld& phys, int section) {
    station = ((section % kWallRideStations) + kWallRideStations) % kWallRideStations;
    respawn(phys);
}

void WallRideMode::respawn(PhysicsWorld& phys) {
    phys.teleport_player(wall_ride_station(station).spawn);
    const CharacterMoveResult c = phys.query_character_state();
    feet      = c.feet_pos;
    on_floor  = c.on_ground;
    vel       = {};
    state     = {};
    chain     = 0;
    lean      = 0.0f;
    air_time_ = 0.0f;
    for (Face& f : faces_) f = {};
}

float WallRideMode::speed() const { return length(flat(vel)); }

const char* WallRideMode::state_name() const {
    if (riding()) return state.gap > 0.0f ? "Wall ending" : "Riding";
    if (on_floor) return "Floor";
    return state.lock > 0.0f ? "Air, walls off" : "Air";
}

float WallRideMode::same_wall_left() const {
    if (riding() || !state.last_wall) return 0.0f;
    const Vec3 from{state.exit_position.x, state.exit_position.y, state.exit_position.z};
    return std::max(0.0f, config.reattach_distance - length(feet - from));
}

const WallRideMode::Face* WallRideMode::face(unsigned id) const {
    for (const Face& f : faces_) if (id && f.id == id) return &f;
    return nullptr;
}

// The same number for everything in one plane, so a wall built from several boxes is one wall.
unsigned WallRideMode::face_id(Vec3 normal, Vec3 point) {
    for (const Face& f : faces_) {
        if (f.id && dot(f.normal, normal) > 0.9995f && std::fabs(dot(point - f.point, f.normal)) < 0.05f) return f.id;
    }
    // The wall being ridden and the one just left must keep their numbers
    while (faces_[next_slot_].id && (faces_[next_slot_].id == state.wall || faces_[next_slot_].id == state.last_wall)) next_slot_ = (next_slot_ + 1) % 4;
    const unsigned id = next_face_++;
    faces_[next_slot_] = {id, normal, point};
    next_slot_ = (next_slot_ + 1) % 4;
    return id;
}

bool WallRideMode::find_wall(const PhysicsWorld& phys, float h, Vec3& normal, Vec3& point) const {
    const Vec3 chest = feet + Vec3{0.0f, 0.0f, kChest};
    const auto cast = [&](Vec3 from, Vec3 dir, float reach) {
        const RaycastHit hit = phys.raycast_world(from, dir, reach);
        if (!hit.hit || length(flat(hit.normal)) < 0.4f || dot(hit.normal, dir) >= 0.0f) return false;
        normal = hit.normal;
        point  = hit.point;
        return true;
    };
    const auto away = [&] { return dot(chest - point, normal); }; // From the plane that was hit

    if (!riding()) {
        float best = kRadius + 0.30f;
        Vec3  n{}, p{};
        for (int i = 0; i < 16; ++i) {
            const float a = static_cast<float>(i) * kPi / 8.0f;
            if (cast(chest, {std::cos(a), std::sin(a), 0.0f}, best * 1.05f) && away() < best) {
                best = away();
                n = normal;
                p = point;
            }
        }
        normal = n;
        point  = p;
        return length(n) > 0.5f;
    }

    const Vec3  n{state.normal.x, state.normal.y, 0.0f};
    const Vec3  along = Vec3{-n.y, n.x, 0.0f} * (state.speed < 0.0f ? -1.0f : 1.0f);
    const float reach = kRadius + 0.45f;
    // Inside corner: something ahead that the body is about to touch
    if (cast(chest, along, 3.0f) && dot(normal, n) < 0.999f && away() < kRadius + 0.10f + std::fabs(state.speed) * h) return true;
    if (cast(chest, n * -1.0f, reach)) return true;
    // Just past a corner the wall starts a little further on
    if (cast(chest + along * (kRadius + 0.30f), n * -1.0f, reach) && dot(normal, n) > 0.9f) return true;
    // Outside corner: look back at the face round the edge. Keep the old one until the body is clear of it.
    const Face* now = face(state.wall);
    if (!now) return false;
    const float depth = dot(chest - now->point, now->normal) + 0.15f;
    if (!cast(chest - n * depth, along * -1.0f, 1.5f) || dot(normal, along) < 0.2f) return false;
    if (away() < kRadius + 0.02f) {
        normal = now->normal;
        point  = now->point;
    }
    return true;
}

void WallRideMode::walk_or_fly(Vec3 wish, bool jump, float h) {
    Vec3 v = flat(vel);
    if (on_floor) {
        v     = toward(v, wish * host.move_speed, host.ground_accel * h);
        vel.z = 0.0f;
        if (jump) {
            vel.z    = std::sqrt(2.0f * host.gravity * host.jump_height);
            on_floor = false;
        }
    } else {
        const float had = length(v);
        if (length(wish) > 0.05f) {
            // Steering turns the flight and builds up to run speed, but never adds more
            const bool turning = dot(wish, v) > 0.0f;
            v = toward(v, wish * std::max(had, host.move_speed), host.air_accel * h);
            const float now = length(v);
            const float want = turning ? std::max(now, had) : now;
            if (now > 0.01f) v = v * (std::min(want, std::max(had, host.move_speed)) / now);
        }
        const float over = length(v) - 2.0f * host.move_speed;
        if (over > 0.0f) v = v * (1.0f - std::min(over, host.air_drag * h) / length(v));
        vel.z -= host.gravity * h;
    }
    vel.x = v.x;
    vel.y = v.y;
}

void WallRideMode::step(PhysicsWorld& phys, const WallRideFrameInput& in, float dt, float cam_yaw_rad, MovementAudio& audio) {
    if (!(dt > 0.0f)) return;
    wr_sanitize(&config); // The menu and the settings file can hold anything
    const CameraBasis cam = camera_basis_from_yaw_pitch(cam_yaw_rad, 0.0f);
    Vec3 wish = cam.right * in.move_x + cam.forward * in.move_y;
    if (length(wish) > 1.0f) wish = normalize(wish);

    const int   parts = std::max(1, static_cast<int>(std::ceil(dt * 120.0f - 0.01f)));
    const float h     = dt / static_cast<float>(parts);
    for (int i = 0; i < parts; ++i) {
        const bool jump = in.jump_pressed && i == 0;
        air_time_ = on_floor ? 0.0f : air_time_ + h;

        WRInput wi{};
        wi.position     = {feet.x, feet.y, feet.z};
        wi.velocity     = {vel.x, vel.y, vel.z};
        wi.wish         = {wish.x, wish.y, 0.0f};
        wi.grounded     = on_floor;
        wi.held         = in.jump_held && (riding() || air_time_ >= host.attach_delay);
        wi.jump_pressed = in.hop_pressed && i == 0;
        wi.cancel       = in.drop_held;
        Vec3 normal{}, point{};
        if (!on_floor && (riding() || wi.held) && find_wall(phys, h, normal, point)) {
            wi.wall   = face_id(normal, point);
            wi.normal = {normal.x, normal.y, normal.z};
        }
        const WROutput out = wr_step(&state, &config, &wi, h);

        Vec3 want;
        bool rose = false;
        if (out.override_velocity) {
            vel  = {out.velocity.x, out.velocity.y, out.velocity.z};
            want = vel;
            // Stay close to the wall: the module only knows its direction
            if (const Face* f = face(state.wall)) {
                const float off = kRadius + 0.03f - dot(feet + Vec3{0.0f, 0.0f, kChest} - f->point, f->normal);
                want = want + Vec3{state.normal.x, state.normal.y, 0.0f} * std::clamp(off / h, -4.0f, 4.0f);
            }
        } else {
            const bool floor_jump = jump && on_floor;
            walk_or_fly(wish, floor_jump, h);
            rose = floor_jump;
            want = vel;
            if (floor_jump) audio.play(MoveSound::Jump, 0.5f);
        }

        const bool airborne = !on_floor;
        const CharacterMoveResult moved = phys.step_character(want, h, false, airborne, airborne);
        feet = moved.feet_pos;
        const float fell = vel.z;
        vel = vel + (moved.velocity - want);
        if (riding()) { // Only the push that keeps the player on the wall can be left here
            const Vec3 n{state.normal.x, state.normal.y, 0.0f};
            vel = vel - n * dot(vel, n);
        }
        const bool was_floor = on_floor;
        on_floor = moved.on_ground && !rose && vel.z < 0.5f;
        if (on_floor && !was_floor) {
            audio.play(MoveSound::Land, std::clamp(-fell / 12.0f, 0.1f, 1.0f));
            chain = 0;
        }

        if (out.events & WR_ATTACH) {
            ++attaches;
            audio.play(MoveSound::WallRunStart, 0.6f);
        }
        if (out.events & WR_TURN) ++turns;
        if (out.events & WR_JUMP) {
            ++jumps;
            ++chain;
            audio.play(MoveSound::WallJump, 0.7f);
        } else if (out.events & WR_DETACH) {
            ++drops;
        }
    }

    top_speed = std::max(top_speed, speed());
    if (riding()) {
        step_sound_ += speed() * dt;
        if (step_sound_ > 2.2f) {
            step_sound_ = 0.0f;
            audio.play(MoveSound::WallStep, 0.4f);
        }
    }
    const float side = riding() ? dot(Vec3{state.normal.x, state.normal.y, 0.0f}, cam.right) : 0.0f; // + : wall on the left
    lean += (side * host.lean_deg * kDegToRad - lean) * (1.0f - std::exp(-12.0f * dt));
    if (feet.z < -10.0f) respawn(phys); // Off the edge of the area
}

} // namespace sb
