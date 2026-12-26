// The generator's bot (mods/parkour-gen/core/parkour_bot.h) plays courses through the real sandbox: SandboxApp, Jolt
// and the parkour mode. The bot still plans each move in its own small world; here every key press goes to the sandbox.

#define SB_GL_LOADER_IMPLEMENTATION
#include "parkour_movement.h"
#include "gl_loader.h"
#include "sandbox_app.h"

#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "parkour_bot.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

using namespace sb;

PkgCourse g_course;
BotRun    g_run;

// What the bot needs to know about the player, read from the sandbox
void read_body(const SandboxApp& a, BotRun& b, int near_box) {
    BotBody& s = b.body;
    s.q  = a.qm_state;
    s.gr = a.gr_state;
    std::memset(&s.qt, 0, sizeof(s.qt));
    const Vec3 at = a.player_char.feet_pos;
    s.q.pos[0] = at.x; s.q.pos[1] = at.y; s.q.pos[2] = at.z;
    s.grounded = a.player_char.on_ground ? 1 : 0;
    s.on       = -1;
    s.slope[0] = s.slope[1] = 0.0f; s.slope[2] = 1.0f;
    if (s.q.wall_running) {
        const float into[3] = {-s.q.wall_normal[0], -s.q.wall_normal[1], 0.0f};
        qm_wall_probe_result_t hit;
        b.world.wall_hit = -1;
        s.on = bot_probe(s.q.pos, into, 0.8f, &hit, &b.world) ? b.world.wall_hit : near_box;
        s.grounded = 0;
        return;
    }
    if (!s.grounded) return;
    float best = 0.6f;
    for (int i = 0; i < b.world.n; ++i) {
        // The capsule may stand with its middle just past an edge
        for (int k = 0; k < 9; ++k) {
            const float r = k ? BOT_R : 0.0f, w = static_cast<float>(k) * 0.785398f;
            float z;
            if (!bot_top_at(&b.world.b[i], s.q.pos[0] + r * std::cos(w), s.q.pos[1] + r * std::sin(w), &z)) continue;
            const float gap = std::fabs(z - s.q.pos[2]);
            if (gap >= best) continue;
            best = gap;
            s.on = i;
            for (int c = 0; c < 3; ++c) s.slope[c] = b.world.b[i].u[c];
        }
    }
}

void send(SandboxApp& a, const BotInput& in) {
    InputFrame f{};
    const bool  jump = in.jump != 0;
    f.move_forward   = jump ? 1.0f : 1.0f - in.let_go;
    f.move_right     = jump ? 0.0f : in.strafe;
    f.jump_pressed   = f.jump_held = jump;
    f.crouch_held    = in.crouch || in.unhook;
    f.crouch_pressed = in.unhook != 0;
    f.analog_move_active = true; // a stick, not keys: small steering changes are no strafe taps
    f.sprint_held    = true;
    f.grapple_pressed = f.grapple_held = in.hook != 0;
    a.cam_yaw_rad   = in.yaw;
    a.cam_pitch_rad = in.pitch;
    a.step_frame(f, BOT_DT);
}

struct Result {
    float       distance = 0.0f;
    int         pieces = 0, hooks = 0, skipped = 0;
    int         trips = 0; // times a bend in a wall cost speed: it must feel like one wall
    bool        ok = false;
    std::string why;
};

const char* kind_name(int k) {
    static const char* const names[] = {"start", "platform", "ramp", "wall", "ledge", "finish", "anchor"};
    return k >= 0 && k < 7 ? names[k] : "?";
}

int g_style = PKG_STYLE_MIXED;

