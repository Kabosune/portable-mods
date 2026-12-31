// The "Titanfall 2" settings tab. Every number comes from the lists in tuning.h, so a new entry there shows up here by itself.

#include "titanfall_ui.h"

#include "imgui.h"
#include "imgui_touch.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace sb {

namespace {

constexpr ImVec4 kChangedColor{1.00f, 0.78f, 0.36f, 1.0f};
constexpr ImVec4 kNoteColor{0.62f, 0.70f, 0.80f, 1.0f};

// How the rows of the page being drawn look
struct Look {
    bool  only_changed = false;
    bool  stacked      = false; // name above the control: small windows
    float label_w      = 0.0f;
};
Look    g_look;
// The control in use, its group and its gun stay visible under "Show Only Changed", even while it passes its default
ImGuiID g_held = 0, g_held_group = 0, g_group = 0;
int     g_held_gun = -1;

void note(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, kNoteColor);
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

void begin_look(bool only_changed) {
    const float em = ImGui::GetFontSize(), avail = ImGui::GetContentRegionAvail().x;
    g_look.only_changed = only_changed;
    g_look.stacked      = avail < 25.0f * em;
    g_look.label_w      = std::clamp(0.44f * avail, 11.5f * em, 15.5f * em);
}

// A round arrow in a square button. Without a change its place stays empty, so nothing moves while a slider is dragged
bool reset_mark(bool changed, const std::string& standard) {
    const float h = ImGui::GetFrameHeight();
    if (!changed) {
        ImGui::Dummy(ImVec2(h, h));
        return false;
    }
    const bool hit = ImGui::Button("##reset", ImVec2(h, h));
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Changed. Back to %s", standard.c_str());
    const ImVec2 a = ImGui::GetItemRectMin();
    const ImVec2 c(a.x + 0.5f * h, a.y + 0.5f * h);
    const float  r = 0.24f * h;
    const ImU32  col = ImGui::GetColorU32(kChangedColor);
    ImDrawList*  dl = ImGui::GetWindowDrawList();
    dl->PathArcTo(c, r, -0.9f * 3.14159f, 0.62f * 3.14159f, 20);
    dl->PathStroke(col, ImDrawFlags_None, std::max(1.5f, 0.08f * h));
    const ImVec2 tip(c.x - 0.95f * r, c.y - 0.31f * r);
    dl->AddTriangleFilled(ImVec2(tip.x - 0.62f * r, tip.y - 0.35f * r), ImVec2(tip.x + 0.62f * r, tip.y - 0.35f * r), ImVec2(tip.x, tip.y + 0.62f * r), col);
    return hit;
}

void name_and_help(const char* label, bool changed, const char* help, const std::string& standard, bool same_line) {
    if (same_line) {
        ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::AlignTextToFramePadding();
    }
    ImGui::PushStyleColor(ImGuiCol_Text, changed ? kChangedColor : ImGui::GetStyleColorVec4(ImGuiCol_Text));
    // A long name wraps in a small window, and leaves room for the (?)
    const float mark = ImGui::CalcTextSize("(?)").x + ImGui::GetStyle().ItemSpacing.x;
    if (ImGui::CalcTextSize(label).x + mark > ImGui::GetContentRegionAvail().x) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - mark);
        ImGui::TextUnformatted(label);
        ImGui::PopTextWrapPos();
    } else {
        ImGui::TextUnformatted(label);
    }
    ImGui::PopStyleColor();
    if (!help || !*help) return;
    const bool on_label = ImGui::IsItemHovered();
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (on_label || ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(24.0f * ImGui::GetFontSize());
        ImGui::TextUnformatted(help);
        if (!standard.empty()) ImGui::TextDisabled("Default: %s", standard.c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

// One setting: mark, control, name, help. `control` draws the widget with the hidden name it gets. True: reset was pressed
template <class F> bool row(const char* key, const char* label, bool changed, const char* help, const std::string& standard, bool check, F&& control) {
    ImGui::PushID(key);
    const ImGuiID id = ImGui::GetID("row");
    bool reset = false;
    if (!g_look.only_changed || changed || g_held == id) {
        const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
        const bool  above = g_look.stacked && !check;
        if (above) name_and_help(label, changed, help, standard, false);
        reset = reset_mark(changed, standard);
        ImGui::SameLine(0.0f, gap);
        const float avail = ImGui::GetContentRegionAvail().x;
        ImGui::SetNextItemWidth(above ? avail : std::max(5.0f * ImGui::GetFontSize(), avail - g_look.label_w));
        control();
        if (ImGui::IsItemActive()) g_held = id, g_held_group = g_group;
        else if (g_held == id) g_held = 0;
        if (!above) name_and_help(label, changed, help, standard, true);
    }
    ImGui::PopID();
    return reset;
}

std::string number(const TuneInfo& in, float v) {
    if (in.kind == TuneInfo::Switch) return v > 0.5f ? "on" : "off";
    char text[48];
    std::snprintf(text, sizeof(text), in.format, static_cast<double>(v));
    return text;
}

bool row_check(const char* key, const char* label, bool& value, bool standard, const char* help) {
    const bool before = value;
    if (row(key, label, value != standard, help, standard ? "on" : "off", true, [&] { ImGui::Checkbox("##v", &value); })) value = standard;
    return value != before;
}

bool row_slider(const char* key, const char* label, float& value, float standard, float lo, float hi, const char* format, const char* help, bool snap = true) {
    const float before = value;
    char text[48];
    std::snprintf(text, sizeof(text), format, static_cast<double>(standard));
    if (row(key, label, value != standard, help, text, false, [&] {
            if (ImGui::SliderFloat("##v", &value, lo, hi, format, ImGuiSliderFlags_AlwaysClamp) && snap && std::fabs(value - standard) < 0.0051f * (hi - lo)) value = standard;
        })) value = standard;
    return value != before;
}

bool row_combo(const char* key, const char* label, int& value, int standard, const char* const* names, int count, const char* help) {
    const int before = value;
    if (row(key, label, value != standard, help, names[standard], false, [&] { ImGui::Combo("##v", &value, names, count); })) value = standard;
    return value != before;
}

void row_tune(SandboxApp& app, TunePage page, int id) {
    if (!Tuning::has(page, id)) return;
    const TuneInfo in = Tuning::info(page.part, id);
    const float now = app.tuning.value(page, id);
    float v = now;
    bool edited = false;
    char key[48];
    std::snprintf(key, sizeof(key), "%d_%d_%s", static_cast<int>(page.part), page.index, in.key);
    const bool reset = row(key, page.part == TunePart::Grenade ? gnt_label(page.index, id) : in.label, app.tuning.changed(page, id), in.help, number(in, app.tuning.standard(page, id)), in.kind == TuneInfo::Switch, [&] {
        if (in.kind == TuneInfo::Switch) {
            bool on = v > 0.5f;
            edited = ImGui::Checkbox("##v", &on);
            v = on ? 1.0f : 0.0f;
        } else {
            edited = ImGui::SliderFloat("##v", &v, in.lo, in.hi, in.format, ImGuiSliderFlags_AlwaysClamp);
        }
    });
    if (reset) app.reset_tune(page, id);
    else if (edited) app.set_tune(page, id, v);
}

// Foldable group with the number of changes in its title. Under "Show Only Changed" it is always open, and gone without a change
bool group_header(const char* name, int changes, bool open_first) {
    g_group = ImGui::GetID(name);
    if (g_look.only_changed && changes == 0 && (g_held == 0 || g_held_group != g_group)) return false;
    char title[96];
    if (changes > 0) std::snprintf(title, sizeof(title), "%s  (%d changed)###%s", name, changes, name);
    else             std::snprintf(title, sizeof(title), "%s###%s", name, name);
    if (g_look.only_changed) {
        ImGui::SeparatorText(title);
        return true;
    }
    if (changes > 0) ImGui::PushStyleColor(ImGuiCol_Text, kChangedColor);
    const bool open = ImGui::CollapsingHeader(title, open_first ? ImGuiTreeNodeFlags_DefaultOpen : 0);
    if (changes > 0) ImGui::PopStyleColor();
    return open;
}

bool reset_button(const char* what, int changes) {
    if (changes <= 0 || g_look.only_changed) return false; // there every row has its own mark already
    char text[96];
    std::snprintf(text, sizeof(text), "Reset %s", what);
    return ImGui::Button(text);
}

// "Advanced" fold for the rarely needed rows; flat under "Show Only Changed"
template <class F> void advanced(const char* key, int changes, F&& rows) {
    if (g_look.only_changed) {
        rows();
        return;
    }
    char title[64];
    if (changes > 0) std::snprintf(title, sizeof(title), "Advanced  (%d changed)###adv_%s", changes, key);
    else             std::snprintf(title, sizeof(title), "Advanced###adv_%s", key);
    if (ImGui::TreeNodeEx(title, ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) rows();
}

struct Tally { int shown = 0, advanced = 0, changed = 0, advanced_changed = 0; };

Tally tally(const SandboxApp& app, TunePage page, int group) {
    Tally t;
    for (int i = 0; i < Tuning::count(page.part); ++i) {
        const TuneInfo in = Tuning::info(page.part, i);
        if ((group >= 0 && in.group != group) || !Tuning::has(page, i)) continue;
        const int c = app.tuning.changed(page, i);
        ++t.shown;
        t.advanced += in.advanced;
        t.changed += c;
        t.advanced_changed += in.advanced ? c : 0;
    }
    return t;
}

// All rows of a list (or of one group), the common ones first
void tune_rows(SandboxApp& app, TunePage page, int group) {
    const Tally t = tally(app, page, group);
    auto rows = [&](bool rare) {
        for (int i = 0; i < Tuning::count(page.part); ++i) {
            const TuneInfo in = Tuning::info(page.part, i);
            if ((group < 0 || in.group == group) && in.advanced == rare) row_tune(app, page, i);
        }
    };
    rows(false);
    if (t.advanced > 0) {
        char key[32];
        std::snprintf(key, sizeof(key), "%d_%d", static_cast<int>(page.part), group);
        advanced(key, t.advanced_changed, [&] { rows(true); });
    }
}

void reset_group(SandboxApp& app, TunePage page, int group) {
    for (int i = 0; i < Tuning::count(page.part); ++i)
        if (Tuning::info(page.part, i).group == group) app.reset_tune(page, i);
}

int shots_for(float hp, float damage) { return damage > 0.0f ? static_cast<int>(std::ceil(hp / damage)) : 0; }

// ---- Pages ----

void draw_gun_picker(SandboxApp& app) {
    const bool out = app.pilot_gun_out();
    if (out) app.titanfall_gun = app.weapon().gun;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Gun");
    ImGui::SameLine();
    const char* take = "Take It Out";
    const float need = out ? 0.0f : ImGui::CalcTextSize(take).x + 2.0f * ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - need);
    if (ImGui::BeginCombo("##tf_gun", pg_gun_get(app.titanfall_gun)->name, ImGuiComboFlags_HeightLargest)) {
        for (int group = 1; group < kWeaponGroups; ++group) {
            ImGui::SeparatorText(weapon_group_name(group));
            for (int i = 0; i < PG_GUN_COUNT; ++i) {
                if (weapon_group(pilot_weapon(i)) != group) continue;
                char text[64];
                const int n = app.tuning.changed_count({TunePart::Gun, i});
                if (n > 0) std::snprintf(text, sizeof(text), "%s  (%d changed)", pg_gun_get(i)->name, n);
                else       std::snprintf(text, sizeof(text), "%s", pg_gun_get(i)->name);
                if (ImGui::Selectable(text, i == app.titanfall_gun)) {
                    app.titanfall_gun = i;
                    app.select_weapon(pilot_weapon(i));
                }
            }
        }
        ImGui::EndCombo();
    }
    if (!out) {
        ImGui::SameLine();
        if (ImGui::Button(take)) app.select_weapon(pilot_weapon(app.titanfall_gun));
    }
}

void draw_tilt_row(SandboxApp& app) {
    row_slider("roll", "Screen Tilt (all guns)", app.pilot_gun_roll, SandboxSettings{}.pilot_gun_roll, 0.0f, 1.0f, "%.2fx",
               "How far recoil rolls the view. 1 = as in the game, 0 = level. Aim and bullets stay the same.");
}

void draw_guns(SandboxApp& app) {
    const int gun = app.titanfall_gun;
    const pg_gun& g = app.pilot.data[gun];
    const TunePage page{TunePart::Gun, gun};
    const SandboxSettings def{};
    ImGui::PushID(gun);
    if (!g_look.only_changed) {
        ImGui::SeparatorText(g.name);
        const char* mode = g.fire_mode == PG_FIRE_AUTO ? "Full auto" : (g.fire_mode == PG_FIRE_BURST ? "Burst" : "One shot per pull");
        const float hp = app.dummies.cfg.max_hp;
        const float all = static_cast<float>(std::max(1, g.bolts)); // bolts of one shot
        const bool launcher = g.gun_class == PG_CLASS_LAUNCHER;
        const float blast = launcher ? g.blast_damage : 0.0f; // a direct hit takes it, too
        const int body = shots_for(hp, all * pg_damage(&g, 1.0f, 0) + blast), head = shots_for(hp, all * pg_damage(&g, 1.0f, 1) + blast);
        const char* reload = g.no_magazine ? "It has no magazine and never reloads." :
                             g.refill_per_sec > 0.0f ? "The magazine fills up by itself. Run it dry and it overheats." :
                             g.reload_round_sec > 0.0f ? "Reload: R or X, West on a controller, Reload on touch. It loads one shell at a time, and firing breaks that off." :
                             "Reload: R or X, West on a controller, Reload on touch, or by itself when empty.";
        const char* special = g.charge_sec > 0.0f && !g.charge_fires_itself ? " Hold the trigger until it is charged, then let go." :
                              g.fire_rate_max_per_sec > 0.0f ? " The longer you hold the trigger, the faster it fires." :
                              g.cone_scale > 0.0f ? " Everyone inside the ring takes one hit, the closer the harder." :
                              gun == PG_DOUBLE_TAKE ? " Two visible bolts side by side and a faint one between them, all with the same damage." :
                              g.bolts > 1 ? " Its bolts always fly in the pattern of the dots." :
                              g.bolt_speed_u > 0.0f ? " Its bolts take time to arrive and drop: aim ahead." : "";
        char text[480];
        if (launcher) {
            const char* own = gun == PG_EPG ? "One slow ball of energy with a wide blast." :
                              gun == PG_SOFTBALL ? "Its grenades drop fast, stick to whatever they hit and go off a moment later." :
                              gun == PG_SIDEWINDER ? "Small rockets, one after the other, each with a small blast." :
                              gun == PG_COLD_WAR ? "Hold the trigger for half a second: it fires a burst of four energy bolts by itself." :
                              gun == PG_MGL ? "Its magnetic grenades bend towards the nearer armoured target and stick to it." :
                              gun == PG_THUNDERBOLT ? "A slow ball that zaps everyone it passes, then goes off." :
                              "Aim down the sights at an armoured target until the ring closes. Only then it fires, and the rocket follows.";
            std::snprintf(text, sizeof(text), "%s A dummy with %.0f health takes %d direct %s. On an armoured target a direct hit does %.0f. Your own blast pushes you, so rocket jumps work. %s",
                          own, hp, body, body == 1 ? "hit" : "hits", all * pg_armour_damage(&g, 1.0f) + g.blast_damage_armour, reload);
        } else std::snprintf(text, sizeof(text), "%s.%s Close up, a dummy with %.0f health takes %d %s to the body or %d to the head%s. %s",
                      mode, special, hp, body, body == 1 ? "shot" : "shots", head, g.bolts > 1 ? " if every bolt hits" : "", reload);
        note(text);
    }
    for (int group = 0; group < PGT_GROUP_COUNT; ++group) {
        const Tally t = tally(app, page, group);
        const bool roll = group == PGT_G_RECOIL && !g_look.only_changed; // one value for all guns, listed once there
        const int changes = t.changed + (roll && app.pilot_gun_roll != def.pilot_gun_roll);
        if ((t.shown == 0 && !roll) || !group_header(pgt_group_name(group), changes, group <= PGT_G_RECOIL)) continue;
        tune_rows(app, page, group);
        if (roll) draw_tilt_row(app);
        if (group == PGT_G_FIRING && g.spare_ammo > 0 && !g_look.only_changed) {
            if (ImGui::Button("Refill Spare Rounds")) app.pilot.refill_spare();
        }
        if (reset_button(pgt_group_name(group), changes)) {
            reset_group(app, page, group);
            if (roll) app.pilot_gun_roll = def.pilot_gun_roll;
        }
    }
    const int all = app.tuning.changed_count(page);
    ImGui::Spacing();
    char what[64];
    std::snprintf(what, sizeof(what), "All of the %s (%d)", g.name, all);
    if (reset_button(what, all)) app.reset_tune(page);
    if (gun == PG_SMART_PISTOL && !g_look.only_changed) {
        note("How it locks on has its own page.");
        if (ImGui::Button("Smart Pistol Page")) app.titanfall_page = static_cast<int>(TitanfallPage::SmartPistol);
    }
    ImGui::PopID();
}

void draw_smart_pistol(SandboxApp& app) {
    const TunePage page{TunePart::SmartPistol, 0};
    if (!g_look.only_changed) {
        ImGui::SeparatorText("Smart Pistol Locks");
        char text[200];
        std::snprintf(text, sizeof(text), "It gathers locks on targets inside the circle, up to %.0f m away and %.1f degrees from the crosshair. Pull the trigger to fire one shot per lock.",
                      app.smart.cfg.range, sl_keep_angle_deg(&app.smart.cfg));
        note(text);
    }
    tune_rows(app, page, -1);
    if (reset_button("Locks", app.tuning.changed_count(page))) app.reset_tune(page);
    if (g_look.only_changed) return;
    note("Damage, magazine, time between shots and limited spare ammo are with its other gun values.");
    if (ImGui::Button("Smart Pistol on the Guns Page")) {
        app.titanfall_page = static_cast<int>(TitanfallPage::Guns);
        app.titanfall_gun  = PG_SMART_PISTOL;
        app.select_weapon(pilot_weapon(PG_SMART_PISTOL));
    }
}

void draw_explosions(SandboxApp& app) {
    const SandboxSettings def{};
    const TunePage all{TunePart::AllGuns, 0};
    if (!g_look.only_changed) {
        ImGui::SeparatorText("Explosions");
        note("For all launchers and grenades. Each one has its own damage, radius and push on its page.");
    }
    for (int i = 0; i < Tuning::count(TunePart::AllGuns); ++i)
        if (Tuning::info(TunePart::AllGuns, i).group == 1) row_tune(app, all, i);
    row_slider("self_push", "Push on Yourself", app.blasts.self_push, def.blast_self_push, 0.0f, 3.0f, "%.2fx",
               "How hard your own blasts throw you: this makes rocket jumps. The game's value for a pilot is not known, so the default was set by feel. 0 = none.");
    row_check("self_damage", "Damage to Yourself", app.blasts.self_damage, def.blast_self_damage, "In the duel your own blasts hurt you. Nothing in the range uses your health, so there it changes nothing.");
    row_slider("effects", "Flashes & Screen Shake", app.blasts.effects, def.blast_effects, 0.0f, 1.0f, "%.2fx", "Bright flashes, the blue of a shock and the shake of a blast close by. 0 = none. Your aim is never moved.");
    if (row_check("armour", "Armoured Targets", app.blasts.armour.on, def.armoured_target,
                  "Two big walking targets for the weapons against Titans: Archer, Thunderbolt, MGL and Charge Rifle. They walk between the Aiming Range and the parkour area: turn right at the firing line and look through the gap in the wall. They take Titan damage and count in no drill or statistic."))
        app.blasts.armour.reset();
    if (g_look.only_changed) return;
    ImGui::Spacing();
    if (ImGui::Button("Launchers")) {
        app.titanfall_page = static_cast<int>(TitanfallPage::Guns);
        app.titanfall_gun  = PG_EPG;
        app.select_weapon(pilot_weapon(PG_EPG));
    }
    ImGui::SameLine();
    if (ImGui::Button("Grenades")) app.titanfall_page = static_cast<int>(TitanfallPage::Grenades);
}

// The values of one grenade
void draw_grenade(SandboxApp& app, int kind) {
    const TunePage page{TunePart::Grenade, kind};
    ImGui::PushID(1000 + kind);
    tune_rows(app, page, -1);
    char what[64];
    const int n = app.tuning.changed_count(page);
    std::snprintf(what, sizeof(what), "All of the %s (%d)", gn_get(kind)->name, n);
    if (reset_button(what, n)) app.reset_tune(page);
    ImGui::PopID();
}

void draw_grenade_switches(SandboxApp& app) {
    const SandboxSettings def{};
    row_check("nades", "Grenades", app.nades.on, def.grenades, "In the Aiming Range and in the duel. Off: the button and its place on screen are gone.");
}

void draw_grenades(SandboxApp& app) {
    if (!g_look.only_changed) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Grenade");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        if (ImGui::BeginCombo("##tf_nade", gn_get(app.nades.kind)->name)) {
            for (int i = 0; i < GN_COUNT; ++i) {
                char text[64];
                const int n = app.tuning.changed_count({TunePart::Grenade, i});
                if (n > 0) std::snprintf(text, sizeof(text), "%s  (%d changed)", gn_get(i)->name, n);
                else       std::snprintf(text, sizeof(text), "%s", gn_get(i)->name);
                if (ImGui::Selectable(text, i == app.nades.kind)) app.select_nade(i);
            }
            ImGui::EndCombo();
        }
    }
    draw_grenade_switches(app);
    if (g_look.only_changed) {
        for (int i = 0; i < GN_COUNT; ++i) {
            if (app.tuning.changed_count({TunePart::Grenade, i}) == 0) continue;
            ImGui::PushStyleColor(ImGuiCol_Text, kChangedColor);
            ImGui::TextUnformatted(gn_get(i)->name);
            ImGui::PopStyleColor();
            draw_grenade(app, i);
        }
        return;
    }
    static constexpr const char* kWhat[GN_COUNT] = {
        "Bounces and rolls, then goes off. The fuse burns while you hold the button: hold to cook it, but not too long.",
        "Goes off at the first touch. It shocks: people near turn and walk slower for a moment.",
        "Sticks to walls, floors and people and burns there.",
        "Sticks, pulls everyone in, then goes off.",
        "A cloud that hurts whoever stands in it. Nobody sees through it, so aim assist and the duel bot lose you.",
        "Lies where it lands until you set it off. Throw several. Tap the button for one more, hold it to set all of them off. On touch there is a Set off button.",
    };
    ImGui::SeparatorText(gn_get(app.nades.kind)->name);
    const int next_sc = app.input.bindings.next_grenade_key();
    char text[420];
    std::snprintf(text, sizeof(text), "%s Throw: %s, Y / Triangle or the grenade button on touch. Next grenade: %s, or hold Y / Triangle and press the D-pad left or right.",
                  kWhat[app.nades.kind], key_short_label(ControlBindings::kThrowKey), next_sc ? key_short_label(next_sc) : "no key");
    note(text);
    draw_grenade(app, app.nades.kind);
}

