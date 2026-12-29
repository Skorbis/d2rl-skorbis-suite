// Skorbis QoL Bundle - Loot Filter Marks: a light pillar and a map sign for a rule of the game's Loot Filter.
//
// The window of a rule has one tick box more (data mod, LootFilterRuleDetailsPanel). A drop that meets a ticked rule gets a light pillar (ground_fx.cpp)
// and a pentagram on the map (map_signs.cpp). Only show rules that are on: a hidden drop gets nothing, and without a profile there is nothing.
// Which rule a drop meets: the game's own answer, for each ticked rule alone (LootRuleMeets, ground_native.cpp). For the game it does not matter
// which of several show rules lets an item through, so for us one ticked rule among them is enough.
//
// The ticks stand in a file of our own (plugin-data of this mod, loot_filter_marks.txt: profile, tab, rule), the game's .fltr files are never touched.
// A rule is known by its name: two rules of a profile with the same name share the tick. The game's list of rules is looked at 20 times a second:
// exactly one name gone and one new = the rule was renamed, the tick goes along; a name that is gone = the rule was deleted, and its tick too.
// The same for the names of the profiles. While the window is open a click only counts for the window; it is written once the rule is there with its name.
// Everything runs on this PC only, host and guest are the same. No hook. UI thread, but for the status line.
#include "qol.h"
#include "settings_model.h"

#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

namespace Wid = D2RL::Widgets;

constexpr const char* Sect    = "loot_marks";
constexpr const char* Blue    = "130,197,255";
constexpr const char* Panel   = "LootFilterRuleDetailsPanel";
constexpr const char* Options = "LootFilterOptionsPanel";
constexpr const char* Box     = "SkorbisMarkBox";
constexpr const char* Text    = "SkorbisMarkText";
constexpr int         BoxX = 990, TextX = 1074;   // their place in the window; until then they stand far outside of it (mod.js)
constexpr std::uint32_t Gold = 0x20646C67;        // "gld "
constexpr std::uint64_t WaitMs = 1500;            // so long after the Loot Filter is closed the game may take to write a new name

const D2RL::PluginContext*    Ctx = nullptr;
D2RL::Threads::CallbackHandle UpdateCb = D2RL::Threads::InvalidCallbackHandle;
std::atomic<const char*>      NotReady {"Not started"};   // nullptr = the loader has everything

// ---- settings --------------------------------------------------------------------------------------------------------------------------
struct { bool on = false, pillar = true, sign = true; std::uint32_t colour = 0x82C5FF; } Cfg;
std::uint32_t CfgGen = 0xFFFFFFFF;
void ReadSettings() {
	if (CfgGen == CfgGeneration()) return;
	CfgGen = CfgGeneration();
	Cfg.on = CfgBool(Sect, "enabled", true) && MarksOn();
	const std::string show = CfgText(Sect, "show", "both");
	Cfg.pillar = show != "sign";
	Cfg.sign   = show != "pillar";
	const SkModel::Colour c = SkModel::RgbOr(CfgText(Sect, "color", Blue), Blue);
	Cfg.colour = static_cast<std::uint32_t>(c.r) << 16 | static_cast<std::uint32_t>(c.g) << 8 | static_cast<std::uint32_t>(c.b);
}

// ---- the ticks and their file ------------------------------------------------------------------------------------------------------------
using Tick = std::pair<std::string, std::string>;   // profile (in capitals, as the game keeps them), rule
std::vector<Tick>     Ticks;
std::filesystem::path File;
bool                  Dirty = false;   // not in the file yet
bool                  WriteFailed = false;   // said in the log
std::uint64_t         WriteAt = 0;
std::atomic_uint      TickCount {0}, InUse {0};   // for the status line: all, and the ones of the active profile that can mark something

