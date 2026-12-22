// Skorbis Merc Bundle - small skill icons for the Act 4 mercenary and for the new skills of the others.
// The hire window and the mercenary window draw skills from one sheet of icons, and that only has the ones the game's mercenaries use. So
// this part reads the game's sheet and the game's icons of the player classes (same size, same style), puts the ones it needs behind the
// others and offers the longer sheet from memory. The data mod points both windows at it and gives the skills their numbers (HireableIconCel).
// When something does not fit, the windows get the game's own sheet, so the other mercenaries always keep their icons.

#include "merc.h"

#include <cstring>
#include <string>
#include <vector>

namespace {

namespace Res = D2RL::Resources;

constexpr std::uint32_t HeadSize = 40, StockFrames = 29;   // the data mod counts from 29
constexpr const char* Classes[] = {"amazon/amskillicon", "sorceress/soskillicon", "necromancer/neskillicon", "barbarian/baskillicon"};
enum Class : std::size_t { Amazon, Sorceress, Necromancer, Barbarian };
struct Icon { Class from; std::uint32_t frame; };   // frame = IconCel in skilldesc.txt
// the same order as ICONS in the data mod's mod.js
constexpr Icon Wanted[] = {
	{Necromancer, 2}, {Necromancer, 36}, {Necromancer, 54}, {Necromancer, 42}, {Necromancer, 0}, {Necromancer, 50}, {Necromancer, 32},   // teeth, bone spear, bone spirit, decrepify, amplify damage, lower resist, life tap
	{Necromancer, 4}, {Necromancer, 10}, {Amazon, 54}, {Amazon, 48},   // bone armor, dim vision, pierce, fend
	{Sorceress, 40}, {Sorceress, 56}, {Sorceress, 24}, {Sorceress, 50}, {Sorceress, 58}, {Sorceress, 54},   // meteor, frozen orb, nova, fire mastery, cold mastery, lightning mastery
	{Barbarian, 46}, {Barbarian, 56}, {Barbarian, 50},   // battle orders, war cry, whirlwind
	{Barbarian, 52}, {Amazon, 0}, {Amazon, 40}, {Amazon, 22}, {Barbarian, 28}, {Barbarian, 18}, {Barbarian, 44}, {Barbarian, 24},   // berserk, magic arrow, strafe, slow missiles, double throw, throwing mastery, increased speed, shout
};

struct Sheet {
	std::vector<unsigned char> bytes;
	std::uint32_t width = 0, height = 0, frames = 0;
};

auto U32(const std::vector<unsigned char>& bytes, std::size_t at) -> std::uint32_t {
	std::uint32_t value = 0;
	std::memcpy(&value, bytes.data() + at, sizeof(value));
	return value;
}

void Put(std::vector<unsigned char>& bytes, std::size_t at, std::uint32_t value) { std::memcpy(bytes.data() + at, &value, sizeof(value)); }

auto ReadSheet(const D2RL::PluginContext* context, const D2RL::ResourceService* files, const std::string& path, Sheet& out) -> bool {
	Res::GameFileHandle file {};
	if (files->openGameFile(context, path.c_str(), &file) != Res::Result::Success) return false;
	std::uint64_t size = 0;
	bool ok = files->getGameFileSize(context, file, &size) == Res::Result::Success && size > HeadSize && size < 32U * 1024U * 1024U;
	if (ok) {
		out.bytes.resize(static_cast<std::size_t>(size));
		std::uint32_t got = 0;
		ok = files->readGameFile(context, file, 0, out.bytes.data(), static_cast<std::uint32_t>(size), &got) == Res::Result::Success && got == size;
	}
	(void)files->closeGameFile(context, file);
	return ok;
}

// "SpA1", plain RGBA, frames side by side with the same step
auto Understood(Sheet& s) -> bool {
	if (std::memcmp(s.bytes.data(), "SpA1", 4) != 0) return false;
	s.width  = U32(s.bytes, 8);
	s.height = U32(s.bytes, 12);
	s.frames = U32(s.bytes, 20);
	return s.frames > 0 && s.width % s.frames == 0 && s.width < 65536 && s.height < 4096
		&& s.bytes.size() == HeadSize + static_cast<std::size_t>(s.width) * s.height * 4;
}

auto Longer(const Sheet& mercs, const Sheet (&classes)[std::size(Classes)]) -> std::vector<unsigned char> {
	const std::uint32_t step = mercs.width / mercs.frames, width = step * (StockFrames + static_cast<std::uint32_t>(std::size(Wanted)));
	std::vector<unsigned char> out(HeadSize + static_cast<std::size_t>(width) * mercs.height * 4);
	std::memcpy(out.data(), mercs.bytes.data(), HeadSize);
	Put(out, 8, width);
	Put(out, 20, StockFrames + static_cast<std::uint32_t>(std::size(Wanted)));
	Put(out, 32, width * mercs.height * 4);
	for (std::uint32_t y = 0; y < mercs.height; ++y) {
		unsigned char* row = out.data() + HeadSize + static_cast<std::size_t>(y) * width * 4;
		std::memcpy(row, mercs.bytes.data() + HeadSize + static_cast<std::size_t>(y) * mercs.width * 4, static_cast<std::size_t>(mercs.width) * 4);
		row += static_cast<std::size_t>(mercs.width) * 4;
		for (const Icon& icon : Wanted) {
			const Sheet& from = classes[icon.from];
			std::memcpy(row, from.bytes.data() + HeadSize + (static_cast<std::size_t>(y) * from.width + static_cast<std::size_t>(icon.frame) * step) * 4, static_cast<std::size_t>(step) * 4);
			row += static_cast<std::size_t>(step) * 4;
		}
	}
	return out;
}

auto Offer(const D2RL::PluginContext* context, const D2RL::ResourceService* files, const char* end, std::string& why) -> bool {
	const std::string folder = "data/hd/global/ui/spells/";
	Sheet mercs, classes[std::size(Classes)];
	if (!ReadSheet(context, files, folder + "hireables/hrskillicon" + end, mercs)) { why = "the game's icons can not be read"; return false; }
	bool fits = Understood(mercs) && mercs.frames == StockFrames;
	for (std::size_t i = 0; i < std::size(Classes) && fits; ++i) {
		Sheet& one = classes[i];
		fits = ReadSheet(context, files, folder + Classes[i] + end, one) && Understood(one) && one.height == mercs.height && one.width / one.frames == mercs.width / mercs.frames;
		for (const Icon& icon : Wanted) fits = fits && (icon.from != i || icon.frame < one.frames);
	}
	if (!fits) why = "the game's icon files look different, another mod may have changed them";
	const std::vector<unsigned char> sheet = fits ? Longer(mercs, classes) : mercs.bytes;
	const std::string path = std::string("data/hd/global/ui/d2rloader/skorbis-merc-bundle/hrskillicon") + end;
	Res::ResourceRegistration registration {};
	registration.structSize = Res::ResourceRegistrationSize;
	registration.path       = path.c_str();
	registration.bytes      = sheet.data();
	registration.byteCount  = sheet.size();
	Res::RegistrationHandle handle {};
	const auto r = files->registerResource(context, &registration, &handle);
	if (r != Res::Result::Success) why = "the loader did not take them (result " + std::to_string(static_cast<unsigned>(r)) + ")";
	return fits && r == Res::Result::Success;
}

}  // namespace

void IconsInit(const D2RL::PluginContext* context) noexcept {
	static bool done = false;   // the tables can load more than once
	if (done) return;
	done = true;
	try {
		const D2RL::ResourceService* files = nullptr;
		if (context->QueryService(&files) != D2RL::ServiceQueryResult::Success || !D2RL::HasResourceServiceField(files, D2RL::ResourceServiceCloseGameFileFieldEnd)) {
			context->LogInfo("Mercenary skill icons: missing - this D2RLoader can not read game files (1.4.2 or newer).");
			return;
		}
		std::string why;
		const bool high = Offer(context, files, ".sprite", why), low = Offer(context, files, ".lowend.sprite", why);
		if (high && low) context->LogInfo("Mercenary skill icons: ready.");
		else context->LogInfo(("Mercenary skill icons: none for the Act 4 mercenary and the new skills - " + why + ".").c_str());
	} catch (...) {
	}
}
