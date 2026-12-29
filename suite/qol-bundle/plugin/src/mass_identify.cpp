// Skorbis QoL Bundle - Identify All: every item in the inventory and the cube at once, with scrolls from the tome.
//
// Started by the button (identify_button.cpp), the hotkey (Controls > Skorbis, default Shift+I), Shift + right click on a Tome of Identify or "skqol identify now". Items: the inventory, a
// Horadric Cube that lies there, and the personal stash while it is on the screen. Scrolls: first the Tomes of Identify in the inventory, then loose
// Scrolls of Identify there. At pickup: an item of a chosen quality is identified as soon as it lies in the inventory, with the same scrolls.
//
// One scroll per item, exactly. The items and the scrolls go into ONE item transaction of the loader (all or nothing); when it is refused, one item
// at a time, and a tome or scroll that is refused makes room for the next one. When it is not sure what a step did, nothing more is changed; the answer
// for the player always comes from a new look at the items. Two things the transaction can not do, so they are undone by hand when the other half fails:
//   the last scroll of a tome  a transaction must leave one, so the count (item stat 70) is set to 0 first and put back if the items were refused.
//                              The tome stays in the inventory, empty, as in the game.
//   loose scrolls              they are used up in a second transaction; if that is refused the items become unidentified again.
// What the game does besides (Chronicle, sound): identify_game.cpp. The answer is a chat line, or a line at the button (identify_notice.cpp).
// Only on the host: single player and the host of a TCP/IP game. The loader can not change items in the shared stash. SDK only in this file.

#include "identify.h"
#include "first_clicks.h"
#include "pointer_item.h"
#include "settings_model.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

namespace Act = D2RL::ItemInteractions;
namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;

constexpr const char*   Sect         = "mass_identify";
constexpr std::uint32_t TomeCode     = Itm::MakeItemCode("ibk");
constexpr std::uint32_t ScrollCode   = Itm::MakeItemCode("isc");
constexpr std::uint32_t CubeCode     = Itm::MakeItemCode("box");
constexpr std::uint32_t StatQuantity = 70;

// the items with a quest in the game's tables: never touched
constexpr std::uint32_t QuestCodes[] = {
	Itm::MakeItemCode("d33"), Itm::MakeItemCode("g33"), Itm::MakeItemCode("leg"), Itm::MakeItemCode("hdm"), Itm::MakeItemCode("hfh"), Itm::MakeItemCode("hst"),
	Itm::MakeItemCode("msf"), Itm::MakeItemCode("qf1"), Itm::MakeItemCode("qf2"), Itm::MakeItemCode("vip"), Itm::MakeItemCode("bks"), Itm::MakeItemCode("bkd"),
	Itm::MakeItemCode("luv"), Itm::MakeItemCode("xyz"), Itm::MakeItemCode("j34"), Itm::MakeItemCode("g34"), Itm::MakeItemCode("bbb"), Itm::MakeItemCode("box"),
	Itm::MakeItemCode("tr1"), Itm::MakeItemCode("mss"), Itm::MakeItemCode("ass"), Itm::MakeItemCode("qey"), Itm::MakeItemCode("qhr"), Itm::MakeItemCode("qbr"),
	Itm::MakeItemCode("ice"), Itm::MakeItemCode("tr2"),
};

struct QualityKey { Itm::Quality quality; const char* key; const char* name; };
constexpr QualityKey Qualities[] = {
	{Itm::Quality::Magic, "pickup_magic", "Magic"},    {Itm::Quality::Rare, "pickup_rare", "Rare"},          {Itm::Quality::Set, "pickup_set", "Set"},
	{Itm::Quality::Unique, "pickup_unique", "Unique"}, {Itm::Quality::Crafted, "pickup_crafted", "Crafted"},
};
constexpr auto Bit(Itm::Quality quality) -> std::uint32_t { return 1U << static_cast<std::uint32_t>(quality); }

const D2RL::PluginContext*          Ctx       = nullptr;
const D2RL::InventoryService*       Inventory = nullptr;
const D2RL::ItemService*            ItemSvc   = nullptr;
const D2RL::UnitService*            Units     = nullptr;
const D2RL::StatService*            Stats     = nullptr;
const D2RL::ItemInteractionService* Actions   = nullptr;
const D2RL::InputService*           Input     = nullptr;
const D2RL::ChatCommandService*     Chat      = nullptr;   // null = the answers are only in the log
D2RL::Input::ActionHandle           Action    = D2RL::Input::InvalidHandle;

const char*                NotReady = "not started";       // nullptr = ready
bool                       PickupReady = false;
std::atomic<std::uint32_t> PickupMask {0};                 // the qualities to identify at pickup, 0 = off

auto On() noexcept -> bool { return NotReady == nullptr && CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }

void Tell(const std::string& text, bool chat = true) {   // UI thread: the log + a line at the button or in the chat; chat = false: not there
	Ctx->LogInfo(("Identify All: " + text).c_str());
	if (!IdentifyNotice(text) && chat && Chat != nullptr) (void)Chat->postLocalLine(Ctx, text.c_str());
}
auto Count(std::size_t n, const char* one, const char* many) -> std::string { return std::to_string(n) + " " + (n == 1 ? one : many); }

// ---- what is there? (UI thread = the player's view, game thread = the host's items) ----------------------------------------------------------------