auto HasTick(const std::string& profile, const std::string& rule) -> bool { return std::find(Ticks.begin(), Ticks.end(), Tick {profile, rule}) != Ticks.end(); }
void SetTick(const std::string& profile, const std::string& rule, bool on) {
	if (profile.empty() || rule.empty() || HasTick(profile, rule) == on) return;
	if (on) Ticks.emplace_back(profile, rule);
	else std::erase(Ticks, Tick {profile, rule});
	Dirty = true;
}
void LoadFile() {
	std::ifstream in(File, std::ios::binary);
	std::string   line;
	while (std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		const std::size_t tab = line.find('\t');
		if (tab == std::string::npos ||   // the line about the file has no tab; the name of a profile may start with #
			 tab == 0 || tab + 1 == line.size()) continue;
		Tick t {line.substr(0, tab), line.substr(tab + 1)};
		if (!HasTick(t.first, t.second)) Ticks.push_back(std::move(t));
	}
}
auto SaveFile() -> bool {   // first beside it, then in its place: never half a file
	std::filesystem::path fresh = File;
	fresh += ".new";
	{
		std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
		out << "# Skorbis QoL Bundle: the rules of the Loot Filter with \"Light pillar + map sign\". One line = profile, tab, rule.\n";
		for (const auto& [profile, rule] : Ticks) out << profile << '\t' << rule << '\n';
		if (!out.flush()) return false;
	}
	std::error_code error;
	std::filesystem::rename(fresh, File, error);
	return !error;
}

// ---- the game's rules --------------------------------------------------------------------------------------------------------------------
LootProfile              Now;                 // the last look
std::uint64_t            NowAt = 0;           // when it was
bool                     NowOk = false;
std::vector<std::size_t> Active;              // the ticked show rules that are on
std::vector<std::uint64_t> ActiveKeys;        // and their keys (KeyOf)
std::unordered_map<std::uint32_t, std::vector<std::uint64_t>> Seen;   // the answer for each drop, by runtime id: the keys of the ticked rules it meets
std::uint64_t            SeenGame = 0;

// for drops that are too far away to be asked again: a number for a rule by its names, so an unticked one is no longer among the active ones
auto KeyOf(const std::string& profile, const std::string& rule) -> std::uint64_t { return std::hash<std::string> {}(profile + '\t' + rule); }
auto HasRule(const LootProfile& p, const std::string& name) -> bool { return std::any_of(p.rules.begin(), p.rules.end(), [&](const LootRule& r) { return r.name == name; }); }
auto Names(const LootProfile& p) -> std::multiset<std::string> {
	std::multiset<std::string> all;
	for (const auto& r : p.rules) all.insert(r.name);
	return all;
}
template <class S> auto Missing(const S& from, const S& in) -> std::vector<std::string> {
	std::vector<std::string> out;
	std::set_difference(from.begin(), from.end(), in.begin(), in.end(), std::back_inserter(out));
	return out;
}
// Renamed or deleted since the last look: the ticks follow. A tick only goes when its rule was seen in the active profile the time before: a list that is
// new to us (the start, another character, a profile just picked) never costs one.
void Follow(const LootProfile& before, const LootProfile& now) {
	const auto gone = Missing(before.profiles, now.profiles), fresh = Missing(now.profiles, before.profiles);
	if (gone.size() == 1 && fresh.size() == 1 && gone[0] == before.active && fresh[0] == now.active && Names(before) == Names(now)) {
		for (auto& t : Ticks) if (t.first == gone[0]) { t.first = fresh[0]; Dirty = true; }
	} else if (gone.size() == 1 && fresh.empty() && before.profiles.size() > 1 && gone[0] == before.active) {
		if (std::erase_if(Ticks, [&](const Tick& t) { return t.first == gone[0] && HasRule(before, t.second); }) != 0) Dirty = true;
	}
	if (now.active.empty() || before.active != now.active) return;
	const auto old = Missing(Names(before), Names(now)), name = Missing(Names(now), Names(before));
	if (old.size() == 1 && name.size() == 1 && HasTick(now.active, old[0])) SetTick(now.active, name[0], true);   // the old name goes below
	// an empty list can be a moment while the game loads it, only the last rule deleted by hand counts
	if (now.rules.empty() && before.rules.size() != 1) return;
	if (std::erase_if(Ticks, [&](const Tick& t) { return t.first == now.active && HasRule(before, t.second) && !HasRule(now, t.second); }) != 0) Dirty = true;
}
void FindActive() {
	Active.clear();
	ActiveKeys.clear();
	for (std::size_t i = 0; i < Now.rules.size(); ++i)
		if (Now.rules[i].on && Now.rules[i].show && HasTick(Now.active, Now.rules[i].name)) {
			Active.push_back(i);
			ActiveKeys.push_back(KeyOf(Now.active, Now.rules[i].name));
		}
	InUse.store(static_cast<std::uint32_t>(Active.size()));
	TickCount.store(static_cast<std::uint32_t>(Ticks.size()));
	Seen.clear();   // every drop is asked again
}
void Look() {
	LootProfile fresh;
	NowAt = NowMs();
	if (!LootRules(fresh)) {
		NowOk = false;
		return;
	}
	const bool same = NowOk && fresh.raw == Now.raw && fresh.active == Now.active && fresh.profiles == Now.profiles
		&& std::equal(fresh.rules.begin(), fresh.rules.end(), Now.rules.begin(), Now.rules.end(), [](const LootRule& a, const LootRule& b) { return a.name == b.name; });
	if (same) return;
	Follow(NowOk ? Now : LootProfile {}, fresh);
	Now   = std::move(fresh);
	NowOk = true;
	FindActive();
}

