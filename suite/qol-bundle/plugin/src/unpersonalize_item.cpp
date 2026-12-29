// Skorbis QoL Bundle - Remove a Name, the item part (host's game thread).
//
// A name is two things in the item's data: the flag 0x01000000 (+0x18) and the text (+0x5F, 0x3D bytes). The game's own two functions take both off
// the living item: nothing is made, deleted, moved or read back in. The game writes the text into a save only when the flag is set.
// The item's bytes in the save format (sk_item_bytes.h) are read before and after: only the flag and the text may be gone.

#include "unpersonalize.h"

#include "game_call.h"
#include "sk_item_bytes.h"

#include <cstdio>
#include <cstring>

namespace SkUnname {

namespace {

namespace Itm = D2RL::Items;

constexpr std::ptrdiff_t DataAt = 0x10, FlagsAt = 0x18, NameAt = 0x5F;
constexpr std::size_t    NameRoom = 0x3D;
constexpr std::uint32_t  ItemUnit = 4;
constexpr std::size_t    FlagBit = 24, HeadBits = 64;   // in the item's bytes: the flags are the first 32 bits; the name comes far behind the first 8 bytes

struct Place { const char* what; std::uint64_t rva; bool entry; std::uint8_t size; std::uint8_t bytes[41]; };   // entry = a function we only call
constexpr Place Places[] {
	{"may be personalized", MayNameRva, false, 24, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xF9, 0x48, 0x85, 0xC9, 0x75, 0x13, 0x88, 0x4C, 0x24, 0x30, 0x48, 0x8D, 0x4C, 0x24, 0x30, 0xE8}},
	{"its test of the flag", 0x36B3AE, false, 7, {0xF7, 0x40, 0x18, 0x00, 0x00, 0x00, 0x01}},
	{"its test of the item type", 0x36B3EC, false, 7, {0x80, 0xB8, 0x55, 0x01, 0x00, 0x00, 0x00}},
	{"item data", 0x34A52B, false, 8, {0x48, 0x8B, 0x41, 0x10, 0x48, 0x83, 0xC4, 0x20}},
	{"unit type", 0x34B9F6, false, 6, {0x8B, 0x01, 0x48, 0x83, 0xC4, 0x28}},
	{"open the window", OpenRva, true, 28, {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x0D, 0x75, 0xAA, 0x93, 0x02, 0x48, 0x85, 0xC9, 0x74, 0x10, 0xE8, 0x4B, 0xB6, 0x0D, 0x00, 0x48, 0xC7, 0x05, 0x60, 0xAA, 0x93, 0x02}},
	{"open the window, end", 0x10DD5A, false, 26, {0xC7, 0x05, 0x40, 0xA9, 0x93, 0x02, 0x06, 0x00, 0x00, 0x00, 0xC7, 0x05, 0xFA, 0xA9, 0x93, 0x02, 0x00, 0x00, 0x00, 0x00, 0xE8, 0xAD, 0x60, 0x0D, 0x00, 0xB0}},
	{"window for an NPC", 0x1E3E20, false, 15, {0xC7, 0x05, 0x36, 0x2B, 0x8B, 0x02, 0x01, 0x00, 0x00, 0x00, 0xE9, 0xF1, 0x1C, 0x00, 0x00}},
	{"answer to the window", AnswerRva, true, 41, {0x40, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x0F, 0xB6, 0x41, 0x05, 0x48, 0x8B, 0xF9, 0x83, 0xF8, 0x07, 0x0F, 0x87, 0xF2, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x0D, 0xE3, 0xC3, 0xE1, 0xFF, 0x8B, 0x94, 0x81, 0x24, 0x3D, 0x1E, 0x00, 0x48, 0x03, 0xD1, 0xFF, 0xE2}},
	{"where answer 4 goes", 0x1E3D34, false, 4, {0x46, 0x3C, 0x1E, 0x00}},
	{"answer 4", 0x1E3C46, false, 17, {0x48, 0x8B, 0x0D, 0x23, 0x2D, 0x8B, 0x02, 0xC7, 0x05, 0x0D, 0x2D, 0x8B, 0x02, 0x02, 0x00, 0x00, 0x00}},
	{"window state, item inside", 0x1E3990, false, 15, {0x83, 0x3D, 0xCD, 0x2F, 0x8B, 0x02, 0x02, 0x75, 0x10, 0x8B, 0x0D, 0xCD, 0x2F, 0x8B, 0x02}},
	{"window state, empty", 0x1E5B2D, false, 12, {0x33, 0xD2, 0xC7, 0x05, 0x2B, 0x0E, 0x8B, 0x02, 0x01, 0x00, 0x00, 0x00}},
	{"set a flag", FlagRva, true, 28, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41, 0x8B, 0xF0, 0x8B, 0xDA, 0x48, 0x8B, 0xF9, 0x48, 0x85, 0xC9, 0x74, 0x0A}},
	{"set a flag, on", 0x36D96F, false, 12, {0x8B, 0x40, 0x18, 0x85, 0xF6, 0x74, 0x15, 0x0B, 0xC3, 0x89, 0x41, 0x18}},
	{"set a flag, off", 0x36D98B, false, 7, {0xF7, 0xD3, 0x23, 0xD8, 0x89, 0x59, 0x18}},
	{"set the name", NameRva, true, 24, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xFA, 0x48, 0x8B, 0xD9, 0x48, 0x85, 0xC9, 0x74, 0x0A, 0xE8, 0x16, 0xDA}},
	{"set the name, place and room", 0x36E010, false, 12, {0x48, 0x8D, 0x48, 0x5F, 0x4C, 0x8B, 0xC7, 0xBA, 0x3D, 0x00, 0x00, 0x00}},
};
// the two addresses as the places above have them
static_assert(0x1E3997 + 0x28B2FCD == StateRva && 0x1E5B39 + 0x28B0E2B == StateRva && 0x1E3C57 + 0x28B2D0D == StateRva && 0x1E399F + 0x28B2FCD == InsideRva);

