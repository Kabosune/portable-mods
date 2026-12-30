// Explosions, the shells of the launchers, and what both look like. The arithmetic is in mods/projectiles (blast.h, thrown.h).

#include "sandbox_app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sb {

namespace {

constexpr float M = PG_METERS_PER_UNIT;
constexpr float kOffSurface = 0.05f; // a blast starts just off the wall it sits on

void put(float out[3], Vec3 v) { out[0] = v.x, out[1] = v.y, out[2] = v.z; }
Vec3 vec(const float v[3]) { return {v[0], v[1], v[2]}; }

prj_blast gun_blast(const pg_gun& g) {
    return {g.blast_damage, g.blast_damage_armour, g.blast_inner_u * M, g.blast_outer_u * M, g.blast_force * M};
}
prj_bounce gun_bounce(const pg_gun& g) {
    return {g.bounce_shallow, g.bounce_sharp, g.bounce_along, g.bounce_random, g.bounce_random, g.roll_per_sec, 200.0f * M, 20.0f * M, 0.002f};
}
Vec3 blast_color(int gun) {
    switch (gun) {
    case PG_EPG:         return {0.45f, 0.95f, 0.80f};
    case PG_COLD_WAR:    return {1.00f, 0.42f, 0.30f};
    case PG_THUNDERBOLT: return {0.45f, 0.66f, 1.00f};
    default:             return {1.00f, 0.62f, 0.24f};
    }
}
// The same number for the same seed: the pictures below keep nothing per particle
float rnd(uint32_t seed, uint32_t n) {
    uint32_t x = seed * 747796405u + n * 2891336453u + 1u;
    x = ((x >> ((x >> 28) + 4u)) ^ x) * 277803737u;
    return static_cast<float>(((x >> 22) ^ x) & 0xFFFFFFu) * (1.0f / 16777216.0f);
}
Vec3 rnd_dir(uint32_t seed, uint32_t n) {
    const float z = 2.0f * rnd(seed, n) - 1.0f, a = 2.0f * kPi * rnd(seed, n + 1000u), r = std::sqrt(std::max(0.0f, 1.0f - z * z));
    return {r * std::cos(a), r * std::sin(a), z};
}

} // namespace

// ---- Who is there ----

std::vector<Victim> SandboxApp::victims() const {
    std::vector<Victim> out;
    const int mode = shot_mode();
    const auto add = [&](Victim::Kind kind, int index, Vec3 feet, float height, Vec3 eyes, float half_width) {
        Victim v{};
        v.kind = kind;
        v.index = index;
        v.body.id = static_cast<int>(out.size());
        put(v.body.mid, feet + Vec3{0.0f, 0.0f, 0.5f * height});
        put(v.body.half, {half_width, half_width, 0.5f * height});
        put(v.body.eyes, eyes);
        v.body.armoured = kind == Victim::Armour;
        out.push_back(v);
    };
    const auto tall = [](float crouch) { return kDummyStandHeight * (1.0f - std::clamp(crouch, 0.0f, 1.0f) * (25.0f / 72.0f)); };
    if (mode == 0) {
        for (size_t i = 0; i < dummies.dummies.size(); ++i) {
            const StrafeDummy& d = dummies.dummies[i];
            if (d.active()) add(Victim::Dummy, static_cast<int>(i), d.feet_pos(), tall(d.crouch_amount()), d.zone_aim_point(DummyZone::Head), kTargetHalfWidth);
        }
        for (int i = 0; i < ArmourTargets::kCount; ++i)
            if (const ArmourTarget* t = blasts.armour.standing(i)) add(Victim::Armour, i, t->feet(), ArmourTarget::kHeight, t->eyes(), ArmourTarget::kHalfWidth);
        if (discs_active()) {
            const float r = discs.cfg.radius;
            for (int i = static_cast<int>(discs.discs().size()) - 1; i >= 0; --i) { // the last first: a break takes it off the list
                const Vec3 p = discs.discs()[static_cast<size_t>(i)].pos;
                add(Victim::Disc, i, p - Vec3{0.0f, 0.0f, r}, 2.0f * r, p, r);
            }
        }
    } else if (mode == 2 && duel.bot_alive()) {
        add(Victim::Bot, 0, duel.bot_feet_pos(), tall(duel.bot_crouch_amount()), duel.bot_eye_pos(), kTargetHalfWidth);
    }
    const PlayerBody& me = physics.player_body();
    add(Victim::Player, 0, player_char.feet_pos, player_char.crouching ? me.crouch : me.height, eye_position(), std::min(kTargetHalfWidth, me.radius));
    return out;
}

bool SandboxApp::clear_line(Vec3 a, Vec3 b) const {
    const Vec3 d = b - a;
    const float n = length(d);
    return n < 0.03f || !physics.raycast_world(a, d / n, n - 0.02f).hit;
}

void SandboxApp::push_player(Vec3 dv) {
    dv = dv * blasts.self_push;
    const float n = length(dv);
    if (n < 0.01f) return;
    if (n > BlastRig::kTopPush) dv = dv * (BlastRig::kTopPush / n);
    blasts.push = blasts.push + dv;
    // The feet slide for a moment, or the ground would eat a push along it at once
    blasts.slide_sec = std::max(blasts.slide_sec, std::min(1.0f, 0.003f * length(dv) / M));
}

