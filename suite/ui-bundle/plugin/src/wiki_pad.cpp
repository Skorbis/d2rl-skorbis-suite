// Skorbis UI Bundle - the Skorbis Ingame Wiki with a controller.
//
// The Wiki is a data mod without a plugin and its pages are made for the mouse: with a controller the game does nothing in them. While it is open
// this module takes the controller's buttons:
//   LB / RB   main tabs           LT / RT          sub tabs            D-pad left / right   third row
//   sticks    scroll              D-pad up / down  section by section  A   next level of a mercenary page       B, Start   close
// Pages change by the game's own message (the one the tabs send), scrolling moves the inner widget "View" of the page's ScrollViewWidget and the
// handle of its scroll bar. Everything over the SDK, no hook. A page changed by a click of the mouse comes in
// through WikiPadOnUiMessage.
// The Wiki writes the list of its pages (controller\skorbis-ingame-wiki\pages.txt, see its layout.js pad_page) and its controller layout with the
// widgets PadLB ... PadHelp for the signs. Without these files (older Wiki, or none) this module does nothing.
// The loader takes four controller listeners of a plugin and all are in use, so while the Wiki is closed this one hands every event on to the stat book in the
// Character window (StatBookPadInput, character_tab.inc).
// Threads: the input listener only queues, the rest runs in the client update callback (UI thread).

#include "bundle.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

extern const D2RL::WidgetService* widgets;
extern const D2RL::ThreadService* threads;

