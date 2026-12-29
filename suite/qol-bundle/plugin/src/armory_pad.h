// Skorbis QoL Bundle - the Armory window with a controller: the rules without any game call (tests/armory_pad_tests.cpp).
// Which buttons are ours, what they do, where the D-pad goes on each page, what the line at the bottom says. The window side: armory_pad.inc.
#pragma once

#include "armory_mercs.h"
#include "armory_rename.h"
#include "armory_view.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace Armory::Pad {

// ---- buttons: the bits of D2RL::Input::ControllerButton (armory_pad.inc compares them) -------------------------------------------------
enum Button : std::uint32_t { Up = 0x1, Down = 0x2, Left = 0x4, Right = 0x8, Start = 0x10, Select = 0x20, StickL = 0x40, StickR = 0x80, LB = 0x100, RB = 0x200, LT = 0x400, RT = 0x800, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000 };
constexpr std::uint32_t Ways = Up | Down | Left | Right;
constexpr std::uint32_t Never = X | LT | RT;             // the game does not get these while the window is open, whatever has the focus: with X it would drop an item

enum class Focus { None, Ours, Item, Other };            // who has the game's focus: nobody, the Armory, an item beside it, something else beside it
enum class Over { Nothing, Question, Menu, Name };       // what stands over the page: a question, "Rename / Delete", the window for name and colour
inline auto ItemsShow(Over over) -> bool { return over == Over::Nothing; }   // the effects of perfect pieces lie over everything, also over a box of ours
struct Situation {
	bool  open = false;
	Over  over = Over::Nothing;
	bool  hand = false;                                    // an item is on the pointer
	Page  page = Page::Gear;
	Focus focus = Focus::None;
	bool  alone = false;                                   // opened from the stash: no tab of the game's row, View goes on
};
enum class Act { Nothing, Step, TakeFocus, BuildBack, BuildNext, PageBack, PageNext, Equip, Save, Menu, Switch, Close, GameCloses, Yes, No, Choose, Back, Pick, Rub, Space, Shift, Cancel, Window };   // GameCloses = the game got B: look if it did close

// LB on the first page and RB on the last one go on to the game's next tab, as on every other tab of the game
inline auto LeadsOn(std::uint32_t button, const Situation& now) -> bool { return !now.alone && now.over == Over::Nothing && ((button == LB && now.page == Page::Gear) || (button == RB && static_cast<int>(now.page) == Pages - 1)); }

inline auto ActOf(std::uint32_t button, const Situation& now) -> Act {   // for a button that is ours
	if (now.over == Over::Question) return button == A ? Act::Yes : button == B ? Act::No : Act::Nothing;
	if (now.over != Over::Nothing && (button & Ways) != 0) return Act::Step;
	if (now.over == Over::Menu) return button == A ? Act::Choose : button == B ? Act::Back : Act::Nothing;
	if (now.over == Over::Name) switch (button) {
	case A:  return Act::Pick;
	case X:  return Act::Rub;
	case Y:  return Act::Space;
	case B:  return Act::Cancel;
	case LB:
	case RB: return Act::Shift;
	default: return Act::Nothing;
	}
	switch (button) {
	case LT: return Act::BuildBack;
	case RT: return Act::BuildNext;
	case LB: return Act::PageBack;
	case RB: return Act::PageNext;
	case X:  return Act::Save;
	case B:  return Act::Close;
	case Start:  return Act::Close;                       // these two only when it was opened from the stash
	case Select: return Act::Window;
	default: break;
	}
	if (now.focus == Focus::None) return Act::TakeFocus;
	if ((button & Ways) != 0) return Act::Step;
	return button == A ? Act::Equip : button == Y ? Act::Menu : button == StickR ? Act::Switch : Act::Nothing;
}
inline auto Takes(std::uint32_t button, const Situation& now) -> bool {
	if (!now.open) return false;
	if (now.over != Over::Nothing || (button & Never) != 0) return true;
	if (button == LB || button == RB) return !LeadsOn(button, now);
	if (now.alone && (button & (B | Select | Start)) != 0) return true;   // the game knows nothing of the frame round it, and Start would open its tabs in there
	if (button == B) return now.hand;                      // else the game closes its own windows
	if ((button & (Start | Select)) != 0) return false;
	return now.focus == Focus::Ours || now.focus == Focus::None;   // also with the focus on nothing: the game would use the potion of that way
}
constexpr int AskWait = 350;   // so many ms after something came up the buttons count there: a second press on the one that opened it is no answer
constexpr int CloseWait = 400;   // so many ms after B the game's windows should be closed

// ---- which presses are ours. A release belongs to who took the press, also when the window closed in between -----------------------------
class Presses {
public:
	enum class Kind { Down, Repeat, Up, Cancel };
	struct Answer { bool ours = false; Act act = Act::Nothing; int way = 0; };