// Everyone near gets damage and push. Returns how many people and discs were hurt
int SandboxApp::blast(Vec3 at, const prj_blast& b, const BlastSource& src) {
    struct Line { const SandboxApp* app; } line{this};
    const prj_clear_fn clear = [](void* user, const float from[3], const float to[3], int) -> int {
        return static_cast<Line*>(user)->app->clear_line(vec(from), vec(to));
    };
    const float where[3] = {at.x, at.y, at.z};
    BoltPull* pull = src.weapon >= 0 ? bolts.pull(src.pull) : nullptr;
    int   hurt = 0, kills = 0;
    float dealt = 0.0f, armour_dealt = 0.0f, hp_left = -1.0f, armour_left = 0.0f;
    int   armour_hit = 0;
    bool  bot_down = false, armour_down = false;
    blasts.blasts_dealt++;
    for (const Victim& v : victims()) {
        prj_blast_hit h{};
        if (!prj_blast_body(&b, where, &v.body, clear, &line, &h)) continue;
        const Vec3 push = src.push ? vec(h.push) : Vec3{};
        bool killed = false;
        switch (v.kind) {
        case Victim::Dummy: {
            StrafeDummy& d = dummies.dummies[static_cast<size_t>(v.index)];
            const DummyShotResult r = d.apply_blast(h.damage, src.weapon);
            d.shove(push);
            if (!r.hit) continue;
            killed = r.killed;
            if (r.killed) last_dummy_ttk_s = r.ttk_s;
            last_hit_dummy = v.index;
            if (d.cfg.hp_enabled) hp_left = d.hp();
            break;
        }
        case Victim::Bot: {
            const DuelPlayerShotFeedback fb = duel.on_blast(range_sim_time, h.damage, src.weapon < 0);
            duel.push_bot(push);
            if (!fb.hit) continue;
            killed = bot_down = fb.killed;
            hp_left = duel.bot_hp();
            break;
        }
        case Victim::Disc: {
            if (h.damage <= 0.0f || v.index >= static_cast<int>(discs.discs().size())) continue;
            const DiscDamageResult r = discs.damage_disc(v.index, h.damage, eye_position(), at);
            killed = r.broke;
            if (r.broke) weapon_audio.trigger_disc_break();
            break;
        }
        case Victim::Armour:
            if (ArmourTarget* t = blasts.armour.standing(v.index); t && h.damage > 0.0f) {
                armour_down = t->damage(h.damage) || armour_down;
                armour_dealt += h.damage;
                armour_left = t->hp();
                armour_hit++;
            }
            continue;
        case Victim::Player: {
            if (src.spares_player) continue;
            push_player(push);
            DuelPlayerDamageEvent e{};
            if (!blasts.self_damage || shot_mode() != 2 || !duel.hurt_player(range_sim_time, h.damage, e)) continue;
            qm_stim_damaged(&stim); // stops its healing, like a shot of the bot
            if (e.killed) qm_stim_stop(&stim);
            weapon_audio.trigger_player_damaged(false);
            duel_damage_flash = std::max(duel_damage_flash, 0.55f);
            duel_damage_indicators.push_back({at, 0.90f, 0.90f, h.damage, false});
            continue;
        }
        }
        hurt++;
        kills += killed;
        dealt += h.damage;
    }
    if (pull) {
        if (hurt > 0 && pull->hits == 0) pull->hits = 1;
        pull->damage += dealt;
        pull->killed = pull->killed || kills > 0;
        dealt = pull->damage; // the text counts the direct hit too
        armour_dealt = pull->armour_damage += armour_dealt;
    }
    if (hurt > 0 || armour_hit > 0) {
        if (!src.quiet || kills > 0 || armour_down) {
            weapon_audio.trigger_hit_confirm();
            hit_marker_timer = std::max(hit_marker_timer, kills > 0 ? 0.32f : 0.22f);
        } else {
            hit_marker_timer = std::max(hit_marker_timer, 0.12f);
        }
        hit_marker_was_target = true;
        hit_marker_headshot = false;
        char text[200];
        if (hurt > 0)
            std::snprintf(text, sizeof(text), "%s: %d hit  -%.0f HP%s", src.name, hurt, static_cast<double>(dealt),
                          bot_down ? "  ELIMINATED" : kills > 1 ? "  KILLS" : kills == 1 ? "  KILL" : "");
        else
            std::snprintf(text, sizeof(text), "%s: Armour  -%.0f  %s", src.name, static_cast<double>(armour_dealt), armour_down ? "DESTROYED" : "");
        last_hit_text = text;
        if (hurt == 1 && kills == 0 && hp_left >= 0.0f) {
            std::snprintf(text, sizeof(text), "  (%.0f left)", static_cast<double>(hp_left));
            last_hit_text += text;
        } else if (hurt == 0 && !armour_down && armour_hit == 1) {
            std::snprintf(text, sizeof(text), "(%.0f left)", static_cast<double>(armour_left));
            last_hit_text += text;
        }
        last_hit_timer = 3.2f;
    }
    if (bot_down && pull) book_kill(*pull, true);
    return hurt;
}

