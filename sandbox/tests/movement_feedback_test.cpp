#include "control_helpers.h"
#include "movement_feedback.h"
#include "test_pilot_world.h"

int main() {
    using namespace sb;
    for (bool toggle : {false, true}) {
        CrouchButtons buttons;
        CrouchButtons::In keys;
        keys.allowed[0] = keys.down[0] = true;
        keys.toggle[0] = toggle;
        auto press = buttons.step(keys);
        CHECK(press.pressed && press.held && !buttons.step(keys).pressed, "only the fresh press counts");
        InputEdgeLatch latch;
        latch.accumulate_extended(true, press.pressed, false, false, false, false, false, false, 0, 0, false);
        auto both = latch.consume_substep();
        CHECK(both.jump_pressed && both.crouch_pressed && !latch.consume_substep().crouch_pressed, "one shared step");
        latch.accumulate_extended(true, true, false, false, false, false, false, false, 0, 0, true);
        auto first = latch.consume_substep();
        CHECK(first.jump_pressed && !first.crouch_pressed && latch.consume_substep().crouch_pressed, "jump first stays separate");
    }

    MovementFeedback result;
    sim_t s;
    const ctl_t forward = {1, 0, 0, 0, 0, 1, 0}, jump = {1, 0, 0, 1, 0, 1, 0}, both = {1, 0, 0, 1, 1, 1, 0};
    for (int hz : {60, 120, 240}) {
        sim_beside_wall(&s, static_cast<float>(hz), 6.6f);
        s.st.pos[0] = 0.98f;
        s.st.vel[0] = 1.5f;
        const float before = spd(&s);
        sim_t a = s;
        tick_edges(&a, both, 1);
        CHECK(result.record(a.st, false, before, 2, a.p.land_hop_sec) && result.first &&
              strstr(result.text, "Crouch kick  /  Tick 1  +8.67 m/s"), "first contact and scaled speed gain");
        tick(&a, forward);
        result.advance(0.5f);
        CHECK(!result.record(a.st, false, before, 2, a.p.land_hop_sec) && result.remaining < 0.7f, "no repeated message");
        result.advance(1.0f);
        CHECK(result.remaining == 0, "expires");
        tick(&s, forward);
        a = s;
        tick(&a, jump);
        CHECK(result.record(a.st, false, spd(&s), 1, a.p.land_hop_sec) && !result.first &&
              strstr(result.text, "Wall kick  /  Tick 2"), "one-based tick");
        run(&s, forward, 0.1f);
        a = s;
        a.w.count = 0;
        tick_edges(&a, both, 1);
        CHECK(result.record(a.st, false, spd(&s), 1, a.p.land_hop_sec) && strstr(result.text, "Crouched edge boost"), "edge pair");
        a = s;
        a.w.count = 0;
        tick(&a, forward);
        const float edge = spd(&a);
        tick(&a, jump);
        CHECK(result.record(a.st, false, edge, 1, a.p.land_hop_sec) && strstr(result.text, "Edge boost"), "edge grace");
        s.p.wall_run_time_limit = 0.1f;
        tick(&s, forward);
        const float end = spd(&s);
        tick(&s, jump);
        CHECK(result.record(s.st, false, end, 1, s.p.land_hop_sec) && strstr(result.text, "End boost"), "timeout grace");
    }
    sim_init(&s, 120);
    s.st.vel[1] = 14.0f;
    s.st.air_sec = 0.5f;
    tick(&s, both);
    CHECK(result.record(s.st, true, 14, 1, s.p.land_hop_sec) && strstr(result.text, "Slidehop  -0.30 m/s"), "landing loss");
    CHECK(!result.record(s.st, false, 14, 1, s.p.land_hop_sec), "standing hop excluded");
    printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures != 0;
}
