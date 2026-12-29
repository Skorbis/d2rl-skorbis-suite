// Skorbis UI Bundle - Floating Numbers: is the game's list of things to draw there? (float_native.cpp, tests/float_clip_test.cpp)
//
// Around our numbers the list gets a clip as large as the screen, so that a smaller one the game left behind can not cut them off. The game's function that
// hands out the list (0xCEAED0) follows two pointers without looking at them:
//     mov rcx, [global]; mov rax, [rcx + 0x1A80]; mov byte [rax + 0x80], 1; mov rax, [rcx + 0x1A80]; mov rax, [rax + 0x2B0]; ret
// While one of them is null the call is an access violation, in every picture. So both are read first; then there is no clip in this picture.
#pragma once

#include <cstdint>

namespace SkClip {

inline constexpr std::uintptr_t DrawListRva = 0xCEAED0;
inline constexpr unsigned char  DrawListBytes[] {0x48,0x8b,0x0d,0x79,0x5f,0x80,0x02,0x48,0x8b,0x81,0x80,0x1a,0x00,0x00,0xc6,0x80,0x80,0x00,0x00,
	0x00,0x01,0x48,0x8b,0x81,0x80,0x1a,0x00,0x00,0x48,0x8b,0x80,0xb0,0x02,0x00,0x00,0xc3};

constexpr auto Number(const unsigned char* at) -> std::uint32_t { return at[0] | at[1] << 8 | at[2] << 16 | static_cast<std::uint32_t>(at[3]) << 24; }
// both places come out of the checked bytes, so they can not be wrong while those are right
inline constexpr std::uintptr_t GlobalRva = DrawListRva + 7 + Number(DrawListBytes + 3);   // the first instruction is 7 bytes long
inline constexpr std::uintptr_t ListAt    = Number(DrawListBytes + 10);

// read(address, value) = false when nothing can be read there; it must not fault
template <class Read> auto Ready(std::uintptr_t base, Read&& read) noexcept -> bool {
	std::uintptr_t holder = 0, list = 0;
	return read(base + GlobalRva, holder) && holder != 0 && read(holder + ListAt, list) && list != 0;
}

}  // namespace SkClip
