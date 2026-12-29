// Skorbis QoL Bundle - our clicks in the tooltip, below the game's own lines ("Ctrl + Left Click to Drop"):
//   Horadric Cube in the inventory or the own stash   "Shift + Right Click to Empty"        (Cube Tools)
//   any other item in the inventory, stash closed     "Ctrl + Shift + Left Click to Move to Horadric Cube"   (Cube Tools, the words of the game)
//   Tome of Identify in the inventory                 "Shift + Right Click to Identify All"   (Identify All)
//   a stack of runes, gems or rejuvenation potions    "Shift + Right Click to Upgrade", "Alt + Right Click to Downgrade"   (Stash Upgrade)
// Only while that part is switched on. SDK only: the loader adds the lines (region ActionFooter), also when the game has none of its own there. One line too few never stops a click.
#include "qol.h"

#include <D2RLPlugin/item.h>
#include <D2RLPlugin/shared_events.h>

#include <cstring>
#include <string>

namespace {

namespace Itm = D2RL::Items;
namespace Tip = D2RL::SharedEvents;

const D2RL::PluginContext*      Ctx     = nullptr;
const D2RL::ItemService*        ItemSvc = nullptr;
const D2RL::SharedEventService* Events  = nullptr;
Tip::ListenerHandle             Handle  = Tip::InvalidHandle;

// Is there a step up and down? By the item codes of the game; a mod's own recipes are only known when the click is done.
void Steps(std::uint32_t code, bool& up, bool& down) noexcept {
	const char a = static_cast<char>(code & 0xFF), b = static_cast<char>(code >> 8 & 0xFF), c = static_cast<char>(code >> 16 & 0xFF);
	up = down = false;
	if (a == 'r' && b >= '0' && b <= '9' && c >= '0' && c <= '9') {   // r01 to r33
		const int n = (b - '0') * 10 + (c - '0');
		up   = n >= 1 && n < 33;
		down = n > 1 && n <= 33;
	} else if (a == 'r' && b == 'v') {   // rvs, rvl
		up   = c == 's';
		down = c == 'l';
	} else if (a == 'g' && std::strchr("cfslzp", b) != nullptr) {   // gcv ... gpw: chipped is the lowest, perfect the highest
		up   = b != 'p';
		down = b != 'c';
	} else if (a == 's' && b == 'k') {   // skc, skf, sku, skl, skz
		up   = c != 'z';
		down = c != 'c';
	}
}

// The cube and the tome by their item. A stack by the slot under the pointer: what the loader says about the place of its item is not to be relied on there.
auto CodeOf(D2RL::ItemHandle handle, bool cube, bool tome, bool stack, bool& isStack) -> std::uint32_t {
	isStack = false;
	Itm::ItemInfo item {};
	item.structSize = Itm::ItemInfoSize;
	const bool known = handle != D2RL::InvalidItemHandle && ItemSvc->getItemInfo(Ctx, handle, &item) == Itm::Result::Success;
	if (known && item.code == Itm::MakeItemCode("box")) return cube && (item.container == Itm::ItemContainer::Inventory || item.container == Itm::ItemContainer::PersonalStash) ? item.code : 0;
	if (known && item.code == Itm::MakeItemCode("ibk")) return tome && item.container == Itm::ItemContainer::Inventory ? item.code : 0;
	if (!stack || StashChronicleOnly()) return 0;
	const auto code = StashUpgradeStackUnderPointer();
	isStack = code != 0;
	return code;
}

// an item of the inventory, not the cube itself
auto InBag(D2RL::ItemHandle handle) noexcept -> bool {
	Itm::ItemInfo item {};
	item.structSize = Itm::ItemInfoSize;
	return handle != D2RL::InvalidItemHandle && ItemSvc->getItemInfo(Ctx, handle, &item) == Itm::Result::Success && item.container == Itm::ItemContainer::Inventory
		&& item.code != Itm::MakeItemCode("box");
}

void __cdecl OnTooltip(const D2RL::PluginContext*, Tip::ItemTooltipEvent* event, void*) noexcept {
	if (event == nullptr || event->structSize < Tip::ItemTooltipEventRequiredSize || event->text == nullptr) return;
	const bool cube = CubeToolsEmpties(), into = CubeToolsTakes(), tome = MassIdentifyTomeClick(), stack = StashUpgradeOn();
	if ((!cube && !into && !tome && !stack) || PadInUse()) return;
	try {
		bool        isStack = false;
		const auto  code = CodeOf(event->item, cube, tome, stack, isStack);
		std::string text;
		if (!isStack && code == Itm::MakeItemCode("box")) text = "Shift + Right Click to Empty";
		if (!isStack && code == Itm::MakeItemCode("ibk")) text = "Shift + Right Click to Identify All";
		if (isStack && code != 0) {
			bool up = false, down = false;
			Steps(code, up, down);
			if (down && StashUpgradeDown()) text = "Alt + Right Click to Downgrade";   // the loader draws this region from the bottom up: the last line stands on top
			if (up) text += std::string(text.empty() ? "" : "\n") + "Shift + Right Click to Upgrade";
		}
		if (into && !isStack && InBag(event->item)) text += std::string(text.empty() ? "" : "\n") + "Ctrl + Shift + Left Click to Move to Horadric Cube";
		if (text.empty() || text.size() >= event->capacity) return;
		std::memcpy(event->text, text.c_str(), text.size() + 1);
		event->length = static_cast<std::uint32_t>(text.size());
	} catch (...) {
		event->text[0] = '\0';
		event->length  = 0;
	}
}

}  // namespace

void ClickLinesInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	if (context->QueryService(&ItemSvc) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemSvc, D2RL::ItemServiceRequiredSize)
		|| context->QueryService(&Events) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceRequiredSize)) return;
	Tip::ItemTooltipListener lines {};
	lines.structSize = Tip::ItemTooltipListenerSize;
	lines.slot       = 20;
	lines.region     = Tip::ItemTooltipRegion::ActionFooter;
	lines.position   = Tip::ItemTooltipPosition::Top;   // on the screen that is below the lines of the game (seen, D2RLoader 1.4.2)
	lines.callback   = OnTooltip;
	if (Events->registerItemTooltipListener(context, &lines, &Handle) != Tip::Result::Success) {
		Handle = Tip::InvalidHandle;
		context->LogInfo("Click lines: the loader took no listener, our clicks are not in the tooltips.");
	}
}

void ClickLinesUnload() noexcept {
	if (Handle != Tip::InvalidHandle) (void)Events->unregisterItemTooltipListener(Ctx, Handle);
	Handle = Tip::InvalidHandle;
}