struct Seen { D2RL::ItemHandle item; D2RL::UnitHandle unit; std::uint32_t code; Itm::ItemContainer container; Itm::Quality quality; std::int32_t quantity; std::uint32_t flags; bool identified; };
struct Tome { D2RL::ItemHandle item; D2RL::UnitHandle unit; std::int32_t count; std::uint32_t targeting; bool bad = false; };   // bad = the loader refused to change it
struct Bag {
	std::vector<Seen>             items;    // to identify: inventory, cube, stash
	std::vector<Tome>             tomes;
	std::vector<D2RL::ItemHandle> loose;    // Scrolls of Identify
	std::size_t                   shared = 0;   // unidentified ones in the shared stash
	auto Scrolls() const -> std::size_t {
		std::size_t n = loose.size();
		for (const auto& t : tomes) n += static_cast<std::size_t>((std::max)(t.count, 0));
		return n;
	}
};

auto Wanted(const Seen& s) -> bool {
	return !s.identified && std::any_of(std::begin(Qualities), std::end(Qualities), [&](const QualityKey& q) { return q.quality == s.quality; })
		&& std::find(std::begin(QuestCodes), std::end(QuestCodes), s.code) == std::end(QuestCodes);
}

auto ScrollsIn(D2RL::UnitHandle tome, std::int32_t fallback) -> std::int32_t {
	std::int32_t n = 0;
	return Stats->readStat(Ctx, tome, StatQuantity, 0, D2RL::Stats::ValueKind::Base, &n) == D2RL::Stats::Result::Success ? n : fallback;
}

auto MakeSeen(const Itm::ItemInfo& i) -> Seen { return {i.handle, i.unit, i.code, i.container, i.quality, i.quantity, i.nativeFlags, (i.stateFlags & Itm::ItemStateIdentified) != 0}; }

auto __cdecl CollectItem(const D2RL::PluginContext*, const Itm::ItemInfo* item, void* userData) noexcept -> Inv::IterationAction {
	try {
		static_cast<std::vector<Seen>*>(userData)->push_back(MakeSeen(*item));
	} catch (...) {
		return Inv::IterationAction::Stop;
	}
	return Inv::IterationAction::Continue;
}

auto Look(D2RL::PlayerHandle player, bool withStash, Bag& bag) -> bool {
	const Inv::ItemFilter filter {
		.structSize    = Inv::ItemFilterSize,
		.flags         = 0,
		.containerMask = Itm::ContainerBit(Itm::ItemContainer::Inventory) | Itm::ContainerBit(Itm::ItemContainer::Cube)
			| Itm::ContainerBit(Itm::ItemContainer::PersonalStash) | Itm::ContainerBit(Itm::ItemContainer::SharedStash),
		.reserved      = 0,
	};
	std::vector<Seen> all;
	if (Inventory->forEachInventoryItem(Ctx, player, &filter, CollectItem, &all) != Inv::Result::Success) return false;
	bool cubeHere = false;
	for (const auto& s : all) cubeHere = cubeHere || (s.code == CubeCode && s.container == Itm::ItemContainer::Inventory);
	const auto add = [&](Itm::ItemContainer from) { for (const auto& s : all) if (s.container == from && Wanted(s)) bag.items.push_back(s); };
	add(Itm::ItemContainer::Inventory);   // with too few scrolls the inventory comes first
	if (cubeHere) add(Itm::ItemContainer::Cube);
	if (withStash) add(Itm::ItemContainer::PersonalStash);
	for (const auto& s : all) {
		if (s.container == Itm::ItemContainer::SharedStash && Wanted(s)) ++bag.shared;
		if (s.container != Itm::ItemContainer::Inventory) continue;
		if (s.code == TomeCode) bag.tomes.push_back({s.item, s.unit, ScrollsIn(s.unit, s.quantity), s.flags & (Itm::ItemFlagTarget | Itm::ItemFlagTargeting)});
		else if (s.code == ScrollCode) bag.loose.push_back(s.item);
	}
	return true;
}

// ---- identify (game thread of the host) ------------------------------------------------------------------------------------------------------------

auto IdentifyOp(D2RL::ItemHandle item, bool identified) -> Itm::ExistingItemOperation {
	Itm::ExistingItemOperation op {};
	op.structSize      = Itm::ExistingItemOperationSize;
	op.kind            = Itm::ExistingItemOperationKind::Edit;
	op.item            = item;
	op.edit.fields     = Itm::EditFieldBit(Itm::EditField::Identified);
	op.edit.stateFlags = identified ? Itm::ItemStateIdentified : 0;
	return op;
}

// The loader's answer; failed = the operation it names, NoFailedOperation if none.
auto Commit(D2RL::PlayerHandle player, const std::vector<Itm::ExistingItemOperation>& ops, std::uint32_t& failed) noexcept -> Itm::Result {
	const Itm::ExistingItemTransaction tx {Itm::ExistingItemTransactionSize, 0, player, static_cast<std::uint32_t>(ops.size()), 0, ops.data()};
	Itm::ExistingItemTransactionResult result {};
	result.structSize   = Itm::ExistingItemTransactionResultSize;
	result.failureIndex = Itm::NoFailedOperation;
	const auto r = ItemSvc->executeExistingItemTransaction(Ctx, &tx, &result);
	failed = result.failureIndex;
	return r;
}

enum class Is { Unidentified, Identified, Gone, Unknown };
auto Check(D2RL::ItemHandle item) noexcept -> Is {
	Itm::ItemInfo info {};
	info.structSize = Itm::ItemInfoSize;
	switch (ItemSvc->getItemInfo(Ctx, item, &info)) {
	case Itm::Result::Success:     return (info.stateFlags & Itm::ItemStateIdentified) != 0 ? Is::Identified : Is::Unidentified;
	case Itm::Result::StaleHandle:
	case Itm::Result::NotFound:    return Is::Gone;
	default:                       return Is::Unknown;
	}
}

