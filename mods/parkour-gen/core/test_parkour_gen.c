/* test_parkour_gen.c - the generator's promises, and a bot that has to play what it builds. */
#include "parkour_bot.h"

#include <stdio.h>
#include <time.h>

static int g_checks, g_fails;
#define CHECK(cond, ...) do { ++g_checks; if (!(cond)) { ++g_fails; printf("  FAIL %s:%d: ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

static PkgCourse g_a, g_b;
static BotRun    g_run;
static PkgCourseStyle g_style; /* the style config() asks for */

static PkgConfig config(uint64_t seed, int difficulty, int type, float length) {
    PkgConfig c;
    memset(&c, 0, sizeof(c));
    c.seed = seed;
    c.difficulty = (PkgDifficulty)difficulty;
    c.length = length;
    c.limits = pkg_titanfall2_limits();
    c.course_type = (PkgCourseType)type;
    c.grapple = pkg_titanfall2_grapple();
    c.style = g_style;
    return c;
}

static int near_to(float a, float b) { return fabsf(a - b) <= 1e-4f * fmaxf(1.0f, fabsf(b)); }

static void test_limits_match_presets(void) {
    qm_params_t q;
    gr_params_t g;
    qm_preset_defaults(QM_PRESET_TITANFALL2, &q);
    gr_params_defaults(GR_PRESET_TITANFALL2, &g);
    const PkgMoveLimits m = pkg_titanfall2_limits();
    const PkgGrappleLimits h = pkg_titanfall2_grapple();
    CHECK(near_to(m.gravity, q.gravity) && near_to(m.jump_speed, q.jump_speed) && near_to(m.air_jump_speed, q.air_jump_speed) &&
          near_to(m.slide_jump_speed, q.slide_jump_speed) && near_to(m.run_speed, q.sprint_speed) &&
          near_to(m.slide_speed, q.slide_jump_min_speed), "ground and jump numbers match the preset");
    CHECK(near_to(m.wall_run_speed, q.wall_run_accel / q.wall_run_friction) && near_to(m.wall_run_time, q.wall_run_time_limit) &&
          near_to(m.wall_lift, q.wall_run_up_boost) && near_to(m.wall_climb_accel, q.wall_run_auto_climb * q.wall_run_climb_accel) &&
          near_to(m.wall_friction, q.wall_run_friction) && near_to(m.wall_gravity_ramp, q.wall_run_gravity_ramp) &&
          near_to(m.wall_jump_out, q.wall_jump_out) && near_to(m.wall_jump_up, q.wall_jump_up) &&
          near_to(m.wall_jump_forward, q.wall_jump_input) && near_to(m.wall_reach, q.wall_run_probe_dist),
          "wall numbers match the preset");
    CHECK(near_to(h.range, g.max_length_m) && near_to(h.hook_speed, g.shoot_vel_mps) && near_to(h.pull_delay, g.pull_delay_sec) &&
          near_to(h.pull_speed_min, g.pull_speed_ramp_min) && near_to(h.pull_speed_max, g.pull_speed_ramp_max) &&
          near_to(h.pull_ramp_sec, g.speed_ramp_time_sec) && near_to(h.pull_gravity, g.reel_gravity_min) &&
          near_to(h.arrive_boost, g.reel_arrive_boost) && h.uses == gr_max_charges(&g) &&
          near_to(h.recharge_sec, g.power_cost / g.power_regen * 0.5f) && near_to(h.recharge_delay, g.power_regen_delay_sec),
          "grapple numbers match the preset at half the cooldown");
}

/* ---- same course everywhere -------------------------------------------------------------------------------- */

static uint32_t hash_u32(uint32_t h, uint32_t v) {
    for (int i = 0; i < 4; ++i) h = (h ^ ((v >> (8 * i)) & 0xFF)) * 16777619u;
    return h;
}
static uint32_t hash_f(uint32_t h, float v) {
    uint32_t bits;
    memcpy(&bits, &v, 4);
    return hash_u32(h, bits);
}
static uint32_t course_hash(PkgCourse* c, const PkgConfig* cfg, float step, float to) {
    uint32_t h = 2166136261u, next = 0;
    pkg_init(c, cfg);
    for (float d = 0.0f;; d += step) {
        pkg_advance(c, d < to ? d : to);
        for (int i = 0; i < pkg_piece_count(c); ++i) {
            const PkgPiece* p = pkg_piece_at(c, i);
            if (p->id < next || p->distance > to) continue;
            next = p->id + 1;
            h = hash_u32(hash_u32(hash_u32(h, p->id), (uint32_t)p->kind), (uint32_t)p->move);
            for (int k = 0; k < 3; ++k) h = hash_f(hash_f(h, p->center[k]), p->half[k]);
            h = hash_f(hash_f(hash_f(hash_f(h, p->yaw), p->pitch), p->distance), p->void_y);
        }
        if (d >= to) return h;
    }
}