// A blast with everything around it: damage, push, picture, sound and shake
void SandboxApp::explode(Vec3 at, const prj_blast& b, const BlastSource& src, Vec3 color) {
    const float size = std::clamp(0.62f * b.outer, 0.35f, 4.5f), far = length(at - eye_position());
    BlastFx f{};
    f.at = at;
    f.color = color;
    f.size = size;
    f.life = 0.55f + 0.16f * size;
    blasts.add_fx(f);
    weapon_audio.trigger_explosion(std::clamp(0.36f * size, 0.3f, 1.5f), std::clamp(1.15f - far / 70.0f, 0.12f, 1.0f));
    const float close = std::clamp(1.0f - far / (3.0f + 3.2f * size), 0.0f, 1.0f) * std::clamp(size / 3.0f, 0.15f, 1.0f);
    blasts.shake = std::max(blasts.shake, close);
    blasts.flash = std::max(blasts.flash, close);
    blast(at, b, src);
}

void SandboxApp::shock_near(Vec3 at, const gn_type& g) {
    const float where[3] = {at.x, at.y, at.z};
    const prj_blast reach{1.0f, 1.0f, g.blast_outer_u * M, g.blast_outer_u * M, 0.0f};
    struct Line { const SandboxApp* app; } line{this};
    for (const Victim& v : victims()) {
        prj_blast_hit h{};
        const auto clear = [](void* user, const float from[3], const float to[3], int) -> int {
            return static_cast<Line*>(user)->app->clear_line(vec(from), vec(to));
        };
        gn_shock s{};
        if (!prj_blast_body(&reach, where, &v.body, clear, &line, &h) || !gn_shock_at(&g, h.distance, &s)) continue;
        Shocked* on = nullptr;
        if (v.kind == Victim::Player) on = &blasts.player_shock;
        else if (v.kind == Victim::Bot) on = &blasts.bot_shock;
        else if (v.kind == Victim::Armour) on = &blasts.armour_shock[static_cast<size_t>(v.index)];
        else if (v.kind == Victim::Dummy) {
            blasts.dummy_shock.resize(dummies.dummies.size());
            on = &blasts.dummy_shock[static_cast<size_t>(v.index)];
        }
        if (on) *on = {s, 0.0f};
    }
}

void SandboxApp::step_blasts(float dt) {
    blasts.clock += dt;
    for (BlastFx& f : blasts.fx) f.age += dt;
    std::erase_if(blasts.fx, [](const BlastFx& f) { return f.age >= f.life; });
    blasts.shake = std::max(0.0f, blasts.shake - dt * (0.6f + 2.4f * blasts.shake));
    blasts.flash = std::max(0.0f, blasts.flash - 5.0f * dt);

    const auto slowed = [&](Shocked& s) {
        s.age += dt;
        return s.strength() * s.shock.walk;
    };
    slowed(blasts.player_shock);
    duel.bot_slow = slowed(blasts.bot_shock);
    for (size_t i = 0; i < blasts.armour_shock.size(); ++i) blasts.armour.each[i].set_slow(slowed(blasts.armour_shock[i]));
    blasts.dummy_shock.resize(dummies.dummies.size());
    for (size_t i = 0; i < dummies.dummies.size(); ++i) dummies.dummies[i].set_slow(slowed(blasts.dummy_shock[i]));
}

// Teleport, reset, death or another mode: nothing that burns, flies or pushes may follow
void SandboxApp::clear_blasts() {
    for (FlyingBolt& b : bolts.flying) {
        if (!b.launcher || !b.st.flying) continue;
        b.st.flying = 0;
        if (BoltPull* p = bolts.pull(b.pull)) p->in_air--, p->counted = true;
    }
    std::erase_if(bolts.flying, [](const FlyingBolt& b) { return !b.st.flying; });
    std::erase_if(bolts.pulls, [](const BoltPull& p) { return p.in_air <= 0; });
    nades.clear();
    blasts.clear();
    duel.smoke.clear();
    duel.bot_slow = 0.0f;
    for (StrafeDummy& d : dummies.dummies) d.set_slow(0.0f);
    for (ArmourTarget& t : blasts.armour.each) t.set_slow(0.0f);
    sl_clear(&archer.st);
}

// ---- Things that touch and stick ----

bool SandboxApp::holder(int kind, int index, Vec3& feet, float& yaw) const {
    if (kind == ShotTarget::Dummy && index >= 0 && index < static_cast<int>(dummies.dummies.size()) && shot_mode() == 0) {
        const StrafeDummy& d = dummies.dummies[static_cast<size_t>(index)];
        feet = d.feet_pos();
        yaw = d.yaw_rad();
        return d.active();
    }
    if (kind == ShotTarget::Duel) {
        feet = duel.bot_feet_pos();
        yaw = duel.bot_yaw_rad();
        return duel.bot_alive();
    }
    if (kind == ShotTarget::Armour) {
        const ArmourTarget* t = blasts.armour.standing(index);
        if (!t) return false;
        feet = t->feet();
        yaw = t->yaw();
        return true;
    }
    return false;
}

Holding SandboxApp::hold_on(const ShotTarget& t, Vec3 at) const {
    Holding h{};
    Vec3 feet{};
    if (!holder(t.kind, t.index, feet, h.yaw)) return h;
    h.kind = t.kind;
    h.index = t.index;
    h.offset = at - feet;
    return h;
}

// Moves a stuck thing along with its target. false: the target is gone
bool SandboxApp::carry(const Holding& h, float pos[3]) const {
    Vec3 feet{};
    float yaw = 0.0f;
    if (!holder(h.kind, h.index, feet, yaw)) return false;
    const float c = std::cos(yaw - h.yaw), s = std::sin(yaw - h.yaw);
    put(pos, feet + Vec3{h.offset.x * c - h.offset.y * s, h.offset.x * s + h.offset.y * c, h.offset.z});
    return true;
}

