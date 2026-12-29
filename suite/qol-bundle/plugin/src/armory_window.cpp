// Skorbis QoL Bundle - the Armory window (see armory.h). UI thread.
//
// Our own panel skorbis-qol-bundle/ArmoryPanel, on the left like the stash. Its layout (mod.js armoryWindow) owns every place, size and colour,
// armory_look.cpp says which part shows what. Here: the loader's side of it. A Screen that finds the parts by name and sends only what changed, the
// mouse (tabs, weapon sets, the text of a piece), the window for a name and its colour, and what a click does. The large buttons are the game's own and send their click as a UI message to
// "SkorbisArmory". While a question is up nothing is read again: "Yes" is for exactly what the question says.
// With a controller: a second panel with the same parts (ArmoryPad), see armory_pad.inc. Only one of the two is open.
// SDK only: panel, widgets, input listener + text session.

#include "armory.h"
#include "armory_pad.h"
#include "armory_rename.h"
#include "armory_tips.h"
#include "first_clicks.h"
#include "identify.h"
#include "large_font.h"
#include "pad_row.h"
#include "qol.h"
#include "sk_input.h"
#include "widget_tint.h"

#include <D2RLPlugin/input.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <unordered_map>

#ifdef _WIN32
#include <windows.h>
#endif

namespace Armory {

namespace {

using Clock = std::chrono::steady_clock;
using WH    = D2RL::Widgets::WidgetHandle;
using WR    = D2RL::Widgets::Result;
using Rect  = D2RL::Widgets::Rect;

constexpr const char* PanelName = "skorbis-qol-bundle/ArmoryPanel", * PadName = "skorbis-qol-bundle/ArmoryPad";
constexpr const char* Target    = "SkorbisArmory";
constexpr int         PanelWidth = 1750, Far = -6000;   // = W, FAR in mod.js

const D2RL::PluginContext*       Ctx     = nullptr;
const D2RL::OverlayService*      Overlay = nullptr;
const D2RL::InputService*        Input   = nullptr;
const D2RL::SharedEventService*  Events  = nullptr;
D2RL::Panels::RegistrationHandle Panel   = D2RL::Panels::InvalidHandle, PadPanel = D2RL::Panels::InvalidHandle;   // PadPanel: the same window for a controller
std::atomic_bool                 OnPad {false};               // the open window is that one
D2RL::Overlay::CallbackHandle    Frame   = D2RL::Overlay::InvalidCallbackHandle;
D2RL::Input::ActionHandle        Hotkey  = D2RL::Input::InvalidHandle;
D2RL::Input::KeyListenerHandle   KeyListener = D2RL::Input::InvalidKeyListenerHandle;
D2RL::SharedEvents::ListenerHandle Clicks = D2RL::SharedEvents::InvalidHandle;
std::string                      Off     = "not started";   // empty = the window works
bool                             PadPoints = false;   // with a controller: the page Skills shows the points (right stick)
bool                             InputOk = false, Watching = false;

// ---- parts of the window: looked up when they are first needed, only changes are sent -----------------------------------------------------------------
// The panel shows every part when it opens, whatever the layout says, and a hidden part can still take the clicks of what is under it. So a part that is
// not there now is hidden AND far away. A window that opens again still has its parts and texts where they were last.

class Live final : public Screen, public ItemTips::Hover {
public:
	auto At(const std::string& part) -> Box override {
		(void)Get(part);
		const auto it = homes_.find(part);
		return it != homes_.end() ? Box {it->second.x, it->second.y, it->second.width, it->second.height} : Box {};
	}
	void Show(const std::string& part, bool on) override {
		if (!on) { Away(part); return; }
		Part* p = Get(part);
		if (p == nullptr) return;
		Rect home = homes_[part];
		if (home.x <= Far / 2) home.x = 0;   // a page or the question: it waits far away
		Move(*p, home);
		See(*p, true);
	}
	void Say(const std::string& part, char colour, const std::string& text) override {
		if (colour == 0) {   // one text box, placed by hand
			if (text.empty()) { Away(part); return; }
			Write(part, text);
			if (Part* p = Get(part); p != nullptr) See(*p, true);
			return;
		}
		char& last = said_[part];   // an empty text box shows nothing, so the other colours need no more than that
		if (last != 0 && (last != colour || text.empty())) Write(part + "_" + last, "");
		last = text.empty() ? 0 : colour;
		if (!text.empty()) Write(part + "_" + colour, text);
	}
	void Place(const std::string& part, int x, int y, int width, int height) override {
		if (Part* p = Get(part); p != nullptr) { Move(*p, {x, y, width, height}); See(*p, true); }
	}
	void Image(const std::string& part, const std::string& file, int x, int y, int width, int height) override {
		if (file.empty()) { Away(part); return; }
		Part* p = Get(part);
		if (p == nullptr) return;
		const Rect box {x, y, width, height};
		const bool moved = Move(*p, box);
		if (moved || p->text != file || (p->lost && p->round != round_)) {
			p->lost = Widgets->setImageSprite(Ctx, p->handle, file.c_str(), &box) != WR::Success;   // a file that is not there: no picture, not the last one
			p->round = round_;
			p->text = file;
			p->tint = -1;
		}
		See(*p, !p->lost);
	}
	void Rest(const std::string& pool, int from, int most) override {
		for (int i = from; i < most; ++i) {   // they are used from 0 on: behind the first one that was never used there is nothing to put away
			const auto name = pool + std::to_string(i);
			if (homes_.find(name) == homes_.end()) return;
			Away(name);
		}
	}
	void Tint(const std::string& part, std::int32_t colour) override {
		Part* p = Get(part);
		if (p == nullptr || p->tint == colour) return;
		(void)SkTint(Ctx, Widgets, p->handle, colour >> 16 & 255, colour >> 8 & 255, colour & 255);
		p->tint = colour;
	}
	void Button(const std::string& part, bool on, bool enabled) override {
		Show(part, on);
		Part* p = Get(part);
		if (p == nullptr || p->enabled == static_cast<int>(on && enabled)) return;
		p->enabled = on && enabled ? 1 : 0;
		(void)Widgets->setWidgetEnabled(Ctx, p->handle, p->enabled == 1);
		(void)Widgets->setButtonFrame(Ctx, p->handle, p->enabled == 1 ? 0 : 2);   // 2 = its grey picture: being off does not change the look
		(void)Widgets->setWidgetEventMessage(Ctx, p->handle, D2RL::Widgets::EventKind::Click, Target, part.c_str());
	}
	void Icon(const std::string& part, bool on, int slot, const char* tip) {   // a button of the row at the bottom; slot 1 to 4
		Part* p = Get(part);
		if (p == nullptr) return;
		if (p->enabled != static_cast<int>(on)) {
			p->enabled = on ? 1 : 0;
			(void)Widgets->setWidgetEnabled(Ctx, p->handle, on);
			(void)Widgets->setWidgetEventMessage(Ctx, p->handle, D2RL::Widgets::EventKind::Click, Target, part.c_str());
		}
		if (!on) { Away(part); return; }
		if (!p->written || p->text != tip) {
			(void)Widgets->setTooltipText(Ctx, p->handle, tip);
			p->text    = tip;
			p->written = true;
		}
		Move(*p, {SkWindowRow::X[slot - 1], SkWindowRow::Y, SkWindowRow::Size, SkWindowRow::Size});
		See(*p, true);
	}
	auto HoverText(const std::string& part, const Box& at, const std::string& text) -> bool override {
		const std::string name = part + "H";
		Part*             p    = Get(name);
		if (p == nullptr) return false;
		const Rect to {at.x, at.y, at.width, at.height};
		if (at.width > 0 && (p->at.width >= 0 || std::memcmp(&homes_[name], &to, sizeof(to)) != 0)) (void)Move(*p, to);
		else if (at.width <= 0 && homes_[name].x <= Far / 2) (void)Move(*p, homes_[name]);   // a charm that is not there now: without a text it would still lie over another one
		if (p->written && p->text == text) return true;
		if (Widgets->setTooltipText(Ctx, p->handle, text.c_str()) != WR::Success) return false;
		p->text    = text;
		p->written = true;
		return true;
	}
	void Again() { ++round_; }   // another page or tab: a picture that did not come is tried once more
	auto Open(const char* panel) -> bool { Close(); return Widgets->findPanel(Ctx, panel, &root_) == WR::Success; }
	void Close() {
		for (const auto& [name, part] : parts_) if (part.handle != D2RL::Widgets::InvalidHandle) (void)Widgets->releaseHandle(Ctx, part.handle);
		if (root_ != D2RL::Widgets::InvalidHandle) (void)Widgets->releaseHandle(Ctx, root_);
		parts_.clear();
		root_ = D2RL::Widgets::InvalidHandle;
	}
	auto Handle(const std::string& part) -> WH { Part* p = Get(part); return p != nullptr ? p->handle : D2RL::Widgets::InvalidHandle; }
	auto Count() const -> std::size_t { return parts_.size(); }

private:
	struct Part { WH handle = D2RL::Widgets::InvalidHandle; int shown = -1, enabled = -1; std::int32_t tint = -1; int round = 0; bool written = false, lost = false; std::string text; Rect at {0, 0, -1, -1}; };