void draw_assist_devices(SandboxApp& app) {
    static constexpr const char* kHelp[ASST_DEVICE_COUNT] = {
        "The look stick, by the game's own rules. 1 = as in the game.",
        "Our own design, the game has no touch version. A slow swipe over a target is slowed, a fast one is left alone. The view follows a target only while a finger looks around or moves you.",
        "Our own design, the game has no assist for a mouse. A slow move over a target is slowed, a flick is left alone. The view follows a target only while you move the mouse or walk.",
        "Our own design, with the rules of touch, for a controller's trackpad.",
        "Our own design, with the rules of the mouse, for turning the controller or phone.",
    };
    AssistDevices& now = app.assist.devices;
    const AssistDevices def;
    const SandboxSettings usual{};
    const int changes = now.changes(def) + (app.sniper_assist != usual.aim_assist_snipers) + (app.assist.override_on != usual.aim_assist_override) +
                        (app.assist.override_strength != usual.aim_assist_override_strength);
    if (!group_header("Devices", changes, true)) return;
    const int in_use = app.assist.last_used >= 0 ? app.assist.last_used
                                                 : (app.touch_controls_enabled ? ASST_TOUCH : (app.input.has_gamepad() ? ASST_STICK : ASST_MOUSE));
    ImGui::BeginDisabled(!app.assist.enabled);
    row_check("override", "Override Strength", app.assist.override_on, usual.aim_assist_override,
              "One strength for every device that is switched on below. The separate strengths and the Aim Assist Strength at the top wait until you switch this off. It switches no device on.");
    if (app.assist.override_on || app.assist.override_strength != usual.aim_assist_override_strength)
        row_slider("override_strength", "Strength for All", app.assist.override_strength, usual.aim_assist_override_strength, 0.0f, ASST_MAX_STRENGTH, "%.2fx",
                   "0 = off, 1 = as in the game, 10 = maximum. Follow is complete from about 1.7x and the slowdown is strongest from about 2.6x. Above that only the pull while you start to aim keeps growing. Ctrl-click to enter a precise value.", false);
    for (int d = 0; d < ASST_DEVICE_COUNT; ++d) {
        ImGui::PushID(d);
        char text[64];
        std::snprintf(text, sizeof(text), "%s%s", asst_device_name(d), d == in_use ? " (in use)" : "");
        row_check("on", text, now.on[d], def.on[d], kHelp[d]);
        if (now.on[d] || now.strength[d] != def.strength[d]) {
            std::snprintf(text, sizeof(text), "%s Strength", d == ASST_STICK ? "Stick" : asst_device_name(d));
            ImGui::BeginDisabled(app.assist.override_on);
            row_slider("strength", text, now.strength[d], def.strength[d], 0.0f, 1.0f, "%.2fx", "Times the Aim Assist Strength at the top.");
            ImGui::EndDisabled();
        }
        if (d == ASST_STICK && now.on[d])
            row_check("snipers", "Stick Assist with Snipers", app.sniper_assist, SandboxSettings{}.aim_assist_snipers,
                      "Off, like the game: no stick assist with the Longbow, Kraber, Double Take and Charge Rifle, nor with the MGL, Thunderbolt and Archer. The other devices keep theirs.");
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    if (!app.assist.enabled && !g_look.only_changed) note("Aim Assist is off at the top, so it is off for every device.");
    if (reset_button("Devices", changes)) {
        now = def;
        app.sniper_assist            = usual.aim_assist_snipers;
        app.assist.override_on       = usual.aim_assist_override;
        app.assist.override_strength = usual.aim_assist_override_strength;
    }
}

void draw_aim_assist(SandboxApp& app) {
    draw_assist_devices(app);
    const TunePage page{TunePart::AimAssist, 0};
    const SandboxSettings def{};
    const int parts = app.tuning.changed_count(page);
    if (group_header("Aim Assist Parts", parts + (app.assist.overlay != def.aim_assist_overlay), true)) {
        if (!g_look.only_changed) note("For every device that is on above, with every gun. The overall strength is at the top. Flick Stick is never changed.");
        tune_rows(app, page, -1);
        row_check("overlay", "Show Assist Areas", app.assist.overlay, def.aim_assist_overlay, "Draws the areas around each target: inner = slowdown, outer = follow.");
        if (reset_button("Aim Assist Parts", parts + (app.assist.overlay != def.aim_assist_overlay))) {
            app.reset_tune(page);
            app.assist.overlay = def.aim_assist_overlay;
        }
    }
    const int speed = (app.assist.game_stick != def.game_stick_speeds) + (app.assist.stick.level != def.game_stick_level);
    if (group_header("Titanfall 2 Stick Speeds", speed, true)) {
        row_check("game_stick", "Use Titanfall 2's Stick Speeds", app.assist.game_stick, def.game_stick_speeds,
                  "Controller only. Your look stick then turns the view as fast as in the game. The stick settings of the Weighty Aim tab wait until you switch this off.");
        char names[LS_LEVELS][64];
        const char* list[LS_LEVELS];
        for (int i = 0; i < LS_LEVELS; ++i) {
            std::snprintf(names[i], sizeof(names[i]), "%d: %.0f deg/s%s", i + 1, ls_speed_of(i, 0)->yaw, i == LS_DEFAULT_LEVEL ? " (default)" : "");
            list[i] = names[i];
        }
        ImGui::BeginDisabled(!app.assist.game_stick);
        row_combo("stick_level", "Sensitivity", app.assist.stick.level, def.game_stick_level, list, LS_LEVELS, "The game's sensitivity steps, with the turn speed at the hip.");
        ImGui::EndDisabled();
        if (app.assist.game_stick && !g_look.only_changed) {
            const ls_speed* hip = ls_speed_of(app.assist.stick.level, 0);
            const ls_speed* aim = ls_speed_of(app.assist.stick.level, 1);
            char text[200];
            std::snprintf(text, sizeof(text), "Full push: %.0f deg/s sideways and %.0f up at the hip, %.0f and %.0f while aiming. Holding it adds up to %.0f at the hip.",
                          hip->yaw, hip->pitch, aim->yaw, aim->pitch, hip->extra_yaw);
            note(text);
        }
    }
}

void draw_look_rows(SandboxApp& app) {
    const SandboxSettings def{};
    row_slider("tilt", "Wall Run Camera Tilt", app.pilot_camera_tilt, def.pilot_camera_tilt, 0.0f, 1.0f, "%.2fx", "How far the view leans on a wall. 0 = level.");
    row_slider("slide_tilt", "Slide Camera Tilt", app.pilot_slide_tilt, def.pilot_slide_tilt, 0.0f, 1.0f, "%.2fx", "How far the view leans in a slide. 0 = level.");
}

// Opens a movement lesson, next to the settings it is about
void lesson_button(SandboxApp& app, const char* key) {
    const int  i = movement_lesson_index(key);
    const std::string label = std::string(movement_lesson(i).name) + " Lesson";
    if (ImGui::Button(label.c_str())) app.enter_lesson(i);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Watch the move, see it done right and wrong, then try it.\nYour settings come back when you leave.");
}

void draw_movement(SandboxApp& app) {
    if (app.parkour.active) {
        note("Parkour always moves by its own numbers. Leave it to change these.");
        return;
    }
    const SandboxSettings def{};
    const qm_preset_id_t preset = app.pilot_preset();
    if (!app.pilot_preset_active()) {
        char text[160];
        std::snprintf(text, sizeof(text), "You are moving with %s right now. The values here wait for Titanfall 2's movement.", qm_preset_label(app.qm_preset));
        note(text);
        if (ImGui::Button("Use Titanfall 2 Movement")) app.set_qm_preset(preset);
        ImGui::Spacing();
    }
    if (preset == QM_PRESET_TITANFALL2)
        row_check("movement_feedback", "Movement Feedback", app.movement_feedback, def.movement_feedback,
                  "Show wall kicks, boosts and slidehops above the speedometer. Tick 1 is first contact. Speed change covers the jump step.");
    draw_movement_tunes(app, preset);

    // Mantle
    const TunePage mantle{TunePart::Mantle, app.pilot_original_values ? 1 : 0};
    const bool near_top_shown = !app.pilot_original_values;
    const int mantle_changes = app.tuning.changed_count(mantle) + (near_top_shown && app.pilot_mantle_exact != def.pilot_mantle_exact);
    if (group_header("Mantle", mantle_changes, false)) {
        if (near_top_shown) {
            static const char* const names[] = {"Wall run first", "Like the game"};
            int pick = app.pilot_mantle_exact ? 1 : 0;
            if (row_combo("near_top", "Near a Wall Top", pick, def.pilot_mantle_exact ? 1 : 0, names, 2,
                          "Wall run first: you mantle when you face the wall, and wall run at an angle. Like the game: you mantle whenever you push within 50 degrees of the wall."))
                app.pilot_mantle_exact = pick == 1;
        }
        tune_rows(app, mantle, -1);
        if (reset_button("Mantle", mantle_changes)) {
            app.reset_tune(mantle);
            app.pilot_mantle_exact = def.pilot_mantle_exact;
        }
    }

    // Stim
    const TunePage stim{TunePart::Stim, 0};
    const int stim_changes = app.tuning.changed_count(stim);
    if (group_header("Stim", stim_changes, app.pilot_skill == PilotSkill::Stim)) {
        if (!g_look.only_changed) {
            note(app.pilot_skill == PilotSkill::Stim
                     ? "Press the grapple button to use it. Healing works in the 1v1 Duel; elsewhere you have no health to heal."
                     : "Choose Stim as the Skill at the top to use it.");
        }
        tune_rows(app, stim, -1);
        if (!g_look.only_changed) note("The Apex Course keeps its own best time for runs with Stim. Parkour never uses it.");
        if (reset_button("Stim", stim_changes)) app.reset_tune(stim);
    }

    // Grapple
    const TunePage grapple{TunePart::Grapple, 0};
    gr_params_t& gp = app.pilot_gr_params;
    const int own = (gp.cooldown_scale != def.pilot_grapple_recharge) + ((gp.hold_to_grapple != 0) != def.pilot_grapple_hold) +
                    (app.grapple_enabled != def.grapple_enabled) + (app.show_grapple_visuals != def.grapple_visuals) +
                    (app.grapple_ring_thickness != def.grapple_ring_thickness) + (app.grapple_ring_size != def.grapple_ring_size) +
                    (app.grapple_scenery_only != def.grapple_scenery_only);
    const int grapple_changes = app.tuning.changed_count(grapple) + own;
    if (group_header("Grapple", grapple_changes, false)) {
        if (app.pilot_skill != PilotSkill::Grapple && !g_look.only_changed) note("Choose Grapple as the Skill at the top to use it. Apex always has its own.");
        row_check("grapple", "Grapple", app.grapple_enabled, def.grapple_enabled, "Off: no grapple in Titanfall 2 and Apex movement. They share this switch.");
        row_slider("recharge", "Recharge Time", gp.cooldown_scale, def.pilot_grapple_recharge, 0.0f, 2.0f, gp.cooldown_scale > 0.0f ? "%.2fx" : "none, endless uses",
                   "0 = endless uses. 1 = the game's wait.");
        bool hold = gp.hold_to_grapple != 0;
        if (row_check("hold", "Hold to Grapple", hold, def.pilot_grapple_hold, "On: let go of the button to let go of the rope. Off: press again or crouch.")) gp.hold_to_grapple = hold ? 1 : 0;
        row_check("scenery", "Scenery Only", app.grapple_scenery_only, def.grapple_scenery_only, kSceneryOnlyHelp);
        row_check("visuals", "Grapple Aim Ring", app.show_grapple_visuals, def.grapple_visuals, "The ring turns green when something is in range. Shared with Apex. The rope always shows.");
        if (app.show_grapple_visuals || g_look.only_changed) {
            row_slider("ring_thickness", "Grapple Ring Thickness", app.grapple_ring_thickness, def.grapple_ring_thickness, kGrappleRingMin, kGrappleRingMaxThickness, "%.2fx",
                       kRingThicknessHelp);
            row_slider("ring_size", "Grapple Ring Size", app.grapple_ring_size, def.grapple_ring_size, kGrappleRingMin, kGrappleRingMaxSize, "%.2fx", kRingSizeHelp);
        }
        tune_rows(app, grapple, -1);
        if (!g_look.only_changed && !app.course_active()) lesson_button(app, "slingshot");
        if (reset_button("Grapple", grapple_changes)) {
            app.reset_tune(grapple);
            gp.cooldown_scale        = def.pilot_grapple_recharge;
            gp.hold_to_grapple       = def.pilot_grapple_hold ? 1 : 0;
            app.grapple_enabled      = def.grapple_enabled;
            app.show_grapple_visuals = def.grapple_visuals;
            app.grapple_ring_thickness = def.grapple_ring_thickness;
            app.grapple_ring_size      = def.grapple_ring_size;
            app.grapple_scenery_only = def.grapple_scenery_only;
        }
    }

    // Camera and HUD
    const int cam = (app.pilot_camera_tilt != def.pilot_camera_tilt) + (app.pilot_slide_tilt != def.pilot_slide_tilt);
    if (group_header("Camera & HUD", cam, false)) {
        draw_look_rows(app);
        if (!g_look.only_changed) {
            row_check("hud", "Pilot HUD", app.show_apex_hud, app.show_apex_hud, "Speed, wall time and jumps on screen. Choosing a movement switches it on again.");
        }
        if (reset_button("Camera", cam)) {
            app.pilot_camera_tilt = def.pilot_camera_tilt;
            app.pilot_slide_tilt  = def.pilot_slide_tilt;
        }
    }

    if (group_header("Advanced", app.pilot_original_values != def.pilot_original_values, false)) {
        static const char* const values[] = {"Like the game", "Original port attempt"};
        int pick = app.pilot_original_values ? 1 : 0;
        if (row_combo("values", "Movement Values", pick, def.pilot_original_values ? 1 : 0, values, 2, kPortAttemptHelp))
            app.set_pilot_original_values(pick == 1);
    }
    if (g_look.only_changed) return;
    ImGui::Spacing();
    note("Shared by all movements: Slide Boost, player height, tick rate and speed scale.");
    if (ImGui::Button("Open Quake Move")) app.linked_ui_tab = 1;
}

void draw_courses(SandboxApp& app) {
    const float w = ImGui::GetContentRegionAvail().x;
    auto go = [&](const char* label, const char* text) {
        const bool hit = ImGui::Button(label, ImVec2(w, 0.0f));
        note(text);
        ImGui::Spacing();
        return hit;
    };
    ImGui::SeparatorText("Go To");
    if (go("Pilot Course", "Slide ramp, wall runs, a climb with a mantle and a double-jump gap. Switches to Titanfall 2 movement.")) app.enter_pilot_course(false);
    if (go("Pilot Yard", "Open yard with two long walls, a round tower, a slide hill and a grapple line. Switches to Titanfall 2 movement.")) app.enter_pilot_course(true);
    if (go("Aiming Range", "Dummies to try the guns, the Smart Pistol and aim assist on. Your movement stays as it is.")) app.teleport(TeleportId::AimingRange);
}

void draw_unlimited_ammo(SandboxApp& app) {
    bool on = app.unlimited_ammo;
    if (row_check("unlimited", "Unlimited Ammo", on, SandboxSettings{}.unlimited_ammo,
                  "No gun or launcher runs out, reloads or overheats, and grenades need no recharge. Fire rate, bolt, charge, lock and throw stay as they are. "
                  "Drills, the trainer and the duel keep their limits, so best scores stay fair. The same switch is in the Sandbox tab and in the weapon list."))
        app.set_unlimited_ammo(on);
}

// Always on screen: what people reach for first
void draw_top(SandboxApp& app) {
    const SandboxSettings def{};
    if (!g_look.only_changed) draw_gun_picker(app);
    draw_unlimited_ammo(app);
    ImGui::BeginDisabled(app.parkour.active);
    const char* skills[static_cast<int>(PilotSkill::Count)];
    for (int i = 0; i < static_cast<int>(PilotSkill::Count); ++i) skills[i] = pilot_skill_name(static_cast<PilotSkill>(i));
    int skill = static_cast<int>(app.pilot_skill);
    if (row_combo("skill", "Skill", skill, def.pilot_skill, skills, static_cast<int>(PilotSkill::Count),
                  "What the grapple button does with Titanfall 2 movement. Stim: faster for a few seconds, and it heals you in the 1v1 Duel. Its settings are on the Movement page."))
        app.set_pilot_skill(static_cast<PilotSkill>(skill));
    ImGui::EndDisabled();
    for (int i = 0; i < Tuning::count(TunePart::AllGuns); ++i)
        if (Tuning::info(TunePart::AllGuns, i).group == 0) row_tune(app, {TunePart::AllGuns, 0}, i); // the others lead the Explosions page
    row_check("assist", "Aim Assist", app.assist.enabled, def.aim_assist, "With every gun, on the dummies and the duel bot. For a controller's stick as in Titanfall 2, and for touch and gyro in our own way. The Aim Assist page has a switch for each device. Mouse and trackpad start off.");
    ImGui::BeginDisabled(!app.assist.enabled || app.assist.override_on);
    row_slider("strength", "Aim Assist Strength", app.assist.strength, def.aim_assist_strength, 0.0f, ASST_MAX_STRENGTH, "%.2fx",
               "All enabled devices. 0 = off, 1 = normal, 10 = maximum. Ctrl-click to enter a precise value.", false);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(app.parkour.active); // it always moves by its own numbers
    row_check("free_look", "Look Around While Wall Running", app.wall_run_free_look, def.wall_run_free_look,
              "On: hold your move key and look anywhere, even straight back. Off, like the game: looking away from the run slows you down.");
    if (app.wall_run_free_look) {
        float percent = std::round(100.0f * app.wall_run_look_back_speed);
        if (row_slider("look_back", "Speed While Looking Back", percent, 100.0f * def.wall_run_look_back_speed, 10.0f, 100.0f, "%.0f%%",
                       "Our own addition, not in the game. How fast the run goes while you look straight back. Up to 45 degrees off the run you keep full speed."))
            app.wall_run_look_back_speed = std::round(percent) / 100.0f;
    }
    ImGui::EndDisabled();
}

void draw_tab_reset(SandboxApp& app) {
    const int n = app.titanfall_changes();
    if (n == 0) app.titanfall_ask_reset = false;
    ImGui::Checkbox("Show Only Changed", &app.titanfall_only_changed);
    char text[64];
    std::snprintf(text, sizeof(text), "Reset This Tab (%d)", n);
    if (!app.titanfall_ask_reset) {
        touch_same_line_or_wrap(ImGui::CalcTextSize(text).x + 2.0f * ImGui::GetStyle().FramePadding.x);
        ImGui::BeginDisabled(n == 0 || app.parkour.active);
        if (ImGui::Button(text)) app.titanfall_ask_reset = true;
        ImGui::EndDisabled();
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, kChangedColor);
    ImGui::TextWrapped("Set all %d changed values on every page of this tab back to their defaults?", n);
    ImGui::PopStyleColor();
    if (ImGui::Button("Yes, Reset All")) {
        app.reset_titanfall();
        app.titanfall_ask_reset = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Keep Them")) app.titanfall_ask_reset = false;
}

} // namespace

void draw_reset_everything(SandboxApp& app) {
    ImGui::PushID("reset_everything");
    if (!app.ask_reset_everything) {
        if (ImGui::Button("Reset Everything")) app.ask_reset_everything = true;
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, kChangedColor);
        ImGui::TextWrapped("Set every setting in every tab back to its default, with your keys and touch layout? Best times stay.");
        ImGui::PopStyleColor();
        if (ImGui::Button("Yes, Reset Everything")) {
            app.reset_all_defaults();
            app.ask_reset_everything = false;
        }
        touch_same_line_or_wrap(ImGui::CalcTextSize("Cancel").x + 2.0f * ImGui::GetStyle().FramePadding.x);
        if (ImGui::Button("Cancel")) app.ask_reset_everything = false;
    }
    ImGui::PopID();
}

