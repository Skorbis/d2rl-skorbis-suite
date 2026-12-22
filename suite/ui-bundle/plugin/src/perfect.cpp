// Skorbis UI Bundle - module "Perfect Items" ([perfect] enabled): judging + the "Perfect" tooltip line.
//
// An item is perfect when every ranged roll is at its best end. Only uniques, sets and runewords (Skorbis 2026-11-28;
// toml-only [perfect] affix_items = true also judges magic / rare / crafted, untested).
// - Uniques / sets (and affix items): a throw-away preview of the same item (ItemService getItemPreviewTooltip with
//   ItemPreviewShowStatRanges = the Ctrl text) gives the ranges "(a-b)"; each ranged preview line must match a line of the real
//   tooltip with the best end (largest magnitude). Merc gear has no real tooltip for us (OwnerMismatch): the same preview
//   without ranges stands in for it.
// - Runewords: the preview cannot build them, so the ranges come from the compiled Runes + Properties rows (offsets found
//   from known rows on the game thread) and are compared with the item's own stat list.
// - The line: an SDK tooltip addition (registerItemTooltipListener, description top) "Perfect" in purple, crafted orange or
//   light blue ([perfect] colour = purple | orange | blue, also the colour of the effects).
// The effects (grid items, tooltip frame) are perfect_fx.cpp. Console "skperfect" explains the last hovered item.

#include "bundle.h"
#include "settings_model.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/item.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

std::atomic<std::uint64_t> SkorbisTooltipTick {0};

