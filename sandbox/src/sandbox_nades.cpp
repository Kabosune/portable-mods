// Grenades of mods/grenades in the sandbox: the throw button, the hand, and everything a thrown one does.

#include "sandbox_app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sb {

namespace {
void put(float out[3], Vec3 v) { out[0] = v.x, out[1] = v.y, out[2] = v.z; }
Vec3 vec(const float v[3]) { return {v[0], v[1], v[2]}; }
constexpr Vec3 kBlastColor[GN_COUNT] = {{1.00f, 0.60f, 0.24f}, {0.45f, 0.78f, 1.00f}, {1.00f, 0.55f, 0.20f},
                                        {0.68f, 0.46f, 1.00f}, {0.60f, 0.80f, 0.90f}, {1.00f, 0.66f, 0.28f}};
} // namespace

// Grenades belong to the free range and to the duel. Drills and the trainer measure guns
bool SandboxApp::nades_usable() const {
    if (!nades.on || fpv_mode || pogo.active || swinging() || gear.active || wallride.active || course_active()) return false;
    return shot_mode() == 0 || (shot_mode() == 2 && duel.fighting());
}

bool SandboxApp::nade_key(int scancode, bool back) {
    if (!nades_usable() || scancode <= 0) return false;
    if (scancode == ControlBindings::kThrowKey) nade_key_pressed = true;
    else if (scancode == input.bindings.next_grenade_key()) nade_key_step = back ? -1 : 1;
    else return false;
    return true;
}

void SandboxApp::select_nade(int kind) {
    kind = ((kind % GN_COUNT) + GN_COUNT) % GN_COUNT;
    if (kind != nades.kind) nades.put_away();
    nades.kind = nades.hand.kind = kind;
    nades.changed_note = 1.6f;
}

int SandboxApp::set_off_satchels() {
    std::vector<gn_live*> all;
    for (LiveNade& l : nades.live) all.push_back(&l.live);
    const int n = gn_set_off(nades.data, all.data(), static_cast<int>(all.size()));
    if (n > 0) weapon_audio.trigger_bolt_ready(1.5f);
    return n;
}

void SandboxApp::throw_nade(float fuse_left, float fly_sec) {
    const int kind = nades.hand.kind;
    const CameraBasis v = view_basis();
    const Vec3 eye = eye_position(), aim = current_shot_dir();
    const float e[3] = {eye.x, eye.y, eye.z}, a[3] = {aim.x, aim.y, aim.z};
    const float own[3] = {qm_state.vel[0] * qm_speed_scale, qm_state.vel[1] * qm_speed_scale, qm_state.vel[2]};
    LiveNade l{};
    l.seed = blasts.next_seed++ * 7919u;
    if (!gn_throw(&nades.data[kind], kind, e, a, own, fuse_left, l.seed, &l.live)) return;
    l.side = v.right * -0.22f - v.up * 0.16f + v.forward * 0.25f; // from the left hand
    l.drawn = eye + l.side;
    if (kind == GN_SATCHEL) {
        const int most = ammo_unlimited() ? NadeRig::kMaxSatchelsUnlimited : NadeRig::kMaxSatchels;
        while (nades.satchels() >= most) {
            const auto oldest = std::find_if(nades.live.begin(), nades.live.end(), [](const LiveNade& n) { return n.live.kind == GN_SATCHEL; });
            nades.live.erase(oldest);
        }
    }
    if (nades.live.size() >= NadeRig::kMaxLive) nades.live.erase(nades.live.begin());
    nades.live.push_back(l);
    nades.thrown++;
    weapon_audio.trigger_launch(1.9f, 0.35f);
    fly_nade(nades.live.back(), fly_sec);
}

void SandboxApp::step_nades(float dt, const InputFrame& in, bool active) {
    nades.empty_note = std::max(0.0f, nades.empty_note - dt);
    nades.changed_note = std::max(0.0f, nades.changed_note - dt);
    blasts.pulls.clear();
    duel.smoke.clear();
    for (size_t i = 0; i < nades.live.size(); ++i) fly_nade(nades.live[i], dt);
    std::erase_if(nades.live, [](const LiveNade& l) { return l.live.t.mode == PRJ_GONE; });

    if (active && nades.on && in.nade_step != 0) select_nade(nades.kind + in.nade_step);
    nades.hand.kind = nades.kind;
    const bool usable = active && nades_usable();
    gn_hand_input hi{};
    hi.dt_sec = dt;
    hi.unlimited = ammo_unlimited();
    hi.stop = !usable;
    if (usable) {
        if (in.nade_set_off) set_off_satchels();
        if (nades.kind == GN_SATCHEL && nades.satchels() > 0 && !nades.busy()) {
            // With satchels out a tap throws one more and a hold sets them off
            if (in.nade_pressed) {
                nades.waiting = true;
                nades.held_sec = 0.0f;
            }
            if (nades.waiting && in.nade_held) {
                nades.held_sec += dt;
                if (nades.held_sec >= NadeRig::kSetOffHold) {
                    nades.waiting = false;
                    set_off_satchels();
                }
            } else if (nades.waiting) {
                nades.waiting = false;
                hi.pressed = 1;
            }
        } else {
            nades.waiting = false;
            hi.held = in.nade_held;
            hi.pressed = in.nade_pressed;
        }
    } else {
        nades.waiting = false;
    }
    gn_hand_output out{};
    gn_hand_step(&nades.hand, nades.data, &hi, &out);
    nades.cook = out.cook_frac;
    if (out.events & GN_HEV_NONE_LEFT) {
        nades.empty_note = 1.0f;
        weapon_audio.trigger_bolt_mech(2);
    }
    if (out.events & GN_HEV_PIN) weapon_audio.trigger_bolt_mech(1);
    if (out.events & GN_HEV_THROW) throw_nade(out.fuse_left_sec, out.left_in_frame_sec);
}

