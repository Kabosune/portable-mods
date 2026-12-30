#pragma once
#include "math_types.h"
#include <algorithm>
#include <cmath>

namespace sb {
// Fixed-step arena simulation. All distances are in metres, timers in seconds.
struct Spar {
    enum Phase { Orbit, Aim, Rush, Charge, Pulse, Recover, Mark, Fall };
    Phase phase=Orbit;
    bool active=false, nextPulse=false;
    int life=5, shell=18;
    float left=1.25f, grace=0, flash=0, spin=0;
    Vec3 core{0,4,1}, direction{0,-1,0};
    // Room zero is the original Prism duel. Cleared workshops stay playable to the exit.
    int room=0, capacity=18, charge=0, beat=0;
    float focus=0, parry=0;
    Vec3 mark{};
    bool workshop() const { return room==1 || room==2; }
    bool fierce() const { return room==3 && shell<=capacity/2; }
    float radius() const { return fierce() ? 9.f : 6.f; }
    bool over() const { return !life || (!shell && !workshop()); }
    static float distance(Vec3 v) { return std::hypot(v.x,v.y); }
    static void contain(Vec3& p) {
        p.x=std::clamp(p.x,-10.f,10.f);
        p.y=std::clamp(p.y,-10.f,10.f);
    }
    void strike(int power) {
        if (over() || flash>0) return;
        bool counter=power>=3;
        charge=std::min(6,charge+1);
        if (counter) parry=.32f;
        // The keeper's mantle resists frontal strikes outside recovery.
        int damage=power+(phase==Recover);
        if (room==3 && phase!=Recover && !counter) damage=0;
        shell=std::max(0,shell-damage);
        flash=.14f;
        if (power>=3 && phase==Recover) left=std::max(left,.48f);
    }
    void channel(bool holding,float dt) {
        if (!holding || life>=5 || charge<3 || over()) { focus=0; return; }
        focus+=dt;
        if (focus>=.95f) { ++life; charge-=3; focus=0; }
    }
    void hurt() {
        if (life && grace<=0) { --life; grace=1; focus=0; }
    }
    void tick(Vec3 player, bool dash, float dt) {
        if (over()) return;
        parry-=dt;
        if (!shell) { grace=std::max(0.f,grace-dt); return; }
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
            if (workshop() && player.y<1) { left=1; return; }
            float approach=std::clamp((range-(nextPulse ? 2.f : 4.f))*2,-3.f,7.f);
            core=core+(toward*approach+Vec3{-toward.y,toward.x,0}*(nextPulse ? -2.f : 2.f))*dt;
            contain(core);
            if (workshop()) core.y=std::max(core.y,6.f);
            if (left<=0) {
                direction=toward;
                ++beat;
                phase=room==1 ? Aim : room==2 ? Charge : nextPulse ? Charge : Aim;
                if (fierce() && beat%3==0) { phase=Mark; mark=player; mark.z=0; }
                left=fierce() ? .64f : .85f;
            }
            break;
        }
        case Mark:
            if (left<=0) { phase=Fall; left=.24f; }
            break;
        case Fall:
            danger=distance(player-mark)<3.5f;
            if (left<=0) { phase=Recover; left=1.1f; }
            break;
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
            } else danger=range<radius() && player.z<1.25f;
            if (left<=0) {
                phase=Recover;
                nextPulse=!nextPulse;
                left=fierce() ? .98f : 1.55f;
                if (fierce() && nextPulse && beat%3==1) {
                    phase=Charge;
                    left=.64f;
                }
            }
            break;
        case Recover:
            if (left<=0) { phase=Orbit; left=fierce() ? .58f : 1.25f; }
            break;
        }
        if (danger && !dash && parry<=0) hurt();
    }
};
} // namespace sb