// Places in functions D2RLoader 1.4.2 changes itself (function-changes.json of the SDK: NativePatched). Only shown by "skunname code", nothing depends on them.
constexpr Place OnlyShown[] {
	{"rest of answer 4", 0x1E3C57, false, 31, {0x48, 0x85, 0xC9, 0x0F, 0x84, 0xBC, 0x00, 0x00, 0x00, 0xE8, 0x2B, 0x57, 0x00, 0x00, 0x48, 0xC7, 0x05, 0x00, 0x2D, 0x8B, 0x02, 0x00, 0x00, 0x00, 0x00, 0x48, 0x83, 0xC4, 0x30, 0x5F, 0xC3}},
	{"close like Escape", 0x1E3DB0, false, 39, {0x48, 0x83, 0xEC, 0x28, 0x8B, 0x05, 0xAA, 0x2B, 0x8B, 0x02, 0x83, 0xF8, 0x03, 0x74, 0x54, 0x83, 0xF8, 0x02, 0x75, 0x0D, 0xE8, 0x37, 0xB3, 0xF7, 0xFF, 0x48, 0x8B, 0xC8, 0xE8, 0x7F, 0xB7, 0xF6, 0xFF, 0x83, 0x3D, 0x88, 0x2B, 0x8B, 0x02}},
	{"the button's command", 0xEC83F, false, 32, {0x88, 0x4C, 0x24, 0x20, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0x89, 0x54, 0x24, 0x21, 0xBA, 0x15, 0x00, 0x00, 0x00, 0x89, 0x44, 0x24, 0x31, 0x44, 0x89, 0x44, 0x24, 0x25, 0x44, 0x89, 0x4C, 0x24, 0x29}},
};

template <typename T> auto Get(const std::uint8_t* p, std::ptrdiff_t off) noexcept -> T { T v {}; std::memcpy(&v, p + off, sizeof(v)); return v; }

auto Data(const void* item) noexcept -> const std::uint8_t* {
	if (item == nullptr || Get<std::uint32_t>(static_cast<const std::uint8_t*>(item), 0) != ItemUnit) return nullptr;
	return Get<const std::uint8_t*>(static_cast<const std::uint8_t*>(item), DataAt);
}

auto Line(const D2RL::PluginContext* context, const Place& p, const SkCall::Look& look) -> std::string {
	char one[96];
	std::snprintf(one, sizeof(one), "%s, 0x%llX: ", p.what, static_cast<unsigned long long>(p.rva));
	if (look.same) return std::string(one) + "the same";
	std::string text = std::string(one) + "found";
	const auto* const there = reinterpret_cast<const std::uint8_t*>(context->exeBase + p.rva);
	for (int i = 0; i < p.size; ++i) {
		std::snprintf(one, sizeof(one), there[i] == p.bytes[i] ? " %02X" : " [%02X]", there[i]);   // in brackets = not ours
		text += one;
	}
	return text + ", changed by " + (look.owner.empty() ? "unknown" : look.owner) + (look.callable ? ", still callable" : "");
}