void SandboxApp::fly_nade(LiveNade& l, float dt) {
    if (l.live.t.mode == PRJ_GONE || dt <= 0.0f) return;
    const int kind = l.live.kind;
    const gn_type& g = nades.data[kind];
    if (l.on.kind && !carry(l.on, l.live.t.st.pos)) {
        // Fire, smoke and pulls go on where they are; the rest falls down
        l.on = {};
        put(l.live.base, vec(l.live.t.st.pos));
        if (g.effect == GN_BLAST) prj_let_go(&l.live.t);
    }
    struct Look { const SandboxApp* app; bool hit; ShotTarget last, direct; } look{this, l.hit_someone, {}, {}};
    const prj_touch_fn touch = [](void* user, const prj_sweep* s, prj_touch* out) -> int {
        Look& k = *static_cast<Look*>(user);
        Vec3 n{};
        if (!k.app->touch_things(*s, k.last, out->at, n)) return 0;
        put(out->normal, n);
        const ShotTarget& t = k.last;
        out->action = t.kind == ShotTarget::Armour ? GN_ON_ARMOUR : (t.kind == ShotTarget::Dummy || t.kind == ShotTarget::Duel) ? GN_ON_PERSON : GN_ON_WORLD;
        out->id = t.index;
        if (t.is_target() && !k.hit) k.hit = true, k.direct = t;
        return 1;
    };
    const Vec3 vel = vec(l.live.t.st.vel);
    gn_step(&g, &l.live, dt, touch, &look, &l.now);
    const gn_report& r = l.now;
    l.hit_someone = look.hit;
    const Vec3 pos = vec(l.live.t.st.pos), at = vec(r.at), eye = eye_position();
    const float loud = std::clamp(1.1f - length(pos - eye) / 45.0f, 0.0f, 1.0f);
    l.drawn = pos + l.side * std::max(0.0f, 1.0f - l.live.t.st.travelled / 9.0f);
    if (r.events & GN_EV_STUCK) l.on = hold_on(look.last, pos);
    if ((r.events & GN_EV_CONTACT) && (l.live.t.hit_speed > 1.5f)) weapon_audio.trigger_bolt_mech(2);

    const BlastSource src{-1, 0, g.name};
    if (look.direct.is_target() && !l.live.gone_off) {
        // The thing itself hurts a little, too
        const ShotTarget& t = look.direct;
        const Vec3 push = (length(vel) > 0.1f ? normalize(vel) : Vec3{}) * (g.hit_force * GN_METERS_PER_UNIT / PRJ_MASS);
        if (t.kind == ShotTarget::Armour) {
            if (g.hit_damage_armour > 0.0f) blasts.armour.each[static_cast<size_t>(t.index)].damage(g.hit_damage_armour);
        } else if (t.kind == ShotTarget::Dummy) {
            StrafeDummy& d = dummies.dummies[static_cast<size_t>(t.index)];
            d.shove(push);
            show_nade_hit(g.name, d.apply_blast(g.hit_damage));
        } else if (t.kind == ShotTarget::Duel) {
            duel.push_bot(push);
            const DuelPlayerShotFeedback fb = duel.on_blast(range_sim_time, g.hit_damage, true);
            DummyShotResult d{};
            d.hit = fb.hit;
            d.killed = fb.killed;
            d.damage = fb.damage;
            show_nade_hit(g.name, d);
        } else if (t.kind == ShotTarget::Classic) {
            for (RangeTarget& target : gym.targets) if (target.id == t.index) target.hit_flash_timer = 0.22f, target.hit_count++;
        }
    }

    if (r.events & GN_EV_START) {
        if (g.effect == GN_PULL) weapon_audio.trigger_pull_hum(std::max(0.2f, g.pull_end_sec), 0.8f * loud);
        else weapon_audio.trigger_launch(g.effect == GN_FIRE ? 0.7f : 1.3f, 0.5f * loud);
    }
    if (r.events & GN_EV_TICK) {
        prj_blast b = r.blast;
        const float more = static_cast<float>(r.ticks - 1);
        b.damage *= more + r.first_scale;
        b.damage_armour *= more + r.first_scale_armour;
        b.force = 0.0f;
        BlastSource quiet = src;
        quiet.quiet = true;
        quiet.push = false;
        blast(at, b, quiet);
        if (g.effect == GN_CLOUD && l.live.ticks % 4 == 1) weapon_audio.trigger_zap(0.35f * loud);
    }
    if (g.effect == GN_FIRE || g.effect == GN_CLOUD) {
        l.sound_sec -= dt;
        if (gn_contact_age(&l.live) >= 0.0f && l.sound_sec <= 0.0f) {
            l.sound_sec = 0.42f;
            weapon_audio.trigger_burning(g.effect == GN_FIRE ? 1.0f : 3.0f, (g.effect == GN_FIRE ? 0.7f : 0.4f) * loud);
        }
    }
    if (r.smoking && shot_mode() == 2) duel.smoke.push_back({at + Vec3{0.0f, 0.0f, 0.35f * r.smoke_m}, r.smoke_m});
    if (r.pulling) {
        blasts.pulls.push_back({r.pull, vec(r.pull_at)}); // the player's body takes it in its own steps
        for (const Victim& v : victims()) {
            const bool dummy = v.kind == Victim::Dummy;
            if (!dummy && v.kind != Victim::Bot) continue;
            const Vec3 now = dummy ? dummies.dummies[static_cast<size_t>(v.index)].drift() : duel.bot_velocity();
            float vel3[3];
            put(vel3, now);
            if (prj_pull_step(&r.pull, r.pull_at, v.body.mid, vel3, dt) <= 0.0f) continue;
            if (dummy) dummies.dummies[static_cast<size_t>(v.index)].set_drift(vec(vel3));
            else       duel.set_bot_velocity(vec(vel3));
        }
    }
    if (r.events & GN_EV_BLAST) {
        if (r.events & GN_EV_SHOCK) {
            shock_near(at, g);
            BlastFx f{};
            f.kind = BlastFx::Shock;
            f.at = at;
            f.color = kBlastColor[kind];
            f.size = std::min(5.0f, 0.55f * r.blast.outer);
            f.life = 0.6f;
            blasts.add_fx(f);
            weapon_audio.trigger_zap(0.9f * loud);
        }
        if (g.effect == GN_PULL) {
            BlastFx f{};
            f.kind = BlastFx::Implosion;
            f.at = at;
            f.color = kBlastColor[kind];
            f.size = 1.6f;
            f.life = 0.35f;
            blasts.add_fx(f);
        }
        explode(at, r.blast, src, kBlastColor[kind]);
    }
}