enum class Fault { None, Item, Scrolls };   // what a refused step was about
struct Work {
	D2RL::PlayerHandle            player = D2RL::InvalidPlayerHandle;
	std::vector<D2RL::ItemHandle> items;            // still to do
	std::vector<Tome>             tomes;
	std::vector<D2RL::ItemHandle> loose;
	std::size_t                   done = 0;
	bool                          sound = false;    // with the sound of identifying
	bool                          emptied = false;  // a tome's count was set by hand: the player's PC must be told
	bool                          stop = false;     // it is not sure what the last step did: nothing more is changed
	Fault                         fault = Fault::None;
	Itm::Result                   refused = Itm::Result::Success;   // the last refusal
};

void Stop(Work& w, const char* why) noexcept {
	w.stop = true;
	Ctx->LogInfo(why);
}

// true = the tome is at 0 now. An answer other than "done" is not trusted: the count itself is looked at.
auto Empty(Work& w, const Tome& tome) noexcept -> bool {
	const bool set = Stats->setStat(Ctx, tome.unit, StatQuantity, 0, 0) == D2RL::Stats::Result::Success;
	const auto now = set ? 0 : ScrollsIn(tome.unit, -1);
	if (now == tome.count) return false;   // refused
	w.emptied = true;
	if (now == 0) return true;
	(void)Stats->setStat(Ctx, tome.unit, StatQuantity, 0, tome.count);
	Stop(w, "Identify All: the scrolls of a tome could not be read after a change - stopped.");
	return false;
}
void PutBack(Work& w, const Tome& tome) noexcept {
	if (Stats->setStat(Ctx, tome.unit, StatQuantity, 0, tome.count) != D2RL::Stats::Result::Success && ScrollsIn(tome.unit, -1) != tome.count)
		Stop(w, "Identify All: the scrolls could not be put back into the tome - stopped.");
}

// Identifies the first items of the list, as many as the tomes have scrolls for: all of them or none. Returns how many. only = just this tome.
constexpr std::size_t EveryTome = static_cast<std::size_t>(-1);
auto FromTomes(Work& w, const std::vector<D2RL::ItemHandle>& items, std::size_t only) -> std::size_t {
	std::vector<Itm::ExistingItemOperation> ops;
	std::vector<std::int32_t>               taken(w.tomes.size(), 0);
	std::vector<std::size_t>                empty;
	ops.reserve(items.size() + w.tomes.size());   // nothing may throw once a count is changed
	empty.reserve(w.tomes.size());
	w.fault = Fault::None;
	const auto wanted = static_cast<std::int32_t>((std::min)(items.size(), static_cast<std::size_t>(Itm::MaxExistingItemOperations) - w.tomes.size()));
	std::int32_t covered = 0;
	for (std::size_t i = 0; i < w.tomes.size() && covered < wanted && !w.stop; ++i) {
		const Tome& tome = w.tomes[i];
		std::int32_t take = (std::min)(wanted - covered, tome.count);
		if (take <= 0 || tome.bad || (only != EveryTome && only != i)) continue;
		if (take == tome.count) {
			if (Empty(w, tome)) empty.push_back(i);
			else --take;   // the last scroll stays in the tome
		}
		if (take > 0 && take < tome.count) {
			Itm::ExistingItemOperation op {};
			op.structSize     = Itm::ExistingItemOperationSize;
			op.kind           = Itm::ExistingItemOperationKind::Debit;
			op.item           = tome.item;
			op.debit.quantity = static_cast<std::uint32_t>(take);
			ops.push_back(op);
		}
		taken[i] = take;
		covered += take;
	}
	const auto undo = [&]() noexcept { for (const auto i : empty) PutBack(w, w.tomes[i]); };
	if (w.stop) { undo(); return 0; }
	if (covered == 0) { w.fault = Fault::Scrolls; return 0; }
	const std::size_t debits = ops.size(), n = static_cast<std::size_t>(covered);
	for (std::size_t i = 0; i < n; ++i) ops.push_back(IdentifyOp(items[i], true));
	std::uint32_t failed = Itm::NoFailedOperation;
	if (const auto r = Commit(w.player, ops, failed); r != Itm::Result::Success) {
		w.refused = r;
		// some answers can come after the change: look at the items and the tomes
		std::size_t changed = 0;
		for (std::size_t i = 0; i < n; ++i) changed += Check(items[i]) == Is::Unidentified ? 0U : 1U;
		for (std::size_t i = 0; i < taken.size(); ++i) {
			const bool byHand = std::find(empty.begin(), empty.end(), i) != empty.end();
			if (taken[i] > 0 && !byHand && ScrollsIn(w.tomes[i].unit, -1) != w.tomes[i].count) ++changed;
		}
		if (changed == 0) undo();
		if (changed > 0 || r == Itm::Result::CallbackFault) Stop(w, changed > 0 ? "Identify All: the loader reported an error, but something was changed - stopped." : "Identify All: the loader reported an error, nothing was changed - stopped.");
		if (failed != Itm::NoFailedOperation) w.fault = failed < debits ? Fault::Scrolls : Fault::Item;
		return 0;
	}
	for (std::size_t i = 0; i < w.tomes.size(); ++i) w.tomes[i].count -= taken[i];
	return n;
}

