#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "formats/item.h"
#include "sim/battle/state.h"

// Medicine used from the field bag on a party member (docs/design/field-menus.md, Medicine): what the item's party-use
// bytes (items.md, Party use) do to the member.
namespace pt::sim::medicine {

// The record's field uses for what is used on a party member (the bag opens the party screen for it): medicine, and a
// berry.
inline constexpr std::uint8_t kPartyMedicine = 1, kPartyBerry = 8;
// The field use and byte 1 of an item that makes a member evolve (evolution.md, By an item), and byte 1's for a level.
inline constexpr std::uint8_t kEvolutionItem = 20, kEvolves = 0x08, kRaisesLevel = 0x04;

// The party-use bytes the field plays: byte 0 the statuses cured, byte 1's kRevives, byte 5's kRestoresHp and byte 13
// the HP (kAllHp, kHalfHp, kQuarterHp or that many points); the effort values and the friendship below.
inline constexpr std::uint8_t kSleepCure = 0x01, kPoisonCure = 0x02, kBurnCure = 0x04, kFreezeCure = 0x08,
							  kParalysisCure = 0x10, kConfusionCure = 0x20;
inline constexpr std::uint8_t kRevives = 0x01, kRestoresHp = 0x04;
inline constexpr std::uint8_t kAllHp = 0xFF, kHalfHp = 0xFE, kQuarterHp = 0xFD;
inline constexpr std::size_t kCures = 0, kKinds = 1, kHpKinds = 5, kHpAmount = 13;
// The stat whose effort value changes, in Battler::effort's order: byte 5's bits 3-7 and byte 6's bit 0; bytes 7-12 the
// signed change of each. Byte 6's kBefriends, one bit a band of friendship, and bytes 15-17 the signed step of each.
inline constexpr std::size_t kEffortStats = 6, kFriendKinds = 6, kEffortAmounts = 7, kFriendSteps = 15;
inline constexpr std::uint8_t kFirstEffortBit = 0x08, kLastEffortBit = 0x01, kBefriends = 0x0E;
// Byte 1's kWholeParty: a revive for every fainted member, none picked. Byte 5's kOnePp and kEveryPp: the PP of one move,
// picked, or of each, by byte 14's points, kAllPp for all.
inline constexpr std::uint8_t kWholeParty = 0x02, kOnePp = 0x01, kEveryPp = 0x02, kAllPp = 127;
inline constexpr std::size_t kPpAmount = 14, kMoves = 4;
// Byte 4's kPpUp, one PP Up for the move picked, and kPpMax, all three: its PP rise by what its most PP do. A move of
// fewer than kFewestPp takes none.
inline constexpr std::size_t kPpUpKinds = 4;
inline constexpr std::uint8_t kPpUp = 0x40, kPpMax = 0x80, kFewestPp = 5;
// An item raises an effort value up to kItemEffort, while the six together stay within kAllEffort; one that lowers a
// value above kItemEffort takes it there.
inline constexpr int kItemEffort = 100, kAllEffort = 510;

// The HP after an item with `amount` in its HP byte: at least 1 more, up to the maximum.
[[nodiscard]] std::uint16_t restored(std::uint16_t hp, std::uint16_t maxHp, std::uint8_t amount);

// The stat the item changes the effort value of, if any.
[[nodiscard]] std::optional<std::size_t> effortStat(const formats::item::Item &item);

// Whether the field plays the item: medicine or a berry whose party-use bytes only cure statuses, revive, restore HP or
// change an effort value, with or without friendship, restore PP or raise a move's PP Ups. Others (levels) are not.
[[nodiscard]] bool played(const formats::item::Item &item);

// Whether the item makes a member evolve: the party screen says of each whether it can, and has no other effect.
[[nodiscard]] bool evolves(const formats::item::Item &item);

// Whether the item gives the member a level (battle::levelUp), and the step of friendship an item gives it.
[[nodiscard]] bool raisesLevel(const formats::item::Item &item);
[[nodiscard]] int friendshipStep(const battle::Battler &member, const formats::item::Item &item);

// Whether the item asks for one of the member's moves, and whether it revives every fainted member with none picked.
[[nodiscard]] bool picksMove(const formats::item::Item &item);
[[nodiscard]] bool wholeParty(const formats::item::Item &item);

// The member's moves as a PP item needs them: each one's base PP, and the slot picked.
struct MovePp {
	std::array<std::uint8_t, kMoves> base{};
	std::uint8_t slot = 0;
};

// What the item does to `member`, or none when it would have no effect (the game's check): a cure needs the member to
// have one of its statuses (confusion is not one in the field), a revive needs it fainted, HP needs it neither fainted
// nor at full HP, a raise of an effort value needs room for it, and a lowering a value above 0 or friendship below its
// top, PP a move below its most, and a PP Up a move with fewer than three. An egg takes none.
struct Effect {
	std::uint16_t hp = 0;      // the HP after
	std::uint32_t status = 0;  // the status word after
	std::array<std::uint8_t, kEffortStats> effort{};  // the effort values after: when they change, the stats follow
	std::array<std::uint8_t, kMoves> pp{}, ppUps{};   // the moves' PP and PP Ups after
	int friendship = 0;  // the step of its band: a rise gains by the member's item, ball and egg place
};
[[nodiscard]] std::optional<Effect> effect(const battle::Battler &member, const formats::item::Item &item,
										   const MovePp &moves = {});

}  // namespace pt::sim::medicine
