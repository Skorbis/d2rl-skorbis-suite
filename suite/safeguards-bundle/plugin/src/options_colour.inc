// Options > Extensions: the colour window (part of options_tab.cpp). A click on a colour box opens it in the middle of the page; nothing is changed
// before OK. While it is open every press and key is ours. The window itself: shared/plugin/colour_window.h, its widgets: mod.js "Cp...".
//   mouse        press, drag, wheel over a slider = one step
//   keys         numbers in the field, Tab = next field, Return = OK, Escape = Cancel
//   controller   the page's pointer; X = OK, Y or B = Cancel

namespace {

constexpr int PickX = 560, PickY = 420;   // on the page
SkColour::Window Pick;
WH PickDim = None;
std::atomic_bool PickOpen {false};

void Refresh(const D2RL::PluginContext* c);

void PickLookup(const D2RL::PluginContext* c) {
	Pick.Lookup(c, widgets, [&](const char* name) { return Find(c, name); });
	PickDim = Find(c, "CpDim");
}
// from Refresh
void PickPlace(const D2RL::PluginContext* c) {
	const bool open = Settings && PopupRow >= 0 && PopupRow < static_cast<int>(Shown.size()) && Pick.There();
	if (!open) PopupRow = -1;
	PickOpen.store(open);
	if (open || Pick.shown) { Move(c, PickDim, open ? -40 : -6040, -20, static_cast<int>(PageW) + 80, 1330); Vis(c, PickDim, open); }
	Pick.Place(open, PickX, PickY);
	if (!open) return;
	const Item& it = Shown[static_cast<std::size_t>(PopupRow)];
	Text(c, Pick.w[SkColour::Title], std::string(SectionName(it.sect)) + ": " + it.label);
}
void PickStart(const D2RL::PluginContext* c, int row) {
	PopupRow = row;
	const Item& it = Shown[static_cast<std::size_t>(row)];
	Pick.Start(SkModel::RgbOr(Cur(it), it.def));
	Footer = Pick.There() ? "" : "The colour window is missing: update the data mod in D2RMM + Install.";
	Refresh(c);
}
void PickEnd(const D2RL::PluginContext* c, bool take) {
	if (PopupRow < 0) return;
	if (take && PopupRow < static_cast<int>(Shown.size()) && !(Pick.now == Pick.old)) SetItem(Shown[static_cast<std::size_t>(PopupRow)], SkModel::RgbText(Pick.now));
	PopupRow = -1;
	Refresh(c);
}
void PickPress(const D2RL::PluginContext* c, float px, float py) {
	if (px < 0 || !InR(px, py, PickX, PickY, SkColour::Width, SkColour::Height)) return;   // beside the window: nothing happens, so nothing is lost
	const int button = Pick.Press(px - PickX, py - PickY);
	if (button == 0) { (void)SkModel::Rgb(Shown[static_cast<std::size_t>(PopupRow)].def, Pick.now); Pick.Paint(); }
	else if (button > 0) PickEnd(c, button == 2);
}

}  // namespace