Result play(SandboxApp& a, int type, int difficulty, int seed, float goal, bool verbose, BotError err = {0.0f, 0.0f}) {
    Result res;
    a.enter_parkour();
    a.parkour.options              = {};
    a.parkour.options.style        = g_style;
    a.parkour.options.difficulty   = difficulty;
    a.parkour.options.grapple_free = type == PKG_COURSE_GRAPPLE_FREE;
    a.parkour.seed_text            = std::to_string(seed);
    a.parkour_restart(false);
    a.parkour_play();
    for (int i = 0; i < 6; ++i) a.step_frame(InputFrame{}, BOT_DT);

    qm_params_t prm;
    pkg_movement_params(&prm);
    g_course = a.parkour.course();
    bot_start(&g_run, &g_course, &prm, static_cast<uint64_t>(seed));
    uint32_t here = 0;
    int again = 0;
    char why[200];
    while (a.parkour.distance < goal) {
        g_course = a.parkour.course();
        const PkgPiece* at = bot_by_id(&g_course, here);
        const uint32_t next = bot_next_route(&g_course, here), after = next ? bot_next_route(&g_course, next) : 0;
        if (!at || !next || !after) { res.why = "the course ended"; break; }
        bot_load_world(&g_run, next);
        const int from = bot_box_of(&g_run.world, here), to = bot_box_of(&g_run.world, next), then = bot_box_of(&g_run.world, after);
        read_body(a, g_run, from);
        const BotBody start = g_run.body;
        const PkgPiece target = *g_run.world.b[to].p;

        BotPlan plan{};
        const bool found = bot_choose(&g_run, &start, from, to, then, &plan) != 0;
        if (!found) {
            std::snprintf(why, sizeof(why), "no plan from %s %u to %s %u (move %d) at %.1f m/s", kind_name(at->kind), here,
                          kind_name(target.kind), next, target.move, qm_horiz_speed(start.q.vel));
            res.why = why;
            break;
        }

        if (verbose) std::printf("%u -> %u: move %d, jump at tick %d, double %d after, crouch %d, window %d, %s\n", here, next, target.move, plan.jump, plan.dbl, plan.crouch, plan.window,
                                 g_run.any_line ? "nothing clean" : "clean");
        BotBody ghost = start; // the same presses in the bot's own world, to compare
        BotEnd end = BOT_FLYING;
        const int swing = target.move == PKG_MOVE_GRAPPLE;
        BotBody shadow = start;
        const int jump = std::max(1, plan.jump), dbl = plan.dbl;
        bool pulled = false;
        // The same mistakes as bot_play makes in the generator's own test
        const auto off = [&] { return static_cast<int>(std::lroundf(err.timing_sec * bot_rand(&g_run) / BOT_DT)); };
        const int press  = jump >= BOT_NO_JUMP ? jump : std::max(1, jump + off());
        const int second = dbl > 0 && !swing ? press + std::max(2, dbl + off()) : 0;
        BotPlan shot = plan;
        if (swing) shot.hook = std::max(1, plan.hook + off());
        if (swing && plan.hold > 0) shot.hold += off();
        float aim = 0.0f, shot_off = 0.0f;
        int settled = 0;
        for (int t = 0; t < 420 && end == BOT_FLYING && a.parkour.phase != ParkourPhase::Falling; ++t) {
            if (verbose) { // the bot's own world, beside the sandbox
                BotInput own = bot_drive(&shadow, at, &target, &plan, 0.0f);
                if (swing && t >= jump) own = bot_swing(&g_run, &shadow, at, &target, &plan, t - jump, 0.0f, 0.0f);
                else own.jump = t == jump || (!swing && dbl > 0 && t == jump + dbl);
                own.crouch = t <= jump ? at->kind != PKG_WALL && bot_crouches(&plan, &shadow, t, jump) : target.kind == PKG_SLIDE_RAMP;
                bot_tick(&g_run.world, &g_run.prm, g_run.gp, &shadow, own);
            }
            const BotBody& s = g_run.body;
            if (t % 15 == 0) aim = err.aim_rad * bot_rand(&g_run);
            if (t % 12 == 0) shot_off = 0.25f * err.aim_rad * bot_rand(&g_run);
            BotInput in = bot_drive(&s, at, &target, &plan, aim);
            if (swing && t >= press) in = bot_swing(&g_run, &s, at, &target, &shot, t - press, 0.25f * aim, shot_off);
            else in.jump = t == press || (second > 0 && t == second);
            in.crouch = t <= press ? at->kind != PKG_WALL && bot_crouches(&plan, &s, t, press) : target.kind == PKG_SLIDE_RAMP;
            send(a, in);
            const float was = s.q.wall_running && s.on >= 0 ? qm_horiz_speed(s.q.vel) : 0.0f;
            // Running off the end of a wall, the player still holds on for a moment: that is the old wall, not the next one
            const int holding = s.q.wall_running && s.on >= 0 && target.move != PKG_MOVE_WALL_ON ? s.on : to;
            const float n0 = s.q.wall_normal[0], n1 = s.q.wall_normal[1];
            read_body(a, g_run, holding);
            if (g_run.body.on == holding && holding != to && n0 * a.qm_state.wall_normal[0] + n1 * a.qm_state.wall_normal[1] < 0.5f) read_body(a, g_run, to);
            res.trips += target.move == PKG_MOVE_WALL_ON && s.q.wall_running && qm_horiz_speed(s.q.vel) < was - 0.8f;
            pulled = pulled || a.gr_state.phase == GR_PULLING;
            if (a.apex_traversal.is_active()) continue;
            // Touching the lip while still coming over it is not standing on it yet: walk on
            const BotBody& b = g_run.body;
            float z;
            if (b.grounded && b.on == to && t < 400 && (b.q.vel[2] > 0.01f || !bot_floor_at(&g_run.world.b[to], b.q.pos[0], b.q.pos[1], &z))) continue;
            end = bot_check(&g_run, &g_run.body, from, to, &target, t - press);
            if (target.move == PKG_MOVE_WALL_ON && end == BOT_REACHED && ++settled < 4) end = BOT_FLYING; // past the corner, not on it
            if (verbose && (t % 3 == 0 || end != BOT_FLYING)) {
                const BotBody& n = g_run.body;
                std::printf("    t%3d j%d on %2d g%d w%d m%d gr%d pos %.2f %.2f %.2f v %.1f %.1f\n", t, in.jump, n.on, n.grounded, n.q.wall_running,
                            a.apex_traversal.is_active(), n.gr.phase, n.q.pos[0], n.q.pos[1], n.q.pos[2], qm_horiz_speed(n.q.vel), n.q.vel[2]);
                std::printf("      its own world:  on %2d g%d w%d m%d gr%d pos %.2f %.2f %.2f v %.1f %.1f\n", shadow.on, shadow.grounded, shadow.q.wall_running,
                            shadow.qt.active, shadow.gr.phase, shadow.q.pos[0], shadow.q.pos[1], shadow.q.pos[2], qm_horiz_speed(shadow.q.vel), shadow.q.vel[2]);
            }
        }
        if (end == BOT_LOST && g_run.body.grounded && g_run.body.on == from && ++again < 4) continue;
        if (end != BOT_REACHED && g_run.body.grounded && g_run.body.on == then) { // flew over it, onto the piece after
            again = 0;
            ++res.skipped;
            here = after;
            continue;
        }
        // Among many walls a mistake often ends on another piece of the route: carry on from there, as the generator's test does
        if (end == BOT_LOST && g_style != PKG_STYLE_MIXED && g_run.body.on >= 0 && ++again < 6) {
            const PkgPiece* on = g_run.world.b[g_run.body.on].p;
            if (!on->optional && on->kind != PKG_ANCHOR && (on->kind == PKG_WALL || g_run.body.grounded)) {
                here = on->id;
                continue;
            }
        }
        if (end != BOT_REACHED) {
            int t = 0;
            const int bot = bot_play(&g_run, &ghost, from, to, &plan, BotError{0, 0}, &t);
            const Vec3 f = a.player_char.feet_pos;
            std::snprintf(why, sizeof(why), "missed %s %u from %s %u (move %d, window %d, bot's world: %d), ended %.1f %.1f %.1f of its middle",
                          kind_name(target.kind), next, kind_name(at->kind), here, target.move, plan.window, bot,
                          f.x - target.center[0], f.y - target.center[1], f.z - target.center[2]);
            res.why = why;
            break;
        }
        res.hooks += pulled;
        again = 0;
        ++res.pieces;
        here = next;
    }
    res.distance = a.parkour.distance;
    res.ok       = a.parkour.distance >= goal;
    a.leave_parkour();
    return res;
}

} // namespace

