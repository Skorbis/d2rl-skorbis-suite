// Skorbis Safeguards Bundle - the vault: what is in it, and taking one out (see vault.h).
//
// One value per item in the loader's shared plugin data, so one bad value never costs the others. An item is the game's own bytes; we never
// change what it is. Taking out:
//   0. is one like it with him already? Then it stays: of two with the same number the game deletes one at the next load
//   1. a copy of the bytes gets a free inventory cell as its place (the game's reader deletes an item without a word when its spot is taken)
//   2. the game's reader puts it on the character, and we look if it really lies there, with all that was in its sockets (MakeOne)
//   3. only then the entry is marked "out", with the character's name. The number of the entry goes into the character's own data, which the
//      loader saves together with the character. The next time he comes, a number that was saved ends the entry; without it (a crash before the
//      save) the item is in the vault again. So it is never lost and never there twice. One hole: the loader writes the vault up to 5 seconds late. When
//      the game is killed right after it saved him, and another character comes first, that one still finds the item in the vault.
// Entries that Equip put in (numbers from 1 000 000 on) are in the same list, but in a file of their own (vault_in.h). They are marked "out" before the item is made.

#include "sk_item_bytes.h"
#include "vault.h"
#include "vault_disk.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <map>
#include <set>

namespace Vault {

Services Sv;

namespace {

namespace Data = D2RL::PluginData;
namespace Itm  = D2RL::Items;

struct Top { char mark[4]; std::uint32_t format, factsSize, count, crc; };
constexpr char          Mark[4]   = {'S', 'K', 'V', 'T'};
constexpr std::uint32_t Format    = 2;                    // 1 = without the tooltip, still read
constexpr std::size_t   MostItems = 200'000, MostBytes = 64 * 1024, MostText = 512, MostTip = 16 * 1024;

std::recursive_mutex             Lock;
std::map<std::uint32_t, Entry>   Entries;
std::string                      OpenMode;
std::uint32_t                    Unreadable = 0;
std::atomic<std::uint32_t>       Changes {1};
std::string                      Answer;
std::vector<std::uint32_t>       Wanted;
constexpr int                    StatGold = 14;
std::set<ItemMark>               Made;                     // under Lock like the rest
VaultIn::RealDisk                FileDisk;
VaultIn::Store                   File {FileDisk};           // under Lock like the rest
using VaultIn::Ours;

auto Now100() -> std::int64_t { return static_cast<std::int64_t>(std::chrono::system_clock::now().time_since_epoch().count()); }   // 100 ns since 1970

auto KeyOf(std::uint32_t id) -> std::string {
	char text[32];
	std::snprintf(text, sizeof(text), "v.%s.%08x", OpenMode.c_str(), id);
	return text;
}

auto All() -> Data::Target { return {Data::TargetSize, Data::Scope::Shared, 0, 0, 0}; }

auto PackEntry(const Entry& entry) -> std::string {
	std::string out;
	Put(out, static_cast<std::uint32_t>(entry.state));
	Put(out, static_cast<std::uint32_t>(entry.to.size()));
	out += entry.to;
	if (entry.state == State::Waiting) {
		Put(out, static_cast<std::uint32_t>(sizeof(Ask)));
		Put(out, entry.ask);
	}
	return out + Pack({entry.item});
}

auto UnpackEntry(const std::string& value, Entry& entry) -> bool {
	std::uint32_t state = 0, size = 0;
	if (value.size() < 8) return false;
	std::memcpy(&state, value.data(), 4);
	std::memcpy(&size, value.data() + 4, 4);
	if (state > 2 || size > MostText || value.size() < 8 + size) return false;
	std::size_t at = 8 + size;
	if (static_cast<State>(state) == State::Waiting) {
		std::uint32_t own = 0;
		if (value.size() < at + 4) return false;
		std::memcpy(&own, value.data() + at, 4);
		at += 4;
		if (own < sizeof(Ask) || own > 4096 || value.size() < at + own) return false;
		std::memcpy(&entry.ask, value.data() + at, sizeof(Ask));
		at += own;
	}
	std::vector<Item> one;
	if (!Unpack(value.substr(at), one) || one.size() != 1) return false;
	entry.state = static_cast<State>(state);
	entry.to    = value.substr(8, size);
	entry.item  = std::move(one[0]);
	return true;
}

auto PieceOf(const Entry& entry) -> VaultIn::Piece {
	VaultIn::Piece piece;
	if (const auto* old = File.Find(entry.id); old != nullptr) piece = *old;   // the marks only that file has
	piece.id    = entry.id;
	piece.state = static_cast<VaultIn::State>(entry.state);
	piece.mode  = OpenMode;
	piece.to    = entry.to;
	piece.ask   = entry.state == State::Waiting ? PackAsk(entry.ask) : std::string();
	piece.item  = Pack({entry.item});
	return piece;
}

// The two places an entry can stand in, by its number.
auto Keep(const Entry& entry) -> bool {
	if (Ours(entry.id)) return File.Set(PieceOf(entry));
	return entry.state != State::Coming && SharedWrite(KeyOf(entry.id), PackEntry(entry));   // an older version refuses a state it does not know
}
void Remove(std::uint32_t id) {
	if (!Ours(id)) SharedRemove(KeyOf(id));
	else if (!File.Erase(id)) Log("the vault's file could not be written: " + std::to_string(id) + " goes out of it with the next write");
}

auto NameOf(const Item& item) -> std::string { return WordsOf(item).name; }

// the entries of the file into the list, in place of the ones that are there
void Reload() {
	std::erase_if(Entries, [](const auto& one) { return Ours(one.first); });
	for (const auto& piece : File.All()) {
		Entry entry;
		if (piece.mode == OpenMode && EntryOf(piece, entry)) Entries[entry.id] = std::move(entry);
	}
	++Changes;
}

// the keys of the loader's shared data that begin with this
auto KeysOf(const std::string& start, D2RL::PluginData::Result* result = nullptr) -> std::vector<std::string> {
	std::vector<std::string> keys;
	struct Visit { const std::string* start; std::vector<std::string>* keys; } visit {&start, &keys};
	const Data::Target all = All();
	const auto r = Sv.data->forEachKey(Sv.context, &all, [](const D2RL::PluginContext*, const char* key, std::uint32_t, void* user) noexcept -> bool {
		try {
			auto& v = *static_cast<Visit*>(user);
			if (std::string text = key; text.rfind(*v.start, 0) == 0) v.keys->push_back(std::move(text));
		} catch (...) {
			return false;
		}
		return true;
	}, &visit);
	if (result != nullptr) *result = r;
	return keys;
}
auto IdOf(const std::string& key) -> std::uint32_t { return static_cast<std::uint32_t>(std::strtoul(key.c_str() + key.rfind('.') + 1, nullptr, 16)); }

// The next free number of the shared data. An older version did not know that the numbers from First on belong to the file: it can have written such a
// one. Then it is the one after the highest below First, in all modes.
auto ReadNext() -> std::uint32_t {
	std::string   value;
	std::uint32_t next = 1;
	if (SharedRead("next", value) && value.size() == 4) std::memcpy(&next, value.data(), 4);
	if (!Ours(next)) return next;
	next = 1;
	for (const auto& key : KeysOf("v.")) if (const auto id = IdOf(key); !Ours(id) && id >= next) next = id + 1;
	return next;
}

auto NextId() -> std::uint32_t {   // never the same number twice, also when the entry is gone
	std::string   value;
	std::uint32_t next = ReadNext();
	if (const auto end = Entries.lower_bound(VaultIn::First); end != Entries.begin()) next = (std::max)(next, std::prev(end)->first + 1);
	if (Ours(next)) return 0;
	Put(value, next + 1);
	return SharedWrite("next", value) ? next : 0;
}

// An older version of this bundle wrote entries with numbers from First on into the shared data: each gets a number of its own there. What it says to have
// been taken out is asked about: the character's list has the old number, which can be the one of another entry in the file.
void Renumber(const std::string& mode, std::uint32_t id, Entry entry) {
	const std::string old = KeyOf(id);
	std::string       list;
	entry.id = NextId();
	if (entry.state == State::Out) {
		entry.state      = State::Waiting;
		entry.ask        = {};
		entry.ask.number = (std::uint64_t {1} << 62) | id;
		entry.ask.copied = entry.item.facts.when * 10'000'000ULL;
		entry.ask.why    = Why::NotLooked;
		entry.ask.equals = 1;
	}
	if (entry.id == 0 || !Keep(entry)) {
		++Unreadable;                                          // it stays as it is, for the next time
		return;
	}
	SharedRemove(old);
	if (std::string still; SharedRead(old, still)) {         // else there would be one more at every start
		SharedRemove(KeyOf(entry.id));
		++Unreadable;
		return;
	}
	if (SharedRead("a." + mode, list)) {                       // the numbers that came in by "I lost it"
		for (std::size_t at = 0; at + 4 <= list.size(); at += 4) if (std::memcmp(list.data() + at, &id, 4) == 0) std::memcpy(list.data() + at, &entry.id, 4);
		(void)SharedWrite("a." + mode, list);
	}
	Log("an older version gave " + NameOf(entry.item) + " the number " + std::to_string(id) + ", it is " + std::to_string(entry.id) + " now" + (entry.state == State::Waiting ? ", a question" : ""));
	Entries[entry.id] = std::move(entry);
}


// ---- taking one out: game thread ---------------------------------------------------------------------------------------------------------

using VaultAll::Went;
struct Work { std::uint32_t id; D2RL::UnitHandle unit; D2RL::PlayerHandle player; std::string answer; Went went = Went::Not; bool careful = false; };

struct Grid {
	int                       width = 0, height = 0;
	std::vector<bool>         taken;
	auto Free(int x, int y, int w, int h) const -> bool {
		if (x + w > width || y + h > height) return false;
		for (int b = y; b < y + h; ++b) for (int a = x; a < x + w; ++a) if (taken[static_cast<std::size_t>(b * width + a)]) return false;
		return true;
	}
};

auto ReadGrid(D2RL::UnitHandle unit, Grid& grid) -> bool {
	Itm::ItemPlace place {};
	place.structSize = Itm::ItemPlaceSize;
	place.owner      = unit;
	place.container  = Itm::ItemContainer::Inventory;
	D2RL::Inventory::ContainerInfo info {};
	info.structSize = D2RL::Inventory::ContainerInfoSize;
	if (Sv.inventory->getContainerInfo(Sv.context, &place, &info) != D2RL::Inventory::Result::Success || info.width == 0 || info.height == 0) return false;
	grid.width  = static_cast<int>(info.width);
	grid.height = static_cast<int>(info.height);
	grid.taken.assign(static_cast<std::size_t>(grid.width) * grid.height, false);
	const auto visit = [](const D2RL::PluginContext*, const Itm::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
		auto& g = *static_cast<Grid*>(user);
		if (item->socketParent != 0) return D2RL::Inventory::IterationAction::Continue;
		for (int y = item->y; y < item->y + static_cast<int>(item->height); ++y)
			for (int x = item->x; x < item->x + static_cast<int>(item->width); ++x)
				if (x >= 0 && y >= 0 && x < g.width && y < g.height) g.taken[static_cast<std::size_t>(y * g.width + x)] = true;
		return D2RL::Inventory::IterationAction::Continue;
	};
	if (Sv.inventory->forEachItemOfUnit(Sv.context, unit, Itm::ContainerBit(Itm::ItemContainer::Inventory), visit, &grid, nullptr) != D2RL::Inventory::Result::Success) return false;
	// the grid must agree with the game's own count, else we do not know the inventory
	return static_cast<std::uint32_t>(std::count(grid.taken.begin(), grid.taken.end(), false)) == info.freeCells;
}

// what lies at that place, by the loader
struct Lies { bool known = false; D2RL::UnitHandle unit = D2RL::InvalidUnitHandle; };
auto At(D2RL::PlayerHandle who, D2RL::UnitHandle owner, const Spot& spot) -> Lies {
	using IR = D2RL::Inventory::Result;
	Lies out;
	IR   result = IR::Unavailable;
	if (spot.container == Itm::ItemContainer::Equipment) {
		D2RL::ItemHandle hand = D2RL::InvalidItemHandle;
		Itm::ItemInfo    info {};
		info.structSize = Itm::ItemInfoSize;
		result          = Sv.inventory->getEquippedItem(Sv.context, who, spot.x, &hand);
		if (result == IR::Success) {
			if (Sv.items->getItemInfo(Sv.context, hand, &info) != Itm::Result::Success) return out;
			out.unit = info.unit;
		}
	} else {
		Itm::ItemPlace place {};
		place.structSize = Itm::ItemPlaceSize;
		place.owner      = owner;
		place.container  = spot.container;
		place.placement  = Itm::Placement::Exact;
		place.x          = static_cast<std::uint32_t>(spot.x);
		place.y          = static_cast<std::uint32_t>(spot.y);
		result           = Sv.inventory->getItemAtPlace(Sv.context, &place, &out.unit);
		if (result != IR::Success) out.unit = D2RL::InvalidUnitHandle;
	}
	out.known = result == IR::Success || result == IR::NotFound;
	return out;
}

// Destroys what was just made, with all that is in it. true = it is gone, and that was looked at: neither at its place nor on the cursor.
auto Undo(D2RL::PlayerHandle who, D2RL::UnitHandle owner, D2RL::UnitHandle unit, const Spot& spot, const std::string& name) -> bool {
	using IR = D2RL::Inventory::Result;
	D2RL::ItemHandle hand = D2RL::InvalidItemHandle;
	const bool       free = Sv.inventory->getCursorItem(Sv.context, who, &hand) == IR::NotFound;   // his own item stays in his hand
	for (int i = 0; i < 2; ++i) {
		// a worn piece has to come off first; anything else only when the direct way did not work
		if (free && (i == 1 || spot.container == Itm::ItemContainer::Equipment)) (void)PlaceUnit(who, owner, unit, {Itm::ItemContainer::Cursor, 0, 0});
		D2RL::ItemHandle handle = D2RL::InvalidItemHandle;
		const auto       named  = Sv.units->toItemHandle(Sv.context, unit, &handle);
		const auto       result = named == D2RL::Units::Result::Success ? Sv.items->destroyItem(Sv.context, who, handle, Itm::SocketedItemPolicy::DestroyContents) : Itm::Result::StaleHandle;
		const auto       lies   = At(who, owner, spot);
		const auto       held   = Sv.inventory->getCursorItem(Sv.context, who, &hand);
		const bool       gone   = lies.known && lies.unit == D2RL::InvalidUnitHandle && (held == IR::NotFound || (held == IR::Success && !free));
		Log(name + " is destroyed again: " + std::to_string(static_cast<unsigned>(result)) + (gone ? ", gone" : ", STILL THERE"));
		if (gone) return true;
	}
	return false;
}

auto NativeOf(D2RL::UnitHandle unit) -> void* {
	void* found = nullptr;
	(void)Sv.units->withNativeUnit(Sv.context, unit, [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* u, void* user) noexcept { *static_cast<void**>(user) = u; }, &found);
	return found;
}

// One more of that kind is with this character now (by = -1: it was not saved with him): not the one another question is about.
void CountOthers(const Item& item, const std::string& who, int by) {
	const std::uint32_t judge = SkItemBytes::Crc32(who.data(), who.size());
	for (auto& [id, one] : Entries) {
		if (one.state != State::Waiting || one.ask.stacks == 0 || one.ask.judge != judge || one.item.facts.code != item.facts.code || (by < 0 && one.ask.mine == 0)) continue;
		one.ask.mine += static_cast<std::uint32_t>(by);
		(void)Keep(one);
	}
}

void MarkOut(Entry& entry) {
	CountOthers(entry.item, Who(), 1);
	entry.state = State::Out;
	entry.to    = Who();
	if (!Ours(entry.id)) (void)Keep(entry);                 // in the file it stands already
	Taken(entry.id);
	++Changes;
}

void TakeGold(Entry& entry, Work& work) {
	D2RL::Inventory::GoldLimits limits {};
	limits.structSize = D2RL::Inventory::GoldLimitsSize;
	std::int32_t has = 0;
	if (Sv.inventory->getGoldLimits(Sv.context, work.unit, &limits) != D2RL::Inventory::Result::Success
		|| Sv.stats->readStat(Sv.context, work.unit, StatGold, 0, D2RL::Stats::ValueKind::Base, &has) != D2RL::Stats::Result::Success) {
		work.answer = "your gold can not be read now, nothing was taken out";
		work.went   = Went::Stop;
		return;
	}
	const std::int64_t room = static_cast<std::int64_t>(limits.carried) - has;
	const auto         sum  = static_cast<std::uint32_t>((std::min)(room, static_cast<std::int64_t>(entry.item.facts.quantity)));
	if (room <= 0) {
		work.answer = "you can not carry more gold";
		work.went   = Went::NoRoom;
		return;
	}
	const std::uint32_t rest = entry.item.facts.quantity - sum;
	Entry               more;
	if (rest > 0) {   // the rest is an entry of its own, first of all
		more.item                = entry.item;
		more.item.facts.quantity = rest;
		more.id                  = NextId();
		if (more.id == 0 || !Keep(more)) {
			work.answer = "the vault can not be written now, nothing was taken out";
			work.went   = Went::Stop;
			return;
		}
	}
	if (Sv.stats->addStat(Sv.context, work.unit, StatGold, 0, static_cast<std::int32_t>(sum), nullptr) != D2RL::Stats::Result::Success) {
		if (rest > 0) SharedRemove(KeyOf(more.id));
		work.answer = "the game did not take the gold, it stays in the vault";
		return;
	}
	entry.item.facts.quantity = sum;
	MarkOut(entry);
	if (rest > 0) Entries[more.id] = more;
	work.went   = Went::Taken;
	work.answer = std::to_string(sum) + " gold taken out" + (rest > 0 ? ", " + std::to_string(rest) + " stay in the vault" : "");
}

void TakeItem(void* game, void* player, Entry& entry, Work& work) {
	const std::string  name = NameOf(entry.item);
	const Facts&       facts = entry.item.facts;
	std::string        bytes = SkItemBytes::WithoutOwner(entry.item.bytes);
	if (const std::string why = SkItemBytes::Check(Sv.context); !why.empty()) {
		work.answer = why + ", nothing can be taken out";
		work.went   = Went::Stop;
		return;
	}
	const int  w = static_cast<int>(facts.width), h = static_cast<int>(facts.height);
	Grid       grid;
	if (!PlaceFits(entry.item)) {
		work.answer = "what is stored about " + name + " can not be read by this version, it stays in the vault";
		return;
	}
	if (w < 1 || h < 1 || !ReadGrid(work.unit, grid)) {
		work.answer = "your inventory can not be read now, " + name + " stays in the vault";
		if (w >= 1 && h >= 1) work.went = Went::Stop;
		return;
	}
	if (std::get<0>(MarkFor(entry.item)) != 0) {              // potions and the like have no number: two equal ones are nothing special
		const Likes likes = LikesOf(game, player, entry.item, true);
		if (likes.count > 0 || likes.unsure) {
			work.answer = likes.count > 0 ? "you have one like " + name + " already, with the same number. The game would delete one of the two, so it stays in the vault" : "not all of your items can be read now, " + name + " stays in the vault";
			if (likes.count == 0) work.went = Went::Stop;
			return;
		}
	}
	if (MadeInThisGame(entry.item) && !SkItemBytes::LookAtList(Sv.context, game).good) {
		work.answer = name + " can not be taken out a second time in the same game. Leave the game once and come back, then take it out";
		return;
	}
	int fx = -1, fy = -1;
	for (int x = 0; x < grid.width && fx < 0; ++x) for (int y = 0; y < grid.height; ++y) if (grid.Free(x, y, w, h) && x < 16 && y < 16) { fx = x; fy = y; break; }
	if (fx < 0) {
		work.answer = "no room in your inventory for " + name + " (" + std::to_string(w) + " x " + std::to_string(h) + ")";
		work.went   = Went::NoRoom;
		return;
	}
	(void)SkItemBytes::WritePlace(bytes, {SkItemBytes::ModeStored, 0, fx, fy, SkItemBytes::PageInventory});
	D2RL::UnitHandle  item = D2RL::InvalidUnitHandle;
	const Spot        spot {Itm::ItemContainer::Inventory, fx, fy};
	auto              outcome = Outcome::Nothing;
	const auto        make    = [&]() -> bool {
		Log("take out " + std::to_string(entry.id) + " " + name + " to " + std::to_string(fx) + "," + std::to_string(fy));
		outcome = MakeOne(game, player, work.player, work.unit, entry.item, bytes, spot, item);
		if (outcome == Outcome::Nothing && std::get<0>(MarkFor(entry.item)) != 0) if (const Likes likes = LikesOf(game, player, entry.item); likes.count > 0) {   // its place did not say it, but he has it
			item    = likes.info.unit;
			outcome = likes.info.socketedItemCount >= facts.filled ? Outcome::Whole : Outcome::Stuck;
			Log(name + " is there all the same" + (outcome == Outcome::Whole ? "" : ", but NOT WHOLE: its bytes are " + SkItemBytes::Hex(entry.item.bytes)));
		}
		return outcome == Outcome::Whole || outcome == Outcome::Stuck;   // Stuck: never two, so it counts as taken out
	};
	const auto taken = !Ours(entry.id) ? (make() ? VaultIn::Taken::Made : VaultIn::Taken::NotMade) : VaultIn::TakeOut(File, entry.id, Who(), Now100(), make);
	if (taken == VaultIn::Taken::NotWritten) {
		work.answer = "the vault can not be written now, " + name + " stays in it";
		work.went   = Went::Stop;
		return;
	}
	if (taken == VaultIn::Taken::NotMade) {
		work.answer = outcome == Outcome::Unwhole ? "the game did not make " + name + " with all that is in its sockets, so it stays in the vault. Leave the game once and come back, then take it out"
			: "the game does not take " + name + " now (is the mod it belongs to missing?), it stays in the vault";
		if (Ours(entry.id)) Reload();                          // the entry itself is a new one now: nothing of it may be used after this
		return;
	}
	MarkOut(entry);   // it is there: from here on it counts as taken out
	work.went    = Went::Taken;
	work.careful = outcome != Outcome::Whole;
	// The player's side does not know the new item, and a charm does not count yet. The loader's own place step does both.
	const auto placed = PlaceUnit(work.player, work.unit, item, spot);
	const auto resent = Sv.inventory->resendInventory(Sv.context, work.player);
	Log("shown to the player: place " + std::to_string(static_cast<unsigned>(placed)) + ", resend " + std::to_string(static_cast<unsigned>(resent)));
	work.answer = outcome == Outcome::Whole ? name + " is in your inventory" : "CAREFUL, " + name + " is in your inventory, but not all that was in its sockets came with it. What it was stands in the log of the Safeguards Bundle";
}

void __cdecl OnPlayer(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void* user) noexcept {
	auto& work = *static_cast<Work*>(user);
	try {
		std::lock_guard<std::recursive_mutex> guard(Lock);
		const auto at = Entries.find(work.id);
		if (at != Entries.end() && at->second.state == State::Waiting) work.answer = "the vault is not sure about number " + std::to_string(work.id) + ", say first what happened to it (page Not sure)";
		else if (at != Entries.end() && at->second.state == State::Coming) work.answer = NameOf(at->second.item) + " is safe in the vault. You can take it out after " + at->second.to + " left the game and came back";
		else if (at == Entries.end() || at->second.state != State::Here) work.answer = "there is no number " + std::to_string(work.id) + " in the vault";
		else if (const std::string first = WaitsFor(at->second); !first.empty()) work.answer = "Play " + first + " once first, then you can take it out";
		else if (at->second.item.facts.code == GoldCode) TakeGold(at->second, work);
		else TakeItem(game, player, at->second, work);
	} catch (...) {
		work.answer = "something went wrong, look into the log";
		work.went   = Went::Stop;
	}
}

// ---- "Take all out" (vault_all.h): one after the other, each by the way above ----
VaultAll::Run Many;                                        // under Lock
int           ManyLines = 0;

void ManyOver() {                                          // under Lock
	if (Many.On()) return;
	const std::string text = Many.Text();
	Many = {};
	if (text.empty()) return;
	Answer = text.substr(0, text.size() - 1);              // the window puts no full stop behind an answer, and this one can have two sentences
	Tell("Vault: " + text);
}
// true = it was one of them, and all that is to be said about it is said
auto OneOfAll(const Work& work) -> bool {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	if (!Many.Waits(work.id)) return false;
	const bool gold = Many.Gold() && !Many.OnlyGold() && work.answer.find("gold taken out") == std::string::npos;   // gold that came out: ManyOver says it
	Many.Answer(work.went, work.answer);
	if (work.careful) Many.End();                          // something is wrong: look first
	const bool say = work.careful || gold || (work.went == Went::Not && !Many.OnlyGold());
	if (say && ++ManyLines <= 6) Tell("Vault: " + work.answer + ".");
	else Log("take all: " + work.answer);
	ManyOver();
	return true;
}

void __cdecl OnGame(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::vector<std::uint32_t> ids;
		{
			std::lock_guard<std::recursive_mutex> guard(Lock);
			ids.swap(Wanted);
		}
		for (const auto id : ids) {
			Work work {id, D2RL::InvalidUnitHandle, D2RL::InvalidPlayerHandle, "", Went::Stop};   // no player: nothing more can be taken out
			if (!Running() || Sv.units->getLocalPlayer(Sv.context, &work.unit) != D2RL::Units::Result::Success
				|| Sv.units->toPlayerHandle(Sv.context, work.unit, &work.player) != D2RL::Units::Result::Success) work.answer = "items can be taken out only in your own game, a moment after its start";
			else {
				work.went = Went::Not;
				if (Sv.units->withNativePlayer(Sv.context, work.player, OnPlayer, &work) != D2RL::Units::Result::Success && work.answer.empty()) {
					work.answer = "your character can not be read now, nothing was taken out";
					work.went   = Went::Stop;
				}
			}
			if (OneOfAll(work)) continue;
			{
				std::lock_guard<std::recursive_mutex> guard(Lock);
				Answer = work.answer;
			}
			Tell("Vault: " + work.answer + ".");
		}
	} catch (...) {
	}
}

}  // namespace

