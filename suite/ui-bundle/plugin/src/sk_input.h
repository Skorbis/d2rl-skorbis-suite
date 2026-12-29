// Skorbis shared code (shared/plugin, copied into each bundle by tools/sync_shared.py - edit it in shared/ only).
// Mouse, wheel and typing for the windows of a plugin (sk_input.cpp).
//
// D2RLoader 1.4.2+: the SDK's input listener and text session. Older loaders: a subclass of the game window's procedure, only
// when SkInputInit was asked for it (windowHookFallback) - the Skorbis UI Bundle yes, the Skorbis Safeguards Bundle no.
#pragma once

#include <cstdint>
#include <string>

#include <D2RLPlugin/api.h>

enum class SkIn : int {
	LDown, LUp, RDown, RUp, Move,
	Wheel,     // arg = steps, positive = up, never 0
	Char,      // arg = the character
	KeyDown,   // arg = virtual-key code; while a text box of ours has the keys only Backspace, Return, Escape, ... come
	KeyUp,
	TextLost,  // the game or another plugin took the keys: stop typing
};
struct SkInput {
	SkIn kind;
	long x, y;   // game window client pixels (mouse and wheel)
	int  arg;
	bool left;   // Move: the left button is held
	bool own;    // the tab click we made ourselves (SkOwnClick)
	bool ctrl = false;   // mouse: Ctrl was held when it happened (asked later it can be up again after a quick click)
	bool shift = false;  // the same for Shift
};
using SkInputHandler = bool (*)(const SkInput& in) noexcept;   // true = the game does not get the event
using SkTextWanted = bool (*)() noexcept;                      // true = a box of this module is being typed in
// true = the SDK input listener + text session are there (D2RLoader 1.4.2+). windowHookFallback: on older loaders subclass the
// game window instead (SkInputAdd then still works); false = no input at all on older loaders.
auto SkInputInit(const D2RL::PluginContext* context, bool windowHookFallback) noexcept -> bool;
auto SkInputAdd(SkInputHandler handler, SkTextWanted wanted) noexcept -> bool;   // starts watching on first use
void SkTextSync() noexcept;   // UI thread: opens / closes the text session to match SkTextWanted; cheap, call it often
void SkOwnClick(long x, long y) noexcept;   // before our own SendInput click: the next press at this client point is ours
auto SkInputStatus() noexcept -> std::string;
constexpr std::uintptr_t SkOwnClickTag = 0x534B4F52;   // "SKOR" in the SendInput extra info of our own click
void SkWndUnload() noexcept;   // also gives the game its GetCursorPos back
// The game reads the REAL cursor (GetCursorPos) for item hover - window messages don't move it. SkCursorFilter gets the cursor in
// game-window client pixels and may change it (true = changed); the game then sees that point instead. One filter, set by a module.
using SkCursorFilter = bool (*)(long& x, long& y) noexcept;
auto SkCursorHook(SkCursorFilter filter) noexcept -> int;   // patches the game's GetCursorPos import slots; returns how many
auto SkCursorStatus() noexcept -> std::string;