// What a ball that bounces or sticks meets on this piece of its way: the world with its full size, then everything else
bool SandboxApp::touch_things(const prj_sweep& s, ShotTarget& t, float& at, Vec3& normal) const {
    const Vec3 from = vec(s.from), dir = vec(s.dir);
    t = {};
    const RaycastHit wall = physics.sweep_ball(from, dir, s.length, s.radius);
    at = wall.hit ? wall.distance : s.length;
    normal = wall.normal;
    if (wall.hit) t.kind = ShotTarget::World;
    const RaycastHit box = physics.raycast_hitscan(from, dir, at, gym.targets);
    if (box.target_id >= 0 && box.hit) {
        t.kind = ShotTarget::Classic;
        t.index = box.target_id;
        at = box.distance;
        normal = dir * -1.0f;
    }
    ShotTarget body{};
    body.distance = at;
    find_body(from, dir, at, s.radius, body);
    if (body.is_target()) {
        Vec3 feet{}, n = dir * -1.0f;
        float yaw = 0.0f;
        if (holder(body.kind, body.index, feet, yaw)) {
            // Away from the middle of the body. What falls from above slides off the shoulders
            n = from + dir * body.distance - feet;
            n.z = 0.0f;
            n = length(n) > 1e-3f ? normalize(n) : dir * -1.0f;
            if (dot(n, dir) > -0.1f && dir.z < 0.0f && from.z > feet.z + 0.8f) n = normalize(n + Vec3{0.0f, 0.0f, 0.8f});
        }
        if (dot(n, dir) < -1e-3f) {
            t = body;
            at = body.distance;
            normal = n;
        }
    }
    t.distance = at;
    t.point = from + dir * at;
    return t.kind != ShotTarget::None;
}

// ---- The shells of the launchers ----

void SandboxApp::land_launcher(FlyingBolt& b, Vec3 at) {
    const int gun = pilot_gun_of(static_cast<WeaponId>(b.weapon));
    const BlastSource src{b.weapon, b.pull, pg_gun_get(gun)->name};
    explode(at, gun_blast(pilot.data[gun]), src, blast_color(gun));
}

void SandboxApp::zap_near(const FlyingBolt& b, const pg_gun& g) {
    const Vec3 at = b.pos();
    const float where[3] = {at.x, at.y, at.z};
    const BlastSource src{b.weapon, b.pull, g.name, true, false, true}; // the ball never strikes the one who fired it
    struct Line { const SandboxApp* app; } line{this};
    bool any = false;
    for (int armoured = 0; armoured < 2; ++armoured) {
        const float reach = (armoured ? g.zap_range_armour_u : g.zap_range_u) * M;
        prj_blast z{armoured ? 0.0f : g.zap_damage, armoured ? g.zap_damage_armour : 0.0f, reach, reach, 0.0f};
        bool near = false;
        for (const Victim& v : victims()) {
            if ((v.kind == Victim::Armour) != (armoured == 1) || v.kind == Victim::Player) continue;
            prj_blast_hit h{};
            const auto clear = [](void* user, const float from[3], const float to[3], int) -> int {
                return static_cast<Line*>(user)->app->clear_line(vec(from), vec(to));
            };
            if (!prj_blast_body(&z, where, &v.body, clear, &line, &h)) continue;
            BlastFx f{};
            f.kind = BlastFx::Zap;
            f.at = at;
            f.to = vec(v.body.mid);
            f.color = {0.62f, 0.80f, 1.0f};
            f.life = 0.16f;
            blasts.add_fx(f);
            near = true;
        }
        if (near) {
            blast(at, z, src);
        }
        any = any || near;
    }
    if (any) weapon_audio.trigger_zap(std::clamp(1.1f - length(at - eye_position()) / 60.0f, 0.15f, 0.8f));
}

