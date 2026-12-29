// Skorbis QoL Bundle - module "Perfect Items" ([perfect] enabled): judging + the "Perfect" tooltip line.
//
// An item is perfect when every ranged roll is at its best end. Only uniques, sets and runewords (Skorbis 2026-11-28;
// toml-only [perfect] affix_items = true also judges magic / rare / crafted, untested).
// - Uniques / sets (and affix items): a throw-away preview of the same item (ItemService getItemPreviewTooltip with
//   ItemPreviewShowStatRanges = the Ctrl text) gives the ranges "(a-b)"; each ranged preview line must match a line of the real
//   tooltip with the best end (largest magnitude). Merc gear has no real tooltip for us (OwnerMismatch): the same preview
//   without ranges stands in for it. A tooltip also counts what is not the item's own: the bonuses of a worn set, jewels and runes in its sockets. So the
//   numbers come from the item's own stats and its base defense (OwnRolls) wherever they are known, worn or not.
// - Runewords: the preview cannot build them, so the ranges come from the compiled Runes + Properties rows (offsets found
//   from known rows on the game thread) and are compared with the item's own stat list.
// - The line: an SDK tooltip addition (registerItemTooltipListener, description top) "Perfect" in purple, crafted orange or
//   light blue ([perfect] colour = purple | orange | blue, also the colour of the effects).
// - Drops on the ground (PerfectDrop, for the pillars of Ground Effects and the circles of Map Signs): judged once, also before the item is
//   identified. Then only the host has the rolls, so they are read there (game thread) and judged with a preview here. In a game of
//   somebody else such an item has no answer until it is identified. Nothing of it is ever shown but "perfect".
// The effects (grid items, tooltip frame) are perfect_fx.cpp. Console "skperfect" explains the last hovered item.

#include "qol.h"
#include "settings_model.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/threads.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

std::atomic<std::uint64_t> TooltipTick {0};

const char* const Sect = "perfect";

const D2RL::ItemService*      ItemSvc = nullptr;
const D2RL::DataTableService* Tables  = nullptr;
const D2RL::SharedEventService* Events = nullptr;
D2RL::SharedEvents::ListenerHandle TipHandle = D2RL::SharedEvents::InvalidHandle;
const D2RL::PluginContext*    Ctx = nullptr;

bool          On = true, LineOn = true, AffixItems = false;
SkModel::Colour Colour {190, 100, 255};
int           SuffixRows = 785;   // MagicSuffix row count: combined affix id -> prefix / suffix row
std::uint32_t CfgGen = 0xFFFFFFFF;
void ReadSettings() {
	if (CfgGen == CfgGeneration()) return;
	CfgGen = CfgGeneration();
	On = CfgBool(Sect, "enabled", true) && MarksOn();
	LineOn = CfgBool(Sect, "line", true);
	AffixItems = CfgBool(Sect, "affix_items", false);
	Colour = SkModel::RgbOr(CfgText(Sect, "colour", "190,100,255"), "190,100,255");
	SuffixRows = static_cast<int>(CfgFloat(Sect, "suffix_rows", 785.0f));
	if (SuffixRows <= 0) SuffixRows = 785;
}

// ---- text judging -------------------------------------------------------------------------------------------------
// Remove colour codes (U+E07E + char, "ÿc" + char).
auto Plain(const std::string& s) -> std::string {
	std::string out;
	for (std::size_t i = 0; i < s.size();) {
		const auto b = [&](std::size_t k) { return k < s.size() ? static_cast<unsigned char>(s[k]) : 0; };
		if (b(i) == 0xEE && b(i + 1) == 0x81 && b(i + 2) == 0xBE) { i += 4; continue; }
		if (b(i) == 0xC3 && b(i + 1) == 0xBF && b(i + 2) == 'c') { i += 4; continue; }
		if (b(i) == 0xFF && b(i + 1) == 'c') { i += 3; continue; }
		out += s[i++];
	}
	return out;
}

auto SplitLines(const std::string& text) -> std::vector<std::string> {
	std::vector<std::string> out;
	std::size_t s = 0;
	while (s <= text.size()) {
		std::size_t e = text.find('\n', s);
		if (e == std::string::npos) e = text.size();
		std::string l = Plain(text.substr(s, e - s));
		while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
		if (!l.empty()) out.push_back(l);
		s = e + 1;
	}
	return out;
}

// A preview line with ranges, e.g. "+(25-30) to Strength": the text pieces between the ranges and each range.
struct Template {
	std::vector<std::string>           pieces;   // ranges.size() + 1
	std::vector<std::pair<long, long>> ranges;
};

auto ParseTemplate(const std::string& line, Template& t) -> bool {
	t = {};
	std::string cur;
	for (std::size_t i = 0; i < line.size();) {
		if (line[i] == '(') {
			std::size_t j = i + 1;
			auto num = [&](long& v) {
				const std::size_t b = j;
				while (j < line.size() && std::isdigit(static_cast<unsigned char>(line[j]))) ++j;
				if (j == b) return false;
				v = std::strtol(line.substr(b, j - b).c_str(), nullptr, 10);
				return true;
			};
			long a = 0, c = 0;
			if (num(a) && j < line.size() && line[j] == '-' && (++j, num(c)) && j < line.size() && line[j] == ')') {
				t.pieces.push_back(cur);
				cur.clear();
				t.ranges.push_back({a, c});
				i = j + 1;
				continue;
			}
		}
		cur += line[i++];
	}
	t.pieces.push_back(cur);
	return !t.ranges.empty();
}

// Match a real tooltip line against a template; the numbers where the ranges were go to vals. "Socketed (2)" keeps its brackets, with a range they are gone:
// "Socketed (1-2)".
auto MatchLine(const std::string& line, const Template& t, std::vector<long>& vals) -> bool {
	vals.clear();
	std::size_t pos = 0;
	for (std::size_t k = 0; k < t.pieces.size(); ++k) {
		const std::string& piece = t.pieces[k];
		if (line.compare(pos, piece.size(), piece) != 0) return false;
		pos += piece.size();
		if (k == t.ranges.size()) break;
		const bool brackets = pos < line.size() && line[pos] == '(';
		if (brackets) ++pos;
		const std::size_t b = pos;
		while (pos < line.size() && std::isdigit(static_cast<unsigned char>(line[pos]))) ++pos;
		if (pos == b) return false;
		vals.push_back(std::strtol(line.substr(b, pos - b).c_str(), nullptr, 10));
		if (brackets && (pos >= line.size() || line[pos++] != ')')) return false;
	}
	return pos == line.size();
}

struct Verdict { bool perfect = false; int ranged = 0, best = 0; std::string why; };
// Ground items have no real tooltip, a preview stands in for it, and that makes up the defense of the plain item. So the line of the defense
// takes the number the item really has: text = the tooltip of the plain item (its lines are how we know that line).
struct PlainItem { std::string text; std::int32_t defense = 0; };

// "(Based on Character Level)" in the language of the game: such a line has a range too, from level 1 to 99, but it is no roll
const D2RL::LocalizationService* Loc = nullptr;
auto LevelText() -> std::string {
	char text[256] {};
	std::uint32_t need = 0;
	if (Loc != nullptr && Ctx != nullptr && Loc->getStringByKey(Ctx, "d2r:increaseswithplaylevelX", text, sizeof(text), &need) == D2RL::Localization::Result::Success)
		if (const std::string s = Plain(text); s.size() > 3) return s;
	return "(Based on Character Level)";
}

using Totals = std::map<std::uint32_t, std::int32_t>;   // the item's own stats (layer 0) by stat id
// The game writes some lines of an item as one: four equal resists = "All Resistances", four equal attributes = "to all Attributes", the least and the
// most damage = "Adds 1-5 fire damage". The preview with ranges has them one by one, so they find no line; the item's own stats answer then.
struct Joined { std::uint32_t stat[4]; int count; };
constexpr Joined Joins[] = {{{39, 41, 43, 45}, 4}, {{0, 1, 2, 3}, 4}, {{21, 22}, 2}, {{48, 49}, 2}, {{50, 51}, 2}, {{52, 53}, 2}, {{54, 55}, 2}};
struct Line { std::string text; Template t; bool matched = false; std::vector<long> vals, shown {}; const char* from = "tooltip"; };   // shown: by the tooltip

void Rejoin(std::vector<Line>& lines, const Totals& stats) {
	std::vector<Line*> open;
	for (auto& l : lines) if (!l.matched && l.t.ranges.size() == 1) open.push_back(&l);
	const auto in = [](long v, const Line& l) { return v != 0 && std::labs(v) >= (std::min)(l.t.ranges[0].first, l.t.ranges[0].second) && std::labs(v) <= (std::max)(l.t.ranges[0].first, l.t.ranges[0].second); };
	const auto value = [&](std::uint32_t id) { const auto at = stats.find(id); return at != stats.end() ? static_cast<long>(at->second) : 0L; };
	bool used[std::size(Joins)] {};
	for (std::size_t i = 0; i < open.size();) {
		int  best = -1;
		long low = 0;
		for (std::size_t j = 0; j < std::size(Joins); ++j) {
			const Joined& g = Joins[j];
			if (used[j] || i + static_cast<std::size_t>(g.count) > open.size() || (best >= 0 && Joins[best].count > g.count)) continue;
			const long first = value(g.stat[0]), last = value(g.stat[g.count - 1]);
			bool fits = true;
			if (g.count == 4) for (int k = 0; k < 4; ++k) fits = fits && value(g.stat[k]) == first && in(first, *open[i + static_cast<std::size_t>(k)]);
			else {
				const bool turned = open[i]->t.ranges[0].second > open[i + 1]->t.ranges[0].second;   // the most damage may stand first
				fits = in(first, *open[turned ? i + 1 : i]) && in(last, *open[turned ? i : i + 1]);
			}
			if (!fits || (best >= 0 && std::labs(first) >= low)) continue;   // two fit: the worse one, never a "Perfect" too much
			best = static_cast<int>(j);
			low = std::labs(first);
		}
		if (best < 0) { ++i; continue; }
		const Joined& g = Joins[best];
		used[best] = true;
		const bool turned = g.count == 2 && open[i]->t.ranges[0].second > open[i + 1]->t.ranges[0].second;
		for (int k = 0; k < g.count; ++k) {
			Line& l = *open[i + static_cast<std::size_t>(turned ? 1 - k : k)];
			l.vals = {value(g.stat[k])};
			l.matched = true;
		}
		i += static_cast<std::size_t>(g.count);
	}
}

