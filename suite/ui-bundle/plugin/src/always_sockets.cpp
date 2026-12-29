// Skorbis UI Bundle - module "Always Show Sockets" ([sockets] enabled).
//
// The sockets of an item stay visible without hovering: empty ones as rings, filled ones with their gem, rune or jewel. The game
// draws them itself (under tooltips and window art), in every window that draws its items with the game's item widgets.
//
// Based on PyreFly's Always Show Sockets 1.4.0+rev.0 (github.com/Pyre-Flies/D2R-Mods, plugins/always-show-sockets), used and
// changed with PyreFly's written permission for this bundle (licenses/NOTICE-PyreFly-AlwaysShowSockets.txt). From that plugin:
//   - the way: the game's socket drawing (0x2A73C0) after every item picture (0x2A72D0), the second drawing on hover left out
//   - the game addresses and most of the byte checks, the sprite bounds at +0xBC, the opacity at +0x10 of the draw settings
//   - the look: ring + dark centre as two own sprites (size, first colour, line width), 65 % picture size, +15 points for the ring,
//     80 % ring, 40 % centre, 1 pixel lift, and the maths that keeps picture and ring on one centre
// OURS: three whole-function wraps of the SDK (MutationService) instead of four inline hooks with assembler, one place for
// ring and picture (0x858510 draws both), settings, status, standing down beside PyreFly's plugin.
//
// Needs D2RLoader 1.4.2+ (function wraps). A byte that differs = nothing installed, the game's own sockets on hover stay.
// Off in the settings = the game's own drawing, untouched. HD graphics only. Console "sksock".

#include "bundle.h"
#include "settings_model.h"

#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/mutations.h>
#include <D2RLPlugin/resources.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <Windows.h>