// ---- items as one value: mark, format, size of the facts, count, checksum of the rest | per item: facts, four sizes, name, who, bytes, tooltip

auto Pack(const std::vector<Item>& list, bool tips) -> std::string {
	std::string body;
	for (const auto& one : list) {
		Put(body, one.facts);
		Put(body, static_cast<std::uint32_t>(one.name.size()));
		Put(body, static_cast<std::uint32_t>(one.who.size()));
		Put(body, static_cast<std::uint32_t>(one.bytes.size()));
		Put(body, static_cast<std::uint32_t>(tips ? one.tip.size() : 0));
		body += one.name + one.who + one.bytes;
		if (tips) body += one.tip;
	}
	std::string out;
	Put(out, Top {{Mark[0], Mark[1], Mark[2], Mark[3]}, Format, sizeof(Facts), static_cast<std::uint32_t>(list.size()), SkItemBytes::Crc32(body.data(), body.size())});
	return out + body;
}

auto Unpack(const std::string& value, std::vector<Item>& list) -> bool {
	list.clear();
	std::size_t at   = 0;
	const auto  take = [&](void* to, std::size_t size) {
		if (size > value.size() - at) return false;
		if (size > 0) std::memcpy(to, value.data() + at, size);
		at += size;
		return true;
	};
	Top top {};
	if (!take(&top, sizeof(top)) || std::memcmp(top.mark, Mark, sizeof(Mark)) != 0 || top.format < 1 || top.format > Format || top.factsSize != sizeof(Facts) || top.count > MostItems
		|| top.crc != SkItemBytes::Crc32(value.data() + at, value.size() - at)) return false;
	for (std::uint32_t i = 0; i < top.count; ++i) {
		Item          one;
		std::uint32_t name = 0, who = 0, bytes = 0, tip = 0;
		if (!take(&one.facts, sizeof(Facts)) || !take(&name, 4) || !take(&who, 4) || !take(&bytes, 4) || (top.format > 1 && !take(&tip, 4)) || name > MostText || who > MostText || bytes > MostBytes || tip > MostTip) return false;
		one.name.resize(name);
		one.who.resize(who);
		one.bytes.resize(bytes);
		one.tip.resize(tip);
		if (!take(one.name.data(), name) || !take(one.who.data(), who) || !take(one.bytes.data(), bytes) || !take(one.tip.data(), tip)) return false;
		list.push_back(std::move(one));
	}
	return at == value.size();
}