	auto Press(Kind kind, std::uint32_t code, std::uint32_t remap, Situation now, bool glides = false) -> Answer {   // remap = what another plugin makes of the button. glides = Glide: the focus is ours for a moment only
		if (kind == Kind::Down && glides && now.open && now.over == Over::Nothing && now.focus == Focus::Ours) {
			if (((code | remap) & (Ways | A | Y | StickR)) != 0) {   // neither here nor in the game: it is meant for the inventory and would do something else in both
				owned_ |= code;
				game_ &= ~code;
				return {true};
			}
			now.focus = Focus::Other;                            // the rest does what it does over the inventory
		}
		// Left held out of the inventory: that press is the game's, but as soon as the focus is here its repeats would run on into the game's row of tabs
		if (kind == Kind::Repeat) return {(owned_ & code) != 0 || ((code & Ways) != 0 && Takes(code, now))};
		if (kind != Kind::Down) {
			if ((code & Ways) != 0 && way_ == static_cast<int>(code)) way_ = 0;
			const bool ours = (owned_ & code) != 0;
			owned_ &= ~code;
			game_ &= ~code;
			return {ours};
		}
		const bool turned = remap != 0 && remap != code;
		if (!Takes(code, now) && !(turned && Takes(remap, now))) {
			owned_ &= ~code;
			game_ |= code & Ways;
			return {false, now.open && !turned && code == B && (now.focus == Focus::Ours || now.focus == Focus::None) ? Act::GameCloses : Act::Nothing};   // over the inventory B can also be for something small of the game
		}
		owned_ |= code;
		game_ &= ~code;
		Answer answer {true};
		if (turned) return answer;   // it is something else to the player: taken, but it does nothing
		answer.act = ActOf(code, now);
		if (answer.act == Act::Step) way_ = answer.way = static_cast<int>(code);
		return answer;
	}
	// A stick the game saw pushed: it also sees it go back to the middle, whoever has the stick by then. Else the character would walk on by itself.
	struct Back {
		bool game = false;                                    // the last thing the game saw was a push
		auto Ours(bool ours, float push) -> bool {            // false = the game gets this event
			if (ours && game && push < 0.16F) ours = false;
			if (!ours) game = push > 0.0025F;
			return ours;
		}
	};
	// What the game saw before anybody listened here: how far both sticks (squared) and both triggers are pushed at this moment
	void Begin(float left, float right, float leftPull, float rightPull) {
		left_.game  = left > 0.0025F;
		right_.game = right > 0.0025F;
		last_       = left;
		was_ = rest_ = keep_ = false;
		stick_ = way_ = 0;
		game_  = 0;
		if (leftPull > 0.01F) trigger_[0].game = true;
		if (rightPull > 0.01F) trigger_[1].game = true;
	}
	auto RightStick(float x, float y, const Situation& now) -> bool { return right_.Ours(now.open && now.over != Over::Nothing, x * x + y * y); }
	auto Stick(float x, float y, const Situation& now, bool led = false) -> Answer {   // led = Lead is on: of the pushes in the inventory the game only gets the rest after them
		Answer answer = Left_(x, y, now);
		if (led && now.open) answer.ours = answer.ours || x != 0 || y != 0;
		answer.ours   = left_.Ours(answer.ours, x * x + y * y);
		return answer;
	}
	// The pull of a trigger as a number: like its button. A game that saw it pulled sees it let go.
	auto Trigger(bool right, float pull, const Situation& now) -> bool {
		One& t = trigger_[right ? 1 : 0];
		if (pull <= 0.01F) { const bool ours = t.ours && !t.game; t = {}; return ours; }
		if (now.open || t.ours) { t.ours = true; return true; }
		t.game = true;
		return false;
	}
	[[nodiscard]] auto Way() const -> int { return way_; }        // the way that is held, 0 = none
	void Stop() { way_ = 0; }
	[[nodiscard]] auto GameHolds() const -> bool { return game_ != 0; }   // a way of the D-pad that is down and not ours
	[[nodiscard]] auto Pushed() const -> bool { return last_ >= 0.16F; }   // the left stick is not in the middle, whoever has it
	[[nodiscard]] auto Holds() const -> bool { return owned_ != 0 || trigger_[0].ours || trigger_[1].ours; }   // something of ours is still down

private:
	// The left stick: one push = one step, held = goes on (Way()). The stick that came here pushed must go back to the middle first.
	auto Left_(float x, float y, const Situation& now) -> Answer {
		const float push = x * x + y * y;
		const bool  ours = now.open && (now.over != Over::Nothing || now.focus == Focus::Ours || now.focus == Focus::None);
		if (ours && !was_) rest_ = last_ >= 0.16F;
		if (was_ && !ours) keep_ = stick_ != 0 || rest_;   // the push that led into the inventory: the game must not go on with it there
		if (!now.open || push < 0.16F) keep_ = false;
		was_  = ours;
		last_ = push;
		if (!ours) { if (stick_ != 0) way_ = 0; stick_ = 0; return {keep_}; }
		if (push < 0.16F) rest_ = false;
		int way = 0;
		const float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
		if (!rest_ && now.over != Over::Question && push > (stick_ != 0 ? 0.16F : 0.36F)) way = ax > ay ? (x > 0 ? Right : Left) : (y > 0 ? Up : Down);
		if (way == stick_) return {true};
		stick_ = way_ = way;
		if (way == 0) return {true};
		return {true, now.focus == Focus::None && now.over == Over::Nothing ? Act::TakeFocus : Act::Step, way};
	}
	struct One { bool ours = false, game = false; };
	Back               left_, right_;
	std::uint32_t      owned_ = 0, game_ = 0;
	int                way_ = 0, stick_ = 0;
	bool               was_ = false, rest_ = false, keep_ = false;
	float              last_ = 0;
	std::array<One, 2> trigger_ {};
};

