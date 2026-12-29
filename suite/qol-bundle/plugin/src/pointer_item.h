// Skorbis QoL Bundle - the item under the mouse pointer. UI thread. SDK only: the loader knows the slot under the pointer and the item in it.
#pragma once

#include <D2RLPlugin/item.h>
#include <D2RLPlugin/widgets.h>

// false = no item there, or it can not be read
inline auto SkItemUnderPointer(const D2RL::PluginContext* context, const D2RL::WidgetService* widgets, const D2RL::ItemService* items, D2RL::Items::ItemInfo& item) noexcept -> bool {
	D2RL::Widgets::UiFocus focus {};
	focus.structSize = D2RL::Widgets::UiFocusSize;
	item             = {};
	item.structSize  = D2RL::Items::ItemInfoSize;
	return widgets->getUiFocus(context, &focus) == D2RL::Widgets::Result::Success && (focus.hovered.flags & D2RL::Widgets::FocusItemSlot) != 0 && focus.hovered.item != D2RL::InvalidUnitHandle
		&& items->getItemInfoForUnit(context, focus.hovered.item, &item) == D2RL::Items::Result::Success;
}