void draw_port_attempt_notice(SandboxApp& app, bool apex) {
    if (app.parkour.active || !(apex ? app.apex_original_values : app.pilot_original_values)) return;
    ImGui::PushID("port_attempt");
    note("The original port attempt is on, so this feels different from the game.");
    if (ImGui::Button("Back to \"Like the game\"")) {
        if (apex) {
            app.apex_original_values = false;
            if (app.apex_preset_active()) app.set_qm_preset(app.apex_preset());
        } else {
            app.set_pilot_original_values(false);
        }
    }
    ImGui::Spacing();
    ImGui::PopID();
}

void draw_titanfall_link(SandboxApp& app, const char* label, TitanfallPage page) {
    if (ImGui::Button(label)) {
        app.linked_ui_tab  = kTitanfallTab;
        app.titanfall_page = static_cast<int>(page);
    }
}

const char* key_short_label(int scancode) {
    if (scancode == SDL_SCANCODE_LCTRL || scancode == SDL_SCANCODE_RCTRL) return "Ctrl";
    if (scancode == SDL_SCANCODE_LSHIFT || scancode == SDL_SCANCODE_RSHIFT) return "Shift";
    if (scancode == SDL_SCANCODE_SPACE) return "Space";
    const char* name = SDL_GetScancodeName(static_cast<SDL_Scancode>(scancode));
    return (name && name[0]) ? name : "?";
}