namespace {

const char* const Sect = "perfect";

const D2RL::ItemService*      ItemSvc = nullptr;
const D2RL::DataTableService* Tables  = nullptr;
D2RL::SharedEvents::ListenerHandle TipHandle = D2RL::SharedEvents::InvalidHandle;
const D2RL::PluginContext*    Ctx = nullptr;

bool          On = true, LineOn = true, AffixItems = false;
SkorbisColour Colour = ColourPurple;
int           SuffixRows = 785;   // MagicSuffix row count: combined affix id -> prefix / suffix row
std::uint32_t CfgGen = 0xFFFFFFFF;
void ReadSettings() {
	if (CfgGen == SkorbisCfgGeneration()) return;
	CfgGen = SkorbisCfgGeneration();
	On = SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn();
	LineOn = SkorbisCfgBool(Sect, "line", true);
	AffixItems = SkorbisCfgBool(Sect, "affix_items", false);
	Colour = SkorbisCfgColour(Sect, "colour", ColourPurple);
	SuffixRows = static_cast<int>(SkorbisCfgFloat(Sect, "suffix_rows", 785.0f));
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

// Match a real tooltip line against a template; the numbers where the ranges were go to vals.
auto MatchLine(const std::string& line, const Template& t, std::vector<long>& vals) -> bool {
	vals.clear();
	std::size_t pos = 0;
	for (std::size_t k = 0; k < t.pieces.size(); ++k) {
		const std::string& piece = t.pieces[k];
		if (line.compare(pos, piece.size(), piece) != 0) return false;
		pos += piece.size();
		if (k == t.ranges.size()) break;
		const std::size_t b = pos;
		while (pos < line.size() && std::isdigit(static_cast<unsigned char>(line[pos]))) ++pos;
		if (pos == b) return false;
		vals.push_back(std::strtol(line.substr(b, pos - b).c_str(), nullptr, 10));
	}
	return pos == line.size();
}

struct Verdict { bool perfect = false; int ranged = 0, best = 0; std::string why; };

auto Judge(const std::string& preview, const std::string& real) -> Verdict {
	Verdict v;
	const auto rl = SplitLines(real);
	auto pl = SplitLines(preview);
	// staves / orbs: the preview lists "possible base rolls" (class skills of the base), not this item's rolls. The text runs
	// bottom-up, so those lines come before that header: drop them.
	for (std::size_t i = 0; i < pl.size(); ++i)
		if (SkModel::Lower(pl[i]).find("possible base rolls") != std::string::npos) { pl.erase(pl.begin(), pl.begin() + static_cast<std::ptrdiff_t>(i) + 1); break; }
	for (const auto& line : pl) {
		Template t;
		if (!ParseTemplate(line, t)) continue;
		bool matched = false;
		std::vector<long> vals;
		for (const auto& r : rl) if (MatchLine(r, t, vals)) { matched = true; break; }
		for (std::size_t i = 0; i < t.ranges.size(); ++i) {
			if (t.ranges[i].first == t.ranges[i].second) continue;
			++v.ranged;
			const long best = (std::max)(std::labs(t.ranges[i].first), std::labs(t.ranges[i].second));
			if (matched && std::labs(vals[i]) >= best) ++v.best;
			else if (v.why.empty()) v.why = (matched ? "below best: " : "no matching line: ") + line;
		}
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
std::atomic<int>                   RwState {0};   // 0 not loaded, 1 loading, 2 ready, 3 failed
std::string                        RwInfo = "runeword tables not loaded";

template <typename T> auto Rd(const void* base, std::size_t off) -> T {
	T v {};
	std::memcpy(&v, static_cast<const unsigned char*>(base) + off, sizeof(T));
	return v;
}

void __cdecl LoadRwTables(const D2RL::PluginContext* context, void*) noexcept {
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
		std::lock_guard<std::mutex> g(RwLock);
		RwRows = std::move(rows);
		Props  = std::move(pm);
		RwInfo = info + "ready";
		RwState = 2;
		return;
	}
	std::lock_guard<std::mutex> g(RwLock);
	RwInfo = info + "no bank answered - runewords off";
	RwState = 3;
}

void RequestRwTables(const D2RL::PluginContext* context) {
	if (Tables == nullptr) return;
	int expected = 0;
	if (!RwState.compare_exchange_strong(expected, 1)) return;
	if (threads->runOnGameThread(context, LoadRwTables, nullptr) != D2RL::Threads::Result::Success) RwState = 0;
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
	if (RwState.load() != 2) { RequestRwTables(context); v.why = RwInfo; return v; }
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

// ---- preview (uniques, sets, affix items) ---------------------------------------------------------------------------
struct Built { bool ok = false; std::string text, real, info; };

auto BuildPreview(const D2RL::PluginContext* context, D2RL::ItemHandle item) -> Built {
	Built b;
	D2RL::Items::ItemInfo info {};
	info.structSize = D2RL::Items::ItemInfoSize;
	if (ItemSvc->getItemInfo(context, item, &info) != D2RL::Items::Result::Success) return b;
	D2RL::Items::ItemDetails det {};
	det.structSize = sizeof(det);
	std::vector<D2RL::Items::ItemStatValue> stats(256);
	if (ItemSvc->getItemDetails(context, item, &det, stats.data(), static_cast<std::uint32_t>(stats.size())) != D2RL::Items::Result::Success) return b;
	// the item's own stat totals by (stat, layer)
	std::map<std::pair<std::uint32_t, std::uint32_t>, std::int32_t> sum;
	for (std::uint32_t i = 0; i < det.statCount && i < stats.size(); ++i) sum[{stats[i].statId, stats[i].layer}] += stats[i].value;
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
	if (r != D2RL::Items::Result::Success) return b;
	out.resize(std::strlen(out.c_str()));
	b.text = out;
	std::string real(16 * 1024, '\0');
	if (ItemSvc->getItemTooltip(context, item, real.data(), static_cast<std::uint32_t>(real.size()), &need) != D2RL::Items::Result::Success) {
		// merc gear (OwnerMismatch): the same preview WITHOUT ranges shows the item's own values
		spec.flags = 0;
		std::fill(real.begin(), real.end(), '\0');
		if (ItemSvc->getItemPreviewTooltip(context, &spec, real.data(), static_cast<std::uint32_t>(real.size()), &need) != D2RL::Items::Result::Success) return b;
		b.info += " real=preview";
	}
	real.resize(std::strlen(real.c_str()));
	b.real = real;
	b.ok = true;
	return b;
}

// ---- verdict cache ------------------------------------------------------------------------------------------------
std::mutex CacheLock;
// key = (runtime id ^ seeds, identified flag): an item judged while unidentified is judged again once identified
std::map<std::pair<std::uint64_t, std::uint32_t>, bool> Cache;

// -1 = not decided yet (tables loading or no budget), 0 = no, 1 = perfect. UI thread.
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
	const auto key = std::make_pair((static_cast<std::uint64_t>(info.runtimeId) << 32) ^ info.itemSeed ^ info.generationSeed,
		info.stateFlags & D2RL::Items::ItemStateIdentified);
	{
		std::lock_guard<std::mutex> g(CacheLock);
		if (auto it = Cache.find(key); it != Cache.end()) return it->second ? 1 : 0;
	}
	if (!mayCompute) return -1;
	bool perfect = false;
	if (runeword) {
		const RwVerdict rv = JudgeRuneword(context, item, rwRow, false);
		if (!rv.ready) return -1;
		perfect = rv.perfect;
	} else {
		const Built b = BuildPreview(context, item);
		perfect = b.ok && Judge(b.text, b.real).perfect;
	}
	std::lock_guard<std::mutex> g(CacheLock);
	if (Cache.size() > 4000) Cache.clear();
	Cache[key] = perfect;
	return perfect ? 1 : 0;
}

// last hovered item + its verdict (tooltip effect, skperfect)
std::mutex       TipLock;
D2RL::ItemHandle TipItem = D2RL::InvalidItemHandle;
bool             TipPerfect = false;

void __cdecl OnTooltip(const D2RL::PluginContext* context, D2RL::SharedEvents::ItemTooltipEvent* event, void*) noexcept {
	if (event == nullptr) return;
	ReadSettings();
	SkorbisTooltipTick.store(SkorbisNowMs());
	const int state = On ? Decide(context, event->item, true) : 0;
	{
		std::lock_guard<std::mutex> g(TipLock);
		TipItem = event->item;
		TipPerfect = state == 1;
	}
	if (!On || !LineOn || state != 1 || event->text == nullptr) return;
	char Line[] = "\xEE\x81\xBE" "8Perfect";   // no stars (the game font has none)
	Line[3] = Colour == ColourOrange ? '8' : Colour == ColourBlue ? 'U' : ';';   // the game's crafted orange, range blue, purple
	if (sizeof(Line) > event->capacity) return;
	std::memcpy(event->text, Line, sizeof(Line));
	event->length = static_cast<std::uint32_t>(sizeof(Line) - 1);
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
	context->LogInfo(("skperfect: " + TipBoxStatus()).c_str());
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
	const Built b = BuildPreview(context, item);
	context->LogInfo(("skperfect: " + b.info).c_str());
	if (!b.ok) return;
	const Verdict v = Judge(b.text, b.real);
	std::snprintf(line, sizeof(line), "skperfect: %s - %d ranged lines, %d at best%s%s", v.perfect ? "PERFECT" : "not perfect", v.ranged, v.best,
		v.why.empty() ? "" : "; ", v.why.c_str());
	context->LogInfo(line);
	LogLines(context, Plain(b.text), "  | ");
}

auto SkperfectCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	{ std::lock_guard<std::mutex> g(CacheLock); Cache.clear(); }
	return threads->runOnUiThread(command->plugin, LogLast, nullptr) == D2RL::Threads::Result::Success
		? D2RL::ConsoleCommandResult::Handled : D2RL::ConsoleCommandResult::Failed;
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {B("\"Perfect\" line", Sect, "line", "true"),
		E("Colour", Sect, "colour", "purple", Colours()),
		E("Tooltip effect", Sect, "tooltip_effect", "embers",
			{{"embers", "Embers"}, {"orbit", "Orbit"}, {"static", "Static"}, {"off", "Off"}}),
		E("Item effect", Sect, "item_effect", "starlight",
			{{"starlight", "Starlight"}, {"embers", "Embers"}, {"orbit", "Orbit"}, {"static", "Static"}, {"off", "Off"}}),
		B("Equipped items", Sect, "equipped_starlight", "false"),
		N("Effect size", Sect, "fx_scale", "1.0", 0.5f, 2.0f, 0.1f, U::Percent),
		X("Uniques, sets and runewords with every roll"), X("at its best: inventory, stash, cube."),
		X("Tooltip box method: Wild Healer's Perfect Frame.")};
}

}  // namespace

auto PerfectItemState(const D2RL::PluginContext* context, D2RL::ItemHandle item, bool mayCompute) noexcept -> int {
	ReadSettings();
	return On ? Decide(context, item, mayCompute) : 0;
}

auto PerfectTooltip(D2RL::ItemHandle& item, bool& perfect) noexcept -> bool {
	if (SkorbisNowMs() - SkorbisTooltipTick.load() > 150) return false;
	std::lock_guard<std::mutex> g(TipLock);
	item = TipItem;
	perfect = TipPerfect;
	return true;
}

auto PerfectInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Perfect Items",
		.desc = "Best-roll marks",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
	});
	ReadSettings();
	if (context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServicePreviewTooltipFieldEnd)
		|| !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceDetailsFieldEnd)) {
		ItemSvc = nullptr;
		context->LogInfo("Perfect Items: this D2RLoader lacks item previews/details - off.");
		return false;
	}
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
	if (const auto r = events->registerItemTooltipListener(context, &tooltip, &TipHandle); r != D2RL::SharedEvents::Result::Success) {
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
	if (events != nullptr && Ctx != nullptr && TipHandle != D2RL::SharedEvents::InvalidHandle) {
		(void)events->unregisterItemTooltipListener(Ctx, TipHandle);
		TipHandle = D2RL::SharedEvents::InvalidHandle;
	}
}
