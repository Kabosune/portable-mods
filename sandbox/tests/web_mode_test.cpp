#define SB_GL_LOADER_IMPLEMENTATION
#include "gl_loader.h"
#include "sandbox_app.h"
#include <cstdio>
#include <cmath>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main() {
    using namespace sb;
    SandboxApp app;
    CHECK(app.init_headless());
    app.settings_path = "web_mode_smoke.ini";
    const auto home = app.player_char.feet_pos;
    app.toggle_web_mode();
    CHECK(app.web.active && !app.rope.active && !app.pogo.active);
    InputFrame in{};
    constexpr float dt = 1.f / 60;
    for (int i = 0; i < 6; ++i) app.step_frame(in,dt);
    CHECK(app.web.target.hit);
    in.move_forward = 1;
    in.fire_held = true;
    app.step_frame(in,dt);
    CHECK(app.web.flight.attached);
    const Vec3 initial = app.web.feet;
    for (int i = 0; i < 42; ++i) app.step_frame(in,dt);
    const float distance = length(app.web.feet - initial);
    CHECK(app.web.flight.attached && distance > 2);
    in.fire_held = false;
    app.step_frame(in,dt);
    CHECK(!app.web.flight.attached && app.web.flight.remaining > 0);
    CHECK(length(app.web.flight.velocity) > 1);
    std::printf("Web selected, attached, traveled %.2f m, released at %.2f m/s\n",
                distance,length(app.web.flight.velocity));
    app.toggle_web_mode();
    CHECK(!app.swinging() && length(app.player_char.feet_pos-home) < .3f);
    app.toggle_rope_mode();
    app.rope.set_preset(RS_PRESET_ROCKET);
    const auto rope = app.rope.params;
    app.toggle_web_mode();
    CHECK(app.web.active && !app.rope.active);
    for (const auto& c : webs::controls) app.web.settings.*c.field = c.high;
    CHECK(app.save_settings());
    app.web.reset_settings();
    app.rope.set_preset(RS_PRESET_RELAXED);
    CHECK(app.load_settings(false));
    for (const auto& c : webs::controls) CHECK(app.web.settings.*c.field == c.high);
    app.web.reset_settings();
    CHECK(app.save_settings());
    app.web.settings.range = 10;
    CHECK(app.load_settings(false));
    std::remove(app.settings_path.c_str());
    for (const auto& c : webs::controls) CHECK(app.web.settings.*c.field == webs::Settings{}.*c.field);
    CHECK(app.rope.preset == RS_PRESET_ROCKET);
    int count = 0;
    const auto* fields = rs_settings(&count);
    for (int i = 0; i < count; ++i)
        CHECK(std::abs(rs_setting_get(&app.rope.params,&fields[i])-rs_setting_get(&rope,&fields[i])) < .001f);
    app.toggle_rope_mode();
    CHECK(!app.web.active && app.rope.active);
    std::puts("Web reset and persistence independent of Rope preset and parameters");
}