// ---- who has the focus: there is always a way back --------------------------------------------------------------------------------------
// The game gives the focus to what lies under its pointer, so a stick pushed out over the last column of the inventory leaves it on nothing: then neither
// the D-pad nor the stick does anything. Looked at ten times a second.
enum class Side { None, Ours, Inventory, Tabs, Else };    // Tabs = the game's frame with its row of tabs
class Watch {
public:
	enum class Do { Nothing, Back, Take };                 // Back = to where it was last; Take = to us
	void Seen(Side side) { if (side == Side::Ours || side == Side::Inventory) last_ = side; }   // also between two looks
	void Pressed(bool away) { taken_ = away_ = away; }             // the player pressed something. away = the game's button that can lead out of the window
	auto Look(Side side, bool asks, bool pushed, bool held = false) -> Do {   // held: a way of the D-pad the game has, it goes on with it by itself. pushed: a stick the game saw pushed goes on there. Back only when it is let go, else it would run out again and again
		Seen(side);
		if (side != Side::None) none_ = tries_ = 0;
		if (held) taken_ = away_;                           // every time, and once more after it was let go
		if (asks) { none_ = 0; return Do::Nothing; }        // every button is ours then
		if (side == Side::Tabs && last_ == Side::Ours && !std::exchange(taken_, true)) return Do::Take;
		if (side != Side::None || ++none_ < 2 || pushed || tries_ >= 3) return Do::Nothing;
		none_ = 0;
		++tries_;
		return Do::Back;
	}
	[[nodiscard]] auto Beside() const -> bool { return last_ == Side::Inventory; }
private:
	Side last_ = Side::None;
	int  none_ = 0, tries_ = 0;
	bool taken_ = false, away_ = false;
};

// ---- where the game's pointer is put, in pixels --------------------------------------------------------------------------------------------
struct Point { float x = 0, y = 0; };
struct Area { float x = 0, y = 0, width = 0, height = 0; };
constexpr int GridColumns = 10;                          // of the character inventory
inline auto Middle(const Area& a) -> Point { return {a.x + a.width / 2, a.y + a.height / 2}; }
inline auto CellAt(const Area& grid, int column, int row) -> Point {
	const float cell = grid.width / static_cast<float>(GridColumns);
	return {grid.x + (static_cast<float>(column) + 0.5F) * cell, grid.y + (static_cast<float>(row) + 0.5F) * cell};
}
inline auto RowAt(const Area& grid, float y) -> int {     // the row on that height, else the nearest one
	const float cell = grid.width / static_cast<float>(GridColumns);
	return cell <= 0 ? 0 : (std::clamp)(static_cast<int>((y - grid.y) / cell), 0, (std::max)(0, static_cast<int>(grid.height / cell + 0.5F) - 1));
}
// On our side. go = SkaPadGo on the screen. The buttons of the question (mod.js SkaAsk) take the focus too, so the place is beside them, near the left border
constexpr float GoWide = 1524, GoHigh = 1320, GoStrip = 30, AskLeft = 470, AskRight = 1020, AskTop = 725, AskEnd = 960;   // GoStrip = SkaPadGo2 left of it, also our side; the last four: those buttons and some room, from the corner of SkaPadGo
inline auto OurPoint(const Area& go) -> Point { return {go.x + go.width * 40 / GoWide, go.y + go.height / 2}; }
inline auto OnOurs(const Area& go, const Point& at) -> bool {   // nothing but SkaPadGo or SkaPadGo2 is under it
	if (go.width <= 0 || go.height <= 0) return false;
	const float x = (at.x - go.x) / go.width * GoWide, y = (at.y - go.y) / go.height * GoHigh;
	return x >= -GoStrip && x < GoWide && y >= 0 && y < GoHigh && !(x >= AskLeft && x < AskRight && y >= AskTop && y < AskEnd);
}