	auto Get(const std::string& name) -> Part* {
		auto [it, fresh] = parts_.try_emplace(name);
		if (fresh) {
			if (Widgets->findWidget(Ctx, root_, name.c_str(), &it->second.handle) != WR::Success) {
				it->second.handle = D2RL::Widgets::InvalidHandle;
				Ctx->LogInfo(("Armory window: the part " + name + " is missing. Is the data mod the same version?").c_str());
			} else if (homes_.find(name) == homes_.end()) {   // never moved yet: this is its place in the layout
				Rect rect {};
				if (Widgets->getWidgetRect(Ctx, it->second.handle, &rect) == WR::Success) homes_[name] = rect;
			}
		}
		return it->second.handle != D2RL::Widgets::InvalidHandle ? &it->second : nullptr;
	}
	void See(Part& p, bool on) {
		if (p.shown == static_cast<int>(on)) return;
		(void)Widgets->setWidgetVisible(Ctx, p.handle, on);
		p.shown = on ? 1 : 0;
	}
	auto Move(Part& p, const Rect& to) -> bool {
		if (std::memcmp(&p.at, &to, sizeof(to)) == 0) return false;
		(void)Widgets->setWidgetRect(Ctx, p.handle, &to);
		p.at = to;
		return true;
	}
	void Away(const std::string& name) {
		Part* p = Get(name);
		if (p == nullptr || p->shown == 0) return;
		Rect to = p->at.width >= 0 ? p->at : homes_[name];
		to.x = Far;
		(void)Move(*p, to);
		See(*p, false);
	}
	void Write(const std::string& name, const std::string& text) {
		Part* p = Get(name);
		if (p == nullptr || (p->written && p->text == text)) return;
		(void)Widgets->setText(Ctx, p->handle, text.c_str());
		p->text    = text;
		p->written = true;
	}

