// Skorbis UI Bundle - module "Stat Tooltips" (stat_tooltips.cpp).

// Character window (characterstatspanelhd.json, data mod widgets): the six value boxes Skorbis<Base>Text (Cast Speed, Hit
// Recovery, Block Recovery, Physical Resistance, Attack Speed, Movement Speed) with breakpoint tooltips, and tooltips on the
// attributes, resistances, Life / Mana / Stamina and Defense (sources per slot, skills / auras / curses by state, set bonuses,
// difficulty, block chance). Mercenary window: merc_tips.cpp uses the tooltip builders here.
// Values: the game's totals (native_stats.cpp) where it has them, item sums (SDK getItemDetails / getItemTooltip) for the parts.
// Charms: the rule of the charm page decides (page charms, inventory charms or both; charm_page.cpp).
// Weapon / animation tables: weapon_data.h, anim_frames.inc (vanilla 3.4.95032 = 3.3.93847).
// Console: skbp (totals), "skbp items" (every item to the log), "skbp states".

#include "bundle.h"
#include "settings_model.h"

#include <windows.h>

#include <atomic>

#include "weapon_data.h"

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <algorithm>
#include <cctype>
#include <tuple>
#include <string>
#include <vector>

#define SKORBIS_VERSION SKORBIS_BUNDLE_VERSION

// ---------------------------------------------------------------------------
// Services
// ---------------------------------------------------------------------------

// widgets, threads, events, inventory, items: shared services from bundle.h (filled in main.cpp).
static bool                            hasItemTooltip = false;

static const D2RL::InventoryService* inventory = nullptr;
static const D2RL::ItemService*      ItemSvc   = nullptr;

auto StatTipsItems() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {B("Character window", "stat_tooltips", "character", "true"), B("Mercenary window", "stat_tooltips", "mercenary", "true"),
		X("Breakpoints, stat sources, resistances, Life / Mana / Stamina,"), X("Defense, attack, spell and aura values in the tooltips."),
		X("Methods from MadMike, RuffnecKk and Buff HUD (MIT).")};
}

#define FIELD_END(Type, field) static_cast<uint32_t>(offsetof(Type, field) + sizeof(static_cast<Type*>(nullptr)->field))

// ---------------------------------------------------------------------------
// Stats and breakpoint tables
// ---------------------------------------------------------------------------

// ItemStatCost.txt ids (checked in vanilla 3.4.95032 itemstatcost.txt)
static constexpr uint32_t StatPhysResist  = 36;  // damageresist ("Physical Damage Received Reduced by X%")
static constexpr uint32_t StatAttackSpeed = 93;  // item_fasterattackrate
static constexpr uint32_t StatMoveSpeed   = 96;  // item_fastermovevelocity
static constexpr uint32_t StatHitRecovery = 99;  // item_fastergethitrate
static constexpr uint32_t StatBlockRate   = 102; // item_fasterblockrate
static constexpr uint32_t StatCastRate    = 105; // item_fastercastrate

struct Totals {
	int castRate    = 0;
	int hitRecovery = 0;
	int blockRate   = 0;
	int physResist  = 0;
	int attackSpeed = 0;
	int moveSpeed   = 0;
	int itemCount   = 0; // items that count
	int skipped     = 0; // items read but not counted
	int offhandIas  = 0; // IAS of a weapon in the left hand (not counted in attackSpeed)
	int rightWeaponIas = 0; // IAS on the right-hand weapon itself (part of attackSpeed)
	uint32_t rightCode = 0; // base code of the item in the right hand (body location 4), 0 = empty
	uint32_t leftCode  = 0; // base code of the item in the left hand (body location 5), 0 = empty
	uint32_t torsoCode = 0; // base code of the body armor (body location 3), 0 = empty
};

// A breakpoint table: required % for each step; frames = firstFrames - step.
struct Table {
	const int* required;
	int        count;
	int        firstFrames;
};

#define TABLE(name, first, ...) \
	static constexpr int name##Values[] = { __VA_ARGS__ }; \
	static constexpr Table name { name##Values, static_cast<int>(sizeof(name##Values) / sizeof(int)), first };

// Faster Cast Rate
TABLE(AmaFcr, 19, 0, 7, 14, 22, 32, 48, 68, 99, 152)
TABLE(AssFcr, 16, 0, 8, 16, 27, 42, 65, 102, 174)
TABLE(BarFcr, 13, 0, 9, 20, 37, 63, 105, 200)
TABLE(DruFcr, 18, 0, 4, 10, 19, 30, 46, 68, 99, 163)
TABLE(NecFcr, 15, 0, 9, 18, 30, 48, 75, 125)   // Necromancer, Paladin, Warlock
TABLE(SorFcr, 13, 0, 9, 20, 37, 63, 105, 200)
// Faster Hit Recovery
TABLE(AmaFhr, 11, 0, 6, 13, 20, 32, 52, 86, 174, 600)
TABLE(BarFhr, 9, 0, 7, 15, 27, 48, 86, 200)    // Barbarian, Assassin, Paladin
TABLE(DruFhr, 13, 0, 3, 7, 13, 19, 29, 42, 63, 99, 174, 456)
TABLE(NecFhr, 13, 0, 5, 10, 16, 26, 39, 56, 86, 152, 377) // Necromancer, Warlock
TABLE(SorFhr, 15, 0, 5, 9, 14, 20, 30, 42, 60, 86, 142, 280)
// Faster Block Rate
TABLE(AmaFbr, 17, 0, 4, 6, 11, 15, 23, 29, 40, 56, 80, 120, 200, 480)
TABLE(AssFbr, 5, 0, 13, 32, 86, 600)           // Assassin, Paladin
TABLE(BarFbr, 7, 0, 9, 20, 42, 86, 280)
TABLE(DruFbr, 11, 0, 6, 13, 20, 32, 52, 86, 174, 600) // Druid, Necromancer, Warlock
TABLE(SorFbr, 9, 0, 7, 15, 27, 48, 86, 200)

// weapon-dependent tables and extra cases (same values as the Skorbis Wiki Character tab)
TABLE(DruFhrSwing, 14, 0, 3, 7, 13, 19, 29, 42, 63, 99, 174, 456)  // Druid human form, one-handed swinging weapon
TABLE(PalFhrSpear, 13, 0, 3, 7, 13, 20, 32, 48, 75, 120, 280)      // Paladin with a spear or staff type weapon
TABLE(WbrFcr, 16, 0, 7, 15, 26, 40, 63, 99, 163)                   // Werebear
TABLE(WwfFcr, 16, 0, 6, 14, 26, 40, 60, 95, 157)                   // Werewolf
TABLE(WbrFhr, 13, 0, 5, 10, 16, 24, 37, 54, 86, 152, 360)
TABLE(WwfFhr, 7, 0, 9, 20, 42, 86, 280)
TABLE(WbrFbr, 12, 0, 5, 10, 16, 27, 40, 65, 109, 223)
TABLE(WwfFbr, 9, 0, 7, 15, 27, 48, 86, 200)
TABLE(SorLtnFcr, 19, 0, 7, 15, 23, 35, 52, 78, 117, 194)           // Lightning and Chain Lightning
TABLE(PalHolyFbr, 2, 0, 86)                                         // Paladin with Holy Shield active

struct ClassInfo {
	const char*  name; // as shown in the Character window (English)
	const Table* fcr;
	const Table* fhr;
	const Table* fbr;
	const char*  animCode;      // animdata.d2 class code
	const char*  offhandMode;   // dual-wield off-hand attack mode (Barbarian S3, Assassin S4), nullptr = no dual wield
	bool         lateStart;     // Amazon/Sorceress: standard attack starts 1-2 frames into the animation
};

static constexpr ClassInfo Classes[] = {
	{ "Amazon", &AmaFcr, &AmaFhr, &AmaFbr, "AM", nullptr, true },
	{ "Assassin", &AssFcr, &BarFhr, &AssFbr, "AI", "S4", false },
	{ "Barbarian", &BarFcr, &BarFhr, &BarFbr, "BA", "S3", false },
	{ "Druid", &DruFcr, &DruFhr, &DruFbr, "DZ", nullptr, false },
	{ "Necromancer", &NecFcr, &NecFhr, &DruFbr, "NE", nullptr, false },
	{ "Paladin", &NecFcr, &BarFhr, &AssFbr, "PA", nullptr, false },
	{ "Sorceress", &SorFcr, &SorFhr, &SorFbr, "SO", nullptr, true },
	{ "Warlock", &NecFcr, &NecFhr, &DruFbr, "WK", nullptr, false },
};

// ---------------------------------------------------------------------------
// Tooltip text helpers
// ---------------------------------------------------------------------------

// Colour codes: D2R tooltips use U+E07E (UTF-8 EE 81 BE) plus one character,
// e.g. "\xEE\x81\xBE1" = red. Classic "ÿc" codes (UTF-8 C3 BF 'c', or byte FF
// 'c') are recognised too. Returns the length of a code at pos, or 0; the
// colour character is the last byte of the code.
static auto ColourCodeAt(const std::string& text, size_t pos) -> size_t {
	const auto byte = [&](size_t i) -> unsigned char { return i < text.size() ? static_cast<unsigned char>(text[i]) : 0; };
	if (byte(pos) == 0xEE && byte(pos + 1) == 0x81 && byte(pos + 2) == 0xBE && pos + 3 < text.size()) {
		return 4;
	}
	if (byte(pos) == 0xC3 && byte(pos + 1) == 0xBF && byte(pos + 2) == 'c' && pos + 3 < text.size()) {
		return 4;
	}
	if (byte(pos) == 0xFF && byte(pos + 1) == 'c' && pos + 2 < text.size()) {
		return 3;
	}
	return 0;
}

static auto StripColours(const std::string& text) -> std::string {
	std::string out;
	out.reserve(text.size());
	for (size_t pos = 0; pos < text.size();) {
		const size_t code = ColourCodeAt(text, pos);
		if (code > 0) {
			pos += code;
			continue;
		}
		out += text[pos];
		++pos;
	}
	return out;
}

static bool tooltipColoursSeen = false;

// True if a "Required ..." line of the raw tooltip is red (colour code 1),
// which is how the game marks a requirement the character does not meet.
static auto RequirementUnmet(const std::string& raw) -> bool {
	size_t lineStart = 0;
	while (lineStart <= raw.size()) {
		size_t lineEnd = raw.find('\n', lineStart);
		if (lineEnd == std::string::npos) {
			lineEnd = raw.size();
		}
		const std::string line = raw.substr(lineStart, lineEnd - lineStart);
		char colour = 0;
		for (size_t pos = 0; pos < line.size();) {
			const size_t code = ColourCodeAt(line, pos);
			if (code > 0) {
				tooltipColoursSeen = true;
				colour = line[pos + code - 1];
				pos += code;
				continue;
			}
			if (line.compare(pos, 9, "Required ") == 0) {
				if (colour == '1') {
					return true;
				}
				break;
			}
			++pos;
		}
		lineStart = lineEnd + 1;
	}
	return false;
}

// Sums every "+NN% <phrase>" in a tooltip text (colour codes stripped).
static auto SumPercent(const std::string& text, const char* phrase) -> int {
	int    total  = 0;
	size_t search = 0;
	const size_t phraseLength = std::strlen(phrase);
	while (true) {
		const size_t at = text.find(phrase, search);
		if (at == std::string::npos) {
			break;
		}
		search = at + phraseLength;
		size_t pos = at;
		while (pos > 0 && text[pos - 1] == ' ') {
			--pos;
		}
		if (pos == 0 || text[pos - 1] != '%') {
			continue;
		}
		--pos;
		const size_t digitsEnd = pos;
		while (pos > 0 && text[pos - 1] >= '0' && text[pos - 1] <= '9') {
			--pos;
		}
		if (pos == digitsEnd) {
			continue;
		}
		int value = std::atoi(text.substr(pos, digitsEnd - pos).c_str());
		if (pos > 0 && text[pos - 1] == '-') {
			value = -value;
		}
		total += value;
	}
	return total;
}

// Sums every "<phrase>NN%" in a tooltip text (number after the phrase).
// "Damage Reduced by 7" without % is the flat reduction and is skipped.
static auto SumPercentAfter(const std::string& text, const char* phrase) -> int {
	int    total  = 0;
	size_t search = 0;
	const size_t phraseLength = std::strlen(phrase);
	while (true) {
		const size_t at = text.find(phrase, search);
		if (at == std::string::npos) {
			break;
		}
		size_t pos = at + phraseLength;
		search     = pos;
		bool negative = false;
		if (pos < text.size() && (text[pos] == '-' || text[pos] == '+')) {
			negative = text[pos] == '-';
			++pos;
		}
		const size_t digitsStart = pos;
		while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
			++pos;
		}
		if (pos == digitsStart || pos >= text.size() || text[pos] != '%') {
			continue;
		}
		const int value = std::atoi(text.substr(digitsStart, pos - digitsStart).c_str());
		total += negative ? -value : value;
	}
	return total;
}

// For the log: printable ASCII as is, line breaks as " | ", other bytes as \xNN.
static auto Escape(const std::string& text) -> std::string {
	std::string out;
	char hex[8] {};
	for (const char c : text) {
		const auto byte = static_cast<unsigned char>(c);
		if (byte == '\n') {
			out += " | ";
		} else if (byte >= 0x20 && byte < 0x7F) {
			out += c;
		} else {
			std::snprintf(hex, sizeof(hex), "\\x%02X", byte);
			out += hex;
		}
	}
	return out;
}

static auto CodeText(uint32_t code) -> std::string {
	std::string out;
	for (int i = 0; i < 4; ++i) {
		const char c = static_cast<char>((code >> (8 * i)) & 0xFF);
		if (c > ' ' && c < 0x7F) {
			out += c;
		}
	}
	return out;
}

// ---------------------------------------------------------------------------
// Reading items
// ---------------------------------------------------------------------------

static auto AddStat(Totals& totals, uint32_t statId, int value) noexcept -> void {
	switch (statId) {
	case StatCastRate: totals.castRate += value; break;
	case StatHitRecovery: totals.hitRecovery += value; break;
	case StatBlockRate: totals.blockRate += value; break;
	case StatPhysResist: totals.physResist += value; break;
	case StatAttackSpeed: totals.attackSpeed += value; break;
	case StatMoveSpeed: totals.moveSpeed += value; break;
	default: break;
	}
}

static auto ReadTooltip(const D2RL::PluginContext* context, D2RL::ItemHandle item, std::string& text) -> bool {
	if (!hasItemTooltip) {
		return false;
	}
	uint32_t required = 0;
	if (ItemSvc->getItemTooltip(context, item, nullptr, 0, &required) != D2RL::Items::Result::BufferTooSmall || required == 0) {
		return false;
	}
	std::vector<char> buffer(required + 1, '\0');
	if (ItemSvc->getItemTooltip(context, item, buffer.data(), static_cast<uint32_t>(buffer.size()), &required) != D2RL::Items::Result::Success) {
		return false;
	}
	text.assign(buffer.data());
	return true;
}

// One line of "skbp items".
struct ItemReport {
	std::uint32_t runtimeId = 0;  // native unit id (per-item stats through the game)
	std::string where;
	std::string code;
	const char* status = "";
	Totals      own {};
	std::string tooltip;
};

static auto Max(int a, int b) -> int {
	return a > b ? a : b;
}

// Returns true if the item counts. ownOut receives the item's own values.
static auto AddItem(const D2RL::PluginContext* context, D2RL::ItemHandle item, const std::string& where, Totals& totals,
	std::vector<ItemReport>* report, Totals* ownOut = nullptr) -> bool {
	ItemReport entry;
	entry.where = where;

	D2RL::Items::ItemInfo info { .structSize = D2RL::Items::ItemInfoSize };
	const bool haveInfo = ItemSvc->getItemInfo(context, item, &info) == D2RL::Items::Result::Success;
	if (haveInfo) {
		entry.code = CodeText(info.code);
		entry.runtimeId = info.runtimeId;
	}
	std::string raw;
	const bool haveTooltip = ReadTooltip(context, item, raw);
	entry.tooltip = raw;

	const auto skip = [&](const char* reason) {
		totals.skipped += 1;
		entry.status = reason;
		if (report != nullptr) {
			report->push_back(entry);
		}
	};

	if (haveInfo && info.maximumDurability > 0 && info.durability <= 0) {
		skip("skipped: broken");
		return false;
	}
	if (haveTooltip && RequirementUnmet(raw)) {
		skip("skipped: requirements not met");
		return false;
	}

	Totals own {};
	D2RL::Items::ItemDetails details { .structSize = D2RL::Items::ItemDetailsSize };
	if (ItemSvc->getItemDetails(context, item, &details, nullptr, 0) != D2RL::Items::Result::Success) {
		skip("skipped: no item details");
		return false;
	}
	std::vector<D2RL::Items::ItemStatValue> stats(details.statCount);
	if (details.statCount > 0) {
		if (ItemSvc->getItemDetails(context, item, &details, stats.data(), static_cast<uint32_t>(stats.size())) != D2RL::Items::Result::Success) {
			skip("skipped: no item stats");
			return false;
		}
		for (uint32_t i = 0; i < details.statCount && i < stats.size(); ++i) {
			AddStat(own, stats[i].statId, stats[i].value);
		}
	}

	// Filled sockets: the tooltip also shows what the socketed gems, runes and
	// jewels add, so take the larger value per stat.
	// runewords too - their stats are not in the item-owned lists and a completed runeword
	// reports no socketed items (Plague in Scissors Suwayyah: IAS 0 before).
	const bool runeword = (details.flags & D2RL::Items::ItemDetailRuneword) != 0;
	if (haveInfo && haveTooltip && (info.socketedItemCount > 0 || runeword)) {
		const std::string text = StripColours(raw);
		own.castRate    = Max(own.castRate, SumPercent(text, "Faster Cast Rate"));
		own.hitRecovery = Max(own.hitRecovery, SumPercent(text, "Faster Hit Recovery"));
		own.blockRate   = Max(own.blockRate, SumPercent(text, "Faster Block Rate"));
		own.attackSpeed = Max(own.attackSpeed, SumPercent(text, "Increased Attack Speed"));
		own.moveSpeed   = Max(own.moveSpeed, SumPercent(text, "Faster Run/Walk"));
		const int pdr = SumPercentAfter(text, "Damage Reduced by ") + SumPercentAfter(text, "Damage Received Reduced by ")
			- SumPercentAfter(text, "Damage Received Increased by ");
		own.physResist = Max(own.physResist, pdr);
	}

	// the game's own per-item values win when they can be read (sockets and runewords included). The
	// tooltip route fails while an item is on the cursor, which dropped Plague's IAS from the Attack Speed box.
	if (haveInfo && info.runtimeId != 0) {
		std::int32_t v = 0;
		if (NativeItemStat(info.runtimeId, StatCastRate, v)) own.castRate = v;
		if (NativeItemStat(info.runtimeId, StatHitRecovery, v)) own.hitRecovery = v;
		if (NativeItemStat(info.runtimeId, StatBlockRate, v)) own.blockRate = v;
		if (NativeItemStat(info.runtimeId, StatPhysResist, v)) own.physResist = v;
		if (NativeItemStat(info.runtimeId, StatAttackSpeed, v)) own.attackSpeed = v;
		if (NativeItemStat(info.runtimeId, StatMoveSpeed, v)) own.moveSpeed = v;
	}

	totals.castRate += own.castRate;
	totals.hitRecovery += own.hitRecovery;
	totals.blockRate += own.blockRate;
	totals.physResist += own.physResist;
	totals.attackSpeed += own.attackSpeed;
	totals.moveSpeed += own.moveSpeed;
	totals.itemCount += 1;

	if (report != nullptr) {
		entry.status = "counted";
		entry.own    = own;
		report->push_back(entry);
	}
	if (ownOut != nullptr) {
		*ownOut = own;
	}
	return true;
}