// The game keeps a place of its own for the left stick (read in the game's code, seen by the tester). It goes on from there with every push, in every picture,
// wherever the pointer was put meanwhile, and takes the pointer's place over only when it sees the stick at rest, exactly 0, 0. So after we put the
// pointer into the inventory the game must not get a push before it saw such a rest: until then we lead the pointer ourselves, the same way at about the same speed.
class Lead {
public:
	static constexpr float Speed = 0.75F, Slow = 0.3F;     // heights of the game's window in one second at a full push; a push begins with this part of it
	static constexpr int   Ramp = 250, Longest = 50;       // ms until the full speed; the longest step of time that counts
	static constexpr int   Gap = 100;                      // ms. So long the state of the stick may still say 0 when its event said something else
	void Put(bool held) { *this = {}; on_ = true; wait_ = held; }   // the pointer was put into the inventory. held = by a push that is still held: that one does nothing more
	void Clear() { on_ = false; }
	[[nodiscard]] auto On() const -> bool { return on_; }
	auto Push(float x, float y) -> bool {   // every event of the stick. true = it is a push to be led
		const float push = x * x + y * y;
		if (push < 0.16F) wait_ = false;
		return on_ && !wait_ && push >= 0.0025F;
	}
	void Begin() { zero_ = -1; }                           // an event began a push
	auto Rests(bool state, bool event, std::int64_t now) -> bool {   // state, event = what the two say: is it pushed? true = that push is over
		if (state) { zero_ = -1; return false; }
		if (!event) return true;
		if (zero_ < 0) zero_ = now;
		return now - zero_ >= Gap;
	}
	// The next place of the pointer (in pixels). x, y = the stick now, up is positive; height = of the game's window. false = it stays
	auto Step(float x, float y, const Point& pointer, float height, std::int64_t now, Point* to) -> bool {
		if (!Push(x, y)) { moves_ = false; return false; }
		if (!moves_) {
			moves_ = true;
			at_    = pointer;
			since_ = last_ = now;
			return false;
		}
		const auto far = [](float a, float b) { return a > b + 3 || b > a + 3; };
		if (far(at_.x, pointer.x) || far(at_.y, pointer.y)) at_ = pointer;   // something else has moved it, or it stood at the border
		const float part = (std::min)(1.0F, Slow + (1 - Slow) * static_cast<float>(now - since_) / Ramp);
		const float way  = height * Speed * part * static_cast<float>((std::min)(now - last_, std::int64_t {Longest})) / 1000;
		last_ = now;
		at_   = {at_.x + x * way, at_.y - y * way};
		*to   = at_;
		return true;
	}
private:
	bool         on_ = false, wait_ = false, moves_ = false;
	Point        at_;
	std::int64_t since_ = 0, last_ = 0, zero_ = -1;        // zero_ = since when only the event says it is pushed
};

// A way of the D-pad while the game does not know the pointer's place yet (Lead is on): the game lets the pointer glide to the next cell and begins at its
// old place, so for two or three pictures the pointer and the focus are in the Armory. She is in the inventory all the time.
class Glide {
public:
	static constexpr int Longest = 150;                    // ms; seen: 50
	void Begin(std::int64_t now) { until_ = now + Longest; }
	void Clear() { until_ = 0; }
	[[nodiscard]] auto On(std::int64_t now) const -> bool { return now < until_; }
private:
	std::int64_t until_ = 0;
};
// Left from there leads out of the inventory, to the Armory: the first column of the grid, the weapon and the gloves (the game's layout), the deposit button (mod.js). column = -1: not a cell
inline auto LeadsOut(std::uint32_t way, const std::string& part, int column) -> bool { return way == Left && (column == 0 || part == "slot_right_arm" || part == "slot_gloves" || part.rfind("DepositPad", 0) == 0); }

// ---- where the D-pad goes. A place = its part in mod.js; a cell of the page Inventory; the note at the bottom with the place it was reached from ------------
constexpr const char* ToInventory = ">";                 // the way out to the right
constexpr const char* Nowhere = "-";                     // a page without places, or with nothing on it now
constexpr const char* Note = "SkaNoteBox";

inline auto Cell(int body) -> std::string { return "SkaCell" + std::to_string(body); }
inline auto RowOf(int row) -> std::string { return "SkaRow" + std::to_string(row); }
inline auto NumberOf(const std::string& at, const char* name) -> int {   // -1 = it is not one of these
	const std::string n = name;
	return at.rfind(n, 0) == 0 && at.size() > n.size() ? std::stoi(at.substr(n.size())) : -1;
}

// The doll as in the game's own inventory with a controller. Numbers = body places: 1 head, 2 amulet, 3 armor, 4 weapon, 5 off-hand, 6 and 7 the rings,
// 8 belt, 9 boots, 10 gloves. 0 = nothing that way, -1 = to the inventory, 100 + = a row of the list below (0 to 5 left, 6 to 11 right)
inline auto GearNext(int at, int way) -> int {
	struct Links { int body, up, down, left, right; };
	constexpr std::array<Links, 10> doll {{{1, 0, 3, 4, 2}, {2, 0, 7, 1, 5}, {3, 1, 8, 4, 5}, {4, 0, 10, 0, 3}, {5, 0, 9, 3, -1}, {6, 3, 100, 10, 8}, {7, 2, 106, 8, 9}, {8, 3, 100, 6, 7}, {9, 5, 106, 7, -1}, {10, 4, 100, 0, 6}}};
	if (at >= 100) {
		const int row = (at - 100) % 6, right = (at - 100) / 6;
		switch (way) {
		case Up:    return row > 0 ? at - 1 : right != 0 ? 9 : 10;
		case Down:  return row < 5 ? at + 1 : 0;
		case Left:  return right != 0 ? at - 6 : 0;
		case Right: return right != 0 ? -1 : at + 6;
		default:    return 0;
		}
	}
	for (const Links& l : doll) if (l.body == at) return way == Up ? l.up : way == Down ? l.down : way == Left ? l.left : way == Right ? l.right : 0;
	return 0;
}

inline auto Current(const Choice& look, const View& view) -> bool { return view.picked == look.picked; }   // else the answer to the last button is still on its way
inline auto HasNote(const Choice& look, const View& view) -> bool { return Current(look, view) && view.there && (Long(view.stops, true) || view.missing > 0 || view.charms.Warns()); }   // there is more to read than the line says
inline auto NoteFrom(const Choice& look, const View& view, const std::string& at) -> std::string { return HasNote(look, view) ? std::string(Note) + "|" + at : ""; }
inline auto FromOf(const std::string& note) -> std::string { return note.substr(note.find('|') + 1); }
inline auto OnNote(const std::string& at) -> bool { return at.rfind(Note, 0) == 0; }