static void test_determinism(void) {
    /* Pinned: a change here means every saved seed and best time now belongs to another course */
    static const uint32_t pinned[PKG_STYLE_COUNT][PKG_COURSE_TYPE_COUNT][PKG_DIFFICULTY_COUNT] = {
        { { 0x928632ABu, 0x7C630245u, 0xB0E00B21u, 0xBD82CF37u }, { 0xEAA3AEC7u, 0xCCD201C8u, 0x6BD7747Bu, 0x9C4D5DD7u } },
        { { 0xEF27AEB0u, 0xFC289AA3u, 0x93944E9Bu, 0x0EE89005u }, { 0x94327497u, 0xD70174DCu, 0x153EB95Eu, 0x4E5678C4u } },
        { { 0x056E82E9u, 0xBDF77270u, 0x886B82AEu, 0xAB0A3961u }, { 0xF84D8245u, 0xDAFA24BEu, 0x77895E8Cu, 0x96E6B70Du } },
    };
    for (int style = 0; style < PKG_STYLE_COUNT; ++style)
    for (int type = 0; type < PKG_COURSE_TYPE_COUNT; ++type) {
        for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) {
            g_style = (PkgCourseStyle)style;
            const PkgConfig cfg = config(12345, d, type, 0);
            const uint32_t h = course_hash(&g_a, &cfg, 3.7f, 3000.0f);
            CHECK(h == course_hash(&g_b, &cfg, 29.0f, 3000.0f), "same course however often it is advanced (%d/%d)", type, d);
            CHECK(h == pinned[style][type][d], "%s %s %s: pinned course, got 0x%08Xu", pkg_style_name(g_style), pkg_course_type_name((PkgCourseType)type),
                  pkg_difficulty_name((PkgDifficulty)d), h);
            const PkgConfig other = config(12346, d, type, 0);
            CHECK(h != course_hash(&g_b, &other, 29.0f, 3000.0f), "another seed is another course");
        }
    }
    g_style = PKG_STYLE_MIXED;
    /* A faster recharge keeps the layout, a slower one spreads the grapples out */
    PkgConfig fast = config(7, PKG_EASY, PKG_COURSE_GRAPPLE, 0), slow = fast, base = fast;
    fast.grapple.recharge_sec = 0.0f;
    slow.grapple.recharge_sec = 25.0f;
    const uint32_t h = course_hash(&g_a, &base, 20.0f, 1500.0f);
    CHECK(h == course_hash(&g_a, &fast, 20.0f, 1500.0f) && pkg_layout_recharge(&fast) == pkg_layout_recharge(&base),
          "unlimited grapples do not change the course");
    CHECK(h != course_hash(&g_a, &slow, 20.0f, 1500.0f) && pkg_layout_recharge(&slow) == 25.0f, "a slow recharge does");
}

/* ---- shape of the course ------------------------------------------------------------------------------------ */

static float reach_on(const BotBox* b, const float n[3]) {
    return b->h[0] * fabsf(bot_dot(b->r, n)) + b->h[1] * fabsf(bot_dot(b->f, n)) + b->h[2] * fabsf(bot_dot(b->u, n));
}
static int overlap(const BotBox* a, const BotBox* b) {
    const float d[3] = { b->c[0] - a->c[0], b->c[1] - a->c[1], b->c[2] - a->c[2] };
    if (bot_dot(d, d) > (a->rad + b->rad) * (a->rad + b->rad)) return 0;
    const float* ax[6] = { a->r, a->f, a->u, b->r, b->f, b->u };
    for (int i = 0; i < 15; ++i) {
        float n[3];
        if (i < 6) {
            memcpy(n, ax[i], sizeof(n));
        } else {
            const float *p = ax[(i - 6) / 3], *q = ax[3 + (i - 6) % 3];
            n[0] = p[1] * q[2] - p[2] * q[1];
            n[1] = p[2] * q[0] - p[0] * q[2];
            n[2] = p[0] * q[1] - p[1] * q[0];
            if (bot_dot(n, n) < 1e-6f) continue;
        }
        if (fabsf(bot_dot(d, n)) >= reach_on(a, n) + reach_on(b, n)) return 0;
    }
    return 1;
}

