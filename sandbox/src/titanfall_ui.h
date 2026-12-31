#pragma once

#include "sandbox_app.h"

namespace sb {

inline constexpr int kTitanfallTab = 20; // ids of the other tabs: SandboxApp::requested_ui_tab

enum class TitanfallPage : int { Guns = 0, SmartPistol, Explosions, Grenades, AimAssist, Movement, Courses, Count };

// The "Titanfall 2" tab: pilot guns, Smart Pistol, aim assist, movement, grapple and the courses
void draw_reset_everything(SandboxApp& app); // above the tabs of the menu: a button, then a question
void draw_titanfall_tab(SandboxApp& app);

// "Movement Values" of Titanfall 2 and of Apex
inline constexpr const char* kPortAttemptHelp =
    "Original port attempt: our first try, made before we studied how the game works. Kept to compare. Each choice keeps its own changes.";

// While the original port attempt is chosen: one line that says so, and a button back to the game's movement. Else nothing
void draw_port_attempt_notice(SandboxApp& app, bool apex);

// Opens a movement lesson, next to the settings it is about
void lesson_button(SandboxApp& app, const char* key);

// All weapons by group, one tap each. Opened by the weapon button on touch screens and by a button in the tab
void draw_weapon_list(SandboxApp& app, int win_w, int win_h);

// The grapple's Scenery Only switch, in this tab and in Apex & Grapple
inline constexpr const char* kSceneryOnlyHelp =
    "Off: the hook also catches range dummies, the duel bot, the armoured targets and the moving boxes. Light ones come to you, you go to "
    "heavy ones. On: it flies past them. Drills, the trainer and Parkour are always scenery only. Shared with Apex.";

inline constexpr const char* kRingThicknessHelp = "How thick the line of the aim ring is. 2 = as thick as it once was. Only the look: the hook catches the same.";
inline constexpr const char* kRingSizeHelp = "How wide the aim ring is. 0.5 = half as wide. Only the look: the hook catches the same.";

// A button elsewhere in the menu that opens the tab at one of its pages. Changes no setting
void draw_titanfall_link(SandboxApp& app, const char* label, TitanfallPage page);

// Short name of a key
const char* key_short_label(int scancode);
// The same for a player's action: "no key" where that key throws a grenade instead
const char* action_key_label(const SandboxApp& app, int scancode);
// "Start Drill (J)" or "Restart Drill (J)", with the key that is bound
std::string drill_button_label(const SandboxApp& app);

// "Slide Boost", one choice for all movements: the same dropdown in the Quake Move and the Apex & Grapple tab
void draw_slide_boost(SandboxApp& app);

// The movement numbers of one preset, one foldable group after the other (also for the Quake Move tab)
void draw_movement_tunes(SandboxApp& app, qm_preset_id_t preset);

} // namespace sb