struct MercsOf { int count = 0, pick = 0; bool list = false; int rows = 0; std::array<bool, MostPieces + 1> has = EveryPlace(); };   // list = the pieces beside the doll are there, rows = so many; has = the places of the doll
inline auto MercsNow(const Choice& look, const View& view) -> MercsOf {
	if (!Current(look, view) || !view.there || view.mercs == nullptr || view.mercs->set == nullptr || view.mercs->set->mercs.empty()) return {};
	const auto& all  = view.mercs->set->mercs;
	const int   pick = std::clamp(look.merc, 0, static_cast<int>(all.size()) - 1);
	const auto& one  = all[static_cast<std::size_t>(pick)];
	MercsOf     out {static_cast<int>(all.size()), pick, one.known && !(one.dead && one.gear.empty()), static_cast<int>(MercPlaces(*view.mercs, static_cast<std::size_t>(pick)).size())};
	for (int body = 1; body <= static_cast<int>(MostPieces); ++body) out.has[static_cast<std::size_t>(body)] = MercHas(*view.mercs, static_cast<std::size_t>(pick), body);
	return out;
}
inline auto Portrait(int merc) -> std::string { return "SkmMer" + std::to_string(merc); }
inline auto MercNext(const MercsOf& mercs, const std::string& at, int way) -> std::string {   // "v" = down from the portraits
	const auto low = [&] {   // from the portraits up: the middle of the lowest places there are
		for (const int cell : {8, 10, 9}) if (mercs.has[static_cast<std::size_t>(cell)]) return "SkmCell" + std::to_string(cell);
		return std::string("SkmCell3");
	};
	if (const int face = NumberOf(at, "SkmMer"); face >= 0)
		return way == Up ? low() : way == Down ? "v" : way == Left ? (face > 0 ? Portrait(face - 1) : "") : way == Right ? (face + 1 < mercs.count ? Portrait(face + 1) : ToInventory) : "";
	if (const int row = NumberOf(at, "SkmRow"); row >= 0) {
		const auto line = [](int r) { return "SkmRow" + std::to_string(r); };
		return way == Up ? (row > 0 ? line(row - 1) : "") : way == Down ? (row + 1 < mercs.rows ? line(row + 1) : Portrait(mercs.pick)) : way == Left ? (row < 8 || !mercs.has[9] ? "SkmCell5" : "SkmCell9") : ToInventory;
	}
	const int cell = NumberOf(at, "SkmCell");
	int       to   = GearNext(cell, way);
	while (to > 0 && to < 100 && !mercs.has[static_cast<std::size_t>(to)]) to = GearNext(to, way);   // over a place mercenaries do not have
	if (to >= 100) return Portrait(mercs.pick);   // they stand below the gear
	if (to > 0) return "SkmCell" + std::to_string(to);
	if (to < 0) return !mercs.list ? ToInventory : cell == 5 ? "SkmRow3" : "SkmRow" + std::to_string(mercs.rows - 1);
	return "";
}

// The page Inventory, cell by cell as in the game. An item is one place; which of its cells the mark came to stays known, so a row is a row
struct InCell { int box = -1, x = 0, y = 0, width = 1, height = 1; };
inline auto NameOf(int box, int x, int y) -> std::string { return "SkaGrC" + std::to_string(box) + "." + std::to_string(x) + "." + std::to_string(y); }
inline auto CellOf(const std::string& at) -> InCell {
	const auto first = at.find('.'), second = at.rfind('.');
	const int  box   = NumberOf(at, "SkaGrC");
	return box >= 0 && second != std::string::npos && second > first ? InCell {box, std::stoi(at.substr(first + 1)), std::stoi(at.substr(second + 1))} : InCell {};
}
inline auto InBox(const CharmsView& c, const InCell& at) -> bool {
	return at.box >= 0 && at.box < 2 && at.x >= 0 && at.y >= 0 && at.x < c.width[static_cast<std::size_t>(at.box)] && at.y < c.height[static_cast<std::size_t>(at.box)];
}
inline auto Whole(const View& view, const InCell& at) -> InCell {   // the item on this cell, or the cell
	if (view.there) for (const auto& one : view.charms.cells) {
		const int w = (std::max)(1, one.slot.item.width), h = (std::max)(1, one.slot.item.height);
		if (one.box == at.box && at.x >= one.x && at.x < one.x + w && at.y >= one.y && at.y < one.y + h) return {one.box, one.x, one.y, w, h};
	}
	return at;
}
inline auto InventoryNext(const View& view, const std::string& at, int way) -> std::string {   // "v" = down from the lowest row
	const CharmsView& c    = view.charms;
	const InCell      cell = CellOf(at), all = Whole(view, cell);
	if (!InBox(c, cell)) return way == Right ? ToInventory : "";
	const auto wide = c.width[static_cast<std::size_t>(cell.box)], high = c.height[static_cast<std::size_t>(cell.box)];
	const auto beside = [&](int box, bool first) { const auto b = static_cast<std::size_t>(box); return NameOf(box, first ? 0 : c.width[b] - 1, (std::min)(cell.y, c.height[b] - 1)); };
	switch (way) {
	case Up:    return all.y > 0 ? NameOf(cell.box, cell.x, all.y - 1) : "";
	case Down:  return all.y + all.height < high ? NameOf(cell.box, cell.x, all.y + all.height) : "v";
	case Left:  return all.x > 0 ? NameOf(cell.box, all.x - 1, cell.y) : cell.box == 1 && c.width[0] > 0 && c.height[0] > 0 ? beside(0, false) : "";
	case Right: return all.x + all.width < wide ? NameOf(cell.box, all.x + all.width, cell.y) : cell.box == 0 && c.width[1] > 0 && c.height[1] > 0 ? beside(1, true) : ToInventory;
	default:    return "";
	}
}