static void check_course(uint64_t seed, int d, int type, float to) {
    const PkgConfig cfg = config(seed, d, type, 0);
    CHECK(pkg_init(&g_a, &cfg), "init");
    uint32_t next = 0;
    float last_distance = 0.0f, last_yaw = 0.0f, height = 0.0f, stage = 0.0f, slowest = 1.0e6f;
    int overlaps = 0, order = 0, turns = 0, voids = 0, window = 0, most = 0, bad = 0, progress = 0, targets = 0, tension = 0, worst = 0;
    uint32_t section = 0;
    int pieces = 0, walls = 0, blocked = 0, wall_side = 0, low = 0;
    float wall_out[3] = { 0, 0, 0 };
    for (float at = 0.0f; at < to; at += 25.0f) {
        pkg_advance(&g_a, at);
        if (g_style == PKG_STYLE_CLIMB && fmodf(at, 150.0f) < 1.0f && at >= 150.0f) {
            slowest = fminf(slowest, pkg_score(&g_a, at) - stage);
            stage = pkg_score(&g_a, at);
        }
        const int n = pkg_piece_count(&g_a);
        if (n > most) most = n;
        if (pkg_piece_at(&g_a, n) || pkg_piece_at(&g_a, -1)) ++window;
        if (pkg_piece_at(&g_a, n - 1)->distance < at + PKG_AHEAD_M - 60.0f || (at > 60.0f && pkg_piece_at(&g_a, 0)->distance > at)) ++window;
        for (int i = 0; i < n; ++i) {
            const PkgPiece* p = pkg_piece_at(&g_a, i);
            if (p->id < next) continue;
            if (p->id != next || p->distance < last_distance) ++order;
            next = p->id + 1;
            last_distance = p->distance;
            for (int k = 0; k < 3; ++k) bad += !isfinite(p->center[k]) || !(p->half[k] > 0.1f);
            const int route = !p->optional && p->kind != PKG_ANCHOR;
            if (route) {
                const float turn = fabsf(p->yaw - last_yaw);
                if (g_style == PKG_STYLE_CLIMB ? fminf(turn, 6.28319f - turn) > 0.85f : turn > 0.75f || fabsf(p->yaw) > 1.05f) ++turns;
                if (p->climbed < height || (g_style == PKG_STYLE_CLIMB && fabsf(p->climbed - pkg_score(&g_a, p->distance)) > 0.01f)) ++order;
                height = p->climbed;
                last_yaw = p->yaw;
                ++pieces;
                walls += p->kind == PKG_WALL;
                /* Without ground in between, a wall facing like the last one is only taken from lower down */
                if (p->kind != PKG_WALL) wall_side = 0;
                else {
                    const float wx = cosf(p->yaw), wy = sinf(p->yaw), nx = p->center[0] - p->entry[0], ny = p->center[1] - p->entry[1];
                    const int side = nx * wx + ny * wy > 0.0f ? 1 : -1;
                    if (wall_side == side && !(p->move == PKG_MOVE_WALL_ON && (hypotf(p->entry[0] - wall_out[0], p->entry[1] - wall_out[1]) < 0.01f ||
                                                                               p->entry[2] < wall_out[2] - 0.5f))) ++blocked;
                    wall_side = side;
                }
                memcpy(wall_out, p->exit, sizeof(wall_out));
                if (p->void_y > fminf(p->entry[2], p->exit[2]) - 5.0f || (g_style != PKG_STYLE_CLIMB && pkg_void_y(&g_a, p->entry) > p->entry[2] - 5.0f)) ++voids;
                if (fabsf(pkg_progress(&g_a, p->entry) - p->distance) > 0.2f) ++progress;
            }
            if (p->move == PKG_MOVE_GRAPPLE) {
                const PkgPiece* a = bot_by_id(&g_a, p->anchor_id);
                if (!a || a->kind != PKG_ANCHOR || a->id >= p->id) ++targets;
            }
            if (type == PKG_COURSE_GRAPPLE_FREE && p->kind == PKG_ANCHOR) ++targets;
            if (p->section != section) {
                section = p->section;
                tension = p->breather ? 0 : tension + 1;
                if (tension > worst) worst = tension;
            }
            BotWorld pair;
            pair.n = 0;
            bot_world_add(&pair, p);
            for (int k = 0; k < i; ++k) {
                pair.n = 1;
                bot_world_add(&pair, pkg_piece_at(&g_a, k));
                if (p->move == PKG_MOVE_WALL_ON && k == i - 1) continue; /* one wall, bent */
                overlaps += overlap(&pair.b[0], &pair.b[1]);
                /* The tower passes above itself: never close over a piece that is not just behind */
                const PkgPiece* below = pkg_piece_at(&g_a, k);
                if (g_style != PKG_STYLE_CLIMB || !route || below->kind == PKG_ANCHOR || below->section + 1 >= p->section) continue;
                pair.b[1].c[2] += 2.5f;
                pair.b[1].h[2] += 2.5f;
                pair.b[1].rad += 2.5f;
                low += overlap(&pair.b[0], &pair.b[1]);
            }
        }
    }
    CHECK(!overlaps, "seed %d tier %d type %d: %d overlapping pairs", (int)seed, d, type, overlaps);
    CHECK(!order && !bad, "ids and distances only go up, sizes are sane (%d, %d)", order, bad);
    CHECK(!turns, "turns stay readable and the course keeps gaining ground: %d", turns);
    CHECK(!voids && !progress, "void height below the route, progress matches it (%d, %d)", voids, progress);
    CHECK(!window && most < PKG_MAX_PIECES / 2, "the window covers the player and stays small (%d, most %d)", window, most);
    if (g_style == PKG_STYLE_WALLS) {
        CHECK(walls * 100 >= pieces * (type == PKG_COURSE_GRAPPLE ? 45 : 50), "seed %d tier %d type %d: %d of %d pieces are walls", (int)seed, d, type, walls, pieces);
        CHECK(!blocked, "no wall is planned that the last one rules out: %d", blocked);
    }
    if (g_style == PKG_STYLE_CLIMB) {
        CHECK(!low, "seed %d tier %d type %d: %d pieces hang low over the route", (int)seed, d, type, low);
        CHECK(slowest > 8.0f, "seed %d tier %d type %d: gains height all the way, at least %.0f m in 150", (int)seed, d, type, slowest);
        CHECK(!blocked, "no wall is planned that the last one rules out: %d", blocked);
    }
    CHECK(!targets, "every grapple move has its target, grapple-free has none: %d", targets);
    CHECK(worst <= ((d <= PKG_EASY ? 1 : d == PKG_MEDIUM ? 3 : 5) + (g_style != PKG_STYLE_MIXED)), "a breather after at most %d phrases", worst);
    CHECK(g_a.fallbacks <= 1 + g_a.section / 200, "filler phrases stay rare: %u of %u", g_a.fallbacks, g_a.section);
}