// What the item rolled by itself: text = the preview without ranges, made of all its stats. The set's part is not in its lines: a preview is not worn. plain.defense: 0 = not known, or it has Enhanced Defense: then its
// base is always the best one, and the roll stands in the line of the Enhanced Defense.
// both: rolls of a stat that the set also gives. The text of a preview can not tell the two apart.
struct Roll { long least, most, value; };
struct OwnRolls { std::string text; Totals stats; PlainItem plain; std::vector<Roll> both; };

// log = for skperfect: a line for each range, where its number is from
auto Judge(const std::string& preview, const std::string& real, const Totals& all, const PlainItem* plain = nullptr, const OwnRolls* own = nullptr, std::string* log = nullptr) -> Verdict {
	Verdict v;
	const Totals& stats = own != nullptr ? own->stats : all;
	const auto ol   = own != nullptr ? SplitLines(own->text) : std::vector<std::string> {};
	const auto base = own != nullptr ? SplitLines(own->plain.text) : plain != nullptr ? SplitLines(plain->text) : std::vector<std::string> {};
	const auto rl = SplitLines(real);
	const std::string level = LevelText();
	auto pl = SplitLines(preview);
	// staves / orbs: the preview lists "possible base rolls" (class skills of the base), not this item's rolls. The text runs
	// bottom-up, so those lines come before that header: drop them.
	for (std::size_t i = 0; i < pl.size(); ++i)
		if (SkModel::Lower(pl[i]).find("possible base rolls") != std::string::npos) { pl.erase(pl.begin(), pl.begin() + static_cast<std::ptrdiff_t>(i) + 1); break; }
	std::vector<Line> lines;
	for (const auto& text : pl) {
		Line l;
		if (text.find(level) != std::string::npos || !ParseTemplate(text, l.t)) continue;
		l.text = text;
		for (const auto& r : rl) if (MatchLine(r, l.t, l.vals)) { l.matched = true; break; }
		if (l.matched && plain != nullptr && l.t.ranges.size() == 1 && l.t.pieces.back().empty() && plain->defense >= l.t.ranges[0].first && plain->defense <= l.t.ranges[0].second) {
			std::vector<long> any;
			if (std::any_of(base.begin(), base.end(), [&](const std::string& b) { return MatchLine(b, l.t, any); })) l.vals[0] = plain->defense;
		}
		if (own != nullptr) {
			l.shown = l.matched ? l.vals : std::vector<long> {};
			std::vector<long> mine;
			const auto in = [&](const std::vector<std::string>& texts) { return std::any_of(texts.begin(), texts.end(), [&](const std::string& t) { return MatchLine(t, l.t, mine); }); };
			const long defense = own->plain.defense;
			const bool last    = l.t.ranges.size() == 1 && l.t.pieces.back().empty();   // the number ends the line
			const auto both    = std::find_if(own->both.begin(), own->both.end(), [&](const Roll& r) { return l.t.ranges.size() == 1 && l.t.ranges[0] == std::pair {r.least, r.most}; });
			if (last && in(base)) {   // the defense: a preview makes that of the plain item up
				if (defense > 0) { l.vals = {defense}; l.matched = true; l.from = "own defense"; }
			} else if (both != own->both.end()) { l.vals = {both->value}; l.matched = true; l.from = "own stat"; }
			else if (in(ol)) { l.vals = mine; l.matched = true; l.from = "own preview"; }
			else if (last && l.matched && defense >= l.t.ranges[0].first && defense <= l.t.ranges[0].second && l.vals[0] > l.t.ranges[0].second) {   // more than it can roll, and the own defense fits
				l.vals = {defense}; l.from = "own defense, by its range";
			}
		}
		lines.push_back(std::move(l));
	}
	Rejoin(lines, stats);
	for (const auto& l : lines)
		for (std::size_t i = 0; i < l.t.ranges.size(); ++i) {
			if (l.t.ranges[i].first == l.t.ranges[i].second) continue;
			++v.ranged;
			const long best = (std::max)(std::labs(l.t.ranges[i].first), std::labs(l.t.ranges[i].second));
			if (l.matched && std::labs(l.vals[i]) >= best) ++v.best;
			else if (v.why.empty()) v.why = (l.matched ? "below best: " : "no matching line: ") + l.text;
		}
	if (log != nullptr) for (const auto& l : lines) {
		const auto list = [](const std::vector<long>& of) { std::string s; for (const long n : of) s += (s.empty() ? "" : "/") + std::to_string(n); return s.empty() ? std::string("none") : s; };
		*log += "judged " + (l.matched ? list(l.vals) + " (" + l.from + ")" : std::string("nothing")) + ", tooltip " + list(l.shown) + ": " + l.text + "\n";
	}
	v.perfect = v.ranged > 0 && v.best == v.ranged;
	if (v.ranged == 0) v.why = "no ranged line";
	return v;
}

// ---- runewords: Runes row (7 x {prop, param, min, max}) + Properties row (func[7], val[7], stat[7]) -----------------------
struct RwSpec { std::uint32_t prop; std::int32_t param, min, max; };
struct PropMap { std::array<std::uint8_t, 7> func {}; std::array<std::uint16_t, 7> val {}; std::array<std::uint16_t, 7> stat {}; };
std::mutex                         RwLock;
std::vector<std::array<RwSpec, 7>> RwRows;
std::vector<PropMap>               Props;
// Uniques and sets, the second way to judge a drop: the same 16 byte entries stand in the rows of UniqueItems (12) and SetItems (9)
using ItemProps = std::vector<RwSpec>;
std::vector<ItemProps>             UniqueRows, SetRows, SetBonuses;   // SetBonuses: what the set adds to a piece (10 entries behind its own 9)
std::atomic<int>                   RwState {0};   // 0 not loaded, 1 loading, 2 ready, 3 failed
std::atomic<std::uint64_t>         RwAsked {0};   // when the loading began
std::string                        RwInfo = "runeword tables not loaded";

template <typename T> auto Rd(const void* base, std::size_t off) -> T {
	T v {};
	std::memcpy(&v, static_cast<const unsigned char*>(base) + off, sizeof(T));
	return v;
}

// Where the entries stand in a row: found by rows we know (row, entry, property, least, most), so another build or a changed table finds nothing
// instead of something wrong. Properties: 5 ac%, 6 red-mag, 7 str, 15 att, 28 dmg-max, 29 dmg%, 41 res-all, 59 mag%
struct KnownEntry { std::uint32_t row; std::size_t entry; std::uint32_t prop; std::int32_t least, most; };
constexpr KnownEntry KnownUniques[] = {{0, 0, 7, 8, 8}, {0, 3, 29, 60, 70}, {1, 4, 29, 60, 70}, {105, 5, 5, 20, 30}, {120, 2, 15, 50, 75}, {120, 3, 59, 15, 30}, {210, 1, 41, 20, 35}, {210, 3, 6, 9, 13}};
constexpr KnownEntry KnownBonuses[] = {{73, 0, 56, 25, 25}, {73, 2, 0, 120, 120}, {73, 4, 66, 10, 10}, {74, 2, 124, 2, 2}, {74, 4, 0, 160, 160}, {135, 4, 7, 15, 15}};   // swing2, ac, lifesteal, skilltab
constexpr KnownEntry KnownSets[]    = {{2, 0, 15, 75, 75}, {2, 1, 28, 17, 23}, {35, 0, 7, 10, 10}, {55, 0, 5, 275, 325}, {55, 1, 41, 10, 10}, {76, 4, 59, 10, 15}};
template <std::size_t K> auto ReadItemProps(const D2RL::DataTables::TableView& t, std::size_t entries, const KnownEntry (&known)[K], std::string& info) -> std::vector<ItemProps> {
	const auto* base = static_cast<const unsigned char*>(t.rows);
	int found = -1, places = 0;
	for (std::size_t o = 0; o + entries * 16 <= t.rowSize; o += 4) {
		std::size_t same = 0;
		for (const auto& k : known) {
			if (k.row >= t.rowCount) continue;
			const auto* at = base + static_cast<std::size_t>(k.row) * t.rowSize + o + k.entry * 16;
			if (Rd<std::uint32_t>(at, 0) == k.prop && Rd<std::int32_t>(at, 8) == k.least && Rd<std::int32_t>(at, 12) == k.most) ++same;
		}
		if (same * 2 <= K) continue;   // more than half: another mod may have changed some of these items
		found = static_cast<int>(o);
		++places;
	}
	char line[120];
	std::snprintf(line, sizeof(line), "%u rows x %u at 0x%x (%d places); ", t.rowCount, t.rowSize, found, places);
	info += line;
	std::vector<ItemProps> out;
	if (places != 1) return out;
	out.resize(t.rowCount);
	for (std::size_t r = 0; r < out.size(); ++r)
		for (std::size_t n = 0; n < entries; ++n) {
			const auto* at = base + r * t.rowSize + static_cast<std::size_t>(found) + n * 16;
			const RwSpec e {Rd<std::uint32_t>(at, 0), Rd<std::int32_t>(at, 4), Rd<std::int32_t>(at, 8), Rd<std::int32_t>(at, 12)};
			if (e.prop != UINT32_MAX) out[r].push_back(e);
		}
	return out;
}

