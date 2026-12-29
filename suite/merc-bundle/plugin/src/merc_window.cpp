// Skorbis Merc Bundle - the Physical Resistance row of the mercenary window, when the Skorbis UI Bundle is not there.
//
// The data mod lays the row out (title SkorbisMercPhysResistTitle, value SkorbisMercPhysResistText), but outside the screen. With the UI
// Bundle its plugin brings the row in, with its own tooltip; without it nobody did and the box in the window stayed empty. SDK only.
// The value is read on the host's side (as the portraits do), the window is filled on the UI thread.

#include "merc.h"

#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>

namespace {

namespace Wid = D2RL::Widgets;

constexpr std::uint32_t PhysicalResist = 36;   // itemstatcost.txt damageresist
constexpr int           Unknown        = -100000;

const D2RL::PluginContext*                Ctx     = nullptr;
const D2RL::WidgetService*                Widgets = nullptr;
const D2RL::StatService*                  Stats   = nullptr;
const D2RL::PluginCommunicationService*   Comm    = nullptr;
std::atomic_int  Value {Unknown};
std::atomic_uint Wanted {0xFFFFFFFFU};       // the unit id the window shows
std::atomic_bool Queued {false};
std::chrono::steady_clock::time_point Last {};
int              UiBundle = -1;              // -1 = not looked yet (it may load after us), 0 = not there, 1 = there

auto UiBundleThere() -> bool {
	if (UiBundle < 0) {
		bool found = false;
		const auto look = [](const D2RL::PluginCommunication::PluginListEntry* entry, void* user) noexcept -> bool {
			if (std::strcmp(entry->id, "skorbis-ui-bundle") != 0 || entry->state != D2RL::PluginCommunication::PluginState::Active) return true;
			*static_cast<bool*>(user) = true;
			return false;
		};
		std::uint32_t count = 0;
		if (Comm->forEachPlugin(Ctx, look, &found, &count) != D2RL::PluginCommunication::Result::Success && !found) return true;   // not known: leave the row alone
		UiBundle = found ? 1 : 0;
	}
	return UiBundle == 1;
}

void __cdecl Read(const D2RL::PluginContext*, void*) noexcept {
	try {
		int value = Unknown;
		const auto mercs = FindMercs(Ctx);
		const auto shown = std::find_if(mercs.begin(), mercs.end(), [](const Merc& one) { return one.id == Wanted.load(); });
		const Merc* const him = shown != mercs.end() ? &*shown : mercs.size() == 1 ? &mercs.front() : nullptr;
		std::int32_t now = 0;
		if (him != nullptr && Stats->readStat(Ctx, him->unit, PhysicalResist, 0, D2RL::Stats::ValueKind::Effective, &now) == D2RL::Stats::Result::Success) value = now;
		Value.store(value);
	} catch (...) {
	}
}

// UI thread
void __cdecl Fill(const D2RL::PluginContext*, void*) noexcept {
	Queued.store(false);
	Last = std::chrono::steady_clock::now();
	try {
		Wid::WidgetHandle window = Wid::InvalidHandle;
		Wid::State        state {};
		if (UiBundleThere() || Widgets->findPanel(Ctx, "HirelingInventoryPanel", &window) != Wid::Result::Success
			|| Widgets->getWidgetState(Ctx, window, &state) != Wid::Result::Success || !state.visible) {
			Value.store(Unknown);
			return;
		}
		const std::uint32_t unit = SeveralLive() ? SeveralSeen().shown : 0xFFFFFFFFU;
		if (Wanted.exchange(unit) != unit) Value.store(Unknown);
		(void)Threads->runOnGameThread(Ctx, Read, nullptr);   // for the next look
		static constexpr const char* Row[2][2] = {{"SkorbisMercPhysResistTitle", "FireResistanceTitle"}, {"SkorbisMercPhysResistText", "FireText"}};
		for (const auto& pair : Row) {
			Wid::WidgetHandle mine = Wid::InvalidHandle, fire = Wid::InvalidHandle;
			Wid::Rect         at {}, ref {};
			if (Widgets->findWidget(Ctx, window, pair[0], &mine) != Wid::Result::Success || Widgets->findWidget(Ctx, window, pair[1], &fire) != Wid::Result::Success
				|| Widgets->getWidgetRect(Ctx, mine, &at) != Wid::Result::Success || Widgets->getWidgetRect(Ctx, fire, &ref) != Wid::Result::Success) return;
			if (at.x != ref.x) {
				at.x = ref.x;
				(void)Widgets->setWidgetRect(Ctx, mine, &at);
			}
			if (&pair == &Row[1]) (void)Widgets->setText(Ctx, mine, Value.load() == Unknown ? "--" : (std::to_string(Value.load()) + "%").c_str());
		}
	} catch (...) {
	}
}

auto __cdecl OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept -> D2RL::SharedEvents::UiMessageAction {
	if (event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize || UiBundle == 1 || Queued.load()) return D2RL::SharedEvents::UiMessageAction::Continue;
	const bool panel = event->target != nullptr && std::strcmp(event->target, "PanelManager") == 0;
	if (!panel && std::chrono::steady_clock::now() - Last < std::chrono::milliseconds(300)) return D2RL::SharedEvents::UiMessageAction::Continue;
	Queued.store(true);
	if (Threads->runOnUiThread(Ctx, Fill, nullptr) != D2RL::Threads::Result::Success) Queued.store(false);
	return D2RL::SharedEvents::UiMessageAction::Continue;
}

}  // namespace

void MercWindowInit(const D2RL::PluginContext* context) noexcept {
	using Query = D2RL::ServiceQueryResult;
	const D2RL::SharedEventService* events = nullptr;
	Ctx = context;
	if (Threads == nullptr || Units == nullptr || context->QueryService(&Widgets) != Query::Success || !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceSetTooltipTextFieldEnd)
		|| context->QueryService(&Stats) != Query::Success || !D2RL::HasStatServiceField(Stats, D2RL::StatServiceRequiredSize) || Stats->readStat == nullptr
		|| context->QueryService(&Comm) != Query::Success || !D2RL::HasPluginCommunicationServiceField(Comm, D2RL::PluginCommunicationServiceForEachPluginFieldEnd)
		|| context->QueryService(&events) != Query::Success) return;
	D2RL::SharedEvents::UiMessageListener listener {};
	listener.structSize = D2RL::SharedEvents::UiMessageListenerSize;
	listener.callback   = OnUiMessage;
	D2RL::SharedEvents::ListenerHandle handle = D2RL::SharedEvents::InvalidHandle;
	if (events->registerUiMessageListener(context, &listener, &handle) != D2RL::SharedEvents::Result::Success)
		context->LogInfo("Mercenary window: no Physical Resistance row (the loader took no listener).");
}