namespace {
using D2RL::Input::ControllerButton;
using WH = D2RL::Widgets::WidgetHandle;
constexpr WH None = D2RL::Widgets::InvalidHandle;
constexpr const char* Root   = "skorbis-ingame-wiki/SkorbisWiki";   // and the start of every page's name
constexpr const char* List   = "data/global/ui/layouts/controller/skorbis-ingame-wiki/pages.txt";
constexpr const char* First  = "ItWeaponBases";                     // the page the root opens
constexpr float BarHeight    = 1233;                                // = the Wiki's layout.js BAR_H
constexpr int   HoldFirst = 400, HoldNext = 130;                    // ms, a held D-pad

enum Row { Top, Sub, Third, Rows };
struct Page {
	std::string name;
	float view = 0, total = 0;
	std::array<std::string, Rows> before, after;
	std::array<float, Rows> half {};
	std::string level;
	std::vector<float> marks;
};
constexpr std::uint32_t Bit(ControllerButton b) { return static_cast<std::uint32_t>(b); }
constexpr std::uint32_t Ways = Bit(ControllerButton::DPadUp) | Bit(ControllerButton::DPadDown) | Bit(ControllerButton::DPadLeft) | Bit(ControllerButton::DPadRight);

const D2RL::PluginContext* Ctx = nullptr;
const D2RL::InputService*  Input = nullptr;
D2RL::Input::ListenerHandle  Listener = D2RL::Input::InvalidListenerHandle;
D2RL::Threads::CallbackHandle Update = D2RL::Threads::InvalidCallbackHandle;
std::vector<Page> Pages;

// listener -> UI thread
std::atomic<bool>  Open {false};
std::atomic<float> LeftY {0}, RightY {0};
std::atomic<std::uint32_t> Way {0};
std::uint32_t      Owned = 0;   // listener only: buttons whose press the game did not get
std::mutex         Lock;
std::vector<std::uint32_t> Queue;

// UI thread
const Page* Now = nullptr;
WH          View = None, Handle = None;
float       Offset = 0, Goal = -1, HandleY = -1, HandleRoom = 0;
std::uint32_t Held = 0;
std::string Clicked;   // the page a tab was clicked for
int         HeldMs = 0, SinceLook = 0, StickMs = 0;

auto Find(WH parent, const char* name) -> WH {
	WH h = None;
	return parent != None && widgets->findWidget(Ctx, parent, name, &h) == D2RL::Widgets::Result::Success ? h : None;
}
auto Panel(const std::string& name) -> WH {
	WH h = None;
	return widgets->findPanel(Ctx, name.c_str(), &h) == D2RL::Widgets::Result::Success ? h : None;
}
// a window that was closed stays there, hidden
auto Shown(WH h) -> bool {
	D2RL::Widgets::State s {};
	return h != None && widgets->getWidgetState(Ctx, h, &s) == D2RL::Widgets::Result::Success && s.visible && s.enabled;
}
void Send(const char* target, const char* command, const std::string& text) {
	D2RL::Widgets::UiAction a {};
	a.structSize = D2RL::Widgets::UiActionSize;
	a.target     = target;
	a.command    = command;
	a.text       = text.c_str();
	(void)widgets->dispatchUiAction(Ctx, &a);
}

// ---- the list of pages ----
void ReadPages(const D2RL::PluginContext* context) {   // not while the plugins load: the game can not open its files yet
	const D2RL::ResourceService* files = nullptr;
	if (context->QueryService(&files) != D2RL::ServiceQueryResult::Success || !D2RL::HasResourceServiceField(files, D2RL::ResourceServiceCloseGameFileFieldEnd)) return;
	D2RL::Resources::GameFileHandle file {};
	if (const auto done = files->openGameFile(context, List, &file); done != D2RL::Resources::Result::Success) {
		context->LogInfo(("Wiki with a controller: no list of pages (" + std::to_string(static_cast<unsigned>(done)) + ").").c_str());
		return;
	}
	std::uint64_t size = 0;
	std::string text;
	if (files->getGameFileSize(context, file, &size) == D2RL::Resources::Result::Success && size > 0 && size < 1024 * 1024) {
		text.resize(static_cast<std::size_t>(size));
		std::uint32_t got = 0;
		if (files->readGameFile(context, file, 0, text.data(), static_cast<std::uint32_t>(size), &got) != D2RL::Resources::Result::Success) got = 0;
		text.resize(got);
	}
	(void)files->closeGameFile(context, file);
	const auto split = [](std::string_view s, char by) {
		std::vector<std::string> out;
		for (std::size_t at = 0;;) {
			const auto end = s.find(by, at);
			out.emplace_back(s.substr(at, end == std::string_view::npos ? end : end - at));
			if (end == std::string_view::npos) return out;
			at = end + 1;
		}
	};
	const auto num = [](const std::string& s) { return static_cast<float>(std::atof(s.c_str())); };
	for (auto& line : split(text, '\n')) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		const auto f = split(line, '|');
		if (f.size() != 14 || f[0].empty()) continue;
		Page p;
		p.name = f[0]; p.view = num(f[1]); p.total = num(f[2]); p.level = f[12];
		for (std::size_t r = 0; r < Rows; ++r) { p.before[r] = f[3 + r * 3]; p.after[r] = f[4 + r * 3]; p.half[r] = num(f[5 + r * 3]); }
		if (!f[13].empty()) for (const auto& y : split(f[13], ',')) p.marks.push_back(num(y));
		Pages.push_back(std::move(p));
	}
	context->LogInfo(("Wiki with a controller: " + std::to_string(Pages.size()) + " pages.").c_str());
}
auto PageOf(const std::string& name) -> const Page* {
	for (const auto& p : Pages) if (p.name == name) return &p;
	return nullptr;
}