// here = not null: a try on the UI thread, no answer is not the last word
void __cdecl LoadRwTables(const D2RL::PluginContext* context, void* here) noexcept {
	std::string info;
	const D2RL::DataTables::Bank banks[] = {D2RL::DataTables::Bank::Rotw, D2RL::DataTables::Bank::Lod, D2RL::DataTables::Bank::Classic};
	for (const auto bank : banks) {
		D2RL::DataTables::TableView runes {}, props {};
		runes.structSize = D2RL::DataTables::TableViewSize;
		props.structSize = D2RL::DataTables::TableViewSize;
		const auto r1 = Tables->getTable(context, bank, D2RL::DataTables::TableId::Runes, &runes);
		const auto r2 = Tables->getTable(context, bank, D2RL::DataTables::TableId::Properties, &props);
		char line[200];
		std::snprintf(line, sizeof(line), "bank %u: runes %u (%u x %u), properties %u (%u x %u); ", static_cast<unsigned>(bank),
			static_cast<unsigned>(r1), runes.rowCount, runes.rowSize, static_cast<unsigned>(r2), props.rowCount, props.rowSize);
		info += line;
		if (r1 != D2RL::DataTables::Result::Success || r2 != D2RL::DataTables::Result::Success || runes.rows == nullptr || props.rows == nullptr
			|| runes.rowCount == 0 || props.rowCount <= 8)
			continue;
		// offsets from known rows: properties.txt rows 0-5 (ac, ac-miss, ac-hth, red-dmg, red-dmg%, ac%: stat1 31/32/33/34/36/16,
		// func1 1/1/1/1/1/2) and runes.txt row 0 (Ancients' Pledge: res-cold 30, res-all 13)
		const auto* p0 = static_cast<const unsigned char*>(props.rows);
		auto pRow = [&](std::uint32_t i) { return p0 + static_cast<std::size_t>(i) * props.rowSize; };
		int statOff = -1, funcOff = -1;
		const std::uint16_t wantStat[6] = {31, 32, 33, 34, 36, 16};
		for (std::uint32_t o = 0; o + 14 <= props.rowSize && statOff < 0; o += 2) {
			bool ok = true;
			for (std::uint32_t i = 0; i < 6 && ok; ++i) ok = Rd<std::uint16_t>(pRow(i), o) == wantStat[i];
			if (ok) statOff = static_cast<int>(o);
		}
		const std::uint8_t wantFunc[6] = {1, 1, 1, 1, 1, 2};
		for (std::uint32_t o = 0; o + 7 <= props.rowSize && funcOff < 0; ++o) {
			bool ok = true;
			for (std::uint32_t i = 0; i < 6 && ok; ++i) ok = pRow(i)[o] == wantFunc[i] && pRow(i)[o + 1] == 0;
			if (ok && statOff >= 0 && static_cast<int>(o) < statOff) funcOff = static_cast<int>(o);
		}
		const auto* r0 = static_cast<const unsigned char*>(runes.rows);
		int runeOff = -1;
		for (std::uint32_t o = 0; o + 7 * 16 <= runes.rowSize && runeOff < 0; o += 4)
			if (Rd<std::uint32_t>(r0, o) == 35 && Rd<std::int32_t>(r0, o + 8) == 30 && Rd<std::int32_t>(r0, o + 12) == 30
				&& Rd<std::uint32_t>(r0, o + 16) == 41 && Rd<std::int32_t>(r0, o + 24) == 13 && Rd<std::int32_t>(r0, o + 28) == 13)
				runeOff = static_cast<int>(o);
		const int valOff = funcOff >= 14 ? funcOff - 14 : -1;
		std::snprintf(line, sizeof(line), "offsets runes 0x%x, properties val %d func %d stat %d; ", runeOff, valOff, funcOff, statOff);
		info += line;
		if (runeOff < 0 || statOff < 0 || funcOff < 0 || valOff < 0) {
			std::lock_guard<std::mutex> g(RwLock);
			RwInfo = info + "layout not found - runewords off";
			RwState = 3;
			return;
		}
		std::vector<std::array<RwSpec, 7>> rows(runes.rowCount);
		for (std::uint32_t i = 0; i < runes.rowCount; ++i) {
			const auto* row = r0 + static_cast<std::size_t>(i) * runes.rowSize;
			for (std::size_t n = 0; n < 7; ++n) {
				const std::size_t o = static_cast<std::size_t>(runeOff) + n * 16;
				rows[i][n] = {Rd<std::uint32_t>(row, o), Rd<std::int32_t>(row, o + 4), Rd<std::int32_t>(row, o + 8), Rd<std::int32_t>(row, o + 12)};
			}
		}
		std::vector<PropMap> pm(props.rowCount);
		for (std::uint32_t i = 0; i < props.rowCount; ++i)
			for (std::size_t k = 0; k < 7; ++k) {
				pm[i].val[k]  = Rd<std::uint16_t>(pRow(i), static_cast<std::size_t>(valOff) + k * 2);
				pm[i].func[k] = Rd<std::uint8_t>(pRow(i), static_cast<std::size_t>(funcOff) + k);
				pm[i].stat[k] = Rd<std::uint16_t>(pRow(i), static_cast<std::size_t>(statOff) + k * 2);
			}
		std::vector<ItemProps> uniques, sets, bonuses;
		D2RL::DataTables::TableView view {};
		view.structSize = D2RL::DataTables::TableViewSize;
		if (Tables->getTable(context, bank, D2RL::DataTables::TableId::UniqueItems, &view) == D2RL::DataTables::Result::Success && view.rows != nullptr) { info += "uniques "; uniques = ReadItemProps(view, 12, KnownUniques, info); }
		view = {};
		view.structSize = D2RL::DataTables::TableViewSize;
		if (Tables->getTable(context, bank, D2RL::DataTables::TableId::SetItems, &view) == D2RL::DataTables::Result::Success && view.rows != nullptr) { info += "sets "; sets = ReadItemProps(view, 9, KnownSets, info); info += "their bonuses "; bonuses = ReadItemProps(view, 10, KnownBonuses, info); }
		std::lock_guard<std::mutex> g(RwLock);
		RwRows = std::move(rows);
		Props  = std::move(pm);
		UniqueRows = std::move(uniques);
		SetRows    = std::move(sets);
		SetBonuses = std::move(bonuses);
		RwInfo = info + "ready";
		RwState = 2;
		return;
	}
	if (here != nullptr) return;
	std::lock_guard<std::mutex> g(RwLock);
	RwInfo = info + "no bank answered - runewords off";
	RwState = 3;
}

// UI thread. The loader gives the tables there too, so they are here at once, also for a guest, who has no game thread. The game thread is the second way.
void RequestRwTables(const D2RL::PluginContext* context) {
	if (Tables == nullptr) return;
	int expected = 0;
	if (!RwState.compare_exchange_strong(expected, 1)) {
		if (expected != 1 || NowMs() - RwAsked.load() < 5000) return;   // asked long ago and no answer: the loader threw it away with the game that ended
	}
	RwAsked.store(NowMs());
	static int here = 0;
	LoadRwTables(context, &here);
	if (RwState.load() != 1) return;
	if (Threads->runOnGameThread(context, LoadRwTables, nullptr) != D2RL::Threads::Result::Success) RwState = 0;
}

// property funcs whose stat takes the rolled value (15/16/17 = fixed min/max/param, 11/19/23/24 = procs/charges ...)
auto RolledFunc(std::uint8_t f) -> bool {
	switch (f) {
	case 1: case 2: case 3: case 5: case 6: case 7: case 8: case 13: case 21: case 22: return true;
	default: return false;
	}
}
auto Shifted(std::uint16_t stat) -> bool { return stat >= 6 && stat <= 11; }   // life / mana / stamina are stored << 8

struct RwVerdict { bool ready = false, perfect = false; int ranged = 0, best = 0; std::string why, log; };

auto JudgeRuneword(const D2RL::PluginContext* context, D2RL::ItemHandle item, std::int32_t rwRow, bool withLog) -> RwVerdict {
	RwVerdict v;
	if (RwState.load() != 2) RequestRwTables(context);
	if (RwState.load() != 2) {
		std::lock_guard<std::mutex> g(RwLock);
		v.why = RwInfo;
		return v;
	}
	D2RL::Items::ItemDetails det {};
	det.structSize = sizeof(det);
	std::vector<D2RL::Items::ItemStatValue> stats(256);
	if (ItemSvc->getItemDetails(context, item, &det, stats.data(), static_cast<std::uint32_t>(stats.size())) != D2RL::Items::Result::Success) { v.why = "no details"; return v; }
	stats.resize((std::min)(static_cast<std::size_t>(det.statCount), stats.size()));
	std::lock_guard<std::mutex> g(RwLock);
	if (rwRow < 0 || static_cast<std::size_t>(rwRow) >= RwRows.size()) { v.why = "runeword row unknown"; return v; }
	v.ready = true;
	char line[200];
	bool allBest = true;
	for (const auto& sp : RwRows[static_cast<std::size_t>(rwRow)]) {
		if (sp.prop == UINT32_MAX) continue;
		if ((sp.prop >> 16) != 0 || sp.prop >= Props.size()) {
			if (withLog) { std::snprintf(line, sizeof(line), "    prop 0x%x param %d %d-%d: group/unknown, skipped\n", sp.prop, sp.param, sp.min, sp.max); v.log += line; }
			continue;
		}
		const auto& pm = Props[sp.prop];
		const bool ranged = sp.min != sp.max;
		bool propBest = true, counted = false;
		for (std::size_t k = 0; k < 7; ++k) {
			if (pm.func[k] == 0 || !ranged || !RolledFunc(pm.func[k])) continue;
			counted = true;
			// funcs 5/6/7 (dmg-min / dmg-max / dmg%) leave the stat column empty: the game writes mindamage (21), maxdamage (22)
			// and item_maxdamage_percent (17) itself
			const std::uint16_t stat = pm.func[k] == 5 ? 21 : pm.func[k] == 6 ? 22 : pm.func[k] == 7 ? 17 : pm.stat[k];
			const std::uint32_t layer = pm.func[k] == 22 ? static_cast<std::uint32_t>(sp.param) : pm.func[k] == 21 ? pm.val[k] : 0u;
			const std::int32_t best = std::abs(sp.max) >= std::abs(sp.min) ? sp.max : sp.min;
			std::int32_t have = 0;
			bool found = false;
			for (const auto& e : stats) {
				if (e.statId != stat || (layer != 0 && e.layer != layer)) continue;
				const std::int32_t val = Shifted(stat) ? e.value >> 8 : e.value;
				if (!found || std::abs(val) > std::abs(have)) have = val;
				found = true;
			}
			const bool ok = found && std::abs(have) >= std::abs(best);
			if (!ok) propBest = false;
			if (withLog) {
				std::snprintf(line, sizeof(line), "    prop %u param %d %d-%d -> func %u stat %u layer %u: item %s%d, best %d %s\n", sp.prop, sp.param, sp.min, sp.max,
					pm.func[k], stat, layer, found ? "" : "(none) ", have, best, ok ? "OK" : "LOW");
				v.log += line;
			}
		}
		if (counted) {
			++v.ranged;
			if (propBest) ++v.best; else allBest = false;
		}
	}
	v.perfect = v.ranged > 0 && allBest;
	if (v.ranged == 0) v.why = "no ranged property";
	return v;
}