// ---- the loader's shared data ---------------------------------------------------------------------------------------------------------------

auto SharedRead(const std::string& key, std::string& value) -> bool {
	const Data::Target all  = All();
	std::uint32_t      size = 0;
	value.clear();
	const auto r = Sv.data->getData(Sv.context, &all, key.c_str(), nullptr, 0, &size);
	if (r != Data::Result::BufferTooSmall && r != Data::Result::Success) return false;
	value.resize(size);
	return size == 0 || Sv.data->getData(Sv.context, &all, key.c_str(), value.data(), size, &size) == Data::Result::Success;
}

auto SharedWrite(const std::string& key, const std::string& value) -> bool {
	const Data::Target all = All();
	const auto         r   = Sv.data->setData(Sv.context, &all, key.c_str(), value.data(), static_cast<std::uint32_t>(value.size()));
	if (r != Data::Result::Success) Log("could not write " + key + ", result " + std::to_string(static_cast<unsigned>(r)) + ", " + std::to_string(value.size()) + " bytes");
	return r == Data::Result::Success;
}

void SharedRemove(const std::string& key) {
	const Data::Target all = All();
	(void)Sv.data->removeData(Sv.context, &all, key.c_str());
}

// ---- what is in it ----------------------------------------------------------------------------------------------------------------------------

