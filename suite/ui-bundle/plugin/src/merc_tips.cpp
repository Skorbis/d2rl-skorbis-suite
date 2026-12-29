// Skorbis UI Bundle - Stat Tooltips, Mercenary window part (merc_tips.cpp).

// HirelingInventoryPanel (data mod widgets): the Physical Resistance box SkorbisMercPhysResistText (the merc's game total,
// native_stats.cpp), tooltips on the four resistances, Life, Strength, Dexterity, Damage and Defense (builders in
// stat_tooltips.cpp), and the skill icons centred in their row when the merc has fewer than 3 skills. Console: skmerc.
// SDK only (WidgetService); the merc's values come through native_stats.cpp.

#include "bundle.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#define SKORBIS_VERSION SKORBIS_BUNDLE_VERSION

static constexpr const char* MercPanelName = "HirelingInventoryPanel";
static constexpr const char* AdvPanelName  = "AdvancedStatsPanel";

// Row geometry from the data part (layout units).
static constexpr int32_t SkillRowCentre = 582;  // 455 + (2 * 88 + 78) / 2
static constexpr int32_t SkillStep      = 88;
static constexpr int     MaxSkills      = 6;    // Skill0 .. Skill5: what the game fills, and the data mod lays out
static constexpr int32_t SkillWidth     = 78;   // 0.6 x the 130 px icon (skmerc: rect 130x130)

static bool canMove      = false;  // setWidgetRect available
static bool refreshQueued = false;
static auto lastRefresh   = std::chrono::steady_clock::time_point {};
static int  cachedPdr     = 0;
static bool havePdr       = false;
static bool mercWasOpen   = false;

// ---------------------------------------------------------------------------
// Helpers

static auto StripCodes(const std::string& in) -> std::string {
	// D2R colour codes: U+E07E (EE 81 BE) + 1 char, or the old "\xFF" 'c' + 1 char.
	std::string out;
	out.reserve(in.size());
	for (size_t i = 0; i < in.size(); ++i) {
		const unsigned char c = static_cast<unsigned char>(in[i]);
		if (c == 0xEE && i + 3 < in.size() && static_cast<unsigned char>(in[i + 1]) == 0x81 && static_cast<unsigned char>(in[i + 2]) == 0xBE) {
			i += 3;
			continue;
		}
		if (c == 0xFF && i + 2 < in.size() && in[i + 1] == 'c') {
			i += 2;
			continue;
		}
		out.push_back(static_cast<char>(c));
	}
	return out;
}

static auto ReadText(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle w, std::string& text) -> bool {
	char buffer[512] {};
	uint32_t needed = 0;
	if (widgets->getText(context, w, buffer, sizeof(buffer), &needed) != D2RL::Widgets::Result::Success) {
		return false;
	}
	text = StripCodes(buffer);
	return true;
}

static auto IsVisible(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle w) -> bool {
	D2RL::Widgets::State state {};
	return widgets->getWidgetState(context, w, &state) == D2RL::Widgets::Result::Success && state.visible;
}

// "Physical Damage Received Reduced by 8%" -> +8, "... Increased by 10%" -> -10.
static auto ParsePdr(const std::string& line, int& value) -> bool {
	static constexpr const char* Reduced   = "Physical Damage Received Reduced by ";
	static constexpr const char* Increased = "Physical Damage Received Increased by ";
	std::string flat;
	for (const char c : line) {
		flat.push_back(c == '\n' ? ' ' : c);
	}
	int sign = 0;
	size_t pos = flat.find(Reduced);
	size_t len = std::strlen(Reduced);
	if (pos != std::string::npos) {
		sign = 1;
	} else {
		pos = flat.find(Increased);
		len = std::strlen(Increased);
		if (pos != std::string::npos) {
			sign = -1;
		}
	}
	if (sign == 0) {
		return false;
	}
	const char* start = flat.c_str() + pos + len;
	char* end = nullptr;
	const long n = std::strtol(start, &end, 10);
	if (end == start || *end != '%') {
		return false;
	}
	value = sign * static_cast<int>(n);
	return true;
}

// ---------------------------------------------------------------------------
// Skills: how many does the merc have?

// The game hides empty HirelingSkillIconWidgets or leaves them visible without an icon - the
// first in-game test ("skmerc") tells which. The module counts visible widgets and centres them.

