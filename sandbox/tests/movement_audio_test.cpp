// Movement sounds: the synth and the rules that decide what plays. "--report" prints levels for tuning.

#include "movement_audio.h"
#include "pogo_action.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace sb;

namespace {

int g_pass = 0, g_fail = 0;
void check(bool ok, const char* what) {
    (ok ? g_pass : g_fail)++;
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what);
}

constexpr int kRate = 48000;
const char* const kNames[] = {"Jump", "DoubleJump", "SlideJump", "WallJump", "WallRunStart", "WallStep", "ClimbStep", "SlideStart",
                              "Land", "GrappleFire", "GrappleAttach", "GrappleMiss", "GrappleRelease", "Mantle", "Boost", "Dash",
                              "TapStrafe", "PogoBounce", "Dive", "Swing", "StimStart", "StimEnd", "StimReady", "StimDenied"};

std::vector<float> render(MovementAudio& a, float sec) {
    std::vector<float> pcm(static_cast<size_t>(sec * kRate) * 2, 0.0f);
    for (size_t at = 0; at < pcm.size(); at += 1024) // Device-sized blocks
        a.mix(pcm.data() + at, static_cast<int>(std::min<size_t>(1024, pcm.size() - at) / 2), kRate);
    return pcm;
}
float peak(const std::vector<float>& p, size_t from = 0) {
    float m = 0;
    for (size_t i = from; i < p.size(); ++i) m = std::max(m, std::isfinite(p[i]) ? std::fabs(p[i]) : 99.0f);
    return m;
}
float rms(const std::vector<float>& p) {
    double s = 0;
    for (float v : p) s += v * v;
    return static_cast<float>(std::sqrt(s / static_cast<double>(p.size())));
}
// Rough brightness: the frequency of a sine with the same ratio of slope to level
float bright(const std::vector<float>& p) {
    double s = 0, d = 0;
    for (size_t i = 2; i < p.size(); i += 2) { s += p[i] * p[i]; d += (p[i] - p[i - 2]) * (p[i] - p[i - 2]); }
    return s > 0 ? static_cast<float>(std::sqrt(d / s) * kRate / 6.2832) : 0.0f;
}
// Loudest 50 ms, close to how loud a short sound seems
float loud(const std::vector<float>& p) {
    float best = 0;
    for (size_t at = 0; at + 4800 <= p.size(); at += 480) best = std::max(best, rms({p.begin() + static_cast<long>(at), p.begin() + static_cast<long>(at) + 4800}));
    return best;
}

MoveSoundInput moving(float speed, bool ground = false) {
    MoveSoundInput in{};
    in.dt = 1.0f / 120.0f;
    in.speed = speed;
    in.on_ground = ground;
    return in;
}
void run(MovementSounds& s, const MoveSoundInput& in, float sec, bool audible = true) {
    for (int i = 0; i < static_cast<int>(sec * 120.0f + 0.5f); ++i) {
        s.step(in, audible);
        s.frame(in.dt, audible);
        float block[800] = {};
        s.audio.mix(block, 400, kRate);
    }
}

void report() {
    std::printf("%-15s %6s %6s %6s %7s\n", "sound", "peak", "loud", "ms", "bright");
    for (int i = 0; i < static_cast<int>(MoveSound::Count); ++i) {
        for (float s : {0.0f, 1.0f}) {
            MovementAudio a;
            a.play(static_cast<MoveSound>(i), s);
            const auto p = render(a, 1.0f);
            const float top = peak(p);
            size_t end = p.size();
            while (end > 0 && std::fabs(p[end - 1]) < 0.02f * top) --end;
            std::printf("%-15s %6.3f %6.3f %6.0f %7.0f\n", kNames[i], top, loud(p), static_cast<double>(end) / 96.0, bright(p));
        }
    }
    for (int i = 0; i < MovementAudio::kLoops; ++i) {
        for (float s : {0.0f, 1.0f}) {
            MovementAudio a;
            std::vector<float> all;
            for (int f = 0; f < 60; ++f) { a.set_loop(static_cast<MoveLoop>(i), 1, s); const auto p = render(a, 1.0f / 60); all.insert(all.end(), p.begin(), p.end()); }
            std::printf("loop %d speed %.0f %6.3f %6.3f %14.0f\n", i, s, peak(all), loud(all), bright(all));
        }
    }
}

