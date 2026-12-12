#pragma once
namespace sb {
// Clip times live on the gameplay clock. Air is the common first frame of Dive.
struct PlayerMotion {
    enum Clip { Idle, Dive, Miss, Tuck, Layout, Wheel, Flip, Air };
    Clip clip=Idle, previous=Idle;
    float time=0, previousTime=0;
    unsigned hits=0, misses=0;
    void play(Clip next) {
        previous=clip;
        previousTime=time;
        clip=next;
        time=0;
    }
    void tick(float dt, bool floor, bool request, bool confirm, bool flip) {
        time+=dt;
        if (confirm) {
            play(Clip(Tuck+hits%3));
            ++hits;
            return;
        }
        if (clip==Dive && (!request || floor)) {
            ++misses;
            play(Miss);
            return;
        }
        constexpr int ends[]={72,14,19,24,29,27,31,0};
        constexpr int open[]={0,0,0,19,23,21,0,0};
        if (!floor && request && clip!=Dive && time*60>=open[clip]) {
            play(Dive);
        } else if (!floor && flip && !request && (clip==Air || clip==Idle)) {
            play(Flip);
        } else if (clip==Idle && !floor) play(Air);
        else if (clip==Air && floor) play(Idle);
        else if (clip==Idle && time>=1.2f) time-=1.2f;
        else if (clip!=Dive && clip!=Idle && clip!=Air && time*60>=ends[clip])
            play(floor ? Idle : Air);
    }
};
} // namespace sb
