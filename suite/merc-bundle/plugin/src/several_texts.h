// Skorbis Merc Bundle - every text of several mercenaries that stands on the screen: NPC menu, lists, question, page bar, tooltip.
// English only. The ONE place for them: another language needs a second set here and nothing else.
// %1, %2 ... = what Fill puts in. Chat lines stand where they are sent, names and types come from the game in the player's language.
#pragma once

#include <initializer_list>
#include <string>
#include <string_view>

namespace Txt {

// the menu of everybody who hires (several_menu.cpp); "talk", "cancel" and "Resurrect Name: price" are the game's own
inline constexpr char MenuResurrectAll[] = "Resurrect mercenaries (%1): %2";   // how many, price
inline constexpr char MenuOptions[]      = "mercenary options";
inline constexpr char OptionsTitle[]     = "Choose a mercenary option";
inline constexpr char OptionResurrect[]  = "resurrect mercenary";
inline constexpr char OptionHire[]       = "hire mercenary";
inline constexpr char OptionDismiss[]    = "dismiss mercenary";
// the same lists as menus of the game, with a controller
inline constexpr char PadRow[]           = "%1, level %2 %3";             // name, level, type
inline constexpr char PadRowDead[]       = "%1, level %2 %3, dead";
inline constexpr char PadResurrect[]     = "%1: %2";                      // name, price
inline constexpr char PadGearFalls[]     = "The gear goes to your inventory or to the ground.";
inline constexpr char PadWhoLeaves[]     = "Who leaves for the new one?";
inline constexpr char PadBack[]          = "back";

// the lists and the question (several_ui.cpp); a title has room for about 30 letters, a line below the rows for about 45
inline constexpr char ResurrectTitle[]   = "Resurrect Mercenary";
inline constexpr char DismissTitle[]     = "Dismiss Mercenary";
inline constexpr char WhoLeaves[]        = "Who leaves?";
inline constexpr char WhoLeavesFor[]     = "Who leaves for %1?";
inline constexpr char DismissName[]      = "Dismiss %1?";
inline constexpr char WearsNothing[]     = "This mercenary wears nothing.";
inline constexpr char AllTogether[]      = "All together:";
inline constexpr char Gold[]             = "%1 Gold";
inline constexpr char NoItems[]          = "no items";
inline constexpr char OneItem[]          = "1 item";
inline constexpr char Items[]            = "%1 items";
inline constexpr char DeadItems[]        = "Dead, %1";
inline constexpr char Dead[]             = "Dead";
inline constexpr char Cancel[]           = "Cancel";
inline constexpr char Yes[]              = "Yes";
inline constexpr char No[]               = "No";

// what happens to the gear of one who leaves (gear_keeper.cpp), two lines each
inline constexpr char GearToInventory[]  = "The gear goes to your inventory.";
inline constexpr char GearRestFalls[]    = "What does not fit falls to the ground.";
inline constexpr char HireKeepsGear[]    = "Its gear goes into your inventory. What does not fit falls to the ground.";   // 119 letters at most
inline constexpr char GearFalls[]        = "The gear falls to the ground";
inline constexpr char GearNextToYou[]    = "next to you.";
inline constexpr char GearIsDeleted[]    = "Careful: the game deletes the gear.";
inline constexpr char GearTakeItOff[]    = "Take it off first.";

// page bar, tooltip of a portrait, and the skill Unsummon
inline constexpr char DeadTitle[]        = "Mercenary - Dead";            // in place of "Mercenary" above the window
inline constexpr char DeadLocked[]       = "Resurrect to change gear";   // there for a moment after a click on the gear
inline constexpr char DeadLife[]         = "0 / %1";
inline constexpr char BarNumber[]        = "Merc %1 / %2";               // which one the window shows (his number in the list), how many he may have
inline constexpr char BarNumberName[]    = "Merc %1 / %2 - %3";
inline constexpr char BarNumberDead[]    = "Merc %1 / %2 - %3 (dead)";   // with a controller
inline constexpr char NotHired[]         = "Not hired";                  // a free place in the list
inline constexpr char LevelType[]        = "Level %1 %2";
inline constexpr char Life[]             = "Life: %1 / %2";
inline constexpr char TipPotion[]        = "Drop Potion on Portrait to Heal";
inline constexpr char TipRightClick[]    = "Right Click to Open Inventory";
inline constexpr char UnsummonName[]     = "Dismiss %1";

inline auto Fill(std::string_view text, std::initializer_list<std::string> values) -> std::string {
	std::string out;
	for (std::size_t i = 0; i < text.size(); ++i) {
		const std::size_t n = text[i] == '%' && i + 1 < text.size() ? static_cast<std::size_t>(text[i + 1] - '1') : values.size();
		if (n >= values.size()) { out += text[i]; continue; }
		out += *(values.begin() + n);
		++i;
	}
	return out;
}

}  // namespace Txt