void test_synth() {
    bool finite = true, heard = true, ends = true, soft_start = true, varies = true;
    for (int i = 0; i < static_cast<int>(MoveSound::Count); ++i) {
        const auto id = static_cast<MoveSound>(i);
        MovementAudio a;
        a.play(id, 1.0f);
        const auto p = render(a, 1.2f);
        finite &= peak(p) <= 0.95f;
        heard &= peak(p) > 0.03f;
        soft_start &= std::fabs(p[0]) < 0.005f;
        ends &= a.idle() && peak(p, p.size() - 9600) == 0.0f;
        a.tick(1.0f);
        a.mix(std::vector<float>(2).data(), 1, kRate);
        a.play(id, 1.0f);
        varies &= std::fabs(peak(render(a, 1.2f)) - peak(p)) > 1e-5f;
        if (peak(p) > 0.95f || peak(p) <= 0.03f) std::printf("  %s peak %.3f\n", kNames[i], peak(p));
    }
    check(finite && heard, "every movement sound is audible and stays below full scale");
    check(soft_start && ends, "every sound starts from zero and ends in real silence");
    check(varies, "a repeated sound is never identical");

    MovementAudio soft, hard;
    soft.play(MoveSound::Land, 0.0f);
    hard.play(MoveSound::Land, 1.0f);
    check(loud(render(hard, 1.0f)) > 2.0f * loud(render(soft, 1.0f)), "a hard landing is much louder than a small one");

    MovementAudio spam;
    for (int i = 0; i < 50; ++i) spam.play(MoveSound::Jump);
    check(spam.play_count(MoveSound::Jump) == 1, "the same sound cannot stack up in one instant");

    MovementAudio crowd;
    for (int i = 0; i < static_cast<int>(MoveSound::Count); ++i) crowd.play(static_cast<MoveSound>(i), 1.0f);
    for (int i = 0; i < MovementAudio::kLoops; ++i) crowd.set_loop(static_cast<MoveLoop>(i), 1, 1);
    check(peak(render(crowd, 1.0f)) <= 1.0f, "everything at once stays within full scale");

    MovementAudio loop;
    loop.set_loop(MoveLoop::Slide, 1.0f, 0.8f);
    check(peak(render(loop, 0.12f)) > 0.03f, "a loop fades in");
    check(peak(render(loop, 1.0f), 80000) == 0.0f && loop.idle(), "a loop nobody refreshes fades out by itself");
    loop.set_loop(MoveLoop::Slide, 1.0f, 0.8f);
    render(loop, 0.1f);
    loop.stop_loops();
    const auto tail = render(loop, 0.4f);
    check(peak(tail, 9600 * 2) < 0.002f && loop.idle(), "a stopped loop is gone within a fifth of a second");

    MovementAudio muted;
    muted.set_muted(true);
    render(muted, 0.2f);
    muted.play(MoveSound::DoubleJump);
    check(peak(render(muted, 0.5f)) < 1e-4f, "mute is silent");

    // A browser holds the audio back until the first click: nothing may pile up behind it
    MovementAudio locked;
    for (int i = 0; i < 120; ++i) { locked.tick(1.0f / 60.0f); locked.play(MoveSound::Jump); }
    check(peak(render(locked, 0.5f)) == 0.0f, "sounds from before the device ran do not play later");
    locked.tick(0.1f);
    locked.play(MoveSound::Jump);
    check(peak(render(locked, 0.5f)) > 0.03f, "sound works once the device runs");
}

