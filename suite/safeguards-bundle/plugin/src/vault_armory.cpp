// Skorbis Safeguards Bundle - the vault takes worn gear from the Armory of the QoL Bundle (service "armory-vault", armory_vault_api.h).
//
// What is written when, and what a start makes of it: vault_in.h. Here are its steps in the game: look, take off, destroy, make again, put on. Nothing the
// game answers is believed: after each step we look where the item is, by its mark, over everything the character has.
// All of it runs on the host's game thread, inside the Armory's Equip. A guest has no vault (Running), so nothing happens for him.

#include "armory_vault_api.h"
#include "safeguards.h"
#include "sk_item_bytes.h"
#include "vault.h"
#include "vault_row.h"

#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/stats.h>

#include <algorithm>
#include <map>

namespace Vault {

namespace {

namespace Inv = D2RL::Inventory;
namespace Itm = D2RL::Items;
using IR = Itm::Result;

const SkArmoryVault::Table* Armory = nullptr;

struct Native { void* game = nullptr; void* player = nullptr; };
auto OwnNative() -> Native {
	Native out;
	(void)Sv.units->withNativePlayer(Sv.context, OwnPlayer(), [](const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void* to) noexcept { *static_cast<Native*>(to) = {game, player}; }, &out);
	return out;
}

auto OwnUnit() -> D2RL::UnitHandle {
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	return Sv.units->handleFromPlayer(Sv.context, OwnPlayer(), &unit) == D2RL::Units::Result::Success ? unit : D2RL::InvalidUnitHandle;
}

// ---- the steps for one item ---------------------------------------------------------------------------------------------------------------------------

class GameSteps final : public VaultIn::Steps {
public:
	GameSteps(const Native& native, Item item) : native_(native), item_(std::move(item)), name_(WordsOf(item_).name) {}

