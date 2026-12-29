// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// A button of the slots (inventory_slots_api.h) that has no place in this window now.
//
// Hiding the root is not enough: the buttons in it stay enabled where they were, and take the clicks, the tooltip and the light of the button that comes into
// that slot after them. So they are switched off and the root goes away from the window, as the frames of the UI Bundle do. Whoever shows a button sets the
// rect of its root, shows + enables the picture that fits, and the root last.
#pragma once

#include <D2RLPlugin/widgets.h>

#include <cstdint>
#include <initializer_list>

namespace SkSlotButton {

inline constexpr std::int32_t Away = -5000;

// UI thread; names = every button that may be in the root, one that is not there is left out. The result is that of hiding the root.
template <typename Names>
auto Park(const D2RL::WidgetService* service, const D2RL::PluginContext* context, D2RL::Widgets::WidgetHandle root, const Names& names) noexcept -> D2RL::Widgets::Result {
	for (const char* name : names) {
		D2RL::Widgets::WidgetHandle button = D2RL::Widgets::InvalidHandle;
		if (name == nullptr || service->findWidget(context, root, name, &button) != D2RL::Widgets::Result::Success) continue;
		(void)service->setWidgetVisible(context, button, false);
		(void)service->setWidgetEnabled(context, button, false);
		(void)service->releaseHandle(context, button);
	}
	const D2RL::Widgets::Rect rect {Away, 0, 98, 98};
	(void)service->setWidgetRect(context, root, &rect);
	return service->setWidgetVisible(context, root, false);
}

}  // namespace SkSlotButton