// The same with loose scrolls: the items first, then a scroll for each; scrolls refused = the items go back.
auto FromLoose(Work& w, const std::vector<D2RL::ItemHandle>& items) -> std::size_t {
	const std::size_t n = (std::min)({items.size(), w.loose.size(), static_cast<std::size_t>(Itm::MaxTransactionInputs)});
	w.fault = Fault::None;
	if (n == 0) return 0;
	std::vector<Itm::ExistingItemOperation> there, back;
	std::vector<Itm::TransactionInput>      scrolls;
	for (std::size_t i = 0; i < n; ++i) {
		there.push_back(IdentifyOp(items[i], true));
		back.push_back(IdentifyOp(items[i], false));
		scrolls.push_back({w.loose[i], 1, Itm::SocketedItemPolicy::RejectIfNotEmpty});
	}
	std::uint32_t failed = Itm::NoFailedOperation;
	if (const auto r = Commit(w.player, there, failed); r != Itm::Result::Success) {
		w.refused = r;
		w.fault   = Fault::Item;
		std::size_t identified = 0, open = 0;
		for (const auto& op : there) {
			const Is now = Check(op.item);
			identified += now == Is::Identified ? 1U : 0U;
			open += now == Is::Unidentified ? 1U : 0U;
		}
		if (open == n && r != Itm::Result::CallbackFault) return 0;
		Stop(w, "Identify All: the loader reported an error - no more items after this step.");
		if (identified != n) return 0;   // all of them were identified after all: they still need their scrolls
	}
	Itm::Transaction use {};
	use.structSize = Itm::TransactionSize;
	use.player     = w.player;
	use.inputCount = static_cast<std::uint32_t>(n);
	use.inputs     = scrolls.data();
	Itm::TransactionResult result {};
	result.structSize = Itm::TransactionResultSize;
	if (const auto r = ItemSvc->executeTransaction(Ctx, &use, &result); r != Itm::Result::Success) {
		w.refused = r;
		w.fault   = Fault::Scrolls;
		std::size_t left = 0;
		for (const auto& s : scrolls) if (const Is now = Check(s.item); now != Is::Gone && now != Is::Unknown) ++left;
		if (left < n || r == Itm::Result::CallbackFault) Stop(w, "Identify All: the loader reported an error for the scrolls - stopped.");
		if (left == n && Commit(w.player, back, failed) != Itm::Result::Success) Stop(w, "Identify All: the scrolls were refused, but the items could not be changed back - stopped.");
		return 0;
	}
	w.loose.erase(w.loose.begin(), w.loose.begin() + static_cast<std::ptrdiff_t>(n));
	return n;
}

// One item after the whole list was refused: a tome or a scroll that is refused is left out, the next one is tried.
auto OneFromTomes(Work& w, D2RL::ItemHandle item) -> bool {
	for (std::size_t i = 0; i < w.tomes.size() && !w.stop; ++i) {
		if (w.tomes[i].bad || w.tomes[i].count <= 0) continue;
		if (FromTomes(w, {item}, i) == 1) return true;
		if (w.fault == Fault::Item) return false;
		if (w.fault == Fault::Scrolls) w.tomes[i].bad = true;
	}
	return false;
}
auto OneFromLoose(Work& w, D2RL::ItemHandle item) -> bool {
	while (!w.stop && !w.loose.empty()) {
		if (FromLoose(w, {item}) == 1) return true;
		if (w.fault == Fault::Item) return false;
		w.loose.erase(w.loose.begin());
	}
	return false;
}

// Everything w.items asks for, as far as the scrolls go. Afterwards done, items (= not identified), tomes and loose are what the game really has.
void Identify(Work& w) {
	const auto all = w.items;
	std::vector<Identified> before, after;
	for (const auto item : all) {
		Itm::ItemInfo info {};
		info.structSize = Itm::ItemInfoSize;
		if (ItemSvc->getItemInfo(Ctx, item, &info) == Itm::Result::Success && (info.stateFlags & Itm::ItemStateIdentified) == 0) before.push_back({item, info.nativeFlags});
	}
	const auto with = [&w](auto together, auto one) {
		while (!w.stop && !w.items.empty()) {
			const std::size_t n = together(w.items);
			if (n == 0) break;
			w.items.erase(w.items.begin(), w.items.begin() + static_cast<std::ptrdiff_t>(n));
		}
		std::vector<D2RL::ItemHandle> left;
		for (const auto item : w.items) if (!one(item)) left.push_back(item);
		w.items.swap(left);
	};
	with([&w](const auto& items) { return FromTomes(w, items, EveryTome); }, [&w](D2RL::ItemHandle item) { return OneFromTomes(w, item); });
	with([&w](const auto& items) { return FromLoose(w, items); }, [&w](D2RL::ItemHandle item) { return OneFromLoose(w, item); });
	if (w.emptied) {
		if (const auto r = Inventory->resendInventory(Ctx, w.player); r != Inv::Result::Success)
			Ctx->LogInfo(("Identify All: the empty tome could not be shown at once (result " + std::to_string(static_cast<unsigned>(r)) + ").").c_str());
	}
	w.items.clear();
	for (const auto item : all) if (Check(item) != Is::Identified) w.items.push_back(item);
	w.done = all.size() - w.items.size();
	for (const auto& b : before) if (Check(b.item) == Is::Identified) after.push_back(b);
	IdentifyGameFinish(w.player, after, w.sound);
	if (Bag now; Look(w.player, false, now)) {
		w.tomes = now.tomes;
		w.loose = now.loose;
	}
}

// ---- button, hotkey, console ------------------------------------------------------------------------------------------------------------------------