void Open(const std::string& mode) {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	if (mode == OpenMode) return;
	OpenMode = mode;
	Entries.clear();
	Unreadable = 0;
	auto                 r = Data::Result::Success;
	std::vector<Entry>   high;
	for (const auto& key : KeysOf("v." + mode + ".", &r)) {
		std::string value;
		Entry       entry;
		entry.id = IdOf(key);
		if (entry.id == 0 || !SharedRead(key, value) || !UnpackEntry(value, entry)) ++Unreadable;   // from a newer version or damaged: never touched
		else if (Ours(entry.id)) high.push_back(std::move(entry));
		else Entries[entry.id] = std::move(entry);
	}
	for (auto& entry : high) Renumber(mode, entry.id, std::move(entry));
	Reload();
	Log("opened for " + mode + ": " + std::to_string(Entries.size()) + " entries" + (Unreadable > 0 ? ", " + std::to_string(Unreadable) + " can not be read and stay as they are" : "") + (r == Data::Result::Success ? "" : ", list result " + std::to_string(static_cast<unsigned>(r))));
}

auto Mode() -> std::string {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	return OpenMode;
}

auto List() -> std::vector<Entry> {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	std::vector<Entry> out;
	for (const auto& [id, entry] : Entries) if (entry.state == State::Here) out.push_back(entry);
	return out;
}

