// Shots of mods/pilot-guns that are more than one straight line at once: bolts that fly (mods/projectiles) and the cone blast.

#include "sandbox_app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sb {

namespace {

constexpr float kMaxBoltSec = 4.0f; // guns without a limit of their own: far beyond every wall by then

prj_desc bolt_desc(const pg_gun& g, float life_sec) {
    prj_desc d{};
    d.speed     = g.bolt_speed_u * PG_METERS_PER_UNIT;
    d.max_speed = 12100.0f * PG_METERS_PER_UNIT;
    d.accel[2]  = -g.bolt_fall_u * PG_METERS_PER_UNIT;
    d.inherit   = g.bolt_inherit;
    d.life_sec  = life_sec > 0.0f ? life_sec : kMaxBoltSec;
    for (int i = 0; i < 4; ++i) d.size[i] = g.bolt_size_u[i] * PG_METERS_PER_UNIT;
    for (int i = 0; i < 3; ++i) d.grow_sec[i] = g.bolt_grow_sec[i];
    return d;
}

Vec3 bolt_color(int gun) {
    switch (gun) {
    case PG_LSTAR:       return {1.00f, 0.34f, 0.22f};
    case PG_DOUBLE_TAKE: return {0.45f, 0.86f, 1.00f};
    case PG_MOZAMBIQUE:
    case PG_MASTIFF:     return {1.00f, 0.62f, 0.24f};
    default:             return {1.00f, 0.88f, 0.52f};
    }
}

} // namespace

int SandboxApp::shot_mode() const { return drill.active() ? 1 : duel.active() ? 2 : adv_trainer.active() ? 3 : 0; }

ShotTarget SandboxApp::find_shot_target(Vec3 from, Vec3 dir, float max_dist, float grow) const {
    ShotTarget t{};
    t.distance = max_dist;
    auto take = [&](ShotTarget::Kind kind, int index, float distance) {
        t.kind = kind;
        t.index = index;
        t.distance = distance;
    };
    const RaycastHit world = physics.raycast_hitscan(from, dir, max_dist, gym.targets);
    if (world.hit) take(world.target_id >= 0 ? ShotTarget::Classic : ShotTarget::World, world.target_id, world.distance);
    find_body(from, dir, t.distance, grow, t);
    t.point = from + dir * t.distance;
    return t;
}

// The nearest of everyone who can be hit now, if it is closer than max_dist. The walls are not asked about
void SandboxApp::find_body(Vec3 from, Vec3 dir, float max_dist, float grow, ShotTarget& t) const {
    t.distance = max_dist;
    auto take = [&](ShotTarget::Kind kind, int index, float distance) {
        t.kind = kind;
        t.index = index;
        t.distance = distance;
    };
    int index = -1;
    switch (shot_mode()) {
    case 1: {
        const float d = drill.raycast(from, dir, t.distance, &index, grow);
        if (index >= 0) take(ShotTarget::Drill, index, d);
        break;
    }
    case 2: {
        const DummyHit h = duel.raycast_bot(from, dir, t.distance, grow);
        if (h.hit) take(ShotTarget::Duel, 0, h.distance), t.part = h;
        break;
    }
    case 3: {
        const float d = adv_trainer.raycast(from, dir, t.distance, &index, grow);
        if (index >= 0) take(ShotTarget::Trainer, index, d);
        break;
    }
    default: {
        const DummyHit h = dummies.raycast(from, dir, t.distance, &index, grow);
        if (h.hit && index >= 0) take(ShotTarget::Dummy, index, h.distance), t.part = h;
        const DiscHit disc = discs_active() ? discs.raycast(from, dir, t.distance, grow) : DiscHit{};
        if (disc.hit) take(ShotTarget::Disc, disc.index, disc.distance);
        const float armour = blasts.armour.raycast(from, dir, t.distance, &index, grow);
        if (armour >= 0.0f) take(ShotTarget::Armour, index, armour);
        break;
    }
    }
}

// Walls stop the middle of a bolt. Targets are hit by its middle first, then by its full size
ShotTarget SandboxApp::find_bolt_target(const prj_sweep& s) const {
    const Vec3 from{s.from[0], s.from[1], s.from[2]}, dir{s.dir[0], s.dir[1], s.dir[2]};
    const ShotTarget hit = find_shot_target(from, dir, s.length, 0.0f);
    if (hit.is_target() || s.radius <= 0.0f) return hit;
    const ShotTarget wide = find_shot_target(from, dir, hit.distance, s.radius);
    return wide.is_target() ? wide : hit;
}

