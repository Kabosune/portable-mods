#include "movement_lesson.h"

#include "gym_map.h"
#include "rope_body.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sb {

static const MovementLesson* const kLessons[] = {&kCrouchKickLesson, &kWallChainLesson, &kSlideHopLesson, &kEdgeBoostLesson, &kSlingshotLesson, &kSuperglideLesson, &kTapStrafeLesson, &kWallBounceLesson}; // done_bits counts on this order: only add at the end

int movement_lesson_count() { return static_cast<int>(sizeof(kLessons) / sizeof(kLessons[0])); }
const MovementLesson& movement_lesson(int index) { return *kLessons[std::clamp(index, 0, movement_lesson_count() - 1)]; }
int movement_lesson_index(const std::string& key) {
    for (int i = 0; i < movement_lesson_count(); ++i)
        if (key == kLessons[i]->key) return i;
    return -1;
}

std::string lesson_words(const char* fmt, float a) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), fmt, static_cast<double>(a));
    return buf;
}

float lesson_speed_at(const LessonRun& run, int tick) {
    return run.ticks.empty() ? 0.0f : run.ticks[static_cast<size_t>(std::clamp(tick, 0, run.last()))].speed();
}

int LessonRun::find(uint32_t events, int from) const {
    for (int i = std::max(0, from); i <= last(); ++i)
        if (ticks[static_cast<size_t>(i)].events & events) return i;
    return -1;
}

float LessonRun::since(uint32_t events, int from) const {
    const int i = find(events, from);
    return i < 0 ? -1.0f : static_cast<float>(last() + 1 - i) / static_cast<float>(hz);
}

LessonTick LessonRun::at(float sec) const {
    if (ticks.empty()) return {};
    const float f = std::clamp(sec * static_cast<float>(hz), 0.0f, static_cast<float>(last()));
    const int   i = static_cast<int>(f);
    LessonTick  t = ticks[static_cast<size_t>(i)];
    if (i == last()) return t;
    const LessonTick& n = ticks[static_cast<size_t>(i + 1)];
    const float k = f - static_cast<float>(i);
    const auto mix = [k](float a, float b) { return a + (b - a) * k; };
    t.feet  = t.feet + (n.feet - t.feet) * k;
    t.vel   = t.vel + (n.vel - t.vel) * k;
    t.eye_h = mix(t.eye_h, n.eye_h);
    t.yaw   = mix(t.yaw, n.yaw);
    t.pitch = mix(t.pitch, n.pitch);
    t.roll  = mix(t.roll, n.roll);
    return t;
}

float LessonMode::clip_length() const {
    if (demos.empty()) return 0.0f;
    if (comparing()) return std::max(demos[0].length_sec(), demos[static_cast<size_t>(rival)].length_sec());
    return demos[static_cast<size_t>(std::max(0, clip()))].length_sec();
}

float LessonMode::play_rate() const {
    const size_t i   = static_cast<size_t>(comparing() ? 0 : std::max(0, clip()));
    const float  key = static_cast<float>(std::max(0, results[i].key_tick)) / static_cast<float>(demos[i].hz);
    const float  off = clip_sec < key ? key - clip_sec - 0.10f : clip_sec - key - 0.22f;
    return clip_speed * (0.12f + 0.88f * std::clamp(off / 0.15f, 0.0f, 1.0f));
}

// A figure of a few rounded cones: enough to read a run, a jump, a wall run and a crouch
void add_lesson_ghost(MeshData& out, const LessonTick& t, float stride_m, Vec3 offset, Vec3 color) {
    const Vec3 fwd{-std::sin(t.yaw), std::cos(t.yaw), 0.0f}, right{std::cos(t.yaw), std::sin(t.yaw), 0.0f};
    Vec3 up{0.0f, 0.0f, 1.0f};
    if (t.wall) up = normalize(up + Vec3{t.wall_normal[0], t.wall_normal[1], 0.0f} * 0.35f);
    const float k    = std::clamp(t.eye_h / 1.62f, 0.4f, 1.2f);
    const float hip  = 0.92f * k;
    const bool  legs = (t.on_ground && !t.low) || t.wall;
    const float swing = legs ? std::sin(stride_m * 2.2f) * std::min(1.0f, t.speed() * 0.25f) : 0.0f;
    const auto at = [&](float r, float f, float u) { return t.feet + offset + right * r + fwd * f + up * u; };
    const auto part = [&](Vec3 a, float ra, Vec3 b, float rb, float flat = 1.0f) {
        courier_part_t p{};
        p.a[0] = a.x; p.a[1] = a.y; p.a[2] = a.z; p.ra = ra;
        p.b[0] = b.x; p.b[1] = b.y; p.b[2] = b.z; p.rb = rb;
        p.side[0] = right.x; p.side[1] = right.y; p.side[2] = right.z; p.flat = flat;
        p.color[0] = color.x; p.color[1] = color.y; p.color[2] = color.z;
        add_courier_part(out, p);
    };
    const float lean = t.low ? -0.12f : legs ? 0.10f : 0.05f;
    const Vec3  pelvis = at(0, 0, hip), neck = at(0, lean, hip + 0.52f * k);
    part(pelvis, 0.13f, neck, 0.15f, 1.5f);
    part(at(0, lean + 0.02f, hip + 0.70f * k), 0.10f, at(0, lean + 0.05f, hip + 0.80f * k), 0.11f);
    for (float side : {-1.0f, 1.0f}) {
        const float s = swing * side;
        Vec3 knee, foot;
        if (t.low)     { knee = at(0.13f * side, 0.38f, hip * 0.75f);              foot = at(0.13f * side, 0.62f + 0.12f * side, 0.08f); }
        else if (legs) { knee = at(0.11f * side, 0.12f + 0.30f * s, hip * 0.52f);  foot = at(0.11f * side, 0.48f * s - 0.10f, 0.08f + 0.22f * std::max(0.0f, -s)); }
        else           { knee = at(0.12f * side, 0.24f + 0.08f * side, hip * 0.58f); foot = at(0.12f * side, -0.12f + 0.10f * side, hip * 0.24f); }
        part(at(0.09f * side, 0, hip), 0.09f, knee, 0.07f);
        part(knee, 0.07f, foot, 0.055f);
        const Vec3 shoulder = at(0.23f * side, lean, hip + 0.47f * k);
        const Vec3 elbow    = at(0.32f * side, lean - 0.10f - 0.18f * s, hip + 0.22f * k);
        part(shoulder, 0.06f, elbow, 0.05f);
        part(elbow, 0.05f, at(0.26f * side, lean + 0.14f - 0.30f * s, hip + (legs ? 0.16f : 0.30f) * k), 0.045f);
    }
}

} // namespace sb