static auto FindWeapon(uint32_t code) -> const WeaponData* {
	if (code == 0) {
		return nullptr;
	}
	const std::string text = CodeText(code);
	for (const WeaponData& weapon : Weapons) {
		if (text == weapon.code) {
			return &weapon;
		}
	}
	return nullptr;
}

// Every vanilla charm base (itemtypes.txt types with Equiv "char"): small, large, grand
// and the crafted sunder charm of RotW (Renewed sunder charms).
static constexpr uint32_t CharmCodes[] = {
	D2RL::Items::MakeItemCode("cm1"), D2RL::Items::MakeItemCode("cm2"), D2RL::Items::MakeItemCode("cm3"),
	D2RL::Items::MakeItemCode("cs2"),
};

struct CharmEntry {
	D2RL::ItemHandle         handle;
	D2RL::Items::ItemContainer container;
};

static auto __cdecl CollectCharm(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void* userData) noexcept -> D2RL::Inventory::IterationAction {
	auto* charms = static_cast<std::vector<CharmEntry>*>(userData);
	if (item == nullptr || charms == nullptr) {
		return D2RL::Inventory::IterationAction::Continue;
	}
	// The charm page only holds charms, so every item there counts. In the
	// normal grid only the charm bases in CharmCodes are charms.
	bool isCharm = item->container == D2RL::Items::ItemContainer::CustomPage;
	if (item->container == D2RL::Items::ItemContainer::Inventory) {
		for (const uint32_t code : CharmCodes) {
			if (item->code == code) {
				isCharm = true;
				break;
			}
		}
	}
	if (isCharm) {
		try {
			charms->push_back({ item->handle, item->container });
		} catch (...) {
			return D2RL::Inventory::IterationAction::Stop;
		}
	}
	return D2RL::Inventory::IterationAction::Continue;
}

static const char* lastCharmRule = "inventory grid";

static auto ReadTotals(const D2RL::PluginContext* context, Totals& totals, std::vector<ItemReport>* report) -> bool {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (inventory->getLocalPlayer(context, &player) != D2RL::Inventory::Result::Success) {
		return false;
	}
	// Body locations 1-10: head, neck, torso, right hand, left hand, right ring,
	// left ring, belt, feet, gloves. 11/12 are the inactive weapon set.
	char where[32] {};
	for (int32_t location = 1; location <= 10; ++location) {
		D2RL::ItemHandle item = D2RL::InvalidItemHandle;
		if (inventory->getEquippedItem(context, player, location, &item) == D2RL::Inventory::Result::Success && item != D2RL::InvalidItemHandle) {
			std::snprintf(where, sizeof(where), "equipped %d", location);
			D2RL::Items::ItemInfo info { .structSize = D2RL::Items::ItemInfoSize };
			const uint32_t code = ItemSvc->getItemInfo(context, item, &info) == D2RL::Items::Result::Success ? info.code : 0;
			if (location == 3) {
				totals.torsoCode = code;
			} else if (location == 4) {
				totals.rightCode = code;
			} else if (location == 5) {
				totals.leftCode = code;
			}
			Totals own {};
			const bool counted = AddItem(context, item, where, totals, report, &own);
			// IAS on a weapon only speeds up that weapon's own attack: the left
			// weapon's IAS is kept apart (used for the off-hand attack only).
			if (counted && location == 4 && FindWeapon(code) != nullptr) {
				totals.rightWeaponIas = own.attackSpeed;
			}
			if (counted && location == 5 && FindWeapon(code) != nullptr && own.attackSpeed != 0) {
				totals.attackSpeed -= own.attackSpeed;
				totals.offhandIas = own.attackSpeed;
			}
		}
	}

	std::vector<CharmEntry> charms;
	const D2RL::Inventory::ItemFilter filter {
		.structSize    = D2RL::Inventory::ItemFilterSize,
		.containerMask = D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::Inventory)
			| D2RL::Items::ContainerBit(D2RL::Items::ItemContainer::CustomPage),
	};
	if (inventory->forEachInventoryItem(context, player, &filter, CollectCharm, &charms) != D2RL::Inventory::Result::Success) {
		return true;
	}
	// Charm Inventory on (or its page held by us) = page charms (+ inventory charms when it allows them), off = the vanilla rule
	const bool pageOn = CharmInventoryPageCounts();
	const bool gridOn = !pageOn || CharmInventoryCountsInventory();
	lastCharmRule = pageOn ? (gridOn ? "charm page + inventory grid" : "charm page") : "inventory grid";
	for (const CharmEntry& charm : charms) {
		const bool inPage = charm.container == D2RL::Items::ItemContainer::CustomPage;
		const char* place = inPage ? "charm page" : "inventory grid";
		if (inPage ? pageOn : gridOn) {
			AddItem(context, charm.handle, place, totals, report);
		} else {
			totals.skipped += 1;
			if (report != nullptr) {
				ItemReport entry;
				entry.where  = place;
				entry.status = "skipped: inactive charm";
				D2RL::Items::ItemInfo info { .structSize = D2RL::Items::ItemInfoSize };
				if (ItemSvc->getItemInfo(context, charm.handle, &info) == D2RL::Items::Result::Success) {
					entry.code = CodeText(info.code);
				}
				report->push_back(entry);
			}
		}
	}
	return true;
}

// ---------------------------------------------------------------------------
// Character window
// ---------------------------------------------------------------------------

static constexpr const char* PanelName = "CharacterStatsPanel";

static auto FindClass(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel) -> const ClassInfo* {
	D2RL::Widgets::WidgetHandle info = D2RL::Widgets::InvalidHandle;
	if (widgets->findWidget(context, panel, "FullClassInfo", &info) != D2RL::Widgets::Result::Success) {
		return nullptr;
	}
	char     text[256] {};
	uint32_t required = 0;
	if (widgets->getText(context, info, text, sizeof(text), &required) != D2RL::Widgets::Result::Success) {
		return nullptr;
	}
	const std::string line(text);
	for (const ClassInfo& entry : Classes) {
		if (line.find(entry.name) != std::string::npos) {
			return &entry;
		}
	}
	return nullptr;
}


// Builds the hover text for one breakpoint stat.
// skill names in the extra breakpoint lines use the skills colour (orange), the rest stays white.
static constexpr const char* SkillLabelWerebear   = "\xEE\x81\xBE" "8Werebear\xEE\x81\xBE" "0";
static constexpr const char* SkillLabelWerewolf   = "\xEE\x81\xBE" "8Werewolf\xEE\x81\xBE" "0";
static constexpr const char* SkillLabelHolyShield = "With \xEE\x81\xBE" "8Holy Shield\xEE\x81\xBE" "0";
static constexpr const char* SkillLabelLightning  = "\xEE\x81\xBE" "8Lightning\xEE\x81\xBE" "0, \xEE\x81\xBE" "8Chain Lightning\xEE\x81\xBE" "0";
struct Variant {
	const char*  label;
	const Table* table;
};

static auto StepOf(int value, const Table* table) -> int {
	int step = 0;
	for (int i = 0; i < table->count; ++i) {
		if (value >= table->required[i]) {
			step = i;
		}
	}
	return step;
}

static bool pdrFromGame = false;  // Physical Resistance is the game's total (native stats), not the item sum
static bool ratesFromGame = false;  // FCR/FHR/FBR/FRW boxes use the game's totals
static constexpr const char* GameFooter  = "\n(game total: items, charms, set bonuses and active effects)";
static constexpr const char* ItemsFooter = "\n(Skills, Auras and Curses not counted)";
static constexpr const char* SkillsFooter = "\n(items plus active skills and auras; breakpoints in item IAS)";

// skill/aura IAS (stat 68 attackrate: Burst of Speed, Fanaticism, Frenzy ...) adds 1:1 to EIAS.
static int skillIas  = 0;
static int skillMove = 0;  // stat 67 velocitypercent (Burst of Speed, Vigor, Frenzy ...)
static bool skillsFromGame = false;

// ---- tooltips: Maxroll style with the game's colour codes ----------------
// Colour code = U+E07E + one char (same as item tooltips). A colour carries over to the next line, so every line
// starts with its own code. The game centres tooltip lines and drops leading spaces.
static const std::string CWhite  = "\xEE\x81\xBE" "0";
static const std::string CRed    = "\xEE\x81\xBE" "1";
static const std::string CGreen  = "\xEE\x81\xBE" "2";
static const std::string CBlue   = "\xEE\x81\xBE" "3";
static const std::string CGold   = "\xEE\x81\xBE" "4";
static const std::string CGrey   = "\xEE\x81\xBE" "5";
static const std::string COrange = "\xEE\x81\xBE" "8";
static const std::string CYellow = "\xEE\x81\xBE" "9";
static const std::string Bullet  = "\xE2\x80\xA2 ";
static const std::string Dot     = " \xC2\xB7 ";

static const char* valueUnit = "%";  // "%" for most stats, "" for attributes (set around one tooltip build)

static auto Pct(int value) -> std::string {
	char text[16] {};
	std::snprintf(text, sizeof(text), "%+d%s", value, valueUnit);
	return text;
}

static auto Num(int value) -> std::string {
	return std::to_string(value);
}

static auto ValueColour(int value) -> const std::string& {
	return value < 0 ? CRed : CBlue;
}

// One source of a stat: an equipped slot, charms, or a skill/aura/set bonus.
struct Part {
	std::string label;
	int         value = 0;
	std::string note;
};

// Item sources per stat, filled by Refresh from the item report (UI thread only).
struct ItemSources {
	std::vector<Part> cast, hit, block, pdr, ias, frw;
};
static ItemSources itemSources;

static auto SlotLabel(const std::string& where) -> std::string {
	static const char* const Names[] = { "", "Helmet", "Amulet", "Armor", "Main-Hand", "Off-Hand", "Main-Ring", "Off-Ring", "Belt", "Boots", "Gloves" };
	if (where.rfind("equipped ", 0) == 0) {
		const int location = std::atoi(where.c_str() + 9);
		if (location >= 1 && location <= 10) {
			return Names[location];
		}
	}
	return "Charms";
}

static auto AddPart(std::vector<Part>& parts, const std::string& label, int value, const std::string& note = std::string()) -> void {
	if (value == 0) {
		return;
	}
	for (Part& part : parts) {
		if (part.label == label && part.note == note) {
			part.value += value;
			return;
		}
	}
	parts.push_back({ label, value, note });
}

static auto BuildItemSources(const std::vector<ItemReport>& report) -> void {
	itemSources = ItemSources {};
	for (const ItemReport& entry : report) {
		if (std::strcmp(entry.status, "counted") != 0) {
			continue;
		}
		const std::string label = SlotLabel(entry.where);
		AddPart(itemSources.cast, label, entry.own.castRate);
		AddPart(itemSources.hit, label, entry.own.hitRecovery);
		AddPart(itemSources.block, label, entry.own.blockRate);
		AddPart(itemSources.pdr, label, entry.own.physResist);
		AddPart(itemSources.ias, label, entry.own.attackSpeed);
		AddPart(itemSources.frw, label, entry.own.moveSpeed);
	}
}

static auto SumParts(const std::vector<Part>& parts) -> int {
	int sum = 0;
	for (const Part& part : parts) {
		sum += part.value;
	}
	return sum;
}

// Item lines: two per line when neither has a note.
static auto ItemLines(const std::vector<Part>& parts) -> std::string {
	std::string out;
	bool open = false;
	for (const Part& part : parts) {
		std::string one = CGold + part.label + ": " + ValueColour(part.value) + Pct(part.value);
		if (!part.note.empty()) {
			one += CGrey + " (" + part.note + ")";
		}
		if (open && part.note.empty()) {
			out += CGrey + Dot + one;
			open = false;
		} else {
			out += "\n" + one;
			open = part.note.empty();
		}
	}
	return out;
}

// States that change the stats in the boxes (generated from vanilla 3.4.95032 skills.txt aurastat/passivestat +
// states.txt + skilldesc names). Mask bits = position of the stat in StatBits.
struct StateSource {
	int         state;
	const char* name;
	int         mask;
};
static constexpr StateSource StateSources[] = {
	{ 3, "Resist Fire", 0x880 },
	{ 4, "Resist Cold", 0x2200 },
	{ 5, "Resist Lightning", 0x1100 },
	{ 8, "Salvation", 0x380 },
	{ 9, "Amplify Damage", 0x1 },
	{ 10, "Frozen Armor", 0x100000 },
	{ 13, "Blaze", 0x2 },
	{ 15, "Concentration", 0x100000 },
	{ 20, "Chilling Armor", 0x100000 },
	{ 22, "Slowed", 0x2 },
	{ 24, "Slowed", 0x2 },
	{ 26, "Shout", 0x100000 },
	{ 28, "Conviction", 0x100380 },
	{ 32, "Battle Orders", 0x20C0000 },
	{ 36, "Iron Golem", 0x2 },
	{ 37, "Defiance", 0x100000 },
	{ 41, "Vigor", 0x400002 },
	{ 43, "Holy Freeze", 0x6 },
	{ 44, "Holy Freeze", 0x6 },
	{ 45, "Cleansing", 0x8000 },
	{ 48, "Meditation", 0x200000 },
	{ 49, "Fanaticism", 0x4 },
	{ 56, "Grim Ward", 0x7 },
	{ 60, "Decrepify", 0x7 },
	{ 61, "Lower Resist", 0x780 },
	{ 63, "Decoy", 0x780 },
	{ 70, "Warmth", 0x200000 },
	{ 80, "Increased Stamina", 0x4000000 },
	{ 81, "Iron Skin", 0x100000 },
	{ 82, "Increased Speed", 0x2 },
	{ 83, "Natural Resistance", 0x780 },
	{ 88, "Shiver Armor", 0x100000 },
	{ 94, "Frenzy", 0x6 },
	{ 95, "Berserk", 0x1 },
	{ 103, "Frenzy", 0x6 },
	{ 117, "Maul", 0x4 },
	{ 101, "Holy Shield", 0x8000000 },
	{ 119, "Shadow Warrior", 0x7A8 },
	{ 120, "Feral Rage", 0x2 },
	{ 139, "Werewolf", 0x40004 },
	{ 140, "Werebear", 0x140000 },
	{ 141, "Overseer Whip", 0x6 },
	{ 153, "Cloak of Shadows", 0x100000 },
	{ 157, "Burst of Speed", 0x6 },
	{ 159, "Fade", 0x781 },
	{ 161, "Oak Sage", 0x40000 },
	{ 177, "Delirium", 0x6 },
	{ 181, "Resist Fire", 0x880 },
	{ 182, "Resist Cold", 0x2200 },
	{ 183, "Resist Lightning", 0x1100 },
	{ 188, "Impale", 0x6 },
	{ 190, "Mark of the Bear", 0x5 },
	{ 191, "Mark of the Wolf", 0x40000 },
	{ 192, "Sigil: Lethargy", 0x6 },
	{ 193, "Sigil: Rancor", 0x4 },
	{ 198, "Hex: Bane", 0x100000 },
	{ 202, "Hex: Purge", 0x4 },
	{ 205, "Sigil: Lethargy", 0x6 },
	{ 207, "Bind Demon", 0x1000006 },
	{ 208, "Consume", 0x40002 },
	{ 211, "Engorge", 0x1800005 },
	{ 214, "Summon Goatman", 0x1000007 },
	{ 217, "Hex: Purge", 0x4 },
	{ 224, "Conviction", 0x80 },
	{ 225, "Conviction", 0x100 },
	{ 226, "Conviction", 0x200 },
	{ 227, "Bind Demon", 0x6 },
	{ 229, "Apocalypse", 0x80 },
	// Shrines (no skill). Speed, attack speed and less physical damage are extras of the QoL Bundle: a shrine only counts for a stat that it really has.
	{ 128, "Armor Shrine", 0x1100001 },
	{ 129, "Combat Shrine", 0x4 },
	{ 130, "Resist Lightning Shrine", 0x100 },
	{ 131, "Resist Fire Shrine", 0x80 },
	{ 132, "Resist Cold Shrine", 0x20200 },
	{ 133, "Resist Poison Shrine", 0x8400 },
	{ 135, "Mana Recharge Shrine", 0x200000 },
	{ 136, "Stamina Shrine", 0x400002 },
};
static constexpr int ItemSetStateFirst = 165;  // itemset1..itemset6
static constexpr int ItemSetStateLast  = 170;

static constexpr int StatBits[] = { 36, 67, 68, 0, 1, 2, 3, 39, 41, 43, 45, 40, 42, 44, 46, 110, 118, 153,
	76, 77, 171, 27, 28, 74, 31, 162, 163, 20 };  // max life %, max mana %, skill defense %, mana regen %, stamina regen %, replenish life, defense, stamina %, passive stamina %

static auto StatMask(int statId) -> int {
	for (int i = 0; i < static_cast<int>(sizeof(StatBits) / sizeof(StatBits[0])); ++i) {
		if (StatBits[i] == statId) {
			return 1 << i;
		}
	}
	return 0;
}

// this skill, aura, curse or shrine is on and can change the stat (mask = StatMask)
static auto StateGives(const StateSource& source, int mask, int statId, bool merc = false) -> bool {
	if ((source.mask & mask) == 0 || !NativeStateActive(source.state, merc)) return false;
	std::int32_t raw = 0;
	return source.state < 128 || source.state > 137 || (NativeStateStat(source.state, statId, raw, merc) && raw != 0);
}

static auto JoinNames(const std::vector<std::string>& names) -> std::string {
	std::string out;
	for (size_t i = 0; i < names.size(); ++i) {
		if (i > 0) {
			out += i + 1 == names.size() ? " and " : ", ";
		}
		out += names[i];
	}
	return out;
}

