// Skorbis QoL Bundle - Ground Effects, second half: the ring of fire (middle runes) and the sparkles (low runes).
// Both are effects the game has itself (the data mod puts them on the rune models, d2rmm/mod.js runeEffects). In the game they race around;
// here they get calm and the orange of the rune names: at the start the plugin reads the two effect files of the game, changes a few numbers
// in the copy and offers it under its own name. No file of the game is in the bundle, the game's own effects stay as they are.
// The numbers are found by their value and place, and all of them have to be there: after a game patch with other files the runes simply
// get the unchanged effects. No hook. Settings are read at the start of the game only.

#include "qol.h"

#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/resources.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace {

namespace Res = D2RL::Resources;
using Bytes = std::vector<unsigned char>;
const D2RL::ResourceService* Files = nullptr;
Res::RegistrationHandle Offered[2] {};
std::string State = "not started";

auto Read(const D2RL::PluginContext* context, const char* path, Bytes& out) -> bool {
	Res::GameFileHandle file {};
	if (Files->openGameFile(context, path, &file) != Res::Result::Success) return false;
	std::uint64_t size = 0;
	bool ok = Files->getGameFileSize(context, file, &size) == Res::Result::Success && size > 1000 && size < 8U * 1024U * 1024U;
	if (ok) {
		out.resize(static_cast<std::size_t>(size));
		std::uint32_t got = 0;
		ok = Files->readGameFile(context, file, 0, out.data(), static_cast<std::uint32_t>(size), &got) == Res::Result::Success && got == size;
	}
	(void)Files->closeGameFile(context, file);
	return ok;
}
auto At(const Bytes& b, std::size_t p) -> float { float f = 0; std::memcpy(&f, &b[p], 4); return f; }
void Put(Bytes& b, std::size_t p, float f) { std::memcpy(&b[p], &f, 4); }

// The effect scripts keep a number as eight equal floats in a row (at any byte).
auto IsNumber(const Bytes& b, std::size_t p, float value) -> bool {
	if (p + 32 > b.size() || !(std::fabs(At(b, p) - value) <= 0.0005f)) return false;   // this way round: NaN is no hit
	for (std::size_t i = 4; i < 32; i += 4) if (std::memcmp(&b[p], &b[p + i], 4) != 0) return false;
	return true;
}
auto Find(const Bytes& b, float value, std::size_t from = 0, std::size_t to = SIZE_MAX) -> std::vector<std::size_t> {
	std::vector<std::size_t> places;
	for (std::size_t p = from; p + 32 <= std::min(b.size(), to); ++p)
		if (IsNumber(b, p, value)) { places.push_back(p); p += 31; }
	return places;
}
void Scale(Bytes& b, const std::vector<std::size_t>& places, float by) {
	for (const std::size_t p : places) {
		const float v = At(b, p) * by;
		for (std::size_t i = 0; i < 32; i += 4) Put(b, p + i, v);
	}
}

// A vector is kept the same way: x y z x y z x y, or four numbers twice.
struct Vec { float v[4]; std::size_t n; };
auto FindVec(const Bytes& b, const Vec& want) -> std::vector<std::size_t> {
	std::vector<std::size_t> places;
	for (std::size_t p = 0; p + 32 <= b.size(); ++p) {
		std::size_t i = 0;
		while (i < 8 && std::fabs(At(b, p + 4 * i) - want.v[i % want.n]) <= 0.0005f) ++i;
		if (i == 8) { places.push_back(p); p += 31; }
	}
	return places;
}
void PutVec(Bytes& b, const std::vector<std::size_t>& places, const Vec& to) {
	for (const std::size_t p : places) for (std::size_t i = 0; i < 8; ++i) Put(b, p + 4 * i, to.v[i % to.n]);
}
// the orange of the rune names (255, 168, 0) as light (linear)
constexpr float OrangeG = 0.3916f;

