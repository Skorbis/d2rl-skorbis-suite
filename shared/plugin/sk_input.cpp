// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// Mouse, wheel and typing, shared by the windows of one plugin (UI Bundle: stat book, stash search; Safeguards Bundle: the
// Extensions tab).
//
// D2RLoader 1.4.2+ (SDK 0.6.0): ONE input listener (stage First) per plugin for all its windows, and a text session while a box
// of ours is typed in (SkTextSync compares what the windows want with what is open). No hook. The loader ends the session when
// the window loses the focus; a box that is still typed in gets a new one when the focus is back.
// Older loaders, only when SkInputInit was asked for it (windowHookFallback): own hook (no engine hook, no RVA),
// SetWindowLongPtrW on the game's top window - their InputService has key listeners only. One subclass per plugin; at unload
// the old procedure goes back only while ours is still the top one (else another subclass sits on ours - the game window is
// closing anyway).
// Both ways give the windows the same SkInput events; a handler returning true keeps the event from the game.
//
// Cursor filter: the game reads the real cursor with GetCursorPos for its item hover (a swallowed or changed
// WM_MOUSEMOVE does not stop the stash item tooltip under our lists - tested in game). The SDK has no way to block that hover,
// so the game image's own GetCursorPos pointers (its import slots, found at runtime by their VALUE, no game RVA) point at
// FilteredGetCursorPos. Our DLL's own GetCursorPos calls go through our own imports and are not filtered. Unload puts them back.

#include "sk_input.h"

#include <D2RLPlugin/input.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>

namespace {

#ifdef _WIN32
struct Handler { SkInputHandler fn; SkTextWanted wanted; };
std::array<Handler, 4> Handlers {};
WNDPROC GameProc = nullptr;
HWND    GameWindow = nullptr;

auto Dispatch(const SkInput& in) noexcept -> bool {
	for (const auto& h : Handlers) {
		if (h.fn != nullptr && h.fn(in)) return true;
	}
	return false;
}

// ---- D2RLoader 1.4.2+: input listener + text session (everything here runs on the UI thread) -----------------------------
using Clock = std::chrono::steady_clock;
const D2RL::PluginContext*     Ctx = nullptr;
const D2RL::InputService*      Input = nullptr;   // set only when it has the 0.6.0 functions
D2RL::Input::ListenerHandle    Listener = D2RL::Input::InvalidListenerHandle;
D2RL::Input::TextSessionHandle Session = D2RL::Input::InvalidTextSessionHandle;
bool WindowHookAllowed = false;   // SkInputInit: may the game window be subclassed on older loaders
Clock::time_point RetryAt {}, OwnClickAt {};
long OwnX = 0, OwnY = 0;
bool LeftHeld = false, LeftOwn = false;
std::atomic<unsigned> Seen {0}, Kept {0}, SessionsOpened {0}, SessionsEnded {0}, SessionsRefused {0};
std::atomic<unsigned> LastRefusal {0};

auto TextIsWanted() noexcept -> bool {
	for (const auto& h : Handlers) if (h.fn != nullptr && h.wanted != nullptr && h.wanted()) return true;
	return false;
}

void __cdecl OnText(const D2RL::PluginContext*, const D2RL::Input::TextEvent* e, void*) noexcept {
	if (e == nullptr) return;
	switch (e->kind) {
		case D2RL::Input::TextEventKind::Character: (void)Dispatch({SkIn::Char, 0, 0, static_cast<int>(e->codePoint), false, false}); break;
		case D2RL::Input::TextEventKind::EditKey:   (void)Dispatch({SkIn::KeyDown, 0, 0, static_cast<int>(e->virtualKey), false, false}); break;
		case D2RL::Input::TextEventKind::Ended:
			Session = D2RL::Input::InvalidTextSessionHandle;
			SessionsEnded.fetch_add(1, std::memory_order_relaxed);
			// focus lost: the box stays typed in, SkTextSync opens a new session when the window is back
			if (e->endReason != D2RL::Input::TextSessionEndReason::FocusLost) (void)Dispatch({SkIn::TextLost, 0, 0, 0, false, false});
			break;
		default: break;   // composition texts: the result comes as characters
	}
}

// the left button really is down (a release outside the game window may not reach us)
auto LeftDown() noexcept -> bool {
	return LeftHeld && (GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) != 0 ? VK_RBUTTON : VK_LBUTTON) & 0x8000) != 0;
}