// Lines naming what changes a stat beyond the items: active skills/auras/curses (by state) and set bonuses.
// remainder = the part not explained by the items. Each state's own value is read from its stat list and only
// used when the values add up to the remainder; otherwise the names share one line.
static auto SkillLines(int statId, int remainder, bool setsPossible, bool merc = false, bool* exact = nullptr) -> std::string {
	if (exact != nullptr) {
		*exact = remainder == 0;
	}
	if (remainder == 0) {
		return std::string();
	}
	struct Active {
		std::string name;
		int         state;
	};
	std::vector<Active> active;
	const int mask = StatMask(statId);
	if (skillsFromGame && mask != 0) {
		for (const StateSource& source : StateSources) {
			if (!StateGives(source, mask, statId, merc)) continue;
			bool seen = false;
			for (const Active& a : active) {
				seen = seen || a.name == source.name;
			}
			if (!seen) {
				active.push_back({ source.name, source.state });
			}
		}
	}
	bool setActive = false;
	if (setsPossible && skillsFromGame) {
		for (int state = ItemSetStateFirst; state <= ItemSetStateLast && !setActive; ++state) {
			setActive = NativeStateActive(state, merc);
		}
	}
	// Per-state values: try the raw value and raw >> 16; accept the reading whose sum matches.
	if (!active.empty()) {
		for (int shift : { 0, 16 }) {
			std::vector<int> values;
			int sum = 0;
			bool ok = true;
			for (const Active& a : active) {
				std::int32_t raw = 0;
				if (!NativeStateStat(a.state, statId, raw, merc)) {
					ok = false;
					break;
				}
				const int value = shift == 0 ? raw : (raw >> 16);
				values.push_back(value);
				sum += value;
			}
			if (!ok) {
				break;
			}
			const int rest = remainder - sum;
			if (rest == 0 || (setActive && rest > 0)) {
				std::string out;
				for (size_t i = 0; i < active.size(); ++i) {
					if (values[i] != 0) {
						out += "\n" + COrange + active[i].name + ": " + ValueColour(values[i]) + Pct(values[i]);
					}
				}
				if (rest != 0) {
					out += "\n" + COrange + "Set bonus: " + ValueColour(rest) + Pct(rest);
				}
				if (exact != nullptr) {
					*exact = true;
				}
				return out;
			}
		}
	}
	std::vector<std::string> names;
	for (const Active& a : active) {
		names.push_back(a.name);
	}
	if (setActive) {
		names.push_back(names.empty() ? "Set bonus" : "set bonus");
	}
	// A mercenary's unexplained resistance is its level-based base value (hireling.txt Resist + Resist/Lvl).
	const std::string label = names.empty() ? std::string(merc && statId >= 39 && statId <= 45 ? "Mercenary base" : "Other effects") : JoinNames(names);
	return "\n" + (names.empty() ? CGrey : COrange) + label + ": " + ValueColour(remainder) + Pct(remainder);
}

static auto SourcesSection(const std::vector<Part>& parts, const std::string& skillLines, const char* heading = nullptr) -> std::string {
	const std::string items = ItemLines(parts);
	if (items.empty() && skillLines.empty()) {
		return std::string();
	}
	bool negative = false;
	for (const Part& part : parts) {
		negative = negative || part.value < 0;
	}
	negative = negative || skillLines.find(CRed) != std::string::npos;
	return "\n" + CWhite + Bullet + (heading != nullptr ? heading : negative ? "Changed by:" : "Increased by:") + items + skillLines;
}

// The stat book's row tooltip in this module's style (Skorbis 2026-12-09): the raw total and where it comes from -
// item slots (two per line), skills / auras / set bonus, base - but no breakpoints, penalties or caps (those stay here).
auto StatTipsBookTip(const std::string& title, const std::vector<StatBookTipPart>& parts, const std::string& extra) -> std::string {
	std::string out = CGold + title;
	bool negative = false;
	for (const StatBookTipPart& p : parts) negative = negative || p.negative;
	if (!parts.empty()) out += "\n" + CWhite + Bullet + (negative ? "Changed by:" : "Increased by:");
	bool open = false;
	for (const StatBookTipPart& p : parts) {
		const std::string& label = p.kind == 0 ? CGold : p.kind == 1 ? COrange : CGrey;
		const std::string one = label + p.label + ": " + (p.negative ? CRed : CBlue) + p.value;
		if (p.kind == 0 && open) {
			out += CGrey + Dot + one;
			open = false;
		} else {
			out += "\n" + one;
			open = p.kind == 0;
		}
	}
	if (!extra.empty()) out += "\n" + CWhite + extra;
	return out;
}

static constexpr const char* ItemsOnlyNote ="(items only: skills, auras and set bonuses not counted)";

static auto BreakpointLines(int value, const Table* table) -> std::string {
	int step = 0;
	for (int i = 0; i < table->count; ++i) {
		if (value >= table->required[i]) {
			step = i;
		}
	}
	std::string out = "\n" + CWhite + Bullet + "Breakpoints:";
	const int first = step > 0 ? step - 1 : 0;
	const int last  = step + 5 < table->count ? step + 5 : table->count - 1;
	for (int i = first; i <= last; ++i) {
		// No arrow: a character missing from the tooltip font switches the whole tooltip to a fallback font.
		const std::string row = Num(table->firstFrames - i) + " frames at " + Num(table->required[i]) + "%";
		if (i < step) {
			out += "\n" + CGrey + row;
		} else if (i == step) {
			out += "\n" + CGold + row + " (current)";
		} else if (i == step + 1) {
			out += "\n" + CWhite + row + CGrey + " (" + Num(table->required[i] - value) + "% more)";
		} else {
			out += "\n" + CWhite + row;
		}
	}
	if (last + 1 < table->count) {
		out += "\n" + CGrey + "...";
	}
	return out;
}

// FCR / FHR / FBR tooltip.
static auto Describe(const char* statName, const char* frameLabel, int value, const ClassInfo* cls, const Table* table,
	const std::string& tableLine = std::string(), const std::vector<Variant>& extras = {}, const char* what = "",
	const std::vector<Part>* parts = nullptr, int gameRemainder = 0, int statId = 0) -> std::string {
	std::string text = CGold + statName + ": " + CWhite + Num(value) + "%";
	text += "\n" + CWhite + Bullet + what;
	if (!tableLine.empty()) {
		text += "\n" + CGrey + tableLine;
	}
	if (cls == nullptr || table == nullptr) {
		text += "\n" + CGrey + "Class not recognized - no breakpoint table.";
		return text;
	}
	const int step = StepOf(value, table);
	text += "\n" + CWhite + Bullet + frameLabel + ": " + Num(table->firstFrames - step) + " frames";
	if (parts != nullptr) {
		text += SourcesSection(*parts, SkillLines(statId, gameRemainder, true));
	}
	text += BreakpointLines(value, table);
	for (const Variant& v : extras) {
		const int s = StepOf(value, v.table);
		text += "\n" + CWhite + Bullet + v.label + ": " + Num(v.table->firstFrames - s) + " frames";
		if (s + 1 < v.table->count) {
			const int next = v.table->required[s + 1];
			text += CGrey + " (next " + Num(next) + "%, " + Num(next - value) + "% more)";
		} else {
			text += CGrey + " (fastest)";
		}
	}
	if (!ratesFromGame) {
		text += "\n" + CGrey + ItemsOnlyNote;
	}
	return text;
}

// Physical Resistance has no frames, only the game's 50% cap.
static constexpr int PhysResistCap = 50;

// Shared with the mercenary window (merc_tips.cpp passes the mercenary's sources).
auto PhysResistTooltip(int value, const std::string& sources) -> std::string {
	// same layout as the elemental resistances; physical's type colour is gold.
	const int shown = value > PhysResistCap ? PhysResistCap : value;
	std::string text = CGold + "Physical Resistance: " + Num(shown) + "%";
	if (value > PhysResistCap) {
		text += CGrey + " (uncapped " + Num(value) + "%)";
	}
	text += "\n" + CWhite + Bullet + "Reduces " + CGold + "physical" + CWhite + " damage taken";
	text += sources;
	text += "\n" + CWhite + Bullet + CGold + "Maximum resistance: " + Num(PhysResistCap) + "%";
	return text;
}

// Armor codes by slot (vanilla 3.4.95032 armor.txt types), for the mercenary's items.
struct SlotCodes {
	const char* slot;
	const char* codes;  // " code code ... "
};
static constexpr SlotCodes ArmorSlots[] = {
	{ "Helmet", " cap skp hlm fhl ghm crn msk bhm xap xkp xlm xhl xhm xrn xsk xh9 dr1 dr2 dr3 dr4 dr5 ba1 ba2 ba3 ba4 ba5 ci0 ci1 ci2 ci3 uap ukp ulm uhl uhm urn usk uh9 dr6 dr7 dr8 dr9 dra ba6 ba7 ba8 ba9 baa drb drc drd dre drf bab bac bad bae baf " },
	{ "Armor", " qui lea hla stu rng scl chn brs spl plt fld gth ful aar ltp xui xea xla xtu xng xcl xhn xrs xpl xlt xld xth xul xar xtp uui uea ula utu ung ucl uhn urs upl ult uld uth uul uar utp " },
	{ "Off-Hand", " buc sml lrg kit tow gts bsh spk xuc xml xrg xit xow xts xsh xpk pa1 pa2 pa3 pa4 pa5 ne1 ne2 ne3 ne4 ne5 uuc uml urg uit uow uts ush upk pa6 pa7 pa8 pa9 paa ne6 ne7 ne8 ne9 nea pab pac pad pae paf neb neg ned nee nef wa1 wa2 wa3 wa4 wa5 wa6 wa7 wa8 wa9 waa wab wac wad wae waf " },
	{ "Gloves", " lgl vgl mgl tgl hgl xlg xvg xmg xtg xhg ulg uvg umg utg uhg " },
	{ "Boots", " lbt vbt mbt tbt hbt xlb xvb xmb xtb xhb ulb uvb umb utb uhb " },
	{ "Belt", " lbl vbl mbl tbl hbl zlb zvb zmb ztb zhb ulc uvc umc utc uhc " },
	{ "Amulet", " amu " },
	{ "Ring", " rin " },
};

static auto SlotOfCode(std::uint32_t code) -> std::string {
	const std::string text = " " + CodeText(code) + " ";
	for (const SlotCodes& entry : ArmorSlots) {
		if (std::strstr(entry.codes, text.c_str()) != nullptr) {
			return entry.slot;
		}
	}
	return FindWeapon(code) != nullptr ? "Weapon" : "Other";
}

// the stat book's Mercenary page: one stat of the merc's items, per slot (raw values, layer 0).
auto StatTipsMercItems(int statId) -> std::vector<std::pair<std::string, int>> {
	std::uint32_t codes[16] {};
	std::int32_t values[16] {};
	const int count = NativeMercItemStats(statId, codes, values, 16);
	std::vector<std::pair<std::string, int>> out;
	for (int i = 0; i < count; ++i) {
		if (values[i] == 0) continue;
		const std::string slot = SlotOfCode(codes[i]);
		auto it = std::find_if(out.begin(), out.end(), [&](const std::pair<std::string, int>& p) { return p.first == slot; });
		if (it == out.end()) out.push_back({ slot, values[i] }); else it->second += values[i];
	}
	return out;
}

auto MercPhysResistSources(int total) -> std::string {
	std::uint32_t codes[16] {};
	std::int32_t values[16] {};
	const int count = NativeMercItemStats(36, codes, values, 16);
	if (count < 0) {
		return std::string();
	}
	std::vector<Part> parts;
	for (int i = 0; i < count; ++i) {
		AddPart(parts, SlotOfCode(codes[i]), values[i]);
	}
	return SourcesSection(parts, SkillLines(36, total - SumParts(parts), true, true), "Resistance changed by:");
}

static auto DescribePhysResist(int value) -> std::string {
	std::string text = PhysResistTooltip(value, SourcesSection(itemSources.pdr, SkillLines(36, value - SumParts(itemSources.pdr), true), "Resistance changed by:"));
	if (!pdrFromGame) {
		text += "\n" + CGrey + ItemsOnlyNote;
	}
	return text;
}

// ---- Standard attack (A1) frames ------------------------------------------
// EIAS = SIAS - WSM + floor(120 * IAS / (120 + IAS)), capped at 75 (min -85)
// speed  = floor(animSpeed * (100 + EIAS) / 100)
// frames = ceil(256 * framesPerDirection / speed) - 1

struct AttackSetup {
	bool        valid = false;
	int         wsm   = 0;
	std::string wclass;
	std::string weaponText;
	bool        dual  = false;
	int         fpd   = 0;     // right hand / single weapon (A1)
	int         animSpeed = 256;
	int         start = 0;     // starting frame (Amazon/Sorceress)
	int         altFpd = 0;    // second standard animation (A2) when it differs, else 0
	int         altAnimSpeed = 256;
	int         leftFpd = 0;   // off-hand attack when dual-wielding
	int         leftAnimSpeed = 256;
};

static auto EffectiveItemIas(int ias) -> int {
	if (ias <= -100) {
		return -100;
	}
	return (120 * ias) / (120 + ias);
}


static auto Eias(int wsm, int ias) -> int {
	int eias = EffectiveItemIas(ias) - wsm + skillIas;
	if (eias > 75) {
		eias = 75;
	}
	if (eias < -85) {
		eias = -85;
	}
	return eias;
}

// frames = ceil(256 * (fpd - start) / floor(animSpeed * (100 + EIAS) / 100)) - 1
static auto Frames(int fpd, int start, int animSpeed, int wsm, int ias) -> int {
	const int speed = (animSpeed * (100 + Eias(wsm, ias))) / 100;
	if (speed <= 0) {
		return 99;
	}
	const int total = 256 * (fpd - start);
	return (total + speed - 1) / speed - 1;
}

static auto FindAnim(const char* classCode, const char* mode, const std::string& wclass) -> const AttackAnim* {
	for (const AttackAnim& anim : AttackAnims) {
		if (std::strcmp(anim.classCode, classCode) == 0 && std::strcmp(anim.mode, mode) == 0 && wclass == anim.wclass) {
			return &anim;
		}
	}
	return nullptr;
}

static auto StartFrame(const ClassInfo* cls, const std::string& wclass) -> int {
	if (cls == nullptr || !cls->lateStart) {
		return 0;
	}
	if (wclass == "HTH") {
		return 1;
	}
	if (wclass == "1HS" || wclass == "1HT" || wclass == "2HS" || wclass == "2HT" || wclass == "STF") {
		return 2;
	}
	return 0;
}

static auto BuildAttackSetup(const Totals& totals, const ClassInfo* cls) -> AttackSetup {
	AttackSetup setup;
	const WeaponData* right = FindWeapon(totals.rightCode);
	const WeaponData* left  = FindWeapon(totals.leftCode);
	if (right == nullptr && left != nullptr) {
		right = left;
		left  = nullptr;
	}
	const bool barbarian = cls != nullptr && std::strcmp(cls->animCode, "BA") == 0;
	const bool assassin  = cls != nullptr && std::strcmp(cls->animCode, "AI") == 0;
	if (right != nullptr && left != nullptr && cls != nullptr && cls->offhandMode != nullptr) {
		// Dual wield (Barbarian, Assassin with two claws): average weapon speed.
		setup.dual = true;
		setup.wsm  = (right->wsm + left->wsm) / 2;
		if (assassin) {
			setup.wclass = "HT2";
		} else {
			setup.wclass = std::string("1") + (std::strcmp(right->wclass, "1HT") == 0 ? "J" : "S") + (std::strcmp(left->wclass, "1HT") == 0 ? "T" : "S");
		}
		setup.weaponText = std::string(right->name) + " + " + left->name;
	} else if (right != nullptr) {
		setup.wsm = right->wsm;
		// Only the Barbarian can hold a 1-or-2-handed weapon in one hand, and
		// only while the other hand holds something.
		const bool bothHands = right->oneOrTwoHanded && (!barbarian || totals.leftCode == 0);
		setup.wclass     = bothHands ? right->twoHandedClass : right->wclass;
		setup.weaponText = right->name;
	} else {
		setup.wsm        = 0;
		setup.wclass     = "HTH";
		setup.weaponText = "no weapon";
	}
	if (cls == nullptr) {
		return setup;
	}
	const AttackAnim* anim = FindAnim(cls->animCode, "A1", setup.wclass);
	if (anim == nullptr) {
		return setup;
	}
	setup.fpd       = anim->framesPerDirection;
	setup.animSpeed = anim->animSpeed;
	setup.start     = StartFrame(cls, setup.wclass);
	if (setup.dual) {
		const AttackAnim* offhand = FindAnim(cls->animCode, cls->offhandMode, setup.wclass);
		if (offhand == nullptr) {
			return setup;
		}
		setup.leftFpd       = offhand->framesPerDirection;
		setup.leftAnimSpeed = offhand->animSpeed;
	} else {
		const AttackAnim* alt = FindAnim(cls->animCode, "A2", setup.wclass);
		if (alt != nullptr && (alt->framesPerDirection != anim->framesPerDirection || alt->animSpeed != anim->animSpeed)) {
			setup.altFpd       = alt->framesPerDirection;
			setup.altAnimSpeed = alt->animSpeed;
		}
	}
	setup.valid = true;
	return setup;
}

static auto FormatHalf(int twiceValue) -> std::string {
	char text[16] {};
	if (twiceValue % 2 == 0) {
		std::snprintf(text, sizeof(text), "%d", twiceValue / 2);
	} else {
		std::snprintf(text, sizeof(text), "%d.5", twiceValue / 2);
	}
	return text;
}

// Dual wield: frames of both hands for a given amount of IAS from other items
// (everything except the two weapons); returns right + left (twice the average).
static auto DualFrames(const AttackSetup& setup, const Totals& totals, int otherIas, int* rightOut, int* leftOut) -> int {
	const int r = Frames(setup.fpd, setup.start, setup.animSpeed, setup.wsm, totals.rightWeaponIas + otherIas);
	const int l = Frames(setup.leftFpd, 0, setup.leftAnimSpeed, setup.wsm, totals.offhandIas + otherIas);
	if (rightOut != nullptr) {
		*rightOut = r;
	}
	if (leftOut != nullptr) {
		*leftOut = l;
	}
	return r + l;
}

// Single weapon: next breakpoint (item IAS) for one animation, -1 if none.
static auto NextSingle(int fpd, int start, int animSpeed, int wsm, int ias) -> int {
	const int frames = Frames(fpd, start, animSpeed, wsm, ias);
	for (int test = ias + 1; test <= ias + 1000; ++test) {
		if (Frames(fpd, start, animSpeed, wsm, test) < frames) {
			return test;
		}
		if (Eias(wsm, test) >= 75) {
			break;
		}
	}
	return -1;
}

// Druid forms (skill_frames.inc) - the Attack Speed box uses the form's own attack animation.
static auto DruidForm(const ClassInfo* cls) -> int;
static auto FormAttackFrames(const AttackSetup& setup, int form, int ias, int& nextIas, int& nextFrames) -> int;

static auto TotalAttackSpeed(const Totals& totals, const ClassInfo* cls) -> int {
	return -BuildAttackSetup(totals, cls).wsm + skillIas + EffectiveItemIas(totals.attackSpeed);
}