	WH                                    root_ = D2RL::Widgets::InvalidHandle;
	int                                   round_ = 0;
	std::unordered_map<std::string, Part> parts_;
	std::unordered_map<std::string, Rect> homes_;   // stays over all openings
	std::unordered_map<std::string, char> said_;    // the colour that shows a text; stays too
};
Live         Window, OtherWindow;   // each of the two panels has its own parts and keeps their places and texts while it is closed: Choose() changes them over
RenameWindow Naming, OtherNaming;   // name and colour of a tab
ItemTips     Tips, OtherTips;       // the game's own tooltip and the effects of Perfect Items

void Choose(bool pad) {   // before a panel is used
	if (OnPad.exchange(pad) == pad) return;
	std::swap(Window, OtherWindow);
	std::swap(Naming, OtherNaming);
	std::swap(Tips, OtherTips);
}

// ---- what is open ------------------------------------------------------------------------------------------------------------------------------------

Choice            Now;
SkWindowRow::Start From {};   // where the player opened this window
std::uint32_t     AskedNumber = 0, OldNumber = 0, Answers = 0;   // OldNumber: the view from before this opening
Clock::time_point LastLook {}, MessageUntil {};
float             MouseX = -1, MouseY = -1;
std::atomic_bool  ListPinned {false};
bool              ListHush = false;       // the list of the pages was opened by a click and stays (Pinned); it was just closed by one (Hush)
std::atomic_bool  OnName {false}, OnBar {false};              // the mouse is on the name in the page bar; on the bar or the list
std::atomic_bool  Open {false}, Asking {false}, Typing {false}, Listing {false}, PollQueued {false};   // Asking: the question or the name window is up; Typing: the name window; Listing: the list of the pages

auto Seen() -> View {   // nothing old: the first view of this opening is still on its way
	View view = Armory::Get();
	return view.number != OldNumber ? view : View {};
}

// where the mouse does something: part of the window -> its place. Made with every drawing, read by the input listener
struct Area { std::string part; Box at; bool click; };
std::mutex                AreaLock;
std::vector<Area>         Areas;
std::vector<ItemSpot>     Spots;            // the items of the open page; UI thread
std::uint32_t             SpotsNumber = 0;  // the view they are from
D2RL::Widgets::ScreenRect Whole {};

void PadDraw(const View& view);      // armory_pad.inc
void PadSays(View& view);
auto PadUnder() -> std::string;
auto PadPlace() -> Box;
auto PadAsking() -> bool;            // also with the small menu
void PadFind(const View& view);
// With a controller the focus never is on a hover part, so its text always stands in our own box
struct NoHover final : ItemTips::Hover { auto HoverText(const std::string&, const Box&, const std::string&) -> bool override { return false; } } NoHovers;

auto In(const Box& b, float x, float y) -> bool { return x >= static_cast<float>(b.x) && x < static_cast<float>(b.x + b.width) && y >= static_cast<float>(b.y) && y < static_cast<float>(b.y + b.height); }
auto PlaceOfPart(const std::string& part) -> Box {
	std::lock_guard<std::mutex> guard(AreaLock);
	for (const auto& area : Areas) if (area.part == part) return area.at;
	return {};
}
auto PartAt(float x, float y, bool click) -> std::string {
	std::lock_guard<std::mutex> guard(AreaLock);
	for (const auto& area : Areas) if ((!click || area.click) && In(area.at, x, y)) return area.part;
	return "";
}
auto Under() -> std::string { return OnPad.load() ? PadUnder() : PartAt(MouseX, MouseY, false); }   // the part whose text shows. With a controller the mouse does not count
void MakeAreas() {
	std::vector<Area> areas;
	const auto add = [&](const std::string& part, bool click) { areas.push_back({part, Window.At(part), click}); };
	if (Now.ask == Ask::None && !Naming.Open() && !OnPad.load()) {
		if (Now.list) {   // it lies over the rest
			for (int i = 0; i < Pages; ++i) add("SkaLstA" + std::to_string(i), true);
			add("SkaLstE", true);
		}
		add("SkaPageA", true);
		add("SkaPageW", false);
		for (int i = 0; i < Builds; ++i) add("SkaTab" + std::to_string(i), true);
		if (Now.page == Page::Gear) {
			for (int i = 0; i < 4; ++i) add("SkaSet" + std::to_string(i) + "a", true);
		}
		if (Now.page == Page::Mercenaries) {
			for (int i = 0, count = MercCount(Seen()); i < count; ++i) add("SkmMer" + std::to_string(i), true);
		}
		for (const auto& spot : Spots) areas.push_back({spot.part, spot.at, false});
		const View view = Seen();
		if (Now.page == Page::Inventory && view.picked == Now.picked) if (const Box at = IgnoreArea(view, Window); at.width > 0) areas.push_back({"SkaIgn", at, true});
		if (Now.page == Page::Skills && view.picked == Now.picked) for (int i = 0, count = static_cast<int>(Bindings(Now, view).size()); i < count; ++i) areas.push_back({"SkaOk" + std::to_string(i), BindingAt(i, count), false});
		if (view.canWear && (view.missing > 0 || view.charms.Warns())) add("SkaWarn", true);   // a click on the sign is a click on the button below it
		add("SkaWear", false);
		add("SkaNoteBox", false);
	}
	std::lock_guard<std::mutex> guard(AreaLock);
	Areas = std::move(areas);
}

void HoverText(const View& view) {
	static std::string   part;
	static std::uint32_t number = 0;
	static Tip           tip;
	static bool          drawn = false;
	static std::string   shown;   // the item's text or name: another mercenary or the other weapon set has another piece in the same place
	static Box           where;
	static bool          works = false;   // the game has shown such a tooltip: when it shows none now, it has its reasons (pointer outside, an item in the hand)
	static auto          since = Clock::now();
	const std::string    now = Under();
	if (now != part) since = Clock::now();
	const std::string    game = Tips.Text(now);
	const auto           spot = std::find_if(Spots.begin(), Spots.end(), [&](const ItemSpot& s) { return s.part == now; });
	const std::string    says = game.empty() && spot != Spots.end() ? spot->saved : game;
	// The game shows that text itself. Should there be no tooltip at all after a moment, the text goes into our own box
	const bool there = Clock::now() - since > std::chrono::milliseconds(600);
	works = works || (there && Tips.ByGame(now) && TipBoxShown(300));
	const bool own = OnPad.load() || !Tips.ByGame(now) || (!works && there && TipBoxStatus() == "on");
	const Box            at   = spot != Spots.end() ? spot->at : now.empty() ? Box {} : OnPad.load() ? PadPlace() : PlaceOfPart(now);
	if (now != part || number != SpotsNumber || own != drawn || says != shown || now.empty() || std::memcmp(&at, &where, sizeof(at)) != 0) {
		part   = now;
		number = SpotsNumber;
		drawn  = own;
		shown  = says;
		where  = at;
		tip    = {};
		if (spot != Spots.end()) {
			if (game.empty()) {   // gone, or on a page the game has not read yet
				tip.text = spot->saved;
				tip.own  = spot->place;
			} else if (own) tip.text = game;
		} else if ((now == "SkaWear" || now == "SkaNoteBox" || now == "SkaWarn") && view.picked == Now.picked) {
			if (now == "SkaWear" || Long(view.stops, Now.pad)) for (const auto& stop : view.stops) tip.text += "\xC3\xBF" "c1" + stop + "\n";
			if (view.missing > 0) tip.text += "\xC3\xBF" "c1Missing, the place stays empty:\n";
			if (view.missing > 0) for (int body = BodyFirst; body <= BodyLast; ++body) if (const Slot& gone = view.gear[static_cast<std::size_t>(body)]; gone.state == Piece::Missing)
				tip.text += "\xC3\xBF" "c0" + std::string(SlotName(body)) + ": " + gone.item.name + "\n";
			if (view.charms.Warns()) tip.text += "\xC3\xBF" "c1Charms that do not come back:\n";
			int lines = 0;
			for (const auto& cell : view.charms.cells) if (cell.is == CharmIs::Missing || cell.is == CharmIs::NoRoom || cell.is == CharmIs::Twin)
				if (++lines <= 12) tip.text += "\xC3\xBF" "c0" + cell.slot.item.name + ": " + cell.slot.where + "\n";
			if (lines > 12) tip.text += "\xC3\xBF" "c0... and " + std::to_string(lines - 12) + " more\n";
			if (tip.text.empty() && now == "SkaWear" && !view.canWear) tip.text = std::string("\xC3\xBF" "c0") + (view.there ? "You wear this build." : "Nothing is saved here.") + "\n";   // grey: always a reason
			tip.plain = true;
		} else if (now.rfind("SkaOk", 0) == 0) {   // a skill in the row of the bindings
			if (const auto all = Bindings(Now, view); std::stoul(now.substr(5)) < all.size()) {
				const Binding&    one  = all[std::stoul(now.substr(5))];
				const std::string name = SkillName(one.skill);
				tip.text = "\xC3\xBF" "c4" + (name.empty() ? "Skill " + std::to_string(one.skill) : name) + "\n" "\xC3\xBF" "c0"
					+ (one.mouse[0] == 0 ? "" : one.mouse[1] != 0 ? "Both mouse buttons\n" : one.mouse[0] == 'L' ? "Left mouse button\n" : "Right mouse button\n")
					+ (one.charges ? one.key.empty() ? "Charges of an item. Equip leaves the button as it is.\n" : "Charges of an item. The key goes with it.\n" : one.tree || one.skill < 6 ? "" : one.skill >= 217 && one.skill <= 220 ? "Scroll or tome\n" : "From gear\n");
			}
			tip.plain = true;
		} else if (now.rfind("SkaTab", 0) == 0) {   // the whole name: a long one is cut on the tab
			if (const BuildTab& tab = view.tabs[static_cast<std::size_t>(now.back() - '0')]; tab.used && tab.readable) tip.text = "\xC3\xBF" "c4" + tab.name + "\n" "\xC3\xBF" "c0Right click: name and colour\n";
			tip.plain = tip.under = true;
		}
		tip.at = at;
	}
	const Box box = DrawTip(tip, Window);
	Tips.Point(now, box);
}

auto CtrlHeld() -> bool {
	D2RL::Input::InputState state {};
	state.structSize = D2RL::Input::InputStateSize;
	return InputOk && Input->getInputState(Ctx, &state) == D2RL::Input::Result::Success && D2RL::Input::IsKeyHeld(state, 0x11);   // VK_CONTROL: either of the two
}

void DrawRow() {   // Vault, stash, Armory; not with a controller
	const auto at   = ButtonPlaces();
	const bool back = RowStill(From) && RowChest(From);
	Window.Icon("SkaWayV", RowVault(), at.vault, "Vault");
	Window.Icon("SkaWayC", back || RowChest(From), at.chest, "Stash");
	Window.Icon("SkaWayA", true, at.armory, back ? "Back to your stash" : "Close");
}

void DrawAll() {
	View view = Seen();
	if (view.answers != Answers && view.number != 0) {
		Answers      = view.answers;
		MessageUntil = Clock::now() + std::chrono::seconds(6);
	}
	Now.message = Clock::now() < MessageUntil;
	Now.pad     = OnPad.load();
	Now.points  = Now.page == Page::Skills && (Now.pad ? PadPoints : CtrlHeld());
	if (Now.pad) PadSays(view);
	Asking.store(Now.ask != Ask::None || Naming.Open());
	if (Asking.load() || Now.pad) Now.list = false;
	Listing.store(Now.list);
	Typing.store(Naming.Open() && !Now.pad);   // with a controller the letters are picked in the window, the keys stay the game's
	Now.under = Under();
	Draw(Now, view, Window);
	Naming.Draw(Window);
	Spots.clear();
	if (!Asking.load() && !(Now.pad && PadAsking())) Spots = ItemSpots(Now, view, Window);
	if (Now.list) {   // what lies under the list has no tooltip and no effects
		const Box list = Window.At("SkaLstE");
		std::erase_if(Spots, [&](const ItemSpot& s) { return s.at.x < list.x + list.width && list.x < s.at.x + s.at.width && s.at.y < list.y + list.height && list.y < s.at.y + s.at.height; });
	}
	SpotsNumber = view.number;
	if (Now.pad) PadFind(view);
	else DrawRow();
	MakeAreas();
	Pixels pixels;
	{
		std::lock_guard<std::mutex> guard(AreaLock);
		pixels = {Whole.x, Whole.y, Whole.width / PanelWidth};
	}
	Tips.Show(Spots, view.number, Under(), pixels, Now.pad ? static_cast<ItemTips::Hover&>(NoHovers) : Window);
	HoverText(view);
	if (Now.pad) PadDraw(view);
}

void Read() {
	LastLook = Clock::now();
	Armory::Look(Now.picked);
}

auto IsOpen(D2RL::Panels::RegistrationHandle which) -> bool {
	D2RL::Panels::PanelInfo info {};
	info.structSize = D2RL::Panels::PanelInfoSize;
	return which != D2RL::Panels::InvalidHandle && Panels->getPanelInfo(Ctx, which, &info) == D2RL::Panels::Result::Success && info.presentationState == D2RL::Panels::PresentationState::Open;
}

// ---- clicks --------------------------------------------------------------------------------------------------------------------------------------------

void Start(Ask ask) {
	const View view = Seen();
	const BuildTab& tab  = view.tabs[static_cast<std::size_t>(Now.picked)];
	if (view.picked != Now.picked) return;
	if (ask == Ask::Save && !tab.used) {   // nothing is lost: no question, it gets its name and colour
		Naming.Start(Now.picked, true, "Build " + std::to_string(Now.picked + 1), -1);
		return;
	}
	Now.warning.clear();
	Now.name    = tab.readable ? tab.name : "Not readable";
	AskedNumber = view.number;
	switch (ask) {
	case Ask::Wear:
		if (!view.canWear) return;
		Now.question = view.question;
		Now.warning  = view.warning;
		break;
	case Ask::Save:   Now.question = SaveQuestion(); break;
	case Ask::Delete: Now.question = {"The saved build goes away.", "Your items stay where they are."}; break;
	case Ask::None:   return;
	}
	Now.ask = ask;
}

void Answer(bool yes) {
	const Ask ask = Now.ask;
	Now.ask = Ask::None;
	if (yes) switch (ask) {
	case Ask::Wear:   Armory::Wear(AskedNumber); break;
	case Ask::Save:   Armory::Save(Now.picked, "", -1); break;
	case Ask::Delete: Armory::Delete(Now.picked); break;
	case Ask::None:   break;
	}
	LastLook = Clock::now();
}

void Named(bool yes) {   // the name window goes
	if (!Naming.Open()) return;
	const std::string name = Naming.text.find_first_not_of(' ') != std::string::npos ? Naming.text : "Build " + std::to_string(Naming.build + 1);
	if (yes) (Naming.saves ? Armory::Save : Armory::Rename)(Naming.build, name, Naming.Colour());
	Naming.Close();
	LastLook = Clock::now();
}
void StartNaming(int build) {
	const View view = Seen();
	const BuildTab& tab = view.tabs[static_cast<std::size_t>(build)];
	if (!tab.used || !tab.readable) return;
	if (Now.picked != build) {   // a right click on another tab opens that build too
		Now.picked = build;
		Now.merc   = 0;
		Window.Again();
		Read();
	}
	Naming.Start(build, false, tab.name, tab.colour);
}

void Turn(int by) {   // -1, 1, or the way to a page of the list
	if (by == 0) return;
	Now.page = static_cast<Page>((static_cast<int>(Now.page) + by + Pages) % Pages);
	Window.Again();
	MercsPage(Now.page == Page::Mercenaries);
	if (Now.page == Page::Mercenaries) Read();   // they are only read while their page is open
}

// the list opens when the mouse rests on the name in the page bar, and goes with the mouse, like the potions over the belt
void HoverList() {
	static auto since = Clock::now(), last = since;
	const auto  now = Clock::now();
	if (!OnName.load()) { since = now; ListHush = false; }
	if (OnBar.load()) last = now;
	if (Now.ask != Ask::None || Naming.Open() || OnPad.load()) return;
	if (!Now.list && !ListHush && now - since >= std::chrono::milliseconds(120)) {
		Now.list   = true;
		Now.row    = -1;
		ListPinned = false;
	} else if (Now.list && !ListPinned && now - last > std::chrono::milliseconds(200)) Now.list = false;
}

void Closed();
void Shut() {   // now, not with the next look at it: the window may come back at once
	if (IsOpen(Panel)) (void)Panels->closePanel(Ctx, Panel);
	if (!IsOpen(Panel)) Closed();
}
void Leave() {   // the button of this window once more: back to the stash it was opened from, else it only closes
	const auto from = From;
	const bool back = RowStill(from) && RowChest(from);
	Shut();
	if (back) (void)RowBack(from);
	Ctx->LogInfo(back ? "Armory window: back to the stash." : "Armory window: closed with its button.");
}
void Row(char button) {   // V, C or A of SkaWay.
	if (button == 'A') Leave();
	else if (button == 'C') {
		const auto from = RowStill(From) ? From : SkWindowRow::Start {};
		Shut();
		(void)RowBack(from);
	} else {   // the loader closes this one for it: both stand on the left side
		const bool there = RowToVault(RowStill(From) ? From : SkWindowRow::Start {});
		if (there) Shut();
		Ctx->LogInfo(there ? "Armory window: the window Vault takes its place." : "Armory window: the window Vault does not open.");
	}
}

void Click(const std::string& part) {   // one of the game's buttons
	if (!Open.load() || Naming.Open()) return;
	if (part.rfind("SkaWay", 0) == 0) {   // later: the window closes, and this is still the click on its button
		static char which = 0;
		which = part.back();
		if (Now.ask == Ask::None) (void)Threads->runOnUiThread(Ctx, [](const D2RL::PluginContext*, void*) noexcept {
			try {
				if (IsOpen(Panel) && Now.ask == Ask::None && !Naming.Open()) Row(which);
			} catch (...) {
			}
		}, nullptr);
		return;
	}
	if (part != "SkaPrev" && part != "SkaNext") Now.list = false;   // the arrows: the mouse is still on the bar
	if (Now.ask != Ask::None) {   // the buttons under the question do nothing
		if (part.rfind("SkaYes", 0) == 0) Answer(true);
		else if (part == "SkaNo") Answer(false);
	} else if (part == "SkaPrev") Turn(-1);
	else if (part == "SkaNext") Turn(1);
	else if (part == "SkaSave") Start(Ask::Save);
	else if (part == "SkaRename") StartNaming(Now.picked);
	else if (part == "SkaDelete") Start(Ask::Delete);
	else if (part == "SkaWear") Start(Ask::Wear);
	DrawAll();
}

void Press(const std::string& part) {   // our own parts
	if (part == "SkaLstE") return;   // the border of the list
	const bool list = std::exchange(Now.list, false);
	if (part == "SkaPageA") {   // a click keeps it open, one more closes it
		ListHush = list && ListPinned;
		Now.list = !ListHush;
		ListPinned = Now.list;
	}
	else if (part.rfind("SkaLstA", 0) == 0) Turn(part.back() - '0' - static_cast<int>(Now.page));
	else if (part.rfind("SkaTab", 0) == 0) {
		Now.picked   = part.back() - '0';
		Window.Again();
		Now.merc     = 0;
		MessageUntil = {};
		Read();
	} else if (part == "SkaWarn") Start(Ask::Wear);
	else if (part == "SkaIgn") {   // saved at once
		const View view = Seen();
		if (view.picked != Now.picked || !view.there) return;
		Armory::Ignore(Now.picked, !view.charms.ignore);
		LastLook = Clock::now();
	}
	else if (part.rfind("SkaSet", 0) == 0) Now.set = (part[6] - '0') % 2;
	else if (part.rfind("SkmMer", 0) == 0) Now.merc = part.back() - '0';
}

auto __cdecl OnMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept -> D2RL::SharedEvents::UiMessageAction {
	using D2RL::SharedEvents::UiMessageAction;
	if (event == nullptr || event->structSize < D2RL::SharedEvents::UiMessageEventRequiredSize || event->target == nullptr || event->command == nullptr || std::strcmp(event->target, Target) != 0) return UiMessageAction::Continue;
	try {
		Click(event->command);
	} catch (...) {
	}
	return UiMessageAction::Consume;
}

// ---- mouse and keys: the input listener -> later on the UI thread ---------------------------------------------------------------------------------------

enum class Did { Move, Press, Right, Release, Wheel, Turn, Away, Escape, Type, Tab, Return, TextLost };
struct Event { Did what; float x = 0, y = 0; std::string part; int arg = 0; };
std::mutex         EventLock;
std::vector<Event> Queue;
std::atomic_bool   EventsQueued {false};

void __cdecl HandleEvents(const D2RL::PluginContext*, void*) noexcept {
	EventsQueued.store(false);
	try {
		std::vector<Event> now;
		{
			std::lock_guard<std::mutex> guard(EventLock);
			now.swap(Queue);
		}
		if (!Open.load()) return;
		bool all = false;
		for (const auto& e : now) {
			all = all || e.what != Did::Move || Naming.Open() || Now.list;
			if (e.what <= Did::Turn) { MouseX = e.x; MouseY = e.y; }
			if (Naming.Open()) switch (e.what) {
			case Did::Move:     Naming.Hover(e.x, e.y); break;
			case Did::Press:
				if (!RenameWindow::Over(e.x, e.y)) break;
				if (const auto button = Naming.Press(e.x, e.y); button != RenameWindow::Button::None) Named(button == RenameWindow::Button::Save);
				break;
			case Did::Release:  Naming.Release(); break;
			case Did::Wheel:    Naming.Wheel(e.x, e.y, e.arg); break;
			case Did::Type:     Naming.Type(e.arg); break;
			case Did::Tab:      Naming.Next(); break;
			case Did::Return:   Named(true); break;
			case Did::Escape:
			case Did::TextLost: Named(false); break;   // TextLost: the game or another plugin wants the keys
			default: break;
			} else if (Now.ask != Ask::None) { if (e.what == Did::Escape) Answer(false); }
			else if (e.what == Did::Press) Press(e.part);
			else if (e.what == Did::Turn) Turn(e.arg);
			else if (e.what == Did::Away || e.what == Did::Escape) Now.list = false;
			else if (e.what == Did::Right) {
				Now.list = false;
				if (e.part.rfind("SkaTab", 0) == 0) StartNaming(e.part.back() - '0');
			}
		}
		if (Now.list) {   // the row under the mouse
			const std::string under = PartAt(MouseX, MouseY, true);
			Now.row = under.rfind("SkaLstA", 0) == 0 ? under.back() - '0' : -1;
		}
		if (all) DrawAll();
		else {
			const View view = Seen();
			if (auto under = Under(); !Now.sockets && under != Now.under) {   // they show only on the piece under the pointer
				Now.under = std::move(under);
				DrawSockets(Now, view, Window);
			}
			HoverText(view);
		}
		SkTextSync();
	} catch (...) {
	}
}
void Later(Event event) {
	{
		std::lock_guard<std::mutex> guard(EventLock);
		if (event.what == Did::Move && !Queue.empty() && Queue.back().what == Did::Move) Queue.back() = std::move(event);
		else Queue.push_back(std::move(event));
	}
	if (!EventsQueued.exchange(true) && Threads->runOnUiThread(Ctx, HandleEvents, nullptr) != D2RL::Threads::Result::Success) EventsQueued.store(false);
}

auto TextWanted() noexcept -> bool { return Open.load() && Typing.load(); }
auto OnInput(const SkInput& in) noexcept -> bool {   // true = the game does not get it
	static bool swallowUp = false, swallowRight = false;
	try {
		if (!Open.load()) return false;
		const bool typing = TextWanted();
		if (typing && in.kind == SkIn::Char) { Later({Did::Type, 0, 0, {}, in.arg}); return true; }
		if (typing && in.kind == SkIn::TextLost) { Later({Did::TextLost}); return true; }
#ifdef _WIN32
		if (in.kind == SkIn::KeyDown) {
			if (in.arg == VK_ESCAPE && (Asking.load() || (Listing.load() && ListPinned))) { Later({Did::Escape}); return true; }   // = No, or the list goes; the window stays
			if (!typing) return false;
			if (in.arg == VK_BACK) Later({Did::Type});
			else if (in.arg == VK_RETURN) Later({Did::Return});
			else if (in.arg == VK_TAB) Later({Did::Tab});
			return true;
		}
#endif
		if (in.kind == SkIn::KeyUp) return typing;
		if (OnPad.load()) return false;   // nothing of the mouse in the window for a controller
		if (in.kind == SkIn::RUp) return std::exchange(swallowRight, false);
		if (in.kind == SkIn::LUp && !swallowUp) return false;
		if (in.kind == SkIn::KeyDown || in.kind == SkIn::Char || in.kind == SkIn::TextLost) return false;
		D2RL::Widgets::ScreenRect whole;
		{
			std::lock_guard<std::mutex> guard(AreaLock);
			whole = Whole;
		}
		if (whole.width <= 1) return false;
		const float scale = PanelWidth / whole.width, x = (static_cast<float>(in.x) - whole.x) * scale, y = (static_cast<float>(in.y) - whole.y) * scale;
		const bool  over = typing && RenameWindow::Over(x, y);
		switch (in.kind) {
		case SkIn::Move: {
			const std::string part = PartAt(x, y, false);
			OnName.store(part == "SkaPageA");
			OnBar.store(part.rfind("SkaPage", 0) == 0 || part.rfind("SkaLst", 0) == 0);
			Later({Did::Move, x, y});
			return false;
		}
		case SkIn::LUp:
			swallowUp = false;
			Later({Did::Release, x, y});
			return true;
		case SkIn::Wheel: {
			if (over) Later({Did::Wheel, x, y, {}, -in.arg});
			if (over || in.arg == 0) return over;
			const std::string part = PartAt(x, y, false);   // over the page bar or its list: one page, as in the mercenary window
			const bool        bar  = part.rfind("SkaPage", 0) == 0 || part.rfind("SkaLst", 0) == 0;
			if (bar) Later({Did::Turn, x, y, {}, in.arg > 0 ? -1 : 1});
			return bar;
		}
		case SkIn::LDown: case SkIn::RDown: {
			const bool right = in.kind == SkIn::RDown;
			if (in.own) return false;
			auto part = PartAt(x, y, true);
			if (part.empty() && !over) {
				if (Listing.load() && !OnBar.load()) Later({Did::Away, x, y});
				return false;
			}
			Later({right ? Did::Right : Did::Press, x, y, std::move(part)});
			(right ? swallowRight : swallowUp) = true;
			return true;
		}
		default: return false;
		}
	} catch (...) {
		return false;
	}
}

// The stash and this window both stand on the left side. The loader closes the stash when it opens a window there; should it still be open afterwards, we
// close it, as the vault window of the Safeguards Bundle does.
auto StashThere() -> bool {
	D2RL::Panels::UiState state {};
	state.structSize = D2RL::Panels::UiStateSize;
	return Panels->getUiState(Ctx, &state) == D2RL::Panels::Result::Success && (state.openStockPanels & (1ULL << static_cast<std::uint32_t>(D2RL::Panels::StockPanel::Stash))) != 0;
}
auto IsOpen() -> bool { return IsOpen(Panel) || IsOpen(PadPanel); }
auto TheOne() -> D2RL::Panels::RegistrationHandle;   // the panel that is open, else the one that fits: armory_pad.inc
void CloseStash() {
	if (!D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceCloseStockPanelFieldEnd)) return;
	const bool only   = StashChronicleOnly();   // before it closes
	const auto which  = TheOne();
	const auto closed = Panels->closeStockPanel(Ctx, D2RL::Panels::StockPanel::Stash);
	const bool gone   = !IsOpen();
	if (gone && which != PadPanel) {
		AtStash(true, only);
		(void)Panels->openPanel(Ctx, which);
	}
	Ctx->LogInfo(("Armory window: the stash was still open beside it, closed (result " + std::to_string(static_cast<unsigned>(closed)) + (!gone ? ")" : which != PadPanel ? "), opened again" : "), and the Armory with it")).c_str());
}

#include "armory_pad.inc"
#include "armory_pad_row.inc"

// ---- open, closed: about ten times a second ---------------------------------------------------------------------------------------------------------------

void Closed() {
	if (!Open.exchange(false)) return;
	Asking.store(false);
	Typing.store(false);
	Listing.store(false);
	Now.list = false;
	Naming.build = -1;
	SkTextSync();
	AtStash(false);
	MercsPage(false);
	Tips.Close();
	Window.Close();
}

void __cdecl Poll(const D2RL::PluginContext*, void*) noexcept {
	PollQueued.store(false);
	try {
		PadAlways();
		const bool pad = IsOpen(PadPanel), open = pad || IsOpen(Panel);
		if (open && (!On() || PadMisfit(pad))) {   // switched off while it was open, or it does not fit the mouse / the controller any more
			(void)Panels->closePanel(Ctx, TheOne());
			PadAloneEnds(true);
			return;
		}
		if (!open || pad != OnPad.load()) Closed();
		if (!open) { PadClosed(); return; }
		const bool fresh = !Open.load();
		// A Horadric Cube that was opened from the stash brings the stash back when this window takes its place: looked for in the first second
		static int polls = 0;
		polls = fresh ? 0 : (std::min)(polls + 1, 100);
		if (polls >= 1 && polls <= 10 && StashThere()) {
			if (HandFull()) { (void)Panels->closePanel(Ctx, TheOne()); return; }   // the stash can not close with an item in the hand
			AtStash(true, StashChronicleOnly());
			From = RowStart();
			CloseStash();
		}
		const auto start = Clock::now();
		if (fresh) {
			if (pad && !PadFresh()) return;
			Choose(pad);
			if (!Window.Open(pad ? PadName : PanelName)) return;
			if (!Watching) {
				Watching = InputOk && SkInputAdd(OnInput, TextWanted);
				if (!Watching) Ctx->LogInfo("Armory window: no mouse for the tabs. skqol armory show and wear work.");
			}
			Now.ask      = Ask::None;
			Now.set      = 0;
			Now.list     = false;
			Now.keyNames = KeyNames();
			Now.mark     = MarkColour();
			Now.treeMarks = CfgBool("armory", "tree_marks", false);
			SocketLook(Ctx, Now);
			PadPoints    = false;
			Now.merc     = 0;
			MouseX       = MouseY = -1;
			OnName.store(false);
			OnBar.store(false);
			MessageUntil = {};
			OldNumber    = Armory::Get().number;
			Answers      = Armory::Get().answers;
			SkLargeFont::Refresh(Ctx, Overlay);
			LargeText(pad ? 100 : SkLargeFont::TextPercent.load());
			Naming.Lookup(Ctx, Widgets, [](const char* part) -> WH {   // it looks after its parts itself; before / now are only in Options > Extensions
				const std::string name = part;
				return name == "CpOldT" || name == "CpNowT" || name == "CpOld" || name == "CpNow" ? D2RL::Widgets::InvalidHandle : Window.Handle(name);
			});
			if (!pad) for (const char* arrow : {"SkaPrev", "SkaNext"}) Window.Button(arrow, true, true);
			Open.store(true);
			MercsPage(Now.page == Page::Mercenaries);   // the page of the last time stays
			Read();
		} else if (Now.ask == Ask::None && !Naming.Open() && Clock::now() - LastLook > std::chrono::seconds(2)) Read();   // items were moved, a token was found ...
		D2RL::Widgets::ScreenRect rect {};
		if (const WH bg = Window.Handle("SkaBg"); bg != D2RL::Widgets::InvalidHandle && Widgets->getWidgetScreenRect(Ctx, bg, &rect) == WR::Success) {
			std::lock_guard<std::mutex> guard(AreaLock);
			Whole = rect;
		}
		if (pad) PadPoll();
		HoverList();
		DrawAll();
		SkTextSync();
		const int took = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
		if (fresh && pad) PadDrawn = took;
		else if (fresh) {
			char line[240];
			std::snprintf(line, sizeof(line), "Armory window: ArmoryPanel opened at %.0f, %.0f, %.0f x %.0f, controller %s, first drawing %d parts in %d ms", static_cast<double>(rect.x), static_cast<double>(rect.y),
				static_cast<double>(rect.width), static_cast<double>(rect.height), ControllerNow() ? "yes" : "no", static_cast<int>(Window.Count()), took);
			Ctx->LogInfo(line);
		} else if (pad && !PadSeen && Clock::now() - PadSince > std::chrono::milliseconds(500)) PadLook();
	} catch (...) {
	}
}

void __cdecl OnFrame(const D2RL::PluginContext* context, const D2RL::Overlay::Frame*, void*) noexcept {
	PadFrame();
	static auto last = Clock::now();
	const auto  now  = Clock::now();
	if (now - last < std::chrono::milliseconds(100) || PollQueued.exchange(true)) return;
	last = now;
	if (Threads->runOnUiThread(context, Poll, nullptr) != D2RL::Threads::Result::Success) PollQueued.store(false);
}

void __cdecl ToggleOnUi(const D2RL::PluginContext*, void*) noexcept {
	if (Panel == D2RL::Panels::InvalidHandle) {
		Tell("There is " + WindowStatus() + ". Use skqol armory in the console.");
		return;
	}
	if ((!On() && !IsOpen()) || Naming.Open()) return;
	if (TheOne() == PadPanel) { PadToggle(); return; }
	if (!IsOpen()) {   // the window takes the place of the stash: remember that it was open. Or the place of the window "Vault", which knows whether it did
		From = RowStart();
		AtStash(StashThere() || From.from != SkWindowRow::Nowhere, From.from == SkWindowRow::ChronicleOnly || StashChronicleOnly());
	}
	const auto r = Panels->togglePanel(Ctx, Panel);
	if (r != D2RL::Panels::Result::Success) {
		char line[128];
		std::snprintf(line, sizeof(line), "The window does not open (%u). Is the D2RMM option \"Armory window\" on?", static_cast<unsigned>(r));
		Tell(line);
	}
}

void __cdecl FromButton(const D2RL::PluginContext* context, void*) noexcept {
	try {
		const bool stash = StashThere();
		if (stash && HandFull()) {   // the stash can not close then
			constexpr const char* Text = "Put the item in your hand down first.";
			if (!NoticeAtMouse(Text)) Tell(Text);
			return;
		}
		if (IsOpen(Panel)) { if (Now.ask == Ask::None && !Naming.Open()) Leave(); return; }   // its button in the inventory, once more
		ToggleOnUi(context, nullptr);
		if (stash && IsOpen() && StashThere()) CloseStash();
	} catch (...) {
	}
}

auto __cdecl OnKey(const D2RL::PluginContext*, const D2RL::Input::ActionEvent* event, void*) noexcept -> D2RL::Input::ActionResult {
	if (event == nullptr || event->kind != D2RL::Input::ActionEventKind::Pressed || !On()) return D2RL::Input::ActionResult::Ignored;
	WindowToggle();
	return D2RL::Input::ActionResult::Handled;
}

// no hotkey of a plugin while a name is typed, and Escape is ours while the question is up
auto __cdecl KeyFilter(const D2RL::PluginContext*, const D2RL::Input::KeyEvent* event, void*) noexcept -> D2RL::Input::KeyEventResult {
	bool block = TextWanted();
#ifdef _WIN32
	block = block || (Open.load() && (Asking.load() || (Listing.load() && ListPinned)) && event != nullptr && event->virtualKey == VK_ESCAPE);
#endif
	return block ? D2RL::Input::KeyEventResult::Block : D2RL::Input::KeyEventResult::Continue;
}

}  // namespace