static auto CountSkills(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel, D2RL::Widgets::WidgetHandle (&skill)[MaxSkills]) -> int {
	int count = 0;
	for (int i = 0; i < MaxSkills; ++i) {
		char name[8];
		std::snprintf(name, sizeof(name), "Skill%d", i);
		skill[i] = D2RL::Widgets::InvalidHandle;
		if (widgets->findWidget(context, panel, name, &skill[i]) != D2RL::Widgets::Result::Success) {
			skill[i] = D2RL::Widgets::InvalidHandle;
			if (i < 3) return -1;   // not the game's window
			continue;
		}
		if (IsVisible(context, skill[i])) {
			++count;
		}
	}
	return count;
}

static void CentreSkills(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel) {
	// Skill5 stands only in our window (also in the one for a controller): the row and its middle are ours, the game's windows keep their own places
	D2RL::Widgets::WidgetHandle title = D2RL::Widgets::InvalidHandle;
	if (!canMove || (widgets->findWidget(context, panel, "Skill5", &title) != D2RL::Widgets::Result::Success && widgets->findWidget(context, panel, "Title", &title) != D2RL::Widgets::Result::Success)) {
		return;
	}
	D2RL::Widgets::WidgetHandle skill[MaxSkills] {};
	const int count = CountSkills(context, panel, skill);
	if (count <= 0) {
		return;
	}
	// Visible icons fill a centred row; 3 skills = the laid-out row x 455 / 543 / 631.
	const int32_t rowWidth = count * SkillWidth + (count - 1) * (SkillStep - SkillWidth);
	int32_t x = SkillRowCentre - rowWidth / 2;
	for (int i = 0; i < MaxSkills; ++i) {
		D2RL::Widgets::Rect rect {};
		if (skill[i] == D2RL::Widgets::InvalidHandle || !IsVisible(context, skill[i])) continue;
		const int32_t want = x;
		x += SkillStep;
		if (widgets->getWidgetRect(context, skill[i], &rect) != D2RL::Widgets::Result::Success) {
			continue;
		}
		if (rect.x != want) {
			rect.x = want;
			widgets->setWidgetRect(context, skill[i], &rect);
		}
	}
}

// ---------------------------------------------------------------------------
// Physical resistance from the Advanced Stats list.

// The list rows are copies of the hidden template "OptionTemplate", named ListItem0, ListItem1, ...
// (found with skmerc 2026-11-08). Each row has a TextBoxWidget "StatText". We walk the rows until
// a name is missing and take the "Physical Damage Received ..." line wherever it is.

static constexpr int MaxRows = 200;

enum class PdrRead { NotOpen, NoLine, Found };

// NotOpen = Advanced Stats closed or its list not filled yet (keep what we know),
// NoLine  = list filled but no "Physical Damage Received" line (the merc has 0%),
// Found   = value read.
static auto FindPdrInAdvancedStats(const D2RL::PluginContext* context, int& value, std::string* log) -> PdrRead {
	D2RL::Widgets::WidgetHandle adv = D2RL::Widgets::InvalidHandle;
	if (widgets->findPanel(context, AdvPanelName, &adv) != D2RL::Widgets::Result::Success || !IsVisible(context, adv)) {
		if (log) *log += "Advanced Stats: not open.\n";
		return PdrRead::NotOpen;
	}
	D2RL::Widgets::WidgetHandle list = D2RL::Widgets::InvalidHandle;
	if (widgets->findWidget(context, adv, "ListContainer", &list) != D2RL::Widgets::Result::Success) {
		if (log) *log += "Advanced Stats: ListContainer not found.\n";
		return PdrRead::NotOpen;
	}
	bool found = false;
	int rows = 0;
	for (int i = 0; i < MaxRows; ++i) {
		char name[16];
		std::snprintf(name, sizeof(name), "ListItem%d", i);
		D2RL::Widgets::WidgetHandle item = D2RL::Widgets::InvalidHandle;
		if (widgets->findWidget(context, list, name, &item) != D2RL::Widgets::Result::Success) {
			break;
		}
		++rows;
		D2RL::Widgets::WidgetHandle t = D2RL::Widgets::InvalidHandle;
		std::string text;
		if (widgets->findWidget(context, item, "StatText", &t) != D2RL::Widgets::Result::Success || !ReadText(context, t, text)) {
			continue;
		}
		if (log) *log += std::string("  ") + name + ": \"" + text + "\"\n";
		if (!found && ParsePdr(text, value)) {
			found = true;
			if (log == nullptr) break;
		}
	}
	if (log) {
		char line[64];
		std::snprintf(line, sizeof(line), "Advanced Stats: %d rows.\n", rows);
		*log += line;
	}
	if (found) return PdrRead::Found;
	value = 0;
	return rows > 0 ? PdrRead::NoLine : PdrRead::NotOpen;
}