static auto DescribeAttackSpeed(const Totals& totals, const ClassInfo* cls) -> std::string {
	const int ias = totals.attackSpeed;
	const AttackSetup setup = BuildAttackSetup(totals, cls);
	const int total = TotalAttackSpeed(totals, cls);
	std::string text = CGold + "Attack Speed: " + (total > 75 ? CRed : CWhite) + Num(total) + "%";
	if (total > 75) {
		text += CGrey + " (cap 75%)";
	}
	text += "\n" + CWhite + Bullet + "Reduces attack animation length";
	text += "\n" + CWhite + Bullet + "Attack speed from items has diminishing returns";
	text += "\n" + CWhite + Bullet + "Increased by:";
	text += "\n" + CGrey + "Weapon: " + (setup.wsm > 0 ? CRed : CWhite) + Pct(-setup.wsm) + CGrey + " (" + setup.weaponText + ")";
	text += SkillLines(68, skillIas, false);
	if (ias != 0) {
		text += "\n" + CGrey + "Items: " + ValueColour(ias) + Pct(EffectiveItemIas(ias)) + CGrey + " (" + Num(ias) + "% before diminishing returns)";
	}
	// Item list: the left-hand weapon's IAS only speeds up the left-hand attack (or nothing without dual wield).
	std::vector<Part> parts;
	for (const Part& part : itemSources.ias) {
		if (part.label == "Off-Hand" && totals.offhandIas != 0) {
			AddPart(parts, part.label, part.value, setup.dual ? "left-hand attack only" : "not counted");
		} else {
			AddPart(parts, part.label, part.value);
		}
	}
	const std::string items = ItemLines(parts);
	if (!items.empty()) {
		text += "\n" + CWhite + Bullet + "Attack speed from items:" + items;
	}
	if (cls == nullptr) {
		return text + "\n" + CGrey + "Class not recognized - no frame breakpoints.";
	}
	if (!setup.valid) {
		return text + "\n" + CGrey + "No animation data for this weapon type.";
	}
	if (setup.dual) {
		const int other = ias - totals.rightWeaponIas;
		int r = 0;
		int l = 0;
		const int sum = DualFrames(setup, totals, other, &r, &l);
		text += "\n" + CWhite + Bullet + "Attack: " + FormatHalf(sum) + " frames" + CGrey + " (right " + Num(r) + " + left " + Num(l) + ")";
		int nextIas = -1;
		int nextSum = sum;
		for (int test = other + 1; test <= other + 400; ++test) {
			const int value = DualFrames(setup, totals, test, nullptr, nullptr);
			if (value < sum) {
				nextIas = test;
				nextSum = value;
				break;
			}
		}
		if (nextIas >= 0) {
			text += "\n" + CWhite + Bullet + "Next breakpoint: " + CBlue + "+" + Num(nextIas - other) + "% item IAS" + CGrey + " for "
				+ FormatHalf(nextSum) + " frames";
		} else {
			text += "\n" + CWhite + Bullet + "Fastest standard attack reached";
		}
		return text;
	}
	if (const int form = DruidForm(cls); form != 0) {
		int nextIas = -1, nextFrames = 0;
		const int formFrames = FormAttackFrames(setup, form, ias, nextIas, nextFrames);
		text += "\n" + CWhite + Bullet + "Attack: " + Num(formFrames) + " frames" + CGrey + " (" + (form == 2 ? "werebear" : "werewolf") + " attack)";
		if (nextIas >= 0) {
			text += "\n" + CWhite + Bullet + "Next breakpoint: " + CBlue + "+" + Num(nextIas - ias) + "% item IAS" + CGrey + " for " + Num(nextFrames) + " frames";
		} else {
			text += "\n" + CWhite + Bullet + "Fastest attack reached";
		}
		return text;
	}
	const int frames    = Frames(setup.fpd, setup.start, setup.animSpeed, setup.wsm, ias);
	const int altFrames = setup.altFpd > 0 ? Frames(setup.altFpd, setup.start, setup.altAnimSpeed, setup.wsm, ias) : frames;
	text += "\n" + CWhite + Bullet + "Attack: " + Num(frames) + (altFrames != frames ? " or " + Num(altFrames) : std::string()) + " frames";
	if (altFrames != frames) {
		text += CGrey + " (two animations)";
	}
	const int next = NextSingle(setup.fpd, setup.start, setup.animSpeed, setup.wsm, ias);
	if (next >= 0) {
		text += "\n" + CWhite + Bullet + "Next breakpoint: " + CBlue + "+" + Num(next - ias) + "% item IAS" + CGrey + " for "
			+ Num(Frames(setup.fpd, setup.start, setup.animSpeed, setup.wsm, next)) + " frames";
	} else {
		text += "\n" + CWhite + Bullet + "Fastest standard attack reached";
	}
	return text;
}

static auto FindArmorSlowdown(uint32_t code) -> const ArmorSpeed* {
	if (code == 0) {
		return nullptr;
	}
	const std::string text = CodeText(code);
	for (const ArmorSpeed& armor : ArmorSlowdown) {
		if (text == armor.code) {
			return &armor;
		}
	}
	return nullptr;
}

// Effective FRW from items: floor(150 * FRW / (150 + FRW)).
static auto EffectiveFrw(int frw) -> int {
	if (frw <= -100) {
		return -100;
	}
	return (150 * frw) / (150 + frw);
}

static auto FormatTenths(int tenths) -> std::string {
	char text[24] {};
	const int whole = tenths / 10;
	int rest = tenths % 10;
	if (rest < 0) {
		rest = -rest;
	}
	std::snprintf(text, sizeof(text), "%s%d.%d", (tenths < 0 && whole == 0) ? "-" : "", whole, rest);
	return text;
}

static auto ArmorSlowdownOf(const Totals& totals, std::string* names) -> int {
	int slowdown = 0;
	const ArmorSpeed* torso = FindArmorSlowdown(totals.torsoCode);
	if (torso != nullptr) {
		slowdown += torso->slowdown;
		if (names != nullptr) *names += torso->name;
	}
	const ArmorSpeed* shield = FindArmorSlowdown(totals.leftCode);
	if (shield != nullptr) {
		slowdown += shield->slowdown;
		if (names != nullptr) {
			*names += names->empty() ? "" : " + ";
			*names += shield->name;
		}
	}
	return slowdown;
}

// Box value: effective item FRW + skill speed - armor slowdown (what sets the walking and running speed).
static auto TotalMoveSpeed(const Totals& totals) -> int {
	// the armor/shield slowdown is already inside the game's velocitypercent (SorcLab Lacquered Plate: stat 67 = 95
	// with no speed skill; D2Planner running 9.7 = +12%, not +7%) - only subtract it ourselves when the stat is not readable.
	return EffectiveFrw(totals.moveSpeed) + (skillsFromGame ? skillMove : -ArmorSlowdownOf(totals, nullptr));
}

static auto DescribeMoveSpeed(const Totals& totals) -> std::string {
	const int frw = totals.moveSpeed;
	std::string slowNames;
	const int slowdown = ArmorSlowdownOf(totals, &slowNames);
	const int bonus = TotalMoveSpeed(totals);
	// Speeds in tenths: walk = 6 * (100 + bonus) / 100, run = 9 + 6 * bonus / 100.
	const int walk = (WalkVelocity * (100 + bonus) * 10) / 100;
	const int run  = RunVelocity * 10 + (WalkVelocity * bonus * 10) / 100;
	std::string text = CGold + "Movement Speed: " + (bonus < 0 ? CRed : CWhite) + Num(bonus) + "%";
	text += "\n" + CWhite + Bullet + "Walking speed: " + FormatTenths(walk) + Dot + "Running speed: " + FormatTenths(run);
	if (frw != 0) {
		text += "\n" + CWhite + Bullet + "Item bonus: " + ValueColour(frw) + Pct(EffectiveFrw(frw)) + CGrey + " (" + Num(frw)
			+ "% before diminishing returns)";
		text += ItemLines(itemSources.frw);
		text += SkillLines(96, frw - SumParts(itemSources.frw), true);
	}
	const int skillOnly = skillsFromGame ? skillMove + slowdown : skillMove;  // velocitypercent minus the armor part
	if (skillOnly != 0) {
		text += "\n" + CWhite + Bullet + "Skill bonus: " + ValueColour(skillOnly) + Pct(skillOnly);
		text += SkillLines(67, skillOnly, false);
	}
	if (slowdown > 0) {
		text += "\n" + CWhite + Bullet + "Armor slowdown: " + CRed + "-" + Num(slowdown) + "%" + CGrey + " (" + slowNames + ")";
	}
	if (!ratesFromGame) {
		text += "\n" + CGrey + ItemsOnlyNote;
	}
	return text;
}

// ---- Strength / Dexterity / Vitality / Energy and the four resistances ------------------------
// Per-item values come from the game (each item's own stat, sockets and runewords included).
static std::vector<ItemReport> lastReport;  // equipped items + active charms of the last refresh (UI thread)
static const D2RL::PluginContext* scanContext = nullptr;  // for item scans outside the Character window (Status HUD)

static auto NativeItemParts(int statId) -> std::vector<Part> {
	std::vector<Part> parts;
	for (const ItemReport& entry : lastReport) {
		if (std::strcmp(entry.status, "counted") != 0 || entry.runtimeId == 0) {
			continue;
		}
		std::int32_t value = 0;
		if (NativeItemStat(entry.runtimeId, statId, value)) {
			AddPart(parts, SlotLabel(entry.where), value);
		}
	}
	return parts;
}

// Name of an item from its tooltip: the last line, colour codes and a trailing " (99)" removed.
static auto ItemName(const std::string& tooltip) -> std::string {
	std::string text = StripColours(tooltip);
	const size_t cut = text.find_last_of('\n');
	std::string name = cut == std::string::npos ? text : text.substr(cut + 1);
	const size_t paren = name.rfind(" (");
	if (paren != std::string::npos && name.back() == ')') {
		name.erase(paren);
	}
	return name;
}

// Highest "Required Strength/Dexterity: N" among the equipped items.
static auto HighestRequirement(const char* label, std::string& itemName) -> int {
	int best = 0;
	for (const ItemReport& entry : lastReport) {
		if (entry.where.rfind("equipped ", 0) != 0) {
			continue;
		}
		const std::string text = StripColours(entry.tooltip);
		const size_t at = text.find(label);
		if (at == std::string::npos) {
			continue;
		}
		const int value = std::atoi(text.c_str() + at + std::strlen(label));
		if (value > best) {
			best = value;
			itemName = ItemName(entry.tooltip);
		}
	}
	return best;
}

struct ClassStart {
	const char* animCode;
	int str, dex, vit, ene;
};
// charstats.txt (vanilla 3.4.95032): str, dex, vit, int (energy).
static constexpr ClassStart ClassStarts[] = {
	{ "AM", 20, 25, 20, 15 }, { "SO", 10, 25, 10, 35 }, { "NE", 15, 25, 15, 25 }, { "PA", 25, 20, 25, 15 },
	{ "BA", 30, 20, 25, 10 }, { "DZ", 15, 20, 25, 20 }, { "AI", 20, 20, 20, 25 }, { "WK", 15, 20, 25, 20 },
};

static auto StartValue(const ClassInfo* cls, int statId) -> int {
	if (cls == nullptr) {
		return -1;
	}
	for (const ClassStart& start : ClassStarts) {
		if (std::strcmp(start.animCode, cls->animCode) == 0) {
			return statId == 0 ? start.str : statId == 2 ? start.dex : statId == 3 ? start.vit : start.ene;
		}
	}
	return -1;
}

static auto DescribeAttribute(int statId, const ClassInfo* cls, std::string& valueText) -> std::string {
	static const char* const Titles[] = { "Strength", "Energy", "Dexterity", "Vitality" };
	std::int32_t total = 0;
	if (!ReadPlayerStat(statId, total)) {
		return CGold + Titles[statId] + CGrey + "\n(game values not readable)";
	}
	valueUnit = "";
	std::string text = CGold + Titles[statId] + ": " + CWhite + Num(total);
	if (statId == 0) {
		text += "\n" + CWhite + Bullet + "Increases damage with strength-based weapons and skills";
	} else if (statId == 2) {
		text += "\n" + CWhite + Bullet + "Increases damage with dexterity-based weapons and skills";
		text += "\n" + CWhite + Bullet + "Increases accuracy, defense and chance to block";
	} else if (statId == 3) {
		text += "\n" + CWhite + Bullet + "Increases your maximum life and stamina";
	} else {
		text += "\n" + CWhite + Bullet + "Increases your maximum mana";
	}
	if (statId == 0 || statId == 2) {
		std::string item;
		const int need = HighestRequirement(statId == 0 ? "Required Strength: " : "Required Dexterity: ", item);
		if (need > 0) {
			text += "\n" + CWhite + Bullet + "Highest requirement: " + (need > total ? CRed : CWhite) + Num(need) + CGrey + " (" + item + ")";
		}
	}
	const std::vector<Part> parts = NativeItemParts(statId);
	const int rest  = total - SumParts(parts);  // base value + points spent (+ set bonuses)
	// Value as the game shows it: blue when something adds to the base value.
	valueText = std::string(rest != total ? "Blue" : "") + "|" + Num(total);
	const int start = StartValue(cls, statId);
	bool setActive = false;
	for (int state = ItemSetStateFirst; state <= ItemSetStateLast && !setActive; ++state) {
		setActive = NativeStateActive(state);
	}
	text += "\n" + CWhite + Bullet + "Increased by:";
	if (start >= 0) {
		text += "\n" + CGrey + "Base value: " + CWhite + Num(start) + CGrey + Dot + (setActive ? "Attributes and set bonus: " : "Attributes: ")
			+ CWhite + Num(rest - start);
	} else {
		text += "\n" + CGrey + "Base value and attributes: " + CWhite + Num(rest);
	}
	text += ItemLines(parts);
	valueUnit = "%";
	return text;
}

// Difficulty resistance penalty (0 / -40 / -100), learned from the game's own resistance text when one is
// below its maximum (that text = stat + penalty), kept for the session.
static int knownPenalty = 1;  // 1 = unknown

static auto ReadPercentText(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel, const char* name, int& value) -> bool {
	D2RL::Widgets::WidgetHandle w = D2RL::Widgets::InvalidHandle;
	if (widgets->findWidget(context, panel, name, &w) != D2RL::Widgets::Result::Success) {
		return false;
	}
	char text[64] {};
	uint32_t required = 0;
	if (widgets->getText(context, w, text, sizeof(text), &required) != D2RL::Widgets::Result::Success) {
		return false;
	}
	const std::string plain = StripColours(text);
	size_t at = plain.find_first_of("-0123456789");
	if (at == std::string::npos) {
		return false;
	}
	value = std::atoi(plain.c_str() + at);
	return true;
}

struct ResistInfo {
	const std::string* colour;
	int         stat;
	int         maxStat;
	const char* title;
	const char* element;
	const char* widget;
};
static const ResistInfo Resists[] = {
	{ &CRed, 39, 40, "Fire Resistance", "fire", "FireText" },
	{ &CBlue, 43, 44, "Cold Resistance", "cold", "ColdText" },
	{ &CYellow, 41, 42, "Lightning Resistance", "lightning", "LightningText" },
	{ &CGreen, 45, 46, "Poison Resistance", "poison", "PoisonText" },
};

// difficulty from D2RLoader's monster-death events (server thread; reset when a new game is joined).
static std::atomic<int> eventDifficulty { -1 };

static void __cdecl OnMonsterDeath(const D2RL::PluginContext*, const D2RL::Lifecycle::MonsterDeathEvent* event, void*) noexcept {
	if (event != nullptr && event->difficulty <= 2) {
		eventDifficulty.store(static_cast<int>(event->difficulty));
	}
}

static bool penaltyConfirmed = false;

// the server game's difficulty, read on the game thread through one of the player's items: D2RLoader's
// editNativeItem gives the native (server) item, GetGameFromUnit gives its game, +0x104 is the difficulty byte.
// Read only; nothing is changed. Queued from the UI thread while the difficulty is unknown.
static std::atomic<int> gameDifficulty { -1 };
static std::atomic<bool> gameProbeQueued { false };

static void __cdecl ReadItemGame(const D2RL::PluginContext*, D2RL::Native::Unit* nativeItem, void*) noexcept {
	const int difficulty = NativeDifficultyOfUnit(nativeItem);
	if (difficulty >= 0) {
		gameDifficulty.store(difficulty);
	}
}

static void __cdecl ProbeGameDifficulty(const D2RL::PluginContext* context, void*) noexcept {
	gameProbeQueued.store(false);
	if (!D2RL::HasItemServiceField(ItemSvc, FIELD_END(D2RL::ItemService, editNativeItem))) {
		return;
	}
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (inventory->getLocalPlayer(context, &player) != D2RL::Inventory::Result::Success) {
		return;
	}
	for (int32_t location = 1; location <= 10; ++location) {
		D2RL::ItemHandle item = D2RL::InvalidItemHandle;
		if (inventory->getEquippedItem(context, player, location, &item) == D2RL::Inventory::Result::Success && item != D2RL::InvalidItemHandle) {
			if (ItemSvc->editNativeItem(context, item, ReadItemGame, nullptr) == D2RL::Items::Result::Success) {
				return;
			}
		}
	}
}

static auto QueueGameDifficultyProbe(const D2RL::PluginContext* context) -> void {
	if (gameDifficulty.load() >= 0 || gameProbeQueued.exchange(true)) {
		return;
	}
	if (threads->runOnGameThread(context, ProbeGameDifficulty, nullptr) != D2RL::Threads::Result::Success) {
		gameProbeQueued.store(false);
	}
}  // false = remembered from an earlier game (shown grey "(last game)")

static void __cdecl OnGameJoined(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	eventDifficulty.store(-1);
	gameDifficulty.store(-1);
	gameProbeQueued.store(false);   // a probe queued before the session change was discarded by the loader
	knownPenalty = 1;
	penaltyConfirmed = false;
}

// last confirmed difficulty per character, kept in <mod>\d2rloader\config\skorbis-ui-bundle-difficulty.txt
// ("name=0|1|2" lines), so a new game starts with it until a kill or the window confirms the real one.
static std::vector<std::pair<std::string, int>> savedDifficulty;
static bool savedLoaded = false;

static auto DifficultyFilePath() -> std::wstring {
	HMODULE self = nullptr;
	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCWSTR>(&DifficultyFilePath), &self)) {
		return std::wstring();
	}
	wchar_t path[MAX_PATH] {};
	if (GetModuleFileNameW(self, path, MAX_PATH) == 0) {
		return std::wstring();
	}
	std::wstring text(path);
	const size_t plugins = text.rfind(L"\\plugins\\");
	if (plugins == std::wstring::npos) {
		return std::wstring();
	}
	return text.substr(0, plugins) + L"\\config\\skorbis-ui-bundle-difficulty.txt";
}

static auto LoadSavedDifficulty() -> void {
	savedLoaded = true;
	FILE* file = _wfopen(DifficultyFilePath().c_str(), L"rb");
	if (file == nullptr) {
		return;
	}
	char line[256] {};
	while (std::fgets(line, sizeof(line), file) != nullptr) {
		std::string text(line);
		while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
		const size_t eq = text.rfind('=');
		if (eq != std::string::npos && eq > 0) {
			const int value = std::atoi(text.c_str() + eq + 1);
			if (value >= 0 && value <= 2) savedDifficulty.push_back({ text.substr(0, eq), value });
		}
	}
	std::fclose(file);
}

static auto SaveDifficulty(const std::string& name, int difficulty) -> void {
	for (auto& entry : savedDifficulty) {
		if (entry.first == name) {
			if (entry.second == difficulty) return;
			entry.second = difficulty;
			goto write;
		}
	}
	savedDifficulty.push_back({ name, difficulty });
write:
	FILE* file = _wfopen(DifficultyFilePath().c_str(), L"wb");
	if (file == nullptr) {
		return;
	}
	for (const auto& entry : savedDifficulty) {
		std::fprintf(file, "%s=%d\n", entry.first.c_str(), entry.second);
	}
	std::fclose(file);
}

static auto CharacterName(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel) -> std::string {
	D2RL::Widgets::WidgetHandle w = D2RL::Widgets::InvalidHandle;
	if (widgets->findWidget(context, panel, "CharacterName", &w) != D2RL::Widgets::Result::Success) {
		return std::string();
	}
	char text[128] {};
	uint32_t required = 0;
	if (widgets->getText(context, w, text, sizeof(text), &required) != D2RL::Widgets::Result::Success) {
		return std::string();
	}
	return StripColours(text);
}

