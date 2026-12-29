// Skorbis QoL Bundle - how the Armory window looks (see armory_view.h). All places, sizes and colours are in mod.js armoryWindow(); this file says
// which part shows what. No SDK in here: tests/armory_draw.cpp + tools/draw_armory.py make pictures of exactly this code.

#include "armory_mercs.h"

#include <algorithm>
#include <cmath>

namespace Armory {

namespace {

#include "statbook_fontw.inc"

constexpr const char* PageNames[Pages] = {"Equipment", "Mercenaries", "Inventory", "Stats", "Skills"};
constexpr int Letters = 100;                                 // = LETTERS in mod.js
constexpr int MarkLetters = 4;                               // L and R, on the trees and in the row below them: SkaMk in mod.js
// the list below the doll: body locations in the order of the picture
constexpr std::array<int, 12> Order {1, 2, 3, 10, 8, 9, 6, 7, 4, 5, 11, 12};

auto N(const char* part, int i) -> std::string { return part + std::to_string(i); }

// ---- the frame of the window --------------------------------------------------------------------------------------------------------------

void DrawTabs(const Choice& look, const View& view, Screen& s) {
	int used = 0;
	for (int i = 0; i < Builds; ++i) {
		const BuildTab&  tab  = view.tabs[static_cast<std::size_t>(i)];
		const auto  part = N("SkaTabT", i);
		const Box   at   = s.At(N("SkaTab", i));
		const int   Room = at.width - 24;
		s.Show(N("SkaTabOn", i), i == look.picked);
		if (view.picked < 0) { s.Say(part, 'd', ""); continue; }   // nothing is known yet
		if (!tab.used || !tab.readable) { s.Say(part, tab.used ? 'r' : 'd', tab.used ? "Not readable" : "Empty"); continue; }
		const int size = Wide(tab.name, 26) <= Room ? 26 : 21;
		const auto name = Fit(tab.name, Room, size);
		s.Say(part, 'g', tab.colour < 0 && size == 26 ? name : "");
		if (tab.colour >= 0 || size != 26) used = WriteLetters(s, "SkaK", used, Letters, name, size, tab.colour >= 0 ? tab.colour : 0xC7B377, at, true);
	}
	for (int i = used; i < Letters; ++i) s.Show(N("SkaK", i), false);
}

// An answer that is too long for its place. First what happened, below it the rest as far as there is room, "Read the chat." always. The chat has all of it
void ShortNote(const std::string& text, bool pad, std::string& first, std::string& second) {
	const int room = pad ? NotePadRoom : NoteRoom, size = pad ? NotePadSize : 18;
	const auto wide = [&](const std::string& t) { return pad ? WideAt(t, size) : Wide(t, size); };
	std::vector<std::string> parts;
	for (std::size_t from = 0; from < text.size();) {
		const auto dot = text.find(". ", from);
		parts.push_back(text.substr(from, dot == std::string::npos ? std::string::npos : dot + 1 - from));
		from = dot == std::string::npos ? text.size() : dot + 2;
	}
	first = parts.empty() ? "" : pad ? FitAt(parts.front(), room, size) : Fit(parts.front(), room, size);
	second.clear();
	if (parts.size() < 2) return;
	parts.erase(parts.begin());
	const auto rest = [&parts] {
		std::string all;
		for (const auto& part : parts) all += (all.empty() ? "" : " ") + part;
		return all;
	};
	while (parts.size() > 1 && wide(rest()) > room) parts.erase(parts.end() - (parts.back() == "Read the chat." ? 2 : 1));
	second = rest();
	second = pad ? FitAt(second, room, size) : Fit(second, room, size);
}

auto DrawNote(const Choice& look, const View& view, Screen& s) -> int {   // the gold frame at the bottom: one text of up to two lines, or two lines. How wide it is at size 24
	std::string one, first, second;
	char        c = 'w', c1 = 'r', c2 = 'g';
	const BuildTab&  tab = view.tabs[static_cast<std::size_t>(look.picked)];
	const bool  current = view.picked == look.picked;   // else the answer to the last click is still on its way
	if ((look.message || view.picked < 0) && !view.message.empty()) {
		one = view.message;
		c   = view.good ? 'w' : 'r';
		if (!view.good && (look.pad ? WideAt(one, NotePadSize) > NotePadRoom : RowsAt(one, NoteRoom, NoteSize).size() > 2)) {   // the two small lines are red and gold: only for bad news
			ShortNote(view.message, look.pad, first, second);
			one.clear();
		}
	}
	else if (!current) {}
	else if (tab.used && !tab.readable) { one = "This build is damaged or from a newer version."; c = 'r'; }
	else if (view.there) {
		std::string own;
		if (look.page == Page::Mercenaries) own = MercNote(view);
		else if (look.page == Page::Inventory) {
			char ours = 'w';
			own = CharmNote(view, ours);
			if (view.stops.empty()) { one = own; c = ours; }
		} else if (look.page == Page::Stats) own = "Green goes up, red goes down.";
		if (look.page == Page::Skills) own = (look.points || view.levels.empty() ? "Green goes up, red goes down." : "Blue: raised by gear, charms or sets.");
		if (look.page == Page::Skills && view.keys != 0) own += " " + (!view.keysSure ? "Skill keys change too." : std::to_string(view.keys) + (view.keys == 1 ? " skill key changes." : " skill keys change."));
		if (!one.empty()) {}
		else if (view.stops.empty() && view.missing == 0 && view.charms.Warns() && own.empty()) {
			first  = CharmsWarn(view.charms) + ".";
			second = view.rest ? "You wear the rest. See the page Inventory." : "The page Inventory shows which.";
		} else if (view.stops.empty() && view.charms.Warns() && own.empty()) {
			first  = WarningText(view.missing, view.charms);
			second = look.pad ? "Go down to this line to read which." : view.rest ? "You wear the rest. Point at Equip: which." : "Point at Equip to read which.";
		} else if (view.stops.empty() && view.missing > 0 && own.empty()) {
			first  = view.missing == 1 ? "1 saved piece is missing." : std::to_string(view.missing) + " saved pieces are missing.";
			second = view.rest ? "You wear the rest: nothing to equip." : view.missing == 1 ? "Its place stays empty when you equip it." : "Their places stay empty when you equip it.";
		} else if (view.stops.empty()) {
			one = !own.empty() ? own : view.wears ? "You wear this build." : "Ready.";
			c   = own.empty() ? 'w' : look.page == Page::Mercenaries ? 'l' : 'd';
		} else if (Long(view.stops, look.pad)) {   // with a controller there is room for all of nearly every single reason
			first  = look.pad ? Fit(view.stops.front(), 1500, 24) : Fit(view.stops.front(), 624, 18);
			second = view.stops.size() == 1 ? look.pad ? "Go down to this line to read all." : "Point at Equip to read all." : "and " + std::to_string(view.stops.size() - 1) + (look.pad ? " more. Go down to this line to read all." : " more. Point at Equip to read all.");
		} else { one = view.stops.front(); c = 'r'; }
	}
	s.Say("SkaNote", c, one);
	s.Say("SkaNoteA", c1, first);
	s.Say("SkaNoteB", c2, second);
	return (std::max)({Wide(one, 24), Wide(first, 24), Wide(second, 24)});
}

// ---- page 1: gear ------------------------------------------------------------------------------------------------------------------------

auto BodyOf(int cell, int set) -> int { return set == 1 && (cell == 4 || cell == 5) ? cell + 7 : cell; }

void DrawDoll(const Choice& look, const View& view, bool current, bool shown, Screen& s) {
	for (int side = 0; side < 2; ++side) for (int k = 0; k < 2; ++k) {
		const bool on = k == look.set;
		s.Show(N("SkaSet", side * 2 + k) + "o", on);
		s.Say(N("SkaSetT", side * 2 + k), on ? 'w' : 'd', k == 0 ? "I" : "II");
	}
	for (int cell = 1; cell <= 10; ++cell) {
		const Slot& slot = view.gear[static_cast<std::size_t>(BodyOf(cell, look.set))];
		const bool  on   = shown && slot.state != Piece::None;
		const auto  file = on ? PictureFile(slot.item) : "";
		const std::string id = std::to_string(cell);
		s.Show("SkaEmp" + id, current && !on);
		s.Show("SkaNew" + id, on && slot.state == Piece::Comes);
		s.Show("SkaOff" + id, on && slot.state == Piece::Missing);
		s.Say("SkaLost" + id, 'r', on && slot.state == Piece::Missing ? "Not found" : "");
		if (const bool eth = !file.empty() && IsEthereal(slot.item.key); cell != 2 && cell != 6 && cell != 7) {
			s.Show("SkaEth" + id, eth);
			s.Show("SkaEtb" + id, eth && slot.state == Piece::Comes);
		}
		s.Say("SkaWord" + id, 'l', file.empty() && on && slot.state != Piece::Missing ? slot.item.name : "");
		DrawPiece(s, "Ska", cell, file.empty() ? nullptr : &slot.item);
	}
}

void DrawGear(const Choice& look, const View& view, bool current, Screen& s) {
	const bool there = current && view.there, empty = current && !view.tabs[static_cast<std::size_t>(look.picked)].used;
	DrawDoll(look, view, current, there, s);
	s.Say("SkaBoxT", 'g', there ? "When you equip it" : empty ? "Nothing saved here" : "");
	for (int i = 0; i < 2; ++i) s.Show(N("SkaRule", i + 1), there);

	// how many pieces: at most two lines, the ones that matter first
	struct Count { int n; char c; const char* one; const char* many; };
	std::vector<Count> counts;
	if (there) {
		if (view.comes > 0) counts.push_back({view.comes, 'w', "piece goes on", "pieces go on"});
		if (view.missing > 0) counts.push_back({view.missing, 'r', "is missing", "are missing"});
		if (counts.size() < 2 && view.stays > 0) counts.push_back({view.stays, 'd', "you wear already", "you wear already"});
	}
	for (std::size_t i = 0; i < 2; ++i) {
		const bool on = i < counts.size();
		s.Say(N("SkaCnt", static_cast<int>(i)), on ? counts[i].c : 'w', on ? std::to_string(counts[i].n) : "");
		s.Say(N("SkaCntT", static_cast<int>(i)), on ? counts[i].c : 'w', on ? counts[i].n == 1 ? counts[i].one : counts[i].many : "");
	}
	s.Say("SkaOld", 'l', there ? view.old : "");

	const bool coin = there && view.cost == Cost::Token;
	std::string a, b;
	if (there) switch (view.cost) {
	case Cost::Same:        a = "Same points as now"; b = "No token needed."; break;
	case Cost::Token:       a = "Other points"; b = "1 token, you have " + std::to_string(view.tokens); break;
	case Cost::Free:        a = "Other points"; b = "They cost nothing."; break;
	case Cost::Spend:       a = "Other points"; b = "Free points, no token."; break;
	case Cost::NotPossible: a = "Other points"; b = view.tokens == 0 ? "You have no token." : "Not possible now."; break;
	}
	s.Show("SkaCoin", coin);
	s.Say("SkaCoinA", 'w', coin ? a : "");
	s.Say("SkaCoinB", 'g', coin ? b : "");
	s.Say("SkaCostA", there && view.cost == Cost::NotPossible ? 'r' : 'w', coin ? "" : a);
	s.Say("SkaCostB", 'l', coin ? "" : b);
	const auto& charms = view.charms;
	const auto  move = CharmsMove(charms, false), warn = CharmsWarn(charms);
	s.Say("SkaChmA", charms.known ? 'w' : 'd', !there ? "" : charms.known ? std::to_string(charms.count[0] + charms.count[1]) + (charms.count[0] + charms.count[1] == 1 ? " charm" : " charms") : "Saved without charms");
	s.Say("SkaChmB", there && !warn.empty() ? 'r' : 'l', !there ? "" : !charms.known ? "They are left alone" : !warn.empty() ? warn : !move.empty() ? move : charms.count[0] + charms.count[1] > 0 ? "They stay as they are" : "None in this build");
	s.Show("SkaRule3", there);
	s.Say("SkaLvlA", 'd', there ? "Saved at level " + std::to_string(view.level) : "");
	s.Say("SkaLvlB", 'd', there ? "Your level now: " + std::to_string(view.levelNow) : "");
	s.Say("SkaBlue", 't', there && view.comes > 0 ? "Blue: goes on when you equip it" : "");
	constexpr const char* Keeps[] = {"Save keeps what you have now:", "the gear you wear, both weapon sets", "your stat and skill points", "the skills on your mouse buttons and keys", "your charms and where they lie", "a look at your mercenaries"};
	for (int i = 0; i < static_cast<int>(std::size(Keeps)); ++i) s.Say(N("SkaKeep", i), i == 0 ? 'w' : 'l', empty ? Keeps[i] : "");

	s.Show("SkaListMid", there);
	s.Say("SkaListNote", 'd', empty ? "Nothing leaves your stash when you save. A build only remembers which items belong to it." : "");
	for (int i = 0; i < static_cast<int>(Order.size()); ++i) {
		const int   body = Order[static_cast<std::size_t>(i)];
		const Slot& slot = view.gear[static_cast<std::size_t>(body)];
		const bool  none = slot.state == Piece::None, gone = slot.state == Piece::Missing;
		s.Say(N("SkaRowA", i), 'd', there ? SlotName(body) : "");
		const int   line = i < 6 ? 582 : 492, room = line - 14 - WideAt(slot.where, 21);   // from the name to the end of the line; the word at its end takes what it needs
		SayLong(s, "SkaRowB", i, none ? 'k' : gone ? 'x' : ColourOf(slot.item.key), !there ? "" : none ? "Empty" : slot.item.name.empty() ? "?" : slot.item.name, {(std::max)(i < 6 ? 410 : 322, room), room, line - 192}, GearSizes);
		s.Say(N("SkaRowC", i), gone ? 'r' : slot.state == Piece::Stays ? 'd' : 't', there ? slot.where : "");
	}
}

// ---- page 4: stats, page 5: skills ---------------------------------------------------------------------------------------------------------

void DrawStats(const View& view, bool there, Screen& s) {
	struct Line { const char* name; std::string saved, now; int change; };   // change: 1 up, -1 down, 0 the same
	const auto number = [](const char* name, std::int64_t saved, std::int64_t now) { return Line {name, std::to_string(saved), std::to_string(now), saved > now ? 1 : saved < now ? -1 : 0}; };
	const auto sum    = [](const Points& p) { std::int64_t all = 0; for (const auto& [skill, rank] : p.skills) all += rank; return all; };
	const auto hand   = [&view](const char* name, std::int32_t saved, std::int32_t now, std::size_t button) {
		const auto text = [](std::int32_t skill, std::int32_t charges) { const auto n = SkillName(skill >= 0 ? skill : charges); return n.empty() ? std::string("-") : skill >= 0 ? n : n + " (item)"; };
		const auto is = text(now, view.mouseChargesNow[button]);
		return Line {name, saved >= 0 || view.mouseCharges[button] >= 0 ? text(saved, view.mouseCharges[button]) : is, is, saved >= 0 && saved != now ? 1 : 0};   // none saved: it stays what it is
	};
	const Points &a = view.saved, &b = view.have;
	const std::array<Line, 10> lines {{number("Strength", a.strength, b.strength), number("Dexterity", a.dexterity, b.dexterity), number("Vitality", a.vitality, b.vitality), number("Energy", a.energy, b.energy),
		number("Points left", view.freeStats, view.freeStatsNow), number("Points used", sum(a), sum(b)), number("Points left", view.freeSkills, view.freeSkillsNow), hand("Left button", view.left, view.leftNow, 0),
		hand("Right button", view.right, view.rightNow, 1), {"Level", std::to_string(view.level), std::to_string(view.levelNow), 0}}};
	const auto fit = [](const std::string& text, int room) {   // "(item)" only where the whole of it has room, also in two small lines
		const std::string_view mark = " (item)";
		return text.ends_with(mark) && FitTwoAt(text, room, StatSizes.small) != text ? text.substr(0, text.size() - mark.size()) : text;
	};
	for (int i = 0; i < 10; ++i) {
		const Line& line = lines[static_cast<std::size_t>(i)];
		s.Say(N("SkaStA", i), 'w', line.name);
		SayLong(s, "SkaStB", i, line.change > 0 ? 'n' : line.change < 0 ? 'r' : 'w', there ? fit(line.saved, 250) : "", {250, 250, 250}, StatSizes);
		SayLong(s, "SkaStC", i, 'd', there ? fit(line.now, 194) : "", {190, 190, 194}, StatSizes);   // 194: the longest word fits, and Saved beside it stays apart
	}
	std::string first, second;
	if (there) switch (view.cost) {
	case Cost::Same:        first = "The points are the same as now."; second = "Equip needs no token."; break;
	case Cost::Token:       first = "The points are different, so Equip uses 1 Token of Absolution."; second = "You have " + std::to_string(view.tokens) + (view.inTab == 0 ? std::string() : (view.inTab < view.tokens ? ", " + std::to_string(view.inTab) + " of them" : std::string()) + " on the Materials tab") + ". Same points: no token."; break;
	case Cost::Free:        first = "The points are different."; second = "They cost nothing: your option in Options > Extensions."; break;
	case Cost::Spend:       first = "The build has more points than you now."; second = "Equip only spends your free points, no token."; break;
	case Cost::NotPossible: first = "The points are different."; second = view.tokens == 0 ? "Equip needs a Token of Absolution, and you have none." : "Equip can not set them now."; break;
	}
	s.Show("SkaTk", there && view.cost == Cost::Token);
	s.Say("SkaTkA", there && view.cost == Cost::NotPossible ? 'r' : 'w', first);
	s.Say("SkaTkB", 'g', second);
}

constexpr int TreeLeft = 102, TreeStep = 516;                // where the first tree starts, and how far the next one is: page 5 in mod.js
// The row below the trees: what lies on the mouse buttons and the skill keys, beside each other as the game shows them over its skill bar.
// marks = the letters of the pool SkaMk that the trees have used
void DrawBindings(const Choice& look, const View& view, bool there, int marks, Screen& s) {
	constexpr int Size = BindingSize, Label = 100;
	const auto all = there ? Bindings(look, view) : std::vector<Binding> {};
	for (const auto& part : s.shown) s.Show(part, false);
	s.shown.clear();
	s.Say("SkaOtT", 'w', !there ? "" : look.pad ? "Skill Bindings: Mouse and Keyboard" : "Active Skill Bindings");
	s.Say("SkaOtC", 'd', !there || view.levels.empty() ? "" : look.points ? "The points you put in" : look.pad ? "Right stick: your points" : "Hold Ctrl: your points");   // always to be seen, the note below can have something else to say
	s.Say("SkaOtN", 'l', there && all.empty() ? "No skill on a mouse button or a key." : "");
	s.Show("SkaOtB", true);
	const int count = static_cast<int>(all.size());
	int       ring  = 2;                 // 0 and 1 are on the trees
	for (int i = 0; i < MostBindings; ++i) {
		if (i >= count) {
			s.Show(N("SkaOk", i), false);
			s.Say(N("SkaOx", i), 'l', "");
			s.Say(N("SkaOy", i), 0, "");
			continue;
		}
		const Binding& one = all[static_cast<std::size_t>(i)];
		const Box      at = BindingAt(i, count);
		s.Place(N("SkaOk", i), at.x, at.y, at.width, at.height);
		// every icon is there twice: a skill can lie on a mouse button and on a key, or on a key and on another one with charges. A third time: its name
		std::string icon;
		if ((one.skill < 350 && one.skill >= 0) || one.skill == 411 || (one.skill >= 373 && one.skill <= 402))   // = the icons in mod.js
			for (const char* set : {"SkaOt", "SkaOu"}) if (icon.empty() && std::find(s.shown.begin(), s.shown.end(), N(set, one.skill)) == s.shown.end()) icon = N(set, one.skill);
		if (!icon.empty()) { s.Place(icon, at.x, at.y, at.width, at.height); s.shown.push_back(icon); }
		else s.Place(N("SkaOx", i) + "_l", at.x, at.y, at.width, at.height);
		s.Say(N("SkaOx", i), 'l', !icon.empty() ? "" : SkillName(one.skill).empty() ? "Skill " + std::to_string(one.skill) : SkillName(one.skill));
		s.Place(N("SkaOy", i), at.x + Size - 1 - Label, at.y - 4, Label, 60);
		s.Say(N("SkaOy", i), 0, one.key);
		if (one.mouse[0] != 0) {
			s.Image(N("SkaRing", ring), "PANEL\\SkorbisQol\\armory_ring", at.x, at.y, Size, Size);
			s.Tint(N("SkaRing", ring++), look.mark);
			marks = WriteLetters(s, "SkaMk", marks, MarkLetters, one.mouse, 26, look.mark, {at.x + 6, at.y + Size - 38, 70, 36}, false);
		}
	}
	for (; ring < 4; ++ring) s.Show(N("SkaRing", ring), false);
	s.Rest("SkaMk", marks, MarkLetters);
}
void DrawSkills(const Choice& look, const View& view, bool there, Screen& s) {
	const int who = static_cast<int>(view.classId);
	for (int c = 0; c < static_cast<int>(FirstSkill.size()); ++c) s.Show(N("SkaTree", c), view.levelNow > 0 && c == who);
	const bool never = !there && view.picked == look.picked && !view.tabs[static_cast<std::size_t>(look.picked)].used;   // an empty build: the page Mercenaries says the same
	for (int t = 0; t < 3; ++t) if (view.levelNow == 0 || !there) s.Say(N("SkaSp", t), 'w', never ? "Not saved yet" : "");
	int marks = 0;   // the skills on the mouse buttons: a frame and L / R in the player's colour
	const auto mark = [&](int i, std::int32_t skill, const char* text) {
		const bool on = look.treeMarks && there && view.levelNow > 0 && who < static_cast<int>(FirstSkill.size()) && skill >= FirstSkill[static_cast<std::size_t>(who)] && skill < FirstSkill[static_cast<std::size_t>(who)] + 30;
		if (!on || *text == 0) { s.Show(N("SkaRing", i), false); return; }
		const Box at = s.At(N("SkaSk", skill));
		s.Image(N("SkaRing", i), "PANEL\\SkorbisQol\\armory_ring", at.x - 4, at.y - 4, 100, 100);
		s.Tint(N("SkaRing", i), look.mark);
		marks = WriteLetters(s, "SkaMk", marks, MarkLetters, text, 26, look.mark, {at.x + 8, at.y + 54, 80, 36}, false);
	};
	mark(0, view.left, view.left == view.right ? "L R" : "L");
	mark(1, view.right, view.left == view.right ? "" : "R");
	DrawBindings(look, view, there && view.levelNow > 0, marks, s);
	if (view.levelNow == 0 || who >= static_cast<int>(FirstSkill.size())) return;
	const auto rank = [](const Points& p, int id) { const auto it = p.skills.find(static_cast<std::uint32_t>(id)); return it != p.skills.end() ? it->second : 0; };
	std::array<int, 3> spent {};
	for (int i = 0; i < 30; ++i) {
		const int id = FirstSkill[static_cast<std::size_t>(who)] + i;
		const Box at = s.At(N("SkaSk", id));
		s.Place(N("SkaOn", i), at.x, at.y, 150, 100);
		const int saved = there ? rank(view.saved, id) : 0, now = there ? rank(view.have, id) : 0;
		if (const bool levels = there && !look.points && !view.levels.empty(); levels) {   // as high as it is with the gear
			const auto it    = view.levels.find(static_cast<std::uint32_t>(id));
			const int  level = it != view.levels.end() ? it->second : 0;
			s.Show(N("SkaDim", i), level == 0);
			s.Say(N("SkaRk", i), level > saved ? 'b' : 'w', level > 0 ? std::to_string(level) : "");
		} else {
			s.Show(N("SkaDim", i), saved == 0);
			s.Say(N("SkaRk", i), saved > now ? 'n' : saved < now ? 'r' : 'w', saved > 0 || now > 0 ? std::to_string(saved) : "");
		}
		if (const int t = (at.x - TreeLeft) / TreeStep; t >= 0 && t < 3) spent[static_cast<std::size_t>(t)] += saved;
		std::string key;   // the key it has in this build, by the name the player gave that key
		if (there && look.treeMarks) for (std::size_t k = 0; k < view.keysSaved.size(); ++k) if (view.keysSaved[k].skill == id && view.chargesSaved[k] < 0 && key.empty()) key = look.keyNames[k];
		if (!key.empty()) s.Place(N("SkaKy", i), -10, -2, 100, 60);
		s.Say(N("SkaKy", i), 0, key);
	}
	if (there) for (int t = 0; t < 3; ++t) {
		const int points = spent[static_cast<std::size_t>(t)];
		s.Say(N("SkaSp", t), 'w', std::to_string(points) + (points == 1 ? " Point Spent" : " Points Spent"));
	}
}

}  // namespace

void SayLong(Screen& screen, const std::string& part, int i, char colour, const std::string& text, const LongSizes& rooms, const LongSizes& sizes) {
	const std::string middle = N((part + "M").c_str(), i), two = N((part + "S").c_str(), i);
	int which = Wide(text, sizes.usual) <= rooms.usual ? 0 : WideAt(text, sizes.middle) <= rooms.middle ? 1 : 2;
	if (which > 0 && screen.At(two + "_" + colour).width == 0) which = 0;   // a data mod from before these boxes: cut
	screen.Say(N(part.c_str(), i), colour, which == 0 ? FitName(text, rooms.usual, sizes.usual) : "");
	screen.Say(middle, colour, which == 1 ? text : "");
	screen.Say(two, colour, which == 2 ? FitTwoAt(text, rooms.small, sizes.small) : "");
}

// every letter is a picture (gen_note_letters.py of the UI Bundle), at the places the game's own text would have
auto WriteLetters(Screen& screen, const std::string& pool, int used, int most, const std::string& text, int size, std::int32_t colour, const Box& at, bool middle) -> int {
	constexpr int Pad = 6, PictureHigh = 48;
	const float   em = size == 26 ? 35.1F : 27.3F, gap = size == 26 ? 0.2F : 0.75F, step = static_cast<float>(Drawn(size)) / static_cast<float>(size);   // larger text: the pictures stay, with more room between them
	const auto    wide = [&](unsigned char c) { return static_cast<float>(ExocetW[c >= 32 && c < 127 ? c - 32 : 0]) * em / 1000.0F; };
	float         sum = -gap;
	for (const unsigned char c : text) sum += wide(c) * step + gap;
	float x = static_cast<float>(at.x) + (middle ? (static_cast<float>(at.width) - sum) / 2 : 0.0F);
	for (const unsigned char c : text) {
		if (c > 32 && c < 127 && used < most) {
			constexpr char    hex[] = "0123456789abcdef";
			const std::string part  = pool + std::to_string(used++);
			screen.Image(part, "PANEL\\SkorbisQol\\al" + std::to_string(size) + "_" + hex[c >> 4] + hex[c & 15], static_cast<int>(std::lround(x)) - Pad, at.y + at.height / 2 - PictureHigh / 2,
				static_cast<int>(wide(c) + 0.999F) + 2 * Pad, PictureHigh);
			screen.Tint(part, colour);
		}
		x += wide(c) * step + gap;
	}
	return used;
}

void Draw(const Choice& look, const View& view, Screen& s) {
	const bool current = view.picked == look.picked, used = view.tabs[static_cast<std::size_t>(look.picked)].used;
	DrawTabs(look, view, s);
	s.Say("SkaPage", 'g', std::string(PageNames[static_cast<int>(look.page)]) + "   " + std::to_string(static_cast<int>(look.page) + 1) + " / " + std::to_string(Pages));
	const int note = DrawNote(look, view, s);
	if (!look.pad && (current || view.picked < 0)) {   // while the answer to a click is on its way they stay as they are
		const auto button = [&](const std::string& part, bool can) {
			s.Button(part, true, can);
			s.Show(part + "N", !can);   // the game does not draw a button of ours grey by itself: a dark layer over it
		};
		button("SkaSave", current);
		button("SkaRename", current && view.there);
		button("SkaDelete", current && used);
		button("SkaWear", current && view.canWear);
	}
	const bool warn = current && view.there && (view.missing > 0 || view.charms.Warns());
	if (look.pad && warn) s.Place("SkaWarn", (1740 - note) / 2 - 72, 1442, 64, 64);   // left of the text
	else s.Show("SkaWarn", warn);
	if (look.page == Page::Gear) DrawGear(look, view, current, s);
	if (look.page == Page::Inventory) DrawCharmPage(view, current && view.there, s);
	if (look.page == Page::Mercenaries) DrawMercs(look, view, s);
	if (look.page == Page::Stats) DrawStats(view, current && view.there, s);
	if (look.page == Page::Skills) DrawSkills(look, view, current && view.there, s);
	DrawSockets(look, view, s);
	for (int i = 0; i < Pages; ++i) s.Show(N("SkaPg", i), i == static_cast<int>(look.page));   // last: a page comes when it is ready

	// the list of the pages, over the page bar
	if (!look.pad) {
		for (int i = 0; i < Pages; ++i) {
			const bool open = i == static_cast<int>(look.page);
			s.Say(N("SkaLstT", i), 'g', look.list ? PageNames[i] : "");
			s.Show(N("SkaLstS", i), look.list && open);
			s.Show(N("SkaLstH", i), look.list && !open && i == look.row);
		}
		s.Show("SkaLst", look.list);
	}

	// the question over the window
	const bool ask = look.ask != Ask::None;
	const char* const titles[] = {"", "Equip \"", "Save over \"", "Delete \""};
	const std::string title = titles[static_cast<std::size_t>(look.ask)];
	s.Say("SkaAskT", 'g', ask ? title + Fit(look.name, 960 - Wide(title + "\"?", 34), 34) + "\"?" : "");   // a name of 20 wide letters is wider than the box
	const auto colour = [](const std::string& text) { return text.find("Token of Absolution") != std::string::npos ? 'g' : 'w'; };
	for (int i = 0; i < 4; ++i) {
		const std::string text = ask && i < static_cast<int>(look.question.size()) ? look.question[static_cast<std::size_t>(i)] : "";
		const int         line = look.warning.empty() ? i : i + 1;   // a warning takes the first line; five lines stand closer
		if (look.warning.empty()) s.Say(N("SkaAskL", line), colour(text), text);
		else s.Say(N("SkaAskM", line), colour(text), text);
	}
	if (!ask || look.warning.empty()) for (int i = 1; i < 5; ++i) s.Say(N("SkaAskM", i), 'w', "");
	else for (int i = 0; i < 4; ++i) s.Say(N("SkaAskL", i), 'w', "");
	s.Say("SkaAskM0", 'r', ask ? look.warning : "");
	s.Button("SkaYesWear", look.ask == Ask::Wear);
	s.Button("SkaYesSave", look.ask == Ask::Save);
	s.Button("SkaYesDelete", look.ask == Ask::Delete);
	s.Button("SkaNo", ask);
	s.Show("SkaAsk", ask);
}

auto BindingAt(int i, int count) -> Box { return {122 + (1496 - count * BindingSize) / 2 + i * BindingSize, 1183, BindingSize, BindingSize}; }   // = page 5 in mod.js; 16 of them fill the row
auto Bindings(const Choice& look, const View& view) -> std::vector<Binding> {
	std::vector<Binding> out;
	const int  first = view.classId < FirstSkill.size() ? FirstSkill[view.classId] : -100;
	const auto add   = [&](std::int32_t skill, const std::string& key, bool charges) {
		if (skill >= 0) out.push_back({skill, key, charges, !charges && skill >= first && skill < first + 30});
	};
	for (std::size_t k = 0; k < view.keysSaved.size(); ++k) {
		if (look.keyNames[k].empty()) continue;   // nobody can press it
		if (const std::int32_t charges = view.chargesSaved[k]; charges >= 0) add(charges, look.keyNames[k], true);
		else add(view.keysSaved[k].skill, look.keyNames[k], false);
	}
	// the mouse buttons: a mark on the icon of the key that has the same skill; without such a key an icon in front of the others, when there is room for all of those
	std::vector<Binding> front;
	const auto  button = [&](std::int32_t skill, const char* mouse, bool charges = false) {
		if (skill < 0) return;
		if (const auto it = std::find_if(out.begin(), out.end(), [&](const Binding& one) { return one.skill == skill && one.charges == charges && one.mouse[0] == 0; }); it != out.end()) it->mouse = mouse;
		else front.push_back({skill, "", charges, !charges && skill >= first && skill < first + 30, mouse});
	};
	if (view.left == view.right && view.left >= 0) button(view.left, "L R");
	else {
		button(view.left, "L");
		if (view.left < 0) button(view.mouseCharges[0], "L", true);
		button(view.right, "R");
		if (view.right < 0) button(view.mouseCharges[1], "R", true);
	}
	if (static_cast<int>(out.size() + front.size()) <= MostBindings) out.insert(out.begin(), front.begin(), front.end());
	return out;
}

auto SlotAt(const Choice& look, const View& view, const std::string& part) -> const Slot* {
	if (look.page != Page::Gear || !view.there || view.picked != look.picked) return nullptr;
	const auto number = [&](const char* name) {
		const std::string n = name;
		return part.rfind(n, 0) == 0 && part.size() > n.size() && part.size() < n.size() + 4 && part[n.size()] >= '0' && part[n.size()] <= '9' ? std::stoi(part.substr(n.size())) : -1;
	};
	int body = -1;
	if (const int cell = number("SkaCell"); cell >= 1 && cell <= 10) body = BodyOf(cell, look.set);
	if (const int row = number("SkaRow"); row >= 0 && row < static_cast<int>(Order.size())) body = Order[static_cast<std::size_t>(row)];
	if (body < 0) return nullptr;
	const Slot& slot = view.gear[static_cast<std::size_t>(body)];
	return slot.state != Piece::None ? &slot : nullptr;
}

auto ItemSpots(const Choice& look, const View& view, Screen& screen) -> std::vector<ItemSpot> {
	std::vector<ItemSpot> out;
	const auto add = [&](const std::string& part, bool picture) {
		const Slot* slot = SlotAt(look, view, part);
		if (slot == nullptr) return;
		out.push_back({part, screen.At(part), slot->unit, slot->item.name, slot->state == Piece::Missing ? "Not found" : slot->where, picture, true});
	};
	if (look.page == Page::Gear) {
		for (int cell = 1; cell <= 10; ++cell) add(N("SkaCell", cell), true);
		for (int row = 0; row < static_cast<int>(Order.size()); ++row) add(N("SkaRow", row), false);
	} else if (look.page == Page::Inventory && view.picked == look.picked) out = CharmSpots(view, screen, look.pad);
	else if (look.page == Page::Mercenaries) out = MercSpots(look, view, screen);
	for (auto& spot : out) if (spot.place.rfind("Shared ", 0) == 0) spot.place = "Shared stash, page " + spot.place.substr(7);
	return out;
}

auto GameTip(const std::string& text, const std::string& perfect, const std::string& place) -> std::string {
	if (text.empty()) return "";
	std::string out;
	if (!place.empty()) out = "\xEE\x81\xBE" "5" + place + "\n" "\xEE\x81\xBE" "0";   // grey, then white again: a colour holds on until the next code
	out += text;
	while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
	if (!perfect.empty()) out += "\n" + perfect;
	return out;
}

// ---- the text of a piece ------------------------------------------------------------------------------------------------------------------
// The game writes it from the bottom line up; a colour holds on until the next code. A text box has one colour, so every colour has its own row
// of text boxes (mod.js TIP), as in the vault window of the Safeguards Bundle.

namespace {

constexpr const char*        TipColours = "wrnbgdoypt";
constexpr std::array<int, 10> TipPool {44, 12, 44, 44, 16, 16, 12, 6, 4, 4};   // = TIP in mod.js
constexpr int TipPlainRoom = 1100;   // our own sentences: longer ones get more rows. The game's texts keep their lines
constexpr int TipSize = 26, TipHigh = 38, TipPad = 20, TipTop = 20, TipBottom = 1690, TipLeft = 10, TipRight = 1740;

struct Bit { char colour; std::string text; };
using Row = std::vector<Bit>;

auto TipColour(char code) -> char {
	switch (code) {
	case '1': return 'r';
	case '2': case ':': return 'n';             // set
	case '3': return 'b';
	case '4': case '7': return 'g';             // unique, runeword
	case '5': return 'd';
	case '8': case 'J': case 'L': return 'o';   // crafted, runes
	case '9': return 'y';                       // rare
	case ';': return 'p';
	default:  return 'w';
	}
}
auto TipRows(const std::string& tip) -> std::vector<Row> {
	std::vector<Row> out;
	Row              row;
	std::string      text;
	char             colour = 'w';
	const auto       cut = [&] {
		if (!text.empty()) row.push_back({colour, text});
		text.clear();
	};
	for (std::size_t i = 0; i <= tip.size(); ++i) {
		if (i == tip.size() || tip[i] == '\n') {
			cut();
			while (!row.empty()) {   // no spaces at the ends: the line stands in the middle
				auto& last = row.back().text;
				while (!last.empty() && last.back() == ' ') last.pop_back();
				if (!last.empty()) break;
				row.pop_back();
			}
			if (!row.empty() || !out.empty()) out.push_back(row);
			row.clear();
			continue;
		}
		const std::size_t code = tip.compare(i, 3, "\xEE\x81\xBE") == 0 || tip.compare(i, 3, "\xC3\xBF" "c") == 0 ? 3 : 0;
		if (code != 0 && i + code < tip.size()) {
			cut();
			colour = TipColour(tip[i + code]);
			i += code;
		} else if (tip[i] != '\r') text += tip[i];
	}
	while (!out.empty() && out.back().empty()) out.pop_back();
	return out;
}

}  // namespace

auto DrawTip(const Tip& tip, Screen& s) -> Box {
	std::array<int, 10> used {};
	Box                 box;
	const bool          on = !tip.text.empty() || !tip.own.empty();
	if (on) {
		auto rows = TipRows(tip.text);
		const int TipLine = LargeRoom(TipHigh);
		if (!tip.plain) std::reverse(rows.begin(), rows.end());
		else for (std::size_t i = 0; i < rows.size(); ++i) {
			if (rows[i].size() != 1) continue;
			const char colour = rows[i][0].colour;
			const auto parts  = RowsAt(rows[i][0].text, TipPlainRoom, Drawn(TipSize));
			if (parts.size() < 2) continue;
			rows[i][0].text = parts[0];
			for (std::size_t k = 1; k < parts.size(); ++k) rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(++i), Row {{colour, parts[k]}});
		}
		const auto most = static_cast<std::size_t>((TipBottom - TipTop - 2 * TipPad) / TipLine - 1);
		if (rows.size() > most) { rows.resize(most - 1); rows.push_back({{'d', "..."}}); }
		if (!tip.own.empty()) rows.push_back({{'t', tip.own}});
		const auto wide = [](const Row& row) { int sum = 0; for (const auto& bit : row) sum += Wide(bit.text, TipSize); return sum; };
		int width = 300;
		for (const auto& row : rows) width = (std::max)(width, wide(row));
		width += 2 * TipPad;
		const int height = static_cast<int>(rows.size()) * TipLine + 2 * TipPad;
		// beside the piece, else under or over it: never on it
		const Box& at = tip.at;
		int        x = at.x + at.width + 6, y = std::clamp(at.y + (at.height - height) / 2, TipTop, (std::max)(TipTop, TipBottom - height));
		if (x + width > TipRight) x = at.x - 6 - width;
		if (x < TipLeft || tip.under) {
			x = std::clamp(at.x + (at.width - width) / 2, TipLeft, (std::max)(TipLeft, TipRight - width));
			y = at.y + at.height + 6;
			if (y + height > TipBottom) y = (std::max)(TipTop, at.y - 6 - height);
		}
		box = {x, y, width, height};
		s.Place("SkaTipBg", x, y, width, height);
		int down = y + TipPad;
		for (const auto& row : rows) {
			int left = x + (width - wide(row)) / 2;
			for (const auto& bit : row) {
				const auto c = static_cast<std::size_t>(std::string_view(TipColours).find(bit.colour));
				if (used[c] >= TipPool[c]) continue;
				const std::string part = std::string("SkaTip") + bit.colour + std::to_string(used[c]++);
				const int         w    = Wide(bit.text, TipSize);
				if (row.size() == 1) s.Place(part, x, down, width, TipLine);   // the text box puts it in the middle itself
				else s.Place(part, left, down, w, TipLine);
				s.Say(part, 0, bit.text);
				left += w;
			}
			down += TipLine;
		}
	} else s.Show("SkaTipBg", false);
	for (std::size_t c = 0; c < used.size(); ++c) for (int i = used[c]; i < TipPool[c]; ++i) s.Say(std::string("SkaTip") + TipColours[c] + std::to_string(i), 0, "");
	return box;
}

}  // namespace Armory