void SandboxApp::fly_launcher(FlyingBolt& b, float dt) {
    if (!b.st.flying) return;
    const int gun = pilot_gun_of(static_cast<WeaponId>(b.weapon));
    const pg_gun& g = pilot.data[gun];
    const Vec3 before = b.pos();
    if (g.shell == PG_SHELL_GRENADE) {
        if (b.on.kind && !carry(b.on, b.shell.st.pos)) {
            prj_let_go(&b.shell);
            b.on = {};
        }
        struct Look { const SandboxApp* app; const pg_gun* g; bool touched; ShotTarget last, direct; } look{this, &g, b.touched, {}, {}};
        const prj_touch_fn touch = [](void* user, const prj_sweep* s, prj_touch* out) -> int {
            Look& l = *static_cast<Look*>(user);
            Vec3 n{};
            if (!l.app->touch_things(*s, l.last, out->at, n)) return 0;
            put(out->normal, n);
            const ShotTarget& t = l.last;
            const bool solid = t.kind == ShotTarget::World || t.kind == ShotTarget::Dummy || t.kind == ShotTarget::Duel || t.kind == ShotTarget::Armour;
            const bool bursts = !solid || (t.kind == ShotTarget::Armour && !l.g->sticks);
            out->action = bursts ? PRJ_BURSTS : (l.g->sticks ? PRJ_STICKS : PRJ_BOUNCES);
            if (t.is_target() && !l.touched) {
                l.touched = true;
                l.direct = t;
            }
            return 1;
        };
        prj_magnet magnet{};
        const ArmourTarget* pulls = nullptr; // the nearer one
        for (int i = 0; g.magnet_accel_u > 0.0f && shot_mode() == 0 && i < ArmourTargets::kCount; ++i)
            if (const ArmourTarget* t = blasts.armour.standing(i); t && (!pulls || length_sq(t->middle() - before) < length_sq(pulls->middle() - before))) pulls = t;
        if (pulls) {
            put(magnet.at, pulls->middle());
            magnet.range = g.magnet_range_u * M;
            magnet.accel = g.magnet_accel_u * M;
        }
        const prj_bounce bounce = gun_bounce(g);
        const int ev = prj_thrown_step(&b.desc, &bounce, &b.shell, dt, &magnet, touch, &look);
        b.touched = look.touched;
        b.st = b.shell.st;
        b.st.flying = b.shell.mode != PRJ_GONE;
        if (ev & PRJ_TEV_STUCK) b.on = hold_on(look.last, b.pos());
        if ((ev & PRJ_TEV_BOUNCE) && b.shell.hit_speed > 2.0f) weapon_audio.trigger_bolt_mech(2);
        if (look.direct.is_target()) land_bolt(b, look.direct);
        if (!b.st.flying) {
            const bool on_something = b.shell.contacts > 0;
            land_launcher(b, b.pos() + (on_something ? vec(b.shell.normal) * kOffSurface : Vec3{0.0f, 0.0f, 0.02f}));
        }
    } else {
        struct Look { const SandboxApp* app; ShotTarget hit; } look{this, {}};
        const auto sweep = [](void* user, const prj_sweep* s, float* hit_at) -> int {
            Look& l = *static_cast<Look*>(user);
            l.hit = l.app->find_bolt_target(*s);
            if (l.hit.kind == ShotTarget::None) return 0;
            *hit_at = l.hit.distance;
            return 1;
        };
        float target[3];
        const ArmourTarget* homes = b.locked && g.homing_u > 0.0f ? blasts.armour.standing(b.homes_on) : nullptr;
        if (homes) put(target, homes->middle());
        const prj_homing homing{g.homing_u * M, g.homing_speedup_u * M, g.homing_speed_u * M};
        int ev = 0;
        for (float left = dt; left > 1e-6f && b.st.flying;) {
            float h = left;
            if (g.zap_sec > 0.0f) h = std::min(h, std::max(1e-5f, b.zap_sec));
            ev |= b.locked ? prj_step_homing(&b.desc, &homing, &b.st, homes ? target : nullptr, h, sweep, &look) : prj_step(&b.desc, &b.st, h, sweep, &look);
            left -= h;
            if (g.zap_sec > 0.0f && b.st.flying && (b.zap_sec -= h) <= 1e-5f) {
                zap_near(b, g);
                b.zap_sec += g.zap_sec;
            }
        }
        if (!b.st.flying) {
            if (ev & PRJ_EV_HIT) land_bolt(b, look.hit);
            land_launcher(b, b.pos() - normalize(vec(b.st.vel)) * kOffSurface);
        }
    }
    if (g.shell != PG_SHELL_BOLT) { // a trail of smoke, by the way it went and not by the frame
        const Vec3 now = b.pos();
        const float gap = g.shell == PG_SHELL_ROCKET ? 0.9f : 0.6f;
        const float went = length(now - before);
        for (float at = gap - b.trail_m; at <= went && went > 1e-4f; at += gap) {
            BlastFx f{};
            f.kind = BlastFx::Trail;
            f.at = before + (now - before) * (at / went) + b.muzzle * std::max(0.0f, 1.0f - b.st.travelled / 12.0f);
            f.size = g.shell == PG_SHELL_ROCKET ? (gun == PG_ARCHER ? 0.34f : 0.16f) : 0.07f;
            f.life = gun == PG_ARCHER ? 0.9f : 0.4f;
            blasts.add_fx(f);
        }
        b.trail_m = std::fmod(b.trail_m + went, gap);
    }
    b.drawn = b.drawn_pos();
    if (b.st.flying) return;
    if (BoltPull* p = bolts.pull(b.pull)) p->in_air--;
}

// ---- What it looks like ----

namespace {

struct Paint {
    std::vector<RenderBox>&    boxes;
    std::vector<OrientedBeam>& beams;
    std::vector<RenderPuff>&   puffs;
    Vec3  eye{};
    float effects = 1.0f; // of flashes