static auto LearnPenalty(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel) -> void {
	// The game's difficulty when it can be read (0 / -40 / -100): native read, then the last monster death of this
	// game, else learned from the window text (only while a resistance is below 75%).
	static constexpr int Penalties[] = { 0, -40, -100 };
	int difficulty = gameDifficulty.load();
	if (difficulty < 0) {
		difficulty = eventDifficulty.load();
	}
	if (difficulty < 0) {
		QueueGameDifficultyProbe(context);  // answer arrives on a later refresh
	}
	if (!savedLoaded) {
		LoadSavedDifficulty();
	}
	const std::string name = CharacterName(context, panel);
	if (difficulty >= 0) {
		knownPenalty = Penalties[difficulty];
		penaltyConfirmed = true;
		if (!name.empty()) SaveDifficulty(name, difficulty);
		return;
	}
	if (penaltyConfirmed) {
		return;  // already learned from the window in this game
	}
	for (const ResistInfo& r : Resists) {
		std::int32_t total = 0;
		int shown = 0;
		if (!ReadPlayerStat(r.stat, total) || !ReadPercentText(context, panel, r.widget, shown)) {
			continue;
		}
		// Only a value inside -99..74 is the real total (75+ may be capped, even with a raised maximum).
		const int penalty = shown - total;
		if (shown > -100 && shown < 75 && (penalty == 0 || penalty == -40 || penalty == -100)) {
			knownPenalty = penalty;
			penaltyConfirmed = true;
			if (!name.empty()) SaveDifficulty(name, penalty == 0 ? 0 : penalty == -40 ? 1 : 2);
			return;
		}
	}
	// Nothing confirmed yet in this game: the character's difficulty from the last game, marked "(last game)".
	for (const auto& entry : savedDifficulty) {
		if (entry.first == name) {
			knownPenalty = Penalties[entry.second];
			return;
		}
	}
}

// the same resistance tooltips for the mercenary (DescribeResist reads the mercenary while this is set).
static bool describingMerc = false;

static auto StatFor(std::int32_t statId, std::int32_t& value) -> bool {
	if (!describingMerc) {
		return ReadPlayerStat(statId, value);
	}
	bool hasMerc = false;
	return ReadMercStat(statId, value, hasMerc) && hasMerc;
}

static auto PartsFor(int statId) -> std::vector<Part> {
	if (!describingMerc) {
		return NativeItemParts(statId);
	}
	std::uint32_t codes[16] {};
	std::int32_t values[16] {};
	const int count = NativeMercItemStats(statId, codes, values, 16);
	std::vector<Part> parts;
	for (int i = 0; i < count; ++i) {
		AddPart(parts, SlotOfCode(codes[i]), values[i]);
	}
	return parts;
}

static auto ItemFlagLine(int statId, const char* label) -> std::string {
	std::vector<std::string> slots;
	for (const Part& part : PartsFor(statId)) {
		slots.push_back(part.label);
	}
	if (skillsFromGame) {   // a skill or a shrine that gives it now
		for (const StateSource& source : StateSources) {
			std::int32_t raw = 0;
			if (StateGives(source, StatMask(statId), statId) && NativeStateStat(source.state, statId, raw) && raw != 0) slots.push_back(source.name);
		}
	}
	if (slots.empty()) {
		return std::string();
	}
	return "\n" + CWhite + Bullet + CBlue + label + CGrey + " (" + CGold + JoinNames(slots) + CGrey + ")";
}

static auto DescribeResist(const ResistInfo& r, std::string& valueText) -> std::string {
	std::int32_t total = 0, maxBonus = 0;
	if (!StatFor(r.stat, total)) {
		return CGold + r.title + CGrey + "\n(game values not readable)";
	}
	StatFor(r.maxStat, maxBonus);
	const int maximum = 75 + maxBonus;
	const std::vector<Part> parts = PartsFor(r.stat);
	const int rest = total - SumParts(parts);  // quests (+ difficulty if the stat holds it) + skills
	// Split the rest into quests (0..30 in steps of 10), an included difficulty penalty (only when the game's
	// text showed no separate penalty) and named skills/auras/curses whose own values must add up.
	const bool penaltySeparate = knownPenalty < 0;
	int quests = rest;
	int includedPenalty = 0;
	std::string skills;
	bool found = false;
	for (int p : { 0, -40, -100 }) {
		if (p != 0 && penaltySeparate) {
			break;
		}
		for (int q = 0; q <= (describingMerc ? 0 : 30) && !found; q += 10) {  // mercenaries get no quest bonus
			const int left = rest - q - p;
			if (left == 0) {
				quests = q; includedPenalty = p; found = true;
				break;
			}
			bool exact = false;
			const std::string lines = SkillLines(r.stat, left, false, describingMerc, &exact);
			if (exact) {
				quests = q; includedPenalty = p; skills = lines; found = true;
			}
		}
		if (found) {
			break;
		}
	}
	if (!found) {
		skills = SkillLines(r.stat, rest, false, describingMerc);
		quests = 0;
	}
	const int penalty = penaltySeparate ? knownPenalty : includedPenalty;
	const int uncapped = penaltySeparate ? total + knownPenalty : total;
	// The game shows resistances between -100% and the maximum (Conviction can push the stat lower).
	const int shown = uncapped > maximum ? maximum : (uncapped < -100 ? -100 : uncapped);
	// Value colour (Skorbis): red below 0, gold at the maximum, else white.
	valueText = std::string(shown < 0 ? "Red" : shown >= maximum ? "Gold" : "") + "|" + Num(shown) + "%";
	std::string text = *r.colour + r.title + ": " + Num(shown) + "%";
	if (uncapped > maximum || uncapped < -100) {
		text += CGrey + " (uncapped " + Num(uncapped) + "%)";
	}
	text += "\n" + CWhite + Bullet + "Reduces " + *r.colour + r.element + CWhite + " damage taken";
	text += "\n" + CWhite + Bullet + "Resistance changed by:";
	std::string fixed;
	if (quests != 0) {
		fixed += CGrey + "Quests: " + CBlue + Pct(quests);
	}
	if (penalty != 0) {
		fixed += (fixed.empty() ? std::string() : CGrey + Dot) + CGrey + "Difficulty: " + CRed + Num(penalty) + "%"
			+ (penaltyConfirmed ? std::string() : CGrey + " (last game)");
	}
	if (!fixed.empty()) {
		text += "\n" + fixed;
	}
	text += ItemLines(parts) + skills;
	text += "\n" + CWhite + Bullet + *r.colour + "Maximum resistance: " + Num(maximum) + "%";
	if (maxBonus != 0) {
		text += "\n" + CWhite + Bullet + "Maximum changed by:" + ItemLines(PartsFor(r.maxStat));
	}
	if (r.stat == 43) {
		text += ItemFlagLine(153, "Cannot be frozen");
		text += ItemFlagLine(118, "Half freeze duration");
	}
	if (r.stat == 45) {
		// like Maxroll. The stat holds items + skills; the difficulty penalty comes on top (same as resistances).
		std::int32_t length = 0;
		StatFor(110, length);
		const int lengthPenalty = knownPenalty <= 0 ? knownPenalty : 0;
		const int shownLength = length + lengthPenalty;
		const std::vector<Part> lengthParts = PartsFor(110);
		text += "\n" + CWhite + Bullet + "Poison length reduction: " + (shownLength < 0 ? CRed : CBlue) + Pct(shownLength);
		std::string lines = ItemLines(lengthParts) + SkillLines(110, length - SumParts(lengthParts), false, describingMerc);
		if (lengthPenalty != 0) {
			lines += "\n" + CGrey + "Difficulty: " + CRed + Pct(lengthPenalty) + (penaltyConfirmed ? std::string() : CGrey + " (last game)");
		}
		if (!lines.empty()) {
			text += "\n" + CWhite + Bullet + "Length changed by:" + lines;
		}
	}
	return text;
}

auto MercResistTooltip(int index) -> std::string {
	static constexpr int Penalties[] = { 0, -40, -100 };
	const int difficulty = gameDifficulty.load() >= 0 ? gameDifficulty.load() : eventDifficulty.load();
	if (difficulty >= 0) {
		knownPenalty = Penalties[difficulty];
		penaltyConfirmed = true;
	}
	std::string valueText;
	describingMerc = true;
	std::string text = DescribeResist(Resists[index < 0 || index > 3 ? 0 : index], valueText);
	describingMerc = false;
	return text;
}

// ---- Life / Mana / Stamina / Defense (group 2) ---------------------------------------------------
// Sources: charstats.txt (vanilla 3.4.95032), values in quarter points like the game (Necromancer 1.5 life per level).
struct PoolStart {
	const char* animCode;
	int stamina;                       // stamina at level 1
	int lifeLevel, staminaLevel, manaLevel;      // per level, quarter points
	int lifeVit, staminaVit, manaEnergy;         // per attribute point, quarter points
	int runDrain;                      // charstats RunDrain
};
static constexpr PoolStart PoolStarts[] = {
	{ "AM", 84, 8, 4, 6, 12, 4, 6, 20 }, { "SO", 74, 4, 4, 8, 8, 4, 8, 20 }, { "NE", 79, 6, 4, 8, 8, 4, 8, 20 },
	{ "PA", 89, 8, 4, 6, 12, 4, 6, 20 }, { "BA", 92, 8, 4, 4, 16, 4, 4, 20 }, { "DZ", 84, 6, 4, 8, 8, 4, 8, 20 },
	{ "AI", 95, 8, 5, 6, 12, 5, 7, 15 }, { "WK", 86, 8, 4, 6, 12, 4, 8, 20 },
};
static constexpr int HpAdd = 30;  // charstats hpadd (same for every class)

// monlvl.txt L-TH / L-TH(N) / L-TH(H), monster level 1..99: attack rating of a monster with 100% in monstats.
static constexpr int MonsterToHit[3][99] = {
#include "monster_tohit.inc"
};

static auto FindPoolStart(const ClassInfo* cls) -> const PoolStart* {
	if (cls == nullptr) return nullptr;
	for (const PoolStart& start : PoolStarts) {
		if (std::strcmp(start.animCode, cls->animCode) == 0) return &start;
	}
	return nullptr;
}

// "2", "1.5", "1.25", "1.75" from quarter points.
static auto Quarter(int q) -> std::string {
	static const char* const Fractions[] = { "", ".25", ".5", ".75" };
	return std::to_string(q / 4) + Fractions[q % 4];
}

static auto Tenths(int tenths) -> std::string {
	return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10);
}

static auto Plus(int value) -> std::string {
	return (value < 0 ? "" : "+") + std::to_string(value);
}

// Per-item values of a stat (sockets, runewords and charms included), shifted (maxhp/maxmana/maxstamina are x256).
static auto NativeItemPartsShifted(int statId, int shift) -> std::vector<Part> {
	std::vector<Part> parts = NativeItemParts(statId);
	for (Part& part : parts) part.value >>= shift;
	std::vector<Part> out;
	for (const Part& part : parts) if (part.value != 0) out.push_back(part);
	return out;
}

// Item defense per slot, read from the item's own tooltip line "Defense: N" (enhanced defense already applied).
static auto ItemDefenseParts() -> std::vector<Part> {
	std::vector<Part> parts;
	for (const ItemReport& entry : lastReport) {
		if (std::strcmp(entry.status, "counted") != 0 || entry.where.rfind("equipped ", 0) != 0) continue;
		const std::string text = StripColours(entry.tooltip);
		const size_t at = text.find("Defense: ");
		if (at == std::string::npos) continue;
		AddPart(parts, SlotLabel(entry.where), std::atoi(text.c_str() + at + 9));
	}
	// flat defense on items without a "Defense: N" base line (Metalgrid +350 on the amulet, rings, weapons, charms):
	// stat 31 (armorclass) + 214 (item_armor_perlevel, x level >> 3). Before, it showed up as "Other" x all percentages.
	std::int32_t level = 0;
	(void)ReadPlayerStat(12, level);
	for (const ItemReport& entry : lastReport) {
		if (std::strcmp(entry.status, "counted") != 0 || entry.runtimeId == 0) continue;
		if (StripColours(entry.tooltip).find("Defense: ") != std::string::npos) continue;
		std::int32_t flat = 0, perLevel = 0;
		(void)NativeItemStat(entry.runtimeId, 31, flat);
		if (NativeItemStat(entry.runtimeId, 214, perLevel)) flat += static_cast<std::int32_t>((static_cast<long long>(perLevel) * level) >> 3);
		if (flat != 0) AddPart(parts, SlotLabel(entry.where), flat);
	}
	return parts;
}

// Active skills / auras / curses that give a stat, with their own values (same reading as SkillLines). When the
// values do not add up to `remainder`, one part with the joined names (or "Other effects") carries the remainder.
static auto StateParts(int statId, int remainder, bool merc = false) -> std::vector<Part> {
	std::vector<Part> out;
	if (remainder == 0) return out;
	struct Active { std::string name; int state; };
	std::vector<Active> active;
	const int mask = StatMask(statId);
	if (skillsFromGame && mask != 0) {
		for (const StateSource& source : StateSources) {
			if (!StateGives(source, mask, statId, merc)) continue;
			bool seen = false;
			for (const Active& a : active) seen = seen || a.name == source.name;
			if (!seen) active.push_back({ source.name, source.state });
		}
	}
	if (!active.empty()) {
		for (int shift : { 0, 16, 8 }) {
			std::vector<int> values;
			int sum = 0;
			bool ok = true;
			for (const Active& a : active) {
				std::int32_t raw = 0;
				if (!NativeStateStat(a.state, statId, raw, merc)) { ok = false; break; }
				values.push_back(raw >> shift);
				sum += raw >> shift;
			}
			if (!ok) break;
			if (sum == remainder) {
				for (size_t i = 0; i < active.size(); ++i) {
					if (values[i] != 0) out.push_back({ active[i].name, values[i], std::string() });
				}
				return out;
			}
		}
	}
	std::vector<std::string> names;
	for (const Active& a : active) names.push_back(a.name);
	out.push_back({ names.empty() ? std::string("Other effects") : JoinNames(names), remainder, names.empty() ? "grey" : "" });
	return out;
}

// Sum of a stat over the active skills / auras that carry it (raw value; >> 16 when it is stored shifted).
static auto StateSum(int statId) -> int {
	int sum = 0;
	const int mask = StatMask(statId);
	if (!skillsFromGame || mask == 0) return 0;
	std::vector<int> seen;
	for (const StateSource& source : StateSources) {
		if (!StateGives(source, mask, statId)) continue;
		if (std::find(seen.begin(), seen.end(), source.state) != seen.end()) continue;
		seen.push_back(source.state);
		std::int32_t raw = 0;
		if (NativeStateStat(source.state, statId, raw)) sum += (raw > 0xFFFF || raw < -0xFFFF) ? (raw >> 16) : raw;
	}
	return sum;
}

static auto ReadNumberText(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel, const char* name, int& value) -> bool {
	return ReadPercentText(context, panel, name, value) && value >= 0;
}

// Gold slot names joined, for a % line ("Maximum life: +5%  Armor").
static auto SlotNames(const std::vector<Part>& parts) -> std::string {
	std::string out;
	for (const Part& part : parts) out += (out.empty() ? "" : Dot) + part.label;
	return out.empty() ? out : "   " + CGold + out;
}

// Items total + one line per slot (two per line), values without a unit.
static auto ItemTotalLines(const std::vector<Part>& parts) -> std::string {
	if (parts.empty()) return std::string();
	valueUnit = "";
	const std::string text = "\n" + CWhite + "Items: " + ValueColour(SumParts(parts)) + Plus(SumParts(parts)) + ItemLines(parts);
	valueUnit = "%";
	return text;
}

// "Battle Orders: +35% (+549)" lines; base = the value the percentages apply to.
static auto PercentLines(const std::vector<Part>& states, int base, int lastRemainder = 0) -> std::string {
	std::string out;
	for (size_t i = 0; i < states.size(); ++i) {
		const Part& part = states[i];
		const std::string& colour = part.note == "grey" ? CGrey : COrange;
		const int extra = i + 1 == states.size() ? lastRemainder : 0;
		out += "\n" + colour + part.label + ": " + ValueColour(part.value) + Plus(part.value) + "%" + CWhite + " (" + Plus(base * part.value / 100 + extra) + ")";
	}
	return out;
}

// The flat value F behind a shown total T = F + F * pct / 100.
static auto FlatOf(int total, int pct) -> int {
	if (pct <= -100) return total;
	int flat = static_cast<int>(static_cast<long long>(total) * 100 / (100 + pct));
	for (int f = flat - 3; f <= flat + 3; ++f) {
		if (f >= 0 && f + f * pct / 100 == total) return f;
	}
	return flat;
}

// ---- mercenary Life / Strength / Dexterity / Damage / Defense tooltips ------------------------------------
// Base values from hireling.txt (merc_data.inc): the row with the highest Level <= the merc's level for its monstats
// class, plus (level - row level) x per-level (Str, Dex and damage per level in eighths, rounded down like D2Planner).
struct MercRow { int cls, level, hp, hpLvl, def, defLvl, str, strLvl, dex, dexLvl, ar, arLvl, dmgMin, dmgMax, dmgLvl; };
static constexpr MercRow MercRows[] = {
#include "merc_data.inc"
};
struct WeaponBonus { const char* code; int str, dex; };
static constexpr WeaponBonus WeaponBonuses[] = {
#include "merc_weapon_bonus.inc"
};