static void test_shape(void) {
    for (int style = 0; style < PKG_STYLE_COUNT; ++style)
    for (int type = 0; type < PKG_COURSE_TYPE_COUNT; ++type)
        for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d)
            for (uint64_t seed = 1; seed <= 12; ++seed) {
                g_style = (PkgCourseStyle)style;
                check_course(seed * 977, d, type, 3000.0f);
            }
    g_style = PKG_STYLE_MIXED;
}

/* What the player has climbed past is lost, the piece just below is not */
static void test_climb_void(void) {
    g_style = PKG_STYLE_CLIMB;
    for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) {
        const PkgConfig cfg = config(5, d, PKG_COURSE_GRAPPLE_FREE, 0);
        pkg_init(&g_a, &cfg);
        int kept = 0, lost = 0;
        float last = -1.0e9f;
        for (float at = 0.0f; at < 2000.0f; at += 10.0f) {
            pkg_advance(&g_a, at);
            const float up = pkg_score(&g_a, at), low = pkg_void_y(&g_a, pkg_piece_at(&g_a, 0)->entry);
            const float floor_z = up + pkg_piece_at(&g_a, 0)->entry[2] - pkg_piece_at(&g_a, 0)->climbed; /* about where the player is */
            if (low < floor_z - 16.0f) ++lost;
            const PkgPiece* here = NULL;
            const PkgPiece* before = NULL;
            for (int i = 0; i < pkg_piece_count(&g_a); ++i) {
                const PkgPiece* p = pkg_piece_at(&g_a, i);
                if (p->optional || p->kind == PKG_ANCHOR || p->distance > at) continue;
                before = here;
                here = p;
            }
            if (before && fminf(before->entry[2], here->entry[2]) < low + 0.5f) ++kept;
            if (low < last - 6.0f) ++lost;
            last = low;
        }
        CHECK(!kept && !lost, "tier %d: the void follows closely and leaves the last piece (%d, %d)", d, lost, kept);
    }
    g_style = PKG_STYLE_MIXED;
    const PkgConfig cfg = config(5, 1, PKG_COURSE_GRAPPLE_FREE, 0);
    pkg_init(&g_a, &cfg);
    CHECK(pkg_score(&g_a, 123.0f) == 123.0f, "the other styles count metres along the course");
}

static void far_out(void) {
    /* 120 km: hours of play. Kept near zero by rebasing, compared with the doubles inside. */
    const PkgConfig cfg = config(99, PKG_HARD, PKG_COURSE_GRAPPLE, 0);
    pkg_init(&g_a, &cfg);
    float worst = 0.0f, biggest = 0.0f;
    int most = 0, bases = 0;
    double base[3] = { 0, 0, 0 };
    for (float at = 0.0f; at < 120000.0f; at += 100.0f) {
        pkg_advance(&g_a, at);
        const int n = pkg_piece_count(&g_a);
        if (n > most) most = n;
        const PkgPiece* p = pkg_piece_at(&g_a, 0);
        if (sqrtf(bot_dot(p->center, p->center)) > PKG_REBASE_M) {
            float shift[3];
            pkg_rebase(&g_a, p->entry, shift);
            for (int k = 0; k < 3; ++k) base[k] += (double)shift[k];
            ++bases;
        }
        for (int i = 0; i < n; ++i) {
            p = pkg_piece_at(&g_a, i);
            const PkgVec3d t = g_a.centers[p->id % PKG_MAX_PIECES];
            const double e[3] = { t.x - base[0] - (double)p->center[0], t.y - base[1] - (double)p->center[1], t.z - base[2] - (double)p->center[2] };
            for (int k = 0; k < 3; ++k) {
                if (fabs(e[k]) > (double)worst) worst = (float)fabs(e[k]);
                if (fabsf(p->center[k]) > biggest) biggest = fabsf(p->center[k]);
            }
        }
    }
    CHECK(bases > (g_style == PKG_STYLE_CLIMB ? 4 : 10) && worst < 0.0005f && biggest < PKG_REBASE_M + 400.0f,
          "120 km out: %d rebases, positions within %.5f m, largest coordinate %.0f", bases, worst, biggest);
    CHECK(most < PKG_MAX_PIECES / 2 && g_a.fallbacks * 200 <= g_a.section, "still small after 120 km: %d pieces", most);
}