inline auto First(const Choice& look, const View& view) -> std::string {   // where the mark stands when the page opens the first time
	switch (look.page) {
	case Page::Gear:        return Cell(1);
	case Page::Mercenaries: return MercsNow(look, view).count > 0 ? "SkmCell1" : Nowhere;
	case Page::Inventory:   for (int box = 0; box < 2; ++box) if (InBox(view.charms, {box, 0, 0})) return NameOf(box, 0, 0); return Nowhere;
	default:                return Nowhere;
	}
}
inline auto There(const Choice& look, const View& view, const std::string& at) -> bool {
	if (OnNote(at)) return HasNote(look, view) && There(look, view, FromOf(at));
	if (at == Nowhere) return First(look, view) == Nowhere;
	switch (look.page) {
	case Page::Gear:        return NumberOf(at, "SkaCell") > 0 || (view.there && NumberOf(at, "SkaRow") >= 0);   // an empty tab has no list
	case Page::Mercenaries: {
		const MercsOf mercs = MercsNow(look, view);
		return mercs.count > 0 && ((NumberOf(at, "SkmCell") > 0 && mercs.has[static_cast<std::size_t>(NumberOf(at, "SkmCell"))]) || at == Portrait(mercs.pick) || (mercs.list && NumberOf(at, "SkmRow") >= 0 && NumberOf(at, "SkmRow") < mercs.rows));
	}
	case Page::Inventory:   return InBox(view.charms, CellOf(at));
	default:                return false;
	}
}
// The place for the mark after a new look, another build or page: the same one while it is still there
inline auto Keep(const Choice& look, const View& view, const std::string& at) -> std::string {
	if (!Current(look, view) || (look.page == Page::Mercenaries && view.there && view.mercs == nullptr)) return at.empty() ? Nowhere : at;   // being read
	if (!at.empty() && There(look, view, at)) return at;
	if (OnNote(at)) return Keep(look, view, FromOf(at));
	if (const int count = MercsNow(look, view).count; count > 0 && NumberOf(at, "SkmMer") >= 0) return Portrait(MercsNow(look, view).pick);
	return First(look, view);
}
// "" = there is nothing that way, the mark stays
inline auto Next(const Choice& look, const View& view, const std::string& at, int way) -> std::string {
	if (OnNote(at)) return way == Right ? ToInventory : way == Up ? FromOf(at) : "";
	if (at.empty() || at == Nowhere) return way == Right ? ToInventory : way == Down ? NoteFrom(look, view, Nowhere) : "";
	std::string to;
	if (look.page == Page::Mercenaries) to = MercNext(MercsNow(look, view), at, way);
	else if (look.page == Page::Inventory) to = InventoryNext(view, at, way);
	else {
		const int row = NumberOf(at, "SkaRow"), next = GearNext(row >= 0 ? 100 + row : NumberOf(at, "SkaCell"), way);
		to = next == 0 ? (row >= 0 && way == Down ? "v" : "") : next < 0 ? ToInventory : next < 100 ? Cell(next) : view.there ? RowOf(next - 100) : "v";
	}
	return to == "v" ? NoteFrom(look, view, at) : to;
}
inline auto BoxOf(const Choice& look, const View& view, const std::string& at, Screen& s) -> Box {   // width 0 = no mark
	if (at.empty() || at == Nowhere) return {};
	if (OnNote(at)) return s.At(Note);
	if (look.page != Page::Inventory) return s.At(at);
	const InCell cell = CellOf(at);
	if (!InBox(view.charms, cell)) return {};
	const InCell all = Whole(view, cell);
	return CharmBox(view.charms, all.box, all.x, all.y, all.width, all.height, s);
}
inline auto PartOf(const std::string& at, const Box& box, const std::vector<ItemSpot>& spots) -> std::string {   // whose text shows there, "" = none
	if (at.empty() || at == Nowhere) return "";
	if (OnNote(at)) return Note;
	if (CellOf(at).box < 0) return at;
	for (const auto& spot : spots) if (spot.at.x == box.x && spot.at.y == box.y && spot.at.width == box.width && spot.at.height == box.height) return spot.part;
	return "";
}