auto Generation() noexcept -> std::uint32_t { return Changes.load(); }

auto Add(const Item& item) -> std::uint32_t {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	Entry entry;
	entry.item            = item;
	entry.item.facts.when = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
	entry.id              = OpenMode.empty() ? 0 : NextId();
	if (entry.id == 0 || !Keep(entry)) return 0;
	Log("in: " + std::to_string(entry.id) + " " + NameOf(item) + " from " + item.who + ", container " + std::to_string(item.facts.container) + " tab " + std::to_string(item.facts.tab) + " at " + std::to_string(item.facts.x) + ","
		+ std::to_string(item.facts.y) + (item.facts.merc != 0 ? ", mercenary" : "") + ", " + std::to_string(item.bytes.size()) + " bytes " + SkItemBytes::Hex(item.bytes));
	const auto id = entry.id;
	Entries[id]   = std::move(entry);
	++Changes;
	return id;
}

void Settle(const std::string& who, const std::vector<std::uint32_t>& saved) {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	for (auto at = Entries.begin(); at != Entries.end();) {
		auto&      entry = at->second;
		if (Ours(entry.id)) break;                              // the rules of vault_in.h have looked at them already (FileStart); the numbers are in order
		const bool has   = std::find(saved.begin(), saved.end(), entry.id) != saved.end();
		if (has) {
			Log("done: " + std::to_string(entry.id) + " " + NameOf(entry.item) + " is saved with " + who);
			SharedRemove(KeyOf(entry.id));
			at = Entries.erase(at);
			++Changes;
			continue;
		}
		if (entry.state == State::Out && entry.to == who) {
			entry.state = State::Here;
			entry.to.clear();
			(void)Keep(entry);
			CountOthers(entry.item, who, -1);
			++Changes;
			Log("back: " + std::to_string(entry.id) + " " + NameOf(entry.item) + " was not saved with " + who + ", it is in the vault again");
		}
		++at;
	}
}

