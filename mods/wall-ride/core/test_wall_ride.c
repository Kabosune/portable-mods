#include "wall_ride.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void near_value(float x, float y) { assert(fabsf(x-y) < .0002f); }

static WRInput start(void)
{
    WRInput i = {0};
    i.wall = 1;
    i.normal.x = 2;
    i.held = 1;
    i.velocity.y = 10;
    return i;
}

static void rate(int hz)
{
    WRConfig c = wr_defaults();
    WRState s = {0};
    WRInput i = start();
    i.wish.y = -1;
    i.velocity.z = 5;
    float dt = 1.f/hz;
    for (int k = 0; k < hz/2; ++k) {
        WROutput o = wr_step(&s,&c,&i,dt);
        assert(o.override_velocity);
        i.velocity = o.velocity;
    }
    near_value(i.velocity.y,-2);
    near_value(i.velocity.z,0);
    i.held = 0;
    WROutput o = wr_step(&s,&c,&i,dt);
    assert(o.events == (WR_DETACH|WR_JUMP));
    near_value(o.velocity.y,-4.5f);
    near_value(o.velocity.x,3);
    near_value(o.velocity.z,5);
}

int main(void)
{
    rate(30); rate(60); rate(120); rate(240);
    WRState s = {0};
    WRConfig c = wr_defaults();
    WRInput i = start();
#define STEP() wr_step(&s,&c,&i,.02f)
    i.normal.z = 3;
    assert(!STEP().override_velocity);
    i.normal.z = 0;
    i.held = 0;
    assert(!STEP().events);
    i.held = 1;
    i.velocity.y = 0;
    assert(!STEP().events);
    i.wish.y = 1;
    near_value(STEP().velocity.y,c.ride_speed);
    i = start();
    i.wall = 2;
    i.normal = (WRVec){0,1,0};
    assert(STEP().events == WR_DETACH);
    i.grounded = 1;
    STEP();
    i = start();
    assert(STEP().events == WR_ATTACH);
    float age = s.age;
    i.velocity.x = NAN;
    assert(!STEP().override_velocity);
    i.velocity.x = 0;
    c.jump_out = INFINITY;
    assert(!STEP().override_velocity);
    c = wr_defaults();
    wr_step(&s,&c,&i,NAN);
    wr_step(&s,&c,&i,0);
    wr_step(&s,&c,&i,1);
    assert(s.age == age);
    for (int k=0;k<5;++k) STEP();
    i.wall = 2;
    i.normal = (WRVec){0,1,0};
    WROutput o = STEP();
    assert(o.events == WR_TURN);
    near_value(o.velocity.x,-10);
    i.held = 0;
    o = STEP();
    near_value(o.velocity.x,-12.5f);
    near_value(o.velocity.y,3);
    i.velocity = o.velocity;
    i.held = 1;
    i.wall = 3;
    assert(!STEP().events);
    i.wall = 2;
    for (int k=0;k<10;++k) assert(!STEP().events);
    i.position.x = 2;
    assert(STEP().events == WR_ATTACH);
    assert(s.speed > 12.5f);
    c.jump_on_release = 0;
    i.jump_pressed = 1;
    assert(STEP().events & WR_JUMP);
    i.jump_pressed = 0;
    i.wall = 3;
    for (int k=0;k<7;++k) STEP();
    assert(s.wall == 3);
    i.held = 0;
    assert(STEP().events == WR_DETACH);
    i.grounded = 1;
    STEP();
    i = start();
    i.velocity.y = 100;
    near_value(STEP().velocity.y,c.max_speed);
    i.jump_pressed = 1;
    o = STEP();
    near_value(hypotf(o.velocity.x,o.velocity.y),c.max_speed);
    i.grounded = 1;
    STEP();
    i = start();
    STEP();
    i.wall = 0;
    assert(STEP().override_velocity);
    STEP();
    assert(STEP().events == WR_DETACH);
    i.grounded = 1;
    STEP();
    i = start();
    STEP();
    i.cancel = 1;
    assert(STEP().events == WR_DETACH);
    puts("wall-ride passed");
}
