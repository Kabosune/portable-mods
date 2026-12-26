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
    std::set<std::string> keys;
    for (auto& c : webs::controls) {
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

    auto gym=GymMap::build();
    PhysicsWorld world;
    const Vec3 start{0,-1290,30.05f};
    CHECK(world.init(gym.static_mesh,start));
    WebMode w;
    w.reset(world,start);
    CHECK(w.verify_defaults());
    // Reference keeps the archive's untouched F/TUNE tables. Replay with the
    // settings bridge enabled on a second fresh VM, against the same world.
    struct Sample { Vec3 pos,vel; float radius,fov; bool attached; };
    for (int path=0;path<4;++path) {
        std::vector<Sample> baseline;
        float drift=0;
        for (int attempt=0;attempt<2;++attempt) {
            w.reference=attempt==0;
            const bool street=path==2;
            w.reset(world,street?Vec3{3,-1280,.05f}:start);
            auto aim=camera_basis_from_yaw_pitch(street?0:-.4f,street?-.06f:.25f);
            bool hooked=false, released=false, towed=false, anim=false, zoom=false;
            for (int i=0;i<120;i++) {
                bool down=i>=5 && i<(path==0?13:path==1?53:path==2?85:120);
                w.step(world,path==3?1.f/30:1.f/60,aim,path==1?.25f:0,path==1?.9f:0,down,false);
                CHECK(w.error.empty());
                if (hooked && !w.flight.attached) released=true;
                hooked |= w.flight.attached;
                towed |= w.tow;
                anim |= !w.clip.empty() && w.clip!="equip" && w.actor.state.ready;
                zoom |= w.fov>50.1f;
                if (path==0 && i==13) CHECK(w.flight.velocity.z>=12.99f);
                if (w.flight.attached && !w.lines.empty()) CHECK(length(w.lines.front().a-w.actor.bone(0))<.001f);
                if (!attempt) baseline.push_back({w.feet,w.flight.velocity,w.flight.radius,w.fov,w.flight.attached});
                else {
                    const auto& sample=baseline[i];
                    CHECK(sample.attached==w.flight.attached);
                    drift=std::max({drift,length(sample.pos-w.feet),length(sample.vel-w.flight.velocity),
                                    std::abs(sample.radius-w.flight.radius),std::abs(sample.fov-w.fov)});
                }
            }
            std::printf("path %d reference %d cast %d released %d tow %d clip %d zoom %d drift %.6g\\n",
                        path,w.reference,hooked,released,towed,anim,zoom,drift);
            CHECK(hooked && anim && zoom && (path==3 || released));
            CHECK(!street || towed);
            CHECK(drift<.01f);
        }
    }
    w.reference=false;
    const auto wall=camera_basis_from_yaw_pitch(-.4f,.25f);
    const auto sky=camera_basis_from_yaw_pitch(-.4f,1.55f);
    w.reset(world,start);
    for(int i=0;i<3;++i) w.step(world,.016f,wall,0,0,false,false);
    CHECK(w.target.hit);
    w.step(world,.016f,sky,0,0,false,false);
    w.paint(844,390);
    CHECK(!w.target.hit && w.marks.size()==1 && w.marks.back().alpha<.5f);
    w.step(world,.016f,wall,0,0,false,false);
    CHECK(w.target.hit);
    const Vec3 preview=w.target.point;
    for(auto size:{std::pair{1440,900},std::pair{844,390},std::pair{1688,780}}) {
        auto [width,height]=size;
        w.paint(width,height);
        CHECK(w.marks.size()==22 && w.marks.back().rect);
        const auto& dotMark=w.marks.back();
        const auto d=preview-w.eye;
        const float k=.5f*height/std::tan(.5f*w.fov*kDegToRad)/dot(d,wall.forward);
        CHECK(std::abs(dotMark.x+.5f*dotMark.u-(.5f*width+k*dot(d,wall.right)))<.01f);
        CHECK(std::abs(dotMark.y+.5f*dotMark.v-(.5f*height-k*dot(d,wall.up)))<.01f);
    }
    w.step(world,.016f,wall,0,0,true,false);
    CHECK(w.flight.attached && length(w.flight.anchor-preview)<.01f);
    w.paint(1440,900);
    CHECK(!w.target.hit);
    for(auto& m:w.marks) CHECK(!m.rect);
    bool zoomedPreview=false, assisted=false;
    for(int i=0;i<180;++i) {
        if(i==105 || i==172) w.switchCamera=true;
        auto view=camera_basis_from_yaw_pitch(-.4f+.005f*std::max(i-100,0),.25f);
        w.step(world,1.f/60,view,0,0,false,false);
        if(w.flight.remaining>0) CHECK(!w.target.hit);
        if(!w.target.hit) continue;
        w.paint(844,390);
        CHECK(!w.marks.empty() && w.marks.back().rect);
        const auto& m=w.marks.back();
        const Vec3 d=w.target.point-w.eye;
        const float k=195.f/std::tan(.5f*w.fov*kDegToRad)/dot(d,view.forward);
        CHECK(std::abs(m.x+m.u*.5f-422-k*dot(d,view.right))<.01f);
        CHECK(std::abs(m.y+m.v*.5f-195+k*dot(d,view.up))<.01f);
        zoomedPreview |= w.fov>50.1f;
        assisted |= std::abs(m.x+m.u*.5f-422)>1.f;
    }
    CHECK(zoomedPreview);
    CHECK(assisted);
    w.reset(world,start); w.settings.range=8;
    const auto basis=camera_basis_from_yaw_pitch(-.4f,.25f);
    w.step(world,.016f,basis,0,0,true,false);
    CHECK(!w.flight.attached);
    w.reset_settings();
    w.step(world,.016f,basis,0,0,false,false);
    w.step(world,.016f,basis,0,0,true,false);
    CHECK(w.flight.attached);
    w.switchCamera=true;
    w.step(world,.016f,basis,0,0,true,false);
    CHECK(!w.camera);
    w.reset_settings();
    w.step(world,.016f,basis,0,0,true,false);
    CHECK(w.camera);
    w.reset(world,{3,-1280,.05f});
    const auto avenue=camera_basis_from_yaw_pitch(0,-.06f);
    w.step(world,.016f,avenue,0,0,true,false);
    CHECK(w.tow);
    w.vehicle=false;
    w.step(world,.016f,avenue,0,0,true,false);
    CHECK(!w.flight.attached);
    w.reset(world,start);
    w.ladder=true;
    w.step(world,.016f,basis,0,0,true,false);
    CHECK(!w.flight.attached);
    w.ladder=false;
    w.step(world,.016f,basis,0,0,false,false);
    w.step(world,.016f,basis,0,0,true,false);
    CHECK(w.flight.attached);
    w.close();
    CHECK(w.error.empty());
    std::puts("Web Swing checks passed");
}
