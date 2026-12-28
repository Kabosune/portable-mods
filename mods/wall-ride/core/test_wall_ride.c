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
    near_value(o.velocity.z,6.54f);
}

/* A small drift against the stick must not send the player off at full speed the wrong way. */
static void drift(void)
{
    WRState s = {0};
    WRConfig c = wr_defaults();
    WRInput i = start();
    i.velocity.y = .5f;
    i.wish.y = -1;
    assert(wr_step(&s,&c,&i,.02f).velocity.y <= -c.ride_speed);
}

/* Chained jumps level off at boost_limit, at any tick rate. */
static void chain(int hz)
{
    WRState s = {0};
    WRConfig c = wr_defaults();
    WRInput i = start();
    float dt = 1.f/hz;
    for (int n = 0; n < 40; ++n) {
        i.wall = 1 + n%2;
        i.normal.x = n%2 ? -1 : 1;
        i.velocity.x = -i.normal.x * fabsf(i.velocity.x);
        i.held = 1;
        WROutput o = {0};
        for (int k = 0; k < hz && !(o.events & WR_ATTACH); ++k) o = wr_step(&s,&c,&i,dt);
        assert(o.events & WR_ATTACH);
        i.velocity = o.velocity;
        i.held = 0;
        o = wr_step(&s,&c,&i,dt);
        assert(o.events & WR_JUMP);
        i.velocity = o.velocity;
        assert(hypotf(o.velocity.x,o.velocity.y) < c.boost_limit + .001f);
    }
    near_value(hypotf(i.velocity.x,i.velocity.y),c.boost_limit);
}

/* Riding into an obstacle must end the ride, and must not store its speed for a jump. */
static void obstacle(void)
{
    WRState s = {0};
    WRConfig c = wr_defaults();
    WRInput i = start();
    wr_step(&s,&c,&i,.01f);
    i.velocity.y = 0;
    for (int k = 0; k < 7; ++k) wr_step(&s,&c,&i,.01f);
    WRState held = s;
    i.held = 0;
    near_value(wr_step(&held,&c,&i,.01f).velocity.y, c.jump_boost);
    i.held = 1;
    int k = 0;
    while (s.wall && k < 100) { wr_step(&s,&c,&i,.01f); ++k; }
    assert(k > 3 && k < 15);
}

/* Any numbers a menu or config file can hold end in a config the solver accepts. */
static void settings(void)
{
    int n = 0;
    const WRSetting *r = wr_settings(&n);
    WRConfig d = wr_defaults(), same = d;
    assert(n == (int)(sizeof d / sizeof(float)));
    wr_sanitize(&same);
    for (int k = 0; k < n; ++k) assert(wr_setting_get(&d,&r[k]) == wr_setting_get(&same,&r[k]));
    for (int k = 0; k < n; ++k) for (int m = 0; m < 4; ++m) {
        WRConfig c = d;
        float bad[] = {-1e9f, 1e9f, NAN, INFINITY};
        if (r[k].toggle) continue;
        *(float *)((char *)&c + r[k].offset) = bad[m];
        wr_sanitize(&c);
        WRState s = {0};
        WRInput i = start();
        assert(wr_step(&s,&c,&i,.01f).override_velocity);
    }
}

int main(void)
{
    drift(); obstacle(); settings();
    chain(30); chain(60); chain(240);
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
    i.velocity = o.velocity;
    i.held = 0;
    o = STEP();
    near_value(o.velocity.x,-sqrtf(11*11-9)); /* boost_limit holds the total at 11 */
    near_value(o.velocity.y,3);
    i.velocity = o.velocity;
    i.held = 1;
    i.wall = 3;
    assert(!STEP().events);
    i.wall = 2;
    for (int k=0;k<30;++k) assert(!STEP().events);
    i.position.x = 2;
    assert(!STEP().events); /* still flying away from it */
    i.velocity.y = -3;
    assert(STEP().events == WR_ATTACH);
    near_value(s.speed,11);
    c.jump_on_release = 0;
    i.jump_pressed = 1;
    assert(STEP().events & WR_JUMP);
    i.jump_pressed = 0;
    i.wall = 3;
    for (int k=0;k<27;++k) STEP();
    assert(s.wall == 3);
    i.held = 0;
    assert(STEP().events == WR_DETACH);
    i.grounded = 1;
    STEP();
    i = start();
    i.velocity.y = 100;
    near_value(STEP().velocity.y,c.max_speed);
    i.jump_pressed = 1;
    i.velocity.y = c.max_speed;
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