// A unique or set item by its row and its own stats, without any text. Not as wide as the tooltip: a rolled property we can not follow = not perfect.
struct TableVerdict { bool ready = false, perfect = false; int ranged = 0, best = 0, unknown = 0; };
auto JudgeByTable(const D2RL::Items::ItemInfo& info, const std::vector<D2RL::Items::ItemStatValue>& stats) -> TableVerdict {
	TableVerdict v;
	const std::lock_guard<std::mutex> g(RwLock);
	const auto& rows = info.quality == D2RL::Items::Quality::Unique ? UniqueRows : SetRows;
	if (info.quality != D2RL::Items::Quality::Unique && info.quality != D2RL::Items::Quality::Set) return v;
	if (info.qualityRecordId < 0 || static_cast<std::size_t>(info.qualityRecordId) >= rows.size()) return v;
	v.ready = true;
	using Key = std::pair<std::uint32_t, std::uint32_t>;   // stat, layer
	std::map<Key, long> most;                              // two properties may write into one stat: their best values add up
	std::vector<std::vector<Key>> rolls;                   // one entry for each property that rolls
	for (const auto& e : rows[static_cast<std::size_t>(info.qualityRecordId)]) {
		const bool ranged = e.min != e.max;
		if (e.prop >= Props.size()) { v.unknown += ranged ? 1 : 0; continue; }   // a group of properties
		const auto& pm = Props[e.prop];
		std::vector<Key> keys;
		bool fixed = false;
		for (std::size_t k = 0; k < 7; ++k) {
			const std::uint8_t f = pm.func[k];
			if (f == 0) continue;
			if (f == 14) {   // sockets
				if (ranged) { ++v.ranged; if (info.socketCount == static_cast<std::uint32_t>((std::max)(e.min, e.max))) ++v.best; }
				fixed = true;
				continue;
			}
			if (f == 10 && ranged) { ++v.unknown; fixed = true; continue; }        // skill tab: the layer is not known for sure
			if (!RolledFunc(f)) { fixed = true; continue; }                        // damage from - to, charges, chance to cast: no rolls
			const std::uint32_t stat  = f == 5 ? 21u : f == 6 ? 22u : f == 7 ? 17u : pm.stat[k];
			const std::uint32_t layer = f == 22 ? static_cast<std::uint32_t>(e.param) : f == 21 ? pm.val[k] : 0u;
			most[{stat, layer}] += std::abs(e.max) >= std::abs(e.min) ? e.max : e.min;
			keys.push_back({stat, layer});
		}
		if (ranged && !keys.empty()) rolls.push_back(std::move(keys));
		else if (ranged && !fixed) ++v.unknown;
	}
	for (const auto& keys : rolls) {
		++v.ranged;
		const bool good = std::all_of(keys.begin(), keys.end(), [&](const Key& key) {
			long sum = 0, want = most[key];
			bool one = false;
			for (const auto& s : stats) {
				if (s.statId != key.first || s.layer != key.second) continue;
				const long value = Shifted(static_cast<std::uint16_t>(key.first)) ? s.value >> 8 : s.value;
				sum += value;
				one = one || value == want;   // the bonus of a set stands in a list of its own
			}
			return one || sum == want;
		});
		if (good) ++v.best;
	}
	v.perfect = v.unknown == 0 && v.ranged > 0 && v.best == v.ranged;
	return v;
}

// ---- preview (uniques, sets, affix items) ---------------------------------------------------------------------------
// text = with ranges, real = the tooltip. mine, plain (only of BuildPreview) = the preview without ranges, the lines of the plain item; "" = refused.
// ranges, values: the loader's answers to the two previews
struct Built { bool ok = false; std::string text, real, info, mine, plain; Totals stats; int ranges = -1, values = -1; };

// live = InvalidItemHandle: no real tooltip, the preview without ranges stands in for it
auto PreviewOf(const D2RL::PluginContext* context, const D2RL::Items::ItemInfo& info, const std::vector<D2RL::Items::ItemStatValue>& stats, D2RL::ItemHandle live, std::string* plain = nullptr, std::string* mine = nullptr) -> Built {
	Built b;
	// the item's own stat totals by (stat, layer)
	std::map<std::pair<std::uint32_t, std::uint32_t>, std::int32_t> sum;
	for (const auto& e : stats) sum[{e.statId, e.layer}] += e.value;
	for (const auto& [k, value] : sum) if (k.second == 0) b.stats[k.first] = value;
	std::vector<D2RL::Items::ItemPreviewStat> ps;
	for (const auto& [k, val] : sum) {
		if (ps.size() >= D2RL::Items::MaxItemPreviewStats) break;
		ps.push_back({k.first, k.second, val});
	}
	D2RL::Items::ItemPreviewSpec spec {};
	spec.structSize       = D2RL::Items::ItemPreviewSpecSize;
	spec.flags            = D2RL::Items::ItemPreviewShowStatRanges;
	spec.code             = info.code;
	spec.quality          = info.quality;
	spec.qualityRecordId  = (info.quality == D2RL::Items::Quality::Unique || info.quality == D2RL::Items::Quality::Set) ? static_cast<std::uint32_t>(info.qualityRecordId) : UINT32_MAX;
	spec.runewordRecordId = UINT32_MAX;
	spec.itemLevel        = info.itemLevel;
	spec.stateFlags       = info.stateFlags;
	spec.socketCount      = info.socketCount;
	const bool affixes = info.quality == D2RL::Items::Quality::Magic || info.quality == D2RL::Items::Quality::Rare || info.quality == D2RL::Items::Quality::Crafted;
	for (int i = 0; i < 3 && affixes; ++i) {
		const auto p = info.prefixIds[i], s = info.suffixIds[i];
		spec.prefixIds[i] = p > static_cast<std::uint32_t>(SuffixRows) ? p - static_cast<std::uint32_t>(SuffixRows) : 0;
		spec.suffixIds[i] = s <= static_cast<std::uint32_t>(SuffixRows) ? s : 0;
	}
	spec.statCount = static_cast<std::uint32_t>(ps.size());
	spec.stats     = ps.data();
	std::string out(16 * 1024, '\0');
	std::uint32_t need = 0;
	const auto r = ItemSvc->getItemPreviewTooltip(context, &spec, out.data(), static_cast<std::uint32_t>(out.size()), &need);
	char line[256];
	std::snprintf(line, sizeof(line), "code %.4s quality %u row %d ilvl %u state 0x%x sockets %u prefix %u/%u/%u suffix %u/%u/%u stats %zu preview %u",
		reinterpret_cast<const char*>(&info.code), static_cast<unsigned>(info.quality), info.qualityRecordId, info.itemLevel, info.stateFlags,
		info.socketCount, info.prefixIds[0], info.prefixIds[1], info.prefixIds[2], info.suffixIds[0], info.suffixIds[1], info.suffixIds[2], ps.size(),
		static_cast<unsigned>(r));
	b.info = line;
	b.ranges = static_cast<int>(r);
	if (r != D2RL::Items::Result::Success) return b;
	out.resize(std::strlen(out.c_str()));
	b.text = out;
	std::string real(16 * 1024, '\0');
	if (live == D2RL::InvalidItemHandle || ItemSvc->getItemTooltip(context, live, real.data(), static_cast<std::uint32_t>(real.size()), &need) != D2RL::Items::Result::Success) {
		// merc gear (OwnerMismatch): the same preview WITHOUT ranges shows the item's own values
		spec.flags = 0;
		std::fill(real.begin(), real.end(), '\0');
		b.values = static_cast<int>(ItemSvc->getItemPreviewTooltip(context, &spec, real.data(), static_cast<std::uint32_t>(real.size()), &need));
		if (b.values != static_cast<int>(D2RL::Items::Result::Success)) return b;
		b.info += " real=preview";
	}
	real.resize(std::strlen(real.c_str()));
	b.real = real;
	b.ok = true;
	if (mine != nullptr && spec.flags == 0) *mine = real;
	else if (mine != nullptr) {
		spec.flags = 0;
		mine->assign(16 * 1024, '\0');
		if (ItemSvc->getItemPreviewTooltip(context, &spec, mine->data(), static_cast<std::uint32_t>(mine->size()), &need) != D2RL::Items::Result::Success) mine->clear();
		mine->resize(std::strlen(mine->c_str()));
	}
	if (plain != nullptr) {   // the lines of the plain item: a preview that is not identified has no others
		spec.flags = 0;
		spec.stateFlags &= ~D2RL::Items::ItemStateIdentified;
		plain->assign(16 * 1024, '\0');
		if (ItemSvc->getItemPreviewTooltip(context, &spec, plain->data(), static_cast<std::uint32_t>(plain->size()), &need) != D2RL::Items::Result::Success) plain->clear();
		plain->resize(std::strlen(plain->c_str()));
	}
	return b;
}

auto BuildPreview(const D2RL::PluginContext* context, D2RL::ItemHandle item) -> Built {
	Built b;
	D2RL::Items::ItemInfo info {};
	info.structSize = D2RL::Items::ItemInfoSize;
	if (ItemSvc->getItemInfo(context, item, &info) != D2RL::Items::Result::Success) return b;
	D2RL::Items::ItemDetails det {};
	det.structSize = sizeof(det);
	std::vector<D2RL::Items::ItemStatValue> stats(256);
	if (ItemSvc->getItemDetails(context, item, &det, stats.data(), static_cast<std::uint32_t>(stats.size())) != D2RL::Items::Result::Success) return b;
	stats.resize((std::min)(static_cast<std::size_t>(det.statCount), stats.size()));
	std::string mine, plain;
	b = PreviewOf(context, info, stats, item, &plain, &mine);
	b.mine = std::move(mine);
	b.plain = std::move(plain);
	return b;
}