static void test_far_out(void) {
    far_out();
    g_style = PKG_STYLE_CLIMB; /* straight up: tens of kilometres high */
    far_out();
    g_style = PKG_STYLE_MIXED;
}

static void test_edges(void) {
    PkgConfig c = config(1, PKG_EASY, 0, 0);
    c.limits.gravity = 0.0f;
    CHECK(!pkg_init(&g_a, &c) && pkg_piece_count(&g_a) == 0 && !pkg_piece_at(&g_a, 0), "zero gravity is refused");
    c = config(1, 9, 0, 0);
    CHECK(!pkg_init(&g_a, &c), "unknown difficulty is refused");
    c = config(1, 0, 0, NAN);
    CHECK(!pkg_init(&g_a, &c) && !pkg_advance(&g_a, 10.0f) && !pkg_init(&g_a, NULL), "bad length and missing config are refused");
    c = config(1, 0, PKG_COURSE_GRAPPLE, 0);
    c.grapple.uses = 0;
    CHECK(!pkg_init(&g_a, &c), "a grapple course needs a grapple");
    c = config(1, 2, 0, 0);
    pkg_init(&g_a, &c);
    CHECK(!pkg_advance(&g_a, NAN) && !pkg_advance(&g_a, 0.0f) && !pkg_advance(&g_a, -50.0f), "odd distances change nothing");
    CHECK(pkg_advance(&g_a, 30000.0f) && pkg_piece_count(&g_a) > 5, "a huge jump ahead is fine");
    float feet[3], yaw;
    pkg_init(&g_a, &c);
    pkg_spawn(&g_a, feet, &yaw);
    const PkgPiece* start = pkg_piece_at(&g_a, 0);
    CHECK(start->kind == PKG_START && yaw == start->yaw && fabsf(feet[2] - start->center[2] - start->half[2]) < 1e-5f &&
          pkg_progress(&g_a, feet) == 0.0f, "the spawn stands on the start");
    CHECK(!pkg_finished(&g_a, feet) && !pkg_finish_distance(&g_a, NULL), "endless has no finish");
    g_b = g_a;
    pkg_advance(&g_a, 500.0f);
    pkg_advance(&g_b, 500.0f);
    CHECK(memcmp(&g_a, &g_b, sizeof(g_a)) == 0, "a copied course goes on the same way");
}

static void test_fixed_length(void) {
    static const float ways[3] = { 150.0f, 400.0f, 1200.0f }, heights[3] = { 40.0f, 100.0f, 300.0f };
    for (int style = 0; style < PKG_STYLE_COUNT; ++style)
    for (int type = 0; type < PKG_COURSE_TYPE_COUNT; ++type) {
        for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) {
            for (int l = 0; l < 3; ++l) {
                g_style = (PkgCourseStyle)style;
                const int climb = style == PKG_STYLE_CLIMB;
                const float* lengths = climb ? heights : ways;
                const PkgConfig c = config(40 + (uint64_t)l, d, type, lengths[l]);
                pkg_init(&g_a, &c);
                for (float at = 0.0f; at < (climb ? 12.0f : 1.0f) * lengths[l] + 200.0f; at += 20.0f) pkg_advance(&g_a, at);
                const PkgPiece* f = pkg_piece_at(&g_a, pkg_piece_count(&g_a) - 1);
                float at = 0.0f;
                if (climb) CHECK(f->kind == PKG_FINISH && pkg_finish_distance(&g_a, &at) && f->climbed >= lengths[l] - 1.0f && f->climbed < lengths[l] + 4.0f,
                                 "tier %d: finish for %.0f m up is at %.1f m", d, lengths[l], f->climbed);
                else CHECK(f->kind == PKG_FINISH && pkg_finish_distance(&g_a, &at) && at >= lengths[l] - 10.0f && at < lengths[l] + 60.0f,
                      "tier %d: finish for %.0f m is at %.0f m", d, lengths[l], at);
                float up[3] = { f->entry[0], f->entry[1], f->entry[2] + 5.0f };
                CHECK(pkg_finished(&g_a, f->entry) && !pkg_finished(&g_a, up), "standing on it finishes, flying over does not");
            }
        }
    }
    g_style = PKG_STYLE_MIXED;
}

/* ---- playing it --------------------------------------------------------------------------------------------- */

typedef struct Group { int cleared, runs; float metres; } Group;