void test_rules() {
    MovementSounds s;
    auto n = [&s](MoveSound id) { return s.audio.play_count(id); };
    auto level = [&s](MoveLoop l) { return s.audio.loop_level(l); };

    run(s, moving(8, true), 0.5f);
    check(n(MoveSound::Land) == 0 && s.audio.idle(), "running on the ground adds nothing");

    MoveSoundInput in = moving(8);
    in.jumped = true;
    s.step(in, true);
    in.jumped = false;
    run(s, in, 0.3f);
    in.air_jumped = in.jumped = true;
    s.step(in, true);
    check(n(MoveSound::Jump) == 1 && n(MoveSound::DoubleJump) == 1, "jump and double jump each play once");
    in = moving(8);
    in.vel_z = -9.0f;
    run(s, in, 0.3f);
    run(s, moving(8, true), 0.2f);
    check(n(MoveSound::Land) == 1, "one landing sound per landing");
    in.vel_z = -1.0f;
    for (int i = 0; i < 20; ++i) { run(s, in, 0.03f); run(s, moving(8, true), 0.03f); }
    check(n(MoveSound::Land) == 1, "stairs and seams do not count as landings");

    in = moving(10);
    in.wall_running = in.wall_run_started = true;
    in.wall_pan = 1.0f;
    s.step(in, true);
    in.wall_run_started = false;
    run(s, in, 1.0f);
    const int slow_steps = n(MoveSound::WallStep);
    check(n(MoveSound::WallRunStart) == 1 && level(MoveLoop::WallRun) > 0.5f && slow_steps >= 4 && slow_steps <= 8, "wall run: one start, a loop and footfalls");
    in.speed = 18;
    run(s, in, 1.0f);
    check(n(MoveSound::WallStep) - slow_steps > slow_steps, "faster wall runs step faster");
    in = moving(10);
    in.wall_jumped = in.jumped = true;
    s.step(in, true);
    s.frame(in.dt, true);
    check(n(MoveSound::WallJump) == 1 && n(MoveSound::Jump) == 1 && level(MoveLoop::WallRun) == 0.0f, "a wall jump replaces the jump sound and ends the loop");

    in = moving(9, true);
    in.sliding = true;
    run(s, in, 0.5f);
    check(n(MoveSound::SlideStart) == 1 && level(MoveLoop::Slide) > 0.5f, "slide: one start and a loop");
    s.frame(0.01f, false);
    check(level(MoveLoop::Slide) == 0.0f, "opening a menu or losing focus stops the loop");
    run(s, in, 0.1f);
    s.reset();
    check(level(MoveLoop::Slide) == 0.0f, "a reset stops the loop");

    in = moving(5);
    in.grapple_fired = in.grapple_shooting = true;
    s.step(in, true);
    in.grapple_fired = false;
    run(s, in, 0.1f);
    in.grapple_shooting = false;
    in.grapple_attached = in.grapple_pulling = true;
    in.rope_length = 20;
    s.step(in, true);
    in.grapple_attached = false;
    for (int i = 0; i < 60; ++i) { in.rope_length -= 0.1f; run(s, in, 1.0f / 120.0f); }
    check(n(MoveSound::GrappleFire) == 1 && n(MoveSound::GrappleAttach) == 1 && n(MoveSound::GrappleMiss) == 0 && level(MoveLoop::Reel) > 0.6f, "grapple: fire, attach, then the winch");
    in = moving(12);
    in.grapple_released = true;
    s.step(in, true);
    in.grapple_released = false;
    run(s, in, 0.1f);
    check(n(MoveSound::GrappleRelease) == 1 && level(MoveLoop::Reel) == 0.0f, "release plays once and ends the winch");
    in.grapple_shooting = true;
    run(s, in, 0.1f);
    in.grapple_shooting = false;
    run(s, in, 0.1f);
    check(n(MoveSound::GrappleMiss) == 1, "a hook that finds nothing has its own sound");

    const int before = n(MoveSound::Jump);
    in = moving(5);
    in.jumped = true;
    s.step(in, false);
    check(n(MoveSound::Jump) == before, "nothing plays behind a menu");

    s.pogo(PA_EV_POGO, 0.0f, true);
    s.pogo(PA_EV_DIVE, 20.0f, true);
    check(n(MoveSound::PogoBounce) == 1 && n(MoveSound::Dive) == 1 && n(MoveSound::Land) == 2, "pogo events have sounds");
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && !std::strcmp(argv[1], "--report")) { report(); return 0; }
    test_synth();
    test_rules();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