namespace {

const char* const Sect = "sockets";

const D2RL::PluginContext*   Ctx = nullptr;
const D2RL::MutationService* Mut = nullptr;
const D2RL::ResourceService* Res = nullptr;
D2RL::Mutations::TransactionHandle Transaction = D2RL::Mutations::InvalidTransactionHandle;
std::array<D2RL::Resources::RegistrationHandle, 4> Sprites {};
bool        SpritesOffered = false;
std::string Status = "not started";

// ---- the game (D2R 3.4.95032) ------------------------------------------------------------------------------------------
constexpr std::uint64_t ItemIconRva   = 0x2A72D0;   // (item widget, item): the item's picture
constexpr std::uint64_t SocketsRva    = 0x2A73C0;   // (item widget, item): rings + pictures; stock: only on hover
constexpr std::uint64_t DrawSpriteRva = 0x858510;   // (sprite, point, settings, scale)
constexpr std::uint64_t LoadSpriteRva = 0x858990;   // (sprite out, path below ui\, false)
constexpr std::uint64_t IsHdRva       = 0x846210;
constexpr std::uintptr_t RingSprite   = 0x5A8;      // item widget: the game's own socket ring

struct Witness { std::uint64_t rva; const char* name; std::vector<std::uint8_t> bytes; };
auto Witnesses() -> std::vector<Witness> {
	return {
		{0x2A739B, "picture drawn last", {0xE8, 0xE0, 0x47, 0xEB, 0xFF, 0x0F, 0x28, 0x74, 0x24, 0x50, 0x48, 0x8B, 0x5C, 0x24, 0x60, 0x48, 0x83, 0xC4, 0x68}},
		{0x2A75F2, "ring opacity", {0xC7, 0x44, 0x24, 0x70, 0x00, 0x00, 0x80, 0x3E}},
		{0x2A76C4, "ring sprite", {0x48, 0x8D, 0x8B, 0xA8, 0x05, 0x00, 0x00}},
		{0x2A76EA, "ring draw", {0xE8, 0x21, 0x0E, 0x5B, 0x00, 0x4D, 0x85, 0xED, 0x0F, 0x84, 0x84, 0x00, 0x00, 0x00}},
		{0x0C71CD, "picture opacity", {0x80, 0x7F, 0x04, 0x00, 0xF3, 0x0F, 0x11, 0x44, 0x24, 0x70, 0x74, 0x0A, 0xF3, 0x0F, 0x10, 0x07, 0xF3, 0x0F, 0x11, 0x44, 0x24, 0x70}},
		{0x0C71E3, "picture draw", {0x0F, 0x28, 0xDE, 0x4C, 0x8D, 0x44, 0x24, 0x60, 0x48, 0x8D, 0x54, 0x24, 0x28, 0x49, 0x8B, 0xCF}},
		{0x79DAF1, "sprite width", {0x41, 0x8B, 0x86, 0xD0, 0x00, 0x00, 0x00}},
		{0x79E062, "opacity reader", {0xF3, 0x44, 0x0F, 0x10, 0x66, 0x10}},
		{IsHdRva, "HD switch", {0x48, 0x8B, 0x05, 0x59, 0x9F, 0xBF, 0x02, 0x48, 0x85, 0xC0, 0x74, 0x08, 0x0F, 0xB6, 0x80, 0xB9, 0x00, 0x00, 0x00}},
	};
}

struct Point  { std::int32_t x, y; };
struct Sprite { std::uintptr_t hd = 0, classic = 0; };
struct Bounds { std::int32_t w, h, pivotX, pivotY; };
using ItemFn = void(__fastcall*)(void* widget, void* item);
using DrawFn = void(__fastcall*)(Sprite* sprite, Point* at, float* settings, float scale);
using LoadFn = void(__fastcall*)(Sprite* out, const char* path, bool);
using IsHdFn = bool(__fastcall*)();
ItemFn NextIcon    = nullptr;
ItemFn NextSockets = nullptr;
DrawFn NextDraw    = nullptr;
LoadFn LoadSprite  = nullptr;
IsHdFn IsHd        = nullptr;

// ---- settings -----------------------------------------------------------------------------------------------------------
constexpr float RingAlpha = 0.80f, CentreAlpha = 0.40f;
constexpr int   RingMargin = 15, LiftPixels = 1;

const char* const RingDefault = "164,147,110";
std::atomic<std::uint32_t> RingRgb {0};   // the wanted colour of the ring, 0xRRGGBB
std::atomic<bool>          On {false};
std::atomic<int>           Size {65}, Opacity {80};
std::atomic<std::uint32_t> CfgGen {0xFFFFFFFF};
std::atomic<bool>          Installed {false};

// his own plugin in the same game: ours stays off, or every item would get its sockets twice
auto HisPluginLoaded() noexcept -> bool { return GetModuleHandleW(L"Always Show Sockets.dll") != nullptr; }

void ReadSettings() {
	const auto gen = SkorbisCfgGeneration();
	if (CfgGen.load() == gen) return;
	CfgGen.store(gen);
	Size.store(std::clamp(static_cast<int>(std::lround(SkorbisCfgFloat(Sect, "size_percent", 65.0f))), 10, 100));
	Opacity.store(std::clamp(static_cast<int>(std::lround(SkorbisCfgFloat(Sect, "opacity_percent", 80.0f))), 10, 100));
	const SkModel::Colour ring = SkModel::RgbOr(SkorbisCfg(Sect, "ring_color", RingDefault), RingDefault);
	RingRgb.store(static_cast<std::uint32_t>(ring.r << 16 | ring.g << 8 | ring.b));
	On.store(SkorbisCfgBool(Sect, "enabled", true) && SkorbisBundleOn() && !HisPluginLoaded());
}
void ApplySettings() noexcept { ReadSettings(); }

// ---- drawing ------------------------------------------------------------------------------------------------------------
std::atomic<std::uint32_t> CountItems {0}, CountRings {0}, CountPictures {0}, CountNative {0};

// one item's sockets are being drawn on this thread
struct Pass { void* widget = nullptr; bool centred = false; double x = 0, y = 0; };
thread_local Pass* Now = nullptr;
thread_local void* LastWidget = nullptr;
thread_local void* LastItem   = nullptr;
thread_local Sprite OurRing {}, OurCentre {};
thread_local bool   OurTried = false;

auto ReadBounds(const Sprite* sprite, Bounds& b) noexcept -> bool {
	std::int32_t f[6] {};
	__try {
		if (sprite->hd < 0x10000) return false;
		std::memcpy(f, reinterpret_cast<const void*>(sprite->hd + 0xBC), sizeof(f));
	} __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
	b = {f[5], f[1], f[2], f[3]};
	return b.w > 0 && b.w <= 8192 && b.h > 0 && b.h <= 8192 && std::abs(b.pivotX) <= 16384 && std::abs(b.pivotY) <= 16384;
}
auto GoodScale(float s) noexcept -> bool { return std::isfinite(s) && s > 0.0f && s <= 16.0f; }
void CentreOf(const Point& at, float scale, const Bounds& b, double& x, double& y) noexcept {
	x = at.x + (b.w * 0.5 - b.pivotX) * scale;
	y = at.y + (b.h * 0.5 - b.pivotY) * scale;
}
auto AtCentre(double x, double y, float scale, const Bounds& b) noexcept -> Point {
	return {static_cast<std::int32_t>(std::lround(x - (b.w * 0.5 - b.pivotX) * scale)),
		static_cast<std::int32_t>(std::lround(y - (b.h * 0.5 - b.pivotY) * scale))};
}
// Our two sprites: loaded with the first socket of a game, given back when the game is left. Kept until the game closes, they made it
// complain at the exit about a sprite pool that is not empty. The game's load function first gives back what the place holds; with an
// empty path it stops there (0x8589D1: cmp byte [path], 0).
std::atomic<bool> InGame {false};
void __cdecl GiveSpritesBack(const D2RL::PluginContext*, void*) noexcept {   // UI thread = the thread that draws items
	if (InGame.load() || LoadSprite == nullptr) return;
	if (OurRing.hd != 0 || OurRing.classic != 0) LoadSprite(&OurRing, "", false);
	if (OurCentre.hd != 0 || OurCentre.classic != 0) LoadSprite(&OurCentre, "", false);
	OurTried = false;
}
void __cdecl OnGame(const D2RL::PluginContext* context, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	if (event == nullptr) return;
	InGame.store(event->kind != D2RL::Lifecycle::GameplayEventKind::GameLeft);
	if (!InGame.load() && threads != nullptr) (void)threads->runOnUiThread(context, GiveSpritesBack, nullptr);
}
// the window is closed in the middle of a game: no GameLeft comes, but the host saves and says that the player leaves
void __cdecl OnPlayerLeaves(const D2RL::PluginContext* context, const D2RL::Lifecycle::HostPlayerEvent* event, void*) noexcept {
	if (event == nullptr || (event->flags & D2RL::Lifecycle::HostPlayerLocal) == 0) return;
	InGame.store(false);
	if (threads != nullptr) (void)threads->runOnUiThread(context, GiveSpritesBack, nullptr);
}
// another colour: a new pair of ring files under a new name (the game may keep a file it knows by its name), then the old pair goes
std::uint32_t PaintedRgb = 0;
std::string   RingPath;          // below ui\, without .sprite
bool          PaintQueued = false;
auto OfferRing(std::uint32_t rgb) -> bool;
void __cdecl PaintRing(const D2RL::PluginContext*, void*) noexcept {   // UI thread = the thread that draws items
	PaintQueued = false;
	const std::uint32_t rgb = RingRgb.load();
	if (rgb == PaintedRgb || !SpritesOffered) return;
	if (!OfferRing(rgb)) { PaintedRgb = rgb; return; }   // the ring keeps its colour until the next start
	if (LoadSprite != nullptr && (OurRing.hd != 0 || OurRing.classic != 0)) LoadSprite(&OurRing, "", false);
	OurTried = false;
}
auto OurSprites(Bounds& b) noexcept -> bool {
	if (RingRgb.load() != PaintedRgb && !PaintQueued && threads != nullptr) {
		PaintQueued = true;
		if (threads->runOnUiThread(Ctx, PaintRing, nullptr) != D2RL::Threads::Result::Success) PaintQueued = false;
	}
	if (!OurTried && InGame.load() && SpritesOffered && LoadSprite != nullptr) {
		OurTried = true;
		if (OurRing.hd == 0) LoadSprite(&OurRing, RingPath.c_str(), false);
		if (OurCentre.hd == 0) LoadSprite(&OurCentre, "d2rloader/skorbis-ui-bundle/socket-centre", false);
	}
	return OurRing.hd != 0 && OurCentre.hd != 0 && ReadBounds(&OurRing, b);
}

void __fastcall DrawHook(Sprite* sprite, Point* at, float* settings, float scale) noexcept {
	Pass* const p = Now;
	if (p == nullptr || sprite == nullptr || at == nullptr || settings == nullptr || !GoodScale(scale) || !IsHd()) { NextDraw(sprite, at, settings, scale); return; }
	Bounds b {};
	if (!ReadBounds(sprite, b)) { ++CountNative; NextDraw(sprite, at, settings, scale); return; }
	const int   size  = Size.load();
	float&      alpha = settings[4];   // +0x10
	const float stock = alpha;
	if (reinterpret_cast<std::uintptr_t>(sprite) == reinterpret_cast<std::uintptr_t>(p->widget) + RingSprite) {
		CentreOf(*at, scale, b, p->x, p->y);
		p->centred = true;
		const float ring = scale * static_cast<float>(size + RingMargin) / 100.0f;
		Bounds o {};
		if (OurSprites(o)) {
			const float fit = ring * static_cast<float>(b.w) / static_cast<float>(o.w);
			if (GoodScale(fit)) {
				Point q = AtCentre(p->x, p->y, fit, o);
				alpha = CentreAlpha;
				NextDraw(&OurCentre, &q, settings, fit);
				q = AtCentre(p->x, p->y, fit, o);
				alpha = RingAlpha;
				NextDraw(&OurRing, &q, settings, fit);
				alpha = stock;
				++CountRings;
				return;
			}
		}
		Point q = AtCentre(p->x, p->y, ring, b);   // our sprites are missing: the game's ring in our size
		NextDraw(sprite, &q, settings, ring);
		++CountNative;
		return;
	}
	// the gem, rune or jewel in the ring drawn just before
	double x = 0, y = 0;
	CentreOf(*at, scale, b, x, y);
	if (p->centred) { x = p->x; y = p->y; }
	p->centred = false;
	const float picture = scale * static_cast<float>(size) / 100.0f;
	Point q = AtCentre(x, y - LiftPixels, picture, b);
	if (std::isfinite(stock) && stock >= 0.0f && stock <= 1.0f) alpha = stock * static_cast<float>(Opacity.load()) / 100.0f;
	NextDraw(sprite, &q, settings, picture);
	alpha = stock;
	++CountPictures;
}

void DrawSockets(void* widget, void* item) noexcept {
	Pass pass;
	pass.widget = widget;
	Pass* const before = Now;
	Now = &pass;
	NextSockets(widget, item);
	Now = before;
}

void __fastcall IconHook(void* widget, void* item) noexcept {
	NextIcon(widget, item);
	LastWidget = LastItem = nullptr;
	if (widget == nullptr || item == nullptr) return;
	ReadSettings();
	if (!On.load()) return;
	DrawSockets(widget, item);
	LastWidget = widget;
	LastItem = item;
	++CountItems;
}

void __fastcall SocketsHook(void* widget, void* item) noexcept {
	if (!On.load()) { NextSockets(widget, item); return; }
	// hovered item: the game draws picture, then sockets - ours are already there
	const bool done = widget == LastWidget && item == LastItem;
	LastWidget = LastItem = nullptr;
	if (!done) DrawSockets(widget, item);
}

// ---- our ring and centre as game sprites (SpA1, RGBA) ---------------------------------------------------------------------
auto MakeSprite(unsigned side, bool ring, std::uint32_t rgb = 0) -> std::vector<std::uint8_t> {
	std::vector<std::uint8_t> out(40 + static_cast<std::size_t>(side) * side * 4);
	const auto put = [&](std::size_t at, unsigned value, int count) { for (int i = 0; i < count; ++i) out[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(value >> (8 * i)); };
	std::memcpy(out.data(), "SpA1", 4);
	put(4, 31, 2); put(6, side, 2); put(8, side, 4); put(12, side, 4); put(20, 1, 4);
	const double radius = side * 0.44, half = side * 0.018, mid = side * 0.5;
	for (unsigned y = 0; y < side; ++y) for (unsigned x = 0; x < side; ++x) {
		const double d = std::hypot(x + 0.5 - mid, y + 0.5 - mid);
		const double a = std::clamp(ring ? half + 0.5 - std::abs(d - radius) : radius - half + 0.5 - d, 0.0, 1.0);
		std::uint8_t* px = &out[40 + (static_cast<std::size_t>(y) * side + x) * 4];
		px[0] = static_cast<std::uint8_t>(rgb >> 16); px[1] = static_cast<std::uint8_t>(rgb >> 8); px[2] = static_cast<std::uint8_t>(rgb);
		px[3] = static_cast<std::uint8_t>(std::lround(a * 255));
	}
	return out;
}
auto Offer(const std::string& path, unsigned side, bool ring, std::uint32_t rgb, D2RL::Resources::RegistrationHandle& handle) -> bool {
	const auto bytes = MakeSprite(side, ring, rgb);
	const D2RL::Resources::ResourceRegistration reg {
		.structSize = D2RL::Resources::ResourceRegistrationSize, .flags = 0, .path = path.c_str(), .bytes = bytes.data(), .byteCount = bytes.size()};
	return Res->registerResource(Ctx, &reg, &handle) == D2RL::Resources::Result::Success;
}
auto OfferRing(std::uint32_t rgb) -> bool {
	static int count = 0;
	const std::string path = "d2rloader/skorbis-ui-bundle/socket-ring" + (count == 0 ? std::string() : "-" + std::to_string(count));
	++count;
	D2RL::Resources::RegistrationHandle big = 0, half = 0;
	if (!Offer("data/hd/global/ui/" + path + ".sprite", 128, true, rgb, big)) return false;
	if (!Offer("data/hd/global/ui/" + path + ".lowend.sprite", 64, true, rgb, half)) { (void)Res->unregisterResource(Ctx, big); return false; }
	for (std::size_t i = 0; i < 2; ++i) if (Sprites[i] != 0) (void)Res->unregisterResource(Ctx, Sprites[i]);
	Sprites[0] = big; Sprites[1] = half;
	RingPath = path;
	PaintedRgb = rgb;
	return true;
}
auto OfferSprites(const D2RL::PluginContext* context) -> bool {
	if (context->QueryService(&Res) != D2RL::ServiceQueryResult::Success || !D2RL::HasResourceServiceField(Res, D2RL::ResourceServiceRequiredSize)) { Res = nullptr; return false; }
	return OfferRing(RingRgb.load()) && Offer("data/hd/global/ui/d2rloader/skorbis-ui-bundle/socket-centre.sprite", 128, false, 0, Sprites[2])
		&& Offer("data/hd/global/ui/d2rloader/skorbis-ui-bundle/socket-centre.lowend.sprite", 64, false, 0, Sprites[3]);
}

// ---- install --------------------------------------------------------------------------------------------------------------
auto Install(const D2RL::PluginContext* context) -> bool {
	using namespace D2RL::Mutations;
	if (context->QueryService(&Mut) != D2RL::ServiceQueryResult::Success || !D2RL::HasMutationServiceField(Mut, D2RL::MutationServiceRevertTransactionFieldEnd)) {
		Status = "off: needs D2RLoader 1.4.2 or newer";
		return false;
	}
	for (const auto& w : Witnesses()) {
		if (w.rva == IsHdRva ? SkCall::May(context, w.rva, w.bytes.data(), w.bytes.size())   // the only one that is called
			: context->CheckExpectedBytes(w.rva, w.bytes.data(), static_cast<std::uint32_t>(w.bytes.size()))) continue;
		char line[120];
		std::snprintf(line, sizeof(line), "off: the game code at 0x%llX (%s) is different", static_cast<unsigned long long>(w.rva), w.name);
		Status = line;
		return false;
	}
	IsHd = reinterpret_cast<IsHdFn>(context->exeBase + IsHdRva);
	static const std::uint8_t LoadBody[] = {0xE8, 0x51, 0x59, 0xF4, 0xFF, 0x48, 0x8B, 0x4B, 0x08, 0xE8, 0x38, 0x48, 0xF4, 0xFF, 0x33, 0xC0, 0x48, 0x89, 0x03, 0x48, 0x89, 0x43, 0x08};
	if (context->CheckExpectedBytes(0x8589BA, LoadBody, sizeof(LoadBody))) LoadSprite = reinterpret_cast<LoadFn>(context->exeBase + LoadSpriteRva);

	if (Mut->beginTransaction(context, &Transaction) != Result::Success) { Status = "off: no transaction"; return false; }
	struct { std::uint64_t rva; void* hook; OperationHandle op; } wraps[3] = {
		{DrawSpriteRva, reinterpret_cast<void*>(DrawHook), 0}, {SocketsRva, reinterpret_cast<void*>(SocketsHook), 0}, {ItemIconRva, reinterpret_cast<void*>(IconHook), 0}};
	Result r = Result::Success;
	for (auto& w : wraps) {
		const FunctionWrapRequest req {.structSize = FunctionWrapRequestSize, .flags = 0, .priority = 0, .reserved = 0, .functionRva = w.rva, .expectedRevision = 0, .reserved2 = 0, .wrapper = w.hook};
		r = Mut->stageFunctionWrap(context, Transaction, &req, &w.op);
		if (r != Result::Success) break;
	}
	CommitResult done {};
	done.structSize = CommitResultSize;
	if (r == Result::Success) r = Mut->commit(context, Transaction, &done);
	if (r != Result::Success) {
		char line[200];
		std::snprintf(line, sizeof(line), "off: wrap refused (result %u, reason %u, function 0x%llX, plugin '%.40s')", static_cast<unsigned>(r),
			static_cast<unsigned>(done.failureReason), static_cast<unsigned long long>(done.functionStartRva), done.ownerPluginId);
		Status = line;
		(void)Mut->cancelTransaction(context, Transaction);
		Transaction = InvalidTransactionHandle;
		return false;
	}
	const bool next = Mut->getFunctionWrapNext(context, Transaction, wraps[0].op, reinterpret_cast<void**>(&NextDraw)) == Result::Success
		&& Mut->getFunctionWrapNext(context, Transaction, wraps[1].op, reinterpret_cast<void**>(&NextSockets)) == Result::Success
		&& Mut->getFunctionWrapNext(context, Transaction, wraps[2].op, reinterpret_cast<void**>(&NextIcon)) == Result::Success
		&& NextDraw != nullptr && NextSockets != nullptr && NextIcon != nullptr;
	if (!next) {
		(void)Mut->revertTransaction(context, Transaction);
		Transaction = InvalidTransactionHandle;
		Status = "off: the loader gave no way back to the game's functions";
		return false;
	}
	Status = "installed (3 function wraps)";
	return true;
}

// ---- Options > Extensions, console ---------------------------------------------------------------------------------------
auto Items() -> std::vector<SkModel::Item> {
	using namespace SkModel;
	return {N("Picture size", Sect, "size_percent", "65", 10, 100, 5, U::Pct100),
		N("Picture opacity", Sect, "opacity_percent", "80", 10, 100, 5, U::Pct100),
		C("Ring colour", Sect, "ring_color", RingDefault, false),
		X("Sockets stay visible in every item window, also"), X("without hovering. The size changes the rings too,"),
		X("the opacity only the gem, rune or jewel."),
		X("Based on Always Show Sockets by PyreFly.")};
}
auto Note() -> const char* {
	if (HisPluginLoaded()) return "PyreFly's Always Show Sockets is installed";
	return Installed.load() ? nullptr : "Not available with this game or D2RLoader version";
}

auto SksockCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) return D2RL::ConsoleCommandResult::Failed;
	ReadSettings();
	char line[400];
	std::snprintf(line, sizeof(line), "sksock: %s, %s, picture %d%% size, %d%% opacity, ring %d%%; drawn since the last call: items %u, rings %u, pictures %u, game's own look %u%s",
		On.load() ? "on" : "off", Status.c_str(), Size.load(), Opacity.load(), Size.load() + RingMargin, CountItems.exchange(0), CountRings.exchange(0),
		CountPictures.exchange(0), CountNative.exchange(0), HisPluginLoaded() ? "; stands down: PyreFly's plugin is loaded" : "");
	command->plugin->LogInfo(line);
	command->plugin->WriteConsoleMessage(line);
	return D2RL::ConsoleCommandResult::Handled;
}

}  // namespace

