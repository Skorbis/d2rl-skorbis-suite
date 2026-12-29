// Skorbis QoL Bundle - the page Inventory of the Armory window and all it says about charms (see armory_view.h). All places are in mod.js armoryWindow().
// No SDK in here.

#include "armory_charms.h"
#include "armory_view.h"

#include <algorithm>

namespace Armory {

namespace {

constexpr int Pictures = 180, Blues = 180, Greys = 120, Reds = 60, Plains = 40, Lines = 16;   // = CHARMS in mod.js
constexpr int Cell = 74;

auto N(const char* part, int i) -> std::string { return part + std::to_string(i); }
auto Sentence(std::string text) -> std::string { return text.empty() ? text : text + "."; }

// Where the cells of a box are in the window: at most 74 units each, and the box stays inside its place.
struct Raster { int x = 0, y = 0, cell = 0; };
auto RasterOf(const CharmsView& c, int box, Screen& s) -> Raster {
	const auto b = static_cast<std::size_t>(box);
	const Box  at = s.At(N("SkaGrid", box));
	if (c.width[b] <= 0 || c.height[b] <= 0) return {at.x, at.y, 0};
	return {at.x, at.y, (std::min)({Cell, at.width / c.width[b], at.height / c.height[b]})};
}

}  // namespace

auto MakeCharmsView(const State& now, const Build* build, const Plan* plan) -> CharmsView {
	CharmsView view;
	view.pageNote = now.pageNote;
	BoxesNow(now, view.width, view.height);
	if (build == nullptr || !build->charms.known) return view;
	const SavedCharms& c = build->charms;
	view.known  = true;
	view.ignore = c.ignore;
	for (std::size_t b = 0; b < 2; ++b) {
		view.alone[b] = c.width[b] == 0 || (b == 0 ? c.ignore : !now.pageThere);
		if (c.width[b] > 0) { view.width[b] = c.width[b]; view.height[b] = c.height[b]; }
	}
	for (std::size_t i = 0; i < c.list.size(); ++i) {
		CharmCell cell {static_cast<int>(c.list[i].bag), c.list[i].x, c.list[i].y, CharmIs::Left, false, {}};
		cell.slot.item  = c.list[i].item;
		cell.slot.state = Piece::Stays;
		cell.slot.where = "Left alone";
		++view.count[static_cast<std::size_t>(cell.box)];
		if (plan != nullptr && i < plan->charms.found.size()) {
			const auto [index, is] = plan->charms.found[i];
			cell.is = is;
			if (index >= 0) {
				const Item& item = now.items[static_cast<std::size_t>(index)];
				cell.slot.unit  = item.id;
				cell.slot.where = PlaceName(item.spot) + (is == CharmIs::NoRoom ? ", no room for it" : is == CharmIs::Twin ? ", you already carry one" : is == CharmIs::Left ? ", left alone" : "");
			}
			if (is == CharmIs::Comes) cell.slot.state = Piece::Comes;
			if (is == CharmIs::Missing) { cell.slot.state = Piece::Missing; cell.slot.where = "Not found"; }
		}
		view.cells.push_back(std::move(cell));
	}
	for (const auto& other : c.others) {
		CharmCell cell {0, other.x, other.y, CharmIs::Left, true, {}};
		cell.slot.item = other.item;
		view.cells.push_back(std::move(cell));
	}
	if (plan == nullptr) return view;
	view.comes = plan->charms.comes; view.shifts = plan->charms.shifts; view.missing = plan->charms.missing; view.noRoom = plan->charms.noRoom; view.twins = plan->charms.twins;
	view.out   = static_cast<int>(plan->charms.out.size());
	const auto shown = CharmsShown(c, plan->charms);
	for (std::size_t i = 0; i < shown.size(); ++i) {
		auto& cell = view.cells[i];
		if (cell.is != CharmIs::Twin || shown[i] == CharmIs::Twin) continue;
		cell.is         = shown[i];
		cell.slot.where = PlaceName(now.items[static_cast<std::size_t>(plan->charms.found[i].index)].spot);
		--view.twins;
	}
	return view;
}

// "3 come back, 2 go to the stash", "" = nothing moves
auto CharmsMove(const CharmsView& c, bool word) -> std::string {
	const auto say = [&](int n, const char* one, const char* many, bool first) { return (word && first ? Charms(n) : std::to_string(n)) + (n == 1 ? one : many); };
	if (c.comes > 0) {
		const std::string out  = c.out > 0 ? ", " + say(c.out, " goes to the stash", " go to the stash", false) : "";
		const std::string move = c.shifts > 0 ? ", " + say(c.shifts, " changes its place", " change places", false) : "";
		const std::string text = say(c.comes, " comes back", " come back", true) + out;
		if (word ? !c.Warns() && Wide(text + move, 20) <= 1050 : WideAt(text + move, 20) <= 482) return text + move;   // = SkaChmB in mod.js, which keeps its size; the note has two lines for it and the warning
		if (word) return text;
		return WideAt(text, 20) <= 482 ? text : say(c.comes, " comes", " come", true) + out;
	}
	if (c.out > 0) return say(c.out, " goes to the stash", " go to the stash", true);
	if (c.shifts > 0) return say(c.shifts, " goes to its saved place", " go to their saved places", true);
	return "";
}
auto CharmsWarn(const CharmsView& c) -> std::string {
	const int all = c.missing + c.noRoom + c.twins;
	if (all > (std::max)({c.missing, c.noRoom, c.twins})) return Charms(all) + " do not come back";   // for more than one reason: Equip has them all when you point at it
	if (c.missing > 0) return Charms(c.missing) + (c.missing == 1 ? " was not found" : " were not found");
	if (c.noRoom > 0) return Charms(c.noRoom) + (c.noRoom == 1 ? " has no room" : " have no room");
	if (c.twins > 0) return Charms(c.twins) + (c.twins == 1 ? " is already carried" : " are already carried");
	return "";
}

auto WarningText(int pieces, const CharmsView& c) -> std::string {
	if (pieces == 0) return Sentence(CharmsWarn(c));
	const std::string gear = std::to_string(pieces) + (pieces == 1 ? " piece" : " pieces");
	if (!c.Warns()) return gear + (pieces == 1 ? " is missing. Its place stays empty." : " are missing. Their places stay empty.");
	if (c.noRoom + c.twins == 0) return gear + " and " + Charms(c.missing) + " are missing.";
	return gear + " and " + Charms(c.missing + c.noRoom + c.twins) + " can not go on.";
}

// ---- the page --------------------------------------------------------------------------------------------------------------------------------

void DrawCharmPage(const View& view, bool there, Screen& s) {
	const CharmsView& c = view.charms;
	int pictures = 0, blues = 0, greys = 0, reds = 0, plains = 0;
	for (int box = 0; box < 2; ++box) {
		const auto   b    = static_cast<std::size_t>(box);
		const Raster r    = RasterOf(c, box, s);
		const bool   on   = r.cell > 0;
		const int    wide = c.width[b] * r.cell, high = c.height[b] * r.cell;
		if (on) {
			s.Place(N("SkaGrE", box), r.x - 3, r.y - 3, wide + 5, high + 5);
			s.Place(N("SkaGrF", box), r.x, r.y, wide - 1, high - 1);
		} else for (const char* part : {"SkaGrE", "SkaGrF"}) s.Show(N(part, box), false);
		for (int i = 0; i < Lines - 1; ++i) {
			if (on && i + 1 < c.width[b]) s.Place(N("SkaGrV", box * Lines + i), r.x + (i + 1) * r.cell - 1, r.y, 3, high - 1); else s.Show(N("SkaGrV", box * Lines + i), false);
			if (on && i + 1 < c.height[b]) s.Place(N("SkaGrH", box * Lines + i), r.x, r.y + (i + 1) * r.cell - 1, wide - 1, 3); else s.Show(N("SkaGrH", box * Lines + i), false);
		}
		const bool alone = there && c.known && c.alone[b];
		s.Say(N("SkaGrT", box), alone ? 'd' : 'g', !on ? "" : box == 0 ? "Inventory" : "Charm Inventory");
		s.Say(N("SkaGrN", box), 'd', !on || !there || !c.known ? "" : alone ? "Left alone" : Charms(c.count[b]));
	}
	if (there) for (const auto& cell : c.cells) {
		const Raster r = RasterOf(c, cell.box, s);
		const Box    at {r.x + cell.x * r.cell, r.y + cell.y * r.cell, cell.slot.item.width * r.cell, cell.slot.item.height * r.cell};
		const auto   over = [&](const char* pool, int& used, int most) { if (used < most) s.Place(N(pool, used++), at.x + 2, at.y + 2, at.width - 3, at.height - 3); };
		const bool   lost = cell.slot.state == Piece::Missing;
		if (cell.slot.state == Piece::Comes) over("SkaGrB", blues, Blues);
		if (const auto file = PictureFile(cell.slot.item); !file.empty() && pictures < Pictures) s.Image(N("SkaGrP", pictures++), file, at.x, at.y, at.width, at.height);
		else over("SkaGrO", plains, Plains);   // no picture for it in this bundle: a plain block
		if (lost) over("SkaGrR", reds, Reds);
		else if (cell.other || cell.is == CharmIs::Left || cell.is == CharmIs::NoRoom || cell.is == CharmIs::Twin) over("SkaGrD", greys, Greys);
	}
	s.Rest("SkaGrB", blues, Blues);
	s.Rest("SkaGrP", pictures, Pictures);
	s.Rest("SkaGrO", plains, Plains);
	s.Rest("SkaGrR", reds, Reds);
	s.Rest("SkaGrD", greys, Greys);
	// the box with the check box stands under the left grid
	const Raster left = RasterOf(c, 0, s);
	const Box    home = s.At("SkaIgn");
	s.Place("SkaIgn", home.x, left.y + c.height[0] * left.cell + 23, home.width, home.height);
	s.Show("SkaIgnOn", there && c.ignore);
	s.Say("SkaIgnT", there && c.known ? 'w' : 'd', "Ignore character inventory");
}

auto IgnoreArea(const View& view, Screen& s) -> Box {
	const CharmsView& c = view.charms;
	if (!view.there || !c.known) return {};
	const Raster left = RasterOf(c, 0, s);
	const Box    home = s.At("SkaIgn");
	return {home.x + 21, left.y + c.height[0] * left.cell + 23 + 15, 600, 72};
}
auto CharmBox(const CharmsView& c, int box, int x, int y, int width, int height, Screen& s) -> Box {
	const Raster r = RasterOf(c, box, s);
	return r.cell > 0 ? Box {r.x + x * r.cell, r.y + y * r.cell, width * r.cell, height * r.cell} : Box {};
}
auto CharmSpots(const View& view, Screen& s, bool all) -> std::vector<ItemSpot> {
	std::vector<ItemSpot> out;
	const CharmsView& c = view.charms;
	if (!view.there || !c.known) return out;
	for (const auto& cell : c.cells) {
		const Box at = CharmBox(c, cell.box, cell.x, cell.y, cell.slot.item.width, cell.slot.item.height, s);
		if (cell.other || at.width == 0 || (!all && out.size() == static_cast<std::size_t>(Pictures))) continue;   // so many hover parts there are
		out.push_back({N("SkaChm", static_cast<int>(out.size())), at,
			cell.slot.unit, cell.slot.item.name.empty() ? "A charm" : cell.slot.item.name, cell.slot.where, true, false});
	}
	return out;
}

auto CharmNote(const View& view, char& colour) -> std::string {
	const CharmsView& c = view.charms;
	colour = 'w';
	if (!view.there) return "";
	if (!c.known) return "Saved without charms. Save it again to keep them.";
	const auto warn = CharmsWarn(c), move = CharmsMove(c, true);
	if (!warn.empty()) { colour = 'r'; return warn + (move.empty() ? "." : ". " + move + "."); }
	if (!move.empty()) return Sentence(move);
	if (!c.pageNote.empty()) return c.pageNote;
	return c.count[0] + c.count[1] == 0 ? "This build has no charms." : "Your charms stay as they are.";
}

}  // namespace Armory
