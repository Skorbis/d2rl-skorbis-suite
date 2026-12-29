// Skorbis QoL Bundle - Many Skill Points: Ctrl + click on a skill in the skill tree spends several points at once.
//
// The game's command for a skill point (0x3B, 5 bytes: skill, points minus one) has room for a number. A click sends one point, Shift + click sends
// the highest number there is = all points. The host then gives point after point and looks before each one: points left, the skills it needs, the
// character's level, the most points of the skill. The first no ends it, so a number that is too high does no harm.
// We only write our number into the command of a Ctrl + click before it leaves. No hook, no address, and nothing to do on the host.
// The character screen is not touched: the game has Ctrl = 5 and Shift = all there.
// Both clicks stand at the bottom of a skill's tooltip, in the skill tree only and where a point can go now (the loader gives us the text to edit).
// They look like the clicks of an item (click_footer.h). The plus buttons of the character screen: UI Bundle, Stat Tooltips.
// The number in the command: found by RuffnecKk (Bulk Skill Point Allocation, MIT), see CREDITS.md.
#include "qol.h"
#include "click_footer.h"
#include "settings_model.h"

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <string_view>

namespace {

namespace Net = D2RL::Network;
namespace Tip = D2RL::SharedEvents;
namespace Wid = D2RL::Widgets;

constexpr const char*   Sect        = "skill_points";
constexpr std::uint32_t CommandSize = 5;    // opcode, 16 bits skill, 16 bits points minus one
constexpr int           Least = 2, Most = 20;
constexpr std::uint32_t StatPoints  = 5;    // newskills of itemstatcost.txt: the points not yet spent

const D2RL::PluginContext*  Ctx     = nullptr;
const D2RL::NetworkService* Network = nullptr;
const D2RL::InputService*   Input   = nullptr;

const D2RL::SharedEventService* Events = nullptr;
const D2RL::StatService*        Stats  = nullptr;
const D2RL::UnitService*        Units  = nullptr;
Tip::ListenerHandle             Lines  = Tip::InvalidHandle;
const D2RL::LocalizationService* Words = nullptr;

namespace Ov = D2RL::Overlay;
const D2RL::OverlayService* Overlay = nullptr;
Ov::ListenerHandle          Frames  = Ov::InvalidListenerHandle;
std::atomic<std::uint64_t>  TipAt {0};     // the last tooltip with our lines
std::atomic<int>            TipLines {0};  // and how many lines it has
std::atomic_bool            Ready {false};
Net::OutgoingClientCommandWrapperHandle Wrapper = Net::InvalidOutgoingClientCommandWrapperHandle;

auto On() noexcept -> bool { return CfgBool("bundle", "enabled", true) && CfgBool(Sect, "enabled", true); }
auto Points() noexcept -> int { return std::clamp(static_cast<int>(CfgFloat(Sect, "ctrl_points", 5)), Least, Most); }

auto CtrlHeld() noexcept -> bool {
	D2RL::Input::InputState state {};
	state.structSize = D2RL::Input::InputStateSize;
	constexpr auto Ctrl = static_cast<std::uint32_t>(0x11);   // VK_CONTROL: either of the two
	return Input->getInputState(Ctx, &state) == D2RL::Input::Result::Success && D2RL::Input::IsKeyHeld(state, Ctrl);
}

auto __cdecl OnSend(const D2RL::PluginContext*, const Net::OutgoingClientCommandRequest* request, void*) noexcept -> Net::OutgoingClientCommandOutcome {
	constexpr auto Pass = Net::OutgoingClientCommandOutcome::PassThrough;   // sends it as it is, when we have not sent ours
	if (!Ready.load() || request == nullptr || request->bytes == nullptr || request->size != CommandSize || !On()
		|| !Net::HasOutgoingClientCommandRequestField(request, Net::OutgoingClientCommandRequestCallNextWithFieldEnd) || request->callNextWith == nullptr) return Pass;
	std::array<std::uint8_t, CommandSize> bytes {};
	std::copy_n(request->bytes, CommandSize, bytes.begin());
	if (bytes[3] != 0 || bytes[4] != 0 || !CtrlHeld()) return Pass;   // a number is there: Shift = all, or another plugin
	const int points = Points();
	bytes[3] = static_cast<std::uint8_t>(points - 1);
	if (request->callNextWith(request, bytes.data(), CommandSize) == Net::OutgoingClientCommandCallNextError) return Pass;
	try {
		Ctx->LogInfo(("Many Skill Points: up to " + std::to_string(points) + " points for skill " + std::to_string(bytes[1] | bytes[2] << 8) + ".").c_str());
	} catch (...) {
	}
	return Pass;
}

// ---- the two clicks in the tooltip (UI thread) ----

auto InSkillTree() noexcept -> bool {   // the skills on the two mouse buttons have such a tooltip too
	Wid::UiFocus focus {};
	focus.structSize = Wid::UiFocusSize;
	return Widgets->getUiFocus(Ctx, &focus) == Wid::Result::Success && std::string_view(focus.hovered.panelName).starts_with("SkillsTree");
}
auto PointsLeft() noexcept -> bool {
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	std::int32_t     points = 0;
	return Units->getLocalPlayer(Ctx, &player) == D2RL::Units::Result::Success
		&& Stats->readStat(Ctx, player, StatPoints, 0, D2RL::Stats::ValueKind::Effective, &points) == D2RL::Stats::Result::Success && points > 0;
}

// The game writes a skill that takes no point now in red, with "Required Level" (also when a skill before it is missing) or "Maximum Level Reached". Behind the
// green line over the bonuses it goes back to the colour of the text, 0 = white; without bonuses only the words tell.
auto TakesPoint(std::string_view text) -> bool {
	for (std::size_t at = text.find(SkFooter::Code); at != std::string_view::npos; at = text.find(SkFooter::Code, at + 1)) if (at + 4 < text.size() && text[at + 4] == '\n') return text[at + 3] == '0';
	for (const char* key : {"d2r:skilldesc3", "d2r:StrSkill116"}) {
		char words[256] {};
		if (Words->getStringByKey(Ctx, key, words, sizeof(words), nullptr) != D2RL::Localization::Result::Success) continue;
		std::string_view part(words);
		if (const auto number = part.find('%'); number != std::string_view::npos) part = number > 2 ? part.substr(0, number) : part.substr((std::min)(number + 2, part.size()));   // "Required Level: %d"
		if (part.size() > 2 && text.find(part) != std::string_view::npos) return false;
	}
	return true;
}

void __cdecl OnTooltip(const D2RL::PluginContext*, Tip::SkillTooltipEvent* event, void*) noexcept {
	if (event == nullptr || event->structSize < Tip::SkillTooltipEventSize || event->text == nullptr || event->replacement == nullptr || event->length == 0 || !Ready.load() || !On()
		|| !InSkillTree() || !PointsLeft() || PadInUse()) return;
	try {
		const std::string_view old(event->text, event->length);
		if (!TakesPoint(old)) return;
		const std::string text = SkFooter::WithClicks(old, Points(), SkFooter::Order::BottomUp);
		if (text.size() >= event->replacementCapacity) return;
		std::memcpy(event->replacement, text.c_str(), text.size() + 1);
		event->replacementLength = static_cast<std::uint32_t>(text.size());
		TipLines.store(SkFooter::Lines(text));
		TipAt.store(NowMs());
	} catch (...) {
		event->replacementLength = 0;
	}
}

// overlay thread: the thin line in the empty line between the skill and our clicks
auto __cdecl DrawLine(const D2RL::PluginContext* context, const Ov::Frame* frame, void*) noexcept -> Ov::FrameResult {
	const auto at = TipAt.load();
	float l = 0, t = 0, r = 0, b = 0;
	if (at == 0 || NowMs() - at > 100 || !TipBoxReal(l, t, r, b, 100)) return Ov::FrameResult::Nothing;
	SkFooter::Line({context, Overlay, frame->canvas}, l, t, r, b, TipLines.load(), frame->screenHeight);
	return Ov::FrameResult::Drawn;
}

void AddLines(const D2RL::PluginContext* context) noexcept {   // without them the clicks work all the same
	Tip::SkillTooltipListener listener {};
	listener.structSize = Tip::SkillTooltipListenerSize;
	listener.priority   = -100;   // after those who change the text itself
	listener.callback   = OnTooltip;
	if (D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceGetUiFocusFieldEnd)
		&& context->QueryService(&Words) == D2RL::ServiceQueryResult::Success && D2RL::HasLocalizationServiceField(Words, D2RL::LocalizationServiceRequiredSize)
		&& context->QueryService(&Units) == D2RL::ServiceQueryResult::Success && D2RL::HasUnitServiceField(Units, D2RL::UnitServiceGetLocalPlayerFieldEnd)
		&& context->QueryService(&Stats) == D2RL::ServiceQueryResult::Success && D2RL::HasStatServiceField(Stats, static_cast<std::uint32_t>(offsetof(D2RL::StatService, readStat) + sizeof(D2RL::Stats::ReadStatFn)))
		&& context->QueryService(&Events) == D2RL::ServiceQueryResult::Success && D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceSkillTooltipFieldEnd)
		&& Events->registerSkillTooltipListener(context, &listener, &Lines) == Tip::Result::Success) {
		const Ov::FrameListenerRegistration draw {.structSize = Ov::FrameListenerRegistrationSize, .flags = 0, .priority = 1, .reserved = 0,
			.phase = Ov::Phase::AfterGameUi, .minIntervalMs = 0, .callback = DrawLine, .userData = nullptr};
		if (context->QueryService(&Overlay) != D2RL::ServiceQueryResult::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)
			|| Overlay->registerFrameListener(context, &draw, &Frames) != Ov::Result::Success) Frames = Ov::InvalidListenerHandle;   // then without the thin line
		return;
	}
	Lines = Tip::InvalidHandle;
	context->LogInfo("Many Skill Points: our clicks are not in the tooltips of the skill tree (this D2RLoader has no way to it).");
}

auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {
		N("Points: Ctrl + click", Sect, "ctrl_points", "5", Least, Most, 1, U::Int),
		X("In the skill tree, the tooltip of a skill says so too."),
		X("It stops when no point is left, at your"),
		X("level's limit and at the skill's highest level."),
		X("Shift + click spends all points: the game does that itself,"),
		X("also with this switched off. On the character screen the"),
		X("game has both: Ctrl = 5 points, Shift = all."),
	};
}
auto Note() -> const char* { return Ready.load() ? nullptr : "Does not work with this D2RLoader version"; }

}  // namespace

void SkillPointsSettings() noexcept {
	SkModel::RegisterSection({
		.name = "Many Skill Points",
		.desc = "Ctrl + click spends several points",
		.enSection = Sect,
		.enKey = "enabled",
		.enDefault = "true",
		.items = Items,
		.note = Note,
	});
}

auto SkillPointsStatus() -> std::string {
	return "Many Skill Points: " + (!Ready.load() ? std::string("off: needs D2RLoader 1.4.2 or newer") : On() ? "on, Ctrl + click = " + std::to_string(Points()) + (Lines == Tip::InvalidHandle ? ", not in the tooltips" : "") : "off");
}

auto SkillPointsInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	if (context->QueryService(&Network) != D2RL::ServiceQueryResult::Success || !D2RL::HasNetworkServiceField(Network, D2RL::NetworkServiceUnwrapOutgoingClientCommandFieldEnd)
		|| context->QueryService(&Input) != D2RL::ServiceQueryResult::Success || !D2RL::HasInputServiceField(Input, D2RL::InputServiceGetInputStateFieldEnd)) return false;
	const Net::OutgoingClientCommandWrapperRegistration out {Net::OutgoingClientCommandWrapperRegistrationSize, D2RL::ClientCommands::NewSkillOpcode, OnSend, nullptr};
	Ready.store(Network->wrapOutgoingClientCommand(context, &out, &Wrapper) == Net::Result::Success);
	if (Ready.load()) AddLines(context);
	return Ready.load();
}

void SkillPointsUnload() noexcept {
	Ready.store(false);
	if (Lines != Tip::InvalidHandle) (void)Events->unregisterSkillTooltipListener(Ctx, Lines);
	Lines = Tip::InvalidHandle;
	if (Frames != Ov::InvalidListenerHandle) (void)Overlay->unregisterListener(Ctx, Frames);
	Frames = Ov::InvalidListenerHandle;
	if (Wrapper != Net::InvalidOutgoingClientCommandWrapperHandle) (void)Network->unwrapOutgoingClientCommand(Ctx, Wrapper);
	Wrapper = Net::InvalidOutgoingClientCommandWrapperHandle;
}