auto SameItem(const Item& a, const Item& b) -> bool {
	if (a.facts.code != b.facts.code || a.facts.generationSeed != b.facts.generationSeed) return false;
	return a.facts.generationSeed != 0 || SkItemBytes::Comparable(a.bytes) == SkItemBytes::Comparable(b.bytes);
}

auto HasItem(const Item& item) -> bool {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	return std::any_of(Entries.begin(), Entries.end(), [&](const auto& one) { return one.second.state == State::Here && SameItem(one.second.item, item); });
}

void GameBegins() {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	Made.clear();
	Wanted.clear();                                          // asked for in the last game, perhaps by another character
	Many = {};
}
auto MadeInThisGame(const Item& item) -> bool {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	return Made.count(MarkFor(item)) != 0;
}
void NoteMade(const Item& item) {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	if (const auto mark = MarkFor(item); std::get<0>(mark) != 0) Made.insert(mark);
}

auto PlaceUnit(D2RL::PlayerHandle who, D2RL::UnitHandle owner, D2RL::UnitHandle unit, const Spot& spot) -> Itm::Result {
	Itm::ExistingItemOperation op {};
	op.structSize       = Itm::ExistingItemOperationSize;
	op.kind             = Itm::ExistingItemOperationKind::Place;
	op.place.structSize = Itm::ItemPlaceSize;
	op.place.owner      = owner;
	op.place.container  = spot.container;
	op.place.placement  = Itm::Placement::Exact;
	op.place.x          = static_cast<std::uint32_t>(spot.x);
	op.place.y          = static_cast<std::uint32_t>(spot.y);
	if (Sv.units->toItemHandle(Sv.context, unit, &op.item) != D2RL::Units::Result::Success) return Itm::Result::StaleHandle;
	Itm::ExistingItemTransaction tx {};
	tx.structSize     = Itm::ExistingItemTransactionSize;
	tx.player         = who;
	tx.operationCount = 1;
	tx.operations     = &op;
	Itm::ExistingItemTransactionResult result {};
	result.structSize = Itm::ExistingItemTransactionResultSize;
	return Sv.items->executeExistingItemTransaction(Sv.context, &tx, &result);
}

auto MakeOne(void* game, void* player, D2RL::PlayerHandle who, D2RL::UnitHandle owner, const Item& item, const std::string& bytes, const Spot& spot, D2RL::UnitHandle& unit) -> Outcome {
	const std::string name = NameOf(item), list = SkItemBytes::ListOfOne(bytes);
	NoteMade(item);
	const auto making = SkItemBytes::MakeUnitItems(Sv.context, game, player, list, item.facts.version);
	const auto lies   = At(who, owner, spot);
	std::string text = name + ": reader result " + std::to_string(making.result) + ", read " + std::to_string(making.used) + " of " + std::to_string(list.size())
		+ (making.emptied ? ", list of numbers emptied (" + std::to_string(making.list.count) + ")" : ", list of numbers NOT emptied: " + (making.why.empty() ? making.list.why : making.why));
	unit = lies.unit;
	if (unit == D2RL::InvalidUnitHandle) {
		Log(text + (lies.known ? ", the game did not make it" : ", nobody can say what lies at its place"));
		return Outcome::Nothing;
	}
	Itm::ItemInfo info {};
	info.structSize = Itm::ItemInfoSize;
	if (Sv.items->getItemInfoForUnit(Sv.context, unit, &info) != Itm::Result::Success || info.code != item.facts.code) {   // that place was free: so this was made just now
		Log(text + ", something else came");
		return Undo(who, owner, unit, spot, name) ? Outcome::Nothing : Outcome::Stuck;
	}
	std::string   now;
	std::uint32_t inside = info.socketedItemCount;
	(void)SkItemBytes::WriteOneItem(Sv.context, game, player, NativeOf(unit), now);
	// a second look, should that number ever be an old one: fewer things in it, and fewer bytes
	if (std::uint32_t count = 0; !now.empty() && SkItemBytes::Comparable(now).size() < SkItemBytes::Comparable(item.bytes).size()
		&& Sv.items->forEachSocketedItem(Sv.context, unit, [](const D2RL::PluginContext*, const Itm::ItemInfo*, std::uint32_t, void*) noexcept { return D2RL::Units::Visit::Continue; }, nullptr, &count) == Itm::Result::Success) inside = (std::min)(inside, count);
	const bool same  = SkItemBytes::SameButShop(item.bytes, now, item.facts.filled);
	const bool whole = same || inside >= item.facts.filled;   // the bytes hold what is in the sockets too. filled 0 = nothing in it, or an old entry that does not say it
	Log(text + (same ? ", the same byte for byte" : ", DIFFERENT, stored " + SkItemBytes::Hex(item.bytes) + " now " + SkItemBytes::Hex(now)));
	if (whole) return Outcome::Whole;
	Log(name + " is NOT WHOLE: " + std::to_string(inside) + " of " + std::to_string(item.facts.filled) + " in its sockets");
	return Undo(who, owner, unit, spot, name) ? Outcome::Unwhole : Outcome::Stuck;
}