    void puff(Vec3 at, float radius, Vec3 color, float alpha, float glow) const {
        // Close to the eye a cloud thins out: it would fill the screen, and cost a phone the most
        const float near = length(at - eye) / std::max(0.2f, 1.1f * radius);
        if (near < 1.0f) alpha *= std::max(0.12f, near * near);
        if (alpha < 0.01f || radius < 0.005f || puffs.size() >= BlastRig::kMaxPuffs) return;
        puffs.push_back({at, radius, color, alpha, glow});
    }
    void jagged(Vec3 a, Vec3 b, float width, Vec3 color, uint32_t seed, float rough) const {
        const Vec3 d = b - a;
        Vec3 last = a;
        for (int i = 1; i <= 5; ++i) {
            Vec3 p = a + d * (static_cast<float>(i) / 5.0f);
            if (i < 5) p = p + rnd_dir(seed, static_cast<uint32_t>(i)) * (rough * length(d));
            beams.push_back({last, p, width, color, 1.0f});
            last = p;
        }
    }
};

Vec3 mix(Vec3 a, Vec3 b, float t) { return a * (1.0f - t) + b * t; }

void paint_fx(const BlastFx& f, const Paint& p) {
    const float t = std::clamp(f.age / f.life, 0.0f, 1.0f), left = 1.0f - t;
    const auto n = [](int i) { return static_cast<uint32_t>(i); };
    switch (f.kind) {
    case BlastFx::Explosion: {
        const float grow = 1.0f - (1.0f - std::min(1.0f, t * 3.0f)) * (1.0f - std::min(1.0f, t * 3.0f));
        if (f.age < 0.10f) p.puff(f.at, 1.15f * f.size, mix(f.color, {1.0f, 0.95f, 0.8f}, 0.5f), 0.42f * p.effects * (1.0f - f.age / 0.10f), 1.0f);
        const int balls = 5 + static_cast<int>(2.0f * f.size);
        for (int i = 0; i < balls; ++i) { // fire that turns into smoke
            const float r = 0.35f + 0.65f * rnd(f.seed, n(i + 50));
            const Vec3 at = f.at + rnd_dir(f.seed, n(i)) * (0.55f * f.size * r * grow) + Vec3{0.0f, 0.0f, 0.5f * f.size * t * t};
            const float hot = std::clamp(1.0f - 2.2f * t, 0.0f, 1.0f);
            p.puff(at, f.size * (0.22f + 0.30f * grow) * (0.7f + 0.6f * r), mix({0.22f, 0.21f, 0.22f}, f.color, hot), 0.62f * left, hot * (0.35f + 0.5f * p.effects));
        }
        if (t < 0.45f) for (int i = 0; i < 7; ++i) {
            const Vec3 d = rnd_dir(f.seed, n(i + 200));
            const float a = f.size * (0.3f + 1.5f * grow * rnd(f.seed, n(i + 300)));
            p.beams.push_back({f.at + d * a, f.at + d * (a + 0.16f * f.size), 0.012f + 0.006f * f.size, mix(f.color, {1, 1, 0.9f}, 0.4f), 1.0f});
        }
        break;
    }
    case BlastFx::Shock: {
        const float r = f.size * std::min(1.0f, 0.35f + 3.0f * t);
        p.puff(f.at, 0.6f * r, f.color, 0.26f * left, 0.7f);
        const uint32_t beat = f.seed + static_cast<uint32_t>(f.age * 12.0f) * 31u;
        for (int i = 0; i < 9; ++i) p.jagged(f.at, f.at + rnd_dir(beat, n(i)) * r, 0.014f * left + 0.004f, f.color, beat + n(i), 0.10f);
        break;
    }
    case BlastFx::Zap:
        p.jagged(f.at, f.to, 0.009f * left + 0.004f, f.color, f.seed + static_cast<uint32_t>(f.age * 20.0f), 0.06f);
        p.puff(f.to, 0.35f, f.color, 0.35f * left, 1.0f);
        break;
    case BlastFx::Trail:
        p.puff(f.at + Vec3{0.0f, 0.0f, 0.25f * t}, f.size * (0.5f + 0.9f * t), {0.62f, 0.63f, 0.66f}, 0.30f * left, 0.0f);
        break;
    case BlastFx::Spark:
        for (int i = 0; i < 4; ++i) {
            const Vec3 d = rnd_dir(f.seed, n(i));
            p.beams.push_back({f.at + d * (f.size * t), f.at + d * (f.size * (t + 0.25f)), 0.008f, f.color, 1.0f});
        }
        break;
    case BlastFx::Implosion:
        for (int i = 0; i < 12; ++i) p.puff(f.at + rnd_dir(f.seed, n(i)) * (f.size * left), 0.12f + 0.2f * left, f.color, 0.4f * left, 0.8f);
        break;
    }
}

constexpr Vec3 kNadeColor[GN_COUNT] = {{0.30f, 0.36f, 0.26f}, {0.30f, 0.62f, 0.95f}, {1.00f, 0.52f, 0.18f},
                                       {0.62f, 0.42f, 0.95f}, {0.55f, 0.66f, 0.72f}, {0.66f, 0.56f, 0.34f}};
constexpr Vec3 kNadeLight[GN_COUNT] = {{1.00f, 0.30f, 0.16f}, {0.55f, 0.85f, 1.00f}, {1.00f, 0.80f, 0.35f},
                                       {0.80f, 0.60f, 1.00f}, {0.70f, 0.90f, 1.00f}, {1.00f, 0.22f, 0.14f}};

void paint_nade(const LiveNade& l, const gn_type& g, float clock, const Paint& p) {
    const int kind = l.live.kind;
    const float age = gn_contact_age(&l.live), all = l.live.t.st.age_sec;
    const Vec3 at = l.drawn;
    const auto n = [](int i) { return static_cast<uint32_t>(i); };

    // The thing itself, with a light that blinks faster towards the end
    const float half = 0.5f * g.size_u * M * 1.25f;
    const bool  satchel = kind == GN_SATCHEL, star = kind == GN_FIRESTAR || kind == GN_GRAVITY_STAR;
    if (star) {
        for (int i = 0; i < 3; ++i) {
            const float a = (l.live.t.mode == PRJ_FLYING ? 14.0f * all : 0.0f) + 1.0472f * static_cast<float>(i);
            p.boxes.push_back({at, {0.11f, 0.014f, 0.02f}, a, kNadeColor[kind], 0.55f});
        }
    } else {
        p.boxes.push_back({at, satchel ? Vec3{0.12f, 0.12f, 0.05f} : Vec3{half, half, 1.25f * half}, 0.6f, kNadeColor[kind], 0.08f});
        const float left = l.live.t.fuse_sec >= 0.0f ? l.live.t.fuse_sec : 1.0f;
        const float beat = satchel ? 1.4f : 2.0f + 5.0f * std::clamp(1.0f - left, 0.0f, 1.0f);
        const bool  lit = std::fmod(all * beat, 1.0f) < 0.5f || l.live.set_off_sec >= 0.0f;
        p.boxes.push_back({at + Vec3{0.0f, 0.0f, satchel ? 0.06f : 1.3f * half}, {0.022f, 0.022f, 0.022f}, 0.0f, kNadeLight[kind] * (lit ? 1.0f : 0.25f), lit ? 1.0f : 0.1f});
        if (lit) p.puff(at + Vec3{0.0f, 0.0f, satchel ? 0.06f : 1.3f * half}, satchel ? 0.16f : 0.11f, kNadeLight[kind], 0.5f, 1.0f);
    }
    if (l.live.t.mode == PRJ_FLYING && star) p.puff(at, 0.16f, kNadeLight[kind], 0.5f, 0.9f);
    if (age < 0.0f) return;

    if (g.effect == GN_FIRE) {
        const float in = std::min(1.0f, 5.0f * age), out = std::clamp((g.area_end_sec - age) / 0.6f, 0.0f, 1.0f), r = g.blast_outer_u * M;
        for (int i = 0; i < 26; ++i) {
            const float speed = 1.1f + 0.7f * rnd(l.seed, n(i)), cycle = std::fmod(clock * speed + rnd(l.seed, n(i + 40)), 1.0f);
            const float a = 2.0f * kPi * rnd(l.seed, n(i + 80)), d = 0.85f * r * std::sqrt(rnd(l.seed, n(i + 120))) * in;
            const Vec3  c = at + Vec3{d * std::cos(a), d * std::sin(a), 0.1f + 1.15f * cycle * (1.1f - 0.6f * d / std::max(0.1f, r))};
            p.puff(c, (0.42f - 0.22f * cycle) * (0.7f + 0.3f * in), mix({1.0f, 0.72f, 0.25f}, {0.85f, 0.22f, 0.08f}, cycle), 0.55f * out * (1.0f - cycle * cycle), 0.75f);
        }
        for (int i = 0; i < 5; ++i) {
            const float cycle = std::fmod(0.5f * clock + rnd(l.seed, n(i + 160)), 1.0f);
            const Vec3  d = rnd_dir(l.seed, n(i + 200));
            p.puff(at + Vec3{0.5f * r * d.x, 0.5f * r * d.y, 1.0f + 1.6f * cycle}, 0.4f + 0.5f * cycle, {0.16f, 0.15f, 0.16f}, 0.22f * out * (1.0f - cycle), 0.0f);
        }
    } else if (g.effect == GN_CLOUD) {
        const float r = l.now.smoke_m > 0.0f ? l.now.smoke_m : g.sight_u * M, out = std::clamp((std::max(g.area_end_sec, g.sight_sec) - age) / 0.8f, 0.0f, 1.0f);
        for (int i = 0; i < 24; ++i) {
            const Vec3  d = rnd_dir(l.seed, n(i));
            const float k = 0.75f * r * std::cbrt(rnd(l.seed, n(i + 60)));
            const Vec3  drift{0.25f * std::sin(0.7f * clock + static_cast<float>(i)), 0.25f * std::cos(0.6f * clock + 2.0f * static_cast<float>(i)), 0.0f};
            p.puff(at + Vec3{d.x * k, d.y * k, 0.35f * r + 0.7f * d.z * k} + drift, 0.42f * r, mix({0.52f, 0.58f, 0.66f}, {0.70f, 0.75f, 0.80f}, rnd(l.seed, n(i + 90))), 0.62f * out, 0.0f);
        }
        if (age > g.area_first_sec && age < g.area_end_sec) {
            const uint32_t beat = l.seed + static_cast<uint32_t>(clock * 7.0f) * 17u;
            for (int i = 0; i < 4; ++i) {
                const Vec3 a = at + rnd_dir(beat, n(i)) * (0.7f * r) + Vec3{0.0f, 0.0f, 0.3f * r};
                p.jagged(a, a + rnd_dir(beat, n(i + 20)) * (0.55f * r), 0.012f, {0.60f, 0.85f, 1.0f}, beat + n(i), 0.12f);
            }
        }
    } else if (g.effect == GN_PULL) {
        const Vec3  c = vec(l.now.pull_at);
        const float strong = age >= g.rise_at_sec ? 1.0f : 0.35f, reach = 0.5f * g.strong.outer * M;
        if (l.now.pulling) {
            for (int i = 0; i < 22; ++i) {
                const float cycle = std::fmod((0.6f + 0.6f * strong) * clock + rnd(l.seed, n(i)), 1.0f), k = reach * (1.0f - cycle);
                const Vec3  d = rnd_dir(l.seed + static_cast<uint32_t>(i) * 7u, n(i + 30));
                const float a = 2.5f * cycle, s = std::sin(a), co = std::cos(a);
                p.puff(at + Vec3{d.x * co - d.y * s, d.x * s + d.y * co, d.z * 0.7f} * k, 0.08f + 0.20f * (1.0f - cycle), {0.60f, 0.42f, 1.0f}, 0.45f * strong * cycle + 0.05f, 0.75f);
            }
            p.puff(at, 0.35f + 0.25f * strong, {0.35f, 0.18f, 0.70f}, 0.6f, 0.6f);
            if (length(c - at) > 0.05f) p.beams.push_back({at, c, 0.01f, {0.6f, 0.45f, 1.0f}, 1.0f});
        }
    }
}

} // namespace