// The cone blast as one ray per target in it, the one closest to the middle, so its zone is where the blast is aimed.
// Without a target it is one ray straight ahead.
std::vector<Vec3> SandboxApp::blast_dirs(Vec3 eye, Vec3 dir, const pg_gun& g, float spread_deg, std::vector<bool>& squarely) const {
    const float half = pg_cone_half_deg(&g, spread_deg) * kDegToRad, reach = pg_cone_range_m(&g);
    const Vec3 right = normalize(cross(dir, std::fabs(dir.z) < 0.95f ? Vec3{0, 0, 1} : Vec3{1, 0, 0})), up = cross(right, dir);
    std::vector<Vec3> rays{dir};
    for (int ring = 1; ring <= 6; ++ring) {
        const float r = std::tan(half * static_cast<float>(ring) / 6.0f);
        for (int i = 0; i < 4 + 4 * ring; ++i) {
            const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(4 + 4 * ring);
            rays.push_back(normalize(dir + right * (r * std::cos(a)) + up * (r * std::sin(a))));
        }
    }
    auto aim_at = [&](Vec3 p) {
        const Vec3 d = p - eye;
        if (length(d) > 1e-3f && dot(normalize(d), dir) >= std::cos(half)) rays.push_back(normalize(d));
    };
    for (const AimTarget& t : aim_targets()) {
        aim_at(t.head);
        aim_at(t.chest);
        aim_at(t.center());
    }
    if (discs_active()) for (const ClayDisc& d : discs.discs()) aim_at(d.pos);

    struct Found { int kind, index; float cos_off; Vec3 dir; };
    std::vector<Found> found;
    for (const Vec3& r : rays) {
        const ShotTarget t = find_shot_target(eye, r, reach, 0.0f);
        if (!t.is_target()) continue;
        const float c = dot(r, dir);
        auto same = std::find_if(found.begin(), found.end(), [&](const Found& f) { return f.kind == t.kind && f.index == t.index; });
        if (same == found.end()) found.push_back({t.kind, t.index, c, r});
        else if (c > same->cos_off) same->cos_off = c, same->dir = r;
    }
    squarely.assign(1, true);
    if (found.empty()) return {dir};
    std::vector<Vec3> out;
    squarely.clear();
    for (const Found& f : found) {
        out.push_back(f.dir);
        squarely.push_back(f.cos_off >= std::cos(0.5f * half) - 1e-6f); // our reading of "squarely": within the inner half
    }
    return out;
}

void SandboxApp::fire_bolts(const pg_shot& shot, float fly_sec) {
    const WeaponStats& w = weapon();
    const pg_gun& g = *weapon_gun(w);
    pg_bolt pattern[PG_MAX_BOLTS];
    const int n = pg_shot_bolts(&g, &shot, pattern);
    const Vec3 eye = eye_position();
    const Vec3 dir = shot_dir_at(fa_out.reticle_deg[0] + shot.offset_deg[1], fa_out.reticle_deg[1] + shot.offset_deg[0]);
    // The pattern stays level with the world, also when the camera leans
    const Vec3 right = normalize(cross(dir, std::fabs(dir.z) < 0.9999f ? Vec3{0, 0, 1} : view_basis().up)), up = cross(right, dir);
    const float owner_vel[3] = {qm_state.vel[0] * qm_speed_scale, qm_state.vel[1] * qm_speed_scale, qm_state.vel[2] * qm_speed_scale};

    BoltPull pull{};
    pull.id           = bolts.next_id++;
    pull.weapon       = static_cast<int>(current_weapon);
    pull.mode         = shot_mode();
    pull.aim          = dir;
    pull.player_speed = qm_state.horiz_speed * qm_speed_scale;
    pull.fired        = n;
    pull.at_armour    = aimed_at_armour(dir);
    bolts.pulls.push_back(pull);
    if (pull.mode == 1) drill.on_bolts_fired(n);

    const bool launcher = g.gun_class == PG_CLASS_LAUNCHER;
    const float dir3[3] = {dir.x, dir.y, dir.z}, up3[3] = {0.0f, 0.0f, 1.0f};
    float forward[3], lifted[3];
    prj_forward_speed(owner_vel, dir3, up3, forward);
    prj_lift(dir3, up3, g.lift_deg, lifted);

    const size_t first = bolts.flying.size();
    for (int i = 0; i < n; ++i) {
        FlyingBolt b{};
        const Vec3 to = dir + right * pattern[i].right + up * pattern[i].up;
        b.desc   = bolt_desc(g, pattern[i].life_sec);
        b.weapon = pull.weapon;
        b.pull   = pull.id;
        b.faint  = pattern[i].faint != 0;
        b.muzzle = muzzle_position() - eye;
        const float o[3] = {eye.x, eye.y, eye.z}, d[3] = {to.x, to.y, to.z};
        if (launcher) {
            // Only the shooter's speed towards the aim goes along
            const float own[3] = {forward[0] * g.inherit_forward, forward[1] * g.inherit_forward, forward[2] * g.inherit_forward};
            b.desc.inherit = 1.0f;
            b.launcher = true;
            b.locked   = g.needs_lock != 0;
            if (b.locked && sl_begin_burst(&archer.cfg, &archer.st) > 0) b.homes_on = sl_burst_target(&archer.st, 0);
            b.zap_sec  = g.zap_sec;
            if (g.shell == PG_SHELL_GRENADE) {
                // Without a fuse of its own, and if it never sticks, it still has to end
                const float fuse = g.fuse_sec > 0.0f ? g.fuse_sec : (g.sticks ? 12.0f : 1.5f);
                if (!prj_throw(&b.desc, o, lifted, own, fuse, shot.seed, &b.shell)) continue;
                if (g.sticks && g.stick_fuse_sec > 0.0f) b.shell.stick_fuse_sec = g.stick_fuse_sec;
                b.st = b.shell.st;
            } else {
                if (pattern[i].life_sec <= 0.0f) b.desc.life_sec = 8.0f;
                if (!prj_launch(&b.desc, o, d, own, &b.st)) continue;
            }
        } else if (!prj_launch(&b.desc, o, d, owner_vel, &b.st)) continue;
        b.drawn = b.drawn_pos();
        bolts.pulls.back().in_air++;
        bolts.flying.push_back(b);
    }
    show_shot(w, true);
    for (size_t i = first; i < bolts.flying.size(); ++i) fly_bolt(bolts.flying[i], fly_sec);
    sweep_up_bolts();
}