// Every thing in a socket has 24 bytes or more, and they stand behind the item itself: that many from the end are never bytes of the item, which can change by themselves.
auto SameInside(const Item& a, const Item& b) -> bool {
	if (a.facts.filled != b.facts.filled) return false;
	const auto tail = [&](const Item& one) { return one.bytes.substr(one.bytes.size() - (std::min)(one.bytes.size(), static_cast<std::size_t>(24) * one.facts.filled)); };
	std::string x = tail(a), y = tail(b);
	for (std::size_t i = 0; i < x.size() && i < y.size(); ++i) if (((x[i] ^ y[i]) & 0xFF) == 0x20) x[i] = y[i];   // the mark of a shop
	return x == y;
}

// Many items have no seed, but the game gives every item 16 bytes of its own, runes and potions too. An item saved without them is that much shorter:
// a rune about 12 bytes, a plain weapon about 20.
auto Numbered(const Item& item) -> bool {
	if (item.facts.code == GoldCode) return false;
	if (item.facts.generationSeed != 0 || (item.facts.flags & Itm::ItemFlagRuneword) != 0 || item.facts.quality > 3) return true;
	const std::string bytes = SkItemBytes::WithoutOwner(item.bytes);
	constexpr unsigned char Short = 0x20;                    // bit 21 of the marks: the short form of runes, gems and potions
	return bytes.size() >= (bytes.size() > 2 && (static_cast<unsigned char>(bytes[2]) & Short) != 0 ? 24U : 32U);
}

auto Wait(const Item& item, const std::string& who, const Ask& ask) -> std::uint32_t {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	Entry entry;
	entry.item            = item;
	entry.item.facts.when = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
	entry.state           = State::Waiting;
	entry.to              = who;
	entry.ask             = ask;
	entry.id              = OpenMode.empty() ? 0 : NextId();
	if (entry.id == 0 || !Keep(entry)) return 0;
	Log("not sure: " + std::to_string(entry.id) + " " + NameOf(item) + " from " + (who.empty() ? "the shared stash" : who) + ", container " + std::to_string(item.facts.container) + " tab " + std::to_string(item.facts.tab) + " at " + std::to_string(item.facts.x)
		+ "," + std::to_string(item.facts.y) + (item.facts.merc != 0 ? ", mercenary" : "") + ", " + (ask.stacks != 0 ? std::to_string(ask.others + ask.mine) + " of its kind still there, " : std::string()) + (Numbered(item) ? "" : "no number of its own, ") + "waits for the player, " + std::to_string(item.bytes.size()) + " bytes " + SkItemBytes::Hex(item.bytes));
	const auto id = entry.id;
	Entries[id]   = std::move(entry);
	++Changes;
	return id;
}

void Renamed(const std::string& from, const std::string& to) {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	for (auto& [id, one] : Entries) {
		if (one.state == State::Here && Ours(id) && one.item.who == from) {   // whose it was: only his own things can end it, see EquipSight
			one.item.who = to;
			(void)Keep(one);
			++Changes;
		}
		if (one.state == State::Here || one.to != from || (one.state != State::Waiting && !Ours(id))) continue;
		one.to = to;
		if (one.ask.judge == SkItemBytes::Crc32(from.data(), from.size())) one.ask.judge = SkItemBytes::Crc32(to.data(), to.size());
		(void)Keep(one);
		++Changes;
		Log((one.state == State::Waiting ? "question " : "entry ") + std::to_string(id) + " " + NameOf(one.item) + ": " + from + " is " + to + " now");
	}
}

void NotBefore(std::uint32_t id) {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	if (Ours(id) || ReadNext() > id) return;                   // that file counts for itself
	std::string value;
	Put(value, id + 1);
	(void)SharedWrite("next", value);
}

auto Waits(const std::string& who) -> std::vector<Entry> {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	std::vector<Entry> out;
	for (const auto& [id, entry] : Entries) if (entry.state == State::Waiting && (entry.to.empty() || entry.to == who)) out.push_back(entry);
	return out;
}

auto Lost(std::uint32_t id) -> bool {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	const auto at = Entries.find(id);
	if (at == Entries.end() || at->second.state != State::Waiting) return false;
	Entry now = at->second;
	now.state = State::Here;
	now.to.clear();
	now.item.facts.when = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
	if (!Keep(now)) return false;
	Log("answer: " + std::to_string(id) + " " + NameOf(now.item) + " was lost, it is in the vault now, " + std::to_string(now.item.bytes.size()) + " bytes " + SkItemBytes::Hex(now.item.bytes));
	at->second = std::move(now);
	++Changes;
	return true;
}

auto Find(std::uint32_t id, Entry& entry) -> bool {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	const auto at = Entries.find(id);
	if (at == Entries.end()) return false;
	entry = at->second;
	return true;
}

