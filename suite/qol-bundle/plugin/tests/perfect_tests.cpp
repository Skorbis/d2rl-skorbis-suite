// Offline tests of Perfect Items (src/perfect.cpp) with a pretend loader: only what the item rolled by itself counts, never the bonus of a worn set or what is in
// its sockets. The tooltip and the previews say what the real ones say; the preview makes the defense of the plain item up.
//   perfect_tests old     judges by the tooltip alone: must report faults
#include "../src/perfect.cpp"

#include <chrono>
#include <thread>

namespace {

namespace It = D2RL::Items;
int  Checked = 0, Failed = 0;
void Check(bool ok, const std::string& what) { ++Checked; if (!ok) { ++Failed; std::printf("  FAULT: %s\n", what.c_str()); } }

void Sleep(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

constexpr std::uint32_t Str = 0, Fire = 39, Defense = 31, Percent = 16;
struct Row { std::uint32_t stat; int least, most; };
struct World {
	It::Quality       quality = It::Quality::Set;
	std::vector<Row>  rolls;                               // the item's row
	std::map<std::uint32_t, int> own, set, sockets;        // what it rolled, what the set can add, jewels and runes
	bool              worn = true;                         // only then the tooltip and the defense in force have the set's part; its entries are always there
	int               base = 48, least = 43, most = 53;    // the plain item
	bool              previewWorks = true, first = false;  // first: the set's entries come before the own ones
	int               record = 0;                          // the item's row in the table
	bool              example = false;                     // see Preview
	bool              hand = false, handHurts = true;      // an item in the hand: then no other one is told about
	int               socketRange = 0, socketsNow = 0;     // "Socketed (1-2)" in the ranges, "Socketed (2)" in the tooltip
} W;
std::uint32_t Seed = 0;

auto Texts(int from, int to, const std::map<std::uint32_t, int>& have, bool ranges) -> std::string {   // bottom line first, as the game writes them
	std::string out;
	const auto  num = [&](long a, long b) { return ranges && a != b ? "(" + std::to_string(a) + "-" + std::to_string(b) + ")" : std::to_string(b); };
	int low = from, high = to;
	for (const auto& r : W.rolls) {
		const auto at = have.find(r.stat);
		const long a = ranges ? r.least : at != have.end() ? at->second : 0, b = ranges ? r.most : a;
		if (r.stat == Str) out += "+" + num(a, b) + " to Strength\n";
		if (r.stat == Fire) out += "Fire Resist +" + num(a, b) + "%\n";
		if (r.stat == Defense) { out += "+" + num(a, b) + " Defense\n"; }
		if (r.stat == Percent) out += "+" + num(a, b) + "% Enhanced Defense\n";
	}
	const auto flat = [&](bool best) { int f = 0; for (const auto& r : W.rolls) if (r.stat == Defense) f += best ? r.most : r.least; return f; };
	if (ranges) {
		int p1 = 0, p2 = 0;
		for (const auto& r : W.rolls) if (r.stat == Percent) { p1 = r.least; p2 = r.most; }
		if (p2 != 0) low = high = W.most + 1;
		low = low * (100 + p1) / 100 + flat(false); high = high * (100 + p2) / 100 + flat(true);
	} else {
		const auto p = have.find(Percent), f = have.find(Defense);
		low = high = from * (100 + (p != have.end() ? p->second : 0)) / 100 + (f != have.end() ? f->second : 0);
	}
	if (W.socketRange != 0) out += ranges ? "Socketed (1-" + std::to_string(W.socketRange) + ")\n" : "Socketed (" + std::to_string(W.socketsNow) + ")\n";
	return out + "Defense: " + num(low, high) + "\nImmortal King's Forge\n";
}
auto Put(const std::string& text, char* out, std::uint32_t room, std::uint32_t* need) -> It::Result {
	*need = static_cast<std::uint32_t>(text.size() + 1);
	if (out == nullptr || room < *need) return It::Result::BufferTooSmall;
	std::memcpy(out, text.c_str(), text.size() + 1);
	return It::Result::Success;
}
auto __cdecl Info(const D2RL::PluginContext*, D2RL::ItemHandle, It::ItemInfo* info) noexcept -> It::Result {
	info->code = It::MakeItemCode("xhg"); info->quality = W.quality; info->qualityRecordId = W.record; info->itemLevel = 50; info->unit = 5; info->runtimeId = 9; info->generationSeed = Seed;
	info->stateFlags = It::ItemStateIdentified;
	return It::Result::Success;
}
auto __cdecl Details(const D2RL::PluginContext*, D2RL::ItemHandle, It::ItemDetails* d, It::ItemStatValue* stats, std::uint32_t room) noexcept -> It::Result {   // each list's entries by themselves
	std::vector<It::ItemStatValue> all;
	const auto add = [&](const auto& from) { for (const auto& [stat, value] : from) all.push_back({stat, 0, value, &from == &W.set ? 0x2040U : 0x40U}); };
	if (W.first) { add(W.set); add(W.own); } else { add(W.own); add(W.set); }
	d->flags = 0; d->runewordRecordId = -1; d->statCount = static_cast<std::uint32_t>(all.size());
	if (room != 0) std::copy(all.begin(), all.end(), stats);
	return It::Result::Success;
}
auto __cdecl Tooltip(const D2RL::PluginContext*, D2RL::ItemHandle, char* out, std::uint32_t room, std::uint32_t* need) noexcept -> It::Result {
	auto sum = W.own;
	if (W.hand && W.handHurts) return Put("", out, room, need);
	for (const auto* more : {&W.set, &W.sockets}) if (more != &W.set || W.worn) for (const auto& [stat, value] : *more) sum[stat] += value;
	return Put(Texts(W.base, W.base, sum, false), out, room, need);
}
auto __cdecl Preview(const D2RL::PluginContext*, const It::ItemPreviewSpec* spec, char* out, std::uint32_t room, std::uint32_t* need) noexcept -> It::Result {
	if (!W.previewWorks || (W.hand && W.handHurts)) return It::Result::Unavailable;
	// The preview is an item with all the set's stats of its own, not in force. A number of the caller is the total of both, and the own part is what is left.
	std::map<std::uint32_t, int> have;
	for (std::uint32_t i = 0; i < spec->statCount; ++i) have[spec->stats[i].statId] = spec->stats[i].value;
	for (const auto& [stat, value] : W.set) if (const auto at = have.find(stat); at != have.end()) at->second -= value;
	if (W.example) for (const auto& r : W.rolls) if (W.set.contains(r.stat) && r.least != r.most) have[r.stat] = r.least;   // or it leaves the own part as it made it up
	if ((spec->stateFlags & It::ItemStateIdentified) == 0) return Put("Defense: " + std::to_string(45 + have[Defense]) + "\nWar Gauntlets\n", out, room, need);
	return Put((spec->flags & It::ItemPreviewShowStatRanges) != 0 ? Texts(W.least, W.most, have, true) : Texts(45, 45, have, false), out, room, need);
}
auto __cdecl Stat(const D2RL::PluginContext*, D2RL::UnitHandle, std::uint32_t stat, std::uint32_t, D2RL::Stats::ValueKind kind, std::int32_t* value) noexcept -> D2RL::Stats::Result {
	*value = stat != Defense ? 0 : kind == D2RL::Stats::ValueKind::Base ? W.base : W.base + W.own[Defense] + (W.worn ? W.set[Defense] : 0);
	return D2RL::Stats::Result::Success;
}

auto __cdecl Player(const D2RL::PluginContext*, D2RL::PlayerHandle* player) noexcept -> D2RL::Inventory::Result { *player = 1; return D2RL::Inventory::Result::Success; }
auto __cdecl Cursor(const D2RL::PluginContext*, D2RL::PlayerHandle, D2RL::ItemHandle* item) noexcept -> D2RL::Inventory::Result {
	*item = W.hand ? 77 : D2RL::InvalidItemHandle;
	return W.hand ? D2RL::Inventory::Result::Success : D2RL::Inventory::Result::NotFound;
}

bool Old = false;
auto Perfect(bool tables = true, bool same = false) -> bool {   // also through the cache: another seed = another item
	if (!same) ++Seed;
	Props.assign(100, {});
	const auto prop = [](std::uint32_t row, std::uint16_t stat) { Props[row].func[0] = 1; Props[row].stat[0] = stat; };
	prop(0, Defense); prop(5, Percent); prop(7, Str); prop(39, Fire);
	ItemProps row;
	for (const auto& r : W.rolls) row.push_back({r.stat == Defense ? 0U : r.stat == Percent ? 5U : r.stat == Str ? 7U : 39U, 0, r.least, r.most});
	SetRows = UniqueRows = {row};
	RwState = tables && !Old ? 2 : 3;
	return Decide(Ctx, 1, true) == 1;
}
// The compiled tables as the game has them: the places the tables are known by, the rows we ask for
namespace Dt = D2RL::DataTables;
struct Tab {
	std::uint32_t count, size;
	std::vector<unsigned char> bytes;
	Tab(std::uint32_t c, std::uint32_t s) : count(c), size(s), bytes(static_cast<std::size_t>(c) * s) {}
	template <typename T> void Set(std::uint32_t row, std::size_t at, T value) { std::memcpy(bytes.data() + static_cast<std::size_t>(row) * size + at, &value, sizeof(T)); }
	void Prop(std::uint32_t row, std::size_t at, std::uint32_t prop, int least, int most) { Set(row, at, prop); Set(row, at + 4, 0); Set(row, at + 8, least); Set(row, at + 12, most); }
	void None(std::size_t at, int entries) { for (std::uint32_t r = 0; r < count; ++r) for (int n = 0; n < entries; ++n) Set(r, at + static_cast<std::size_t>(n) * 16, UINT32_MAX); }
};
auto TabOf(Dt::TableId id) -> const Tab* {
	static const auto runes = [] { Tab t(181, 232); t.None(0x74, 7); t.Prop(0, 0x74, 35, 30, 30); t.Prop(0, 0x84, 41, 13, 13); return t; }();
	static const auto props = [] {
		Tab t(284, 48);
		const std::uint16_t stat[] = {31, 32, 33, 34, 36, 16, 35, Str};
		for (std::uint32_t r = 0; r < 8; ++r) { t.Set<std::uint16_t>(r, 32, stat[r]); t.Set<std::uint8_t>(r, 24, r == 5 ? 2 : 1); }
		return t;
	}();
	static const auto uniques = [] { Tab t(438, 348); t.None(0x98, 12); for (const auto& k : KnownUniques) t.Prop(k.row, 0x98 + k.entry * 16, k.prop, k.least, k.most); return t; }();
	static const auto sets = [] {
		Tab t(140, 460);
		t.None(0x98, 19);
		for (const auto& k : KnownSets) t.Prop(k.row, 0x98 + k.entry * 16, k.prop, k.least, k.most);
		constexpr std::size_t Bonus = 0x98 + 9 * 16;
		t.Prop(73, 0x98, 0, 65, 65); t.Prop(73, Bonus, 56, 25, 25); t.Prop(73, Bonus + 32, 0, 120, 120); t.Prop(73, Bonus + 64, 66, 10, 10); t.Prop(73, Bonus + 96, 65, 10, 10); t.Prop(73, Bonus + 128, 106, 2, 2);
		t.Prop(74, 0x98, 0, 75, 75); t.Prop(74, Bonus, 59, 25, 25); t.Prop(74, Bonus + 32, 124, 2, 2); t.Prop(74, Bonus + 64, 0, 160, 160); t.Prop(74, Bonus + 96, 95, 1, 1);
		t.Prop(135, 0x98, 7, 10, 20); t.Prop(135, Bonus, 14, 5, 5); t.Prop(135, Bonus + 64, 7, 15, 15);
		return t;
	}();
	return id == Dt::TableId::Runes ? &runes : id == Dt::TableId::Properties ? &props : id == Dt::TableId::UniqueItems ? &uniques : id == Dt::TableId::SetItems ? &sets : nullptr;
}
bool Remote = false, UiTables = true;                       // a guest: no game thread here. UiTables: the UI thread gets an answer
bool OnGame = false;
auto __cdecl Table(const D2RL::PluginContext*, Dt::Bank, Dt::TableId id, Dt::TableView* view) noexcept -> Dt::Result {
	const Tab* t = TabOf(id);
	if (t == nullptr || (!OnGame && !UiTables)) return Dt::Result::Busy;
	view->rows = t->bytes.data(); view->rowCount = t->count; view->rowSize = t->size;
	return Dt::Result::Success;
}
auto __cdecl Run(const D2RL::PluginContext* context, D2RL::Threads::Callback callback, void* data) noexcept -> D2RL::Threads::Result {
	if (Remote) return D2RL::Threads::Result::Unavailable;
	OnGame = true; callback(context, data); OnGame = false;
	return D2RL::Threads::Result::Success;
}
// the answer with the tables as the plugin itself gets them; wait = how long it took in ms
auto Ask(long long* wait = nullptr) -> bool {
	const auto from = std::chrono::steady_clock::now();
	const auto passed = [&] { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count(); };
	++Seed;
	int answer = Decide(Ctx, 1, true);
	while (Cache.empty() && passed() < 12000) { Sleep(20); answer = Decide(Ctx, 1, true); }
	if (wait != nullptr) *wait = passed();
	Cache.clear();
	return answer == 1;
}
void Horazon() {   // Horazon's Countenance: Strength 10 to 20, and the set gives +15: both numbers could be the roll
	Remote = false;
	for (const bool ui : {true, false}) {
		UiTables = ui;
		RwState = 0;
		for (int mine = 10; mine <= 20; ++mine) for (const bool worn : {false, true}) for (const bool first : {false, true}) for (const bool example : {false, true}) {
			W = {};
			W.record = 135;
			W.rolls = {{Str, 10, 20}};
			W.own = {{Str, mine}}; W.set = {{Str, 15}};
			W.worn = worn; W.first = first; W.example = example;
			W.base = W.least = W.most = 50;
			Check(Ask() == (mine == 20), "Horazon's Countenance, Strength " + std::to_string(mine) + (worn ? ", worn" : ", in the bag") + (first ? ", the set's entry first" : ""));
		}
	}
	W = {};
	W.record = 73;
	W.rolls = {{Defense, 65, 65}};
	W.own = {{Defense, 65}}; W.set = {{Defense, 120}};
	Check(!Ask(), "Immortal King's Forge by the real tables, base 48");
	W.base = 53;
	Check(Ask(), "Immortal King's Forge by the real tables, base 53");
}
void Guest() {   // TCP/IP, no own game before: the tables only on the UI thread
	Remote = true; UiTables = true;
	RwState = 0;
	SetRows.clear();
	for (const int base : {53, 48}) for (int item = 0; item < 2; ++item) {
		W = {};
		W.record = 73;
		W.rolls = {{Defense, 65, 65}};
		W.own = {{Defense, 65}}; W.set = {{Defense, 120}};
		W.base = base;
		long long wait = 0;
		const bool answer = Ask(&wait);
		Check(answer == (base == 53), "a guest, worn, base " + std::to_string(base));
		Check(wait < 300, "a guest waits " + std::to_string(wait) + " ms");
	}
	Remote = false;
}
void Gloves() {   // Immortal King's Forge: War Gauntlets 43 to 53, own +65, the whole set +120
	for (const bool first : {false, true}) for (int base = 43; base <= 53; ++base) {
		const std::string name = "base " + std::to_string(base) + (first ? ", the set's stats first" : "");
		W = {};
		W.rolls = {{Defense, 65, 65}};
		W.own = {{Defense, 65}};
		W.base = base; W.first = first;
		W.set = {{Defense, 120}, {Str, 25}};
		W.worn = false;
		Check(Perfect() == (base == 53), name + ", not worn");
		W.worn = true;
		Check(Perfect(true, true) == (base == 53), name + ", put on");
		Check(Perfect() == (base == 53), name + ", worn, tooltip " + std::to_string(base + 185));
		W.worn = false;
		Check(Perfect(true, true) == (base == 53), name + ", taken off");
		W.set = {{Str, 25}};
		W.sockets = {{Defense, 30}};
		Check(Perfect() == (base == 53), name + ", a socket with +30 Defense");
	}
}
void Boots() {   // no Defense of its own, all of it is the set's
	for (const int base : {43, 53}) {
		W = {};
		W.rolls = {{Str, 15, 20}};
		W.own = {{Str, 20}};
		W.base = base; W.set = {{Defense, 160}};
		Check(Perfect() == (base == 53), "only the set gives Defense, base " + std::to_string(base));
	}
}
void Rolls() {   // a roll that a set or a jewel lifts over its best
	for (const auto quality : {It::Quality::Set, It::Quality::Unique}) for (int mine = 15; mine <= 20; ++mine) for (const int more : {0, 5, 30}) for (const bool jewel : {false, true}) for (const bool example : {false, true}) {
		if (!jewel && quality == It::Quality::Unique) continue;
		W = {};
		W.quality = quality;
		W.example = example;
		W.rolls = {{Str, 15, 20}, {Fire, 30, 30}};
		W.own = {{Str, mine}, {Fire, 30}};
		W.base = W.least = W.most = 50;
		if (more != 0) (jewel ? W.sockets : W.set) = {{Str, more}};
		Check(Perfect() == (mine == 20), "Strength " + std::to_string(mine) + " of 15 to 20, +" + std::to_string(more) + (jewel ? " by a jewel" : " by the set"));
	}
}
void Enhanced() {   // with Enhanced Defense the base is always the best one: that line decides
	for (const int percent : {150, 199, 200}) for (const int set : {0, 160}) for (const int jewel : {0, 15}) {
		W = {};
		W.rolls = {{Percent, 150, 200}};
		W.own = {{Percent, percent}};
		W.base = 54;
		if (set != 0) W.set = {{Defense, set}};
		if (jewel != 0) W.sockets = {{Percent, jewel}};
		Check(Perfect() == (percent == 200), "Enhanced Defense " + std::to_string(percent) + " of 150 to 200, the set +" + std::to_string(set) + ", a jewel +" + std::to_string(jewel) + "%");
	}
	W = {};   // a jewel's percent on an item without any
	W.rolls = {{Str, 10, 10}};
	W.own = {{Str, 10}};
	W.sockets = {{Percent, 15}};
	Check(!Perfect(), "a jewel's Enhanced Defense lifts 48 over 53");
	W.base = 53;
	Check(Perfect(), "the same with the best base");
}
void Hand() {   // a page first seen with an item in the hand: no answer then, and the right one after it
	for (const bool hurts : {true, false}) for (const int base : {48, 53}) {
		W = {};
		W.rolls = {{Defense, 65, 65}};
		W.own = {{Defense, 65}};
		W.set = {{Defense, 120}};
		W.base = base; W.hand = true; W.handHurts = hurts;
		Sleep(35);
		Check(!Perfect(), "an item in the hand");
		Check(Decide(Ctx, 1, true) == -1, "an item in the hand is no answer");
		W.hand = false;
		Sleep(35);
		Check(Perfect(true, true) == (base == 53), "the hand is empty again, base " + std::to_string(base));
		W.hand = true;
		Sleep(35);
		Check(Perfect(true, true) == (base == 53), "a known answer stays, whatever is in the hand");
	}
	W = {};   // a preview that fails for another reason
	W.rolls = {{Defense, 65, 65}};
	W.own = {{Defense, 65}};
	W.base = 53; W.previewWorks = false;
	Sleep(35);
	Check(!Perfect(), "no preview");
	Check(Decide(Ctx, 1, true) == -1, "a failed look is no answer");
	W.previewWorks = true;
	Sleep(550);
	Check(Perfect(true, true), "the preview works again: asked again");
}
void Sockets() {   // Crown of Ages: "Socketed (1-2)" in the ranges, "Socketed (2)" in the tooltip
	for (const int now : {1, 2}) {
		W = {};
		W.quality = It::Quality::Unique;
		W.rolls = {{Fire, 20, 30}};
		W.own = {{Fire, 30}};
		W.base = W.least = W.most = 50;
		W.socketRange = 2; W.socketsNow = now;
		Check(Perfect() == (now == 2), "Socketed (" + std::to_string(now) + ") of 1 to 2");
	}
	Template t;
	std::vector<long> v;
	Check(ParseTemplate("Socketed (1-2)", t) && MatchLine("Socketed (2)", t, v) && v == std::vector<long> {2} && MatchLine("Socketed 1", t, v) && !MatchLine("Socketed (2", t, v) && !MatchLine("Socketed ()", t, v) && !MatchLine("Socketed (", t, v)
		&& !MatchLine("Socketed (2) x", t, v), "numbers in brackets");
}
void NoTables() {   // nothing is known of the item's row: as the tooltip says, a perfect one stays perfect
	W = {};
	W.rolls = {{Defense, 65, 65}};
	W.own = {{Defense, 65}};
	W.base = 53;
	Sleep(35);
	Check(Perfect(false), "no tables, best base");
	W.base = 48;
	Check(!Perfect(false), "no tables, base 48");
	W.previewWorks = false;
	Check(!Perfect(), "no preview: no answer is no");
}

}  // namespace

const D2RL::ThreadService* Threads = nullptr;
auto CfgText(const char*, const char*, const char* fallback) noexcept -> std::string { return fallback; }
auto CfgBool(const char*, const char*, bool fallback) noexcept -> bool { return fallback; }
auto CfgFloat(const char*, const char*, float fallback) noexcept -> float { return fallback; }
auto CfgGeneration() noexcept -> std::uint32_t { return 1; }
auto MarksOn() noexcept -> bool { return true; }
auto MarksNote() noexcept -> const char* { return nullptr; }
auto GameNumber(std::uint64_t& game) noexcept -> bool { game = 1; return true; }
auto TipBoxStatus() noexcept -> const std::string& { static const std::string none; return none; }

auto main(int argc, char** argv) -> int {
	Old = argc > 1 && std::string(argv[1]) == "old";
	static D2RL::ItemService        items {};
	static D2RL::StatService        stats {};
	static D2RL::InventoryService   inventory {};
	static D2RL::PluginContext      context {};
	static D2RL::ThreadService      threads {};
	static D2RL::DataTableService   tables {};
	threads.runOnGameThread = Run; tables.getTable = Table;
	Threads = &threads; Tables = &tables;
	inventory.getLocalPlayer = Player; inventory.getCursorItem = Cursor;
	InvSvc = &inventory;
	items.getItemInfo = Info; items.getItemDetails = Details; items.getItemTooltip = Tooltip; items.getItemPreviewTooltip = Preview;
	stats.readStat = Stat;
	ItemSvc = &items; StatSvc = &stats; Ctx = &context;
	Gloves(); Boots(); Rolls(); Enhanced(); Sockets(); Hand(); NoTables();
	if (!Old) { Horazon(); Guest(); }
	std::printf("%d checks, %d faults\n", Checked, Failed);
	return Failed == 0 ? 0 : 1;
}