struct Job {
	bool        stash = false, sharedPage = false;   // what is on the screen: the personal stash, a page of the shared one
	const char* stopped = nullptr;
	std::size_t done = 0, left = 0, inTomes = 0, loose = 0, shared = 0;   // the scrolls that are left: in the tomes, loose in the inventory
	bool        tome = false;
	Itm::Result refused = Itm::Result::Success;
};
std::mutex                 JobLock;
Job                        Now;
std::atomic<std::uint64_t> Busy {0};   // when the running one started, 0 = none

// the number on the tome is the one the player sees, so loose scrolls have a number of their own
auto ScrollsLeft(const Job& job) -> std::string {
	if (!job.tome) return Count(job.loose, "scroll", "scrolls") + " left.";
	return Count(job.inTomes, "scroll", "scrolls") + " left in the tome" + (job.loose > 0 ? " + " + std::to_string(job.loose) + " loose." : ".");
}

void __cdecl Report(const D2RL::PluginContext*, void*) noexcept {
	try {
		Job job;
		{
			std::lock_guard<std::mutex> guard(JobLock);
			job = Now;
		}
		Busy.store(0);
		if (job.stopped != nullptr) { Tell(job.stopped); return; }
		std::string text;
		if (job.done > 0) text = Count(job.done, "item", "items") + " identified, " + ScrollsLeft(job);
		if (job.left > 0 && job.inTomes + job.loose == 0) text += (text.empty() ? "" : " ") + Count(job.left, "item needs", "items need") + " a Scroll of Identify.";
		else if (job.left > 0) text += (text.empty() ? "" : " ") + Count(job.left, "item", "items") + " could not be identified.";
		if (text.empty()) text = "Nothing to identify.";
		if (job.sharedPage && job.shared > 0) text += " Items in the shared stash stay unidentified: take them out first.";
		Tell(text);
		if (job.refused != Itm::Result::Success) Ctx->LogInfo(("Identify All: the loader refused a step (result " + std::to_string(static_cast<unsigned>(job.refused)) + ").").c_str());
	} catch (...) {
		Busy.store(0);
	}
}

void __cdecl RunOnGame(const D2RL::PluginContext*, void*) noexcept {
	Job job;
	{
		std::lock_guard<std::mutex> guard(JobLock);
		job = Now;
	}
	Work w;
	try {
		Bag bag;
		D2RL::ItemHandle hand = D2RL::InvalidItemHandle;
		if (Inventory->getLocalPlayer(Ctx, &w.player) != Inv::Result::Success || !Look(w.player, job.stash, bag)) job.stopped = "Your items could not be read.";
		else if (Inventory->getCursorItem(Ctx, w.player, &hand) != Inv::Result::NotFound) job.stopped = "Put the item in your hand down first.";
		else {
			for (const auto& s : bag.items) w.items.push_back(s.item);
			w.tomes = bag.tomes;
			w.loose = bag.loose;
			w.sound    = true;
			job.shared = bag.shared;
			Identify(w);
		}
	} catch (...) {
		job.stopped = "Something went wrong, look into the log.";
		Ctx->LogInfo("Identify All: stopped by an internal error.");
	}
	job.done    = w.done;
	job.left    = w.items.size();
	job.loose   = w.loose.size();
	job.tome    = !w.tomes.empty();
	job.inTomes = 0;
	for (const auto& t : w.tomes) job.inTomes += static_cast<std::size_t>((std::max)(t.count, 0));
	job.refused = w.refused;
	{
		std::lock_guard<std::mutex> guard(JobLock);
		Now = job;
	}
	if (Threads->runOnUiThread(Ctx, Report, nullptr) != D2RL::Threads::Result::Success) Busy.store(0);
}

auto View() -> D2RL::Panels::ContainerView {
	D2RL::Panels::ContainerView view {};
	view.structSize = D2RL::Panels::ContainerViewSize;
	if (Panels->getContainerView(Ctx, &view) != D2RL::Panels::Result::Success) view.kind = D2RL::Panels::ContainerKind::None;
	return view;
}

// what the player has to do first, nullptr = nothing
auto CloseFirst() -> const char* {
	using P = D2RL::Panels::StockPanel;
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	if (Panels->getUiState(Ctx, &state) != D2RL::Panels::Result::Success) return nullptr;   // DepositBlocker says so
	const auto open = [&](P panel) { return (state.openStockPanels & (1ULL << static_cast<std::uint32_t>(panel))) != 0; };
	if (open(P::Vendor)) return "Close the vendor first.";
	if (open(P::Trade)) return "Finish the trade first.";
	if (open(P::Imbue) || open(P::ScrollOfInifuss)) return "Close this window first.";
	return (state.flags & D2RL::Panels::UiNpcDialogOpen) != 0 ? "Finish the talk first." : nullptr;
}

void Start(const char* source) {
	if (!On()) return;
	const std::uint64_t now = NowMs(), since = Busy.load();
	if (since != 0 && now - since < 10000) return;   // one is going on
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success) return;
	if (const char* first = CloseFirst(); first != nullptr) { Tell(first, false); return; }
	if (const char* why = DepositBlocker(std::strcmp(source, "console") == 0); why != nullptr) {
		Ctx->LogInfo((std::string("Identify All: (") + source + ") refused - " + why + ".").c_str());
		return;
	}
	D2RL::ItemHandle hand = D2RL::InvalidItemHandle;
	if (Inventory->getCursorItem(Ctx, player, &hand) != Inv::Result::NotFound) { Tell("Put the item in your hand down first."); return; }
	const auto view = View();
	{
		std::lock_guard<std::mutex> guard(JobLock);
		Now            = {};
		Now.stash      = view.kind == D2RL::Panels::ContainerKind::PersonalStash;
		Now.sharedPage = view.kind == D2RL::Panels::ContainerKind::SharedStash;
	}
	Busy.store(now);
	const auto r = Threads->runOnGameThread(Ctx, RunOnGame, nullptr);
	if (r == D2RL::Threads::Result::Success) return;
	Busy.store(0);
	Tell(r == D2RL::Threads::Result::Unavailable ? "Identify All works only in your own game, not as a guest." : "Identify All: the game is busy, try again.");
}