// ---- the item's own rolls ---------------------------------------------------------------------------------------------
constexpr std::uint32_t StatDefense = 31, StatDefensePercent = 16;
const D2RL::StatService* StatSvc = nullptr;
const D2RL::InventoryService* InvSvc = nullptr;

// The stats without those of the set: they stand among the item's own ones, worn or not, each as an entry of its own. The table says what the set
// adds: such an entry goes, and what is left is the roll. Is that not clear (another table), the entry that fits what the item can roll, the lowest of several.
// (An entry also has the flags of its list. Whether they tell the two apart is not known: skperfect writes them down.)
// Never for a preview: there a number is the total of a stat, with that of the set (65 instead of 65 + 120 is a negative defense).
auto OwnStats(const D2RL::Items::ItemInfo& info, const std::vector<D2RL::Items::ItemStatValue>& stats, std::vector<Roll>& both) -> std::vector<D2RL::Items::ItemStatValue> {
	const bool set = info.quality == D2RL::Items::Quality::Set;
	if (!set && info.quality != D2RL::Items::Quality::Unique) return stats;
	const std::lock_guard<std::mutex> g(RwLock);
	const auto& rows = set ? SetRows : UniqueRows;
	if (info.qualityRecordId < 0 || static_cast<std::size_t>(info.qualityRecordId) >= rows.size()) return stats;
	using Key = std::pair<std::uint32_t, std::uint32_t>;   // stat, layer
	std::map<Key, std::pair<long, long>> can;
	bool followed = true;                                  // we know every stat the item can have
	std::vector<std::uint32_t> odd;                        // stats that also get a number we do not follow
	for (const auto& e : rows[static_cast<std::size_t>(info.qualityRecordId)]) {
		if (e.prop >= Props.size()) { followed = false; continue; }
		const auto& pm = Props[e.prop];
		for (std::size_t k = 0; k < 7; ++k) {
			const std::uint8_t f = pm.func[k];
			if (f == 0) continue;
			if (!RolledFunc(f)) { odd.push_back(pm.stat[k]); continue; }
			const std::uint32_t stat  = f == 5 ? 21u : f == 6 ? 22u : f == 7 ? 17u : pm.stat[k];
			const std::uint32_t layer = f == 22 ? static_cast<std::uint32_t>(e.param) : f == 21 ? pm.val[k] : 0u;
			auto& range = can[{stat, layer}];
			range.first += (std::min)(e.min, e.max);
			range.second += (std::max)(e.min, e.max);
		}
	}
	std::map<Key, std::vector<long>> given;                // by the set
	if (set && static_cast<std::size_t>(info.qualityRecordId) < SetBonuses.size()) for (const auto& e : SetBonuses[static_cast<std::size_t>(info.qualityRecordId)]) {
		if (e.prop >= Props.size() || e.min != e.max) continue;
		const auto& pm = Props[e.prop];
		for (std::size_t k = 0; k < 7; ++k) if (const std::uint8_t f = pm.func[k]; f != 0 && RolledFunc(f))
			given[{f == 5 ? 21u : f == 6 ? 22u : f == 7 ? 17u : pm.stat[k], f == 22 ? static_cast<std::uint32_t>(e.param) : f == 21 ? pm.val[k] : 0u}].push_back(e.min);
	}
	const auto value = [](const D2RL::Items::ItemStatValue& s) { return static_cast<long>(Shifted(static_cast<std::uint16_t>(s.statId)) ? s.value >> 8 : s.value); };
	std::map<Key, std::size_t> best;                       // the entry that fits
	std::map<Key, int> count;
	for (std::size_t i = 0; i < stats.size(); ++i) {
		const Key key {stats[i].statId, stats[i].layer};
		++count[key];
		const auto range = can.find(key);
		if (range == can.end() || value(stats[i]) < range->second.first || value(stats[i]) > range->second.second) continue;
		const auto at = best.find(key);
		if (at == best.end() || std::labs(value(stats[i])) < std::labs(value(stats[at->second]))) best[key] = i;
	}
	for (auto& [key, bonus] : given) {
		if (count[key] < 2 || !can.contains(key)) continue;
		std::vector<std::size_t> left;
		for (std::size_t i = 0; i < stats.size(); ++i) {
			if (Key {stats[i].statId, stats[i].layer} != key) continue;
			if (const auto at = std::find(bonus.begin(), bonus.end(), value(stats[i])); at != bonus.end()) bonus.erase(at);
			else left.push_back(i);
		}
		if (left.size() == 1) best[key] = left.front();
	}
	for (const auto& [key, at] : best) if (const auto& range = can[key]; count[key] > 1 && range.first != range.second) both.push_back({range.first, range.second, value(stats[at])});
	std::vector<D2RL::Items::ItemStatValue> out;
	for (std::size_t i = 0; i < stats.size(); ++i) {
		const Key  key {stats[i].statId, stats[i].layer};
		const bool strange = !followed || std::find(odd.begin(), odd.end(), key.first) != odd.end();
		if (!strange && !can.contains(key) && (key.first == StatDefense || key.first == StatDefensePercent)) continue;   // only the set gives it
		if (const auto at = best.find(key); !strange && count[key] > 1 && at != best.end() && at->second != i) continue;
		out.push_back(stats[i]);
	}
	return out;
}
// own = OwnStats. The base value of an item's defense is that of the plain item, without any bonus
auto OwnDefense(const D2RL::PluginContext* context, D2RL::UnitHandle unit, const std::vector<D2RL::Items::ItemStatValue>& own) -> std::int32_t {
	std::int32_t defense = 0;
	if (std::any_of(own.begin(), own.end(), [](const auto& e) { return e.statId == StatDefensePercent; })) return 0;
	if (StatSvc == nullptr || StatSvc->readStat(context, unit, StatDefense, 0, D2RL::Stats::ValueKind::Base, &defense) != D2RL::Stats::Result::Success || defense <= 0) return 0;
	for (const auto& e : own) if (e.statId == StatDefense && e.layer == 0) defense += e.value;
	return defense;
}
// the "Perfect" line, the frames and skperfect. b = BuildPreview of the item; sure = false: the item's own numbers could not be read, only the tooltip counts
auto JudgeItem(const D2RL::PluginContext* context, D2RL::ItemHandle item, Built& b, bool& sure, std::string* log = nullptr) -> Verdict {
	sure = true;
	D2RL::Items::ItemInfo info {};
	info.structSize = D2RL::Items::ItemInfoSize;
	D2RL::Items::ItemDetails det {};
	det.structSize = sizeof(det);
	std::vector<D2RL::Items::ItemStatValue> stats(256);
	const auto table = [&] { return info.quality == D2RL::Items::Quality::Unique || info.quality == D2RL::Items::Quality::Set; };
	if (ItemSvc->getItemInfo(context, item, &info) == D2RL::Items::Result::Success && (!table() || RwState.load() == 2)
		&& ItemSvc->getItemDetails(context, item, &det, stats.data(), static_cast<std::uint32_t>(stats.size())) == D2RL::Items::Result::Success) {
		stats.resize((std::min)(static_cast<std::size_t>(det.statCount), stats.size()));
		if (log != nullptr && info.quality == D2RL::Items::Quality::Set) {
			*log += "stats as stat/layer value (flags of its list):";
			char one[64];
			for (const auto& e : stats) { std::snprintf(one, sizeof(one), " %u/%u %d (0x%x)", e.statId, e.layer, e.value, e.listFlags); *log += one; }
			*log += "\n";
		}
		if (!b.mine.empty()) {
			OwnRolls own;
			const auto rolled = OwnStats(info, stats, own.both);
			own.text = b.mine;
			own.plain.text = b.plain;
			for (const auto& e : rolled) if (e.layer == 0) own.stats[e.statId] += e.value;
			own.plain.defense = OwnDefense(context, info.unit, rolled);
			b.info += " own defense " + std::to_string(own.plain.defense);
			return Judge(b.text, b.real, b.stats, nullptr, &own, log);
		}
	}
	sure = RwState.load() == 3;                                    // no tables in this game version: it does not get better
	return Judge(b.text, b.real, b.stats, nullptr, nullptr, log);
}
// Which numbers are the item's own is only known with the tables. Mostly they are here at once; else a moment, once.
auto WaitForTables(const D2RL::PluginContext* context) -> bool {
	static std::uint64_t since = 0;
	const auto done = [] { const int state = RwState.load(); return state == 2 || state == 3; };
	if (Tables == nullptr || done()) return false;
	RequestRwTables(context);
	if (done()) return false;
	const std::uint64_t now = NowMs();
	if (since == 0) since = now;
	return now - since < 3000;
}

// ---- verdict cache ------------------------------------------------------------------------------------------------
std::mutex CacheLock;
// An answer is for one game: the runtime ids start again in the next one, and then another item has that id. The seeds stand side by side, never mixed:
// two equal ones would leave nothing but the runtime id. An item judged while unidentified is judged again once identified.
using ItemKey = std::array<std::uint32_t, 6>;   // runtime id, item seed, generation seed, code, row, identified
std::map<ItemKey, bool> Cache;
std::uint64_t           CacheGame = 0;
// A look that failed is no answer: it is asked again, at most 5 of them in 100 ms, each one after half a second, then 1, then every 2.
struct Miss { int tries = 0; std::uint64_t next = 0; };
std::map<ItemKey, Miss> Misses;

// With an item in the hand the loader does not tell what other items are like (seen in the game): nobody is judged then
auto HandFull(const D2RL::PluginContext* context) -> bool {
	static std::uint64_t at = 0;                                   // UI thread only
	static bool          full = false;
	const std::uint64_t  now = NowMs();
	if (InvSvc == nullptr || (at != 0 && now - at < 30)) return InvSvc != nullptr && full;
	at = now;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle   held   = D2RL::InvalidItemHandle;
	full = InvSvc->getLocalPlayer(context, &player) == D2RL::Inventory::Result::Success && InvSvc->getCursorItem(context, player, &held) == D2RL::Inventory::Result::Success;
	return full;
}
auto TooSoon(const ItemKey& key) -> bool {                         // CacheLock is held
	const auto at = Misses.find(key);
	if (at == Misses.end()) return false;
	static std::uint64_t since = 0;
	static int           looks = 0;
	const std::uint64_t  now = NowMs();
	if (now < at->second.next) return true;
	if (now - since >= 100) { since = now; looks = 0; }
	return ++looks > 5;
}

