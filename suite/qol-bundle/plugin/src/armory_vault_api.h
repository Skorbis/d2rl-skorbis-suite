// Skorbis QoL Bundle - "armory-vault" service: when everything is full, the Armory's Equip puts old worn gear into the vault of the Safeguards Bundle.
//
// The QoL Bundle publishes the service, and the vault hands its functions over there once every plugin is loaded. Never the other way round: the
// Safeguards Bundle already uses services of the QoL Bundle, and the loader refuses two plugins that depend on each other.
// All functions of the vault: the host's game thread only. An item is named by its number in this game (ItemInfo::runtimeId): handles belong to one
// plugin. "why" gets a reason without a full stop at its end, for the player ("one like it is in the vault"); it is always ended with a zero.
// Copied into each bundle by tools/sync_shared.py - change it only in shared/plugin.
#pragma once

#include <cstdint>

namespace SkArmoryVault {

inline constexpr const char*   ProviderId  = "skorbis-qol-bundle";
inline constexpr const char*   ServiceName = "armory-vault";
inline constexpr std::uint32_t Version     = 2;   // 2: "back" says more than yes and no

enum class Put : std::uint32_t {
	No      = 0,   // it is not in the vault. The caller looks where it is: worn as before, most likely
	In      = 1,   // it is in the vault and nowhere else
	Unknown = 2,   // nobody can see it now. It is not lost: the next start of the character finds out
};

enum class Back : std::uint8_t {
	No      = 0,   // for good: it stays in the vault, or nobody can see where it is. Asking again changes nothing
	Worn    = 1,   // he wears it, and it is not in the vault
	NotYet  = 2,   // its place is not free, or it can not be put on now. Later, when other pieces are back, it may work
	Unwhole = 3,   // he has it, but not all that was in its sockets came with it, and the game does not take it away again
};

struct Vault {
	std::uint32_t size;   // sizeof(Vault)
	// Does the vault take worn gear in this game?
	bool (__cdecl* may)(char* why, std::uint32_t room) noexcept;
	// Would it take this worn piece? Changes nothing.
	bool (__cdecl* check)(std::uint32_t item, char* why, std::uint32_t room) noexcept;
	// Takes it. In = done and written.
	Put (__cdecl* put)(std::uint32_t item, char* why, std::uint32_t room) noexcept;
	// The Equip is taken back: puts the piece with this old number on again, at its old place on the body. It has another number then.
	Back (__cdecl* back)(std::uint32_t item, char* why, std::uint32_t room) noexcept;
};

struct Table {
	std::uint32_t size;   // sizeof(Table) of the provider
	// The vault is there; nullptr = it goes away. Any thread, but not while a game runs.
	void (__cdecl* offer)(const Vault* vault) noexcept;
};

}  // namespace SkArmoryVault