const char* action_key_label(const SandboxApp& app, int scancode) {
    return scancode == ControlBindings::kThrowKey && app.nades_usable() ? "no key" : key_short_label(scancode);
}

std::string drill_button_label(const SandboxApp& app) {
    return std::string(app.drill.active() ? "Restart" : "Start") + " Drill (" + action_key_label(app, app.input.bindings.bookmark_save) + ")###drill_start";
}

static const char* const kSlideBoost[] = {"No cooldown", "Classic"};

void draw_slide_boost(SandboxApp& app) {
    int pick = app.slide_boost_classic ? 1 : 0;
    if (ImGui::Combo("Slide Boost", &pick, kSlideBoost, 2)) app.slide_boost_classic = pick == 1;
    if (!app.qm_params.slide_enabled) ImGui::TextDisabled("This preset has no slide.");
    else if (app.slide_boost_classic) ImGui::TextDisabled("Speed boost from a sprint slide at most every %.1f s, like the game.", app.qm_params.slide_cooldown_sec);
    else                              ImGui::TextDisabled("Every new slide from a sprint gets the speed boost.");
}

void draw_movement_tunes(SandboxApp& app, qm_preset_id_t preset) {
    const TunePage page{TunePart::Movement, preset};
    const bool titanfall = preset == QM_PRESET_TITANFALL2 || preset == QM_PRESET_TITANFALL2_CLASSIC;
    if (!titanfall) begin_look(false);
    static constexpr int kOrder[2][QMT_GROUP_COUNT] = {
        {QMT_G_GROUND, QMT_G_JUMP, QMT_G_AIR, QMT_G_LURCH, QMT_G_SLIDE, QMT_G_DASH, QMT_G_BOUNCE, QMT_G_WALL},
        {QMT_G_WALL, QMT_G_GROUND, QMT_G_JUMP, QMT_G_SLIDE, QMT_G_AIR, QMT_G_LURCH, QMT_G_DASH, QMT_G_BOUNCE},
    };
    const bool any_way_def = SandboxSettings{}.slide_any_direction, classic_def = SandboxSettings{}.slide_boost_classic;
    ImGui::PushID(static_cast<int>(preset));
    for (int n = 0; n < QMT_GROUP_COUNT; ++n) {
        const int group = kOrder[titanfall][n];
        const Tally t = tally(app, page, group);
        const int gate = qmt_group_switch(group);
        // One switch for Titanfall 2 and Apex; the other movements with slides start them in any direction already
        const bool any_way = group == QMT_G_SLIDE && (preset == QM_PRESET_TITANFALL2 || preset == QM_PRESET_APEX_LEGENDS);
        const bool boost = group == QMT_G_SLIDE && titanfall; // the other tabs have their own dropdown for it
        const int changes = t.changed + (any_way && app.slide_any_direction != any_way_def) + (boost && app.slide_boost_classic != classic_def);
        if (t.shown == 0 || !group_header(qmt_group_name(group), changes, n < 2)) continue;
        if (boost) {
            int pick = app.slide_boost_classic ? 1 : 0;
            if (row_combo("slide_boost", "Slide Boost", pick, classic_def ? 1 : 0, kSlideBoost, 2,
                          "No cooldown: every new slide from a sprint gets the speed boost. Classic: at most one every 2 s, like the game. "
                          "One choice for all movements, also in the Quake Move and the Apex & Grapple tab."))
                app.slide_boost_classic = pick == 1;
        }
        if (any_way)
            row_check("any_way", "Slide In Any Direction", app.slide_any_direction, any_way_def,
                      "Our own addition, not in the games. On: run backwards or sideways and press crouch to slide that way, with the normal boost. Keep holding your move key and look anywhere. "
                      "Off, like the games: only forward, or when you land. Shared by Titanfall 2 and Apex.");
        if (gate >= 0 && Tuning::has(page, gate) && app.tuning.value(page, gate) < 0.5f && !g_look.only_changed) row_tune(app, page, gate); // the rest does nothing while it is off
        else tune_rows(app, page, group);
        if (group == QMT_G_WALL && preset == QM_PRESET_TITANFALL2 && !g_look.only_changed && !app.course_active()) {
            lesson_button(app, "crouch-kick");
            lesson_button(app, "wall-chain");
            lesson_button(app, "edge-boost");
        }
        if (group == QMT_G_SLIDE && preset == QM_PRESET_TITANFALL2 && !g_look.only_changed && !app.course_active()) lesson_button(app, "slide-hop");
        if (reset_button(qmt_group_name(group), changes)) {
            reset_group(app, page, group);
            if (any_way) app.slide_any_direction = any_way_def;
            if (boost) app.slide_boost_classic = classic_def;
        }
    }
    ImGui::PopID();
}