// ---- the window for a name and its colour: places on it, all pressed as the mouse does ------------------------------------------------------------------------
struct NameSpot { enum Kind { Colour, Slider, Button, Letter } kind = Colour; int arg = 0; Box at; };   // arg: which one; for a letter the letter
constexpr const char* Keys = "1234567890qwertyuiopasdfghjkl'zxcvbnm-+%";                  // as the stash search has them
constexpr int KeyCols = 10, LetterCount = 40, KeysX = 435, KeysY = 810, KeyWide = 80, KeyHigh = 52, KeyStepX = 85, KeyStepY = 57;   // = mod.js armoryPad
inline auto KeyAt(int i) -> Box { return {KeysX + 17 + i % KeyCols * KeyStepX, KeysY + 14 + i / KeyCols * KeyStepY, KeyWide, KeyHigh}; }
inline auto NameSpots() -> const std::vector<NameSpot>& {
	static const std::vector<NameSpot> all = [] {
		using namespace SkColour;
		constexpr int X0 = RenameWindow::X, Y0 = RenameWindow::Y;
		std::vector<NameSpot> out;
		for (int i = 0; i < SkModel::PaletteCount; ++i) {
			const int second = i >= SkModel::PaletteGame ? 1 : 0, n = i - second * SkModel::PaletteGame;
			out.push_back({NameSpot::Colour, i, {X0 + GridX + n % 8 * Pitch, Y0 + GridY[second] + n / 8 * Pitch, SkColour::Cell, SkColour::Cell}});
		}
		for (int k = 0; k < 3; ++k) out.push_back({NameSpot::Slider, k, {X0 + BarX - 14, Y0 + BarY + k * BarStep - 26, BarW + 28, 52}});
		for (int k = 0; k < 3; ++k) out.push_back({NameSpot::Button, k, {X0 + ButtonX + k * ButtonPitch, Y0 + ButtonY, ButtonW, ButtonH}});
		for (int i = 0; i < LetterCount; ++i) out.push_back({NameSpot::Letter, Keys[i], KeyAt(i)});
		return out;
	}();
	return all;
}
inline auto NameSpotOf(NameSpot::Kind kind, int arg) -> int {
	const auto& all = NameSpots();
	for (std::size_t i = 0; i < all.size(); ++i) if (all[i].kind == kind && all[i].arg == arg) return static_cast<int>(i);
	return 0;
}
inline auto NameNext(int at, int way) -> int {   // the nearest one that way, the same one = there is none. Left and right on a slider change its colour instead
	const auto& all = NameSpots();
	const Box   a   = all[static_cast<std::size_t>(at)].at;
	const bool  flat = way == Left || way == Right, back = way == Left || way == Up;
	const auto  gap = [](int a0, int a1, int b0, int b1) { return (std::max)({0, b0 - a1, a0 - b1}); };
	int best = at, least = 1 << 30;
	for (std::size_t i = 0; i < all.size(); ++i) {
		const Box b = all[i].at;
		const int from = flat ? (back ? b.x + b.width : a.x + a.width) : back ? b.y + b.height : a.y + a.height, to = flat ? (back ? a.x : b.x) : back ? a.y : b.y;
		if (static_cast<int>(i) == at || to < from) continue;   // not that way
		const int beside = flat ? gap(a.y, a.y + a.height, b.y, b.y + b.height) : gap(a.x, a.x + a.width, b.x, b.x + b.width);
		const int middle = flat ? std::abs(2 * a.y + a.height - 2 * b.y - b.height) : std::abs(2 * a.x + a.width - 2 * b.x - b.width);
		if (const int far = (to - from) * 4 + beside * 12 + middle / 2; far < least) { least = far; best = static_cast<int>(i); }
	}
	return best;
}
enum class Capital { Auto, Big, Small };                 // Auto: the first letter of a word is one, until LB or RB was used
inline auto IsBig(Capital capital, const std::string& text) -> bool { return capital == Capital::Big || (capital == Capital::Auto && (text.empty() || text.back() == ' ')); }
inline auto KeyOf(int letter, bool big) -> char { return static_cast<char>(big && letter >= 'a' && letter <= 'z' ? letter - 32 : letter); }

// The mark: a frame of four rectangles around a place. 3 units each, thinner ones lose a side on some screens
constexpr int Edge = 3;
inline auto Mark(const Box& at) -> std::array<Box, 4> {
	const int x = at.x - Edge, y = at.y - Edge, w = at.width + 2 * Edge, h = at.height + 2 * Edge;
	return {{{x, y, w, Edge}, {x, y + h - Edge, w, Edge}, {x, y + Edge, Edge, h - 2 * Edge}, {x + w - Edge, y + Edge, Edge, h - 2 * Edge}}};
}