// ---- signs ----
auto Sign(ControllerButton b, const char* fallback) -> std::string {
	char t[128] {};
	std::uint32_t need = 0;
	if (D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetGlyphTextFieldEnd) && widgets->getGlyphText(Ctx, b, t, sizeof(t), &need) == D2RL::Widgets::Result::Success && t[0] != 0) return t;
	return fallback;
}
void Put(WH root, const char* name, bool on, float middle, const std::string& text) {
	const WH h = Find(root, name);
	if (h == None) return;
	(void)widgets->setWidgetVisible(Ctx, h, on);
	if (!on) return;
	D2RL::Widgets::Rect r {};
	if (widgets->getWidgetRect(Ctx, h, &r) == D2RL::Widgets::Result::Success) {
		r.x = static_cast<decltype(r.x)>(middle - static_cast<float>(r.width) / 2);
		(void)widgets->setWidgetRect(Ctx, h, &r);
	}
	(void)widgets->setText(Ctx, h, text.c_str());
}
void Signs(WH root) {
	if (Now == nullptr) return;
	const auto row = [&](Row r, const char* l, const char* rr, ControllerButton a, ControllerButton b, const char* fa, const char* fb) {
		const bool on = !Now->after[r].empty();
		Put(root, l, on, -Now->half[r] - 70, Sign(a, fa));
		Put(root, rr, on, Now->half[r] + 70, Sign(b, fb));
	};
	row(Top, "PadLB", "PadRB", ControllerButton::LeftBumper, ControllerButton::RightBumper, "LB", "RB");
	row(Sub, "PadLT", "PadRT", ControllerButton::LeftTrigger, ControllerButton::RightTrigger, "LT", "RT");
	row(Third, "PadLeft", "PadRight", ControllerButton::DPadLeft, ControllerButton::DPadRight, "<", ">");
	std::string help;
	const auto add = [&](const std::string& sign, const char* what) { help += (help.empty() ? "" : "          ") + sign + "  " + what; };
	if (Now->total > Now->view) {
		add(Sign(ControllerButton::RightStick, "Stick"), "Scroll");
		if (Now->marks.size() > 1) add(Sign(ControllerButton::DPadUp, "Up") + " " + Sign(ControllerButton::DPadDown, "Down"), "Section");
	}
	if (!Now->level.empty()) add(Sign(ControllerButton::A, "A"), "Next level");
	add(Sign(ControllerButton::B, "B"), "Close");
	if (const WH h = Find(root, "PadHelp"); h != None) (void)widgets->setText(Ctx, h, help.c_str());
}

// ---- scrolling ----
auto Most() -> float { return Now != nullptr ? (std::max)(0.0F, Now->total - Now->view) : 0.0F; }
void ScrollTo(float y) {
	Offset = std::clamp(y, 0.0F, Most());
	D2RL::Widgets::Rect r {};
	if (View == None || widgets->getWidgetRect(Ctx, View, &r) != D2RL::Widgets::Result::Success) { View = None; return; }
	const auto to = static_cast<decltype(r.y)>(std::lround(-Offset));
	if (r.y == to) return;
	r.y = to;
	(void)widgets->setWidgetRect(Ctx, View, &r);
	if (Handle == None || Most() <= 0 || widgets->getWidgetRect(Ctx, Handle, &r) != D2RL::Widgets::Result::Success) return;
	r.y = static_cast<decltype(r.y)>(std::lround((BarHeight - static_cast<float>(r.height)) * Offset / Most()));
	(void)widgets->setWidgetRect(Ctx, Handle, &r);
}
auto MarkTop(float y) -> float { return y - 60; }   // the title of the section with a little room above it
void Section(int way) {
	if (Now == nullptr) return;
	const float from = Goal >= 0 ? Goal : Offset;
	float to = way > 0 ? Most() : 0;
	for (const float m : Now->marks) {
		const float y = std::clamp(MarkTop(m), 0.0F, Most());
		if (way > 0 && y > from + 8) { to = (std::min)(to, y); break; }
		if (way < 0 && y < from - 8) to = (std::max)(to, y);
	}
	// a page without a list of sections: one view after the other
	const float step = Now->view * 0.85F;
	Goal = Now->marks.size() > 1 ? to : std::clamp(to, from - step, from + step);
}

// ---- pages ----
void Look(const Page* page) {   // takes over the widgets of the page that is shown now
	Now  = page;
	Goal = -1;
	View = Handle = None;
	Offset = 0;
	if (page == nullptr) return;
	const WH panel = Panel(Root + page->name);
	View   = Find(Find(Find(panel, "CenterSection"), "ScrollView"), "View");
	Handle = Find(Find(Find(Find(panel, "ScrollBarSection"), "ScrollController"), "Bar"), "Indicator");
	D2RL::Widgets::Rect r {};
	if (View != None && widgets->getWidgetRect(Ctx, View, &r) == D2RL::Widgets::Result::Success) Offset = -static_cast<float>(r.y);   // a page keeps its place
}
auto ShownPage() -> const Page* {   // the root always opens its first page
	if (const Page* p = PageOf(First); p != nullptr && Shown(Panel(Root + p->name))) return p;
	for (const auto& p : Pages) if (Shown(Panel(Root + p.name))) return &p;
	return nullptr;
}
void Go(const std::string& name, WH root, bool samePlace = false) {
	const Page* to = PageOf(name);
	if (to == nullptr || to == Now) return;
	// the next level of a mercenary: stay in the same section
	float place = -1;
	if (samePlace && Now != nullptr && to->marks.size() == Now->marks.size()) {
		place = Offset;
		for (std::size_t i = 0; i < to->marks.size(); ++i) if (MarkTop(Now->marks[i]) <= Offset + 8) place = Offset - Now->marks[i] + to->marks[i];
	}
	Send("SettingsPanelMessage", "CheckChanges", Root + name);
	Look(to);
	if (place >= 0) ScrollTo(place);
	Signs(root);
}
void Close() {
	Open.store(false);
	Way.store(0);
	LeftY.store(0);
	RightY.store(0);
	Now = nullptr;
	View = Handle = None;
	Held = 0;
	SinceLook = 0;
	Clicked.clear();
}