	auto Where() -> VaultIn::Look override { return look_ = See(); }
	auto See() -> VaultIn::Look {
		if (made_ == Outcome::Stuck) return VaultIn::Look::Unknown;   // it is there and not whole: never "worn again", and never made once more
		const Likes likes = LikesOf(native_.game, native_.player, item_);
		if (likes.unsure || likes.count > 1) {
			Log("Equip: " + name_ + ": " + (likes.unsure ? "not everything can be read, nobody knows where it is" : std::to_string(likes.count) + " like it"));
			return VaultIn::Look::Unknown;
		}
		if (likes.count == 0) return VaultIn::Look::Gone;
		unit_ = likes.info.unit;
		const bool worn = likes.info.container == Itm::ItemContainer::Equipment && static_cast<int>(likes.info.bodyLocation) == item_.facts.body && likes.info.owner == OwnUnit();
		if (!worn) Log("Equip: " + name_ + " is there, container " + std::to_string(static_cast<unsigned>(likes.info.container)) + ", body " + std::to_string(likes.info.bodyLocation));
		return worn ? VaultIn::Look::Worn : VaultIn::Look::Elsewhere;
	}
	auto Number(std::uint32_t id, bool on) -> bool override { return NoteIn(id, on); }
	void Destroy() override {   // the loader's own steps: the player's side and what the item gives go with them
		Place(Itm::ItemContainer::Cursor);
		D2RL::ItemHandle handle = D2RL::InvalidItemHandle;
		if (Sv.units->toItemHandle(Sv.context, unit_, &handle) != D2RL::Units::Result::Success) {
			Log("Equip: " + name_ + ": the loader does not name it any more");
			return;
		}
		Log("Equip: " + name_ + ": destroy " + std::to_string(static_cast<unsigned>(Sv.items->destroyItem(Sv.context, OwnPlayer(), handle, Itm::SocketedItemPolicy::DestroyContents))));
	}
	void Make() override {   // its bytes still say "worn, at that place": the game's reader puts it there as when a save is loaded
		if (const std::string why = SkItemBytes::Check(Sv.context); !why.empty()) return Log("Equip: " + why);
		D2RL::ItemHandle there = D2RL::InvalidItemHandle;
		const auto       taken = Sv.inventory->getEquippedItem(Sv.context, OwnPlayer(), item_.facts.body, &there);
		if (taken != Inv::Result::NotFound) {   // the reader would delete it without a word
			Log("Equip: the place of " + name_ + " is not free (" + std::to_string(static_cast<unsigned>(taken)) + ")");
			waits_ = true;
			return;
		}
		Log("Equip: " + name_ + " is made again");
		known_ = Now(0, strength_) && Now(2, dexterity_);        // without it
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		made_ = MakeOne(native_.game, native_.player, OwnPlayer(), OwnUnit(), item_, SkItemBytes::WithoutOwner(item_.bytes), {Itm::ItemContainer::Equipment, item_.facts.body, 0}, unit);
		tried_ = true;
	}
	// what the Armory hears when he does not wear it
	auto NotWorn() const -> SkArmoryVault::Back {
		using SkArmoryVault::Back;
		if (made_ == Outcome::Stuck) return Back::Unwhole;
		return look_ == VaultIn::Look::Elsewhere || (waits_ && !tried_) ? Back::NotYet : Back::No;
	}
	auto Made() const -> Outcome { return made_; }
	void PutOn() override { Place(Itm::ItemContainer::Equipment); }
	void Renew() override {
		// Off to the cursor and on again by the loader, so that it counts. What the loader would take off here and not put on again stays on as the reader left it
		if (const std::string why = StaysOn(); !why.empty()) Log("Equip: " + name_ + " " + why + " and is worn as it was");
		else if (Place(Itm::ItemContainer::Cursor)) Place(Itm::ItemContainer::Equipment);
		Log("Equip: shown to the player, resend " + std::to_string(static_cast<unsigned>(Sv.inventory->resendInventory(Sv.context, OwnPlayer()))));
	}
	void Is(D2RL::UnitHandle unit) { unit_ = unit; }

private:
	static auto Now(std::uint32_t stat, std::int32_t& value) -> bool { return Sv.stats->readStat(Sv.context, OwnUnit(), stat, 0, D2RL::Stats::ValueKind::Effective, &value) == D2RL::Stats::Result::Success; }
	// Red when it went in: it still has the game's mark "may not be worn". Broken: nobody can put it on before it is repaired. Both give nothing, so there is nothing to
	// count. Too heavy: his points or his other gear are not back yet. The game looks at it again as soon as other worn gear changes, and counts it then or marks it.
	auto StaysOn() const -> std::string {
		Itm::ItemInfo info {};
		info.structSize = Itm::ItemInfoSize;
		if (Sv.items->getItemInfoForUnit(Sv.context, unit_, &info) != IR::Success) return "";
		if ((info.nativeFlags & Itm::ItemFlagNoEquip) != 0) return "was red";
		if ((info.nativeFlags & Itm::ItemFlagBroken) != 0 || ((info.traits & Itm::ItemTraitUsesDurability) != 0 && info.maximumDurability > 0 && info.durability <= 0)) return "is broken";
		Itm::ItemRequirements need {};
		need.structSize = Itm::ItemRequirementsSize;
		if (!known_ || !D2RL::HasItemServiceField(Sv.items, D2RL::ItemServiceRequirementsFieldEnd) || Sv.items->getItemRequirements(Sv.context, unit_, OwnUnit(), &need) != IR::Success) return "";
		if (static_cast<std::int64_t>(need.strength) <= strength_ && static_cast<std::int64_t>(need.dexterity) <= dexterity_) return "";
		return "is too heavy now (strength " + std::to_string(need.strength) + " of " + std::to_string(strength_) + ", dexterity " + std::to_string(need.dexterity) + " of " + std::to_string(dexterity_) + ")";
	}
	auto Place(Itm::ItemContainer where) -> bool {
		const auto r = PlaceUnit(OwnPlayer(), OwnUnit(), unit_, {where, where == Itm::ItemContainer::Equipment ? item_.facts.body : 0, 0});
		Log("Equip: " + name_ + (where == Itm::ItemContainer::Cursor ? " onto the cursor: " : " onto the body, place " + std::to_string(item_.facts.body) + ": ") + std::to_string(static_cast<unsigned>(r)));
		return r == IR::Success;
	}
	Native           native_;
	Item             item_;
	std::string      name_;
	D2RL::UnitHandle unit_ = D2RL::InvalidUnitHandle;
	Outcome          made_ = Outcome::Nothing;
	VaultIn::Look    look_ = VaultIn::Look::Unknown;         // the last one
	bool             tried_ = false, waits_ = false;         // the reader was asked; its place was not free
	std::int32_t     strength_ = 0, dexterity_ = 0;          // his, before it was made again
	bool             known_ = false;
};

// ---- what the Armory calls -----------------------------------------------------------------------------------------------------------------------------------

struct Done { std::uint32_t id = 0; Item item; bool over = false; };   // over = it does not come back in this game: one try, not one after the other
std::map<std::uint32_t, Done> Puts;                        // number of the item in this game -> its entry
std::uint64_t                 PutsOf = 0;                  // which game

void Answer(const std::string& text, char* why, std::uint32_t room) {
	if (why == nullptr || room == 0) return;
	const auto size = (std::min)(text.size(), static_cast<std::size_t>(room - 1));
	text.copy(why, size);
	why[size] = 0;
}

auto WhyNot() -> std::string {
	if (!Works()) return "it does not work with this game or D2RLoader version";
	if (!Running()) return "it is not ready in this game";
	if (!FileGood()) return "its file armory.skvault can not be read";
	if (!NotesKnown()) return "the data of your character can not be read";
	if (!SkItemBytes::LookAtList(Sv.context, OwnNative().game).good) return "it could not give it back in this game version";
	return "";
}

// the worn item with this number, and why it can not go in ("" = it can)
auto Worn(std::uint32_t number, const Native& native, Itm::ItemInfo& info, Item& item) -> std::string {
	struct Want { std::uint32_t number; bool found; Itm::ItemInfo info; } want {number, false, {}};
	const Inv::ItemFilter filter {Inv::ItemFilterSize, 0, Itm::ContainerBit(Itm::ItemContainer::Equipment), 0};
	(void)Sv.inventory->forEachInventoryItem(Sv.context, OwnPlayer(), &filter, [](const D2RL::PluginContext*, const Itm::ItemInfo* one, void* to) noexcept -> Inv::IterationAction {
		auto& w = *static_cast<Want*>(to);
		if (one->runtimeId != w.number || one->socketParent != 0 || one->container != Itm::ItemContainer::Equipment) return Inv::IterationAction::Continue;
		w.info  = *one;
		w.found = true;
		return Inv::IterationAction::Stop;
	}, &want);
	if (!want.found || native.game == nullptr) return "you do not wear it";
	info = want.info;
	if (info.bodyLocation == 8) {   // a belt: the character could not hold the potions of its upper rows any more
		bool                  upper = false;
		const Inv::ItemFilter belt {Inv::ItemFilterSize, 0, Itm::ContainerBit(Itm::ItemContainer::Belt), 0};
		const auto            r = Sv.inventory->forEachInventoryItem(Sv.context, OwnPlayer(), &belt, [](const D2RL::PluginContext*, const Itm::ItemInfo* one, void* to) noexcept -> Inv::IterationAction {
			*static_cast<bool*>(to) = *static_cast<bool*>(to) || (one->container == Itm::ItemContainer::Belt && (one->x >= 4 || one->y > 0));
			return Inv::IterationAction::Continue;
		}, &upper);
		if (r != Inv::Result::Success) return "its potions can not be read now";
		if (upper) return "it has potions in its upper rows";
	}
	if (!ReadOne(native.game, native.player, info, item)) return "the game does not show it completely now";
	if (!Numbered(item)) return "it has no number of its own";
	D2RL::ItemHandle hand = D2RL::InvalidItemHandle;
	if (Sv.inventory->getCursorItem(Sv.context, OwnPlayer(), &hand) != Inv::Result::NotFound) return "your cursor holds an item";
	const Likes likes = LikesOf(native.game, native.player, item);
	if (likes.unsure) return "not all of your items can be read now";
	if (likes.count != 1) return "you have a second one like it";
	// Equip was taken back, and since then something went into its sockets or out of them. If the game saved in between, the note of that time is the only place that
	// still has what was in there: it is not written over
	if (Entry old; Find(BackOf(item), old) && !SameInside(old.item, item)) return "its sockets were changed, leave the game and come back first";
	return KnownElsewhere(item);
}

auto __cdecl May(char* why, std::uint32_t room) noexcept -> bool {
	try {
		const std::string text = WhyNot();
		Answer(text, why, room);
		return text.empty();
	} catch (...) {
		return false;
	}
}

auto __cdecl Check(std::uint32_t number, char* why, std::uint32_t room) noexcept -> bool {
	try {
		std::string   text = WhyNot();
		Itm::ItemInfo info {};
		Item          item;
		if (text.empty()) text = Worn(number, OwnNative(), info, item);
		Answer(text, why, room);
		return text.empty();
	} catch (...) {
		return false;
	}
}

auto Game() -> std::uint64_t {
	D2RL::Units::SessionInfo session {};
	session.structSize = D2RL::Units::SessionInfoSize;
	return Sv.units->getSessionInfo(Sv.context, &session) == D2RL::Units::Result::Success ? session.generation : 0;
}

auto __cdecl PutOne(std::uint32_t number, char* why, std::uint32_t room) noexcept -> SkArmoryVault::Put {
	using SkArmoryVault::Put;
	bool begun = false;
	try {
		std::string   text   = WhyNot();
		const Native  native = text.empty() ? OwnNative() : Native {};
		Itm::ItemInfo info {};
		Item          item;
		if (text.empty()) text = Worn(number, native, info, item);
		if (!text.empty()) {
			Answer(text, why, room);
			return Put::No;
		}
		if (const auto game = Game(); game != PutsOf) {
			Puts.clear();
			PutsOf = game;
		}
		const std::string name = WordsOf(item).name;
		Done&             done = Puts[number];
		done                   = {0, item, false};
		GameSteps steps(native, item);
		steps.Is(info.unit);
		begun = true;
		const auto went = PutIn(item, Who(), steps, done.id, text, BackOf(item));
		Log("Equip: " + name + " worn at " + std::to_string(item.facts.body) + ", number " + std::to_string(done.id) + ": " + (went == VaultIn::Went::In ? "in the vault, waits until " + Who() + " was saved" : went == VaultIn::Went::No ? "not taken, " + text : "NOT KNOWN, " + text)
			+ ", " + std::to_string(item.bytes.size()) + " bytes " + SkItemBytes::Hex(item.bytes));
		Answer(text, why, room);
		return went == VaultIn::Went::In ? Put::In : went == VaultIn::Went::No ? Put::No : Put::Unknown;
	} catch (...) {
		Answer("something went wrong", why, room);
		return begun ? Put::Unknown : Put::No;
	}
}

auto __cdecl BackOne(std::uint32_t number, char* why, std::uint32_t room) noexcept -> SkArmoryVault::Back {
	using SkArmoryVault::Back;
	try {
		const auto at = Puts.find(number);
		if (at == Puts.end() || at->second.id == 0 || PutsOf != Game() || !Running()) {
			Answer("the vault does not know it", why, room);
			return Back::No;
		}
		if (at->second.over) {
			Answer("it stays in the vault", why, room);
			return Back::No;
		}
		const Native native = OwnNative();
		if (native.game == nullptr) return Back::No;
		GameSteps  steps(native, at->second.item);
		const bool good = PutBack(at->second.id, steps);
		const auto back = good ? Back::Worn : steps.NotWorn();
		Log("Equip is taken back: " + WordsOf(at->second.item).name + ", number " + std::to_string(at->second.id) + (good ? ": worn again. A note stays until his next start" : back == Back::NotYet ? ": not yet" : ": NOT worn again")
			+ (back == Back::Unwhole ? ". CAREFUL, he has it without all that was in its sockets. It was " + SkItemBytes::Hex(at->second.item.bytes) : ""));
		Answer(good ? "" : back == Back::NotYet ? "its place is not free yet" : back == Back::Unwhole ? "not all that was in its sockets came with it"
			: steps.Made() == Outcome::Unwhole ? "the game did not make it with all that is in its sockets, it stays in the vault" : "it is still in the vault", why, room);
		if (good) Puts.erase(at);
		else at->second.over = back != Back::NotYet;
		return back;
	} catch (...) {
		if (const auto at = Puts.find(number); at != Puts.end()) at->second.over = true;
		return Back::No;
	}
}

constexpr SkArmoryVault::Vault Own {sizeof(SkArmoryVault::Vault), May, Check, PutOne, BackOne};

void __cdecl Offer(const D2RL::PluginContext* context, void*) noexcept {
	if (Armory != nullptr) return;
	const D2RL::PluginCommunicationService* comm = nullptr;
	if (context->QueryService(&comm) != D2RL::ServiceQueryResult::Success || !D2RL::HasPluginCommunicationServiceField(comm, D2RL::PluginCommunicationServiceRequiredSize)) return;
	D2RL::PluginCommunication::AcquireServiceRequest request {};
	request.structSize       = D2RL::PluginCommunication::AcquireServiceRequestSize;
	request.providerPluginId = SkArmoryVault::ProviderId;
	request.name             = SkArmoryVault::ServiceName;
	request.minimumVersion   = SkArmoryVault::Version;
	request.minimumTableSize = sizeof(SkArmoryVault::Table);
	D2RL::PluginCommunication::AcquiredService got {};
	got.structSize = D2RL::PluginCommunication::AcquiredServiceSize;
	if (comm->acquireService(context, &request, &got) != D2RL::PluginCommunication::Result::Success || got.table == nullptr) return;
	Armory = static_cast<const SkArmoryVault::Table*>(got.table);
	Armory->offer(&Own);
	context->LogInfo("Vault: the Armory can put old gear in when everything is full.");
}

}  // namespace

}  // namespace Vault

void VaultArmoryInit(const D2RL::PluginContext* context) noexcept {   // once every plugin is loaded. Also when the vault does not work here: then "may" says why
	if (threads->runOnUiThread(context, Vault::Offer, nullptr) != D2RL::Threads::Result::Success) Vault::Offer(context, nullptr);
	const auto row = [](const D2RL::PluginContext* own, void*) noexcept { Vault::RowInit(own); };   // the buttons at the bottom of both windows
	if (threads->runOnUiThread(context, row, nullptr) != D2RL::Threads::Result::Success) Vault::RowInit(context);
}

void VaultArmoryUnload() noexcept {
	if (Vault::Armory != nullptr) Vault::Armory->offer(nullptr);
	Vault::Armory = nullptr;
	Vault::RowUnload();
}