auto AlwaysSocketsInit(const D2RL::PluginContext* context) noexcept -> bool {
	Ctx = context;
	SkModel::RegisterSection({
		.name = "Always Show Sockets",
		.desc = "Sockets without hovering",
		.enSection = Sect,
		.enKey = "enabled",
		.apply = ApplySettings,
		.items = Items,
		.note = Note,
	});
	if (!context->RegisterConsoleCommand("sksock", SksockCommand, "Skorbis: Always Show Sockets state (settings, what was drawn)."))
		context->LogInfo("Always Show Sockets: console command sksock could not be registered.");
	ReadSettings();   // the colour of the ring
	SpritesOffered = OfferSprites(context);
	const D2RL::LifecycleService* lifecycle = nullptr;
	bool                          told = context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success && D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize);
	for (const auto kind : {D2RL::Lifecycle::GameplayEventKind::GameJoined, D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady, D2RL::Lifecycle::GameplayEventKind::GameLeft}) {
		if (!told) break;
		const D2RL::Lifecycle::GameplayEventListener listener {.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .flags = 0, .kind = kind, .reserved = 0, .callback = OnGame, .userData = nullptr};
		D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
		told = lifecycle->registerGameplayEventListener(context, &listener, &handle) == D2RL::Lifecycle::Result::Success;
	}
	if (told && D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRegisterHostPlayerListenerFieldEnd)) {
		D2RL::Lifecycle::HostPlayerListener leaving {};
		leaving.structSize = D2RL::Lifecycle::HostPlayerListenerSize;
		leaving.events     = D2RL::Lifecycle::HostEventBit(D2RL::Lifecycle::HostEventKind::PlayerLeaving);
		leaving.callback   = OnPlayerLeaves;
		D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
		(void)lifecycle->registerHostPlayerListener(context, &leaving, &handle);
	}
	if (!told) SpritesOffered = false;   // nobody would tell us when to give them back: the game's own ring in our size
	const bool ok = Install(context);
	Installed.store(ok);
	if (ok) ReadSettings();
	context->LogInfo(("Always Show Sockets: " + Status + (SpritesOffered && LoadSprite != nullptr ? "" : ", own rings not available") + " (console sksock).").c_str());
	return ok;
}

void AlwaysSocketsUnload() noexcept {
	On.store(false);
	Installed.store(false);
	if (Mut != nullptr && Ctx != nullptr && Transaction != D2RL::Mutations::InvalidTransactionHandle) (void)Mut->revertTransaction(Ctx, Transaction);
	Transaction = D2RL::Mutations::InvalidTransactionHandle;
	if (Res != nullptr && Ctx != nullptr) for (auto& h : Sprites) if (h != 0) { (void)Res->unregisterResource(Ctx, h); h = 0; }
}