auto __cdecl OnInputEvent(const D2RL::PluginContext*, D2RL::Input::InputEvent* e, void*) noexcept -> D2RL::Input::InputEventResult {
	using K = D2RL::Input::InputEventKind;
	using B = D2RL::Input::MouseButton;
	if (e == nullptr) return D2RL::Input::InputEventResult::Native;
	const bool up = e->kind == K::Up || e->kind == K::Cancel;
	SkInput in {SkIn::Move, e->pointerX, e->pointerY, 0, false, false};
	in.ctrl = (e->modifiers & (static_cast<std::uint32_t>(D2RL::Input::ModifierState::LeftControl) | static_cast<std::uint32_t>(D2RL::Input::ModifierState::RightControl))) != 0;
	// the event has the loader's copy of the keys, which is one update old: a Shift that went down in the same moment is only in the second one
	in.shift = (e->modifiers & (static_cast<std::uint32_t>(D2RL::Input::ModifierState::LeftShift) | static_cast<std::uint32_t>(D2RL::Input::ModifierState::RightShift))) != 0
		|| (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
	if (e->device == D2RL::Input::InputDevice::Keyboard) {
		if (!up) {
			SkTextSync();   // back from another window: the session opens before this key's character comes
			if (Session != D2RL::Input::InvalidTextSessionHandle) return D2RL::Input::InputEventResult::Native;
		}
		in.kind = up ? SkIn::KeyUp : SkIn::KeyDown;
		in.arg = static_cast<int>(e->code);
	} else if (e->kind == K::Move) {
		in.left = LeftDown();
	} else if (e->kind == K::Wheel) {
		if (e->wheelSteps == 0) return D2RL::Input::InputEventResult::Native;
		in.kind = SkIn::Wheel;
		in.arg = e->wheelSteps;
	} else if (e->code == static_cast<std::uint32_t>(B::Left)) {
		in.kind = up ? SkIn::LUp : SkIn::LDown;
		if (!up) {
			// the click SkOwnClick announced: the SDK event has no extra info, so it is known by place and time
			LeftOwn = std::abs(e->pointerX - OwnX) <= 4 && std::abs(e->pointerY - OwnY) <= 4 && Clock::now() - OwnClickAt < std::chrono::milliseconds(500);
			OwnClickAt = {};
		}
		LeftHeld = !up;
		in.own = LeftOwn;
		if (up) LeftOwn = false;
	} else if (e->code == static_cast<std::uint32_t>(B::Right)) {
		in.kind = up ? SkIn::RUp : SkIn::RDown;
	} else return D2RL::Input::InputEventResult::Native;
	Seen.fetch_add(1, std::memory_order_relaxed);
	const bool ours = Dispatch(in);
	if (ours) Kept.fetch_add(1, std::memory_order_relaxed);
	if (in.kind == SkIn::LDown) SkTextSync();   // a press that starts typing gets the very next key
	return ours ? D2RL::Input::InputEventResult::Consume : D2RL::Input::InputEventResult::Native;
}

// ---- older loaders: the game window's procedure --------------------------------------------------------------------------
LRESULT CALLBACK WindowProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
	SkInput in {SkIn::Move, static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)), 0, false, false};
	in.ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;   // as it was for this message
	in.shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
	bool known = true;
	switch (m) {
		case WM_MOUSEMOVE:   in.left = (wp & MK_LBUTTON) != 0; break;
		case WM_LBUTTONDOWN: in.kind = SkIn::LDown; break;
		case WM_LBUTTONUP:   in.kind = SkIn::LUp; break;
		case WM_RBUTTONDOWN: in.kind = SkIn::RDown; break;
		case WM_RBUTTONUP:   in.kind = SkIn::RUp; break;
		case WM_MOUSEWHEEL: {
			const int d = static_cast<short>(HIWORD(wp));
			in.kind = SkIn::Wheel;
			in.arg = d / WHEEL_DELTA != 0 ? d / WHEEL_DELTA : d > 0 ? 1 : -1;
			POINT p {in.x, in.y};
			known = ScreenToClient(w, &p) != FALSE;
			in.x = p.x; in.y = p.y;
			break;
		}
		case WM_CHAR:    in.kind = SkIn::Char;    in.arg = static_cast<int>(wp); break;
		case WM_KEYDOWN: in.kind = SkIn::KeyDown; in.arg = static_cast<int>(wp); break;
		case WM_KEYUP:   in.kind = SkIn::KeyUp;   in.arg = static_cast<int>(wp); break;
		default: known = false; break;
	}
	if (known && (in.kind == SkIn::LDown || in.kind == SkIn::LUp)) in.own = GetMessageExtraInfo() == static_cast<LPARAM>(SkOwnClickTag);
	if (known && Dispatch(in)) return 0;
	return CallWindowProcW(GameProc, w, m, wp, lp);
}