// tooltips on the four stock resistance values (hover areas from the data mod).
static void FillResistTips(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel) {
	static const char* const Tips[] = { "SkorbisMercFireTip", "SkorbisMercColdTip", "SkorbisMercLightningTip", "SkorbisMercPoisonTip" };
	for (int i = 0; i < 4; ++i) {
		D2RL::Widgets::WidgetHandle tip = D2RL::Widgets::InvalidHandle;
		if (widgets->findWidget(context, panel, Tips[i], &tip) == D2RL::Widgets::Result::Success) {
			widgets->setTooltipText(context, tip, SkorbisStatTips(true) ? MercResistTooltip(i).c_str() : "");
		}
	}
}

// tooltips on Life, Strength, Dexterity, Damage and Defense (hover areas from the data mod).
static void FillPoolTips(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel) {
	static const char* const Tips[] = { "SkorbisMercLifeTip", "SkorbisMercStrengthTip", "SkorbisMercDexterityTip", "SkorbisMercDamageTip", "SkorbisMercDefenseTip" };
	for (int i = 0; i < 5; ++i) {
		D2RL::Widgets::WidgetHandle tip = D2RL::Widgets::InvalidHandle;
		if (widgets->findWidget(context, panel, Tips[i], &tip) != D2RL::Widgets::Result::Success) continue;
		std::string shown;
		if (i == 3) {
			D2RL::Widgets::WidgetHandle value = D2RL::Widgets::InvalidHandle;
			// the number is in a child (DamageStat, or DamageStatTop when the game uses two lines).
			for (const char* child : { "DamageStat", "DamageStatTop" }) {
				std::string t;
				if (widgets->findWidget(context, panel, child, &value) == D2RL::Widgets::Result::Success && ReadText(context, value, t) && t.find('-') != std::string::npos) {
					shown = t;
					break;
				}
			}
		}
		widgets->setTooltipText(context, tip, SkorbisStatTips(true) ? MercPoolTooltip(i, shown).c_str() : "");
	}
}

// The skill icons. The game draws its own tooltip over the whole rect of an icon, the picture does not need the rect: with a text of ours
// the rect shrinks to nothing and our hover area (data mod, outside the screen at first) takes the place.
static void PlaceSkillTip(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle icon, D2RL::Widgets::WidgetHandle tip, bool ours) {
	static constexpr int32_t IconSize = 130, Outside = -6000;
	D2RL::Widgets::Rect at {}, area {};
	if (widgets->getWidgetRect(context, icon, &at) != D2RL::Widgets::Result::Success || widgets->getWidgetRect(context, tip, &area) != D2RL::Widgets::Result::Success) return;
	const int32_t size = ours ? 0 : IconSize, x = ours ? at.x : Outside;
	if (at.width != size || at.height != size) {
		at.width = at.height = size;
		widgets->setWidgetRect(context, icon, &at);
	}
	if (area.x != x) {
		area.x = x;
		widgets->setWidgetRect(context, tip, &area);
	}
}

static void FillSkillTips(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel) {
	D2RL::Widgets::WidgetHandle skill[MaxSkills] {};
	if (!canMove || CountSkills(context, panel, skill) < 0) return;
	for (int i = 0; i < MaxSkills; ++i) {
		if (skill[i] == D2RL::Widgets::InvalidHandle) continue;
		const std::string name = "SkorbisMercSkill" + std::to_string(i) + "Tip";
		D2RL::Widgets::WidgetHandle tip = D2RL::Widgets::InvalidHandle;
		if (widgets->findWidget(context, panel, name.c_str(), &tip) != D2RL::Widgets::Result::Success) continue;
		const std::string text = SkorbisStatTips(true) && IsVisible(context, skill[i]) ? MercSkillTooltip(i) : std::string();
		if (!text.empty()) widgets->setTooltipText(context, tip, text.c_str());
		PlaceSkillTip(context, skill[i], tip, !text.empty());
	}
}

