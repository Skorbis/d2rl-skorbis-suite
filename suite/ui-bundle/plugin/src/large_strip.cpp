// Skorbis UI Bundle - Large Font Mode: the game's art strip under our windows.
//
// In its large look the game puts a strip of art below a window (PanelBordersPanel > LeftBorderImage / RightBorderImage), 1348 wide like its
// own large windows. Ours are taller and narrower and bring their own base in their own width (shared/d2rmm/large_font.js), so the game's
// strip would stand out at the side. It is hidden while one of our tall windows is open on that side and comes back for the game's own
// windows. Nothing happens in the normal look. Without this the windows work the same, only the corner of the strip is seen.

#include "bundle.h"
#include "large_font.h"

#include <D2RLPlugin/overlay.h>

#include <array>
#include <atomic>

namespace {

using WH = D2RL::Widgets::WidgetHandle;
constexpr WH  None  = D2RL::Widgets::InvalidHandle;
constexpr int TallH = 1713;   // our windows; the game's are 1507

const D2RL::PluginContext*    Ctx     = nullptr;
const D2RL::OverlayService*   Overlay = nullptr;
D2RL::Overlay::CallbackHandle FrameCb = D2RL::Overlay::InvalidCallbackHandle;
std::atomic_bool              Queued {false};
std::uint64_t                 ReadAt = 0;

constexpr const char* LeftWindows[]  = {"BankExpansionLayout", "CharacterStatsPanel", "HirelingInventoryPanel", "HoradricCubeLayout", "WaypointsPanelExpansion",
	"WaypointsPanelOriginal", "skorbis-safeguards-bundle/VaultPanel", "skorbis-qol-bundle/ArmoryPanel"};
constexpr const char* RightWindows[] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"};

auto OursOpen(const char* name) -> bool {
	WH h = None;
	D2RL::Widgets::State state {};
	D2RL::Widgets::Rect  rect {};
	return widgets->findPanel(Ctx, name, &h) == D2RL::Widgets::Result::Success && widgets->getWidgetState(Ctx, h, &state) == D2RL::Widgets::Result::Success && state.visible
		&& widgets->getWidgetRect(Ctx, h, &rect) == D2RL::Widgets::Result::Success && rect.height >= TallH - 2;
}

struct Side { const char* image; bool hidden; };
std::array<Side, 2> Sides {{{"LeftBorderImage", false}, {"RightBorderImage", false}}};

void Set(Side& side, bool ours) {
	if (!ours && !side.hidden) return;   // the game's own business
	WH panel = None, image = None;
	D2RL::Widgets::State state {};
	if (widgets->findPanel(Ctx, "PanelBordersPanel", &panel) != D2RL::Widgets::Result::Success || widgets->findWidget(Ctx, panel, side.image, &image) != D2RL::Widgets::Result::Success
		|| widgets->getWidgetState(Ctx, image, &state) != D2RL::Widgets::Result::Success) return;
	if (state.visible == ours) (void)widgets->setWidgetVisible(Ctx, image, !ours);   // read every time: the game may build its UI new
	side.hidden = ours;
}

void __cdecl Poll(const D2RL::PluginContext*, void*) noexcept {
	Queued.store(false);
	if (const std::uint64_t now = SkorbisNowMs(); now - ReadAt > 1000) {
		ReadAt = now;
		SkLargeFont::Refresh(Ctx, Overlay);
	}
	const bool large = SkLargeFont::TextPercent.load() > 100;
	if (!large && !Sides[0].hidden && !Sides[1].hidden) return;
	bool left = large && CharmInventoryOpen(), right = false;
	for (const char* name : LeftWindows) left = left || (large && OursOpen(name));
	for (const char* name : RightWindows) right = right || (large && OursOpen(name));
	Set(Sides[0], left);
	Set(Sides[1], right);
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame*, void*) noexcept {   // every frame, or the strip flashes when a window opens
	if (Queued.exchange(true)) return;
	if (threads->runOnUiThread(context, Poll, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
}

}  // namespace

void LargeStripInit(const D2RL::PluginContext* context) noexcept {
	Ctx = context;
	if (!D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceSetWidgetRectFieldEnd) || context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success
		|| !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceGetProfileTextStyleFieldEnd)) return;   // an older loader: the mode is not known
	const D2RL::Overlay::CallbackRegistration reg {D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi, -5, OnFrame, nullptr};
	if (Overlay->registerFrameCallback(context, &reg, &FrameCb) != D2RL::Overlay::Result::Success) context->LogInfo("Large Font Mode: overlay callback refused, the game's art strip stays under our windows.");
}

void LargeStripUnload() noexcept {
	if (Overlay != nullptr && FrameCb != D2RL::Overlay::InvalidCallbackHandle && Ctx != nullptr) {
		(void)Overlay->unregisterFrameCallback(Ctx, FrameCb);
		FrameCb = D2RL::Overlay::InvalidCallbackHandle;
	}
}