void draw_titanfall_tab(SandboxApp& app) {
    static constexpr UiTabItem kPages[] = {
        {static_cast<int>(TitanfallPage::Guns), "Guns"},           {static_cast<int>(TitanfallPage::SmartPistol), "Smart Pistol"},
        {static_cast<int>(TitanfallPage::Explosions), "Explosions"}, {static_cast<int>(TitanfallPage::Grenades), "Grenades"},
        {static_cast<int>(TitanfallPage::AimAssist), "Aim Assist"}, {static_cast<int>(TitanfallPage::Movement), "Movement"},
        {static_cast<int>(TitanfallPage::Courses), "Courses"},
    };
    ImGui::PushID("titanfall");
    begin_look(app.titanfall_only_changed);
    draw_port_attempt_notice(app, false);
    draw_top(app);
    draw_tab_reset(app);
    ImGui::Spacing();
    if (app.titanfall_only_changed) {
        // Everything that differs, all pages in one list
        const int gun = app.titanfall_gun;
        for (int i = 0; i < PG_GUN_COUNT; ++i) {
            if (app.tuning.changed_count({TunePart::Gun, i}) == 0 && (g_held == 0 || g_held_gun != i)) continue;
            ImGui::PushStyleColor(ImGuiCol_Text, kChangedColor);
            ImGui::TextUnformatted(pg_gun_get(i)->name);
            ImGui::PopStyleColor();
            app.titanfall_gun = i;
            const ImGuiID before = g_held;
            draw_guns(app);
            if (g_held != before) g_held_gun = g_held ? i : -1;
        }
        app.titanfall_gun = gun;
        draw_tilt_row(app);
        draw_smart_pistol(app);
        draw_explosions(app);
        draw_grenades(app);
        draw_aim_assist(app);
        draw_movement(app);
        const qm_preset_id_t other = app.pilot_original_values ? QM_PRESET_TITANFALL2 : QM_PRESET_TITANFALL2_CLASSIC;
        if (app.tuning.changed_count({TunePart::Movement, other}) + app.tuning.changed_count({TunePart::Mantle, app.pilot_original_values ? 0 : 1}) > 0)
            note("The other Movement Values have changes of their own. Switch to them under Movement, Advanced to see those.");
        if (app.titanfall_changes() == 0) note("Nothing is changed. Everything is at its default.");
        ImGui::PopID();
        return;
    }
    app.titanfall_page = draw_wrapping_tab_bar("TitanfallPages", kPages, static_cast<int>(TitanfallPage::Count), app.titanfall_page, app.touch_ui_active(), std::max(1.0f, app.ui_layout_scale));
    switch (static_cast<TitanfallPage>(app.titanfall_page)) {
    case TitanfallPage::SmartPistol: draw_smart_pistol(app); break;
    case TitanfallPage::Explosions:  draw_explosions(app); break;
    case TitanfallPage::Grenades:    draw_grenades(app); break;
    case TitanfallPage::AimAssist:   draw_aim_assist(app); break;
    case TitanfallPage::Movement:    draw_movement(app); break;
    case TitanfallPage::Courses:     draw_courses(app); break;
    default:                         draw_guns(app); break;
    }
    ImGui::PopID();
}