// ---- bytes as bits: the name can start in the middle of a byte ------------------------------------------------------------------------
auto ToBits(const std::string& bytes) -> std::string {
	std::string bits(bytes.size() * 8, '0');
	for (std::size_t i = 0; i < bits.size(); ++i) if (((static_cast<unsigned char>(bytes[i / 8]) >> (i % 8)) & 1) != 0) bits[i] = '1';
	return bits;
}
auto ToBytes(const std::string& bits) -> std::string {
	std::string bytes(bits.size() / 8, '\0');
	for (std::size_t i = 0; i < bytes.size() * 8; ++i) if (bits[i] == '1') bytes[i / 8] = static_cast<char>(static_cast<unsigned char>(bytes[i / 8]) | (1U << (i % 8)));
	return bytes;
}
// the bits without the flag and without the name that starts at "at"
auto Without(std::string bits, std::size_t at, std::size_t length) -> std::string {
	bits.erase(at, length);
	bits[FlagBit] = '0';
	return bits;
}

auto Code(std::uint32_t code) -> std::string {
	std::string text;
	for (int i = 0; i < 4; ++i) if (const char c = static_cast<char>((code >> (8 * i)) & 0xFF); c > ' ' && c < 127) text += c;
	return text;
}
auto Who(const Itm::ItemInfo& info) -> std::string {
	char text[128];
	std::snprintf(text, sizeof(text), "item %u (%s, seed %u, quality %u)", info.runtimeId, Code(info.code).c_str(), info.generationSeed, static_cast<unsigned>(info.quality));
	return text;
}

// where two texts of bits differ, for the log: the first places, then how long both are
auto Differences(const std::string& want, const std::string& is) -> std::string {
	std::string text;
	int count = 0;
	for (std::size_t i = 0; i < want.size() && i < is.size(); ++i) {
		if (want[i] == is[i]) continue;
		if (++count <= 8) text += (count == 1 ? "bit " : ", ") + std::to_string(i);
	}
	return (count == 0 ? std::string("no bit") : text + " (" + std::to_string(count) + " in all)") + ", length " + std::to_string(is.size()) + " instead of " + std::to_string(want.size());
}

}  // namespace

auto CodePlaces() noexcept -> int { return static_cast<int>(sizeof(Places) / sizeof(Places[0])); }

auto CheckCode(const D2RL::PluginContext* context) -> std::string {
	for (const auto& p : Places) {
		if (p.entry && SkCall::May(context, p.rva, p.bytes, p.size)) continue;
		const auto look = SkCall::LookAt(context, p.rva, p.bytes, p.size);
		if (!look.same) return Line(context, p, look);
	}
	return SkItemBytes::Check(context);
}

auto CodeLines(const D2RL::PluginContext* context) -> std::vector<std::string> {
	std::vector<std::string> lines;
	for (const auto& p : Places) lines.push_back(Line(context, p, SkCall::LookAt(context, p.rva, p.bytes, p.size)));
	for (const auto& p : OnlyShown) lines.push_back("(only shown) " + Line(context, p, SkCall::LookAt(context, p.rva, p.bytes, p.size)));
	return lines;
}

auto ClearNoEquip(const D2RL::PluginContext* context, void* item) noexcept -> bool {
	try {
		if (Data(item) == nullptr) return false;
		for (const auto& p : Places) {
			if (p.rva != FlagRva && p.rva != 0x36D96F && p.rva != 0x36D98B && p.rva != 0x34A52B) continue;
			if (!(p.entry && SkCall::May(context, p.rva, p.bytes, p.size)) && !SkCall::LookAt(context, p.rva, p.bytes, p.size).same) return false;
		}
		reinterpret_cast<void(__fastcall*)(void*, std::uint32_t, int)>(context->exeBase + FlagRva)(item, Itm::ItemFlagNoEquip, 0);
		return (Get<std::uint32_t>(Data(item), FlagsAt) & Itm::ItemFlagNoEquip) == 0;
	} catch (...) {
		return false;
	}
}