void __cdecl StartOnUi(const D2RL::PluginContext*, void* userData) noexcept {
	try {
		Start(static_cast<const char*>(userData));
	} catch (...) {
		Busy.store(0);
		Ctx->LogInfo("Identify All: stopped by an internal error.");
	}
}

auto __cdecl OnAction(const D2RL::PluginContext*, const D2RL::Input::ActionEvent* event, void*) noexcept -> D2RL::Input::ActionResult {
	if (event == nullptr || event->action != Action || event->kind != D2RL::Input::ActionEventKind::Pressed) return D2RL::Input::ActionResult::Ignored;
	return MassIdentifyRequest("hotkey") ? D2RL::Input::ActionResult::Handled : D2RL::Input::ActionResult::Ignored;
}

// ---- Shift + right click on a Tome of Identify in the inventory (UI thread, before the game's windows) ---------------------------------------------------

bool TomeClick = false;   // it works: only while Identify All is on

auto __cdecl OnTomeClick(const D2RL::PluginContext*, D2RL::Input::InputEvent* event, void*) noexcept -> D2RL::Input::InputEventResult {
	using R = D2RL::Input::InputEventResult;
	using K = D2RL::Input::InputEventKind;
	using M = D2RL::Input::ModifierState;
	static bool taken = false;   // the button is down since a click of ours: its release is ours too
	if (event == nullptr || event->code != static_cast<std::uint32_t>(D2RL::Input::MouseButton::Right)) return R::Native;
	if (event->kind != K::Down) {
		const bool ours = taken;
		if (event->kind == K::Up || event->kind == K::Cancel) taken = false;
		return ours ? R::Consume : R::Native;
	}
	taken = false;
	const auto held = [event](M a, M b) { return (event->modifiers & (static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b))) != 0; };
	if (!held(M::LeftShift, M::RightShift) || held(M::LeftControl, M::RightControl) || held(M::LeftAlt, M::RightAlt)) return R::Native;
	Itm::ItemInfo item {};
	if (!On() || !SkItemUnderPointer(Ctx, Widgets, ItemSvc, item) || item.code != TomeCode || item.container != Itm::ItemContainer::Inventory) return R::Native;
	taken = MassIdentifyRequest("tome");
	return taken ? R::Consume : R::Native;
}

void ListenToTome(bool on) noexcept {
	if (!D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceGetUiFocusFieldEnd) || on == TomeClick) return;
	const bool taken = FirstClicks(Ctx, FirstClicksOf::Tome, on ? OnTomeClick : nullptr);
	if (!taken) Ctx->LogInfo("Identify All: D2RLoader did not take the listener for clicks on the tome.");
	TomeClick = on && taken;
}

// ---- at pickup (game thread of the host) -------------------------------------------------------------------------------------------------------------

struct Picked { D2RL::UnitHandle item, player; };
std::mutex          PickLock;
std::vector<Picked> Pending;             // picked up, not yet dealt with (it may still be on the cursor)

void __cdecl PickedOnGame(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::vector<Picked> picked;
		{
			std::lock_guard<std::mutex> guard(PickLock);
			picked.swap(Pending);
		}
		Work w;
		D2RL::UnitHandle local = D2RL::InvalidUnitHandle;
		if (picked.empty() || Inventory->getLocalPlayer(Ctx, &w.player) != Inv::Result::Success || Units->handleFromPlayer(Ctx, w.player, &local) != D2RL::Units::Result::Success) return;
		const std::uint32_t mask = PickupMask.load();
		for (const auto& p : picked) {
			Itm::ItemInfo info {};
			info.structSize = Itm::ItemInfoSize;
			D2RL::ItemHandle item = D2RL::InvalidItemHandle;
			if (p.player != local || Units->toItemHandle(Ctx, p.item, &item) != D2RL::Units::Result::Success || ItemSvc->getItemInfo(Ctx, item, &info) != Itm::Result::Success) continue;
			if (!Wanted(MakeSeen(info)) || (mask & Bit(info.quality)) == 0) continue;
			if (info.container == Itm::ItemContainer::Cursor) {   // look again when it moves
				std::lock_guard<std::mutex> guard(PickLock);
				Pending.push_back(p);
			} else if (info.container == Itm::ItemContainer::Inventory || info.container == Itm::ItemContainer::Cube) w.items.push_back(item);
		}
		if (w.items.empty()) return;
		Bag bag;
		if (!Look(w.player, false, bag)) return;
		w.tomes = bag.tomes;
		w.loose = bag.loose;
		Identify(w);
		std::string line = "Identify at pickup: " + std::to_string(w.done) + " identified";
		if (!w.items.empty()) line += ", " + std::to_string(w.items.size()) + " not (" + (w.refused == Itm::Result::Success ? std::string("no scroll") : "result " + std::to_string(static_cast<unsigned>(w.refused))) + ")";
		Ctx->LogInfo((line + ".").c_str());
	} catch (...) {
		Ctx->LogInfo("Identify at pickup: an item could not be handled.");
	}
}