// Mean distance out of `goal` with presses up to 120 ms off and aim up to 8 degrees off, one line per course type
bool check_tiers(SandboxApp& app, int seeds, float goal, int only_type = -1, int only_tier = -1) {
    bool ok = true;
    std::printf("presses up to 120 ms off, aim up to 8 degrees off: mean distance out of %.0f m (%d seeds)\n", goal, seeds);
    for (int type = 0; type < PKG_COURSE_TYPE_COUNT; ++type) {
        if (only_type >= 0 && type != only_type) continue;
        float mean[PKG_DIFFICULTY_COUNT] = {};
        std::string line;
        for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) {
            if (only_tier >= 0 && d != only_tier) continue;
            int through = 0;
            for (int s = 0; s < seeds; ++s) {
                const Result r = play(app, type, d, 5000 + s, goal, false, BotError{0.12f, 8.0f * 0.0174533f});
                mean[d] += std::min(r.distance, goal) / static_cast<float>(seeds);
                through += r.ok;
            }
            char part[64];
            std::snprintf(part, sizeof(part), "  %s %.0f (%d/%d)", pkg_difficulty_name(static_cast<PkgDifficulty>(d)), mean[d], through, seeds);
            line += part;
        }
        // As the generator's own check: from Easy on, every tier costs a fifth of the way
        const bool pass = only_tier >= 0 || (mean[2] <= 0.8f * mean[1] && mean[3] <= 0.8f * mean[2]);
        std::printf("[%s] %s, %s:%s\n", pass ? "PASS" : "FAIL", pkg_style_name(static_cast<PkgCourseStyle>(g_style)), pkg_course_type_name(static_cast<PkgCourseType>(type)), line.c_str());
        std::fflush(stdout);
        ok = ok && pass;
    }
    return ok;
}

