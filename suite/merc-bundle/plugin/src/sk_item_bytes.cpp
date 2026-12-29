// Skorbis shared plugin code - items as bytes (see sk_item_bytes.h). Copied into each bundle by tools/sync_shared.py.

#include "sk_item_bytes.h"

#include "game_call.h"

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
constexpr int           NoOwner     = 10;   // the 4 bits after the first 5 bytes, in every item the game writes. The first one on = 256 bits follow that say whose page it lies on

constexpr std::uint64_t ListCode    = 0x422AD3;    // lea rcx, [r15 + 0x1AA68]; mov rdx, r13; call: the look at the list for one item
constexpr std::uint64_t ListZero    = 0x483C27;    // mov [r14 + 0x1AA70], rsi: count = 0
constexpr unsigned char ListCodeBytes[] = {0x49, 0x8D, 0x8F, 0x68, 0xAA, 0x01, 0x00, 0x49, 0x8B, 0xD5, 0xE8};
constexpr unsigned char ListZeroBytes[] = {0x49, 0x89, 0xB6, 0x70, 0xAA, 0x01, 0x00};
constexpr std::size_t   ListAt      = 0x1AA68, CountAt = 0x1AA70, NumberSize = 16;
struct ListHead { std::uintptr_t first; std::uint64_t count, room; };   // room: its top bit means something else

// The memory of the game: a bad address is a "no", never a crash. No C++ objects in these two (__try)
auto ReadMemory(std::uintptr_t from, void* to, std::size_t size) noexcept -> bool {
#ifdef _WIN32
	if (from < 0x10000) return false;
	__try {
		std::memcpy(to, reinterpret_cast<const void*>(from), size);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
#else
	(void)from; (void)to; (void)size;
	return false;
#endif
}
auto WriteCountZero(std::uintptr_t game) noexcept -> bool {   // the only thing we ever write there: 8 bytes
#ifdef _WIN32
	__try {
		auto* const count = reinterpret_cast<volatile std::uint64_t*>(game + CountAt);
		*count = 0;
		return *count == 0;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
#else
	(void)game;
	return false;
#endif
}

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

auto Check(const D2RL::PluginContext* context) -> std::string {
	for (const GameCode* code : {&WriteItems, &ReadItems, &WriteItem}) {
		if (SkCall::May(context, code->rva, code->bytes)) continue;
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

auto LookAtList(const D2RL::PluginContext* context, void* game) -> NumberList {
	NumberList out;
	if (const auto look = SkCall::LookAt(context, ListCode, ListCodeBytes, sizeof(ListCodeBytes)); !look.same) {
		out.why = "the game's code at 0x422AD3 is not the one of build 3.4.95032" + (look.owner.empty() ? std::string() : ", changed by " + look.owner);
		return out;
	}
	out.good = true;
	if (game == nullptr) return out;
	const auto at = reinterpret_cast<std::uintptr_t>(game);
	ListHead   head {};
	char       number[NumberSize];
	// count 0 = nothing to empty, wherever the pointer goes
	const bool readable = ReadMemory(at + ListAt, &head, sizeof(head));
	const bool list     = readable && head.count < 1'000'000 && head.count <= (head.room & ~(std::uint64_t {1} << 63))
		&& (head.count == 0 || (ReadMemory(head.first, number, sizeof(number)) && ReadMemory(head.first + (head.count - 1) * NumberSize, number, sizeof(number))));
	out.count = readable ? head.count : 0;
	if (list) return out;
	char text[128];
	std::snprintf(text, sizeof(text), "no list of item numbers in the game object: pointer 0x%llX, count %llu, room 0x%llX", static_cast<unsigned long long>(head.first), static_cast<unsigned long long>(head.count),
		static_cast<unsigned long long>(head.room));
	out.good = false;
	out.why  = readable ? text : "the game object can not be read";
	return out;
}

auto ListWitness(const D2RL::PluginContext* context) -> std::string {
	const auto look = SkCall::LookAt(context, ListZero, ListZeroBytes, sizeof(ListZeroBytes));
	return look.same ? "as in build 3.4.95032" : "changed" + (look.owner.empty() ? std::string() : " by " + look.owner);
}

auto MakeUnitItems(const D2RL::PluginContext* context, void* game, void* unit, const std::string& bytes, std::uint32_t version) -> Making {
	Making out;
	out.why = game == nullptr || unit == nullptr ? "there is no game" : Check(context);
	if (!out.why.empty()) return out;
	out.list    = LookAtList(context, game);
	out.emptied = out.list.good && (out.list.count == 0 || WriteCountZero(reinterpret_cast<std::uintptr_t>(game)));
	out.result  = ReadUnitItems(context, game, unit, bytes, &out.used, version);
	return out;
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
	if (item.size() < From + Size + MinItem || (item[From] & 1) == 0) return item;   // bit 40 off = no owner
	std::string plain = item;
	plain.erase(From, Size);                             // the 256 bits begin one bit later: what is left over in bit 40 is the last bit of the owner
	plain[From] = static_cast<char>(plain[From] & ~1);   // and off is how the game writes it
	Place place;
	return ReadPlace(plain, place) && place.mode == ModeStored && place.page == PagePlugin ? plain : item;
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

auto SameButShop(const std::string& stored, const std::string& now, std::uint32_t filled) -> bool {
	constexpr unsigned char Shop = 0x20;                    // of an item's byte 1
	const std::string       a = Comparable(stored), b = Comparable(now);
	if (a.size() != b.size()) return false;
	std::uint32_t taken = 0;
	for (std::size_t i = 0; i < a.size(); ++i) {
		const auto was = static_cast<unsigned char>(a[i]), is = static_cast<unsigned char>(b[i]);
		if (was != is && ((was ^ is) != Shop || (was & Shop) == 0 || ++taken > 1 + filled)) return false;
	}
	return true;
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