void SandboxApp::step_bolts(float dt) {
    bolts.heard = 0;
    if (bolts.flying.empty()) return;
    for (const BoltPull& p : bolts.pulls) {
        if (p.mode == shot_mode()) continue;
        bolts.clear(); // another exercise began or ended
        return;
    }
    for (size_t i = 0; i < bolts.flying.size(); ++i) fly_bolt(bolts.flying[i], dt);
    sweep_up_bolts();
}

void SandboxApp::sweep_up_bolts() {
    std::erase_if(bolts.flying, [](const FlyingBolt& b) { return !b.st.flying; });
    for (BoltPull& p : bolts.pulls) if (p.in_air <= 0) count_pull(p);
    std::erase_if(bolts.pulls, [](const BoltPull& p) { return p.in_air <= 0; });
}

void SandboxApp::fly_bolt(FlyingBolt& b, float dt) {
    if (b.launcher) {
        fly_launcher(b, dt);
        return;
    }
    struct Look { const SandboxApp* app; ShotTarget hit; } look{this, {}};
    const auto sweep = [](void* user, const prj_sweep* s, float* hit_at) -> int {
        Look& l = *static_cast<Look*>(user);
        l.hit = l.app->find_bolt_target(*s);
        if (l.hit.kind == ShotTarget::None) return 0;
        *hit_at = l.hit.distance;
        return 1;
    };
    if (!b.st.flying) return;
    const int ev = prj_step(&b.desc, &b.st, dt, sweep, &look);
    const Vec3 at = b.drawn_pos();
    if (!b.faint) tracers.push_back({b.drawn, at, look.hit.is_target(), 0.10f, 0.10f});
    b.drawn = at;
    if (b.st.flying) return;
    if (BoltPull* p = bolts.pull(b.pull)) p->in_air--;
    if (ev & PRJ_EV_HIT) land_bolt(b, look.hit);
}

