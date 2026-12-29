// Skorbis UI Bundle - "inventory-slots" service: the button slots under the character inventory grid and at the bottom of the stash.
//
// The UI Bundle owns the slots and the settings (Options > Extensions > Inventory Buttons and Stash Buttons: Slot 1..4 = None / a button).
// Any plugin can put its button there. Copy this header into your plugin.
//
// A button says in which window it may stand: inventory, stash or both. A slot offers only the buttons of its window. A button is active in
// one slot at a time, over all 8 slots.
//
// How another plugin uses it (SDK only, no engine hooks):
//   1. Its data mod writes its own child layout for each window it may stand in, root = ImageWidget <plugin-id>/<localId>, 98 x 98,
//      "visible": false, children = its ButtonWidget(s) at {0,0} (4-frame sprite, hoveredFrame 3, tooltipString, NO onClickMessage - an
//      unregistered target makes the game assert). Load: PanelService::registerChildLayout(StockPanel::PlayerInventory or
//      StockPanel::Stash, localId) with KeyboardMouseOnly: the windows for a controller have no slots.
//      Click: WidgetService::setWidgetEventMessage(Click, own target, command) on the button after finding it, then handle that UiMessageEvent.
//   2. After its load (active), PluginCommunicationService::acquireService("skorbis-ui-bundle", "inventory-slots", version 2,
//      sizeof(SkInvSlots::Table)), then table->registerButtonFor("example.button", "Example Button", Inventory | Stash, Stash, 1) once.
//   3. While the window is open (UI thread): slot = table->slotIn("example.button", window); 0 = hide the root, disable its
//      button(s) and move the root away (x -5000): a hidden button would still take the clicks of the next one in that slot; 1..4 =
//      table->slotRectIn(window, slot, width, height, &rect) and WidgetService::setWidgetRect(root, rect) + setWidgetVisible(root, true).
//      Do it again whenever table->generation() changes or the window opens again.
//   No UI Bundle loaded = no service: the plugin may use its own default slot or hide the button.
// An older UI Bundle has version 1: only the first four functions, only the inventory. Ask for version 1 and Version1Size to take both, and look
// at the serviceVersion you get. registerButton (version 1) = a button for the inventory only.
//
// Slot geometry, 98 x 98 each, slot 1 left outer, 2 left inner, 3 right inner, 4 right outer:
//   inventory (Skorbis 10x6, 1162 x 1713): y 1526, x 126 / 256 / 812 / 942, with frames 118 / 256 / 812 / 950; the gold box x 390..772 stays
//   free. With the game's 10x4 inventory (1507 high) y 1320 (206 higher). Stash (Skorbis 16x12, 1750 x 1713): y 1488, x 116 / 260 / 1388 / 1532; the game's stash has no slots.
// Frames (a setting of the UI Bundle for each window, off at first): the UI Bundle draws a frame of 137 x 98 behind the button, with an opening
// of 77 x 78 in its middle. The button brings only its picture: about 71 units large while framed() is true, else about 84.
#pragma once

#include <cstddef>
#include <cstdint>

namespace SkInvSlots {

inline constexpr const char* ProviderId  = "skorbis-ui-bundle";
inline constexpr const char* ServiceName = "inventory-slots";
inline constexpr std::uint32_t Version   = 2;
inline constexpr int SlotCount = 4;   // in each window

inline constexpr std::uint32_t Inventory = 1, Stash = 2;   // the windows, one bit each

struct SlotRect { std::int32_t x, y, width, height; };

struct Table {
	std::uint32_t size;   // sizeof(Table) of the provider
	// Adds a button for the inventory to the slot choices. id: 1..63 chars [a-z0-9._-], name: shown text (copied). Any thread. false = bad
	// argument or 16 buttons already. Registering the same id again only updates its name.
	bool (__cdecl* registerButton)(const char* id, const char* name) noexcept;
	// The slot (1..4) of the inventory the button is assigned to, 0 = none (or the module / bundle is off). Any thread.
	int (__cdecl* slotOf)(const char* id) noexcept;
	// The slot's rect in the inventory panel (local to the stock inventory panel, as setWidgetRect wants it). tall = the
	// inventory panel is 1713 high (Skorbis 10x6), false = vanilla 1507. false = slot out of range. With frames the outer slots stand further out.
	bool (__cdecl* slotRect)(int slot, bool tall, SlotRect* rect) noexcept;
	// Changes whenever an assignment (or the module / bundle switch) changes. Any thread.
	std::uint32_t (__cdecl* generation)() noexcept;

	// ---- version 2 ----
	// registerButton for the windows named (Inventory | Stash). homeWindow + homeSlot (1..4) = where it stands until the player picks another
	// place; homeSlot 0 = nowhere. Two buttons with the same home: the first one registered gets it.
	bool (__cdecl* registerButtonFor)(const char* id, const char* name, std::uint32_t windows, std::uint32_t homeWindow, int homeSlot) noexcept;
	// slotOf for one window. Never more than one window has a slot for it.
	int (__cdecl* slotIn)(const char* id, std::uint32_t window) noexcept;
	// The slot's rect in that window. panelWidth, panelHeight = the window's own size (getWidgetRect). false = no slots in a window of this size.
	bool (__cdecl* slotRectIn)(std::uint32_t window, int slot, std::int32_t panelWidth, std::int32_t panelHeight, SlotRect* rect) noexcept;
	// true = the buttons of this window stand in frames now. Any thread; a change counts as a new generation.
	bool (__cdecl* framed)(std::uint32_t window) noexcept;
	// false = the button keeps its slot but does not show itself there right now (its feature is off): then no frame either. True at first. Any thread.
	void (__cdecl* setShown)(const char* id, bool shown) noexcept;
};

inline constexpr std::uint32_t Version1Size = static_cast<std::uint32_t>(offsetof(Table, registerButtonFor));

}  // namespace SkInvSlots