void draw_weapon_list(SandboxApp& app, int win_w, int win_h) {
    if (!app.weapon_list_open) return;
    const ImGuiStyle& st = ImGui::GetStyle();
    const float em = ImGui::GetFontSize(), w = static_cast<float>(win_w), h = static_cast<float>(win_h);
    const float width = std::min(w - 1.0f * em, 52.0f * em);
    const bool narrow = width < 44.0f * em; // name of the group above its weapons
    ImGui::SetNextWindowPos(ImVec2(0.5f * w, 0.5f * h), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f), ImVec2(width, h - 1.0f * em));
    ImGui::SetNextWindowBgAlpha(0.95f);
    bool open = true;
    if (ImGui::Begin("Weapons###weapon_list", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        const float label = narrow ? 0.0f : 7.5f * em;
        const int   cols = narrow ? 3 : 7; // the launchers are the longest group
        const float inner = ImGui::GetContentRegionMax().x; // less where a scroll bar takes some
        for (int group = 0; group <= kWeaponGroups; ++group) { // the last row is the grenades
            const bool nades = group == kWeaponGroups;
            if (group == 0) {
                bool on = app.unlimited_ammo;
                if (ImGui::Checkbox("Unlimited Ammo", &on)) app.set_unlimited_ammo(on);
            }
            if (nades && !app.nades_usable()) break;
            const char* title = nades ? "Grenades" : weapon_group_name(group);
            if (narrow) ImGui::SeparatorText(title);
            else {
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s", title);
            }
            const float left = st.WindowPadding.x + label;
            const float cell = (inner - left - static_cast<float>(cols - 1) * st.ItemSpacing.x) / static_cast<float>(cols);
            int n = 0;
            for (int i = 0; i < (nades ? static_cast<int>(GN_COUNT) : kWeaponCount); ++i) {
                const WeaponId id = static_cast<WeaponId>(i);
                if (!nades && weapon_group(id) != group) continue;
                if (n % cols > 0) ImGui::SameLine();
                else if (!narrow && n == 0) ImGui::SameLine(left);
                else if (!narrow) ImGui::SetCursorPosX(left);
                ++n;
                const bool now = nades ? i == app.nades.kind : id == app.current_weapon;
                if (now) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.50f, 0.16f, 1.0f));
                ImGui::PushID(nades ? 1000 + i : i);
                const char* name = nades ? gn_get(i)->name : weapon_short_name(id);
                const float height = ImGui::GetFrameHeight(), room = cell - 0.5f * em, text = ImGui::CalcTextSize(name).x;
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.2f * em, st.FramePadding.y));
                if (text > room) ImGui::SetWindowFontScale(std::max(0.6f, room / text)); // long names stay whole on a small screen
                const bool picked = ImGui::Button(name, ImVec2(cell, height));
                ImGui::SetWindowFontScale(1.0f);
                ImGui::PopStyleVar();
                if (picked) {
                    if (nades) app.select_nade(i);
                    else app.pick_weapon(id);
                    open = false;
                }
                ImGui::PopID();
                if (now) ImGui::PopStyleColor();
            }
        }
    }
    // A tap beside the list closes it too
    if (ImGui::IsMouseClicked(0) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && !ImGui::IsWindowAppearing()) open = false;
    ImGui::End();
    if (!open) app.weapon_list_open = false;
}

} // namespace sb