// First argument mixed, walls or climb picks the course style (default mixed); then:
// parkour_play_test [seeds] [metres] [type] [first seed] [tier], parkour_play_test tiers [seeds] [type] [tier], or parkour_play_test one <type> <difficulty> <seed> [metres]
int main(int argc, char** argv) {
    SandboxApp app{};
    if (!app.init_headless()) return 1;
    app.adv_persist_to_disk = false;
    app.physics_tick_hz     = 60; // the bot's clock
    for (int i = 0; argc > 1 && i < PKG_STYLE_COUNT; ++i) {
        std::string name = pkg_style_name(static_cast<PkgCourseStyle>(i));
        name[0] = static_cast<char>(name[0] - 'A' + 'a');
        if (name != argv[1]) continue;
        g_style = i;
        --argc;
        ++argv;
        break;
    }
    // A climb counts metres up: about a fifth of its way
    const float usual = g_style == PKG_STYLE_CLIMB ? 80.0f : 400.0f, long_run = g_style == PKG_STYLE_CLIMB ? 150.0f : 500.0f;
    if (argc > 4 && std::string(argv[1]) == "one") {
        const Result r = play(app, std::atoi(argv[2]), std::atoi(argv[3]), std::atoi(argv[4]), argc > 5 ? static_cast<float>(std::atof(argv[5])) : usual, true);
        std::printf("%.0f m, %d pieces: %s\n", r.distance, r.pieces, r.why.c_str());
        return r.ok ? 0 : 1;
    }
    if (argc > 1 && std::string(argv[1]) == "tiers") {
        const bool ok = check_tiers(app, argc > 2 ? std::atoi(argv[2]) : 48, long_run, argc > 3 ? std::atoi(argv[3]) : -1, argc > 4 ? std::atoi(argv[4]) : -1);
        app.shutdown();
        return ok ? 0 : 1;
    }
    const int   seeds = argc > 1 ? std::atoi(argv[1]) : 8;
    const float goal  = argc > 2 ? static_cast<float>(std::atof(argv[2])) : usual;
    const int   only  = argc > 3 ? std::atoi(argv[3]) : -1;
    const int   first = argc > 4 ? std::atoi(argv[4]) : 1;
    const int   tier  = argc > 5 ? std::atoi(argv[5]) : -1;
    int failed = 0;
    for (int type = 0; type < PKG_COURSE_TYPE_COUNT; ++type) {
        if (only >= 0 && type != only) continue;
        for (int d = 0; d < PKG_DIFFICULTY_COUNT; ++d) {
            if (tier >= 0 && d != tier) continue;
            const auto t0 = std::chrono::steady_clock::now();
            int ok = 0, hooks = 0, skipped = 0, trips = 0;
            for (int seed = first; seed < first + seeds; ++seed) {
                const Result r = play(app, type, d, seed, goal, false);
                ok += r.ok;
                hooks += r.hooks;
                skipped += r.skipped;
                trips += r.trips;
                if (!r.ok) std::printf("  seed %d fell at %.0f m: %s\n", seed, r.distance, r.why.c_str());
            }
            if (type == PKG_COURSE_GRAPPLE && hooks == 0) { std::printf("  no grapple was used\n"); ok = 0; }
            if (trips > 0) std::printf("  %d bumps in curved walls\n", trips);
            const bool pass = ok == seeds && trips * 4 <= seeds;
            failed += !pass;
            std::printf("[%s] %s, %s, %s: %d of %d runs reach %.0f m, %d grapples, %d pieces flown over (%.1f s)\n", pass ? "PASS" : "FAIL",
                        pkg_style_name(static_cast<PkgCourseStyle>(g_style)), pkg_course_type_name(static_cast<PkgCourseType>(type)), pkg_difficulty_name(static_cast<PkgDifficulty>(d)), ok, seeds, goal, hooks, skipped,
                        std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
            std::fflush(stdout);
        }
    }
    if (only < 0) failed += !check_tiers(app, 48, long_run);
    app.shutdown();
    return failed == 0 ? 0 : 1;
}