void WindowToggle() noexcept { (void)Threads->runOnUiThread(Ctx, ToggleOnUi, nullptr); }
void WindowFromButton() noexcept { (void)Threads->runOnUiThread(Ctx, FromButton, nullptr); }
auto WindowReady() noexcept -> bool { return Off.empty(); }
auto __cdecl WindowPad() noexcept -> bool { return Off.empty() && PadOff.empty() && On(); }
auto __cdecl WindowStart(SkWindowRow::Start* start) noexcept -> bool {
	if (start == nullptr || Panel == D2RL::Panels::InvalidHandle || !IsOpen(Panel)) return false;
	*start = From;
	return true;
}
auto __cdecl WindowSwap(const SkWindowRow::Start* start) noexcept -> bool {
	if (start == nullptr || !On() || !Off.empty() || IsOpen()) return false;
	Closed();   // should it have gone a moment ago
	From = *start;
	AtStash(start->from != SkWindowRow::Nowhere, start->from == SkWindowRow::ChronicleOnly);
	const auto r = Panels->openPanel(Ctx, Panel);
	if (r != D2RL::Panels::Result::Success) AtStash(false);
	return r == D2RL::Panels::Result::Success;
}
auto WindowOpen() noexcept -> bool { return Panel != D2RL::Panels::InvalidHandle && IsOpen(); }
auto WindowStatus() -> std::string { return Off.empty() ? "window ready" + PadStatus() : "no window (" + Off + ")"; }
void WindowPadCommand() { if (Off.empty()) PadCommand(); else Ctx->WriteConsoleMessage(WindowStatus().c_str()); }

