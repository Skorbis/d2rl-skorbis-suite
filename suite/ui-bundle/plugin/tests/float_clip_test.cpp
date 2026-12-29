// Offline tests of src/float_clip.h (a pretend memory) and src/float_own.h (where the own numbers stand). No game, no loader.
// Build: cmake ... -DSKORBIS_TESTS=ON, target float_clip_test; run it, exit code 0 = all good.
#include "../src/float_clip.h"
#include "../src/float_own.h"

#include <cstdio>
#include <map>
#include <vector>

static int Failed = 0, Checks = 0;
#define CHECK(x) do { ++Checks; if (!(x)) { ++Failed; std::printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static void Own() {
	constexpr float W = 2560, Unit = 1440.0f / 2160.0f;
	SkOwn::Side side;
	double now = 100;
	float  at = 0;
	const auto run = [&](double seconds, bool seen, float x, float shake) {   // 60 pictures a second
		float low = 1e9f, high = -1e9f;
		for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
			now += 1.0 / 60;
			at = side.Follow(seen, x + (i % 2 == 0 ? shake : -shake), W, Unit, now);
			low = std::fmin(low, at); high = std::fmax(high, at);
		}
		return high - low;
	};
	CHECK(run(2, true, W / 2, 30) == 0 && at == 0);              // no window: the middle, without a tremble
	(void)run(1, true, W / 2 - 387, 0);                          // the inventory opens
	CHECK(std::fabs(at + 387) < 1);
	CHECK(run(1, true, W / 2 - 387, 20) < 10);                   // walking there: 40 pixels to and fro become less than 10
	(void)run(0.5, false, 0, 0);                                 // the projection fails for a moment: he stays where he was
	CHECK(std::fabs(at + 387) < 21);                             // (the last place that was seen, with its tremble)
	(void)run(2, false, 0, 0);
	CHECK(std::fabs(at) < 1);                                    // for longer: the middle
	(void)run(1, true, W / 2 + 387, 0);                          // a window on the left
	CHECK(std::fabs(at - 387) < 1);
	(void)run(1, true, W / 2, 0);
	CHECK(std::fabs(at) < 1);
	now += 10;                                                   // nothing drawn for a while: at once in the right place
	CHECK(side.Follow(true, W / 2 - 387, W, Unit, now) == -387);
	CHECK(std::isfinite(side.Follow(true, NAN, W, Unit, now + 0.01)));
}

int main() {
	Own();
	static_assert(SkClip::GlobalRva == 0x34F0E50 && SkClip::ListAt == 0x1A80);   // as the disassembly of 3.4.95032 says
	constexpr std::uintptr_t Base = 0x140000000, Global = Base + 0x34F0E50, Holder = 0x20000000;
	std::map<std::uintptr_t, std::uintptr_t> memory;
	std::vector<std::uintptr_t>              asked;
	const auto ready = [&] {
		asked.clear();
		return SkClip::Ready(Base, [&](std::uintptr_t at, std::uintptr_t& value) {
			asked.push_back(at);
			const auto it = memory.find(at);
			if (it == memory.end()) return false;
			value = it->second;
			return true;
		});
	};
	CHECK(!ready() && asked.size() == 1 && asked[0] == Global);              // can not be read
	memory[Global] = 0;
	CHECK(!ready() && asked.size() == 1);                                    // null: nothing behind it is touched
	memory[Global] = Holder;
	CHECK(!ready() && asked.size() == 2 && asked[1] == Holder + 0x1A80);     // points to nothing that can be read
	memory[Holder + 0x1A80] = 0;
	CHECK(!ready());                                                         // the second pointer is null
	memory[Holder + 0x1A80] = 0x30000000;
	CHECK(ready() && asked.size() == 2);
	memory[Global] = 0;                                                      // it goes away again
	CHECK(!ready());
	std::printf("%d checks, %d failed\n", Checks, Failed);
	return Failed == 0 ? 0 : 1;
}
