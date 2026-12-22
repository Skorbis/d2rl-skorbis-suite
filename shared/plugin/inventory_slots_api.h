// Skorbis UI Bundle - "inventory-slots" service: the 4 button slots under the character inventory grid.
//
// The UI bundle owns the slots and the setting (Options > Extensions > Inventory Buttons: Slot 1..4 = None / a button).
// Any plugin can put its button there. Copy this header into your plugin.
//
// How another plugin uses it (SDK only, no engine hooks):
//   1. Its data mod writes its own child layout for the stock player inventory, root = ImageWidget <plugin-id>/<localId>,
//      98 x 98, "visible": false, children = its ButtonWidget(s) at {0,0} (4-frame sprite, hoveredFrame 3, tooltipString,
//      NO onClickMessage - an unregistered target makes the game assert). Load: PanelService::registerChildLayout(
//      StockPanel::PlayerInventory, localId). Click: WidgetService::setWidgetEventMessage(Click, own target, command) on the
//      button after finding it, then handle that UiMessageEvent.
//   2. After its load (active), PluginCommunicationService::acquireService("skorbis-ui-bundle", "inventory-slots",
//      version 1, sizeof(SkInvSlots::Table)), then table->registerButton("example.button", "Example Button") once.
//   3. While the inventory is open (UI thread): slot = table->slotOf("example.button"); 0 = hide the root; 1..4 =
//      table->slotRect(slot, &rect) and WidgetService::setWidgetRect(root, rect) + setWidgetVisible(root, true).
//      Do it again whenever table->generation() changes or the inventory opens again.
//   No UI bundle loaded = no service: the plugin may use its own default slot or hide the button.
//
// Slot geometry (inventory art space, Skorbis 10x6 inventory, 1162 x 1713): 98 x 98 at y 1526, x 126 / 256 / 812 / 942
// (slot 1 left outer, 2 left inner, 3 right inner, 4 right outer; the gold box x 390..772 stays free). With the vanilla
// 10x4 inventory (1507 high) slotRect gives y 1320 (206 higher).
#pragma once

#include <cstdint>

namespace SkInvSlots {

inline constexpr const char* ProviderId  = "skorbis-ui-bundle";
inline constexpr const char* ServiceName = "inventory-slots";
inline constexpr std::uint32_t Version   = 1;
inline constexpr int SlotCount = 4;

struct SlotRect { std::int32_t x, y, width, height; };

struct Table {
	std::uint32_t size;   // sizeof(Table) of the provider
	// Adds a button to the slot dropdowns. id: 1..63 chars [a-z0-9._-], name: shown text (copied). Any thread. false = bad
	// argument or 16 buttons already. Registering the same id again only updates its name.
	bool (__cdecl* registerButton)(const char* id, const char* name) noexcept;
	// The slot (1..4) the button is assigned to, 0 = none (or the module / bundle is off). Any thread.
	int (__cdecl* slotOf)(const char* id) noexcept;
	// The slot's rect in the inventory panel (local to the stock inventory panel, as setWidgetRect wants it). tall = the
	// inventory panel is 1713 high (Skorbis 10x6), false = vanilla 1507. false = slot out of range.
	bool (__cdecl* slotRect)(int slot, bool tall, SlotRect* rect) noexcept;
	// Changes whenever an assignment (or the module / bundle switch) changes. Any thread.
	std::uint32_t (__cdecl* generation)() noexcept;
};

}  // namespace SkInvSlots