void Drop(std::uint32_t id, const std::string& why) {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	const auto at = Entries.find(id);
	if (at == Entries.end()) return;
	Log("dropped: " + std::to_string(id) + " " + NameOf(at->second.item) + ", " + why + ". Its bytes were " + SkItemBytes::Hex(at->second.item.bytes));
	Remove(id);
	Entries.erase(at);
	++Changes;
}

// ---- the entries of Equip ------------------------------------------------------------------------------------------------------------------------

auto PackAsk(const Ask& ask) -> std::string {
	std::string out;
	Put(out, ask);
	return out;
}

auto EntryOf(const VaultIn::Piece& piece, Entry& entry) -> bool {
	std::vector<Item> one;
	if (!Unpack(piece.item, one) || one.size() != 1 || (piece.state == VaultIn::State::Waiting && piece.ask.size() < sizeof(Ask))) return false;
	entry       = {};
	entry.id    = piece.id;
	entry.state = static_cast<State>(piece.state);
	entry.to    = piece.to;
	entry.back  = piece.back;
	entry.item  = std::move(one[0]);
	if (entry.state == State::Waiting) std::memcpy(&entry.ask, piece.ask.data(), sizeof(Ask));
	return true;
}

void FileOpen() {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	const auto* const api  = Sv.context->GetApi();
	std::wstring      path;
	std::uint32_t     size = 0;
	if (D2RL::HasPluginApiField(api, D2RL::PluginApiGetStoragePathFieldEnd) && api->getStoragePath(Sv.context, D2RL::Storage::Kind::PluginData, nullptr, 0, &size) == D2RL::Storage::Result::BufferTooSmall && size > 1 && size < 32'768) {
		path.resize(size);
		if (api->getStoragePath(Sv.context, D2RL::Storage::Kind::PluginData, path.data(), size, &size) != D2RL::Storage::Result::Success) path.clear();
		else path = std::wstring(path.c_str()) + L"/armory.skvault";
	}
	FileDisk.At(path);
	File.Open();
	Log(path.empty() ? std::string("no folder for the file of the Armory's gear, nothing can be put in")
		: !File.Good() ? std::string("the file armory.skvault can not be read (damaged, or from a newer version). It is left alone, and Equip puts nothing into the vault") : "armory.skvault: " + std::to_string(File.All().size()) + " entries");
}

auto FileGood() -> bool {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	return File.Good();
}

auto Filed() -> std::vector<Entry> {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	std::vector<Entry> out;
	for (auto at = Entries.lower_bound(VaultIn::First); at != Entries.end(); ++at) out.push_back(at->second);
	return out;
}

auto FileStart(VaultIn::Comer comer, VaultIn::Sight& sight) -> std::vector<VaultIn::Decision> {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	File.Open();                                               // again: a backup can have been put back since the last game
	comer.mode = OpenMode;
	comer.now  = Now100();
	auto out   = VaultIn::AtStart(File, comer, sight);
	Reload();
	return out;
}

auto FileComing(std::uint32_t id) -> bool {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	const auto* const at = File.Find(id);
	return at != nullptr && at->state == VaultIn::State::Coming;
}

auto FileOf(const std::string& who) -> std::vector<Entry> {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	std::vector<Entry> out;
	for (const auto& piece : File.All()) if (Entry entry; piece.to == who && piece.state != VaultIn::State::Here && EntryOf(piece, entry)) out.push_back(std::move(entry));
	return out;
}

void FileDoubt(std::uint32_t id) {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	File.Doubt(id);
	Log("the number " + std::to_string(id) + " could not be written into the character's data");
}

void FileAlive() {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	if (!File.Good()) return;
	const auto began = std::chrono::steady_clock::now();
	const bool good  = File.Alive(Now100());
	const auto took  = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
	if (static bool told = false; (!good || took > 20) && !told) {
		told = true;
		Log("armory.skvault: " + std::string(good ? "a write took " + std::to_string(took) + " ms" : "could not be written"));
	}
}

auto PutIn(const Item& item, const std::string& who, VaultIn::Steps& steps, std::uint32_t& id, std::string& why, std::uint32_t again) -> VaultIn::Went {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	Entry entry;
	entry.item            = item;
	entry.item.facts.when = static_cast<std::uint64_t>(Now100() / VaultIn::Second);
	entry.to              = who;
	const auto went       = VaultIn::In(File, PieceOf(entry), Now100(), steps, id, why, again);
	Reload();
	return went;
}

auto PutBack(std::uint32_t id, VaultIn::Steps& steps) -> bool {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	const bool good = VaultIn::Back(File, id, steps);
	Reload();
	return good;
}

void TakeOut(std::uint32_t id) {
	{
		std::lock_guard<std::recursive_mutex> guard(Lock);
		if (std::find(Wanted.begin(), Wanted.end(), id) == Wanted.end()) Wanted.push_back(id);
	}
	if (Sv.threads->runOnGameThread(Sv.context, OnGame, nullptr) != D2RL::Threads::Result::Success) {
		std::lock_guard<std::recursive_mutex> guard(Lock);
		Wanted.clear();
		Tell("Vault: items can be taken out only in your own game.");
	}
}

void TakeAll(std::vector<VaultAll::One> list) {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	if (Many.On()) return;
	Many.Start(std::move(list));
	ManyLines = 0;
}

void TakeNext() {
	std::uint32_t id = 0;
	{
		std::lock_guard<std::recursive_mutex> guard(Lock);
		if (!Many.On() || Many.Asked()) return;
		id = Many.Next([](std::uint32_t one) {
			const auto at = Entries.find(one);
			return at != Entries.end() && at->second.state == State::Here;
		});
		if (id == 0) { ManyOver(); return; }
		if (std::find(Wanted.begin(), Wanted.end(), id) == Wanted.end()) Wanted.push_back(id);
	}
	if (Sv.threads->runOnGameThread(Sv.context, OnGame, nullptr) == D2RL::Threads::Result::Success) return;
	std::lock_guard<std::recursive_mutex> guard(Lock);
	std::erase(Wanted, id);
	Many.Answer(Went::Stop, "items can be taken out only in your own game");
	ManyOver();
}

void TakeNoMore() {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	if (!Many.On()) return;
	Many.End();
	ManyOver();                                              // one that is on its way is told first
}

void SetAnswer(const std::string& text) {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	Answer = text;
}

auto LastAnswer() -> std::string {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	return Answer;
}

}  // namespace Vault