void SandboxApp::add_blast_visuals(Vec3 eye, std::vector<RenderBox>& boxes, std::vector<OrientedBeam>& beams, std::vector<RenderPuff>& puffs) const {
    const Paint p{boxes, beams, puffs, eye, blasts.effects};
    if (shot_mode() == 0) blasts.armour.append_render_boxes(boxes);

    for (const FlyingBolt& b : bolts.flying) {
        if (!b.launcher) continue;
        const int gun = pilot_gun_of(static_cast<WeaponId>(b.weapon));
        const pg_gun& g = pilot.data[gun];
        const Vec3 color = blast_color(gun), v = vec(b.st.vel), dir = length(v) > 0.1f ? normalize(v) : Vec3{0.0f, 0.0f, 1.0f};
        Vec3 at = b.drawn;
        if (g.wobble_u > 0.0f && g.wobble_sec > 0.0f) { // it circles its line for the eye only
            const Vec3 side = normalize(cross(dir, std::fabs(dir.z) < 0.95f ? Vec3{0, 0, 1} : Vec3{1, 0, 0})), up = cross(side, dir);
            const float a = 2.0f * kPi * (b.st.age_sec / g.wobble_sec + rnd(b.pull, 3u)), r = g.wobble_u * M * std::min(1.0f, 3.0f * b.st.age_sec);
            at = at + side * (r * std::cos(a)) + up * (r * std::sin(a));
        }
        if (g.shell == PG_SHELL_GRENADE) {
            const bool soon = b.shell.fuse_sec >= 0.0f && b.shell.fuse_sec < 0.6f;
            boxes.push_back({at, {0.05f, 0.05f, 0.06f}, 5.0f * b.st.age_sec, {0.32f, 0.34f, 0.30f}, 0.1f});
            p.puff(at, soon ? 0.20f : 0.12f, color, soon ? 0.75f : 0.45f, 1.0f);
        } else if (g.shell == PG_SHELL_ROCKET) {
            const float big = gun == PG_ARCHER ? 1.7f : 1.0f;
            beams.push_back({at - dir * (0.22f * big), at + dir * (0.10f * big), 0.028f * big, {0.55f, 0.57f, 0.60f}, 0.15f});
            p.puff(at - dir * (0.28f * big), 0.15f * big, {1.0f, 0.70f, 0.32f}, 0.8f, 1.0f);
        } else {
            const float r = gun == PG_THUNDERBOLT ? 0.10f + 0.7f * prj_size(&b.desc, b.st.age_sec) : (gun == PG_EPG ? 0.17f : 0.11f);
            p.puff(at, 1.9f * r, color, 0.38f, 1.0f);
            p.puff(at, r, mix(color, {1, 1, 1}, 0.6f), 0.9f, 1.0f);
            beams.push_back({at - dir * std::min(b.st.travelled, gun == PG_THUNDERBOLT ? 0.3f : 1.1f), at, std::min(0.045f, 0.35f * r), color, 1.0f});
            if (gun == PG_THUNDERBOLT) {
                const uint32_t beat = b.pull + static_cast<uint32_t>(b.st.age_sec * 14.0f) * 13u;
                for (int i = 0; i < 5; ++i) p.jagged(at, at + rnd_dir(beat, static_cast<uint32_t>(i)) * (3.2f * r), 0.005f, color, beat + static_cast<uint32_t>(i), 0.14f);
            }
        }
    }
    for (const LiveNade& l : nades.live) paint_nade(l, nades.data[l.live.kind], blasts.clock, p);
    for (const BlastFx& f : blasts.fx) paint_fx(f, p);
    // Someone who is shocked flickers a little
    for (size_t i = 0; i < blasts.dummy_shock.size() && i < dummies.dummies.size() && shot_mode() == 0; ++i) {
        const float s = blasts.dummy_shock[i].strength();
        if (s <= 0.0f || !dummies.dummies[i].active()) continue;
        const uint32_t beat = static_cast<uint32_t>(i) * 91u + static_cast<uint32_t>(blasts.clock * 9.0f) * 7u;
        const Vec3 c = dummies.dummies[i].feet_pos() + Vec3{0.0f, 0.0f, 1.0f};
        for (int k = 0; k < 3; ++k) p.jagged(c + rnd_dir(beat, static_cast<uint32_t>(k)) * 0.5f, c + rnd_dir(beat, static_cast<uint32_t>(k + 9)) * 0.6f, 0.009f, {0.55f, 0.80f, 1.0f}, beat, 0.15f);
    }
}

} // namespace sb