// ---- the line at the bottom. The signs are letters of the game's own font. It names only what does something now -------------------------
inline constexpr const char *SignA = "\xEE\x80\x93", *SignB = "\xEE\x80\x94", *SignX = "\xEE\x80\x95", *SignY = "\xEE\x80\x96", *SignLB = "\xEE\x80\x8B", *SignRB = "\xEE\x80\x8C", *SignR = "\xEE\x80\x89";
struct LineOf { Focus focus = Focus::Ours; Ask ask = Ask::None; Page page = Page::Gear; bool canWear = false, canSave = false, hand = false; const char* turn = ""; Over over = Over::Nothing; bool used = true, readable = true, alone = false; };   // canSave: also on an empty tab; used, readable: the build of that tab   // hand = an item is on the pointer; turn = what R does on our side
inline auto TurnOf(const Choice& look, const View& view) -> const char* {
	if (look.page == Page::Gear) return "Weapon Set";
	if (look.page == Page::Mercenaries) return MercsNow(look, view).count > 1 ? "Next Mercenary" : "";
	if (look.page == Page::Inventory && Current(look, view) && view.there && view.charms.known) return view.charms.ignore ? "Use Inventory" : "Ignore Inventory";
	if (look.page == Page::Skills && Current(look, view) && view.there && !view.levels.empty()) return look.points ? "Skill Levels" : "Your Points";
	return "";
}
inline auto LineFor(const Choice& look, const View& view, Focus focus, bool hand, Over over, bool alone = false) -> LineOf {
	const bool current = Current(look, view);
	const auto& tab    = view.tabs[static_cast<std::size_t>(look.picked)];
	return {focus, look.ask, look.page, current && view.canWear, current, hand, TurnOf(look, view), over, current && tab.used, tab.readable, alone};
}
inline auto Line(const LineOf& s) -> std::string {
	std::string t;
	const auto add = [&](std::initializer_list<const char*> signs, const char* text, bool close = false) {   // close = it belongs to the one before
		if (!t.empty()) t += close ? "   " : "     ";
		for (const char* c : signs) t += c;
		t += std::string(" ") + text;
	};
	if (s.ask != Ask::None) {
		add({SignA}, s.ask == Ask::Wear ? "Yes, equip it" : s.ask == Ask::Save ? "Yes, save it" : "Yes, delete it");
		add({SignB}, "No");
		return t;
	}
	if (s.over == Over::Menu) { add({SignA}, "Choose"); add({SignB}, "Back"); return t; }
	if (s.over == Over::Name) { add({SignA}, "Pick"); add({SignX}, "Delete"); add({SignY}, "Space"); add({SignLB, SignRB}, "Capitals"); add({SignB}, "Cancel"); return t; }
	const bool beside = s.focus == Focus::Item || s.focus == Focus::Other;
	if (beside) {
		if (s.hand) add({SignA}, "Place"); else if (s.focus == Focus::Item) add({SignA}, "Pick Up");
	} else if (s.canWear && s.focus == Focus::Ours) add({SignA}, "Equip");
	if (s.canSave) add({SignX}, "Save");
	if (s.focus == Focus::Item && !s.hand) add({SignY}, "Compare");
	if (!beside && s.used) add({SignY}, s.readable ? "Rename / Delete" : "Delete");
	if (s.alone) add({SignLB, SignRB}, "Page");
	else if (s.page == Page::Gear) { add({SignLB}, "Previous Tab"); add({SignRB}, "Page", true); }
	else if (static_cast<int>(s.page) == Pages - 1) { add({SignLB}, "Page"); add({SignRB}, "Next Tab", true); }
	else add({SignLB, SignRB}, "Page");
	if (beside) add({SignR}, "Swap Weapons");              // the game's own button: the weapons that are worn
	else if (*s.turn != 0) add({SignR}, s.turn);
	if (!s.hand) add({SignB}, "Close Menu");
	return t;
}

// With a controller the window is a tab, so the stash is closed when it opens. While the player stands where the stash was open it still counts.
inline constexpr const char *NoStash = "Open your stash first.", *NoStashPad = "Open your stash once, then come back here.";   // NoStash = armory.cpp
inline void Words(View& view) { for (auto& stop : view.stops) if (stop == NoStash) stop = NoStashPad; }
struct Place { std::uint64_t game = 0, unit = 0; std::uint32_t x = 0, y = 0, level = 0; };   // where the character stood
constexpr std::uint32_t StashNear = 3;                   // subtiles
inline auto Near(const Place& a, const Place& b) -> bool {
	const auto far = [](std::uint32_t p, std::uint32_t q) { return (p > q ? p - q : q - p) > StashNear; };
	return a.unit != 0 && a.game == b.game && a.unit == b.unit && a.level == b.level && !far(a.x, b.x) && !far(a.y, b.y);
}

// What only this window has: the mark around a place (width 0 = none now) and the line at the bottom
inline void Draw(const Box& place, const LineOf& line, Screen& s) {
	const auto mark = Mark(place);
	for (std::size_t i = 0; i < mark.size(); ++i) {
		const std::string part = "SkaPadM" + std::to_string(i);
		if (place.width <= 0) s.Show(part, false); else s.Place(part, mark[i].x, mark[i].y, mark[i].width, mark[i].height);
	}
	s.Say("SkaPadHint", 0, Line(line));
}
constexpr const char* MenuLines[] = {"Rename", "Delete"};
inline void DrawMenu(int at, const std::string& name, Screen& s) {   // -1 = closed. Places: mod.js armoryPad
	s.Show("SkaPadMenu", at >= 0);
	if (at < 0) return;
	s.Say("SkaPadMenuT", 0, Fit(name, 480, 28));
	const Box row = s.At("SkaPadMenuR" + std::to_string(at));
	s.Place("SkaPadMenuOn", row.x, row.y, row.width, row.height);
}
inline void DrawKeys(bool open, bool big, Screen& s) {
	s.Show("SkaPadKeys", open);
	if (open) for (int i = 0; i < LetterCount; ++i) s.Say("SkaPadKey" + std::to_string(i), 0, std::string(1, KeyOf(Keys[i], big)));
}

}  // namespace Armory::Pad
