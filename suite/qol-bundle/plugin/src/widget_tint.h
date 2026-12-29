// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// A picture of a window or the HUD in any colour (WidgetService::setImageColor, D2RLoader 1.4.2+). UI thread only.
// The picture must be drawn in pure red (255, 0, 0), black edges are fine: hue, saturation and brightness are moved from there to the colour. (The
// red / green / blue factors of the same call are taken by the loader, but the game does not use them on a plain picture; seen on 1.4.2-beta.)
// The game forgets it when it builds its widgets again: set it again together with the picture. r < 0 = the picture as it is drawn.
#pragma once
#include <D2RLPlugin/widgets.h>

#include <algorithm>

inline auto SkTint(const D2RL::PluginContext* context, const D2RL::WidgetService* service, D2RL::Widgets::WidgetHandle image, int r, int g, int b) noexcept -> bool {
	if (service == nullptr || image == D2RL::Widgets::InvalidHandle || !D2RL::HasWidgetServiceField(service, D2RL::WidgetServiceResetImageColorFieldEnd)) return false;
	D2RL::Widgets::ImageColor c {};
	c.structSize = D2RL::Widgets::ImageColorSize;
	c.red = c.green = c.blue = 1.0F;
	if (r >= 0) {
		const float x = static_cast<float>(r) / 255.0F, y = static_cast<float>(g) / 255.0F, z = static_cast<float>(b) / 255.0F;
		const float most = (std::max)({x, y, z}), room = most - (std::min)({x, y, z});
		float hue = 0;
		if (room > 0) hue = (most == x ? (y - z) / room : most == y ? 2.0F + (z - x) / room : 4.0F + (x - y) / room) / 6.0F;
		c.hue        = hue < 0 ? hue + 1.0F : hue;
		c.saturation = most > 0 ? room / most - 1.0F : -1.0F;
		c.value      = most - 1.0F;
	}
	return service->setImageColor(context, image, &c) == D2RL::Widgets::Result::Success;
}