// The Physical Resistance row (title + value) of the tall merc window stands outside the screen (data mod, shared block): it comes in under
// Fire's title and value. Without this bundle the Merc Bundle's plugin does it (merc_window.cpp).
static void PlacePdrRow(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel) {
	static const char* const Row[2][2] = { { "SkorbisMercPhysResistTitle", "FireResistanceTitle" }, { "SkorbisMercPhysResistText", "FireText" } };
	if (!canMove) return;
	for (const auto& pair : Row) {
		D2RL::Widgets::WidgetHandle w = D2RL::Widgets::InvalidHandle, fire = D2RL::Widgets::InvalidHandle;
		D2RL::Widgets::Rect at {}, ref {};
		if (widgets->findWidget(context, panel, pair[0], &w) != D2RL::Widgets::Result::Success
			|| widgets->findWidget(context, panel, pair[1], &fire) != D2RL::Widgets::Result::Success
			|| widgets->getWidgetRect(context, w, &at) != D2RL::Widgets::Result::Success
			|| widgets->getWidgetRect(context, fire, &ref) != D2RL::Widgets::Result::Success) continue;
		if (at.x != ref.x) {
			at.x = ref.x;
			widgets->setWidgetRect(context, w, &at);
		}
	}
}

static void FillPdrBox(const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle panel) {
	int value = 0;
	std::int32_t total = 0;
	bool hasMerc = false;
	bool native = ReadMercStat(36, total, hasMerc);  // damageresist
	if (native && hasMerc) {
		cachedPdr = total;
		havePdr   = true;
	} else if (native && !hasMerc) {
		native = false;  // no mercenary: nothing to show beyond what the window shows
	} else if (FindPdrInAdvancedStats(context, value, nullptr) != PdrRead::NotOpen) {
		cachedPdr = value;  // Found = the line's value, NoLine = 0%
		havePdr   = true;
	}
	D2RL::Widgets::WidgetHandle box = D2RL::Widgets::InvalidHandle;
	if (widgets->findWidget(context, panel, "SkorbisMercPhysResistText", &box) != D2RL::Widgets::Result::Success) {
		return;
	}
	D2RL::Widgets::WidgetHandle tip = D2RL::Widgets::InvalidHandle;
	widgets->findWidget(context, box, "SkorbisMercPhysResistTip", &tip);
	if (havePdr) {
		char text[16];
		std::snprintf(text, sizeof(text), "%d%%", cachedPdr);
		widgets->setText(context, box, text);
		if (tip != D2RL::Widgets::InvalidHandle) {
			// same tooltip as the Character window (no per-slot sources for the mercenary).
			std::string tipText = PhysResistTooltip(cachedPdr, native ? MercPhysResistSources(cachedPdr) : std::string());
			if (!native) {
				tipText += "\n\xEE\x81\xBE" "5(read from Advanced Stats - updates while it is open)";
			}
			widgets->setTooltipText(context, tip, SkorbisStatTips(true) ? tipText.c_str() : "");
		}
	} else {
		widgets->setText(context, box, "--");
		if (tip != D2RL::Widgets::InvalidHandle) {
			widgets->setTooltipText(context, tip, SkorbisStatTips(true) ? "Physical Resistance: open Advanced Stats\n(arrow on the right edge) to read it." : "");
		}
	}
}

// ---------------------------------------------------------------------------
// Refresh (UI thread)

static void __cdecl Refresh(const D2RL::PluginContext* context, void*) noexcept {
	refreshQueued = false;
	lastRefresh   = std::chrono::steady_clock::now();
	try {
		D2RL::Widgets::WidgetHandle panel = D2RL::Widgets::InvalidHandle;
		const bool open = widgets->findPanel(context, MercPanelName, &panel) == D2RL::Widgets::Result::Success && IsVisible(context, panel);
		if (!open) {
			if (mercWasOpen) {
				havePdr = false;  // another merc / gear change: read again next time
			}
			mercWasOpen = false;
			return;
		}
		mercWasOpen = true;
		CentreSkills(context, panel);
		PlacePdrRow(context, panel);
		FillPdrBox(context, panel);
		FillResistTips(context, panel);
		FillPoolTips(context, panel);
		FillSkillTips(context, panel);
	} catch (...) {
		context->LogInfo("Merc refresh failed (exception).");
	}
}

void MercTipsOnUiMessage(const D2RL::PluginContext* context, const D2RL::SharedEvents::UiMessageEvent* event) noexcept {
	if (context == nullptr || event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize) {
		return;
	}
	const bool panelMessage = event->target != nullptr && std::strcmp(event->target, "PanelManager") == 0;
	if (!refreshQueued && (panelMessage || std::chrono::steady_clock::now() - lastRefresh >= std::chrono::milliseconds(300))) {
		if (threads->runOnUiThread(context, Refresh, nullptr) == D2RL::Threads::Result::Success) {
			refreshQueued = true;
		}
	}
}