static int g_hold_on, g_look;
/* Every grapple landing the bot comes to must be out of reach of slides, double jumps and mantles */
static int g_hooks, g_jumpable;
static void try_without_hook(void* ctx, const PkgPiece* from, const PkgPiece* to, const BotPlan* plan, const BotBody* body) {
    (void)ctx; (void)plan;
    if (to->move != PKG_MOVE_GRAPPLE) return;
    BotPlan jump;
    g_run.no_hook = 1;
    g_jumpable += bot_search(&g_run, body, bot_box_of(&g_run.world, from->id), bot_box_of(&g_run.world, to->id), NULL, 0, 0, &jump);
    g_run.no_hook = 0;
    ++g_hooks;
}

static Group play(int type, int d, uint64_t first, int seeds, float goal, float timing, float aim_deg, int only_jump) {
    qm_params_t prm;
    qm_preset_defaults(QM_PRESET_TITANFALL2, &prm);
    Group g = { 0, seeds, 0.0f };
    for (uint64_t s = first; s < first + (uint64_t)seeds; ++s) {
        const PkgConfig cfg = config(s, d, type, 0);
        const BotError err = { timing, aim_deg * 0.0174533f };
        pkg_init(&g_a, &cfg);
        bot_start(&g_run, &g_a, &prm, s);
        g_run.only_jump = only_jump;
        g_run.hold_on = g_hold_on;
        g_run.look = g_look;
        const int ok = bot_run(&g_run, goal, err, timing == 0.0f ? try_without_hook : NULL, NULL);
        g.cleared += ok;
        g.metres += g_run.distance / (float)seeds;
        if (timing == 0.0f)
            CHECK(ok, "%s %s seed %d: clean run ends at %.0f m, %s id %u, move %d", pkg_course_type_name(cfg.course_type),
                  pkg_difficulty_name(cfg.difficulty), (int)s, g_run.distance, g_run.no_plan ? "no way to" : "missed", g_run.to.id, g_run.to.move);
        CHECK(g_run.dry == 0, "a grapple was needed with no charge, seed %d", (int)s);
        if (type == PKG_COURSE_GRAPPLE && timing == 0.0f)
            CHECK(g_run.grapples >= (int)(goal / 250.0f) && (d > PKG_EASY || g_run.min_charges >= 2),
                  "tier %d: %d grapples, at least %d charges in hand", d, g_run.grapples, g_run.min_charges);
    }
    return g;
}

static void clean_runs(PkgCourseType type, float goal) {
    printf("  clean runs, %.0f m each\n", goal);
    for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) {
        const clock_t t = clock();
        const Group g = play(type, d, 1000, 6, goal, 0.0f, 0.0f, 0);
        printf("    %-12s %-9s %d/%d (%.1f s)\n", pkg_course_type_name(type), pkg_difficulty_name((PkgDifficulty)d), g.cleared, g.runs,
               (double)(clock() - t) / CLOCKS_PER_SEC);
    }
}

static void test_walls_free(void) {
    g_style = PKG_STYLE_WALLS;
    clean_runs(PKG_COURSE_GRAPPLE_FREE, 700.0f);
    for (int d = PKG_MEDIUM; d <= PKG_HARD; ++d) play(PKG_COURSE_GRAPPLE_FREE, d, 2000, 1, 3000.0f, 0.0f, 0.0f, 0);
    const Group n = play(PKG_COURSE_GRAPPLE_FREE, PKG_VERY_EASY, 3000, 6, 700.0f, 0.12f, 6.0f, 1);
    printf("    newcomer (no slide, no double jump, +-120 ms, +-6 deg) on Very easy: %d/%d, %.0f m\n", n.cleared, n.runs, n.metres);
    CHECK(n.metres > 400.0f, "a newcomer gets far on Very easy walls: %.0f m", n.metres);
    g_style = PKG_STYLE_MIXED;
}
static void test_walls_grapple(void) {
    g_style = PKG_STYLE_WALLS;
    clean_runs(PKG_COURSE_GRAPPLE, 700.0f);
    printf("    %d of %d grapple landings can be reached without the hook\n", g_jumpable, g_hooks);
    CHECK(g_hooks > 50 && g_jumpable == 0, "grapple landings need the grapple: %d of %d do not", g_jumpable, g_hooks);
    g_style = PKG_STYLE_MIXED;
}

static void climb_runs(PkgCourseType type) {
    g_style = PKG_STYLE_CLIMB;
    clean_runs(type, 500.0f);
    for (int d = PKG_MEDIUM; d <= PKG_HARD; ++d) play(type, d, 2000, 1, 2000.0f, 0.0f, 0.0f, 0);
    if (type == PKG_COURSE_GRAPPLE) {
        printf("    %d of %d grapple landings can be reached without the hook\n", g_jumpable, g_hooks);
        CHECK(g_hooks > 50 && g_jumpable == 0, "grapple landings need the grapple: %d of %d do not", g_jumpable, g_hooks);
    } else {
        const Group n = play(type, PKG_VERY_EASY, 3000, 6, 700.0f, 0.12f, 6.0f, 1);
        printf("    newcomer (no slide, no double jump, +-120 ms, +-6 deg) on Very easy: %d/%d, %.0f m\n", n.cleared, n.runs, n.metres);
        CHECK(n.metres > 400.0f, "a newcomer gets far on a Very easy climb: %.0f m", n.metres);
    }
    g_style = PKG_STYLE_MIXED;
}
static void test_climb_free(void) { climb_runs(PKG_COURSE_GRAPPLE_FREE); }
static void test_climb_grapple(void) { climb_runs(PKG_COURSE_GRAPPLE); }

