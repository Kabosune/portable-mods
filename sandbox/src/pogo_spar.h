#pragma once
#include "math_types.h"
#include <algorithm>
#include <cmath>

namespace sb {
// Fixed-step arena simulation. All distances are in metres, timers in seconds.
struct Spar {
    enum Phase { Orbit, Aim, Rush, Charge, Pulse, Recover };
    Phase phase=Orbit;
    bool active=false, nextPulse=false;
    int life=5, shell=18;
    float left=1.25f, grace=0, flash=0, spin=0;
    Vec3 core{0,4,1}, direction{0,-1,0};
    bool over() const { return !life || !shell; }
    static float distance(Vec3 v) { return std::hypot(v.x,v.y); }
    static void contain(Vec3& p) {
        p.x=std::clamp(p.x,-10.f,10.f);
        p.y=std::clamp(p.y,-10.f,10.f);
    }
    void strike(int power) {
        if (over() || flash>0) return;
        shell=std::max(0,shell-power-(phase==Recover));
        flash=.14f;
        if (power>=3 && phase==Recover) left=std::max(left,.48f);
    }
    void tick(Vec3 player, bool dash, float dt) {
        if (over()) return;
        left-=dt;
        spin+=dt*2;
        grace=std::max(0.f,grace-dt);
        flash=std::max(0.f,flash-dt);
        Vec3 delta=player-core;
        delta.z=0;
        float range=distance(delta);
        Vec3 toward=range>.01f ? delta*(1/range) : Vec3{0,1,0};
        bool danger=false;
        switch (phase) {
        case Orbit: {
            float approach=std::clamp((range-(nextPulse ? 2.f : 4.f))*2,-3.f,7.f);
            core=core+(toward*approach+Vec3{-toward.y,toward.x,0}*(nextPulse ? -2.f : 2.f))*dt;
            contain(core);
            if (left<=0) {
                direction=toward;
                phase=nextPulse ? Charge : Aim;
                left=.85f;
            }
            break;
        }
        case Aim: case Charge:
            if (left<=0) {
                phase=phase==Aim ? Rush : Pulse;
                left=phase==Rush ? .4f : .22f;
            }
            break;
        case Rush: case Pulse:
            if (phase==Rush) {
                // Stop at a wall instead of sliding out of the telegraphed lane.
                Vec3 step=core+direction*(25*dt);
                if (std::abs(step.x)>10 || std::abs(step.y)>10) left=0;
                else core=step;
                danger=distance(player-core)<1.55f && player.z<2.1f;
            } else danger=range<6 && player.z<1.25f;
            if (left<=0) {
                phase=Recover;
                nextPulse=!nextPulse;
                left=1.55f;
            }
            break;
        case Recover:
            if (left<=0) { phase=Orbit; left=1.25f; }
            break;
        }
        if (danger && !dash && grace<=0) {
            --life;
            grace=1;
        }
    }
};
} // namespace sb