void Press(std::uint32_t code, WH root) {
	const auto button = static_cast<ControllerButton>(code);
	if (button == ControllerButton::B || button == ControllerButton::Start) { Send("PanelManager", "ClosePanel", Root); return; }   // works without the list of pages too
	if (Now == nullptr) return;
	switch (button) {
	case ControllerButton::LeftBumper:   Go(Now->before[Top], root); break;
	case ControllerButton::RightBumper:  Go(Now->after[Top], root); break;
	case ControllerButton::LeftTrigger:  Go(Now->before[Sub], root); break;
	case ControllerButton::RightTrigger: Go(Now->after[Sub], root); break;
	case ControllerButton::DPadLeft:     Go(Now->before[Third], root); break;
	case ControllerButton::DPadRight:    Go(Now->after[Third], root); break;
	case ControllerButton::DPadUp:       Section(-1); break;
	case ControllerButton::DPadDown:     Section(1); break;
	case ControllerButton::A:            Go(Now->level, root, true); break;
	default: break;
	}
}

void __cdecl OnUpdate(const D2RL::PluginContext*, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
	const int ms = event != nullptr ? (std::min)(static_cast<int>(event->elapsedMs), 100) : 16;
	if (!Open.load()) {
		SinceLook += ms;
		if (SinceLook < 60) return;
		SinceLook = 0;
	}
	try {
		const WH root = Panel(Root);
		if (!Shown(root) || Find(root, "PadHelp") == None) {   // closed, or the Wiki for the mouse
			if (Open.load()) Close();
			return;
		}
		if (!Open.load()) {
			{ std::lock_guard<std::mutex> g(Lock); Queue.clear(); }
			if (static bool read = false; !read) { read = true; ReadPages(Ctx); }
			Open.store(true);
		}
		if (Now == nullptr) {
			SinceLook += ms;
			if (SinceLook >= 60) { SinceLook = 0; Look(ShownPage()); Signs(root); }
		}
		std::vector<std::uint32_t> todo;
		{ std::lock_guard<std::mutex> g(Lock); todo.swap(Queue); }
		for (const auto code : todo) Press(code, root);
		if (!Clicked.empty()) {
			if (const Page* to = PageOf(Clicked); to != nullptr && to != Now) { Look(to); Signs(root); }
			Clicked.clear();
		}

		const auto way = Way.load();
		if (way != Held) { Held = way; HeldMs = 0; }
		else if (way != 0) {
			HeldMs += ms;
			if (HeldMs > HoldFirst + HoldNext) { HeldMs = HoldFirst; Press(way, root); }
		}

		const float l = LeftY.load(), r = RightY.load(), stick = std::fabs(r) > std::fabs(l) ? r : l;
		if (std::fabs(stick) > 0.25F) {
			StickMs = (std::min)(StickMs + ms, 9000);
			const float force = (std::fabs(stick) - 0.25F) / 0.75F;
			Goal = -1;
			ScrollTo(Offset + (stick > 0 ? -1.0F : 1.0F) * force * force * (1500.0F + static_cast<float>(StickMs)) * static_cast<float>(ms) / 1000.0F);
		} else {
			StickMs = 0;
			if (Goal >= 0) {   // a jump glides, so the eye can follow it
				const float left = Goal - Offset;
				if (std::fabs(left) < 3) { ScrollTo(Goal); Goal = -1; }
				else ScrollTo(Offset + left * (std::min)(1.0F, static_cast<float>(ms) / 70.0F) + (left > 0 ? 1.0F : -1.0F));
			}
		}
	} catch (...) {}
}