static void test_beatable_free(void) {
    clean_runs(PKG_COURSE_GRAPPLE_FREE, 700.0f);
    /* At the cap of the tiers that are tight */
    for (int d = PKG_MEDIUM; d <= PKG_HARD; ++d) play(PKG_COURSE_GRAPPLE_FREE, d, 2000, 2, 3500.0f, 0.0f, 0.0f, 0);
    const Group n = play(PKG_COURSE_GRAPPLE_FREE, PKG_VERY_EASY, 3000, 6, 700.0f, 0.12f, 6.0f, 1);
    printf("    newcomer (run and jump only, +-120 ms, +-6 deg) on Very easy: %d/%d, %.0f m\n", n.cleared, n.runs, n.metres);
    CHECK(n.metres > 500.0f, "a newcomer gets far on Very easy: %.0f m", n.metres);
}

static void test_beatable_grapple(void) {
    clean_runs(PKG_COURSE_GRAPPLE, 700.0f);
    g_hold_on = 1; /* never letting go early must be enough on every tier */
    for (g_look = 0; g_look < 3; ++g_look) /* level, at the landing, at the hook */
        for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) play(PKG_COURSE_GRAPPLE, d, 4000 + (uint64_t)g_look, 1, 600.0f, 0.0f, 0.0f, 0);
    g_hold_on = g_look = 0;
    printf("    %d of %d grapple landings can be reached without the hook\n", g_jumpable, g_hooks);
    CHECK(g_hooks > 100 && g_jumpable == 0, "grapple landings need the grapple: %d of %d do not", g_jumpable, g_hooks);
}

/* Not only the best plan: any take-off in the last half second, hooking soon or late, holding on, wherever the player looks */
static int g_tries[4], g_worked[4];
static void try_every_way(void* ctx, const PkgPiece* from, const PkgPiece* to, const BotPlan* best, const BotBody* body) {
    static const int hooks[3] = { 3, 14, 28 };
    const int d = *(const int*)ctx, a = bot_box_of(&g_run.world, from->id), b = bot_box_of(&g_run.world, to->id);
    BotBody s = *body;
    BotPlan plan;
    int last = 0;
    (void)best;
    if (to->move != PKG_MOVE_GRAPPLE) return;
    memset(&plan, 0, sizeof(plan));
    do bot_tick(&g_run.world, &g_run.prm, g_run.gp, &s, bot_drive(&s, from, to, &plan, 0.0f)); while (++last < 200 && s.on == a);
    s = *body;
    for (int t = 0; t < last; ++t) {
        for (int k = 0; k < 9 && t >= last - 30 && (last - t) % 10 == 2; ++k) {
            BotBody f = s;
            BotEnd end = BOT_FLYING;
            plan.hook = hooks[k % 3];
            g_run.look = k / 3;
            for (int air = 0; air < 260 && end == BOT_FLYING; ++air) {
                bot_tick(&g_run.world, &g_run.prm, g_run.gp, &f, bot_swing(&g_run, &f, from, to, &plan, air, 0.0f, 0.0f));
                end = bot_check(&g_run, &f, a, b, to, air);
            }
            ++g_tries[d];
            g_worked[d] += end == BOT_REACHED;
        }
        g_run.look = 0;
        bot_tick(&g_run.world, &g_run.prm, g_run.gp, &s, bot_drive(&s, from, to, &plan, 0.0f));
    }
}

static void test_grapple_forgives(void) {
    qm_params_t prm;
    qm_preset_defaults(QM_PRESET_TITANFALL2, &prm);
    const BotError none = { 0, 0 };
    printf("  ordinary attempts at a grapple gap that land:");
    for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) {
        for (uint64_t s = 1; s <= 12; ++s) {
            const PkgConfig cfg = config(s, d, PKG_COURSE_GRAPPLE, 0);
            pkg_init(&g_a, &cfg);
            bot_start(&g_run, &g_a, &prm, s);
            bot_run(&g_run, 400.0f, none, try_every_way, &d);
        }
        const int share = 100 * g_worked[d] / (g_tries[d] ? g_tries[d] : 1);
        printf(" %d%%", share);
        CHECK(share >= (d <= PKG_EASY ? 90 : 50), "tier %d: %d%% of ordinary grapple attempts land", d, share);
    }
    printf("\n");
}