// ---- the box in the window of a rule --------------------------------------------------------------------------------------------------------
struct { bool open = false, before = false, ticked = false; std::string profile, rule, name; } Window;   // rule: its name when the window came, name: what stands in the box for it
struct { bool waits = false, ticked = false; std::string profile, rule, name; std::uint64_t closed = 0; } Pending;
std::atomic_bool BoxMissing {false};

struct Widget {   // gives itself back
	Wid::WidgetHandle h = Wid::InvalidHandle;
	Widget() = default;
	Widget(const Widget&) = delete;
	auto operator=(const Widget&) -> Widget& = delete;
	~Widget() { if (h != Wid::InvalidHandle) (void)Widgets->releaseHandle(Ctx, h); }
	auto Find(const Widget& parent, const char* name) -> bool { return Widgets->findWidget(Ctx, parent.h, name, &h) == Wid::Result::Success; }
	auto Open(const char* name) -> bool {   // a window that is on the screen
		Wid::State state {};
		return Widgets->findPanel(Ctx, name, &h) == Wid::Result::Success && Widgets->getWidgetState(Ctx, h, &state) == Wid::Result::Success && state.visible;
	}
};
void Place(const Widget& w, int x, bool shown) {
	Wid::Rect rect {};
	if (Widgets->getWidgetRect(Ctx, w.h, &rect) == Wid::Result::Success && rect.x != (shown ? x : -6000)) {
		rect.x = shown ? x : -6000;
		(void)Widgets->setWidgetRect(Ctx, w.h, &rect);
	}
	Wid::State state {};
	if (Widgets->getWidgetState(Ctx, w.h, &state) == Wid::Result::Success && state.visible == shown && state.enabled == shown) return;
	(void)Widgets->setWidgetVisible(Ctx, w.h, shown);
	(void)Widgets->setWidgetEnabled(Ctx, w.h, shown);
}
auto InputText(const Widget& w) -> std::string {
	char text[512] {};
	std::uint32_t need = 0;
	return Widgets->getInputText(Ctx, w.h, text, sizeof(text), &need) == Wid::Result::Success ? std::string(text) : std::string {};
}
void CloseWindow() {
	if (!Window.open) return;
	Window.open = false;
	if (Window.ticked == Window.before && Window.name == Window.rule) return;   // nothing to write; a new name alone follows by itself (Follow), here it is only the surer way
	Pending = {true, Window.ticked, Window.profile, Window.rule, Window.name.empty() ? Window.rule : Window.name, 0};
}
void HandleBox() {
	Widget panel, box, text, field;
	if (!panel.Open(Panel)) return CloseWindow();
	if (!box.Find(panel, Box) || !text.Find(panel, Text) || !field.Find(panel, "RuleNameInput")) {
		BoxMissing.store(true);
		return;
	}
	BoxMissing.store(false);
	const bool shown = Cfg.on && NowOk && !Now.active.empty();
	if (!shown) {   // the window as the game made it
		Wid::State state {};
		Widget     hide;
		if (Widgets->getWidgetState(Ctx, box.h, &state) == Wid::Result::Success && state.focused && hide.Find(panel, "HideBtn")) (void)Widgets->focusWidget(Ctx, hide.h);   // a controller came here from "Hide"
		Place(box, BoxX, false);
		Place(text, TextX, false);
		Window.open = false;
		return;
	}
	const std::string name = InputText(field);
	if (!Window.open) {
		if (name.empty()) return;   // the game has not filled the window yet
		const bool ticked = Pending.waits && Pending.profile == Now.active && Pending.name == name ? Pending.ticked : HasTick(Now.active, name);
		Window = {true, ticked, ticked, Now.active, name, name};
		(void)Widgets->setToggleState(Ctx, box.h, ticked);
	} else {
		Window.name = name;
		bool ticked = Window.ticked;
		if (Widgets->getToggleState(Ctx, box.h, &ticked) == Wid::Result::Success) Window.ticked = ticked;
	}
	Place(box, BoxX, true);
	Place(text, TextX, true);
}
// the window was closed: the tick counts from the moment the game has the rule under its name
void HandlePending() {
	if (!Pending.waits || !NowOk) return;
	const std::uint64_t now = NowMs();
	Widget options;
	if (Now.active != Pending.profile) {
		Pending.waits = false;
		return;
	}
	const auto take = [&](const std::string& name) {
		SetTick(Pending.profile, name, Pending.ticked);
		if (name != Pending.rule && !HasRule(Now, Pending.rule)) SetTick(Pending.profile, Pending.rule, false);
		Pending.waits = false;
		FindActive();
	};
	if (HasRule(Now, Pending.name)) return take(Pending.name);
	if (options.Open(Options)) {
		Pending.closed = 0;
		return;
	}
	if (Pending.closed == 0) Pending.closed = now;
	if (now - Pending.closed < WaitMs) return;
	if (HasRule(Now, Pending.rule)) return take(Pending.rule);   // the game did not take the new name
	Pending.waits = false;
}