using GetCursorPosFn = BOOL(WINAPI*)(LPPOINT);
GetCursorPosFn               RealGetCursorPos = nullptr;
std::atomic<SkCursorFilter>  CursorFilter {nullptr};
std::vector<std::uintptr_t*> CursorSlots;
std::atomic<std::uint64_t>   CursorCalls {0}, CursorChanged {0};
std::string                  CursorState = "not started";

BOOL WINAPI FilteredGetCursorPos(LPPOINT p) {
	if (RealGetCursorPos == nullptr || !RealGetCursorPos(p)) return FALSE;
	CursorCalls.fetch_add(1, std::memory_order_relaxed);
	const SkCursorFilter f = CursorFilter.load();
	if (f == nullptr || GameWindow == nullptr || p == nullptr) return TRUE;
	POINT c = *p;
	if (!ScreenToClient(GameWindow, &c)) return TRUE;
	long x = c.x, y = c.y;
	if (!f(x, y)) return TRUE;
	c.x = x; c.y = y;
	if (ClientToScreen(GameWindow, &c)) { *p = c; CursorChanged.fetch_add(1, std::memory_order_relaxed); }
	return TRUE;
}

auto ReadableData(const MEMORY_BASIC_INFORMATION& m) -> bool {
	if (m.State != MEM_COMMIT || (m.Protect & PAGE_GUARD) != 0 || (m.Protect & PAGE_NOACCESS) != 0) return false;
	// data pages only (import slots, function pointer variables) - never patch code bytes that only happen to match
	return (m.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY)) != 0;
}

BOOL CALLBACK FindGameWindow(HWND w, LPARAM found) {
	DWORD pid = 0;
	GetWindowThreadProcessId(w, &pid);
	if (pid != GetCurrentProcessId() || !IsWindowVisible(w) || GetWindow(w, GW_OWNER) != nullptr) return TRUE;
	auto* best = reinterpret_cast<HWND*>(found);
	RECT a {}, b {};
	GetWindowRect(w, &a);
	if (*best != nullptr) GetWindowRect(*best, &b);
	if (*best == nullptr || (a.right - a.left) * (a.bottom - a.top) > (b.right - b.left) * (b.bottom - b.top)) *best = w;
	return TRUE;
}
#endif

}  // namespace

auto SkInputInit(const D2RL::PluginContext* context, bool windowHookFallback) noexcept -> bool {
#ifdef _WIN32
	Ctx = context;
	WindowHookAllowed = windowHookFallback;
	const D2RL::InputService* svc = nullptr;
	if (context->QueryService(&svc) == D2RL::ServiceQueryResult::Success && D2RL::HasInputServiceField(svc, D2RL::InputServiceRegisterInputListenerFieldEnd)
		&& D2RL::HasInputServiceField(svc, D2RL::InputServiceEndTextSessionFieldEnd)) Input = svc;
	return Input != nullptr;
#else
	(void)context; (void)windowHookFallback;
	return false;
#endif
}