auto __cdecl OnInput(const D2RL::PluginContext*, D2RL::Input::InputEvent* event, void*) noexcept -> D2RL::Input::InputEventResult {
	using namespace D2RL::Input;
	if (event == nullptr || event->device != InputDevice::Controller) return InputEventResult::Native;
	const auto next = [event] { return StatBookPadInput(event) ? InputEventResult::Consume : InputEventResult::Native; };
	const bool open = Open.load();
	const std::uint32_t code = event->code;
	if (event->kind == InputEventKind::Axis) {
		if (!open) return next();
		if (code == static_cast<std::uint32_t>(ControllerAxis::LeftStick)) LeftY.store(event->axisY);
		else if (code == static_cast<std::uint32_t>(ControllerAxis::RightStick)) RightY.store(event->axisY);
		return InputEventResult::Consume;
	}
	if (event->kind == InputEventKind::Down && open) {
		if ((code & Ways) != 0) Way.store(code);
		Owned |= code;
		try { std::lock_guard<std::mutex> g(Lock); if (Queue.size() < 16) Queue.push_back(code); } catch (...) {}
		return InputEventResult::Consume;
	}
	if (event->kind == InputEventKind::Down) return next();
	// the game gets the end of a press exactly when it got the press
	if ((Owned & code) == 0) return next();
	if (event->kind != InputEventKind::Repeat) {
		Owned &= ~code;
		if (Way.load() == code) Way.store(0);
	}
	return InputEventResult::Consume;
}
}  // namespace

void WikiPadInit(const D2RL::PluginContext* context) noexcept {
	try {
		Ctx = context;
		if (context->QueryService(&Input) != D2RL::ServiceQueryResult::Success || !D2RL::HasInputServiceField(Input, D2RL::InputServiceUnregisterListenerFieldEnd)
			|| !D2RL::HasThreadServiceField(threads, D2RL::ThreadServiceUnregisterCallbackFieldEnd) || !D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceSetWidgetRectFieldEnd)) {
			context->LogInfo("Wiki with a controller: this D2RLoader lacks the needed services.");
			return;
		}
		D2RL::Threads::ClientUpdateCallbackRegistration update {};
		update.structSize = D2RL::Threads::ClientUpdateCallbackRegistrationSize;
		update.callback   = OnUpdate;
		D2RL::Input::InputListenerRegistration pad {};
		pad.structSize = D2RL::Input::InputListenerRegistrationSize;
		pad.priority   = 60;   // before the stash search: the Wiki can lie over everything
		pad.stage      = D2RL::Input::InputStage::First;
		pad.devices    = static_cast<std::uint32_t>(D2RL::Input::InputDeviceMask::Controller);
		pad.events     = static_cast<std::uint32_t>(D2RL::Input::InputEventMask::ControllerButton) | static_cast<std::uint32_t>(D2RL::Input::InputEventMask::ControllerAxis);
		pad.callback   = OnInput;
		const bool ok = threads->registerClientUpdateCallback(context, &update, &Update) == D2RL::Threads::Result::Success
			&& Input->registerInputListener(context, &pad, &Listener) == D2RL::Input::Result::Success;
		if (!ok) context->LogInfo("Wiki with a controller: OFF, the loader took no listener.");
	} catch (...) {}
}

auto WikiPadListens() noexcept -> bool { return Listener != D2RL::Input::InvalidListenerHandle; }

void WikiPadOnUiMessage(const D2RL::SharedEvents::UiMessageEvent* event) noexcept {
	if (!Open.load() || event == nullptr || event->command == nullptr || event->text == nullptr || std::string_view(event->command) != "CheckChanges") return;
	const std::string_view text(event->text), root(Root);
	try { if (text.substr(0, root.size()) == root) Clicked = text.substr(root.size()); } catch (...) {}
}

void WikiPadUnload() noexcept {
	if (Input != nullptr && Listener != D2RL::Input::InvalidListenerHandle) (void)Input->unregisterListener(Ctx, Listener);
	if (Update != D2RL::Threads::InvalidCallbackHandle) (void)threads->unregisterCallback(Ctx, Update);
	Listener = D2RL::Input::InvalidListenerHandle;
	Update   = D2RL::Threads::InvalidCallbackHandle;
}