void __cdecl OnUpdate(const D2RL::PluginContext*, const D2RL::Threads::ClientUpdateEvent*, void*) noexcept {
	try {
		ReadSettings();
		if (!LootRulesReady()) return;
		if (Cfg.on || Window.open) Look();
		HandleBox();
		HandlePending();
		const std::uint64_t now = NowMs();
		if (Dirty && now - WriteAt > 1000) {   // a file that can not be written is tried again
			WriteAt = now;
			FindActive();
			Dirty = !SaveFile();
			if (Dirty && !WriteFailed) Ctx->LogInfo("Loot Filter Marks: loot_filter_marks.txt could not be written, trying again every second.");
			if (!Dirty && WriteFailed) Ctx->LogInfo("Loot Filter Marks: loot_filter_marks.txt is written now.");
			WriteFailed = Dirty;
		}
	} catch (...) {
	}
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		E("Marks", Sect, "show", "both", {{"both", "Pillar and map sign"}, {"pillar", "Pillar only"}, {"sign", "Map sign only"}}),
		B("Sign in the name of the drop", Sect, "label", "true"),
		C("Colour", Sect, "color", Blue, false),
		X("In the game's Loot Filter, in the window of a rule: tick"),
		X("\"Light pillar + map sign\". Every drop that meets the rule"),
		X("gets them. Only show rules that are on."),
		X("Perfect items keep their own colour, with this sign in it."),
	};
}
auto Note() -> const char* {
	if (const char* why = NotReady.load(); why != nullptr) return why;
	if (MarksNote() != nullptr) return MarksNote();
	return LootRulesReady() ? nullptr : "Not available with this game or D2RLoader version";
}

}  // namespace

void LootMarksSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Loot Filter Marks",
		.desc = "Pillar and map sign for a Loot Filter rule",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.note = Note,
	});
}

