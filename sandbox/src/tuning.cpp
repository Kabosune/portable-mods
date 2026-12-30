#include "tuning.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <ostream>

namespace sb {

namespace {

constexpr float kMeterUnit = PG_METERS_PER_UNIT; // the sandbox works in meters

constexpr TuneInfo kAll[] = {
    {"damage", "All Guns: Damage", "%.2fx", "Every pilot gun, on top of its own values. 1 = unchanged.", 0.0f, 3.0f},
    {"recoil", "All Guns: Recoil", "%.2fx", "Every pilot gun: kick, tilt and the sway while aiming. 0 = none.", 0.0f, 3.0f},
    {"spread", "All Guns: Spread", "%.2fx", "Every pilot gun: how far shots scatter. 0 = none.", 0.0f, 3.0f},
    {"blast", "Explosion Damage", "%.2fx", "Every launcher and every grenade, with fire and smoke. 1 = unchanged.", 0.0f, 3.0f, TuneInfo::Float, 1},
    {"push", "Explosion Push", "%.2fx", "Every launcher and every grenade: how hard the blast throws people. 0 = not at all.", 0.0f, 3.0f, TuneInfo::Float, 1},
};
constexpr float pgt_all::* kAllField[] = {&pgt_all::damage, &pgt_all::recoil, &pgt_all::spread, &pgt_all::blast, &pgt_all::push};

struct GrappleTune { TuneInfo info; float gr_params_t::*field; };
constexpr GrappleTune kGrapple[kGrappleTunes] = {
    {{"reach", "Rope Reach", "%.1f m", "How far the hook can fly.", 5.0f, 100.0f}, &gr_params_t::max_length_m},
    {{"pull_accel", "Pull Strength", "%.1f m/s^2", "How hard the rope pulls.", 2.0f, 80.0f}, &gr_params_t::pull_accel},
    {{"pull_speed", "Pull Speed", "%.1f m/s", "The speed the pull builds up to.", 2.0f, 60.0f}, &gr_params_t::pull_speed_ramp_max},
    {{"hook_speed", "Hook Speed", "%.0f m/s", "How fast the hook flies.", 10.0f, 300.0f, TuneInfo::Float, 0, true}, &gr_params_t::shoot_vel_mps},
    {{"pull_delay", "Pull Delay", "%.2f s", "From the hit until the rope pulls.", 0.0f, 1.0f, TuneInfo::Float, 0, true}, &gr_params_t::pull_delay_sec},
    {{"start_kick", "First Kick", "%.1f m/s", "Speed you get when the pull starts.", 0.0f, 30.0f, TuneInfo::Float, 0, true}, &gr_params_t::reel_start_impulse},
    {{"steer", "Steering on the Rope", "%.1f m/s^2", "How strongly you can steer while pulled.", 0.0f, 60.0f, TuneInfo::Float, 0, true}, &gr_params_t::reel_air_accel},
    {{"release_loss", "Speed Lost on Release", "%.1f m/s", "Letting go costs this much speed.", 0.0f, 20.0f, TuneInfo::Float, 0, true}, &gr_params_t::reel_release_loss},
};

struct StimTune { TuneInfo info; float StimSettings::*field; };
constexpr StimTune kStim[kStimTunes] = {
    {{"speed", "Speed", "%.2fx", "Top speed while Stim works: running, sprinting, crouching, wall runs and steering in the air. 1 = no faster.", 1.0f, 3.0f}, &StimSettings::speed_factor},
    {{"duration", "Duration", "%.1f s", "The extra speed fades out just after this.", 0.5f, 30.0f}, &StimSettings::duration_sec},
    {{"recharge", "Recharge Time", "%.0f s", "Starts when the duration is over. 0 = endless uses.", 0.0f, 60.0f}, &StimSettings::recharge_sec},
    {{"heal", "Healing", "%.0f health", "The most one use gives back. A pilot has 100 health. 0 = none. Works in the 1v1 Duel, the only place where you have health.", 0.0f, 200.0f}, &StimSettings::heal_amount},
    {{"heal_speed", "Healing Speed", "%.0f per s", "Health per second.", 10.0f, 400.0f}, &StimSettings::heal_per_sec},
    {{"view", "View Effect", "%.2fx", "Soft color at the edges of the screen. 0 = off.", 0.0f, 1.0f}, &StimSettings::view_strength},
    {{"heal_delay", "Healing Waits After a Hit", "%.1f s", "No healing until this long after the last damage.", 0.0f, 10.0f, TuneInfo::Float, 0, true}, &StimSettings::heal_delay_sec},
    {{"speed_extra", "Speed Lasts Longer By", "%.2f s", "The speed goes on this long after the rest has ended.", 0.0f, 3.0f, TuneInfo::Float, 0, true}, &StimSettings::speed_extra_sec},
    {{"speed_fade", "Speed Fade Out", "%.2f s", "The last part of the extra speed eases out.", 0.0f, 2.0f, TuneInfo::Float, 0, true}, &StimSettings::speed_fade_sec},
};

StimSettings game_stim() {
    StimSettings s;
    qm_stim_defaults(&s);
    return s;
}

constexpr TuneInfo kMantle[kMantleTunes] = {
    {"enabled", "Auto Mantle", "%.0f", "Climb onto a ledge by moving into the wall.", 0.0f, 1.0f, TuneInfo::Switch},
    {"angle", "Mantle Facing Angle", "%.0f deg", "How squarely you must face the wall. Not used with Near a Wall Top set to Like the game.", 10.0f, 80.0f, TuneInfo::Float, 0, true},
    {"rise", "Mantle Reach", "%.2f m", "How high a ledge can be.", 0.5f, 4.0f, TuneInfo::Float, 0, true},
    {"climb", "Mantle Climb Speed", "%.1f m/s", "How fast you climb.", 1.0f, 12.0f, TuneInfo::Float, 0, true},
};

sl_cfg game_lock() {
    sl_cfg c{};
    sl_cfg_smart_pistol(&c, kMeterUnit);
    return c;
}

asst_cfg game_assist() {
    asst_cfg c{};
    asst_defaults(&c, kMeterUnit);
    return c;
}

gr_params_t game_grapple() {
    gr_params_t p{};
    gr_params_defaults(GR_PRESET_TITANFALL2, &p);
    return p;
}

float game_mantle(bool original, int id) {
    const ApexTraversalConfig c = pilot_mantle_defaults(original);
    const float v[kMantleTunes] = {c.enabled ? 1.0f : 0.0f, c.max_push_angle_deg, c.qt.max_rise, c.qt.climb_speed};
    return v[id];
}

// Half of the last digit shown: a slider moved away and back lands on the default again, not just beside it
float rounding(const char* format) {
    const char* dot = std::strchr(format, '.');
    return 0.5005f * std::pow(10.0f, dot ? -static_cast<float>(std::atoi(dot + 1)) : 0.0f);
}

bool valid(TunePage p) {
    switch (p.part) {
    case TunePart::Gun:      return p.index >= 0 && p.index < PG_GUN_COUNT;
    case TunePart::Movement: return p.index >= 0 && p.index < QM_PRESET_COUNT;
    case TunePart::Grenade:  return p.index >= 0 && p.index < GN_COUNT;
    case TunePart::Mantle:   return p.index == 0 || p.index == 1;
    default:                 return p.index == 0 && static_cast<int>(p.part) >= 0 && p.part < TunePart::Count;
    }
}

// Start of the page's keys in the settings file
std::string prefix(TunePage p) {
    switch (p.part) {
    case TunePart::Gun:         return std::string("tune_gun_") + pg_gun_get(p.index)->key + "_";
    case TunePart::AllGuns:     return "tune_guns_";
    case TunePart::SmartPistol: return "tune_lock_";
    case TunePart::AimAssist:   return "tune_assist_";
    case TunePart::Movement:    return std::string("tune_move_") + qm_preset_key(static_cast<qm_preset_id_t>(p.index)) + "_";
    case TunePart::Grenade:     return std::string("tune_grenade_") + gn_get(p.index)->key + "_";
    case TunePart::Grapple:     return "tune_pilot_grapple_";
    case TunePart::Stim:        return "tune_pilot_stim_";
    default:                    return p.index ? "tune_mantle_original_" : "tune_mantle_game_";
    }
}

template <class F> void each_page(F&& f) {
    for (int g = 0; g < PG_GUN_COUNT; ++g) f(TunePage{TunePart::Gun, g});
    f(TunePage{TunePart::AllGuns, 0});
    f(TunePage{TunePart::SmartPistol, 0});
    f(TunePage{TunePart::AimAssist, 0});
    for (int m = 0; m < QM_PRESET_COUNT; ++m) f(TunePage{TunePart::Movement, m});
    f(TunePage{TunePart::Grapple, 0});
    f(TunePage{TunePart::Mantle, 0});
    f(TunePage{TunePart::Mantle, 1});
    for (int g = 0; g < GN_COUNT; ++g) f(TunePage{TunePart::Grenade, g});
    f(TunePage{TunePart::Stim, 0});
}

} // namespace

int Tuning::count(TunePart part) {
    switch (part) {
    case TunePart::Gun:         return PGT_COUNT;
    case TunePart::AllGuns:     return static_cast<int>(std::size(kAll));
    case TunePart::SmartPistol: return SLS_COUNT;
    case TunePart::AimAssist:   return ASSTS_COUNT;
    case TunePart::Movement:    return QMT_COUNT;
    case TunePart::Grapple:     return kGrappleTunes;
    case TunePart::Mantle:      return kMantleTunes;
    case TunePart::Grenade:     return GNT_COUNT;
    case TunePart::Stim:        return kStimTunes;
    default:                    return 0;
    }
}

TuneInfo Tuning::info(TunePart part, int id) {
    if (id < 0 || id >= count(part)) return {"", "", "%.0f", ""};
    switch (part) {
    case TunePart::Gun: {
        const pgt_setting* s = pgt_info(id);
        return {s->key, s->label, s->format, s->help, s->lo, s->hi, static_cast<TuneInfo::Kind>(s->kind), s->group, s->advanced != 0};
    }
    case TunePart::Movement: {
        const qmt_setting* s = qmt_info(id);
        return {s->key, s->label, s->format, s->help, s->lo, s->hi, static_cast<TuneInfo::Kind>(s->kind), s->group, s->advanced != 0};
    }
    case TunePart::SmartPistol: {
        const sl_setting* s = sl_info(id);
        return {s->key, s->label, s->format, s->help, s->lo, s->hi, s->whole ? TuneInfo::Int : TuneInfo::Float, 0, s->advanced != 0};
    }
    case TunePart::AimAssist: {
        const asst_setting* s = asst_info(id);
        return {s->key, s->label, s->format, s->help, s->lo, s->hi, TuneInfo::Float, 0, s->advanced != 0};
    }
    case TunePart::Grenade: {
        const gnt_setting* s = gnt_info(id);
        return {s->key, s->label, s->format, s->help, s->lo, s->hi, static_cast<TuneInfo::Kind>(s->kind), 0, s->advanced != 0};
    }
    case TunePart::AllGuns: return kAll[id];
    case TunePart::Grapple: return kGrapple[id].info;
    case TunePart::Stim:    return kStim[id].info;
    default:                return kMantle[id];
    }
}

bool Tuning::has(TunePage page, int id) {
    if (!valid(page) || id < 0 || id >= count(page.part)) return false;
    if (page.part == TunePart::Gun) return pgt_has(page.index, id) != 0;
    if (page.part == TunePart::Grenade) return gnt_has(page.index, id) != 0;
    if (page.part == TunePart::Mantle) return page.index == 1 || id < 2; // the game's own mantle has fixed heights and times
    if (page.part == TunePart::Movement) {
        qm_params_t base{};
        qmt_base(static_cast<qm_preset_id_t>(page.index), 1, &base);
        return qmt_used(&base, id) != 0;
    }
    return true;
}

// A preset without wall runs gets the Titanfall 2 wall values once the player switches wall runs on
qm_params_t Tuning::movement_base(int preset) const {
    const Move& m = move_[static_cast<size_t>(preset)];
    qm_params_t p{};
    qmt_base(static_cast<qm_preset_id_t>(preset), m.set[QMT_WALL] && m.v[QMT_WALL] > 0.5f, &p);
    return p;
}

float Tuning::standard(TunePage page, int id) const {
    if (!valid(page) || id < 0 || id >= count(page.part)) return 0.0f;
    switch (page.part) {
    case TunePart::Gun:         return pgt_default(page.index, id);
    case TunePart::AllGuns:     return 1.0f;
    case TunePart::Grenade:     return gnt_default(page.index, id);
    case TunePart::SmartPistol: { const sl_cfg c = game_lock(); return sl_get(&c, id, kMeterUnit); }
    case TunePart::AimAssist:   { const asst_cfg c = game_assist(); return asst_get(&c, id); }
    case TunePart::Movement:    { const qm_params_t p = movement_base(page.index); return qmt_get(&p, id); }
    case TunePart::Grapple:     return game_grapple().*kGrapple[id].field;
    case TunePart::Stim:        return game_stim().*kStim[id].field;
    default:                    return game_mantle(page.index == 1, id);
    }
}

float Tuning::value(TunePage page, int id) const {
    if (!valid(page) || id < 0 || id >= count(page.part)) return 0.0f;
    const size_t n = static_cast<size_t>(id), at = static_cast<size_t>(page.index);
    switch (page.part) {
    case TunePart::Gun:         return gun_[at][n];
    case TunePart::AllGuns:     return all_.*kAllField[id];
    case TunePart::Grenade:     return nade_[at][n];
    case TunePart::SmartPistol: return lock_[n];
    case TunePart::AimAssist:   return assist_[n];
    case TunePart::Movement:    return move_[at].set[n] ? move_[at].v[n] : standard(page, id);
    case TunePart::Grapple:     return grapple_[n];
    case TunePart::Stim:        return stim_[n];
    default:                    return mantle_[at][n];
    }
}

bool Tuning::changed(TunePage page, int id) const {
    if (!has(page, id)) return false;
    if (page.part == TunePart::Movement) return move_[static_cast<size_t>(page.index)].set[static_cast<size_t>(id)];
    return value(page, id) != standard(page, id);
}

int Tuning::changed_count(TunePage page) const {
    int n = 0;
    for (int i = 0; i < count(page.part); ++i) n += changed(page, i);
    return n;
}

bool Tuning::set(TunePage page, int id, float v) {
    if (!has(page, id) || !std::isfinite(v)) return false;
    const TuneInfo in = info(page.part, id);
    const float def = standard(page, id);
    v = std::clamp(v, in.lo, in.hi);
    if (in.kind != TuneInfo::Float) v = std::floor(v + 0.5f);
    if (std::fabs(v - def) <= rounding(in.format)) v = def;
    const size_t n = static_cast<size_t>(id), at = static_cast<size_t>(page.index);
    switch (page.part) {
    case TunePart::Gun:         gun_[at][n] = v; break;
    case TunePart::AllGuns:     all_.*kAllField[id] = v; break;
    case TunePart::Grenade:     nade_[at][n] = v; break;
    case TunePart::SmartPistol: lock_[n] = v; break;
    case TunePart::AimAssist:   assist_[n] = v; break;
    case TunePart::Movement: {
        qm_params_t own{}; // the switch itself is compared with the plain preset
        qmt_base(static_cast<qm_preset_id_t>(page.index), 0, &own);
        move_[at].v[n]   = v;
        move_[at].set[n] = v != (id == QMT_WALL ? qmt_get(&own, id) : def);
        break;
    }
    case TunePart::Grapple:     grapple_[n] = v; break;
    case TunePart::Stim:        stim_[n] = v; break;
    default:                    mantle_[at][n] = v; break;
    }
    return true;
}

void Tuning::reset(TunePage page, int id) {
    if (!valid(page) || id < 0 || id >= count(page.part)) return;
    if (page.part == TunePart::Movement) move_[static_cast<size_t>(page.index)].set[static_cast<size_t>(id)] = false;
    else set(page, id, standard(page, id));
}

void Tuning::reset(TunePage page) {
    for (int i = 0; i < count(page.part); ++i) reset(page, i);
}

void Tuning::reset_all() {
    for (int g = 0; g < PG_GUN_COUNT; ++g) pgt_defaults(g, gun_[static_cast<size_t>(g)].data());
    for (int g = 0; g < GN_COUNT; ++g) gnt_defaults(g, nade_[static_cast<size_t>(g)].data());
    each_page([this](TunePage p) { if (p.part != TunePart::Gun && p.part != TunePart::Grenade) reset(p); });
    for (int o = 0; o < 2; ++o) for (int i = 0; i < kMantleTunes; ++i) mantle_[static_cast<size_t>(o)][static_cast<size_t>(i)] = game_mantle(o == 1, i);
}

void Tuning::apply_gun(int gun, pg_gun& out) const { pgt_apply(gun, gun_[static_cast<size_t>(gun)].data(), &all_, &out); }

void Tuning::apply_grenade(int kind, gn_type& out) const {
    const gnt_all all{all_.blast, all_.push};
    gnt_apply(kind, nade_[static_cast<size_t>(kind)].data(), &all, &out);
}

void Tuning::apply_lock(sl_cfg& cfg) const {
    const TunePage p{TunePart::SmartPistol, 0};
    for (int i = 0; i < SLS_COUNT; ++i) if (changed(p, i)) sl_set(&cfg, i, value(p, i), kMeterUnit);
}

void Tuning::apply_assist(asst_cfg& cfg) const {
    const TunePage p{TunePart::AimAssist, 0};
    for (int i = 0; i < ASSTS_COUNT; ++i) if (changed(p, i)) asst_set(&cfg, i, value(p, i));
}

void Tuning::apply_movement(qm_preset_id_t preset, qm_params_t& out) const {
    const TunePage p{TunePart::Movement, preset};
    out = movement_base(preset);
    for (int i = 0; i < QMT_COUNT; ++i) if (changed(p, i)) qmt_set(&out, i, value(p, i));
}

void Tuning::apply_grapple(gr_params_t& g) const {
    const TunePage p{TunePart::Grapple, 0};
    for (int i = 0; i < kGrappleTunes; ++i) g.*kGrapple[i].field = value(p, i);
    if (changed(p, 0)) g.max_length_vert_m = g.max_length_m;
}

void Tuning::apply_mantle(ApexTraversalConfig& c, bool original) const {
    const auto& v = mantle_[original ? 1 : 0];
    c.enabled            = v[0] > 0.5f;
    c.max_push_angle_deg = v[1];
    c.qt.max_rise        = v[2];
    c.qt.climb_speed     = v[3];
}

void Tuning::apply_stim(StimSettings& s) const {
    for (int i = 0; i < kStimTunes; ++i) s.*kStim[i].field = stim_[static_cast<size_t>(i)];
}

void Tuning::write(std::ostream& out) const {
    each_page([&](TunePage p) {
        for (int i = 0; i < count(p.part); ++i) {
            if (!changed(p, i)) continue;
            char number[32];
            std::snprintf(number, sizeof(number), "%.9g", value(p, i));
            out << prefix(p) << info(p.part, i).key << "=" << number << "\n";
        }
    });
}

bool Tuning::read(const std::string& key, const std::string& text) {
    if (key.compare(0, 5, "tune_") != 0) return false;
    char* end = nullptr;
    const float v = std::strtof(text.c_str(), &end);
    if (end == text.c_str()) return false;
    bool found = false;
    each_page([&](TunePage p) {
        const std::string pre = prefix(p);
        if (found || key.compare(0, pre.size(), pre) != 0) return;
        for (int i = 0; i < count(p.part) && !found; ++i)
            if (key.compare(pre.size(), std::string::npos, info(p.part, i).key) == 0) found = set(p, i, v);
    });
    return found;
}

} // namespace sb
