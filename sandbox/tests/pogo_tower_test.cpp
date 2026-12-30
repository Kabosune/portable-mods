#include "pogo_mode.h"
#include "player_rig.h"
#include <cstdio>
using namespace sb;
// Route waypoints are world-space, but the player's stick rotates with the view.
static void steer(const PogoMode& pg, PogoFrameInput& in) {
    float a=pg.fps_yaw_rad(), x=in.move_x, y=in.move_y;
    in.move_x=x*std::cos(a)+y*std::sin(a);
    in.move_y=y*std::cos(a)-x*std::sin(a);
}
int main() {
    PlayerRig rig;
    if (!rig.load()) return 22;
    auto rest=rig.mesh.vertices;
    int eyes=0;
    float low=10,high=-10;
    for (const auto& v:rest) {
        if (v.color[0]<.01f && v.pos[2]>1) ++eyes;
        low=std::min(low,v.pos[2]);
        high=std::max(high,v.pos[2]);
    }
    printf("Rig %zu vertices, eyes %d, idle z %.3f to %.3f\n",rest.size(),eyes,low,high);
    if (!eyes || std::abs(low)>.1f || std::abs(high-1.8f)>.1f) return 23;
    PlayerMotion anim;
    for (int i=0;i<=PlayerMotion::Flip;++i) {
        anim.play(PlayerMotion::Clip(i));
        anim.time=.18f;
        rig.pose(anim);
        float delta=0;
        for (size_t j=0;j<rest.size();++j)
            for (int a=0;a<3;++a)
                delta+=std::abs(rest[j].pos[a]-rig.mesh.vertices[j].pos[a]);
        if (!(delta>.1f && std::isfinite(delta))) return 24;
    }
    anim={};
    anim.tick(.01f,false,true,false,false);
    anim.tick(.4f,false,true,false,false);
    if (anim.clip!=PlayerMotion::Dive) return 25;
    anim.tick(.01f,false,false,false,false);
    if (anim.clip!=PlayerMotion::Miss || anim.hits || anim.misses!=1) return 26;
    PhysicsWorld world;
    // Recorded at 60 Hz in Prism on 477a0f9, including 20 ticks of forward input.
    struct Arc { int held, ticks; float peak, y; };
    for (Arc arc : {Arc{1,52,3.40556f,-.706f},Arc{12,67,5.89444f,-.12183f},Arc{60,89,8.95f,.171f}}) {
        PogoMode pg;
        pg.active=true;
        pg.start_spar();
        float peak=0;
        for (int i=0;i<arc.ticks;++i) {
            PogoFrameInput in{0,i<20 ? 1.f : 0.f};
            if (i<arc.held) in.held=PA_BTN_JUMP;
            pg.step(world,in,1.f/60);
            peak=std::max(peak,pg.feet.z);
            if (pg.on_floor!=(i+1==arc.ticks)) return 40;
        }
        if (std::abs(peak-arc.peak)>.001f || std::abs(pg.feet.y-arc.y)>.001f) return 41;
    }
    {
        PogoMode pg;
        pg.active=true;
        pg.start_spar();
        pg.step(world,{0,0,PA_BTN_JUMP},1.f/120);
        pg.step(world,{},1.f/120);
        float peak=0;
        for (int i=0;i<51;++i) {
            pg.step(world,{},1.f/60);
            peak=std::max(peak,pg.feet.z);
        }
        if (!pg.on_floor || std::abs(peak-3.40556f)>.001f) return 42;
        pg.start_spar();
        for (int i=0;i<30;++i) pg.step(world,{1,0},1.f/60);
        float yaw=pg.state.cam_yaw_deg;
        if (yaw>=-2) return 43;
        pg.step(world,{-1,0,0,0,0,-20,0},1.f/60);
        float manual=pg.state.cam_yaw_deg;
        for (int i=0;i<10;++i) pg.step(world,{-1,0},1.f/60);
        if (manual<=yaw || pg.state.cam_yaw_deg!=manual) return 44;
        for (int i=0;i<40;++i) pg.step(world,{-1,0},1.f/60);
        if (pg.state.cam_yaw_deg<=manual) return 45;
    }
    PogoMode foundry;
    foundry.active=true;
    auto run=[&](int frames,uint32_t buttons,float forward=0) {
        while (frames--) foundry.step(world,{0,forward,buttons},1.f/60);
    };
    auto& keeper=foundry.spar;
    foundry.start_spar(1);
    run(31,0,1);
    run(100,PA_BTN_JUMP,1);
    if (!foundry.on_floor || foundry.feet.y<4) return 30;
    foundry.start_spar(2);
    run(90,0,1);
    if (keeper.room!=2 || foundry.feet.y>0) return 31;
    keeper.shell=0;
    foundry.feet={0,9.5f,0};
    foundry.on_floor=true;
    run(1,0);
    if (keeper.room!=3 || !foundry.shortcut) return 32;
    keeper.phase=Spar::Recover;
    keeper.left=2;
    keeper.core={0,-2,1};
    run(42,PA_BTN_COMBO);
    if (keeper.shell!=34 || foundry.swings!=1 || keeper.charge!=1) return 33;
    keeper.life=3;
    keeper.charge=3;
    run(25,PA_BTN_DIVE);
    keeper.hurt();
    if (keeper.focus || keeper.life!=2) return 34;
    run(60,PA_BTN_DIVE);
    if (keeper.life!=3 || keeper.charge) return 35;
    foundry.start_spar(3);
    run(3600,0);
    if (keeper.life) return 36;
    foundry.start_spar(3);
    run(1,PA_BTN_LOCK_ON);
    for (int i=0;i<5400 && !keeper.over();++i) {
        bool dodge=(keeper.phase==Spar::Aim || keeper.phase==Spar::Charge || keeper.phase==Spar::Mark) && keeper.left<.055f;
        run(1,dodge ? PA_BTN_DASH : i%21==0 ? PA_BTN_COMBO : 0,
            Spar::distance(foundry.feet-keeper.core)>1.6f ? 1.f : 0.f);
    }
    printf("Keeper %d HP, life %d\n",keeper.shell,keeper.life);
    if (!foundry.medal || keeper.shell || !keeper.life) return 37;
    foundry.start_spar(3);
    if (keeper.shell!=36 || keeper.life!=5 || keeper.charge || foundry.swings) return 38;
    for (int preset=0;preset<2;++preset) {
        PogoMode duel;
        duel.active=true;
        duel.set_preset((pa_preset_id_t)preset);
        duel.start_spar();
        auto& s=duel.spar;
        auto advance=[&](int frames,uint32_t held,float forward=0) {
            PogoFrameInput in;
            in.held=held;
            in.move_y=forward;
            while (frames--) duel.step(world,in,1.f/60);
        };
        advance(1,PA_BTN_LOCK_ON);
        if (!duel.state.locked || s.core.x==0) return 10;
        for (int i=0;i<45;++i) {
            advance(1,0);
            Vec3 eye,right,up,forward;
            float fov;
            duel.camera(world,eye,right,up,forward,fov);
            if (eye.z<1 || forward.z>=0) return 39;
        }
        advance(115,0);
        if (s.life!=4 || s.phase!=Spar::Recover || s.grace<=0) return 11;
        advance(3600,0);
        if (s.life || !s.over()) return 12;
        duel.start_spar();
        if (s.over() || s.life!=5 || s.shell!=18) return 13;
        for (bool pulse : {false,true}) {
            Spar dodge;
            dodge.nextPulse=pulse;
            dodge.left=.001f;
            dodge.tick({},false,.01f);
            if (dodge.phase!=(pulse ? Spar::Charge : Spar::Aim)) return 14;
            for (int i=0;i<135;++i)
                dodge.tick(pulse ? Vec3{0,0,2} : Vec3{4,0,0},false,.01f);
            if (dodge.life!=5 || dodge.phase!=Spar::Recover) return 15;
        }
        Spar pulse;
        pulse.phase=Spar::Pulse;
        pulse.left=.22f;
        pulse.tick({},true,.016f);
        if (pulse.life!=5) return 18;
        pulse.tick({},false,.016f);
        pulse.tick({},false,.016f);
        if (pulse.life!=4 || pulse.grace<=0) return 19;
        // Approach with lock, then use separate slash presses to victory.
        advance(1,PA_BTN_LOCK_ON);
        for (int frame=0;frame<1800 && !s.over();++frame)
            advance(1,frame%22==0 ? PA_BTN_COMBO : 0,Spar::distance(duel.feet-s.core)>2 ? 1.f : 0.f);
        printf("%s Prism life %d shell %d\n",pa_preset_name(duel.preset),s.life,s.shell);
        if (s.shell || !s.life) return 16;
        duel.start_spar();
        s.phase=Spar::Recover;
        s.left=2;
        s.core={0,-2,1};
        duel.on_floor=false;
        duel.feet.z=2;
        advance(90,PA_BTN_ATTACK);
        if (duel.pogo_total==0 || s.shell!=14) return 17;
    }
    for (int preset=0;preset<2;++preset) {
        PogoMode pg;
        pg.active=true;
        pg.set_preset((pa_preset_id_t)preset);
        pg.start_tower(false,true);
        auto& t=pg.tower;
        // Crossing a locked arch must not save, even with all six hits but no dash.
        for (int gate : {0,2}) {
            TowerRun skip=t;
            skip.gate=gate;
            skip.strikes=gate ? 6 : 0;
            skip.ferry=gate!=0;
            Vec3 pos=skip.checkpoint(gate+1), vel{0,0,-1};
            bool landed=false;
            skip.move(pos,vel,landed,1.f/60);
            if (landed || skip.gate!=gate) return 9;
        }
        int pause=0;
        for (int frame=0;frame<3600 && !t.finished();++frame) {
            Vec3 target=t.strikes==6 ? t.checkpoint(t.gate+1) :
                (t.strikes==3 && !t.ferry ? t.shelves[2*t.gate+1].top :
                 pg.posts[t.gate*6+t.strikes].center);
            Vec3 d=target-pg.feet;
            PogoFrameInput in;
            in.held=PA_BTN_JUMP;
            if (!pg.on_floor && pg.state.vel[1]<=0 && d.z>=-3.1f && Spar::distance(d)<2.1f) in.held|=PA_BTN_ATTACK;
            in.move_x=std::clamp(d.x*.42f,-.85f,.85f);
            in.move_y=std::clamp(d.y*.45f,0.f,1.f);
            if (t.gate>=2 && t.strikes==6 && !t.dashed && pg.state.vel[1]<4)
                in.held|=PA_BTN_DASH;
            if (pause>0) { --pause; in={}; }
            bool ground=pg.on_floor;
            int old=t.strikes;
            steer(pg,in);
            pg.step(world,in,1.f/60);
            if (!ground && pg.on_floor) pause=12;
            if (t.strikes>old && (pg.motion.hits!=unsigned(pg.hit_total) ||
                pg.motion.clip!=PlayerMotion::Tuck+(pg.hit_total-1)%3)) return 27;
            if (old==6 && !t.strikes)
                printf("%s Crown arch %d %.2fs hits %d\n",pa_preset_name(pg.preset),t.gate,t.elapsed,pg.hit_total);
            if (pg.feet.z<target.z-8) return 7;
        }
        if (!t.finished() || pg.hit_total!=24) return 8;
        pg.start_tower(false,true);
        PogoFrameInput straight;
        straight.move_y=1;
        straight.held=PA_BTN_JUMP|PA_BTN_ATTACK;
        for (int i=0;i<300;++i) pg.step(world,straight,1.f/60);
        if (t.gate!=0) return 20;
        t.gate=2;
        t.ferry=t.dashed=true;
        t.strikes=6;
        pg.retry();
        if (pg.feet.z!=96 || t.ferry || t.dashed || t.strikes) return 21;
    }
    for (int preset=0; preset<2; ++preset) for (int fast=0; fast<=1; ++fast) {
        PogoMode pg;
        pg.active = true;
        pg.set_preset((pa_preset_id_t)preset);
        float rise = pg.bounce_height(pg.params.pogo_velocity);
        if (!(rise>5 && rise<6 && pg.bounce_height(25)>rise)) return 6;
        pg.start_tower(true);
        auto& t = pg.tower;
        int pause = 0;
        for (int frame=0; frame<1800 && !t.finished(); ++frame) {
            PogoFrameInput input;
            input.held = (!pg.on_floor && pg.state.vel[1]<=0 && std::any_of(pg.posts.begin(),pg.posts.end(),[&](const auto& post){return pg.in_reach(post);}) ? PA_BTN_ATTACK : 0) | (pg.on_floor && (frame%2==0) ? 0 : PA_BTN_JUMP);
            float side = (t.gate==1 ? -1.f : 1.f)*(fast ? -1 : 1);
            float y = pg.feet.y-TowerRun::gate_pos(t.gate).y;
            float target = y < 20 ? 4*side : 0;
            input.move_x = std::clamp((target-pg.feet.x)*.32f,-.7f,.7f);
            input.move_y = 1;
            if (fast && t.streak==3 && y>21 && y<22) input.held |= PA_BTN_DASH;
            if (pause>0) {
                input = {};
                --pause;
            }
            int gate = t.gate;
            steer(pg,input);
            pg.step(world,input,1.f/60);
            if (t.gate!=gate) pause=12;
            // Catch a miss before automatic checkpoint recovery can hide it.
            if (pg.feet.z < TowerRun::gate_pos(t.gate).z - 1.f) return 1;
        }
        std::printf("%s %s %.2fs, chain %d\n",pa_preset_name(pg.preset),
                    fast ? "shortcut" : "gold",t.elapsed,t.longest);
        if (!t.finished() || t.best!=t.elapsed || t.best<=0 || t.longest!=(fast ? 3 : 4)) return 2;
        float record = t.best;
        pg.start_tower(false);
        t.gate = 1;
        pg.feet.z = -10;
        pg.step(world,{},1.f/60);
        if (!pg.on_floor || pg.feet.z!=16 || t.streak || t.best!=record) return 3;

        // Fall onto the ferry and verify the rider follows it without stick input.
        t.gate = 0;
        pg.feet = t.shelves[1].top + Vec3{0,0,.1f};
        pg.state.vel[1] = -8;
        pg.on_floor = false;
        pg.step(world,{},1.f/60);
        float offset = pg.feet.x-t.shelves[1].top.x;
        float start = pg.feet.x;
        for (int i=0;i<20;++i) pg.step(world,{},1.f/60);
        if (!pg.on_floor || pg.feet.x==start ||
            std::abs(pg.feet.x-t.shelves[1].top.x-offset)>.001f) return 4;

        char code[96];
        pg.params.gravity = 18.5f;
        pg.export_tune(code);
        pg.set_preset(PA_PRESET_FIXED);
        if (!pg.load_tune(code) || pg.params.gravity!=18.5f || pg.preset!=preset ||
            pg.load_tune("PT1-0-nan-22-21-1") || pg.params.gravity!=18.5f) return 5;
    }
}