// A mercenary that a mod added: his rows come from the loaded hireling table. Asked once per class; UI thread.
static auto AddedMercRows(int cls) -> const std::vector<MercRow>& {
	namespace Tab = D2RL::DataTables;
	static const char* const Columns[] = {"Class", "Level", "HP", "HP/Lvl", "Defense", "Def/Lvl", "Str", "Str/Lvl", "Dex", "Dex/Lvl", "AR", "AR/Lvl", "Dmg-Min", "Dmg-Max", "Dmg/Lvl"};
	static int askedFor = -1;
	static std::vector<MercRow> rows;
	if (askedFor == cls) return rows;
	askedFor = cls;
	rows.clear();
	const D2RL::DataTableService* tables = nullptr;
	if (scanContext == nullptr || scanContext->QueryService(&tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(tables, D2RL::DataTableServiceReadColumnFieldEnd)) return rows;
	Tab::ColumnInfo columns[1 + std::size(Columns)] {};
	for (std::size_t i = 0; i < std::size(columns); ++i) {
		columns[i].structSize = Tab::ColumnInfoSize;
		if (tables->getColumnInfo(scanContext, Tab::TableId::Hireling, i == 0 ? "Version" : Columns[i - 1], &columns[i]) != Tab::Result::Success) return rows;
	}
	for (std::uint32_t index = 0; index < 4096; ++index) {
		Tab::RowView view {};
		view.structSize = Tab::RowViewSize;
		if (tables->getRow(scanContext, Tab::Bank::Rotw, Tab::TableId::Hireling, index, &view) != Tab::Result::Success) break;
		int cells[std::size(columns)] {};
		bool ok = true;
		for (std::size_t i = 0; i < std::size(columns) && ok; ++i) {
			Tab::ColumnValue value {};
			value.structSize = Tab::ColumnValueSize;
			value.type       = columns[i].type;
			ok = tables->readColumn(scanContext, &view, &columns[i], &value) == Tab::Result::Success;
			cells[i] = static_cast<int>(value.integer);
		}
		if (!ok || cells[0] != 100 || cells[1] != cls) continue;
		const MercRow row {cells[1], cells[2], cells[3], cells[4], cells[5], cells[6], cells[7], cells[8], cells[9], cells[10], cells[11], cells[12], cells[13], cells[14], cells[15]};
		// several types of one mercenary share their values: one row per level is enough, lowest level first
		const auto at = std::find_if(rows.begin(), rows.end(), [&](const MercRow& other) { return other.level >= row.level; });
		if (at == rows.end() || at->level != row.level) rows.insert(at, row);
	}
	return rows;
}

template <typename Rows>
static auto MercRowIn(const Rows& rows, int cls, int level) -> const MercRow* {
	const MercRow* best = nullptr;
	const MercRow* first = nullptr;
	for (const MercRow& row : rows) {
		if (row.cls != cls) continue;
		if (first == nullptr) first = &row;
		if (row.level <= level) best = &row;
	}
	return best != nullptr ? best : first;
}

static auto MercRowFor(int cls, int level) -> const MercRow* {
	const MercRow* row = MercRowIn(MercRows, cls, level);
	return row != nullptr ? row : MercRowIn(AddedMercRows(cls), cls, level);
}

static auto MercClassName(int cls) -> const char* {
	switch (cls) {
	case 271: return "Rogue Scout";
	case 338: return "Desert Mercenary";
	case 359: return "Iron Wolf";
	case 560: case 561: return "Barbarian";
	default: return "Mercenary";
	}
}

// Per-slot values of a stat on the mercenary's items (x256 stats: shift 8).
static auto MercItemParts(int statId, int shift = 0) -> std::vector<Part> {
	std::uint32_t codes[16] {};
	std::int32_t values[16] {};
	const int count = NativeMercItemStats(statId, codes, values, 16);
	std::vector<Part> parts;
	for (int i = 0; i < count; ++i) AddPart(parts, SlotOfCode(codes[i]), values[i] >> shift);
	return parts;
}

// "+N (based on character level)" items on the merc: value x merc level >> shift.
static auto AddMercPerLevel(std::vector<Part>& items, int statId, int shift, int level) -> int {
	int sum = 0;
	for (const Part& part : MercItemParts(statId)) {
		const int value = static_cast<int>((static_cast<long long>(part.value) * level) >> shift);
		AddPart(items, part.label, value);
		sum += value;
	}
	return sum;
}

static auto MercStat(int statId) -> int {
	std::int32_t value = 0;
	bool hasMerc = false;
	(void)ReadMercStat(statId, value, hasMerc);
	return value;
}

static auto StateLines(const std::vector<Part>& states, const char* unit) -> std::string {
	std::string out;
	for (const Part& part : states) {
		out += "\n" + (part.note == "grey" ? CGrey : COrange) + part.label + ": " + ValueColour(part.value) + Plus(part.value) + unit;
	}
	return out;
}

auto MercPoolTooltip(int which, const std::string& shown) -> std::string {
	static const char* const Titles[] = { "Life", "Strength", "Dexterity", "Damage", "Defense" };
	if (which < 0 || which > 4) which = 0;
	const char* const title = Titles[which];
	std::int32_t level = 0, cls = 0;
	bool hasMerc = false;
	if (!ReadMercStat(12, level, hasMerc) || !hasMerc || !NativeMercClass(cls)) {
		return CWhite + title + CGrey + "\n(mercenary values not readable)";
	}
	const MercRow* row = MercRowFor(cls, level);
	if (row == nullptr) {
		return CWhite + title + CGrey + "\n(mercenary type " + Num(cls) + " not in hireling.txt)";
	}
	const int d = level - row->level;
	const std::string footer = "\n\n" + CGrey + MercClassName(cls) + ", level " + Num(level) + " (hireling.txt row level " + Num(row->level) + ")";
	std::string text;

	if (which == 0) {  // Life
		const int total = MercStat(7) >> 8;
		const int pct = MercStat(76);
		const int base = row->hp;
		const int levels = d * row->hpLvl;
		std::vector<Part> items = MercItemParts(7, 8);
		const int perLevelItems = AddMercPerLevel(items, 216, 3 + 8, level);
		const int multiplied = FlatOf(total, pct);
		const int rest = multiplied - (base + levels + SumParts(items));
		text = CRed + "Life: " + Num(total);
		text += "\n" + CWhite + Bullet + "Increased by:";
		text += "\n" + CGrey + "Base value (level " + Num(row->level) + "): " + CWhite + Num(base);
		text += "\n" + CGrey + "Levels: " + CWhite + Plus(levels) + CGrey + " (" + Num(d) + " x " + Num(row->hpLvl) + ")";
		if (rest > 1 || rest < -1) text += "\n" + CGrey + "Other: " + CWhite + Plus(rest);
		text += ItemTotalLines(items);
		(void)perLevelItems;
		const std::vector<Part> itemPct = MercItemParts(76);
		const std::vector<Part> states = StateParts(76, pct - SumParts(itemPct), true);
		text += PercentLines(states, multiplied);
		if (!itemPct.empty()) {
			const int sum = SumParts(itemPct);
			text += "\n" + CWhite + "Maximum life: " + ValueColour(sum) + Plus(sum) + "%" + CWhite + " (" + Plus(multiplied * sum / 100) + ")" + SlotNames(itemPct);
		}
		const int regen = MercStat(74);
		if (regen != 0) text += "\n\n" + CWhite + "Replenish life: " + ValueColour(regen) + Plus(regen) + SlotNames(MercItemParts(74));
		return text + footer;
	}

	if (which == 1 || which == 2) {  // Strength / Dexterity
		const int statId = which == 1 ? 0 : 2;
		const int total = MercStat(statId);
		const int base = which == 1 ? row->str : row->dex;
		const int perLvl = which == 1 ? row->strLvl : row->dexLvl;
		const int levels = d * perLvl / 8;
		const std::vector<Part> items = MercItemParts(statId);
		const int rest = total - base - levels - SumParts(items);
		text = CWhite + title + ": " + Num(total);
		text += "\n" + CWhite + Bullet + "Increased by:";
		text += "\n" + CGrey + "Base value (level " + Num(row->level) + "): " + CWhite + Num(base);
		text += "\n" + CGrey + "Levels: " + CWhite + Plus(levels) + CGrey + " (" + Num(d) + " x " + Num(perLvl) + "/8)";
		text += ItemTotalLines(items);
		if (rest != 0) {
			text += StateLines(StateParts(statId, rest, true), "");
		}
		std::uint32_t codes[16] {};
		std::int32_t values[16] {};
		const int count = NativeMercItemStats(statId, codes, values, 16);
		for (int i = 0; i < count; ++i) {
			const std::string code = CodeText(codes[i]);
			for (const WeaponBonus& w : WeaponBonuses) {
				const int bonus = which == 1 ? w.str : w.dex;
				if (code == w.code && bonus != 0) {
					text += "\n\n" + CWhite + "Damage bonus: " + CBlue + Plus(total * bonus / 100) + "%" + CGrey + " (" + Num(bonus) + "% of " + title + ", weapon)";
				}
			}
		}
		return text + footer;
	}

	if (which == 4) {  // Defense
		// The window shows the unit's armorclass total + Dexterity / 4 (NecroLab's Iron Wolf: 1973 + 125 / 4 = 2004).
		const int stat = MercStat(31);
		const int dexPart = MercStat(2) / 4;
		const int pct = MercStat(171);
		const int base = row->def;
		const int levels = d * row->defLvl;
		std::vector<Part> items = MercItemParts(31);
		AddMercPerLevel(items, 214, 3, level);
		const int multiplied = FlatOf(stat, pct);
		const int rest = multiplied - (base + levels + SumParts(items));
		text = CWhite + "Defense: " + Num(stat + dexPart);
		text += "\n" + CWhite + Bullet + "Increased by:";
		text += "\n" + CGrey + "Base value (level " + Num(row->level) + "): " + CWhite + Num(base);
		text += "\n" + CGrey + "Levels: " + CWhite + Plus(levels) + CGrey + " (" + Num(d) + " x " + Num(row->defLvl) + ")";
		if (rest > 1 || rest < -1) text += "\n" + CGrey + "Other: " + CWhite + Plus(rest);
		text += ItemTotalLines(items);
		text += PercentLines(StateParts(171, pct, true), multiplied);
		if (dexPart != 0) text += "\n" + CWhite + "Dexterity: " + CBlue + Plus(dexPart) + CGrey + " (" + Num(MercStat(2)) + " / 4)";
		return text + footer;
	}

	// Damage: weapon (its own min/max, enhanced damage applied by the game) + hireling base damage, then
	// x (100 + Str/Dex bonus + damage % from auras and items) / 100.
	int wMin = 0, wMax = 0, strBonus = 0, dexBonus = 0;
	std::string weaponName;
	{
		std::uint32_t codes[16] {};
		std::int32_t mins[16] {}, maxs[16] {}, mins2[16] {}, maxs2[16] {};
		const int count = NativeMercItemStats(21, codes, mins, 16);
		NativeMercItemStats(22, codes, maxs, 16);
		NativeMercItemStats(23, codes, mins2, 16);
		NativeMercItemStats(24, codes, maxs2, 16);
		for (int i = 0; i < count; ++i) {
			const WeaponData* w = FindWeapon(codes[i]);
			if (w == nullptr) continue;
			weaponName = w->name;
			wMin = mins2[i] > 0 ? mins2[i] : mins[i];
			wMax = maxs2[i] > 0 ? maxs2[i] : maxs[i];
			const std::string code = CodeText(codes[i]);
			for (const WeaponBonus& b : WeaponBonuses) {
				if (code == b.code) { strBonus = b.str; dexBonus = b.dex; }
			}
			break;
		}
	}
	const int baseMin = row->dmgMin + d * row->dmgLvl / 8;
	const int baseMax = row->dmgMax + d * row->dmgLvl / 8;
	// (checked on AssaLab's Rogue 982-3024 and NecroLab's Iron Wolf 203-311, both exact): weapon damage (its own ED
	// already applied on the item; merc stats 18 min / 17 max hold only the OTHER items' ED, e.g. Fortitude +300%) + hireling
	// base, x (100 + Str/Dex bonus + ED + damage % from auras, stat 25) / 100, plus fire/lightning/magic/cold and poison.
	const int str = MercStat(0), dex = MercStat(2);
	const int fromStr = str * strBonus / 100;
	const int fromDex = dex * dexBonus / 100;
	const int edMin = MercStat(18), edMax = MercStat(17);
	const int auraPct = MercStat(25);
	// damage % auras on the merc by state (its own aura, an item aura like Faith's Fanaticism, or the player's).
	// stat 25 has no bit in StateSources, so StateParts named them "Other effects" (AssaLab's Rogue +144%).
	std::vector<Part> states;
	{
		static constexpr struct { int state; const char* name; } DamageAuras[] = {
			{ 33, "Might" }, { 42, "Concentration" }, { 49, "Fanaticism" }, { 38, "Thorns" }, { 9, "Amplify Damage" },
			{ 32, "Battle Orders" }, { 51, "Battle Command" }, { 95, "Berserk" },
		};
		int sum = 0;
		for (const auto& a : DamageAuras) {
			if (!NativeStateActive(a.state, true)) continue;
			std::int32_t raw = 0;
			if (!NativeStateStat(a.state, 25, raw, true) || raw == 0) continue;
			const int value = (raw > 0xFFFF || raw < -0xFFFF) ? (raw >> 16) : raw;
			states.push_back({ a.name, value, std::string() });
			sum += value;
		}
		if (sum != auraPct) states.push_back({ "Other effects", auraPct - sum, "grey" });
	}
	const int pctMin = fromStr + fromDex + auraPct + edMin;
	const int pctMax = fromStr + fromDex + auraPct + edMax;
	struct Elem { const char* name; const std::string* colour; int minStat, maxStat; };
	const Elem elems[] = { { "Fire", &CRed, 48, 49 }, { "Lightning", &CYellow, 50, 51 }, { "Magic", &COrange, 52, 53 }, { "Cold", &CBlue, 54, 55 } };
	int eMin = 0, eMax = 0;
	std::string elemLines;
	for (const Elem& e : elems) {
		const int lo = MercStat(e.minStat), hi = MercStat(e.maxStat);
		if (lo == 0 && hi == 0) continue;
		eMin += lo;
		eMax += hi;
		elemLines += "\n" + *e.colour + e.name + ": " + CWhite + Num(lo) + "-" + Num(hi);
	}
	{
		const int lo = MercStat(57), hi = MercStat(58), len = MercStat(59);
		if (hi > 0 && len > 0) {
			const int pMin = lo * len / 256, pMax = hi * len / 256;
			elemLines += "\n" + CGreen + "Poison: " + CWhite + Num(pMin) + "-" + Num(pMax) + CGrey + " (over " + Num(len / 25) + "s)";
			eMin += pMin;  // NecroLab's Iron Wolf: 128-236 + Spirit's 75 poison = the window's 203-311
			eMax += pMax;
		}
	}
	const int sumMin = static_cast<int>(static_cast<long long>(wMin + baseMin) * (100 + pctMin) / 100) + eMin;
	const int sumMax = static_cast<int>(static_cast<long long>(wMax + baseMax) * (100 + pctMax) / 100) + eMax;
	int shownMin = -1, shownMax = -1;
	{
		const size_t dash = shown.find('-');
		if (dash != std::string::npos) {
			shownMin = std::atoi(shown.c_str());
			shownMax = std::atoi(shown.c_str() + dash + 1);
		}
	}
	text = CWhite + "Damage: " + (shownMax > 0 ? Num(shownMin) + "-" + Num(shownMax) : Num(sumMin) + "-" + Num(sumMax));
	text += "\n" + CWhite + Bullet + "Made of:";
	if (!weaponName.empty()) {
		text += "\n" + CGold + "Weapon: " + CWhite + Num(wMin) + "-" + Num(wMax) + CGrey + " (" + weaponName + ")";
	} else {
		text += "\n" + CGrey + "No weapon";
	}
	text += "\n" + CGrey + "Mercenary base: " + CWhite + Num(baseMin) + "-" + Num(baseMax) + CGrey + " (" + Num(row->dmgMin) + "-" + Num(row->dmgMax) + " + " + Num(d) + " x " + Num(row->dmgLvl) + "/8)";
	text += "\n" + CWhite + Bullet + "Multiplied by " + Num(100 + pctMin) + (pctMin != pctMax ? "/" + Num(100 + pctMax) : std::string()) + "%:";
	if (fromStr != 0) text += "\n" + CGrey + "Strength: " + CBlue + Plus(fromStr) + "%" + CGrey + " (" + Num(strBonus) + "% of " + Num(str) + ")";
	if (fromDex != 0) text += "\n" + CGrey + "Dexterity: " + CBlue + Plus(fromDex) + "%" + CGrey + " (" + Num(dexBonus) + "% of " + Num(dex) + ")";
	if (edMin != 0 || edMax != 0) {
		const std::vector<Part> edParts = MercItemParts(17);
		text += "\n" + CGrey + "Enhanced damage: " + CBlue + Plus(edMax) + "%" + (edMin != edMax ? CGrey + " (min " + Plus(edMin) + "%)" : std::string()) + SlotNames(edParts);
	}
	if (auraPct != 0) text += StateLines(states, "%");
	if (!elemLines.empty()) text += "\n" + CWhite + Bullet + "Added:" + elemLines;
	if (shownMax > 0 && (shownMin != sumMin || shownMax != sumMax)) {
		text += "\n" + CGrey + "Our sum: " + Num(sumMin) + "-" + Num(sumMax) + " (differs from the window: a part is not known yet)";
	}
	return text + footer;
}

enum class Pool { Life, Mana, Stamina };

// Last numbers behind each pool tooltip, printed by "skbp" (checking the breakdown against the game).
struct PoolCheck { int total, pct, multiplied, base, levels, fromAttr, afterPct, items, rest; };
static PoolCheck lastPoolCheck[3] {};

static auto DescribePool(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel, Pool pool, const ClassInfo* cls) -> std::string {
	const PoolStart* ps = FindPoolStart(cls);
	const char* const widget = pool == Pool::Life ? "MaxHP" : pool == Pool::Mana ? "MaxMana" : "MaxStamina";
	const char* const title  = pool == Pool::Life ? "Life" : pool == Pool::Mana ? "Mana" : "Stamina";
	const std::string& colour = pool == Pool::Life ? CRed : pool == Pool::Mana ? CBlue : CYellow;
	int total = 0;
	std::int32_t level = 0, attribute = 0;
	if (!ReadNumberText(context, panel, widget, total) || !ReadPlayerStat(12, level)) {
		return colour + title + CGrey + "\n(game values not readable)";
	}
	const int attrStat = pool == Pool::Mana ? 1 : 3;
	(void)ReadPlayerStat(attrStat, attribute);
	const int pctStat = pool == Pool::Life ? 76 : pool == Pool::Mana ? 77 : 162;
	std::int32_t pct = 0, passivePct = 0;
	(void)ReadPlayerStat(pctStat, pct);
	if (pool == Pool::Stamina) {
		// the stamina percentages (Battle Orders 162, Increased Stamina 163) are not in the unit's total
		// (both read 0 in game), so they are summed from the active skills' own stat lists.
		pct = StateSum(162);
		passivePct = StateSum(163);
		pct += passivePct;
	}
	std::string text = colour + title + ": " + Num(total);
	text += "\n" + CWhite + Bullet + (pool == Pool::Life ? "Represents the damage you can take before dying"
		: pool == Pool::Mana ? "Primary resource for casting skills" : "How far you can run before tiring out");
	if (ps == nullptr) {
		return text + CGrey + "\n(class not recognised)";
	}
	const int startAttr = StartValue(cls, attrStat);
	const int base = pool == Pool::Life ? startAttr + HpAdd : pool == Pool::Mana ? startAttr : ps->stamina;
	const int perLevel = pool == Pool::Life ? ps->lifeLevel : pool == Pool::Mana ? ps->manaLevel : ps->staminaLevel;
	const int perPoint = pool == Pool::Life ? ps->lifeVit : pool == Pool::Mana ? ps->manaEnergy : ps->staminaVit;
	const int levels = (level - 1) * perLevel / 4;
	const int points = attribute - startAttr;
	const int fromAttr = points * perPoint / 4;
	// Vitality / Energy from items adds to the pool AFTER the percentages (Battle Orders, +% max life) are applied;
	// the base value, levels, spent points, quests and flat +life/+mana items are multiplied (from the game's
	// numbers: 354 mana = (10 + 88 + 40) x 2.22 + 48 item Energy).
	const int itemPoints = SumParts(NativeItemParts(attrStat));
	const int afterPct = itemPoints * perPoint / 4;
	std::vector<Part> items = NativeItemPartsShifted(pool == Pool::Life ? 7 : pool == Pool::Mana ? 9 : 11, 8);
	int perLevelItems = 0;
	// "+N (based on character level)" items: item_hp_perlevel 216 / item_mana_perlevel 217 (x256, op 2 >> 3) and
	// item_stamina_perlevel 242 (op 2 >> 3).
	{
		const int perLevelStat = pool == Pool::Life ? 216 : pool == Pool::Mana ? 217 : 242;
		const int shift = pool == Pool::Stamina ? 3 : 3 + 8;
		for (const Part& part : NativeItemParts(perLevelStat)) {
			const int value = static_cast<int>((static_cast<long long>(part.value) * level) >> shift);
			AddPart(items, part.label, value);
			perLevelItems += value;
		}
	}
	// per-level items are added after the percentages too (BrawlerGear: Armor +133, Quests then exactly 60).
	const int multiplied = FlatOf(total - afterPct - perLevelItems, pct);
	const int rest = multiplied - (base + levels + (fromAttr - afterPct) + (SumParts(items) - perLevelItems));
	text += "\n" + CWhite + Bullet + "Increased by:";
	text += "\n" + CGrey + "Base value (level 1): " + CWhite + Num(base);
	text += "\n" + CGrey + "Levels: " + CWhite + Plus(levels) + CGrey + " (" + Num(level - 1) + " x " + Quarter(perLevel) + ")";
	text += "\n" + CGrey + (pool == Pool::Mana ? "Energy: " : "Vitality: ") + CWhite + Plus(fromAttr) + CGrey + " (" + Num(points) + (points == 1 ? " point x " : " points x ") + Quarter(perPoint) + ")";
	// Life quests (Potion of Life, +20 per difficulty): up to 60; anything beyond that is shown as "Other".
	int other = rest;
	if (pool == Pool::Life && rest >= 18) {
		const int quests = rest >= 58 ? 60 : rest >= 38 ? 40 : 20;
		text += "\n" + CGrey + "Quests: " + CWhite + Plus(quests);
		other = rest - quests;
	}
	if (other > 1 || other < -1) {
		text += "\n" + CGrey + "Other: " + CWhite + Plus(other);
	}
	text += ItemTotalLines(items);
	// Percentages: items (max life / max mana %) and skills (Battle Orders, Oak Sage, Increased Stamina ...).
	std::vector<Part> itemPct = pool == Pool::Stamina ? std::vector<Part>() : NativeItemParts(pctStat);
	std::vector<Part> states = StateParts(pctStat, pct - SumParts(itemPct) - passivePct);
	for (const Part& part : StateParts(163, passivePct)) states.push_back(part);
	// the game keeps pools in 1/256 units, so the shown total can be 1 above the floored parts (BarbLab BO:
	// 1856 x 2.16 = 4008.96 -> 4009). The rounding remainder goes to the last percent line so the lines add up.
	int pctRemainder = (total - afterPct - perLevelItems) - multiplied;
	for (const Part& part : states) pctRemainder -= multiplied * part.value / 100;
	if (!itemPct.empty()) pctRemainder -= multiplied * SumParts(itemPct) / 100;
	if (pctRemainder < -2 || pctRemainder > 2) pctRemainder = 0;
	if (itemPct.empty()) {
		text += PercentLines(states, multiplied, pctRemainder);
	} else {
		text += PercentLines(states, multiplied);
		const int sum = SumParts(itemPct);
		text += "\n" + CWhite + (pool == Pool::Life ? "Maximum life: " : "Maximum mana: ") + ValueColour(sum) + Plus(sum) + "%" + CWhite + " (" + Plus(multiplied * sum / 100 + pctRemainder) + ")" + SlotNames(itemPct);
	}
	lastPoolCheck[static_cast<int>(pool)] = { total, pct, multiplied, base, levels, fromAttr, afterPct, SumParts(items), rest };
	// Extra rows (d2planner): replenish life, mana regeneration, stamina drain and regeneration.
	if (pool == Pool::Life) {
		std::int32_t regen = 0;
		if (ReadPlayerStat(74, regen) && regen != 0) {
			text += "\n";
			text += "\n" + CWhite + "Replenish life: " + ValueColour(regen) + Plus(regen) + CWhite + " (" + Tenths(regen) + " per second)" + SlotNames(NativeItemParts(74));
		}
	} else if (pool == Pool::Mana) {
		std::int32_t bonus = 0;
		(void)ReadPlayerStat(27, bonus);
		// Per frame: mana * 256 * (100 + bonus) / (100 * 25 * 120) in 1/256 points; 25 frames per second.
		const long long perFrame = static_cast<long long>(total) * 256 * (100 + bonus) / (100LL * 25 * 120);
		text += "\n";
		text += "\n" + CWhite + "Mana regeneration: " + CBlue + Tenths(static_cast<int>(perFrame * 25 * 10 / 256)) + CWhite + " per second";
		if (bonus != 0) {
			const std::vector<Part> itemRegen = NativeItemParts(27);
			text += "\n" + CWhite + "Regenerate mana: " + ValueColour(bonus) + Plus(bonus) + "%" + SlotNames(itemRegen);
			for (const Part& part : StateParts(27, bonus - SumParts(itemRegen))) {
				text += "\n" + (part.note == "grey" ? CGrey : COrange) + part.label + ": " + ValueColour(part.value) + Plus(part.value) + "%";
			}
		}
	} else {
		std::int32_t slower = 0, heal = 0;
		(void)ReadPlayerStat(154, slower);
		(void)ReadPlayerStat(28, heal);
		if (slower > 90) slower = 90;
		// Running drains RunDrain * 2 / 256 per frame (stamina is held x256), less the slower-drain bonus.
		const int drainHundredths = ps->runDrain * 2 * 25 * 100 * (100 - slower) / 100 / 256;  // per second x100
		text += "\n";
		if (drainHundredths > 0) {
			text += "\n" + CWhite + "Drain: " + CBlue + Tenths(drainHundredths / 10) + CWhite + " per second while running";
			const auto runs = total * 100 / drainHundredths;
			text += "\n" + CWhite + "Can run for " + CBlue + Num(runs) + CWhite + (runs == 1 ? " second" : " seconds");
		}
		if (slower != 0) {
			text += "\n" + CWhite + "Slower stamina drain: " + CBlue + Num(slower) + "%" + SlotNames(NativeItemParts(154));
		}
		// Standing still: maxstamina * 25 / 256 per second, raised by heal stamina (items, Vigor).
		const long long regenTenths = static_cast<long long>(total) * 25 * 10 * (100 + heal) / 256 / 100;
		text += "\n" + CWhite + "Regeneration: " + CBlue + Tenths(static_cast<int>(regenTenths)) + CWhite + " per second standing";
		if (heal != 0) {
			const std::vector<Part> itemHeal = NativeItemParts(28);
			text += "\n" + CWhite + "Heal stamina: " + ValueColour(heal) + Plus(heal) + "%" + SlotNames(itemHeal);
			for (const Part& part : StateParts(28, heal - SumParts(itemHeal))) {
				text += "\n" + (part.note == "grey" ? CGrey : COrange) + part.label + ": " + ValueColour(part.value) + Plus(part.value) + "%";
			}
		}
		if (regenTenths > 0) {
			const int fills = static_cast<int>((total * 10 + regenTenths / 2) / regenTenths);
			text += "\n" + CWhite + "Full stamina in " + CBlue + Num(fills) + CWhite + (fills == 1 ? " second" : " seconds");
		}
	}
	text += "\n";
	text += "\n" + CGrey + cls->name + ": " + Quarter(perLevel) + " per level, " + Quarter(perPoint) + (pool == Pool::Mana ? " per Energy" : " per Vitality");
	return text;
}

// "25% Level 9 Nova on Striking (Right Hand)" from the item tooltips' "25% Chance to cast level 9 Nova on striking".
// Attack triggers (on striking / on attack / when you kill) go to the Attack Rating title, the rest (when struck / when
// you level-up / when you die) to the Defense tooltip.
static auto ChanceToCastEntries(std::vector<std::string>& out, bool defensive) -> void {
	struct Trigger { const char* text; const char* shown; bool defensive; };
	static constexpr Trigger Triggers[] = {
		{ " on striking", "on Striking", false }, { " on attack", "on Attack", false }, { " when you kill an enemy", "when you Kill an Enemy", false },
		{ " when struck", "when Struck", true }, { " when you level-up", "when you Level-Up", true }, { " when you die", "when you Die", true },
	};
	for (const ItemReport& entry : lastReport) {
		if (std::strcmp(entry.status, "counted") != 0) continue;
		const std::string text = StripColours(entry.tooltip);
		size_t start = 0;
		while (start < text.size()) {
			size_t end = text.find('\n', start);
			if (end == std::string::npos) end = text.size();
			const std::string line = text.substr(start, end - start);
			start = end + 1;
			int chance = 0, level = 0, used = 0;
			if (std::sscanf(line.c_str(), "%d%% Chance to cast level %d %n", &chance, &level, &used) < 2 || used <= 0) continue;
			std::string skill = line.substr(static_cast<size_t>(used));
			std::string lower = skill;
			for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			const Trigger* found = nullptr;
			for (const Trigger& t : Triggers) {
				const size_t n = std::strlen(t.text);
				if (lower.size() > n && lower.compare(lower.size() - n, n, t.text) == 0) { found = &t; skill = skill.substr(0, skill.size() - n); break; }
			}
			if (found == nullptr || found->defensive != defensive) continue;
			out.push_back(CBlue + std::to_string(chance) + "% " + CWhite + "Level " + std::to_string(level) + " " + COrange + skill + " "
				+ CWhite + found->shown + CGrey + " (" + CGold + SlotLabel(entry.where) + CGrey + ")");
		}
	}
}

static auto DescribeDefense(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel, const ClassInfo* classInfo, const Totals& totals) -> std::string {
	int total = 0;
	if (!ReadNumberText(context, panel, "ArmorClass", total)) {
		return CWhite + "Defense" + CGrey + "\n(game values not readable)";
	}
	std::string text = CWhite + "Defense: " + Num(total);
	text += "\n" + CWhite + Bullet + "Your ability to avoid getting hit";
	// Chance to be hit by a monster of the character's level (monlvl attack rating, 100% monster) in this difficulty.
	std::int32_t level = 0;
	const int difficulty = knownPenalty == 0 ? 0 : knownPenalty == -40 ? 1 : knownPenalty == -100 ? 2 : -1;
	if (difficulty >= 0 && ReadPlayerStat(12, level) && level >= 1 && level <= 99) {
		static const char* const Names[] = { "Normal", "Nightmare", "Hell" };
		const int ar = MonsterToHit[difficulty][level - 1];
		int chance = total + ar > 0 ? 100 * ar / (ar + total) : 95;  // same level: the level factor is 1
		if (chance < 5) chance = 5;
		if (chance > 95) chance = 95;
		text += "\n" + CWhite + Bullet + "Chance to be hit by a level " + Num(level) + " monster (" + Names[difficulty] + "): " + CBlue + Num(chance) + "%"
			+ (penaltyConfirmed ? std::string() : CGrey + " (last game)");
	}
	std::int32_t dex = 0, pct = 0;
	(void)ReadPlayerStat(2, dex);
	(void)ReadPlayerStat(171, pct);
	// chance to block (like the game's own Defense tooltip). The shield's tooltip "Chance to Block: N%" already holds the
	// shield's block, its own +block and the class bonus (charstats BlockFactor); other items' toblock (stat 20) and Holy Shield
	// are added; the game then scales it by (Dexterity - 15) / (2 x level), maximum 75%.
	std::string blockText;
	if (level <= 0) (void)ReadPlayerStat(12, level);
	{
		// the shield's tooltip value is capped at 75% and already holds Holy Shield, so the base comes from the game data:
		// armor.txt block of the shield + charstats BlockFactor (class) + every item's toblock (stat 20, the shield's own included).
		struct ShieldBlock { const char* code; int block; };
		static constexpr ShieldBlock ShieldBlocks[] = {
#include "shield_block.inc"
		};
		int shieldBlock = -1;
		std::string shieldSlot;
		for (const ItemReport& entry : lastReport) {
			if (std::strcmp(entry.status, "counted") != 0 || entry.where.rfind("equipped ", 0) != 0) continue;
			for (const ShieldBlock& sb : ShieldBlocks) {
				if (entry.code == sb.code) { shieldBlock = sb.block; shieldSlot = SlotLabel(entry.where); break; }
			}
			if (shieldBlock >= 0) break;
		}
		const char* const animCode = classInfo != nullptr ? classInfo->animCode : "";
		const int classBlock = std::strcmp(animCode, "PA") == 0 ? 30
			: (std::strcmp(animCode, "SO") == 0 || std::strcmp(animCode, "NE") == 0 || std::strcmp(animCode, "DZ") == 0) ? 20 : 25;
		// Assassin Weapon Block (passive_weaponblock 348): a flat chance with two claws, not changed by Dexterity,
		// level or +block items; it only works while standing still or attacking.
		std::int32_t weaponBlock = 0;
		(void)ReadPlayerStat(348, weaponBlock);
		// the passive's value is not in the unit total; it sits in the passive state's own list (state 155 weaponblock).
		if (weaponBlock <= 0) {
			std::int32_t raw = 0;
			if (NativeStateStat(155, 348, raw)) weaponBlock = raw;
		}
		const WeaponData* rightWeapon = FindWeapon(totals.rightCode);
		const WeaponData* leftWeapon  = FindWeapon(totals.leftCode);
		const bool twoClaws = rightWeapon != nullptr && leftWeapon != nullptr
			&& std::strcmp(rightWeapon->wclass, "HT1") == 0 && std::strcmp(leftWeapon->wclass, "HT1") == 0;
		if (shieldBlock < 0 && weaponBlock > 0 && twoClaws) {
			const int chance = weaponBlock > 75 ? 75 : static_cast<int>(weaponBlock);
			text += "\n" + CWhite + Bullet + "Chance to block: " + CBlue + Num(chance) + "%" + CGrey + " (Weapon Block)";
			blockText += "\n";
			blockText += "\n" + COrange + "Weapon Block: " + CBlue + Num(static_cast<int>(weaponBlock)) + "%" + CGrey + " with two claws";
			blockText += "\n" + CGrey + "Not changed by Dexterity, level or +block items";
			blockText += "\n" + CGrey + "Only while standing still or attacking";
		} else if (shieldBlock < 0) {
			text += "\n" + CWhite + Bullet + "Chance to block: " + CBlue + "0%"
				+ CGrey + (weaponBlock > 0 || (classInfo != nullptr && std::strcmp(classInfo->animCode, "AI") == 0 && twoClaws)
					? (twoClaws ? " (no shield, no Weapon Block)" : " (Weapon Block needs two claws)") : " (no shield)");
		} else {
			const std::vector<Part> others = NativeItemParts(20);
			const int holy = StateSum(20);
			// the shield's base block is already in the shield's own toblock (stat 20), so armor.txt only tells
			// that a shield is worn (Skorbis's Paladin: Left Hand 30 + class 30 = 60, = d2planner).
			const int raw = classBlock + SumParts(others) + holy;
			int chance = level > 0 ? static_cast<int>(static_cast<long long>(raw) * (dex - 15) / (2LL * level)) : 0;
			if (chance < 0) chance = 0;
			if (chance > 75) chance = 75;
			text += "\n" + CWhite + Bullet + "Chance to block: " + CBlue + Num(chance) + "%";
			blockText += "\n";
			blockText += "\n" + CWhite + "Block: " + CBlue + Num(raw) + "%" + CWhite + " before Dexterity and level";
			blockText += "\n" + CGrey + "Class bonus: " + CWhite + Plus(classBlock) + "%";
			for (const Part& part : others) blockText += "\n" + CGold + part.label + ": " + ValueColour(part.value) + Plus(part.value) + "%";
			if (holy != 0) blockText += "\n" + COrange + "Holy Shield: " + CBlue + Plus(holy) + "%";
			blockText += "\n" + CGrey + "x (" + Num(dex) + " Dexterity - 15) / (2 x level " + Num(level) + "), maximum 75%";
			// Dexterity that reaches the 75% maximum: 15 + 75 x 2 x level / block, rounded up (d2planner: 263 for 60% at level 99).
			if (raw > 0 && level > 0) {
				const long long need = 15 + (75LL * 2 * level + raw - 1) / raw;
				blockText += "\n" + CWhite + "Dexterity for the maximum: " + (dex >= need ? CBlue + Num(static_cast<int>(need)) + CGrey + " (reached)"
					: CBlue + Num(static_cast<int>(need)) + CGrey + " (" + Num(static_cast<int>(need - dex)) + " more)");
			}
			blockText += "\n" + CGrey + "A third of that while running";
		}
	}
	const std::vector<Part> items = ItemDefenseParts();
	const int fromDex = dex / 4;
	const int base = SumParts(items) + fromDex;
	text += "\n" + CWhite + Bullet + "Increased by:";
	text += "\n" + CGrey + "Dexterity: " + CWhite + Plus(fromDex) + CGrey + " (" + Num(dex) + " / 4)";
	text += ItemTotalLines(items);
	text += PercentLines(StateParts(171, pct), base);
	const int rest = total - (base + base * pct / 100);
	if (rest > 1 || rest < -1) {
		// Flat defense from skills (Inner Sight, Bind Demon ...) or items not read.
		std::string names;
		for (const Part& part : StateParts(31, rest)) {
			names += (names.empty() ? "" : ", ") + part.label;
		}
		if ((names == "Other effects" || names.empty()) && NativeStateActive(101) && base > 0) {
			// Holy Shield's defense bonus has no stat name in skills.txt (aurastatcalc2 only), so it shows up as the rest.
			text += "\n" + COrange + "Holy Shield: " + CBlue + Plus(rest * 100 / base) + "%" + CWhite + " (" + Plus(rest) + ")";
		} else {
			text += "\n" + CGrey + (names == "Other effects" || names.empty() ? std::string("Other") : names) + ": " + CWhite + Plus(rest);
		}
	}
	text += blockText;
	// chance to cast when struck / when you level-up / when you die.
	{
		std::vector<std::string> casts;
		ChanceToCastEntries(casts, true);
		if (!casts.empty()) {
			text += "\n" + CWhite + Bullet + "Chance to cast:";
			for (const std::string& c : casts) text += "\n" + c;
		}
	}
	return text;
}


static auto SetTip(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel, const char* tipName, const std::string& tooltip) -> void {
	D2RL::Widgets::WidgetHandle tip = D2RL::Widgets::InvalidHandle;
	if (widgets->findWidget(context, panel, tipName, &tip) == D2RL::Widgets::Result::Success) {
		(void)widgets->setTooltipText(context, tip, SkorbisStatTips(false) ? tooltip.c_str() : "");   // [stat_tooltips]
	}
}

static auto SetBox(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel, const char* valueName, const char* tipName,
	int value, const std::string& tooltip) -> void {
	D2RL::Widgets::WidgetHandle valueWidget = D2RL::Widgets::InvalidHandle;
	if (widgets->findWidget(context, panel, valueName, &valueWidget) != D2RL::Widgets::Result::Success) {
		return;
	}
	char text[32] {};
	std::snprintf(text, sizeof(text), "%d%%", value);
	(void)widgets->setText(context, valueWidget, text);

	D2RL::Widgets::WidgetHandle tipWidget = D2RL::Widgets::InvalidHandle;
	if (widgets->findWidget(context, valueWidget, tipName, &tipWidget) == D2RL::Widgets::Result::Success) {
		(void)widgets->setTooltipText(context, tipWidget, SkorbisStatTips(false) ? tooltip.c_str() : "");   
	}
}

#include "skill_frames.inc"
#include "attack_tooltips.inc"

#include "spell_tooltips.inc"   // spells, auras, summons + SetAttackTips (both skill blocks)
#include "merc_skill_tips.inc"  // skill icons of the Mercenary window

static bool panelOpen     = false;
static bool refreshQueued = false;
static std::chrono::steady_clock::time_point lastRefresh {};

// UI thread.
static void __cdecl Refresh(const D2RL::PluginContext* context, void*) noexcept {
	refreshQueued = false;
	lastRefresh   = std::chrono::steady_clock::now();
	try {
		D2RL::Widgets::WidgetHandle panel = D2RL::Widgets::InvalidHandle;
		if (widgets->findPanel(context, PanelName, &panel) != D2RL::Widgets::Result::Success) {
			return;
		}
		Totals totals {};
		std::vector<ItemReport> report;
		if (!ReadTotals(context, totals, &report)) {
			return;
		}
		BuildItemSources(report);  // per-slot sources for the tooltips
		lastReport = report;
		// every item's raw tooltip goes to the plugin log whenever the gear changes (\"skbp items\" without the console).
		{
			static std::string loggedWeapons;
			std::string weapons;
			for (const ItemReport& entry : report) {
				weapons += "item [" + entry.where + "] " + entry.code + " - " + entry.status + "\n  tooltip: " + Escape(entry.tooltip) + "\n";
			}
			if (weapons != loggedWeapons) {
				loggedWeapons = weapons;
				if (!weapons.empty()) context->LogInfo(weapons.c_str());
			}
		}
		// FCR/FHR/FBR/FRW from the game's own totals (set bonuses, unusable items, all handled by the game).
		// Attack Speed stays the item sum: the game's total also has off-hand weapon IAS, which does not count.
		{
			std::int32_t fcr = 0, fhr = 0, fbr = 0, frw = 0;
			ratesFromGame = ReadPlayerStat(105, fcr) && ReadPlayerStat(99, fhr) && ReadPlayerStat(102, fbr) && ReadPlayerStat(96, frw);
			if (ratesFromGame) {
				totals.castRate    = fcr;
				totals.hitRecovery = fhr;
				totals.blockRate   = fbr;
				totals.moveSpeed   = frw;
			}
			// skill and aura speed (velocitypercent 67, attackrate 68).
			std::int32_t vel = 0, rate = 0;
			skillsFromGame = ReadPlayerStat(67, vel) && ReadPlayerStat(68, rate);
			// Both stats have a base of 100. attackrate also holds the main-hand weapon's speed
			// (-WSM: Runic Talons -30 -> 130 with no skill), which the frame formula already uses.
			const WeaponData* mainWeapon = FindWeapon(totals.rightCode != 0 ? totals.rightCode : totals.leftCode);
			const int mainWsm = mainWeapon != nullptr ? mainWeapon->wsm : 0;
			skillMove = skillsFromGame ? vel - 100 : 0;
			skillIas  = skillsFromGame ? rate - 100 + mainWsm : 0;
		}
		const ClassInfo* cls = FindClass(context, panel);

		// tables that depend on the weapon, and cases the plugin cannot detect (forms, skills) as extra lines.
		const Table* fcr = cls ? cls->fcr : nullptr;
		const Table* fhr = cls ? cls->fhr : nullptr;
		const Table* fbr = cls ? cls->fbr : nullptr;
		std::string fcrLine, fhrLine, fbrLine;
		std::vector<Variant> fcrExtra, fhrExtra, fbrExtra;
		if (cls != nullptr) {
			const AttackSetup setup = BuildAttackSetup(totals, cls);
			const bool swing = setup.wclass == "1HS";
			const std::string weapon = " (" + setup.weaponText + ")";
			const std::string code(cls->animCode);
			if (code == "AM") {
				fbr     = swing ? &AmaFbr : &AssFbr;
				fbrLine = swing ? "Table: one-handed swinging weapon" + weapon : "Table: other weapons" + weapon;
			} else if (code == "DZ") {
				fhr      = swing ? &DruFhrSwing : &NecFhr;
				fhrLine  = swing ? "Table: one-handed swinging weapon" + weapon : "Table: other weapons" + weapon;
				fcrExtra = { { SkillLabelWerebear, &WbrFcr }, { SkillLabelWerewolf, &WwfFcr } };
				fhrExtra = { { SkillLabelWerebear, &WbrFhr }, { SkillLabelWerewolf, &WwfFhr } };
				fbrExtra = { { SkillLabelWerebear, &WbrFbr }, { SkillLabelWerewolf, &WwfFbr } };
				// an active form switches the tables (states 140 Werebear, 139 Werewolf).
				if (skillsFromGame && NativeStateActive(140)) {
					fcr = &WbrFcr; fhr = &WbrFhr; fbr = &WbrFbr;
					fhrLine = "Table: " + COrange + "Werebear" + CGrey + " (active)"; fcrLine = fbrLine = fhrLine; fcrExtra.clear(); fhrExtra.clear(); fbrExtra.clear();
				} else if (skillsFromGame && NativeStateActive(139)) {
					fcr = &WwfFcr; fhr = &WwfFhr; fbr = &WwfFbr;
					fhrLine = "Table: " + COrange + "Werewolf" + CGrey + " (active)"; fcrLine = fbrLine = fhrLine; fcrExtra.clear(); fhrExtra.clear(); fbrExtra.clear();
				}
			} else if (code == "PA") {
				const bool spear = setup.wclass == "2HT" || setup.wclass == "STF";
				fhr      = spear ? &PalFhrSpear : &BarFhr;
				fhrLine  = spear ? "Table: spear or staff" + weapon : "Table: other weapons" + weapon;
				fbrExtra = { { SkillLabelHolyShield, &PalHolyFbr } };
				if (skillsFromGame && NativeStateActive(101)) {  // Holy Shield active -> its block table
					fbr = &PalHolyFbr;
					fbrLine = "Table: " + COrange + "Holy Shield" + CGrey + " (active)";
					fbrExtra.clear();
				}
			} else if (code == "SO") {
				fcrExtra = { { SkillLabelLightning, &SorLtnFcr } };
			}
		}

		SetBox(context, panel, "SkorbisCastRateText", "SkorbisCastRateTip", totals.castRate,
			Describe("Faster Cast Rate", "Cast", totals.castRate, cls, fcr, fcrLine, fcrExtra, "Reduces casting animation length",
				&itemSources.cast, totals.castRate - SumParts(itemSources.cast), 105));
		SetBox(context, panel, "SkorbisHitRecoveryText", "SkorbisHitRecoveryTip", totals.hitRecovery,
			Describe("Faster Hit Recovery", "Hit recovery", totals.hitRecovery, cls, fhr, fhrLine, fhrExtra, "Reduces hit recovery length",
				&itemSources.hit, totals.hitRecovery - SumParts(itemSources.hit), 99));
		SetBox(context, panel, "SkorbisBlockRateText", "SkorbisBlockRateTip", totals.blockRate,
			Describe("Faster Block Rate", "Block", totals.blockRate, cls, fbr, fbrLine, fbrExtra, "Reduces block animation length",
				&itemSources.block, totals.blockRate - SumParts(itemSources.block), 102));
		std::int32_t pdr = totals.physResist;
		pdrFromGame = ReadPlayerStat(36, pdr);  // damageresist, the game's total
		if (!pdrFromGame) pdr = totals.physResist;
		SetBox(context, panel, "SkorbisPhysResistText", "SkorbisPhysResistTip", pdr, DescribePhysResist(pdr));
		SetBox(context, panel, "SkorbisAttackSpeedText", "SkorbisAttackSpeedTip", TotalAttackSpeed(totals, cls), DescribeAttackSpeed(totals, cls));
		SetBox(context, panel, "SkorbisMoveSpeedText", "SkorbisMoveSpeedTip", TotalMoveSpeed(totals), DescribeMoveSpeed(totals));
		// attribute + resistance tooltips.
		if (skillsFromGame) {
			// our copies Skorbis<Stat>Value replace the stock value widgets (their own hover tooltip is gone).
			struct Row {
				const char* value;
				const char* tip;
				int         attribute;  // stat id, or -1 = resistance
				int         resist;
			};
			static constexpr Row Rows[] = {
				{ "SkorbisStrengthValue", "SkorbisStrengthTip", 0, -1 }, { "SkorbisDexterityValue", "SkorbisDexterityTip", 2, -1 },
				{ "SkorbisVitalityValue", "SkorbisVitalityTip", 3, -1 }, { "SkorbisEnergyValue", "SkorbisEnergyTip", 1, -1 },
				{ "SkorbisFireValue", "SkorbisFireTip", -1, 0 }, { "SkorbisColdValue", "SkorbisColdTip", -1, 1 },
				{ "SkorbisLightningValue", "SkorbisLightningTip", -1, 2 }, { "SkorbisPoisonValue", "SkorbisPoisonTip", -1, 3 },
			};
			LearnPenalty(context, panel);
			for (const Row& row : Rows) {
				std::string valueText;
				const std::string tip = row.attribute >= 0 ? DescribeAttribute(row.attribute, cls, valueText) : DescribeResist(Resists[row.resist], valueText);
				// valueText = "<colour suffix>|<number>": the number goes into the copy with that colour, the others are emptied.
				const size_t bar = valueText.find('|');
				if (bar != std::string::npos) {
					const std::string tint = valueText.substr(0, bar);
					const std::string number = valueText.substr(bar + 1);
					for (const char* suffix : { "", "Blue", "Red", "Gold" }) {
						const std::string name = std::string(row.value) + suffix;
						D2RL::Widgets::WidgetHandle value = D2RL::Widgets::InvalidHandle;
						if (widgets->findWidget(context, panel, name.c_str(), &value) == D2RL::Widgets::Result::Success) {
							(void)widgets->setText(context, value, tint == suffix ? number.c_str() : "");
						}
					}
				}
				SetTip(context, panel, row.tip, tip);
			}
			// Life / Mana / Stamina / Defense.
			SetTip(context, panel, "SkorbisLifeTip", DescribePool(context, panel, Pool::Life, cls));
			SetTip(context, panel, "SkorbisManaTip", DescribePool(context, panel, Pool::Mana, cls));
			SetTip(context, panel, "SkorbisStaminaTip", DescribePool(context, panel, Pool::Stamina, cls));
			SetTip(context, panel, "SkorbisDefenseTip", DescribeDefense(context, panel, cls, totals));
			SetAttackTips(context, panel, cls, totals);   // Attack Damage / Attack Rating of both skill blocks
		}
	} catch (...) {
		context->LogInfo("Refresh failed (exception).");
	}
}

static void QueueRefresh(const D2RL::PluginContext* context) noexcept {
	if (refreshQueued) {
		return;
	}
	if (threads->runOnUiThread(context, Refresh, nullptr) == D2RL::Threads::Result::Success) {
		refreshQueued = true;
	}
}

// Opening the Character window sends PanelManager/OpenPanel/CharacterStatsPanel.
// Gear changes send no message, so while the window is open any UI message
// (mouse movement included) triggers a refresh at most every 300 ms.
void StatTipsOnUiMessage(const D2RL::PluginContext* context, const D2RL::SharedEvents::UiMessageEvent* event) noexcept {
	if (context == nullptr || event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize) {
		return;
	}
	if (event->target != nullptr && event->command != nullptr && std::strcmp(event->target, "PanelManager") == 0) {
		const bool isPanel = event->text != nullptr && std::strcmp(event->text, PanelName) == 0;
		if (isPanel && std::strcmp(event->command, "OpenPanel") == 0) {
			panelOpen = true;
			QueueRefresh(context);
		} else if ((isPanel && (std::strcmp(event->command, "ClosePanel") == 0 || std::strcmp(event->command, "UnloadPanel") == 0))
			|| std::strcmp(event->command, "UnloadAll") == 0) {
			panelOpen = false;
		}
		return;
	}
	if (panelOpen && std::chrono::steady_clock::now() - lastRefresh >= std::chrono::milliseconds(300)) {
		QueueRefresh(context);
	}
	return;
}

// Console command "skbp" prints the current totals and refreshes the boxes;
// "skbp items" also writes one log line per item.
static bool dumpItems = false;
static bool dumpStates = false;

static void __cdecl PrintTotals(const D2RL::PluginContext* context, void*) noexcept {
	try {
		Totals totals {};
		std::vector<ItemReport> report;
		if (!ReadTotals(context, totals, dumpItems ? &report : nullptr)) {
			context->WriteConsoleMessage("skbp: no local player (load a character first).");
			return;
		}
		char line[340] {};
		std::snprintf(line, sizeof(line), "skbp: counted %d, skipped %d | FCR %d%% | FHR %d%% | FBR %d%% | PDR %d%% | IAS %d%% | FRW %d%% | charms: %s",
			totals.itemCount, totals.skipped, totals.castRate, totals.hitRecovery, totals.blockRate, totals.physResist,
			totals.attackSpeed, totals.moveSpeed, lastCharmRule);
		context->WriteConsoleMessage(line);
		context->LogInfo(line);
		{
			// Game totals (native stats) next to the item sums: FCR 105, FHR 99, FBR 102, PDR 36, IAS 93, FRW 96.
			std::int32_t v[8] {};
			const std::int32_t ids[8] { 105, 99, 102, 36, 93, 96, 67, 68 };
			bool ok = true;
			for (int i = 0; i < 8; ++i) ok = ReadPlayerStat(ids[i], v[i]) && ok;
			if (ok) {
				std::snprintf(line, sizeof(line), "skbp: game totals | FCR %d%% | FHR %d%% | FBR %d%% | PDR %d%% | IAS %d%% | FRW %d%% | skill move %d | skill IAS %d",
					v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);
			} else {
				std::snprintf(line, sizeof(line), "skbp: game totals not readable (native stats off).");
			}
			context->WriteConsoleMessage(line);
			context->LogInfo(line);
		}
		if (dumpItems) {
			for (const ItemReport& entry : report) {
				std::string text = "item [" + entry.where + "] " + (entry.code.empty() ? "?" : entry.code) + " - " + entry.status;
				if (std::strcmp(entry.status, "counted") == 0) {
					std::snprintf(line, sizeof(line), " | FCR %d FHR %d FBR %d PDR %d IAS %d FRW %d",
						entry.own.castRate, entry.own.hitRecovery, entry.own.blockRate, entry.own.physResist, entry.own.attackSpeed, entry.own.moveSpeed);
					text += line;
				}
				context->LogInfo(text.c_str());
				if (!entry.tooltip.empty()) {
					const std::string tip = "  tooltip: " + Escape(entry.tooltip);
					context->LogInfo(tip.c_str());
				}
			}
			context->LogInfo(tooltipColoursSeen ? "skbp items: tooltips contain colour codes." : "skbp items: NO colour codes found in tooltips - requirement check cannot work.");
			std::snprintf(line, sizeof(line), "skbp items: %d items written to the plugin log.", static_cast<int>(report.size()));
			context->WriteConsoleMessage(line);
		}
	} catch (...) {
		context->WriteConsoleMessage("skbp: failed (exception).");
	}
	if (dumpStates) {
		NativeLogStates(context);
	}
	for (int i = 0; i < 3; ++i) {
		static const char* const Names[] = { "life", "mana", "stamina" };
		const PoolCheck& c = lastPoolCheck[i];
		char line[200] {};
		std::snprintf(line, sizeof(line), "skbp %s: shown %d | pct %d | multiplied %d (base %d, levels %d, attr %d, items %d, rest %d) | attribute from items %d",
			Names[i], c.total, c.pct, c.multiplied, c.base, c.levels, c.fromAttr - c.afterPct, c.items, c.rest, c.afterPct);
		context->WriteConsoleMessage(line);
		context->LogInfo(line);
	}
	{
		const std::string attack = AttackCheckLine();
		context->WriteConsoleMessage(attack.c_str());
		context->LogInfo(attack.c_str());
	}
	{
		char line[96] {};
		std::snprintf(line, sizeof(line), "skbp: difficulty from the game %d, from monster deaths %d (0 Normal, 1 Nightmare, 2 Hell, -1 unknown)",
			gameDifficulty.load(), eventDifficulty.load());
		context->WriteConsoleMessage(line);
		context->LogInfo(line);
	}
	Refresh(context, nullptr);
}

static auto SkbpCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	dumpItems  = command->args != nullptr && std::strstr(command->args, "items") != nullptr;
	dumpStates = command->args != nullptr && std::strstr(command->args, "states") != nullptr;

	return threads->runOnUiThread(command->plugin, PrintTotals, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled
		: D2RL::ConsoleCommandResult::Failed;
}

// ---------------------------------------------------------------------------
// Entry points
// ---------------------------------------------------------------------------

// Called once from main.cpp after the shared UI services were found. Returns true when the module is active.
auto StatTipsInit(const D2RL::PluginContext* context) noexcept -> bool {
	scanContext = context;
	SkModel::RegisterSection({
		.name = "Stat Tooltips",
		.desc = "Character / Merc values + tooltips",
		.enSection = "stat_tooltips",
		.enKey = "enabled",
		.items = StatTipsItems,
		.dataPanel = "CharacterStatsPanel",
		.dataWidget = "SkorbisCastRateText",
	});
	const bool ok =
		context->QueryService(&inventory) == D2RL::ServiceQueryResult::Success
		&& D2RL::HasInventoryServiceField(inventory, FIELD_END(D2RL::InventoryService, forEachInventoryItem))
		&& context->QueryService(&ItemSvc) == D2RL::ServiceQueryResult::Success
		&& D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceDetailsFieldEnd);
	if (!ok) {
		// Stay loaded but inactive, so D2RLoader shows no error on every start.
		context->LogInfo("Stat Tooltips " SKORBIS_VERSION ": this D2RLoader lacks the SDK 0.4.0 services (getItemDetails) - off.");
		return false;
	}
	hasItemTooltip     = D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceTooltipFieldEnd);

	{
		const D2RL::LifecycleService* lifecycle = nullptr;
		if (context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success && lifecycle != nullptr) {
			D2RL::Lifecycle::ListenerHandle handle {};
			const D2RL::Lifecycle::MonsterDeathListener death { .structSize = D2RL::Lifecycle::MonsterDeathListenerSize, .flags = 0,
				.callback = OnMonsterDeath, .userData = nullptr };
			(void)lifecycle->registerMonsterDeathListener(context, &death, &handle);
			const D2RL::Lifecycle::GameplayEventListener joined { .structSize = D2RL::Lifecycle::GameplayEventListenerSize, .flags = 0,
				.kind = D2RL::Lifecycle::GameplayEventKind::GameJoined, .reserved = 0, .callback = OnGameJoined, .userData = nullptr };
			(void)lifecycle->registerGameplayEventListener(context, &joined, &handle);
		}
	}
	if (!context->RegisterConsoleCommand("skbp", SkbpCommand, "Skorbis: show breakpoint totals (\"skbp items\" logs every item).")) {
		context->LogInfo("Console command skbp could not be registered.");
	}
	context->LogInfo(hasItemTooltip
		? "Stat Tooltips " SKORBIS_VERSION " active (console skbp)."
		: "Stat Tooltips " SKORBIS_VERSION " active (no item tooltips: requirement check and socketed items not available).");
	return true;
}


// Values stay filled when the tooltips are switched off (the data mod moved the stock attribute numbers into our copies).
auto SkorbisStatTips(bool merc) noexcept -> bool {
	return SkorbisBundleOn() && SkorbisCfgBool("stat_tooltips", "enabled", true) && SkorbisCfgBool("stat_tooltips", merc ? "mercenary" : "character", true);
}