auto SkInputAdd(SkInputHandler handler, SkTextWanted wanted) noexcept -> bool {
#ifdef _WIN32
	bool placed = false;
	for (auto& h : Handlers) {
		if (h.fn == handler) { placed = true; break; }
	}
	if (!placed) {
		for (auto& h : Handlers) {
			if (h.fn == nullptr) { h = {handler, wanted}; placed = true; break; }
		}
	}
	if (GameWindow == nullptr) EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&GameWindow));   // the cursor filter needs it too
	if (Input != nullptr && Listener == D2RL::Input::InvalidListenerHandle && GameProc == nullptr) {
		D2RL::Input::InputListenerRegistration reg {};
		reg.structSize = D2RL::Input::InputListenerRegistrationSize;
		reg.stage = D2RL::Input::InputStage::First;
		reg.devices = static_cast<std::uint32_t>(D2RL::Input::InputDeviceMask::Keyboard) | static_cast<std::uint32_t>(D2RL::Input::InputDeviceMask::Mouse);
		reg.events = static_cast<std::uint32_t>(D2RL::Input::InputEventMask::Key) | static_cast<std::uint32_t>(D2RL::Input::InputEventMask::MouseButton)
			| static_cast<std::uint32_t>(D2RL::Input::InputEventMask::MouseMove) | static_cast<std::uint32_t>(D2RL::Input::InputEventMask::Wheel);
		reg.callback = OnInputEvent;
		const auto r = Input->registerInputListener(Ctx, &reg, &Listener);
		if (r != D2RL::Input::Result::Success) {
			Listener = D2RL::Input::InvalidListenerHandle;
			Input = nullptr;   // the window procedure takes over
			Ctx->LogInfo(("Skorbis input: the input listener was refused (" + std::to_string(static_cast<unsigned>(r))
				+ (WindowHookAllowed ? ") - the window procedure is used." : ") - no mouse or keys for our windows.")).c_str());
		}
	}
	if (Listener != D2RL::Input::InvalidListenerHandle) return placed;
	if (!WindowHookAllowed) return false;
	if (GameProc == nullptr && GameWindow != nullptr)
		GameProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(GameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(WindowProc)));
	return placed && GameProc != nullptr;
#else
	(void)handler; (void)wanted;
	return false;
#endif
}

void SkTextSync() noexcept {
#ifdef _WIN32
	if (Listener == D2RL::Input::InvalidListenerHandle) return;
	const bool wanted = TextIsWanted(), open = Session != D2RL::Input::InvalidTextSessionHandle;
	if (wanted == open) return;
	if (!wanted) {
		(void)Input->endTextSession(Ctx, Session);
		Session = D2RL::Input::InvalidTextSessionHandle;
		return;
	}
	if (Clock::now() < RetryAt) return;
	D2RL::Input::TextSessionRegistration reg {};
	reg.structSize = D2RL::Input::TextSessionRegistrationSize;
	reg.callback = OnText;
	const auto r = Input->beginTextSession(Ctx, &reg, &Session);
	if (r == D2RL::Input::Result::Success) { RetryAt = {}; SessionsOpened.fetch_add(1, std::memory_order_relaxed); return; }
	Session = D2RL::Input::InvalidTextSessionHandle;
	if (r == D2RL::Input::Result::Unavailable) return;   // the window has no focus: next call
	SessionsRefused.fetch_add(1, std::memory_order_relaxed);
	LastRefusal.store(static_cast<unsigned>(r));
	RetryAt = Clock::now() + std::chrono::milliseconds(250);
	(void)Dispatch({SkIn::TextLost, 0, 0, 0, false, false});   // a game text box or another plugin has the keys
#endif
}

void SkOwnClick(long x, long y) noexcept {
#ifdef _WIN32
	OwnX = x; OwnY = y; OwnClickAt = Clock::now();
#else
	(void)x; (void)y;
#endif
}

auto SkInputStatus() noexcept -> std::string {
#ifdef _WIN32
	if (Listener == D2RL::Input::InvalidListenerHandle) return GameProc != nullptr ? "input: window procedure" : "input: not watched yet";
	char s[240];
	std::snprintf(s, sizeof(s), "input: SDK listener, %u events, %u kept; text sessions: %u opened, %u ended by the loader, %u refused (last %u), %s", Seen.load(), Kept.load(),
		SessionsOpened.load(), SessionsEnded.load(), SessionsRefused.load(), LastRefusal.load(), Session != D2RL::Input::InvalidTextSessionHandle ? "one open" : "none open");
	return s;
#else
	return {};
#endif
}

