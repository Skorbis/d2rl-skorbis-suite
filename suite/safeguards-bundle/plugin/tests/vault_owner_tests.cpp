// Offline tests of ../src/sk_item_bytes.cpp: an item on a plugin's page carries 256 bits that say whose page it is (sk_item_bytes.h). Without them it must be the same item,
// whoever holds the page, else the vault can not read it and has no copy of it. The charm and the three numbers are real ones (3.4.95032, loader 1.4.2-beta).
#include "../src/sk_item_bytes.h"

#include <cstdio>
#include <random>

namespace {
auto Bytes(const char* hex) -> std::string {
	std::string out;
	for (; hex[0] != 0; hex += 2) {
		unsigned value = 0;
		(void)std::sscanf(hex, "%2x", &value);
		out.push_back(static_cast<char>(value));
	}
	return out;
}
// What the loader makes of an item on a plugin's page: the bit after the first 5 bytes on, then the 256 bits of the owner, then the item goes on one bit later.
auto Owned(const std::string& item, const std::string& owner) -> std::string {
	std::string out = item.substr(0, 5);
	int carry = 1;
	for (const char one : owner) { const int v = static_cast<unsigned char>(one); out.push_back(static_cast<char>((v << 1 | carry) & 0xFF)); carry = v >> 7; }
	out.push_back(static_cast<char>((item[5] & ~1) | carry));
	return out + item.substr(6);
}
}  // namespace

int main() {
	using namespace SkItemBytes;
	int checked = 0, failed = 0;
	const auto check = [&](bool good, const char* what) { ++checked; if (!good) { ++failed; std::printf("%s\n", what); } };
	const std::string head = Bytes("1000880006"), rest = Bytes("0a00b82026000000008c2fac06ac4c8b5b097050aa5ca5505af090b4d67300104604405901100405d03706c0da0560692920c8ff3f");
	const std::string ui = Bytes("87ddef70577c6085ec6fdbe15868595776a705380249af4a3d4703bbdb2e1a48"), qol = Bytes("0a2c22722b7404fa4822b4385d0e373731b2e14cd41dd7e3523f3439575be732"), his = Bytes("4de1439f42147475145cfe69436aa34ec602b167a1174de514a3447329fc54b9");
	const std::string plain = head + rest;
	check(Owned(plain, ui).substr(5, 32) == Bytes("0fbbdfe1aef8c00ad9dfb6c3b1d0b2aeec4e0b7004925e957a8e0676b75d3490") && Owned(plain, qol).substr(5, 33) == Bytes("155844e456e808f491446871ba1c6e6e6264c399a83baec7a57e6872aeb6ce650a")
		&& Owned(plain, his).substr(5, 33) == Bytes("9bc2873e8528e8ea28b8fcd386d4469d8c0562cf422f9aca294689e652f8a9720b"), "written as the loader wrote them");
	for (const auto& owner : {ui, qol, his}) {
		const std::string item = Owned(plain, owner);
		Place place;
		check(owner.size() == 32 && WithoutOwner(item) == plain, "the owner comes out");
		check(ReadPlace(WithoutOwner(item), place) && place.mode == ModeStored && place.page == PagePlugin && place.x == 0 && place.y == 0, "the place is read");
		check(!ReadPlace(item, place), "with the owner in it the place is not read");
		check(Comparable(item) == Comparable(plain), "the same item, whoever holds the page");
	}
	check(Comparable(Owned(plain, ui)) == Comparable(Owned(plain, qol)) && Comparable(Owned(plain, his)) == Comparable(plain), "the page changed hands: the same item");
	std::mt19937 dice(5);
	for (int i = 0; i < 20000; ++i) {
		std::string owner(32, '\0');
		for (auto& one : owner) one = static_cast<char>(dice() & 0xFF);
		check(WithoutOwner(Owned(plain, owner)) == plain, "any owner");
	}
	for (int page = 0; page < 8; ++page) for (int x = 0; x < 16; ++x) for (int mode = 0; mode < 3; ++mode) {   // items without an owner: never a byte taken out, whatever comes behind their place
		std::string item = plain;
		check(WritePlace(item, {mode, 0, x, 15 - x, page}), "a place is written");
		for (int i = 0; i < 200; ++i) {
			for (std::size_t at = 8; at < item.size(); ++at) item[at] = static_cast<char>(dice() & 0xFF);
			check(WithoutOwner(item) == item, "an item without an owner stays as it is");
		}
	}
	check(WithoutOwner(Owned(plain, qol).substr(0, 38)) == Owned(plain, qol).substr(0, 38) && WithoutOwner("").empty(), "too short");
	std::printf("%d checks, %d failed\n", checked, failed);
	return failed == 0 ? 0 : 1;
}
