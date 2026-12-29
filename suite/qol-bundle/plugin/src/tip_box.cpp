// Skorbis QoL Bundle - where the tooltips stand: a function wrap of TooltipsPanel::Draw, see tooltip_box.h. Used for
//   - Label Signs, Label Borders: the label of an item on the ground under the mouse (no Alt) is built and drawn inside Draw as one more box
//   - Map Signs: no marks above the map's lines while a tooltip is on the screen
//   - Perfect Items: the effect around the tooltip, no item effect under it.
// An old Skorbis UI Bundle (old_ui.h) and Wild Healer's Perfect Frame change the panel's vtable entry for the same reason; that works together:
// their hook calls this function. When the wrap is refused: no sign in the label under the mouse, marks may cover a tooltip.
//   - Many Skill Points: the thin line over our clicks in the tooltip of a skill

#include "qol.h"
#include "tooltip_box.h"

#include <mutex>

namespace {

using namespace SkTipPlace;

const D2RL::PluginContext*   Ctx  = nullptr;
SkTipPlace::Wrap Hook;
DrawFn        Next    = nullptr;
bool          Drawing = false;   // UI thread, like all of this
std::uint64_t DrawnAt = 0;
std::string   Status  = "not started";
std::mutex    Lock;                // Last: read by the overlay thread too
struct Shot : Rect { std::uint64_t at = 0; } Last;

void __fastcall Draw(void* panel) noexcept {
	const auto* const self = static_cast<const std::uint8_t*>(panel);
	const List        list = Before(panel);
	Drawing = true;
	Next(panel);
	Drawing = false;
	if (self == nullptr) return;
	const bool sign = LabelSignsHoverPending(), border = LabelBordersHoverPending();
	if ((sign || border) && list.count == 0) {
		if (const auto* const made = Get<const std::uint8_t*>(self, Boxes); made != nullptr) {
			const std::int32_t x = Get<std::int32_t>(made, BoxRect), y = Get<std::int32_t>(made, BoxRect + 4), w = Get<std::int32_t>(made, BoxRect + 8), h = Get<std::int32_t>(made, BoxRect + 12);
			if (sign) LabelSignsHoverBox(x, y, w, h);
			if (border) LabelBordersHoverBox(x, y, w, h);
		}
	}
	Shot box;
	if (!First(list, box)) return;
	box.at = DrawnAt = NowMs();
	const std::lock_guard<std::mutex> hold(Lock);
	Last = box;
}

}  // namespace

auto TipBoxDrawing() noexcept -> bool { return Drawing; }
auto TipBoxShown(std::uint64_t maxAgeMs) noexcept -> bool { return DrawnAt != 0 && NowMs() - DrawnAt <= maxAgeMs; }
auto TipBoxReal(float& l, float& t, float& r, float& b, std::uint64_t maxAgeMs) noexcept -> bool {
	const std::lock_guard<std::mutex> hold(Lock);
	if (Last.at == 0 || NowMs() - Last.at > maxAgeMs) return false;
	l = static_cast<float>(Last.l); t = static_cast<float>(Last.t); r = static_cast<float>(Last.r); b = static_cast<float>(Last.b);
	return true;
}
auto TipBoxStatus() noexcept -> const std::string& { return Status; }

void TipBoxInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	Status = Install(context, Draw, Next, Hook);
	context->LogInfo(("Tooltip places: " + Status + ".").c_str());
}

void TipBoxUnload() noexcept {
	Remove(Ctx, Hook);
}