auto SkCursorHook(SkCursorFilter filter) noexcept -> int {
#ifdef _WIN32
	CursorFilter.store(filter);
	if (!CursorSlots.empty()) return static_cast<int>(CursorSlots.size());
	HMODULE user = GetModuleHandleW(L"user32.dll");
	RealGetCursorPos = user != nullptr ? reinterpret_cast<GetCursorPosFn>(GetProcAddress(user, "GetCursorPos")) : nullptr;
	const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
	if (RealGetCursorPos == nullptr || base == 0) { CursorState = "GetCursorPos or the game image not found"; return 0; }
	const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
	const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + static_cast<std::uintptr_t>(dos->e_lfanew));
	const std::uintptr_t end = base + nt->OptionalHeader.SizeOfImage;
	const auto want = reinterpret_cast<std::uintptr_t>(RealGetCursorPos);
	int scanned = 0;
	for (std::uintptr_t a = base; a < end;) {
		MEMORY_BASIC_INFORMATION m {};
		if (VirtualQuery(reinterpret_cast<const void*>(a), &m, sizeof(m)) != sizeof(m)) break;
		const auto r0 = reinterpret_cast<std::uintptr_t>(m.BaseAddress), r1 = (std::min)(end, r0 + m.RegionSize);
		if (ReadableData(m)) {
			++scanned;
			for (auto q = (a + 7) & ~std::uintptr_t {7}; q + 8 <= r1; q += 8)
				if (*reinterpret_cast<const std::uintptr_t*>(q) == want) CursorSlots.push_back(reinterpret_cast<std::uintptr_t*>(q));
		}
		a = r1 > a ? r1 : a + 0x1000;
	}
	int patched = 0;
	for (auto* slot : CursorSlots) {
		DWORD old = 0;
		if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) continue;
		*slot = reinterpret_cast<std::uintptr_t>(&FilteredGetCursorPos);
		VirtualProtect(slot, sizeof(*slot), old, &old);
		++patched;
	}
	char s[200];
	std::snprintf(s, sizeof(s), "%d of %zu GetCursorPos slot(s) in the game image filtered (%d data regions scanned)", patched, CursorSlots.size(), scanned);
	CursorState = s;
	return patched;
#else
	(void)filter;
	return 0;
#endif
}

auto SkCursorStatus() noexcept -> std::string {
	char s[300];
	std::snprintf(s, sizeof(s), "cursor filter: %s; calls %llu, changed %llu", CursorState.c_str(), static_cast<unsigned long long>(CursorCalls.load()),
		static_cast<unsigned long long>(CursorChanged.load()));
	return s;
}

void SkWndUnload() noexcept {
#ifdef _WIN32
	CursorFilter.store(nullptr);
	for (auto* slot : CursorSlots) {
		DWORD old = 0;
		if (*slot != reinterpret_cast<std::uintptr_t>(&FilteredGetCursorPos) || !VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) continue;
		*slot = reinterpret_cast<std::uintptr_t>(RealGetCursorPos);
		VirtualProtect(slot, sizeof(*slot), old, &old);
	}
	CursorSlots.clear();
	// give the game window its own procedure back before the DLL goes away - only while ours is still the top one (another
	// subclass on top of ours would then call into nothing; the game window is being closed anyway)
	if (GameProc != nullptr && GameWindow != nullptr
		&& GetWindowLongPtrW(GameWindow, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(WindowProc))
		SetWindowLongPtrW(GameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(GameProc));
	GameProc = nullptr;
	// the loader closes an open text session itself (endTextSession is for the UI thread only)
	if (Listener != D2RL::Input::InvalidListenerHandle) (void)Input->unregisterListener(Ctx, Listener);
	Listener = D2RL::Input::InvalidListenerHandle;
	Handlers.fill({});
#endif
}
