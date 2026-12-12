#pragma once
#include "math_types.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace sb {

// Positions are top centers. One-way landings let the player rise through a shelf.
struct Shelf {
    Vec3 top;
    float radius;
    int gate; // -1 for ferries
    bool under(Vec3 p) const {
        return std::abs(p.x-top.x) <= radius && std::abs(p.y-top.y) <= radius;
    }
};

struct TowerRun {
    static constexpr int summit = 3;
    static Vec3 gate_pos(int i) { return {0,29.5f*i,16.f*i}; }
    bool hard = false, ferry = false, dashed = false;
    int strikes = 0;
    static constexpr int crown = 4;
    Vec3 checkpoint(int i) const {
        if (!hard) return gate_pos(i);
        return gate_pos(summit)+Vec3{0,48.f*i+5*std::max(0,i-2),24.f*i};
    }
    bool active = false, timed = false, impulse = true, started = false;
    int gate = 0, streak = 0, longest = 0, riding = -1;
    float elapsed = 0, best = 0, phase = 0;
    Vec3 burst{};
    std::vector<Shelf> shelves;
    bool finished() const { return gate == (hard ? crown : summit); }

    template<class AddLamp>
    void build(AddLamp lamp) {
        shelves.clear();
        if (hard) {
            // Two three-hit flights per beacon. The last two exits need an air dash.
            constexpr float bends[crown][6] = {
                {2,4,2,-2,-4,-2}, {-2,-4,-6,-3,0,2},
                {3,1,-2,2,4,1}, {-3,-5,-2,3,5,1}
            };
            for (int i=0;i<crown;++i) {
                Vec3 base=checkpoint(i);
                shelves.push_back({base,i ? 2.f : 4.f,i});
                for (int j=0;j<6;++j) {
                    int step=j+1+(j>=3);
                    lamp(base+Vec3{bends[i][j],6.f*step,3.f*step+2});
                }
                shelves.push_back({base+Vec3{0,24,12},i==0 ? 1.8f : 1.45f,-1});
            }
            shelves.push_back({checkpoint(crown),2.4f,crown});
            return;
        }
        for (int i=0; i< summit; ++i) {
            const Vec3 base = gate_pos(i);
            shelves.push_back({base,3.6f,i});
            float side = i == 1 ? -1.f : 1.f;
            // Gold trail bends around a ferry. Inside line skips one strike.
            for (int j=1; j<=4; ++j)
                lamp(base + Vec3{side*(j==1 || j==4 ? 3.f : 5.f),6.4f*j,2.f+3*j});
            shelves.push_back({base+Vec3{side*5,16,8},2.2f,-1});
            for (int j=1; j<=3; ++j)
                lamp(base + Vec3{-side*(j==2 ? 5.f : 3.f),6.3f*j,1.f+4*j});
        }
        shelves.push_back({gate_pos(summit),4.f,summit});
    }

    void move(Vec3& feet, Vec3& velocity, bool& grounded, float dt) {
        phase += dt;
        float before = feet.z;
        feet = feet + velocity*dt;
        grounded = false;
        for (int i=0; i<(int)shelves.size(); ++i) {
            auto& s = shelves[i];
            if (s.gate < 0) {
                float x = std::copysign(5.f,s.top.x)+1.9f*std::sin(phase*1.6f+i);
                if (hard) x = (i==3 ? -4.f : 0.f)+2.3f*std::sin(phase*1.9f+i);
                if (riding == i) feet.x += x-s.top.x;
                s.top.x = x;
            }
        }
        riding = -1;
        for (int i=0; i<(int)shelves.size(); ++i) {
            auto& s = shelves[i];
            if (before < s.top.z || feet.z > s.top.z || !s.under(feet)) continue;
            if (hard && s.gate<0 && (i!=gate*2+1 || strikes!=3)) continue;
            if (hard && s.gate>gate && (s.gate!=gate+1 || strikes!=6 || !ferry ||
                                        (gate>=2 && !dashed))) continue;
            if (s.gate<0) ferry=true;
            feet.z = s.top.z;
            velocity.z = 0;
            grounded = true;
            riding = i;
            streak = 0;
            if (s.gate > gate) {
                gate = s.gate;
                strikes=0;
                dashed=ferry=false;
                if (finished() && timed && (best == 0 || elapsed < best)) best = elapsed;
            }
        }
    }
};
} // namespace sb