void SandboxApp::show_nade_hit(const char* name, const DummyShotResult& r) {
    if (!r.hit) return;
    weapon_audio.trigger_hit_confirm();
    hit_marker_timer = 0.22f;
    hit_marker_was_target = true;
    hit_marker_headshot = false;
    char text[120];
    std::snprintf(text, sizeof(text), "%s: direct hit  -%.0f HP%s", name, static_cast<double>(r.damage), r.killed ? "  KILL" : "");
    last_hit_text = text;
    last_hit_timer = 3.2f;
}

// The Archer locks on to one of the armoured targets: one lock, by the rules of the Smart Pistol
void SandboxApp::step_archer_lock(float dt, bool searching) {
    const pg_gun& g = *weapon_gun(weapon());
    sl_cfg_launcher(&archer.cfg, kInch, g.lock_range_u, g.lock_angle_deg, g.lock_sec[0], g.lock_sec[1]);
    std::vector<sl_target> targets;
    const Vec3 eye = eye_position(), fwd = current_shot_dir();
    for (int i = 0; shot_mode() == 0 && i < ArmourTargets::kCount; ++i) {
        const ArmourTarget* armour = blasts.armour.standing(i);
        if (!armour) continue;
        const Vec3 c = armour->middle();
        sl_target t{};
        t.id = i;
        t.visible = clear_line(eye, c);
        t.max_health = 1.0f;
        put(t.lock_point, c);
        put(t.box_center, armour->feet() + Vec3{0.0f, 0.0f, 0.5f * ArmourTarget::kHeight});
        put(t.box_half, {ArmourTarget::kHalfWidth, ArmourTarget::kHalfWidth, 0.5f * ArmourTarget::kHeight});
        targets.push_back(t);
    }
    const CameraBasis b = view_basis();
    sl_input li{};
    li.dt_sec = dt;
    li.view = {{eye.x, eye.y, eye.z}, {fwd.x, fwd.y, fwd.z}, {b.right.x, b.right.y, b.right.z}, {b.up.x, b.up.y, b.up.z}};
    li.searching = searching;
    const int ev = sl_step(&archer.cfg, &archer.st, &li, targets.data(), static_cast<int>(targets.size()));
    if (ev & SL_EV_FULL) weapon_audio.trigger_bolt_ready(2.0f);
}

} // namespace sb
