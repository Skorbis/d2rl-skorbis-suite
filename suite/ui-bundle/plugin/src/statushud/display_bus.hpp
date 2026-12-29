// Status HUD - the list of shown entries between the tracker (game thread) and the renderer (UI thread).
// From Buff HUD 1.1.0 by MindH1ve, MIT - licenses/LICENSE-BuffHUD.txt.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace BuffPanel::Core {

inline constexpr std::size_t MaximumPublishedBuffs = 64;
inline constexpr std::size_t MaximumDisplayedBuffs = 32;   // 8 x 4
inline constexpr std::int32_t NoSourceSkillId = -1;
inline constexpr std::uint16_t AutoIconFrame = 0xFFFFu;


enum class BuffDisplayMode : std::uint8_t {
    Timer = 0,
    Resource = 1,
};

enum class BuffIconAtlas : std::uint8_t {
    Auto = 0,
    Amazon,
    Sorceress,
    Necromancer,
    Paladin,
    Barbarian,
    Druid,
    Assassin,
    Warlock,
    State,    // effects without a skill: shrines, potions (icons st_<look>_NN, tools/gen_shrine_icons.py)
    Global,
};

struct BuffDisplayEntry final {
    std::uint64_t key{};
    std::int32_t sourceSkillId{NoSourceSkillId};
    BuffIconAtlas iconAtlas{BuffIconAtlas::Auto};
    std::uint16_t iconFrame{AutoIconFrame};
    BuffDisplayMode displayMode{BuffDisplayMode::Timer};
    std::uint32_t expireGameFrame{};
    std::int32_t valueStatId{};
    std::int32_t maxStatId{};
    std::int32_t currentValue{};
    std::int32_t maximumValue{};
    std::uint16_t stacks{1};
    std::uint8_t showStacks{};   // 1 = show stacks as the corner number (Frenzy, charges)
    std::int16_t priority{};
    std::uint64_t sequence{};
    std::uint32_t stateId{};   // the game state
    std::int32_t skillLevel{}; // level it was cast at (state list +0x2C, else the caster's level at that moment), 0 = unknown
    std::uint8_t itemProc{};   // 1 = a chance-to-cast proc: the level on the list was not yours at that moment
    std::uint8_t category{};   // 0 buff, 1 aura (no timer), 2 debuff (curse / enemy aura, red icon)
    std::uint8_t sourceKind{}; // 0 own (player), 1 own via item (player has no level in it), 2 a monster
                               // (mercenary / summon / spirit for auras, enemy for debuffs), 3 another player, 4 unknown
    std::uint32_t ownerId{};   // unit id of the unit that made the state
    std::uint8_t ownerMerc{};  // 1 = that unit is a mercenary (any of them, with several mercenaries too)
};

inline constexpr std::uint8_t BuffCategoryBuff = 0;
inline constexpr std::uint8_t BuffCategoryAura = 1;
inline constexpr std::uint8_t BuffCategoryDebuff = 2;

struct BuffDisplaySnapshot final {
    std::array<BuffDisplayEntry, MaximumPublishedBuffs> entries{};
    std::size_t count{};
    std::uint64_t revision{};
    std::uint64_t sessionGeneration{};
    std::uint32_t currentGameFrame{};
    bool hasGameFrame{};
};

class BuffDisplayBus final {
public:
    BuffDisplayBus() = default;
    BuffDisplayBus(const BuffDisplayBus&) = delete;
    BuffDisplayBus& operator=(const BuffDisplayBus&) = delete;

    // key must be stable and non-zero. Upserting an existing key preserves its
    // sequence so refreshes do not reorder an already-visible buff.
    [[nodiscard]] bool Upsert(BuffDisplayEntry entry) noexcept;
    [[nodiscard]] bool Remove(std::uint64_t key) noexcept;

    // Gameplay systems publish D2's authoritative 25-Hz frame counter here.
    // BuffHud never invents a gameplay clock. sessionGeneration=0 is rejected.
    void PublishGameFrame(std::uint64_t sessionGeneration, std::uint32_t frame) noexcept;
    void BeginSession(std::uint64_t sessionGeneration) noexcept;
    void EndSession(std::uint64_t sessionGeneration = 0) noexcept;

    [[nodiscard]] BuffDisplaySnapshot Snapshot() const noexcept;

private:
    mutable std::mutex mutex_;
    std::array<BuffDisplayEntry, MaximumPublishedBuffs> entries_{};
    std::size_t count_{};
    std::uint64_t revision_{};
    std::uint64_t nextSequence_{1};
    std::uint64_t sessionGeneration_{};
    std::uint32_t currentGameFrame_{};
    bool hasGameFrame_{};
};

[[nodiscard]] BuffDisplayBus& BuffDisplays() noexcept;


} // namespace BuffPanel::Core