auto Named(const void* item, int* length) noexcept -> bool {
	const auto* const data = Data(item);
	if (length != nullptr) *length = 0;
	if (data == nullptr) return false;
	if (length != nullptr) {
		const void* const end = std::memchr(data + NameAt, 0, NameRoom);
		*length = end != nullptr ? static_cast<int>(static_cast<const std::uint8_t*>(end) - (data + NameAt)) : -1;
	}
	const auto flags = Get<std::uint32_t>(data, FlagsAt);
	return (flags & Itm::ItemFlagPersonalized) != 0 && (flags & Itm::ItemFlagIsEar) == 0;   // an ear has the name of a player too, that one is its own
}

auto TakeNameOff(const Host& host, void* item, const Itm::ItemInfo& info, std::string& why) -> Result {
	const auto log = [&](const std::string& text) { host.context->LogInfo(("Remove a Name: " + Who(info) + " " + text).c_str()); };
	const auto refuse = [&](const char* text) { why = text; log(std::string("stays as it is: ") + text + "."); return Result::Refused; };

	int length = 0;
	if (!Named(item, &length)) return refuse("it has no name");
	if (length < 1) return refuse("its name can not be read");
	const std::string name(reinterpret_cast<const char*>(Data(item)) + NameAt, static_cast<std::size_t>(length) + 1);   // with the 0 at its end

	// twice: writing an item may settle a mark of the game's own (just saved), that must not count as a difference
	std::string bytes;
	if (!SkItemBytes::WriteOneItem(host.context, host.game, host.player, item, bytes) || !SkItemBytes::WriteOneItem(host.context, host.game, host.player, item, bytes)) return refuse("the game does not give its bytes");
	const std::string before = ToBits(bytes), text = ToBits(name);
	if (before.size() <= HeadBits || before[FlagBit] != '1' || before.find(text, HeadBits) == std::string::npos) return refuse("its bytes are not as expected");

	reinterpret_cast<void(__fastcall*)(void*, std::uint32_t, int)>(host.context->exeBase + FlagRva)(item, Itm::ItemFlagPersonalized, 0);
	reinterpret_cast<void(__fastcall*)(void*, const char*)>(host.context->exeBase + NameRva)(item, "");

	int now = 0;
	const bool named = Named(item, &now);
	if (named || now != 0 || !SkItemBytes::WriteOneItem(host.context, host.game, host.player, item, bytes)) {
		why = "it could not be checked after the change";
		log("WRONG: after the change the flag is " + std::string(named ? "set" : "off") + ", name length " + std::to_string(now) + ", bytes " + std::to_string(bytes.size()) + ".");
		return Result::Wrong;
	}
	const std::string after = ToBits(bytes);
	for (std::size_t at = before.find(text, HeadBits); at != std::string::npos; at = before.find(text, at + 1)) {
		if (Without(before, at, text.size()) != after) continue;
		log("has no name any more: it had " + std::to_string(length) + " letters, the rest is the same (" + std::to_string(before.size() / 8) + " -> " + std::to_string(after.size() / 8) + " bytes).");
		return Result::Done;
	}
	why = "more changed than the name";
	log("WRONG: more changed than the flag and the name: " + Differences(Without(before, before.find(text, HeadBits), text.size()), after) + ".");
	return Result::Wrong;
}

auto Describe(const Host& host, void* item, const Itm::ItemInfo& info) -> std::string {
	int length = 0;
	const bool named = Named(item, &length);
	std::string bytes, line = Who(info) + ": " + (named ? "named" : "no name") + ", name length " + std::to_string(length) + ", place " + std::to_string(static_cast<unsigned>(info.container)) + "/" + std::to_string(info.x) + "," + std::to_string(info.y);
	if (!SkItemBytes::WriteOneItem(host.context, host.game, host.player, item, bytes)) return line + ", the game does not give its bytes";
	const std::size_t size = bytes.size();
	if (named && length > 0) {
		const std::string bits = ToBits(bytes), text = ToBits(std::string(reinterpret_cast<const char*>(Data(item)) + NameAt, static_cast<std::size_t>(length) + 1));
		const std::size_t at   = bits.size() > HeadBits ? bits.find(text, HeadBits) : std::string::npos;
		if (at == std::string::npos) return line + ", " + std::to_string(size) + " bytes, name not found in them";
		bytes = ToBytes(Without(bits, at, text.size()));
	}
	char sum[64];
	const std::string same = SkItemBytes::Comparable(bytes);
	std::snprintf(sum, sizeof(sum), ", %zu bytes, checksum without name %08X", size, SkItemBytes::Crc32(same.data(), same.size()));
	return line + sum;
}

}  // namespace SkUnname