auto LootMarksInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	NotReady.store("Needs D2RLoader 1.4.2 or newer");
	const auto* api = context->GetApi();
	if (Threads == nullptr || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceUnregisterCallbackFieldEnd)
		|| !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceReleaseHandleFieldEnd) || !D2RL::HasPluginApiField(api, D2RL::PluginApiGetStoragePathFieldEnd)) return false;
	try {
		std::wstring  path(1024, L'\0');
		std::uint32_t need = 0;
		if (api->getStoragePath(context, D2RL::Storage::Kind::PluginData, path.data(), static_cast<std::uint32_t>(path.size()), &need) != D2RL::Storage::Result::Success) {
			NotReady.store("No folder for its file");
			return false;
		}
		File = std::filesystem::path(path.c_str()) / L"loot_filter_marks.txt";
		LoadFile();
		TickCount.store(static_cast<std::uint32_t>(Ticks.size()));
	} catch (...) {
		NotReady.store("No folder for its file");
		return false;
	}
	D2RL::Threads::ClientUpdateCallbackRegistration update {};
	update.structSize    = D2RL::Threads::ClientUpdateCallbackRegistrationSize;
	update.minIntervalMs = 50;
	update.callback      = OnUpdate;
	if (Threads->registerClientUpdateCallback(context, &update, &UpdateCb) != D2RL::Threads::Result::Success) return false;
	NotReady.store(nullptr);
	return true;
}

void LootMarksRefresh() noexcept {}   // the settings are read at every look

void LootMarksUnload() noexcept {
	if (UpdateCb != D2RL::Threads::InvalidCallbackHandle) (void)Threads->unregisterCallback(Ctx, UpdateCb);
	UpdateCb = D2RL::Threads::InvalidCallbackHandle;
	NotReady.store("Not started");
	try {
		if (Dirty) (void)SaveFile();
	} catch (...) {
	}
	Dirty = false;
}

auto LootMarksStatus() -> std::string {
	if (const char* why = NotReady.load(); why != nullptr) return std::string("Loot Filter Marks: off - ") + why;
	if (!CfgBool("bundle", "enabled", true) || !CfgBool(Sect, "enabled", true)) return "Loot Filter Marks: off";
	if (const char* why = Note(); why != nullptr) return std::string("Loot Filter Marks: off - ") + why;
	return "Loot Filter Marks: on, " + std::to_string(TickCount.load()) + " rules ticked, " + std::to_string(InUse.load()) + " of them at work in the active profile"
		+ (BoxMissing.load() ? "; no tick box in the window of a rule (an older D2RMM data mod \"Skorbis QoL Bundle\")" : "");
}

auto LootMarksPillar() noexcept -> bool { ReadSettings(); return Cfg.on && Cfg.pillar && NotReady.load() == nullptr; }
auto LootMarksLabel() noexcept -> bool { return Cfg.on && CfgBool(Sect, "label", true); }
auto LootMarksSign() noexcept -> bool { ReadSettings(); return Cfg.on && Cfg.sign && NotReady.load() == nullptr; }
auto LootMarksInUse() noexcept -> bool { return NowOk && !Active.empty(); }
auto LootMarksColour() noexcept -> std::uint32_t { ReadSettings(); return Cfg.colour; }

auto LootMarksStand(const std::vector<std::uint64_t>& rules) noexcept -> bool {
	return NowOk && std::any_of(rules.begin(), rules.end(), [](std::uint64_t k) { return std::find(ActiveKeys.begin(), ActiveKeys.end(), k) != ActiveKeys.end(); });
}

auto LootMarkRules(const D2RL::Items::ItemInfo& item) noexcept -> const std::vector<std::uint64_t>& {
	static const std::vector<std::uint64_t> None;
	try {
		if (!NowOk || Active.empty()) return None;
		std::uint64_t game = 0;
		if (!GameNumber(game)) return None;
		if (game != SeenGame || Seen.size() > 20000) {   // the numbers of units start again
			SeenGame = game;
			Seen.clear();
		}
		if (const auto at = Seen.find(item.runtimeId); at != Seen.end()) return at->second;
		if (NowMs() != NowAt) Look();   // the rules as they are now: the game may have moved them
		if (!NowOk) return None;
		std::vector<std::uint64_t> meets;
		for (std::size_t i = 0; i < Active.size(); ++i)
			if (LootRuleMeets(Now, Active[i], item.runtimeId, item.code == Gold)) meets.push_back(ActiveKeys[i]);
		return Seen[item.runtimeId] = std::move(meets);
	} catch (...) {
		return None;
	}
}