void SandboxApp::land_bolt(const FlyingBolt& b, const ShotTarget& t) {
    BoltPull* found = bolts.pull(b.pull);
    if (!found) return;
    BoltPull& pull = *found;
    const Vec3 at = t.point;
    for (int i = 0; i < 3 && !b.faint; ++i) { // sparks
        const Vec3 off{spread_rng.range(-0.16f, 0.16f), spread_rng.range(-0.16f, 0.16f), spread_rng.range(-0.05f, 0.18f)};
        tracers.push_back({at, at + off, t.is_target(), 0.12f, 0.12f});
    }
    if (!t.is_target()) return;

    const WeaponStats& w = weapons[b.weapon];
    if (t.kind == ShotTarget::Armour) {
        const float armour = pg_armour_damage(weapon_gun(w), b.st.travelled);
        pull.armour_damage += armour;
        hit_armour(t.index, armour, w, b.st.travelled);
        return;
    }
    const float flown = b.st.travelled;
    const bool first = pull.hits == 0;
    bool head = false, killed = false;
    float damage = 0.0f, hp_left = -1.0f, ttk = 0.0f;
    DummyZone zone = DummyZone::UpperBody;
    char what[96] = "";
    switch (t.kind) {
    case ShotTarget::Dummy: {
        StrafeDummy& dummy = dummies.dummies[static_cast<size_t>(t.index)];
        const DummyShotResult r = dummy.apply_hit(t.part, dummy_base_damage(w, dummy, t.part.zone, flown), b.weapon);
        last_hit_dummy = t.index;
        zone = r.zone;
        damage = r.damage;
        killed = r.killed;
        ttk = r.ttk_s;
        if (r.killed) last_dummy_ttk_s = r.ttk_s;
        if (b.launcher) dummy.shove(normalize(Vec3{b.st.vel[0], b.st.vel[1], 0.0f}) * (weapon_gun(w)->hit_force * PG_METERS_PER_UNIT / PRJ_MASS));
        if (dummy.cfg.hp_enabled) hp_left = dummy.hp();
        head = r.zone == DummyZone::Head;
        std::snprintf(what, sizeof(what), "Dummy %s", dummy_zone_name(r.zone));
        break;
    }
    case ShotTarget::Duel: {
        const DuelPlayerShotFeedback fb = duel.on_bolt_hit(t.part, flown, w);
        if (!fb.hit) return;
        zone = fb.best_zone;
        damage = fb.damage;
        killed = fb.killed;
        hp_left = duel.bot_hp();
        head = fb.head_pellets > 0;
        std::snprintf(what, sizeof(what), "Bot %s", dummy_zone_name(fb.best_zone));
        break;
    }
    case ShotTarget::Trainer: {
        const AdvShotFeedback fb = adv_trainer.on_bolt_hit(t.index, weapon_damage_at_distance(w, flown));
        if (!fb.hit) return;
        damage = fb.damage;
        killed = fb.killed;
        if (first) pull.target_id = fb.target_id;
        break;
    }
    case ShotTarget::Drill:
        drill.on_bolt_hit(t.index, first);
        break;
    case ShotTarget::Disc: {
        const DiscDamageResult r = discs.damage_disc(t.index, weapon_damage_at_distance(w, flown) * weapon_zone_mult(w, false, flown, dummies.cfg.upper_mult),
                                                     eye_position(), t.point);
        damage = r.damage;
        killed = r.broke;
        hp_left = r.hp_left;
        if (r.broke) weapon_audio.trigger_disc_break();
        std::snprintf(what, sizeof(what), "%s", r.broke ? "DISC BREAK" : "Disc");
        break;
    }
    case ShotTarget::Classic:
        for (RangeTarget& target : gym.targets) {
            if (target.id != t.index) continue;
            target.hit_flash_timer = 0.22f;
            target.hit_count++;
            std::snprintf(what, sizeof(what), "HIT: %s", target.label.c_str());
        }
        break;
    default: return;
    }

    pull.hits++;
    pull.heads += head;
    pull.damage += damage;
    pull.killed = pull.killed || killed;
    if (first) pull.first_dist = flown;
    if (static_cast<int>(zone) < static_cast<int>(pull.best_zone)) pull.best_zone = zone;

    // One sound for all bolts of a pull that arrive together
    if (bolts.heard != pull.id) {
        if (head || (killed && t.kind == ShotTarget::Trainer)) weapon_audio.trigger_headshot_confirm();
        else                                                   weapon_audio.trigger_hit_confirm(b.faint ? 0.35f : 1.0f);
        if (!b.faint) bolts.heard = pull.id;
    }
    hit_marker_timer = head ? 0.32f : 0.22f;
    hit_marker_was_target = true;
    hit_marker_headshot = pull.heads > 0;
    if (what[0]) {
        char text[256];
        int n = std::snprintf(text, sizeof(text), "%s%s  (%.1fm)", head ? "HEADSHOT! " : "", what, flown);
        auto add = [&](const char* format, auto... args) {
            if (n < static_cast<int>(sizeof(text))) n += std::snprintf(text + n, sizeof(text) - static_cast<size_t>(n), format, args...);
        };
        if (pull.fired > 1) add("  %d/%d bolts", pull.hits, pull.fired);
        if (pull.damage > 0.0f) add("  -%.0f HP", static_cast<double>(pull.damage));
        if (killed && t.kind == ShotTarget::Dummy) add("  KILL  TTK %.0f ms", static_cast<double>(ttk * 1000.0f));
        else if (killed && t.kind == ShotTarget::Duel) add("%s", "  ELIMINATED");
        else if (hp_left >= 0.0f && !killed) add("  (%.0f left)", static_cast<double>(hp_left));
        last_hit_text = text;
        last_hit_timer = 3.2f;
    }

    if (killed && (t.kind == ShotTarget::Duel || t.kind == ShotTarget::Trainer)) {
        book_kill(pull, t.kind == ShotTarget::Duel);
        if (t.kind == ShotTarget::Trainer) adv_trainer.clear_killed(range_sim_time);
    }
}