void WindowInit(const D2RL::PluginContext* context) noexcept {
	using Q = D2RL::ServiceQueryResult;
	Ctx = context;
	PadBar.Init(context, Widgets);
	if (Widgets == nullptr || !D2RL::HasWidgetServiceField(Widgets, D2RL::WidgetServiceResetImageColorFieldEnd) || !D2RL::HasPanelServiceField(Panels, D2RL::PanelServiceTogglePanelFieldEnd)
		|| context->QueryService(&Overlay) != Q::Success || !D2RL::HasOverlayServiceField(Overlay, D2RL::OverlayServiceRequiredSize)
		|| context->QueryService(&Events) != Q::Success || !D2RL::HasSharedEventServiceField(Events, D2RL::SharedEventServiceRequiredSize)) {
		Off = "this D2RLoader lacks a service it needs";
		return;
	}
	D2RL::Panels::PanelRegistration panel {};
	panel.structSize = D2RL::Panels::PanelRegistrationSize;
	panel.flags      = D2RL::Panels::PanelFlags::CloseOnEscape | D2RL::Panels::PanelFlags::GameplayLeftSlot;
	panel.localId    = "ArmoryPanel";
	if (Panels->registerPanel(context, &panel, &Panel) != D2RL::Panels::Result::Success) {
		Panel = D2RL::Panels::InvalidHandle;
		Off   = "the loader did not take the panel";
		return;
	}
	D2RL::SharedEvents::UiMessageListener clicks {};
	clicks.structSize = D2RL::SharedEvents::UiMessageListenerSize;
	clicks.callback   = OnMessage;
	const D2RL::Overlay::CallbackRegistration frame {
		.structSize = D2RL::Overlay::CallbackRegistrationSize, .flags = 0, .phase = D2RL::Overlay::Phase::AfterGameUi, .priority = -23, .callback = OnFrame, .userData = nullptr};
	if (Events->registerUiMessageListener(context, &clicks, &Clicks) != D2RL::SharedEvents::Result::Success
		|| Overlay->registerFrameCallback(context, &frame, &Frame) != D2RL::Overlay::Result::Success) {
		Off = "the loader did not take its listeners";
		return;
	}
	Off.clear();
	PadInit();
	InputOk = SkInputInit(context, false);   // D2RLoader 1.4.2+ only: no hook of the game's window in this bundle
	if (context->QueryService(&Input) != Q::Success || !D2RL::HasInputServiceField(Input, D2RL::InputServiceRequiredSize)) return;
	if (D2RL::HasInputServiceField(Input, D2RL::InputServiceRegisterKeyListenerFieldEnd)) {
		const D2RL::Input::KeyListenerRegistration keys {D2RL::Input::KeyListenerRegistrationSize, 0, KeyFilter, nullptr};
		(void)Input->registerKeyListener(context, &keys, &KeyListener);
	}
	D2RL::Input::ActionRegistration action {};
	action.structSize       = D2RL::Input::ActionRegistrationSize;
	action.logicalId        = "open_armory";
	action.displayName      = "Armory";
	action.category         = "Skorbis";
	action.defaultPrimary   = {D2RL::Input::Key::None, D2RL::Input::Modifier::None};
	action.defaultSecondary = {D2RL::Input::Key::None, D2RL::Input::Modifier::None};
	action.callback         = OnKey;
	if (Input->registerAction(context, &action, &Hotkey) != D2RL::Input::Result::Success) context->LogInfo("Armory: the hotkey could not be registered, use skqol armory open.");
}

void WindowUnload() noexcept {
	Open.store(false);
	SkWndUnload();
	if (Ctx == nullptr) return;
	PadUnload();
	if (Overlay != nullptr && Frame != D2RL::Overlay::InvalidCallbackHandle) (void)Overlay->unregisterFrameCallback(Ctx, Frame);
	if (Events != nullptr && Clicks != D2RL::SharedEvents::InvalidHandle) (void)Events->unregisterUiMessageListener(Ctx, Clicks);
	if (Input != nullptr && Hotkey != D2RL::Input::InvalidHandle) (void)Input->unregisterAction(Ctx, Hotkey);
	if (Input != nullptr && KeyListener != D2RL::Input::InvalidKeyListenerHandle) (void)Input->unregisterKeyListener(Ctx, KeyListener);
}

}  // namespace Armory