// -1 = not decided yet (not asked to, tables loading, an item in the hand, the look failed), 0 = no, 1 = perfect. UI thread.
auto Decide(const D2RL::PluginContext* context, D2RL::ItemHandle item, bool mayCompute) -> int {
	D2RL::Items::ItemInfo info {};
	info.structSize = D2RL::Items::ItemInfoSize;
	if (ItemSvc == nullptr || ItemSvc->getItemInfo(context, item, &info) != D2RL::Items::Result::Success) return 0;
	bool runeword = false;
	std::int32_t rwRow = -1;
	{
		D2RL::Items::ItemDetails d {};
		d.structSize = sizeof(d);
		if (ItemSvc->getItemDetails(context, item, &d, nullptr, 0) == D2RL::Items::Result::Success) {
			runeword = (d.flags & D2RL::Items::ItemDetailRuneword) != 0;
			rwRow    = d.runewordRecordId;
		}
	}
	using Q = D2RL::Items::Quality;
	const bool main    = runeword || info.quality == Q::Unique || info.quality == Q::Set;
	const bool affixed = info.quality == Q::Magic || info.quality == Q::Rare || info.quality == Q::Crafted;
	if (!main && !(AffixItems && affixed)) return 0;
	const std::int32_t row = runeword ? rwRow : main ? info.qualityRecordId : 0;
	const ItemKey key {info.runtimeId, info.itemSeed, info.generationSeed, info.code, static_cast<std::uint32_t>(row), info.stateFlags & D2RL::Items::ItemStateIdentified};
	std::uint64_t game = 0;
	(void)GameNumber(game);   // 0 = none, then nothing is kept
	{
		std::lock_guard<std::mutex> g(CacheLock);
		if (game != CacheGame) {
			Cache.clear();
			Misses.clear();
			CacheGame = game;
		}
		if (auto it = Cache.find(key); it != Cache.end()) return it->second ? 1 : 0;
	}
	if (!mayCompute || (!runeword && HandFull(context))) return -1;
	{
		std::lock_guard<std::mutex> g(CacheLock);
		if (TooSoon(key)) return -1;
	}
	bool perfect = false;
	if (runeword) {
		const RwVerdict rv = JudgeRuneword(context, item, rwRow, false);
		if (!rv.ready) return -1;
		perfect = rv.perfect;
	} else {
		if (main && WaitForTables(context)) return -1;
		Built b = BuildPreview(context, item);
		bool  sure = false;
		perfect = b.ok && JudgeItem(context, item, b, sure).perfect;
		std::lock_guard<std::mutex> g(CacheLock);
		if (!b.ok || !sure) {
			if (Misses.size() > 4000) Misses.clear();
			Miss& miss = Misses[key];
			miss.next = NowMs() + (miss.tries == 0 ? 500 : miss.tries == 1 ? 1000 : 2000);
			if (++miss.tries < 5 || !b.ok) return -1;              // the tooltip alone is better than nothing, but not at once
		}
		Misses.erase(key);
	}
	std::lock_guard<std::mutex> g(CacheLock);
	if (Cache.size() > 4000) Cache.clear();
	if (game != 0 && game == CacheGame) Cache[key] = perfect;
	return perfect ? 1 : 0;
}

// ---- drops on the ground ----------------------------------------------------------------------------------------------
// Each drop goes this way once: Ask (UI thread) -> read on the host (game thread) -> Judge (UI thread, one item at a time, a few ms apart, so a
// pile of uniques costs no frame) -> Known. The host lists its ground items itself: the handle of the UI thread was not good for its copy (seen in the
// game). Our own copy is read when there is no host here (a guest) or the host could not read the item, and only once it is identified.
enum class Step : std::uint8_t { Ask, Own, Judge };
struct OpenDrop {
	D2RL::ItemHandle      item = D2RL::InvalidItemHandle;
	Step                  step = Step::Ask;
	int                   tries = 0;
	bool                  runeword = false;
	D2RL::Items::ItemInfo info {};
	std::vector<D2RL::Items::ItemStatValue> stats;
	std::int32_t          defense = 0;
	const char*           failed = "";   // the last read that did not work, and its result
	int                   result = 0;
};
struct KnownDrop { bool perfect = false; int ranged = 0, best = 0; std::uint32_t code = 0; const char* how = ""; int result = 0; std::string note {}; };   // result: of the call that failed
constexpr std::uint32_t JudgePauseMs = 20;
constexpr int MostTries = 5;
std::mutex DropLock;
std::unordered_map<std::uint32_t, OpenDrop>  DropsOpen;    // by runtime id
std::unordered_map<std::uint64_t, KnownDrop> DropsKnown;   // by DropKey
std::uint64_t DropGame = 0, DropAskAt = 0, DropJudgeAt = 0;   // 0 = nothing is on its way

// identified or not makes two keys: as a guest there is no answer before, but one after
auto DropKey(std::uint32_t id, bool identified) -> std::uint64_t { return static_cast<std::uint64_t>(id) << 1 | (identified ? 1u : 0u); }
void DropIsKnown(std::uint32_t id, const KnownDrop& k) {   // DropLock is held
	DropsKnown[DropKey(id, false)] = DropsKnown[DropKey(id, true)] = k;
	DropsOpen.erase(id);
}
// one read of an item where it is known: the host's copy on the game thread, our own copy on the UI thread. info comes from the same thread
auto ReadDrop(const D2RL::PluginContext* context, const D2RL::Items::ItemInfo& info, OpenDrop& d) -> bool {
	d.item = info.handle;
	d.info = info;
	D2RL::Items::ItemDetails det {};
	det.structSize = sizeof(det);
	d.stats.assign(256, {});
	if (const auto r = ItemSvc->getItemDetails(context, d.item, &det, d.stats.data(), static_cast<std::uint32_t>(d.stats.size())); r != D2RL::Items::Result::Success) {
		d.failed = "its stats are not readable";
		d.result = static_cast<int>(r);
		return false;
	}
	d.stats.resize((std::min)(static_cast<std::size_t>(det.statCount), d.stats.size()));
	// with "Enhanced Defense" the plain item's defense is no roll any more, and the number we could read is not the one of the tooltip
	const bool percent = std::any_of(d.stats.begin(), d.stats.end(), [](const auto& e) { return e.statId == StatDefensePercent; });
	d.defense = 0;
	if (percent || StatSvc == nullptr || StatSvc->readStat(context, d.info.unit, StatDefense, 0, D2RL::Stats::ValueKind::Effective, &d.defense) != D2RL::Stats::Result::Success) d.defense = 0;
	d.step = Step::Judge;
	return true;
}
void __cdecl JudgeDrops(const D2RL::PluginContext* context, void*) noexcept;
// One judge at a time. WantJudge says if this caller has to send it (DropLock held); SendJudge does it. DropLock is never held during a call of the
// loader or the game: the game thread and the UI thread both take it.
auto WantJudge(std::uint64_t now) -> bool {
	const bool some = std::any_of(DropsOpen.begin(), DropsOpen.end(), [](const auto& e) { return e.second.step == Step::Judge; });
	if (!some || (DropJudgeAt != 0 && now - DropJudgeAt < 2000)) return false;
	DropJudgeAt = now;
	return true;
}
void SendJudge(const D2RL::PluginContext* context, std::uint32_t delay) {
	const bool later = delay != 0 && D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRunOnUiThreadAfterFieldEnd);
	const auto r = later ? Threads->runOnUiThreadAfter(context, delay, JudgeDrops, nullptr) : Threads->runOnUiThread(context, JudgeDrops, nullptr);
	if (r == D2RL::Threads::Result::Success) return;
	const std::lock_guard<std::mutex> hold(DropLock);
	DropJudgeAt = 0;   // the next look at a drop tries again
}
// what was read goes back into the list, if it still waits there
void StoreRead(std::uint32_t id, OpenDrop&& d, bool ok) {   // DropLock is held
	const auto at = DropsOpen.find(id);
	if (at == DropsOpen.end() || at->second.step == Step::Judge) return;
	if (ok) {
		at->second = std::move(d);
		return;
	}
	at->second.failed = d.failed;
	at->second.result = d.result;
	if (at->second.step == Step::Ask && ++at->second.tries >= MostTries) at->second.step = Step::Own;   // the next look at the drop tries our own copy
}
struct HostList { std::unordered_map<std::uint32_t, D2RL::Items::ItemInfo> items; };
auto __cdecl OnHostItem(const D2RL::PluginContext*, const D2RL::Items::ItemInfo* item, void* data) noexcept -> D2RL::Inventory::IterationAction {
	try {
		static_cast<HostList*>(data)->items[item->runtimeId] = *item;   // unit ids are the same on both sides, handles are not
	} catch (...) {
		return D2RL::Inventory::IterationAction::Stop;
	}
	return D2RL::Inventory::IterationAction::Continue;
}
void __cdecl ReadDropsOnHost(const D2RL::PluginContext* context, void*) noexcept {
	try {
		std::vector<std::pair<std::uint32_t, OpenDrop>> list;
		std::uint64_t game = 0;
		{
			const std::lock_guard<std::mutex> hold(DropLock);
			DropAskAt = 0;
			game = DropGame;
			for (const auto& [id, d] : DropsOpen) if (d.step == Step::Ask) list.emplace_back(id, d);
		}
		HostList here;
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		int result = InvSvc != nullptr ? static_cast<int>(InvSvc->getLocalPlayer(context, &player)) : -1;
		if (result == 0) result = static_cast<int>(InvSvc->forEachGroundItem(context, player, nullptr, OnHostItem, &here));
		std::vector<bool> ok;
		for (auto& [id, d] : list) {
			const auto at = here.items.find(id);
			if (at == here.items.end()) {
				d.failed = result != 0 ? "the host gives no list" : "not in the list of the host";
				d.result = result;
			}
			ok.push_back(at != here.items.end() && ReadDrop(context, at->second, d));
		}
		bool send = false;
		{
			const std::lock_guard<std::mutex> hold(DropLock);
			if (game != DropGame) return;
			for (std::size_t n = 0; n < list.size(); ++n) StoreRead(list[n].first, std::move(list[n].second), ok[n]);
			send = WantJudge(NowMs());
		}
		if (send) SendJudge(context, 0);
	} catch (...) {
	}
}
// The host's numbers into the preview. The loader refuses a level above 99 (the host's own number may be higher, the client gets 99 at most) and more; the
// ranges of a unique or set item need nothing but its row. So: everything, then without the state and the sockets, then only the ranges.
// note says for skperfect what happened - numbers only, never a name, a line or a value of an item that may not be identified yet.
auto PreviewDrop(const D2RL::PluginContext* context, D2RL::Items::ItemInfo info, const std::vector<D2RL::Items::ItemStatValue>& stats, std::string& plain, std::string& note) -> Built {
	const auto add = [&](const char* what, const Built& b) {
		char line[120];
		std::snprintf(line, sizeof(line), "%s %d/%d, %zu + %zu characters; ", what, b.ranges, b.values, b.text.size(), b.real.size());
		note += line;
	};
	char head[120];
	std::snprintf(head, sizeof(head), "level %u, state 0x%x, sockets %u, row %s, %zu stats; ", info.itemLevel, info.stateFlags, info.socketCount, info.qualityRecordId >= 0 ? "known" : "NOT known", stats.size());
	note += head;
	info.itemLevel   = std::clamp<std::uint32_t>(info.itemLevel, 1, 99);
	info.socketCount = (std::min)(info.socketCount, 6u);
	info.stateFlags  = (info.stateFlags & D2RL::Items::AllItemStates) | D2RL::Items::ItemStateIdentified;
	Built b = PreviewOf(context, info, stats, D2RL::InvalidItemHandle, &plain);
	add("full", b);
	if (b.ok) return b;
	info.stateFlags  = D2RL::Items::ItemStateIdentified;
	info.socketCount = 0;
	b = PreviewOf(context, info, stats, D2RL::InvalidItemHandle, &plain);
	add("no state", b);
	if (b.ok) return b;
	// which stats does it refuse? Only the first time in a game, the numbers of the stats only in the log file
	static std::uint64_t asked = 0;
	std::uint64_t game = 0;
	if (GameNumber(game) && asked != game) {
		asked = game;
		std::string refused;
		int count = 0;
		for (std::size_t i = 0; i < stats.size() && i < 24; ++i)
			if (!PreviewOf(context, info, {stats[i]}, D2RL::InvalidItemHandle).ok) {
				++count;
				refused += " " + std::to_string(stats[i].statId) + (stats[i].layer != 0 ? "/" + std::to_string(stats[i].layer) : "");
			}
		note += "refused alone: " + std::to_string(count) + " stats; ";
		if (count != 0) context->LogInfo(("Perfect drops: the preview refuses the stats" + refused).c_str());
	}
	b = PreviewOf(context, info, {}, D2RL::InvalidItemHandle, &plain);
	add("ranges only", b);
	b.ok = false;   // the text of the ranges is right, the values are only examples
	return b;
}
// the line of the defense in the text with ranges, for the way by table: -1 = none or it can not roll, 0 = not the best, 1 = the best
auto DefenseRoll(const std::string& ranges, const PlainItem& plain) -> int {
	const auto base = SplitLines(plain.text);
	for (const auto& line : SplitLines(ranges)) {
		Template t;
		std::vector<long> any;
		if (!ParseTemplate(line, t) || t.ranges.size() != 1 || !t.pieces.back().empty() || t.ranges[0].first == t.ranges[0].second
			|| plain.defense < t.ranges[0].first || plain.defense > t.ranges[0].second) continue;
		if (std::any_of(base.begin(), base.end(), [&](const std::string& b) { return MatchLine(b, t, any); })) return plain.defense >= t.ranges[0].second ? 1 : 0;
	}
	return -1;
}