static void tiers_differ(PkgCourseType type) {
    float m[PKG_DIFFICULTY_COUNT];
    printf("  mean distance out of 500 m, presses up to 120 ms off, aim up to 8 degrees off\n    %-12s", pkg_course_type_name(type));
    for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) {
        /* fewer seeds cannot tell a fifth from luck where many fall */
        const Group g = play(type, d, 5000, d >= PKG_MEDIUM ? 64 : 24, 500.0f, 0.12f, 8.0f, 0);
        m[d] = fminf(g.metres, 500.0f);
        printf("  %s %.0f (%d/%d)", pkg_difficulty_name((PkgDifficulty)d), g.metres, g.cleared, g.runs);
    }
    printf("\n");
    /* The brief wants Medium hard and every step up felt: from Easy on, each tier costs this bot a fifth of its way.
       Very easy and Easy both let it through nearly always, so between those two only a real drop counts. */
    CHECK(m[0] >= m[1] - 15.0f && m[2] <= 0.8f * m[1] && m[3] <= 0.8f * m[2],
          "harder tiers forgive less: %.0f %.0f %.0f %.0f", m[0], m[1], m[2], m[3]);
}
static void test_tiers_free(void) { tiers_differ(PKG_COURSE_GRAPPLE_FREE); }
static void test_tiers_grapple(void) { tiers_differ(PKG_COURSE_GRAPPLE); }
static void test_tiers_walls_free(void) { g_style = PKG_STYLE_WALLS; tiers_differ(PKG_COURSE_GRAPPLE_FREE); g_style = PKG_STYLE_MIXED; }
static void test_tiers_walls_grapple(void) { g_style = PKG_STYLE_WALLS; tiers_differ(PKG_COURSE_GRAPPLE); g_style = PKG_STYLE_MIXED; }

static void test_tiers_climb_free(void) { g_style = PKG_STYLE_CLIMB; tiers_differ(PKG_COURSE_GRAPPLE_FREE); g_style = PKG_STYLE_MIXED; }
static void test_tiers_climb_grapple(void) { g_style = PKG_STYLE_CLIMB; tiers_differ(PKG_COURSE_GRAPPLE); g_style = PKG_STYLE_MIXED; }

static void test_play_with_rebase_and_finish(void) {
    qm_params_t prm;
    qm_preset_defaults(QM_PRESET_TITANFALL2, &prm);
    const BotError none = { 0, 0 };
    PkgConfig cfg = config(77, PKG_MEDIUM, PKG_COURSE_GRAPPLE, 0);
    pkg_init(&g_a, &cfg);
    bot_start(&g_run, &g_a, &prm, 1);
    g_run.rebase_at = 200.0f;
    CHECK(bot_run(&g_run, 1200.0f, none, NULL, NULL) && g_run.rebases >= 3, "plays on across %d rebases to %.0f m", g_run.rebases, g_run.distance);
    for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) {
        cfg = config(78, d, PKG_COURSE_GRAPPLE_FREE, 300.0f);
        pkg_init(&g_a, &cfg);
        bot_start(&g_run, &g_a, &prm, 1);
        CHECK(bot_run(&g_run, 1.0e6f, none, NULL, NULL) && pkg_finished(&g_a, g_run.body.q.pos), "tier %d: reaches the finish", d);
    }
}

int main(int argc, char** argv) {
    static const struct { const char* name; void (*run)(void); } tests[] = {
        { "limits match the presets", test_limits_match_presets }, { "determinism", test_determinism },
        { "bad input and edges", test_edges },                     { "shape", test_shape },
        { "far from the origin", test_far_out },                   { "fixed length", test_fixed_length },
        { "climb: void and score", test_climb_void },
        { "rebase and finish in play", test_play_with_rebase_and_finish },
        { "beatable without the grapple", test_beatable_free },    { "beatable with the grapple", test_beatable_grapple },
        { "grapple gaps forgive", test_grapple_forgives },
        { "tiers differ without the grapple", test_tiers_free },   { "tiers differ with the grapple", test_tiers_grapple },
        { "walls without the grapple", test_walls_free },      { "walls with the grapple", test_walls_grapple },
        { "walls: tiers without the grapple", test_tiers_walls_free }, { "walls: tiers with the grapple", test_tiers_walls_grapple },
        { "climb without the grapple", test_climb_free },      { "climb with the grapple", test_climb_grapple },
        { "climb: tiers without the grapple", test_tiers_climb_free }, { "climb: tiers with the grapple", test_tiers_climb_grapple },
    };
    const int quick = argc > 1 && strcmp(argv[1], "--no-bot") == 0;
    const char* only = argc > 1 && !quick ? argv[1] : NULL; /* part of a test's name, to run the slow ones side by side */
    for (int i = 0; i < (quick ? 7 : (int)(sizeof(tests) / sizeof(tests[0]))); ++i) {
        if (only && !strstr(tests[i].name, only)) continue;
        const clock_t t = clock();
        printf("%s\n", tests[i].name);
        fflush(stdout);
        tests[i].run();
        printf("  %.1f s\n", (double)(clock() - t) / CLOCKS_PER_SEC);
    }
    printf("%d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