// A kill that ends the round or brings a new target: what hit before it has to be in the books first
void SandboxApp::book_kill(BoltPull& pull, bool in_duel) {
    if (in_duel) for (BoltPull& p : bolts.pulls) if (p.id != pull.id && p.hits > 0) count_pull(p);
    count_pull(pull);
}

// Within a few meters of one of them, as seen from here
bool SandboxApp::aimed_at_armour(Vec3 dir) const {
    dir.z = 0.0f; // only to the sides: a lobbed shell is aimed high above it
    if (shot_mode() != 0 || length(dir) < 0.2f) return false;
    dir = normalize(dir);
    for (int i = 0; i < ArmourTargets::kCount; ++i) {
        const ArmourTarget* t = blasts.armour.standing(i);
        if (!t) continue;
        Vec3 to = t->middle() - eye_position();
        to.z = 0.0f;
        const float along = dot(to, dir);
        if (along > 0.0f && length(to - dir * along) < 3.0f + 0.05f * along) return true; // slow shells need some lead
    }
    return false;
}

// The armoured targets take only what a gun does to armour, and are in no statistics
void SandboxApp::hit_armour(int index, float damage, const WeaponStats& w, float flown) {
    ArmourTarget& target = blasts.armour.each[static_cast<size_t>(index)];
    const bool down = target.damage(damage);
    if (damage > 0.0f) weapon_audio.trigger_hit_confirm();
    else               weapon_audio.trigger_bolt_mech(2);
    if (damage > 0.0f) {
        hit_marker_timer = down ? 0.32f : 0.22f;
        hit_marker_was_target = true;
        hit_marker_headshot = false;
    }
    char text[160];
    if (damage <= 0.0f)  std::snprintf(text, sizeof(text), "Armour: the %s does nothing to it", w.gun >= 0 ? pg_gun_get(w.gun)->name : "weapon");
    else if (down)       std::snprintf(text, sizeof(text), "Armour (%.1fm)  -%.0f  DESTROYED", static_cast<double>(flown), static_cast<double>(damage));
    else                 std::snprintf(text, sizeof(text), "Armour (%.1fm)  -%.0f  (%.0f left)", static_cast<double>(flown), static_cast<double>(damage), static_cast<double>(target.hp()));
    last_hit_text = text;
    last_hit_timer = 3.2f;
}

void SandboxApp::count_pull(BoltPull& p) {
    if (p.counted) return;
    p.counted = true;
    if ((p.armour_damage > 0.0f || p.at_armour) && p.hits == 0) return; // it went to an armoured target, which is no practice
    aim_stats.record_shot(p.hits > 0, p.fired, p.hits);
    if (p.mode == 2) duel.on_bolts_over(range_sim_time, p);
    if (p.mode == 3) adv_trainer.on_bolts_over(range_sim_time, p);
}

void SandboxApp::add_bolt_beams(std::vector<OrientedBeam>& out) const {
    for (const FlyingBolt& b : bolts.flying) {
        if (b.launcher) continue; // add_blast_visuals
        const int gun = pilot_gun_of(static_cast<WeaponId>(b.weapon));
        const Vec3 dir = normalize(Vec3{b.st.vel[0], b.st.vel[1], b.st.vel[2]});
        const float size = prj_size(&b.desc, b.st.age_sec);
        const float len = std::min(b.st.travelled, b.desc.speed > 150.0f ? 2.2f : 0.7f);
        // How little the game shows of a faint bolt is not known: a short, thin, dim streak is our guess
        if (b.faint) out.push_back({b.drawn - dir * (0.4f * len), b.drawn, 0.005f, bolt_color(gun) * 0.45f, 0.5f});
        else         out.push_back({b.drawn - dir * len, b.drawn, std::clamp(0.3f * size, 0.012f, 0.055f), bolt_color(gun), 1.0f});
    }
    for (const FadingBeam& f : shot_beams) {
        OrientedBeam b = f.beam;
        b.radius *= f.left_sec / f.total_sec;
        out.push_back(b);
    }
}

} // namespace sb
