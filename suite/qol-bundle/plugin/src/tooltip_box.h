// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// Where the tooltip stands on the screen. The SDK has no service for it, so TooltipsPanel::Draw (0x880550 on D2R 3.4.95032) is wrapped through the loader
// (SDK function wrap, several plugins can do it): the game draws first, then the wrapper reads the boxes it made. Boxes as found by Wild Healer (Perfect Frame):
// vector of 0x2E8-byte entries at panel+0x168, count at +0x170, a box's {x, y, w, h} (int32, screen pixels) at +0x60, that of its header ("Currently Equipped")
// at +0x70 when the size at +0x30 > 0. Draw empties the list, the memory stays: box 0 has the place it was drawn at. Four byte checks; one differs = off.
#pragma once
#include "game_call.h"

#include <D2RLPlugin/mutations.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace SkTipPlace {

inline constexpr std::uint64_t DrawRva = 0x880550;
inline constexpr std::ptrdiff_t Boxes = 0x168, BoxCount = 0x170, BoxRect = 0x60, HeaderSize = 0x30, HeaderRect = 0x70;
struct Check { std::uint64_t rva; const std::uint8_t* bytes; std::uint32_t size; };
inline constexpr std::uint8_t C0[] {0x4C, 0x8B, 0xDC, 0x55, 0x53, 0x56, 0x57, 0x41, 0x55, 0x49, 0x8D, 0xAB, 0x78, 0xFD, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0x60};
// cmp [r15+0x170], r14 (box count) ... cmp byte [r15+0xA39], 0
inline constexpr std::uint8_t C1[] {0x4D, 0x39, 0xB7, 0x70, 0x01, 0x00, 0x00, 0x0F, 0x86, 0xBE, 0x00, 0x00, 0x00, 0x33, 0xF6, 0x41, 0x80, 0xBF, 0x39, 0x0A, 0x00, 0x00, 0x00};
// imul rcx, [rsp+0x40], 0x2E8 / add rcx, [rdi] / call box draw
inline constexpr std::uint8_t C2[] {0x48, 0x69, 0x4C, 0x24, 0x40, 0xE8, 0x02, 0x00, 0x00, 0x48, 0x03, 0x0F, 0xE8, 0x14, 0x9C, 0x05, 0x00};
// box draw: rect at +0x60..+0x6C
inline constexpr std::uint8_t C3[] {0x44, 0x8B, 0x4E, 0x6C, 0x44, 0x8B, 0x46, 0x68, 0x8B, 0x56, 0x64, 0x44, 0x03, 0xCA, 0x8B, 0x4E, 0x60, 0x44, 0x03, 0xC1};
inline constexpr Check Checks[] {{DrawRva, C0, sizeof(C0)}, {0x880B14, C1, sizeof(C1)}, {0x880BBB, C2, sizeof(C2)}, {0x8DA9D2, C3, sizeof(C3)}};

using DrawFn = void(__fastcall*)(void* panel);

template <typename T> auto Get(const std::uint8_t* p, std::ptrdiff_t off) noexcept -> T { T v {}; std::memcpy(&v, p + off, sizeof(v)); return v; }

struct Rect { std::int32_t l = 0, t = 0, r = 0, b = 0; };
struct List { const std::uint8_t* boxes = nullptr; std::uint64_t count = 0; };   // taken before the game draws

inline auto Before(const void* panel) noexcept -> List {
	const auto* const self = static_cast<const std::uint8_t*>(panel);
	return self != nullptr ? List {Get<const std::uint8_t*>(self, Boxes), Get<std::uint64_t>(self, BoxCount)} : List {};
}

// after the game drew: the first box with its header. false = there was no tooltip
inline auto First(const List& list, Rect& box) noexcept -> bool {
	if (list.boxes == nullptr || list.count == 0 || list.count > 16) return false;
	const auto rect = [&](std::ptrdiff_t at, Rect& s) {
		const std::int32_t w = Get<std::int32_t>(list.boxes, at + 8), h = Get<std::int32_t>(list.boxes, at + 12);
		s.l = Get<std::int32_t>(list.boxes, at); s.t = Get<std::int32_t>(list.boxes, at + 4); s.r = s.l + w; s.b = s.t + h;
		return w > 0 && h > 0;
	};
	Rect head;
	if (!rect(BoxRect, box)) return false;
	if (Get<std::uint64_t>(list.boxes, HeaderSize) > 0 && rect(HeaderRect, head)) {
		box.l = (std::min)(box.l, head.l); box.t = (std::min)(box.t, head.t); box.r = (std::max)(box.r, head.r); box.b = (std::max)(box.b, head.b);
	}
	return true;
}

struct Wrap { const D2RL::MutationService* service = nullptr; D2RL::Mutations::TransactionHandle transaction = D2RL::Mutations::InvalidTransactionHandle; };

inline auto Install(const D2RL::PluginContext* context, DrawFn wrapper, DrawFn& next, Wrap& wrap) noexcept -> const char* {
	using namespace D2RL::Mutations;
	if (context->QueryService(&wrap.service) != D2RL::ServiceQueryResult::Success || !D2RL::HasMutationServiceField(wrap.service, D2RL::MutationServiceRevertTransactionFieldEnd)) return "off: needs D2RLoader 1.4.2 or newer";
	// the entry has another plugin's wrap already when both bundles are there: fine, the loader calls one after the other
	for (const auto& c : Checks) if (c.rva == DrawRva ? !SkCall::May(context, c.rva, c.bytes, c.size) : !context->CheckExpectedBytes(c.rva, c.bytes, c.size)) return "off: the game code is different";
	if (wrap.service->beginTransaction(context, &wrap.transaction) != Result::Success) return "off: no transaction";
	const FunctionWrapRequest request {.structSize = FunctionWrapRequestSize, .flags = 0, .priority = 0, .reserved = 0, .functionRva = DrawRva, .expectedRevision = 0, .reserved2 = 0,
		.wrapper = reinterpret_cast<void*>(wrapper)};
	OperationHandle one = 0;
	CommitResult done {};
	done.structSize = CommitResultSize;
	if (wrap.service->stageFunctionWrap(context, wrap.transaction, &request, &one) != Result::Success || wrap.service->commit(context, wrap.transaction, &done) != Result::Success) {
		(void)wrap.service->cancelTransaction(context, wrap.transaction);
		wrap.transaction = InvalidTransactionHandle;
		return "off: the loader refused the wrap";
	}
	if (wrap.service->getFunctionWrapNext(context, wrap.transaction, one, reinterpret_cast<void**>(&next)) != Result::Success || next == nullptr) {
		(void)wrap.service->revertTransaction(context, wrap.transaction);
		wrap.transaction = InvalidTransactionHandle;
		return "off: the loader gave no way back to the game's function";
	}
	return "on";
}

inline void Remove(const D2RL::PluginContext* context, Wrap& wrap) noexcept {
	if (wrap.service != nullptr && wrap.transaction != D2RL::Mutations::InvalidTransactionHandle) (void)wrap.service->revertTransaction(context, wrap.transaction);
	wrap.transaction = D2RL::Mutations::InvalidTransactionHandle;
}

}  // namespace SkTipPlace
