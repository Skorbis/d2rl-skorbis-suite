// Skorbis shared plugin code - items as bytes (see sk_item_bytes.h). Copied into each bundle by tools/sync_shared.py.

#include "sk_item_bytes.h"

#include <cstdio>
#include <cstring>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace SkItemBytes {

namespace {

template <typename Back, typename... Args>
auto Call(const D2RL::PluginContext* context, const GameCode& code, Args... args) -> Back {
	return reinterpret_cast<Back(__fastcall*)(Args...)>(context->exeBase + code.rva)(args...);
}

constexpr std::uint64_t EmptyObject = 0x1D16810;   // what the game's own caller (0x534F60) hands to WriteItem
constexpr std::size_t   MinItem     = 9;
constexpr int           NoOwner     = 10, OwnerMark = 15;   // the 4 bits after the first 5 bytes

auto Bits(const std::string& bytes, int at, int count) -> int {
	int value = 0;
	for (int i = 0; i < count; ++i) value |= ((static_cast<unsigned char>(bytes[static_cast<std::size_t>((at + i) / 8)]) >> ((at + i) % 8)) & 1) << i;
	return value;
}

void SetBits(std::string& bytes, int at, int count, int value) {
	for (int i = 0; i < count; ++i) {
		char&      byte = bytes[static_cast<std::size_t>((at + i) / 8)];
		const auto mask = static_cast<unsigned char>(1U << ((at + i) % 8));
		byte = static_cast<char>(((value >> i) & 1) != 0 ? static_cast<unsigned char>(byte) | mask : static_cast<unsigned char>(byte) & static_cast<unsigned char>(~mask));
	}
}

}  // namespace

auto GameHas(const D2RL::PluginContext* context, const GameCode& code) -> bool {
#ifdef _WIN32
	unsigned char now[sizeof(code.bytes)] {};
	SIZE_T        got = 0;
	return context != nullptr && context->exeBase != 0
		&& ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(context->exeBase + code.rva), now, sizeof(now), &got) != 0
		&& got == sizeof(now) && std::memcmp(now, code.bytes, sizeof(now)) == 0;
#else
	return false;
#endif
}

auto Check(const D2RL::PluginContext* context) -> std::string {
	for (const GameCode* code : {&WriteItems, &ReadItems, &WriteItem}) {
		if (GameHas(context, *code)) continue;
		char text[112];
		std::snprintf(text, sizeof(text), "the game's code for items as bytes is not the one of build 3.4.95032 (0x%llX)", static_cast<unsigned long long>(code->rva));
		return text;
	}
	return "";
}

auto WriteUnitItems(const D2RL::PluginContext* context, void* game, void* unit, int mode, std::size_t most, std::string& out) -> bool {
	out.clear();
	if (game == nullptr || unit == nullptr || most < 4) return false;
	static thread_local std::vector<char> buffer;   // the Merc Bundle writes every frame: one buffer per thread, kept
	if (buffer.size() < most) buffer.resize(most);
	char* const end = buffer.data() + most;
	char*       at  = buffer.data();
	if (Call<int>(context, WriteItems, game, unit, &at, end, 0, mode, 0) != 0 || at < buffer.data() + 4 || at > end) return false;
	out.assign(buffer.data(), at);
	return true;
}

auto ReadUnitItems(const D2RL::PluginContext* context, void* game, void* unit, const std::string& bytes, int* used, std::uint32_t version) -> int {
	*used = 0;
	return Call<int>(context, ReadItems, game, unit, bytes.data(), version, static_cast<int>(bytes.size()), 0, used);
}

auto WriteOneItem(const D2RL::PluginContext* context, void* game, void* owner, void* item, std::string& out) -> bool {
	out.clear();
	if (game == nullptr || owner == nullptr || item == nullptr) return false;
	static thread_local std::vector<char> buffer(64 * 1024);
	void*     object[2] = {reinterpret_cast<void*>(context->exeBase + EmptyObject), nullptr};
	const int size      = Call<int>(context, WriteItem, game, owner, item, buffer.data(), static_cast<int>(buffer.size()), 0, 1, static_cast<void*>(object));
	if (size < 1 || size > static_cast<int>(buffer.size())) return false;
	out.assign(buffer.data(), static_cast<std::size_t>(size));
	return true;
}

auto ListOfOne(const std::string& item) -> std::string {
	std::string list = "JM";
	list.push_back(1);
	list.push_back(0);
	return list + item;
}

auto WithoutOwner(std::string item) -> std::string {
	constexpr std::size_t From = 5, Size = 32;
	if (item.size() >= From + Size + MinItem && Bits(item, 40, 4) == OwnerMark && Bits(item, 40 + 8 * static_cast<int>(Size), 4) == NoOwner) item.erase(From, Size);
	return item;
}

auto ReadPlace(const std::string& item, Place& place) -> bool {
	if (item.size() < MinItem || Bits(item, 40, 4) != NoOwner) return false;   // written in a way we do not know
	place = {Bits(item, 44, 3), Bits(item, 47, 4), Bits(item, 51, 4), Bits(item, 55, 4), Bits(item, 59, 3)};
	return true;
}

auto WritePlace(std::string& item, const Place& place) -> bool {
	if (item.size() < MinItem || Bits(item, 40, 4) != NoOwner || place.x < 0 || place.x > 15 || place.y < 0 || place.y > 15 || place.mode < 0 || place.mode > 7 || place.body < 0 || place.body > 15 || place.page < 0 || place.page > 7) return false;
	SetBits(item, 44, 3, place.mode);
	SetBits(item, 47, 4, place.body);
	SetBits(item, 51, 4, place.x);
	SetBits(item, 55, 4, place.y);
	SetBits(item, 59, 3, place.page);
	return true;
}

auto Comparable(std::string item) -> std::string {
	item = WithoutOwner(std::move(item));
	if (!WritePlace(item, {})) return item;
	// kept: identified, sockets, ear, start item, short form, ethereal, personalized, runeword
	std::uint32_t flags = 0;
	std::memcpy(&flags, item.data(), sizeof(flags));
	flags &= 0x05630810U;
	std::memcpy(item.data(), &flags, sizeof(flags));
	return item;
}

auto ListCount(const std::string& bytes) -> int {
	if (bytes.size() < 4 || bytes[0] != 'J' || bytes[1] != 'M') return -1;
	std::uint16_t count = 0;
	std::memcpy(&count, bytes.data() + 2, sizeof(count));
	return count;
}

auto Crc32(const char* data, std::size_t size) -> std::uint32_t {
	std::uint32_t crc = 0xFFFFFFFFU;
	for (std::size_t i = 0; i < size; ++i) {
		crc ^= static_cast<unsigned char>(data[i]);
		for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
	}
	return ~crc;
}

auto Hex(const std::string& bytes) -> std::string {
	std::string text;
	char        two[4];
	for (const char c : bytes) {
		std::snprintf(two, sizeof(two), "%02x", static_cast<unsigned char>(c));
		text += two;
	}
	return text;
}

}  // namespace SkItemBytes
