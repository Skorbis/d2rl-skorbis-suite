// Skorbis QoL Bundle - Identify All, the answer on the screen.
//
// The answer stands on the screen for 6 seconds at the button (screen_notice.h), at the top when the button is not to be seen. When nothing can
// be drawn a chat line does it.

#include "identify.h"
#include "screen_notice.h"

#ifdef _WIN32
#include <windows.h>
#endif

void IdentifyNoticeInit(const D2RL::PluginContext* context) noexcept {
	SkNotice::Host host;
	host.context = context;
	host.panels  = Panels;
	host.threads = Threads;
	host.game    = GameNumber;
	host.place   = IdentifyButtonPlace;
	host.tip     = [](float& l, float& t, float& r, float& b) noexcept { return TipBoxReal(l, t, r, b, 200); };
	if (!SkNotice::Init(host)) context->LogInfo("Identify All: the loader took no overlay listener, the answers are only in the chat.");
}

void IdentifyNoticeUnload() noexcept { SkNotice::Unload(); }

auto IdentifyNotice(const std::string& text) noexcept -> bool { return SkNotice::Show(text, nullptr, true); }
auto NoticeAtMouse(const std::string& text) noexcept -> bool {
#ifdef _WIN32
	POINT at {};
	if (GetCursorPos(&at) != 0 && ScreenToClient(GetForegroundWindow(), &at) != 0) {   // a click was made there a moment ago
		const D2RL::Overlay::Point point {static_cast<float>(at.x), static_cast<float>(at.y)};
		return SkNotice::Show(text, &point, true);
	}
#endif
	return IdentifyNotice(text);
}