void __cdecl JudgeDrops(const D2RL::PluginContext* context, void*) noexcept {
	try {
		std::uint32_t id = 0;
		OpenDrop d;
		std::uint64_t game = 0;
		{
			const std::lock_guard<std::mutex> hold(DropLock);
			DropJudgeAt = 0;
			const auto at = std::find_if(DropsOpen.begin(), DropsOpen.end(), [](const auto& e) { return e.second.step == Step::Judge; });
			if (at == DropsOpen.end()) return;
			id = at->first;
			d = at->second;
			game = DropGame;
		}
		KnownDrop k {.code = d.info.code, .how = "judged"};
		bool ready = true;
		if (d.runeword) {   // only made by players, always identified: our own copy has everything
			D2RL::Items::ItemDetails det {};
			det.structSize = sizeof(det);
			if (ItemSvc->getItemDetails(context, d.item, &det, nullptr, 0) == D2RL::Items::Result::Success && (det.flags & D2RL::Items::ItemDetailRuneword) != 0) {
				const RwVerdict v = JudgeRuneword(context, d.item, det.runewordRecordId, false);
				ready = v.ready || d.tries >= 100 || RwState.load() == 3;   // the tables may still be loading
				k = {v.ready && v.perfect, v.ranged, v.best, d.info.code, "runeword"};
			} else {
				ready = d.tries >= MostTries;
				k.how = "not readable";
			}
		} else {
			PlainItem plain;
			plain.defense = d.defense;
			std::string note;
			const bool  byRow  = d.info.quality == D2RL::Items::Quality::Unique || d.info.quality == D2RL::Items::Quality::Set;
			const int   tables = RwState.load();
			if (byRow && tables != 2) RequestRwTables(context);
			if (byRow && tables != 2 && tables != 3 && d.tries < 100) ready = false;   // still loading: look again in a moment
			else {
				const Built b = PreviewDrop(context, d.info, d.stats, plain.text, note);
				const TableVerdict t = JudgeByTable(d.info, d.stats);
				const int defense = d.defense > 0 && !b.text.empty() ? DefenseRoll(b.text, plain) : -1;
				if (b.ok) {   // the same way as the "Perfect" line of the tooltip
					// a stat that is also in the set's bonus: the same number as in the tooltip later
					OwnRolls own {{}, b.stats, {plain.text, 0}, {}};
					(void)OwnStats(d.info, d.stats, own.both);
					const Verdict v = Judge(b.text, b.real, b.stats, &plain, own.both.empty() ? nullptr : &own);
					k = {v.perfect, v.ranged, v.best, d.info.code, "judged"};
				} else if (t.ready) {
					const int ranged = t.ranged + (defense >= 0 ? 1 : 0), best = t.best + (defense == 1 ? 1 : 0);
					k = {t.unknown == 0 && ranged > 0 && best == ranged && !(d.defense > 0 && b.text.empty()), ranged, best, d.info.code, "judged by table"};
				} else k.how = "no preview, no table";
				char line[120];
				std::snprintf(line, sizeof(line), "table: %s, %d of %d, %d unknown, defense %d", t.ready ? "row read" : "no row", t.best, t.ranged, t.unknown, defense);
				k.note = note + line;
			}
		}
		bool send = false;
		{
			const std::lock_guard<std::mutex> hold(DropLock);
			const auto at = DropsOpen.find(id);
			if (game == DropGame && at != DropsOpen.end()) {
				if (ready) DropIsKnown(id, k);
				else ++at->second.tries;
			}
			send = WantJudge(NowMs());
		}
		if (send) SendJudge(context, ready ? JudgePauseMs : 200);
	} catch (...) {
	}
}

// last hovered item + its verdict (tooltip effect, skperfect)
std::mutex       TipLock;
D2RL::ItemHandle TipItem = D2RL::InvalidItemHandle;
bool             TipPerfect = false;

void __cdecl OnTooltip(const D2RL::PluginContext* context, D2RL::SharedEvents::ItemTooltipEvent* event, void*) noexcept {
	if (event == nullptr) return;
	ReadSettings();
	TooltipTick.store(NowMs());
	const int state = On ? Decide(context, event->item, true) : 0;
	{
		std::lock_guard<std::mutex> g(TipLock);
		TipItem = event->item;
		TipPerfect = state == 1;
	}
	if (state != 1 || event->text == nullptr) return;
	const std::string line = PerfectLine();
	if (line.empty() || line.size() >= event->capacity) return;
	std::memcpy(event->text, line.c_str(), line.size() + 1);
	event->length = static_cast<std::uint32_t>(line.size());
}

// ---- console ----------------------------------------------------------------------------------------------------------
void LogLines(const D2RL::PluginContext* context, const std::string& text, const char* prefix) {
	std::size_t s = 0;
	while (s < text.size()) {
		std::size_t e = text.find('\n', s);
		if (e == std::string::npos) e = text.size();
		if (e > s) context->LogInfo((prefix + text.substr(s, e - s)).c_str());
		s = e + 1;
	}
}

