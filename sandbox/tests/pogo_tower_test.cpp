#include "pogo_mode.h"
#include <cstdio>
using namespace sb;
int main() {
    PhysicsWorld world;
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
            in.held=PA_BTN_ATTACK|PA_BTN_JUMP;
            in.move_x=std::clamp(d.x*.42f,-.85f,.85f);
            in.move_y=std::clamp(d.y*.45f,0.f,1.f);
            if (t.gate>=2 && t.strikes==6 && !t.dashed && pg.state.vel[1]<4)
                in.held|=PA_BTN_DASH;
            if (pause>0) { --pause; in={}; }
            bool ground=pg.on_floor;
            int old=t.strikes;
            pg.step(world,in,1.f/60);
            if (!ground && pg.on_floor) pause=12;
            if (old==6 && !t.strikes)
                printf("%s Crown arch %d %.2fs hits %d\n",pa_preset_name(pg.preset),t.gate,t.elapsed,pg.hit_total);
            if (pg.feet.z<target.z-8) return 7;
        }
        if (!t.finished() || pg.hit_total!=24) return 8;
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
            input.held = PA_BTN_ATTACK | (pg.on_floor && (frame%2==0) ? 0 : PA_BTN_JUMP);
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