void __cdecl OnItemChange(const D2RL::PluginContext*, const Act::ItemChangeEvent* event, void*) noexcept {
	if (event == nullptr || PickupMask.load() == 0) return;
	try {
		std::lock_guard<std::mutex> guard(PickLock);
		const bool known = std::any_of(Pending.begin(), Pending.end(), [&](const Picked& p) { return p.item == event->item; });
		if (event->kind == Act::ItemChangeKind::PickedUp && !known) {
			if (Pending.size() >= 64) Pending.erase(Pending.begin());
			Pending.push_back({event->item, event->player});
		} else if (!known) return;   // a move of an item we are not waiting for
	} catch (...) {
		return;
	}
	// Not inside the game's own item change: in the next game update. One call for each change and no "queued" flag: the loader throws the call away
	// when the game ends, and the flag would stay.
	(void)Threads->runOnGameThread(Ctx, PickedOnGame, nullptr);
}

// ---- "skqol identify": lists, changes nothing ------------------------------------------------------------------------------------------------------------

std::string HostLine;   // under JobLock

void Say(const std::string& text) {
	Ctx->WriteConsoleMessage(text.c_str());
	Ctx->LogInfo(text.c_str());
}

auto ScrollText(const Bag& bag) -> std::string {
	std::string text = Count(bag.Scrolls(), "scroll", "scrolls") + " (";
	if (bag.tomes.empty()) text += "no tome, ";
	for (const auto& t : bag.tomes) text += "tome " + std::to_string(t.count) + (t.targeting != 0 ? " with target flags " + std::to_string(t.targeting) : "") + ", ";
	return text + "loose " + std::to_string(bag.loose.size()) + ")";
}

void __cdecl SayHostLine(const D2RL::PluginContext*, void*) noexcept {
	try {
		std::lock_guard<std::mutex> guard(JobLock);
		Say(HostLine);
	} catch (...) {
	}
}

void __cdecl CheckOnGame(const D2RL::PluginContext*, void* withStash) noexcept {
	try {
		Bag bag;
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		const bool ok = Inventory->getLocalPlayer(Ctx, &player) == Inv::Result::Success && Look(player, withStash != nullptr, bag);
		std::lock_guard<std::mutex> guard(JobLock);
		HostLine = ok ? "  The host counts " + Count(bag.items.size(), "item", "items") + " and " + ScrollText(bag) + "." : "  The host's items could not be read.";
	} catch (...) {
		return;
	}
	(void)Threads->runOnUiThread(Ctx, SayHostLine, nullptr);
}

void __cdecl CheckOnUi(const D2RL::PluginContext*, void*) noexcept {
	try {
		Say(MassIdentifyStatus());
		if (NotReady != nullptr) return;
		Bag bag;
		D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
		const auto view = View();
		const bool stash = view.kind == D2RL::Panels::ContainerKind::PersonalStash;
		if (Inventory->getLocalPlayer(Ctx, &player) != Inv::Result::Success || !Look(player, stash, bag)) { Say("Identify check: not in a game."); return; }
		D2RL::ItemHandle hand = D2RL::InvalidItemHandle;
		const char* why = CloseFirst();
		if (why == nullptr) why = DepositBlocker(true);
		Say("Identify check: " + ScrollText(bag) + ", cursor " + (Inventory->getCursorItem(Ctx, player, &hand) == Inv::Result::NotFound ? "empty" : "holds an item") + ", "
			+ (why != nullptr ? why : "nothing in the way") + ", personal stash " + (stash ? "on the screen" : "not on the screen") + ", " + std::to_string(bag.shared)
			+ " unidentified in the shared stash, " + Count(bag.items.size(), "item", "items") + " to identify:");
		for (const auto& s : bag.items) {
			char name[256] {};
			std::uint32_t need = 0;
			const bool named = D2RL::HasItemServiceField(ItemSvc, static_cast<std::uint32_t>(offsetof(D2RL::ItemService, getItemName) + sizeof(Itm::GetItemNameFn)))
				&& ItemSvc->getItemName(Ctx, s.unit, name, sizeof(name), &need) == Itm::Result::Success;
			const char* quality = "?";
			for (const auto& q : Qualities) if (q.quality == s.quality) quality = q.name;
			const char* where = s.container == Itm::ItemContainer::Cube ? "cube" : s.container == Itm::ItemContainer::PersonalStash ? "stash" : "inventory";
			Say(std::string("  ") + (named ? name : "item") + " - " + quality + ", " + where + ((s.flags & Itm::ItemFlagChronicleRangeMaximum) != 0 ? ", marked for the Chronicle" : ""));
		}
		if (Threads->runOnGameThread(Ctx, CheckOnGame, stash ? &HostLine : nullptr) != D2RL::Threads::Result::Success) Say("  This PC does not host the game: Identify All can do nothing here.");
	} catch (...) {
		Ctx->LogInfo("Identify check: failed.");
	}
}

// ---- settings -----------------------------------------------------------------------------------------------------------------------------------------

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	std::vector<Item> v {
		X("Identifies everything in your inventory and your cube at once,"), X("also your own stash while you look at it (not the shared one)."),
		X("Every item uses one scroll: first from your Tome of Identify,"), X("then the loose ones in the inventory."),
		B("Identify button", Sect, "button", "true"),
		X("The hotkey works either way (default Shift+I):"), X("Options > Controls > Skorbis."),
		X("Shift + right click on your Tome of Identify does it too."),
		H("Identify at pickup"),
	};
	for (const auto& q : Qualities) v.push_back(B(q.name, Sect, q.key, "false"));
	v.push_back(X("Uses a scroll too. No scroll left: the item stays as it is."));
	v.push_back(X("Works in your own game, not as a guest of somebody else."));
	return v;
}
auto Note() -> const char* { return NotReady; }