void __cdecl LogLast(const D2RL::PluginContext* context, void*) noexcept {
	D2RL::ItemHandle item;
	{ std::lock_guard<std::mutex> g(TipLock); item = TipItem; }
	context->LogInfo(("skperfect: tooltip box " + TipBoxStatus()).c_str());
	{   // no names, no stats: they may be not identified yet
		std::unordered_map<std::uint64_t, KnownDrop> known;
		std::size_t open = 0;
		{
			const std::lock_guard<std::mutex> hold(DropLock);
			known = DropsKnown;
			open = DropsOpen.size();
		}
		char drop[200];
		std::snprintf(drop, sizeof(drop), "skperfect: %zu answers for drops on the ground, %zu open", known.size(), open);
		context->LogInfo(drop);
		context->WriteConsoleMessage(drop);
		for (const auto& [key, k] : known) {
			if ((key & 1) == 0 && known.contains(key | 1)) continue;   // most answers are there twice
			std::snprintf(drop, sizeof(drop), "skperfect: drop %u %.4s: %s (%s, result %d, %d with a range, %d at best)", static_cast<unsigned>(key >> 1), reinterpret_cast<const char*>(&k.code),
				k.perfect ? "PERFECT" : "not perfect", k.how, k.result, k.ranged, k.best);
			context->LogInfo(drop);
			context->WriteConsoleMessage(drop);
			if (!k.note.empty()) context->LogInfo(("skperfect:   " + k.note).c_str());
		}
		std::string tables;
		{
			const std::lock_guard<std::mutex> g(RwLock);
			tables = RwInfo;
		}
		context->LogInfo(("skperfect: tables: " + tables).c_str());
	}
	if (item == D2RL::InvalidItemHandle) { context->LogInfo("skperfect: hover an item first."); return; }
	char line[220];
	D2RL::Items::ItemDetails d {};
	d.structSize = sizeof(d);
	if (ItemSvc->getItemDetails(context, item, &d, nullptr, 0) == D2RL::Items::Result::Success && (d.flags & D2RL::Items::ItemDetailRuneword) != 0) {
		const RwVerdict rv = JudgeRuneword(context, item, d.runewordRecordId, true);
		if (!rv.ready) { context->LogInfo(("skperfect: runeword row " + std::to_string(d.runewordRecordId) + " - " + rv.why + " (run skperfect again)").c_str()); return; }
		context->LogInfo(("skperfect: runeword row " + std::to_string(d.runewordRecordId) + " - " + RwInfo).c_str());
		std::snprintf(line, sizeof(line), "skperfect: %s - %d ranged properties, %d at best%s%s", rv.perfect ? "PERFECT" : "not perfect", rv.ranged, rv.best,
			rv.why.empty() ? "" : "; ", rv.why.c_str());
		context->LogInfo(line);
		LogLines(context, rv.log, "");
		return;
	}
	Built b = BuildPreview(context, item);
	bool sure = false;
	std::string how;
	const Verdict v = b.ok ? JudgeItem(context, item, b, sure, &how) : Verdict {};
	if (!sure) context->LogInfo("skperfect: the item's own numbers could not be read, it is asked again");
	if (HandFull(context)) context->LogInfo("skperfect: an item is in the hand, nothing is judged for the marks");
	context->LogInfo(("skperfect: " + b.info).c_str());
	if (!b.ok) return;
	std::snprintf(line, sizeof(line), "skperfect: %s - %d ranged lines, %d at best%s%s", v.perfect ? "PERFECT" : "not perfect", v.ranged, v.best,
		v.why.empty() ? "" : "; ", v.why.c_str());
	context->LogInfo(line);
	LogLines(context, how, "skperfect:   ");
	LogLines(context, Plain(b.text), "  | ");
}

auto SkperfectCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	{ std::lock_guard<std::mutex> g(CacheLock); Cache.clear(); Misses.clear(); }
	return Threads->runOnUiThread(command->plugin, LogLast, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {B("\"Perfect\" line", Sect, "line", "true"),
		C("Colour", Sect, "colour", "190,100,255", false),
		E("Tooltip effect", Sect, "tooltip_effect", "embers",
			{{"embers", "Embers"}, {"orbit", "Orbit"}, {"static", "Static"}, {"off", "Off"}}),
		E("Item effect", Sect, "item_effect", "starlight",
			{{"starlight", "Starlight"}, {"embers", "Embers"}, {"orbit", "Orbit"}, {"static", "Static"}, {"off", "Off"}}),
		B("Equipped items", Sect, "equipped_starlight", "true"),
		N("Effect size", Sect, "fx_scale", "1.0", 0.5f, 2.0f, 0.1f, U::Percent),
		X("The \"Perfect\" line has the nearest colour of the game's text."),
		X("Uniques, sets and runewords with every roll"), X("at its best: inventory, stash, cube."),
		X("Tooltip box method: Wild Healer's Perfect Frame.")};
}

}  // namespace

auto PerfectItemState(const D2RL::PluginContext* context, D2RL::ItemHandle item, bool mayCompute) noexcept -> int {
	ReadSettings();
	return On ? Decide(context, item, mayCompute) : 0;
}

auto PerfectLine() noexcept -> std::string {
	ReadSettings();
	if (!On || !LineOn) return "";
	std::string line = "\xEE\x81\xBE" "8Perfect";   // no stars (the game font has none)
	line[3] = Colour == SkModel::Colour {190, 100, 255} ? ';' : SkModel::GameCode(Colour);   // text of the game: its nearest colour (our purple = its Purple)
	return line;
}

auto PerfectDrop(const D2RL::Items::ItemInfo& item) noexcept -> int {
	using Q = D2RL::Items::Quality;
	if (ItemSvc == nullptr || Ctx == nullptr) return 0;
	ReadSettings();
	const bool fixed    = item.quality == Q::Unique || item.quality == Q::Set;
	const bool affixed  = AffixItems && (item.quality == Q::Magic || item.quality == Q::Rare || item.quality == Q::Crafted);
	const bool runeword = (item.nativeFlags & D2RL::Items::ItemFlagRuneword) != 0;   // asked every time: an item can become one later
	if (!fixed && !affixed && !runeword) return 0;
	const bool identified = (item.stateFlags & D2RL::Items::ItemStateIdentified) != 0;
	std::uint64_t game = 0;
	if (!GameNumber(game)) return 0;
	try {
		std::unique_lock<std::mutex> hold(DropLock);
		if (game != DropGame) {   // the numbers of units start again
			DropGame = game;
			DropsOpen.clear();
			DropsKnown.clear();
			DropAskAt = DropJudgeAt = 0;
		}
		if (const auto at = DropsKnown.find(DropKey(item.runtimeId, identified)); at != DropsKnown.end()) return at->second.perfect ? 1 : 0;
		if (DropsKnown.size() > 20000) DropsKnown.clear();
		OpenDrop& d = DropsOpen[item.runtimeId];
		d.item = item.handle;
		d.info.code = item.code;
		if (runeword && !d.runeword) {
			d.runeword = true;
			d.step = Step::Judge;
		}
		const std::uint64_t now = NowMs();
		const bool ask = d.step == Step::Ask && (DropAskAt == 0 || now - DropAskAt > 2000);   // one question for all that wait; lost when a game ends
		if (ask) DropAskAt = now;
		OpenDrop own = d;
		hold.unlock();
		if (ask) {
			const auto r = Threads->runOnGameThread(Ctx, ReadDropsOnHost, nullptr);
			if (r != D2RL::Threads::Result::Success) {
				hold.lock();
				DropAskAt = 0;
				hold.unlock();
			}
			if (r == D2RL::Threads::Result::Unavailable) {   // a guest. Anything else, a full queue: the next look asks again
				own.step = Step::Own;
				own.failed = "only the host knows it";
			}
		}
		if (own.step == Step::Own) {
			const bool read = identified && ReadDrop(Ctx, item, own);
			hold.lock();
			if (read) StoreRead(item.runtimeId, std::move(own), true);
			else {
				// the answer for a not identified one is not the last word: identified it is looked at again. A guest's is not even kept
				if (identified || own.tries >= MostTries) DropsKnown[DropKey(item.runtimeId, identified)] = {.code = item.code, .how = own.failed, .result = own.result};
				DropsOpen.erase(item.runtimeId);
				return 0;
			}
			hold.unlock();
		}
		hold.lock();
		const bool send = WantJudge(now);
		hold.unlock();
		if (send) SendJudge(Ctx, 0);
	} catch (...) {
	}
	return -1;
}

auto PerfectTooltip(D2RL::ItemHandle& item, bool& perfect) noexcept -> bool {
	if (NowMs() - TooltipTick.load() > 150) return false;
	std::lock_guard<std::mutex> g(TipLock);
	item = TipItem;
	perfect = TipPerfect;
	return true;
}

void PerfectSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Perfect Items",
		.desc = "Best-roll marks",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.note = MarksNote,
	});
}

auto PerfectInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	ReadSettings();
	if (context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServicePreviewTooltipFieldEnd)
		|| !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceDetailsFieldEnd)) {
		ItemSvc = nullptr;
		context->LogInfo("Perfect Items: this D2RLoader lacks item previews/details - off.");
		return false;
	}
	if (context->QueryService(&Events) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceRequiredSize)) {
		Events = nullptr;
		ItemSvc = nullptr;
		context->LogInfo("Perfect Items: no event service - off.");
		return false;
	}
	if (context->QueryService(&InvSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(InvSvc, D2RL::InventoryServiceGroundItemsFieldEnd)) InvSvc = nullptr;
	if (context->QueryService(&Loc) != D2RL::ServiceQueryResult::Success || !D2RL::HasLocalizationServiceField(Loc, D2RL::LocalizationServiceRequiredSize)) Loc = nullptr;
	if (context->QueryService(&StatSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasStatServiceField(StatSvc, D2RL::StatServiceReadStatFieldEnd)) StatSvc = nullptr;
	if (context->QueryService(&Tables) != D2RL::ServiceQueryResult::Success || !D2RL::HasDataTableServiceField(Tables, D2RL::DataTableServiceRequiredSize)) Tables = nullptr;
	const D2RL::SharedEvents::ItemTooltipListener tooltip {
		.structSize = D2RL::SharedEvents::ItemTooltipListenerSize,
		.flags      = 0,
		.priority   = 0,
		.slot       = 0,
		.region     = D2RL::SharedEvents::ItemTooltipRegion::Description,
		.position   = D2RL::SharedEvents::ItemTooltipPosition::Top,
		.anchor     = D2RL::SharedEvents::ItemTooltipAnchor::None,
		.fallback   = D2RL::SharedEvents::ItemTooltipFallback::Omit,
		.callback   = OnTooltip,
		.userData   = nullptr,
	};
	if (const auto r = Events->registerItemTooltipListener(context, &tooltip, &TipHandle); r != D2RL::SharedEvents::Result::Success) {
		context->LogInfo(("Perfect Items: tooltip listener refused (" + std::to_string(static_cast<unsigned>(r)) + ") - off.").c_str());
		ItemSvc = nullptr;
		return false;
	}
	if (!context->RegisterConsoleCommand("skperfect", SkperfectCommand, "Skorbis: why the last hovered item is (not) perfect; tooltip box state."))
		context->LogInfo("Perfect Items: console command skperfect could not be registered.");
	context->LogInfo("Perfect Items on (console skperfect).");
	return true;
}

void PerfectUnload() noexcept {
	if (Events != nullptr && Ctx != nullptr && TipHandle != D2RL::SharedEvents::InvalidHandle) {
		(void)Events->unregisterItemTooltipListener(Ctx, TipHandle);
		TipHandle = D2RL::SharedEvents::InvalidHandle;
	}
}
