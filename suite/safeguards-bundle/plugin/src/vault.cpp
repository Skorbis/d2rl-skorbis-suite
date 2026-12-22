// Skorbis Safeguards Bundle - the vault: what is in it, and taking one out (see vault.h).
//
// One value per item in the loader's shared plugin data, so one bad value never costs the others. An item is the game's own bytes; we never
// change what it is. Taking out:
//   1. a copy of the bytes gets a free inventory cell as its place (the game's reader deletes an item without a word when its spot is taken)
//   2. the game's reader puts it on the character, and we look if it really lies there, with the same bytes
//   3. only then the entry is marked "out", with the character's name. The number of the entry goes into the character's own data, which the
//      loader saves together with the character. The next time he comes, a number that was saved ends the entry; without it (a crash before the
//      save) the item is in the vault again. So it is never lost and never there twice.

#include "sk_item_bytes.h"
#include "vault.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <map>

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
	return out + entry.to + Pack({entry.item});
}

auto UnpackEntry(const std::string& value, Entry& entry) -> bool {
	std::uint32_t state = 0, size = 0;
	if (value.size() < 8) return false;
	std::memcpy(&state, value.data(), 4);
	std::memcpy(&size, value.data() + 4, 4);
	if (state > 1 || size > MostText || value.size() < 8 + size) return false;
	std::vector<Item> one;
	if (!Unpack(value.substr(8 + size), one) || one.size() != 1) return false;
	entry.state = static_cast<State>(state);
	entry.to    = value.substr(8, size);
	entry.item  = std::move(one[0]);
	return true;
}

auto Keep(const Entry& entry) -> bool { return SharedWrite(KeyOf(entry.id), PackEntry(entry)); }

auto NextId() -> std::uint32_t {   // never the same number twice, also when the entry is gone
	std::string   value;
	std::uint32_t next = 1;
	if (SharedRead("next", value) && value.size() == 4) std::memcpy(&next, value.data(), 4);
	if (!Entries.empty()) next = (std::max)(next, Entries.rbegin()->first + 1);
	value.clear();
	Put(value, next + 1);
	return SharedWrite("next", value) ? next : 0;
}

auto NameOf(const Item& item) -> std::string { return WordsOf(item).name; }

// ---- taking one out: game thread ---------------------------------------------------------------------------------------------------------

struct Work { std::uint32_t id; D2RL::UnitHandle unit; D2RL::PlayerHandle player; std::string answer; };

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

auto ItemAt(D2RL::UnitHandle unit, int x, int y) -> D2RL::UnitHandle {
	Itm::ItemPlace place {};
	place.structSize = Itm::ItemPlaceSize;
	place.owner      = unit;
	place.container  = Itm::ItemContainer::Inventory;
	place.placement  = Itm::Placement::Exact;
	place.x          = static_cast<std::uint32_t>(x);
	place.y          = static_cast<std::uint32_t>(y);
	D2RL::UnitHandle item = D2RL::InvalidUnitHandle;
	return Sv.inventory->getItemAtPlace(Sv.context, &place, &item) == D2RL::Inventory::Result::Success ? item : D2RL::InvalidUnitHandle;
}

auto NativeOf(D2RL::UnitHandle unit) -> void* {
	void* found = nullptr;
	(void)Sv.units->withNativeUnit(Sv.context, unit, [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* u, void* user) noexcept { *static_cast<void**>(user) = u; }, &found);
	return found;
}

void MarkOut(Entry& entry) {
	entry.state = State::Out;
	entry.to    = Who();
	(void)Keep(entry);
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
		return;
	}
	const std::int64_t room = static_cast<std::int64_t>(limits.carried) - has;
	const auto         sum  = static_cast<std::uint32_t>((std::min)(room, static_cast<std::int64_t>(entry.item.facts.quantity)));
	if (room <= 0) {
		work.answer = "you can not carry more gold";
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
	work.answer = std::to_string(sum) + " gold taken out" + (rest > 0 ? ", " + std::to_string(rest) + " stay in the vault" : "");
}