// ---------------------------------------------------------------------------
// Console "skmerc": log what the module sees.

static void __cdecl Probe(const D2RL::PluginContext* context, void*) noexcept {
	try {
		std::string log = "skmerc " SKORBIS_VERSION ":\n";
		D2RL::Widgets::WidgetHandle panel = D2RL::Widgets::InvalidHandle;
		if (widgets->findPanel(context, MercPanelName, &panel) != D2RL::Widgets::Result::Success) {
			log += "Merc window: panel not found.\n";
		} else {
			log += std::string("Merc window: ") + (IsVisible(context, panel) ? "open" : "closed") + "\n";
			for (int i = 0; i < MaxSkills; ++i) {
				char name[8];
				std::snprintf(name, sizeof(name), "Skill%d", i);
				D2RL::Widgets::WidgetHandle w = D2RL::Widgets::InvalidHandle;
				if (widgets->findWidget(context, panel, name, &w) != D2RL::Widgets::Result::Success) {
					log += std::string("  ") + name + ": not found\n";
					continue;
				}
				D2RL::Widgets::State st {};
				D2RL::Widgets::Rect r {};
				D2RL::Widgets::ScreenRect sr {};
				widgets->getWidgetState(context, w, &st);
				widgets->getWidgetRect(context, w, &r);
				const bool hasScreen = D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetWidgetScreenRectFieldEnd)
					&& widgets->getWidgetScreenRect(context, w, &sr) == D2RL::Widgets::Result::Success;
				char line[200];
				std::snprintf(line, sizeof(line), "  %s: visible %d enabled %d | rect %d,%d %dx%d | screen %.0f,%.0f %.0fx%.0f\n",
					name, st.visible, st.enabled, r.x, r.y, r.width, r.height,
					hasScreen ? sr.x : -1.f, hasScreen ? sr.y : -1.f, hasScreen ? sr.width : -1.f, hasScreen ? sr.height : -1.f);
				log += line;
			}
		}
		for (int i = 0; i < MaxSkills; ++i) log += StripCodes(MercSkillTooltip(i)) + "\n";
		int value = 0;
		const PdrRead read = FindPdrInAdvancedStats(context, value, &log);
		const bool found = read != PdrRead::NotOpen;
		char line[96];
		std::snprintf(line, sizeof(line), "Physical resistance from Advanced Stats: %s %d%%\n", read == PdrRead::Found ? "FOUND" : read == PdrRead::NoLine ? "no line (0%)" : "not readable", value);
		log += line;
		size_t start = 0;
		while (start < log.size()) {
			const size_t end = log.find('\n', start);
			const std::string one = log.substr(start, end == std::string::npos ? std::string::npos : end - start);
			if (!one.empty()) context->LogInfo(one.c_str());
			if (end == std::string::npos) break;
			start = end + 1;
		}
		context->WriteConsoleMessage(found ? "skmerc: merc physical resistance read - details in the plugin log."
		                                   : "skmerc: details written to the plugin log.");
		Refresh(context, nullptr);
	} catch (...) {
		context->WriteConsoleMessage("skmerc: failed (exception).");
	}
}

static auto SkmercCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	return threads->runOnUiThread(command->plugin, Probe, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled
		: D2RL::ConsoleCommandResult::Failed;
}

auto MercTipsInit(const D2RL::PluginContext* context) noexcept -> bool {
	if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetWidgetStateFieldEnd)) {
		context->LogInfo("Stat Tooltips " SKORBIS_VERSION ", mercenary part" ": this D2RLoader lacks getWidgetState - off.");
		return false;
	}
	canMove = D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceSetWidgetRectFieldEnd);
	if (!context->RegisterConsoleCommand("skmerc", SkmercCommand, "Skorbis: Mercenary window state (skills, Physical Resistance), to the log.")) {
		context->LogInfo("Console command skmerc could not be registered.");
	}
	context->LogInfo(canMove
		? "Stat Tooltips " SKORBIS_VERSION ", mercenary part" " active (skill row centring, physical resistance from the game total)."
		: "Stat Tooltips " SKORBIS_VERSION ", mercenary part" " active (no setWidgetRect: skill row stays as laid out).");
	return true;
}
