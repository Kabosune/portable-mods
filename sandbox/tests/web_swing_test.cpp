#include "sandbox_settings.h"
#include "web_mode.h"
#include <cstdio>
#include <fstream>
#include <set>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#expr); return 1; } } while (0)

int main() {
    using namespace sb;
    SandboxSettings original{}, loaded{};
    const webs::Settings p{};
    CHECK(p.range == 48 && p.assistRange == 35 && p.shortest == 5 && p.longest == 80);
    CHECK(p.gravity == 18 && p.pull == 110 && p.speed == 21 && p.extra == 6);
    CHECK(p.keep == .85f && p.lift == 13 && p.tap == .3f && p.cooldown == 1.5f);
    // Independent expected values from the GTA ZIP settings, in control display order.
    constexpr float source[] = {
        48,35,3,6,4, 5,80,2.2f,2,.65f, 110,5,1.5f,18,6,
        21,6,30,22,22,30,1.5f,.25f,60,22, 6.4f,2,5,8, .3f,13,.85f,1.5f,100
    };
    static_assert(std::size(source) == std::size(webs::controls));
    int index = 0;
    std::set<std::string> keys;
    for (auto& c : webs::controls) {
        CHECK(p.*c.field == source[index++]);
        CHECK(keys.insert(c.key).second);
        CHECK(p.*c.field >= c.low && p.*c.field <= c.high);
        original.web.*c.field = c.high;
    }
    original.rope_fx_camera = .73f;
    const char* file = "web_swing_test_tmp.ini";
    CHECK(save_sandbox_settings_file(file,original));
    CHECK(load_sandbox_settings_file(file,loaded));
    for (auto& c : webs::controls) CHECK(loaded.web.*c.field == c.high);
    loaded.web = {};
    for (auto& c : webs::controls) CHECK(loaded.web.*c.field == p.*c.field);
    CHECK(loaded.rope_fx_camera == .73f && loaded.rope_preset == original.rope_preset);
    std::ofstream(file) << "web_gravity=-5\nweb_speed=nan\nrope_fx_volume=0.4\n";
    CHECK(load_sandbox_settings_file(file,loaded));
    std::remove(file);
    CHECK(loaded.web.gravity == 1 && loaded.web.speed == 21 && loaded.rope_fx_volume == .4f);

    using Flight = webs::Flight<Vec3>;
    const Vec3 forward{0,1,0}, right{1,0,0}, start{0,0,30};
    Flight f;
    f.cast(p,start,{10,25,45},-right,right,true);
    CHECK(f.attached && f.velocity.z == 6 && f.remaining == 1.5f);
    CHECK(std::abs(f.pivot.x - 2.8f) < .001f);
    const float h = 1.f/120;
    auto tick = [&](Flight& state, const webs::Settings& s, bool down, float x, float y) {
        state.step(s,h,start,forward,right,x,y,down,false,false);
    };
    auto tap = f;
    for (int i=0;i<35;i++) tick(tap,p,true,0,0);
    tick(tap,p,false,0,0);
    CHECK(!tap.attached && tap.velocity.z > 12 && tap.remaining > 1);
    for (int i=36;i<180;i++) tick(tap,p,false,0,0);
    CHECK(tap.remaining < .00001f);
    auto tuned = p;
    tuned.turn = 0;
    auto left = f, neutral = f;
    tick(left,p,true,-1,0);
    tick(neutral,tuned,true,-1,0);
    CHECK(left.velocity.x < neutral.velocity.x);
    auto hold = f;
    for (int i=0;i<36;i++) tick(hold,p,true,0,1);
    tick(hold,p,false,0,0);
    CHECK(!hold.attached && hold.velocity.z < 12 && hold.velocity.y > 0);
    Vec3 feet = start;
    for (int i=0;i<2400;i++) {
        f.step(p,h,feet,forward,right,0,0,true,false,false);
        feet = feet + f.velocity*h;
        CHECK(f.attached && std::isfinite(length(feet)) && f.radius >= p.shortest);
    }
    CHECK(length(f.velocity) < .1f && length(f.pivot-feet) < 5.1f);
    Flight skid;
    skid.velocity = forward * 14.f;
    skid.step(p,h,start,forward,right,0,0,false,true,true);
    CHECK(skid.velocity.y > 12 && skid.velocity.z == 5);

    // Synthetic wall and collision-free host exercise aim, input edges and frame subdivision.
    struct Wall {
        CharacterMoveResult player{};
        RaycastHit raycast_world(Vec3 origin, Vec3 dir, float reach) const {
            const float d = (25-origin.y)/dir.y;
            return {d <= reach,d,origin+dir*d,{0,-1,0}};
        }
        CharacterMoveResult query_character_state() const { return player; }
        CharacterMoveResult step_character(Vec3 v,float dt,bool,bool,bool) {
            player.feet_pos = player.feet_pos + v*dt;
            player.velocity = v;
            return player;
        }
    } wall;
    WebMode mode;
    const auto basis = camera_basis_from_yaw_pitch(0,.45f);
    mode.settings.range = 20;
    CHECK(!mode.aim(wall,basis).hit);
    mode.settings = {};
    CHECK(mode.aim(wall,basis).hit);
    for (int i=0;i<6;i++) mode.step(wall,1.f/30,basis,0,1,true,false);
    CHECK(mode.flight.attached && std::abs(mode.flight.elapsed-.2f) < .0001f);
    mode.step(wall,h,basis,0,0,false,false);
    CHECK(!mode.flight.attached && mode.flight.velocity.z > 12);
    mode.step(wall,h,basis,0,0,true,false);
    CHECK(!mode.flight.attached);
    std::puts("Web Swing checks passed");
}