// Ring of fire: four trails, each stored four times. A trail starts with its radius as a vector (2.3, 0, 0), three times.
auto CalmFire(Bytes& b, float speed) -> bool {
	const Bytes game = b;
	std::vector<std::size_t> trails, turn[4];
	for (std::size_t p = 0; p + 36 <= game.size(); ++p) {
		static constexpr float Radius[7] {2.3f, 0, 0, 2.3f, 0, 0, 2.3f};
		if (std::memcmp(&game[p], Radius, sizeof(Radius)) == 0) { trails.push_back(p); p += 35; }
	}
	if (trails.size() != 16) return false;
	// rounds per second of each trail; the second has exactly 1, which is no number of its own, there "one full round" (-2 pi) is changed
	static constexpr float Turn[4] {0.75f, -6.2831855f, 1.25f, 1.6666666f};
	for (const std::size_t p : Find(game, 0.01745329f)) {   // degrees to radians: only the turning scripts have it
		const std::size_t t = static_cast<std::size_t>(std::upper_bound(trails.begin(), trails.end(), p) - trails.begin());
		if (t == 0 || p < 100) return false;
		const auto found = Find(game, Turn[(t - 1) % 4], p - 100, p + 452);
		if (found.empty()) return false;
		turn[(t - 1) % 4].push_back(found.front());
	}
	const auto life = Find(game, 0.325f);
	if (life.size() != 4 || std::any_of(std::begin(turn), std::end(turn), [](const auto& t) { return t.size() != 8; })) return false;
	const auto green = Find(game, 0.2854f), blue = Find(game, 0.10096f);   // the colour: red 1, green and blue next to each other
	if (green.size() != 32 || blue.size() != 32) return false;
	for (std::size_t i = 0; i < green.size(); ++i) if (blue[i] != green[i] + 32) return false;
	Scale(b, green, OrangeG / 0.2854f);
	Scale(b, blue, 0.0f);
	for (const auto& t : turn) Scale(b, t, speed);
	Scale(b, life, std::clamp(0.6f / speed, 1.0f, 3.0f));   // slower, so a trail has to live longer to stay as long
	for (const std::size_t p : trails) for (std::size_t i = 0; i < 3; ++i) Put(b, p + 12 * i + 4, 0.3f);   // a little above the ground
	return true;
}
// Sparkles: 7 sparks a second; each lives 0.5 to 0.7 s, starts with a speed of 2 to 5 and sinks a little. All of it is slowed together
// (life longer, speed and number smaller, sinking by the square), so the sparks fly the game's full way and there are as many at a time.
auto CalmSparkles(Bytes& b, float speed) -> bool {
	const Bytes game = b;
	const auto at = [](const std::vector<std::size_t>& list, std::size_t p) { return std::find(list.begin(), list.end(), p) != list.end(); };
	const auto half = Find(game, 0.5f), more = Find(game, 0.7f), two = Find(game, 2.0f), five = Find(game, 5.0f), rate = Find(game, 7.0f);
	const auto down = FindVec(game, {{0, -1, 0}, 3});
	const auto cold = FindVec(game, {{0.5993f, 0.5583f, 1, 1}, 4}), warm = FindVec(game, {{1, 0.6706f, 0.2627f, 1}, 4}), light = FindVec(game, {{0.3811f, 0.3092f, 1.4159f, 1}, 4});
	if (more.size() != 2 || five.size() != 2 || rate.size() != 4 || down.size() != 4 || cold.size() != 2 || warm.size() != 2 || light.size() != 4) return false;
	for (const std::size_t p : more) if (!at(half, p - 32) || !at(two, p + 96) || !at(five, p + 256)) return false;
	for (const std::size_t p : more) {
		Scale(b, {p - 32, p}, 1.0f / speed);
		Scale(b, {p + 96, p + 256}, speed);
	}
	Scale(b, rate, speed);
	PutVec(b, down, {{0, -speed * speed, 0}, 3});
	PutVec(b, cold, {{1, OrangeG, 0, 1}, 4});
	PutVec(b, warm, {{1, OrangeG, 0, 1}, 4});
	PutVec(b, light, {{1.4159f, 1.4159f * OrangeG, 0, 1}, 4});
	return true;
}

auto Offer(const D2RL::PluginContext* context, int i, const char* from, const char* name, bool (*calm)(Bytes&, float), const char* key, float standard) -> std::string {
	Bytes bytes;
	if (!Read(context, from, bytes)) return "not found";
	const float percent = std::clamp(CfgFloat("ground_effects", key, standard), 5.0f, 100.0f);
	const bool  fits = calm(bytes, percent / 100.0f);
	const Res::ResourceRegistration entry {.structSize = Res::ResourceRegistrationSize, .flags = 0, .path = name, .bytes = bytes.data(), .byteCount = bytes.size()};
	const auto r = Files->registerResource(context, &entry, &Offered[i]);
	if (r != Res::Result::Success) return "not taken by the loader (result " + std::to_string(static_cast<unsigned>(r)) + ")";
	return fits ? "speed " + std::to_string(static_cast<int>(percent)) + "%" : "unchanged (the game's file looks different)";
}

// The game's files can be read once the game has them open: when its tables are loaded (that can happen more than once).
void __cdecl OnTables(const D2RL::PluginContext* context, const D2RL::Lifecycle::DataTablesLoadedEvent*, void*) noexcept {
	if (Offered[0] != 0 && Offered[1] != 0) return;
	try {
		State = "ring of fire: " + Offer(context, 0, "data/hd/vfx/particles/overlays/common/impregnated/vfx_impregnated.particles",
			"data/hd/vfx/particles/d2rloader/skorbis-qol-bundle/fire_ring.particles", CalmFire, "ring_speed_percent", 20);
		State += ", sparkles: " + Offer(context, 1, "data/hd/vfx/particles/overlays/objects/multigleam/fx_multigleam.particles",
			"data/hd/vfx/particles/d2rloader/skorbis-qol-bundle/sparkles.particles", CalmSparkles, "sparkle_speed_percent", 30);
		context->LogInfo(("Ground Effects, runes: " + State + ".").c_str());
	} catch (...) {
	}
}

}  // namespace

void RuneFxInit(const D2RL::PluginContext* context) noexcept {
	const D2RL::Lifecycle::DataTablesLoadedListener listener {.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize, .callback = OnTables};
	D2RL::Lifecycle::ListenerHandle handle {};
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&Files) != D2RL::ServiceQueryResult::Success || !D2RL::HasResourceServiceField(Files, D2RL::ResourceServiceCloseGameFileFieldEnd)) {
		Files = nullptr;
		State = "off, needs D2RLoader 1.4.2 or newer";
	} else if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success || lifecycle->registerDataTablesLoadedListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
		State = "off, the loader took no table listener";
	} else {
		State = "waiting for the game's files";
		return;
	}
	context->LogInfo(("Ground Effects, runes: " + State + ".").c_str());
}
auto RuneFxState() -> const std::string& { return State; }
void RuneFxUnload(const D2RL::PluginContext* context) noexcept {
	if (Files == nullptr || context == nullptr) return;
	for (auto& h : Offered) if (h != 0) { (void)Files->unregisterResource(context, h); h = 0; }
}