auto WhyNot(const D2RL::PluginContext* context) -> const char* {
	using Q = D2RL::ServiceQueryResult;
	if (Threads == nullptr || Panels == nullptr || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceGetContainerViewFieldEnd)
		|| context->QueryService(&Inventory) != Q::Success || !D2RL::HasInventoryServiceField(Inventory, D2RL::InventoryServiceResendInventoryFieldEnd)
		|| context->QueryService(&ItemSvc) != Q::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)
		|| context->QueryService(&Units) != Q::Success || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetLocalPlayerFieldEnd)
		|| context->QueryService(&Stats) != Q::Success || !D2RL::HasStatServiceField(Stats, D2RL::StatServiceSetStatFieldEnd)) {
		return "Needs D2RLoader 1.4.2 or newer";
	}
	return nullptr;
}

}  // namespace

void MassIdentifySettings() noexcept {
	SkModel::RegisterSection({
		.name = "Identify All",
		.desc = "Identify everything you carry at once",
		.enSection = Sect,
		.enKey = "enabled",
		.items = Items,
		.note = Note,
	});
}

auto MassIdentifyOn() noexcept -> bool { return On(); }
auto MassIdentifyTomeClick() noexcept -> bool { return TomeClick; }

auto MassIdentifyStatus() -> std::string {
	if (!On()) return std::string("Identify All: off - ") + (NotReady != nullptr ? NotReady : "switched off in the settings");
	std::string pickup;
	for (const auto& q : Qualities) if ((PickupMask.load() & Bit(q.quality)) != 0) pickup += std::string(pickup.empty() ? "" : ", ") + q.name;
	return "Identify All: on, button " + IdentifyButtonStatus() + ", Chronicle " + IdentifyGameStatus() + ", at pickup: " + (!PickupReady ? "off - this D2RLoader lacks a service it needs" : pickup.empty() ? "off" : pickup);
}

auto MassIdentifyRequest(const char* source) noexcept -> bool {
	return On() && Threads->runOnUiThread(Ctx, StartOnUi, const_cast<char*>(source)) == D2RL::Threads::Result::Success;
}

auto MassIdentifyCheck() noexcept -> bool { return Threads != nullptr && Threads->runOnUiThread(Ctx, CheckOnUi, nullptr) == D2RL::Threads::Result::Success; }

auto MassIdentifyInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	NotReady = WhyNot(context);
	if (NotReady != nullptr) return false;
	if (context->QueryService(&Chat) != D2RL::ServiceQueryResult::Success || !D2RL::HasChatCommandServiceField(Chat, D2RL::ChatCommandServicePostLocalLineFieldEnd)) Chat = nullptr;
	if (context->QueryService(&Actions) == D2RL::ServiceQueryResult::Success && D2RL::HasItemInteractionServiceField(Actions, D2RL::ItemInteractionServiceItemChangeFieldEnd)) {
		Act::ItemChangeListener listener {};
		listener.structSize = Act::ItemChangeListenerSize;
		listener.priority   = 10;   // before auto deposit
		listener.callback   = OnItemChange;
		listener.kindMask   = (1U << static_cast<std::uint32_t>(Act::ItemChangeKind::PickedUp)) | (1U << static_cast<std::uint32_t>(Act::ItemChangeKind::Moved));
		listener.sideMask   = 1U << static_cast<std::uint32_t>(Act::ItemSide::Host);
		Act::ListenerHandle handle = Act::InvalidHandle;
		PickupReady = Actions->registerItemChangeListener(context, &listener, &handle) == Act::Result::Success;
	}
	if (context->QueryService(&Input) == D2RL::ServiceQueryResult::Success && D2RL::HasInputServiceField(Input, D2RL::InputServiceRequiredSize)) {
		D2RL::Input::ActionRegistration action {};
		action.structSize       = D2RL::Input::ActionRegistrationSize;
		action.logicalId        = "identify_all";
		action.displayName      = "Identify all items";
		action.category         = "Skorbis";
		action.defaultPrimary   = {D2RL::Input::Key::I, D2RL::Input::Modifier::Shift};
		action.defaultSecondary = {D2RL::Input::Key::None, D2RL::Input::Modifier::None};
		action.callback         = OnAction;
		if (Input->registerAction(context, &action, &Action) != D2RL::Input::Result::Success) context->LogInfo("Identify All: the hotkey could not be registered.");
	} else context->LogInfo("Identify All: no hotkey (this D2RLoader has no input service).");
	IdentifyGameInit(context);
	IdentifyNoticeInit(context);
	IdentifyButtonInit(context);
	MassIdentifyRefresh();
	return true;
}

void MassIdentifyRefresh() noexcept {
	std::uint32_t mask = 0;
	if (On() && PickupReady) for (const auto& q : Qualities) if (CfgBool(Sect, q.key, false)) mask |= Bit(q.quality);
	if (PickupMask.exchange(mask) != 0 && mask == 0) {
		std::lock_guard<std::mutex> guard(PickLock);
		Pending.clear();
	}
	ListenToTome(On());
	IdentifyButtonRefresh();
}

void MassIdentifyUnload() noexcept {
	ListenToTome(false);
	IdentifyNoticeUnload();
}