void TakeItem(void* game, void* player, Entry& entry, Work& work) {
	const std::string  name = NameOf(entry.item);
	const Facts&       facts = entry.item.facts;
	std::string        bytes = SkItemBytes::WithoutOwner(entry.item.bytes);
	if (const std::string why = SkItemBytes::Check(Sv.context); !why.empty()) {
		work.answer = why + ", nothing can be taken out";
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
		return;
	}
	int fx = -1, fy = -1;
	for (int x = 0; x < grid.width && fx < 0; ++x) for (int y = 0; y < grid.height; ++y) if (grid.Free(x, y, w, h) && x < 16 && y < 16) { fx = x; fy = y; break; }
	if (fx < 0) {
		work.answer = "no room in your inventory for " + name + " (" + std::to_string(w) + " x " + std::to_string(h) + ")";
		return;
	}
	(void)SkItemBytes::WritePlace(bytes, {SkItemBytes::ModeStored, 0, fx, fy, SkItemBytes::PageInventory});
	int               used = 0;
	const std::string list = SkItemBytes::ListOfOne(bytes);
	const int         read = SkItemBytes::ReadUnitItems(Sv.context, game, player, list, &used, facts.version);
	const auto        item = ItemAt(work.unit, fx, fy);
	Itm::ItemInfo     info {};
	info.structSize = Itm::ItemInfoSize;
	if (item == D2RL::InvalidUnitHandle || Sv.items->getItemInfoForUnit(Sv.context, item, &info) != Itm::Result::Success || info.code != facts.code) {
		Log("take out " + std::to_string(entry.id) + " " + name + ": the game did not make it, reader result " + std::to_string(read) + ", read " + std::to_string(used) + " of " + std::to_string(list.size()) + ", cell " + std::to_string(fx) + "," + std::to_string(fy));
		work.answer = "the game does not take " + name + " now (is the mod it belongs to missing?), it stays in the vault";
		return;
	}
	std::string now;
	const bool  wrote = SkItemBytes::WriteOneItem(Sv.context, game, player, NativeOf(item), now);
	const bool  same  = wrote && SkItemBytes::Comparable(now) == SkItemBytes::Comparable(entry.item.bytes);
	Log("take out " + std::to_string(entry.id) + " " + name + " to " + std::to_string(fx) + "," + std::to_string(fy) + ": reader result " + std::to_string(read) + ", read " + std::to_string(used) + " of " + std::to_string(list.size())
		+ (same ? ", the same byte for byte" : ", DIFFERENT, stored " + SkItemBytes::Hex(entry.item.bytes) + " now " + SkItemBytes::Hex(now)));
	MarkOut(entry);   // it is there: from here on it counts as taken out
	// The player's side does not know the new item, and a charm does not count yet. The loader's own place step does both.
	D2RL::ItemHandle handle = D2RL::InvalidItemHandle;
	(void)Sv.units->toItemHandle(Sv.context, item, &handle);
	Itm::ExistingItemOperation op {};
	op.structSize       = Itm::ExistingItemOperationSize;
	op.kind             = Itm::ExistingItemOperationKind::Place;
	op.item             = handle;
	op.place.structSize = Itm::ItemPlaceSize;
	op.place.owner      = work.unit;
	op.place.container  = Itm::ItemContainer::Inventory;
	op.place.placement  = Itm::Placement::Exact;
	op.place.x          = static_cast<std::uint32_t>(fx);
	op.place.y          = static_cast<std::uint32_t>(fy);
	Itm::ExistingItemTransaction tx {};
	tx.structSize     = Itm::ExistingItemTransactionSize;
	tx.player         = work.player;
	tx.operationCount = 1;
	tx.operations     = &op;
	Itm::ExistingItemTransactionResult result {};
	result.structSize = Itm::ExistingItemTransactionResultSize;
	const auto placed = Sv.items->executeExistingItemTransaction(Sv.context, &tx, &result);
	const auto resent = Sv.inventory->resendInventory(Sv.context, work.player);
	Log("shown to the player: place " + std::to_string(static_cast<unsigned>(placed)) + ", resend " + std::to_string(static_cast<unsigned>(resent)));
	work.answer = name + " is in your inventory";
}

void __cdecl OnPlayer(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void* user) noexcept {
	auto& work = *static_cast<Work*>(user);
	try {
		std::lock_guard<std::recursive_mutex> guard(Lock);
		const auto at = Entries.find(work.id);
		if (at == Entries.end() || at->second.state != State::Here) work.answer = "there is no number " + std::to_string(work.id) + " in the vault";
		else if (at->second.item.facts.code == GoldCode) TakeGold(at->second, work);
		else TakeItem(game, player, at->second, work);
	} catch (...) {
		work.answer = "something went wrong, look into the log";
	}
}

void __cdecl OnGame(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::vector<std::uint32_t> ids;
		{
			std::lock_guard<std::recursive_mutex> guard(Lock);
			ids.swap(Wanted);
		}
		for (const auto id : ids) {
			Work work {id, D2RL::InvalidUnitHandle, D2RL::InvalidPlayerHandle, ""};
			if (!Running() || Sv.units->getLocalPlayer(Sv.context, &work.unit) != D2RL::Units::Result::Success
				|| Sv.units->toPlayerHandle(Sv.context, work.unit, &work.player) != D2RL::Units::Result::Success) work.answer = "items can be taken out only in your own game, a moment after its start";
			else (void)Sv.units->withNativePlayer(Sv.context, work.player, OnPlayer, &work);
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
	const std::string        start = "v." + mode + ".";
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
	for (const auto& key : keys) {
		std::string value;
		Entry       entry;
		entry.id = static_cast<std::uint32_t>(std::strtoul(key.c_str() + start.size(), nullptr, 16));
		if (entry.id != 0 && SharedRead(key, value) && UnpackEntry(value, entry)) Entries[entry.id] = std::move(entry);
		else ++Unreadable;   // from a newer version or damaged: never touched
	}
	++Changes;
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
			++Changes;
			Log("back: " + std::to_string(entry.id) + " " + NameOf(entry.item) + " was not saved with " + who + ", it is in the vault again");
		}
		++at;
	}
}

auto HasSeed(std::uint32_t code, std::uint32_t seed) -> bool {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	return seed != 0 && std::any_of(Entries.begin(), Entries.end(), [&](const auto& one) { return one.second.state == State::Here && one.second.item.facts.code == code && one.second.item.facts.generationSeed == seed; });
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

auto LastAnswer() -> std::string {
	std::lock_guard<std::recursive_mutex> guard(Lock);
	return Answer;
}

}  // namespace Vault
