#pragma once

// Every number the player may change in the pilot guns, the Smart Pistol, aim assist, the movement presets and the Titanfall 2
// grapple, Stim and mantle. One list interface for all of them, so the menu, the settings file and the tests need no code per value.
// The numbers of the modules stay as they are: the app builds changed copies from this (SandboxApp::apply_tuning).

#include "aim_assist.h"
#include "apex_traversal.h"
#include "gn_tune.h"
#include "grapple_physics.h"
#include "look_stick.h"
#include "pg_tune.h"
#include "qm_stim.h"
#include "qm_tune.h"
#include "smart_lock.h"

#include <array>
#include <bitset>
#include <iosfwd>
#include <string>

namespace sb {

enum class TunePart : int { Gun = 0, AllGuns, SmartPistol, AimAssist, Movement, Grapple, Mantle, Grenade, Stim, Count };

// One list of settings. index: pg_gun_id for Gun, qm_preset_id_t for Movement, 1 = original port for Mantle, gn_kind for Grenade, else 0
struct TunePage {
    TunePart part  = TunePart::Gun;
    int      index = 0;
};

struct TuneInfo {
    const char* key;    // of the settings file
    const char* label;
    const char* format; // printf format with the unit
    const char* help;
    float lo = 0.0f, hi = 1.0f;
    enum Kind { Float, Int, Switch } kind = Float;
    int  group    = 0;  // pgt_group for Gun, qmt_group for Movement. AllGuns: 1 = explosions
    bool advanced = false;
};

constexpr int kGrappleTunes = 8;
constexpr int kMantleTunes  = 4;
constexpr int kStimTunes    = 9;

// The pilot skill Stim: the module's values and how strongly the view shows it
struct StimSettings : qm_stim_params_t {
    float view_strength = 1.0f; // 0 = no view effect
};

class Tuning {
public:
    Tuning() { reset_all(); }

    static int      count(TunePart part);
    static TuneInfo info(TunePart part, int id);
    static bool     has(TunePage page, int id);  // false: this gun or preset never uses the value
    float value(TunePage page, int id) const;
    float standard(TunePage page, int id) const; // the default: the game's value, or our own where there is none
    bool  changed(TunePage page, int id) const;
    int   changed_count(TunePage page) const;
    bool  set(TunePage page, int id, float v);   // clamped; false and no change for a bad id or not a number
    void  reset(TunePage page, int id);
    void  reset(TunePage page);
    void  reset_all();

    // Changed copies of the modules' data. Unchanged values keep their exact bits
    void apply_gun(int gun, pg_gun& out) const;
    void apply_grenade(int kind, gn_type& out) const;
    void apply_lock(sl_cfg& cfg) const;          // on top of sl_cfg_smart_pistol, lengths in meters
    void apply_assist(asst_cfg& cfg) const;
    void apply_movement(qm_preset_id_t preset, qm_params_t& out) const;
    void apply_grapple(gr_params_t& p) const;
    void apply_mantle(ApexTraversalConfig& c, bool original) const;
    void apply_stim(StimSettings& s) const;

    // Settings file: one "tune_..." line for every changed value, none for the rest
    void write(std::ostream& out) const;
    bool read(const std::string& key, const std::string& value); // false: not one of ours, or not usable

private:
    struct Move {
        std::array<float, QMT_COUNT> v{};
        std::bitset<QMT_COUNT>       set;
    };
    qm_params_t movement_base(int preset) const;

    std::array<std::array<float, PGT_COUNT>, PG_GUN_COUNT> gun_{};
    pgt_all                              all_{1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    std::array<float, SLS_COUNT>         lock_{};
    std::array<float, ASSTS_COUNT>       assist_{};
    std::array<Move, QM_PRESET_COUNT>    move_{};
    std::array<float, kGrappleTunes>     grapple_{};
    std::array<std::array<float, kMantleTunes>, 2> mantle_{}; // like the game, original port
    std::array<std::array<float, GNT_COUNT>, GN_COUNT> nade_{};
    std::array<float, kStimTunes>        stim_{};
};

} // namespace sb
