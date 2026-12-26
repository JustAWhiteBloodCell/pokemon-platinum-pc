#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "formats/ball_capsules.h"
#include "formats/save.h"
#include "sim/battle/state.h"

// The rules of command 169's Ball Capsule editor (docs/design/ball-capsules.md), as tools/harness/ball_capsules.py saw
// them. Capsules are counted from 0 here and from 1 in a member's number.
namespace pt::sim::capsules {

using formats::CapsuleDesign, formats::HeldCapsule;
using Bytes = std::span<std::uint8_t, formats::kBallCapsules * formats::kDesignBytes>;
using ConstBytes = std::span<const std::uint8_t, formats::kBallCapsules * formats::kDesignBytes>;
using Party = std::span<const battle::Battler>;

[[nodiscard]] CapsuleDesign designOf(ConstBytes capsules, std::size_t capsule);
[[nodiscard]] bool bare(const CapsuleDesign &design);  // no seal on it

// The capsules that a save's party holds.
[[nodiscard]] std::vector<HeldCapsule> startHeld(std::span<const formats::PartyMember> party);
// The member that has the capsule: the later one where two have the same number.
[[nodiscard]] std::optional<std::size_t> holderOf(std::span<const HeldCapsule> held, Party party, std::size_t capsule);

// Opening the editor: a capsule without seals has no member.
void tidy(ConstBytes capsules, std::vector<HeldCapsule> &held);
// SET: the member has the capsule and a copy of its design; another one it had is free.
void set(std::vector<HeldCapsule> &held, Party party, std::size_t member, ConstBytes capsules, std::size_t capsule);
// REMOVE: the capsule has no member, who keeps the design.
void remove(std::vector<HeldCapsule> &held, Party party, std::size_t capsule);
// SHIFT: two capsules change places, and their members' numbers with them.
void shift(Bytes capsules, std::vector<HeldCapsule> &held, Party party, std::size_t one, std::size_t other);

// A capsule on the editor's screen. The seals keep their places in the design; `front` has the places from the front.
struct Edit {
	std::size_t capsule = 0;
	CapsuleDesign design{};
	std::array<std::uint8_t, formats::kCapsuleSeals> front{0, 1, 2, 3, 4, 5, 6, 7};
	bool operator==(const Edit &) const = default;
};
using Counts = std::span<std::uint8_t, formats::kSealKinds>;
// The ball's middle, and how far from it a seal stays.
inline constexpr std::array<int, 2> kBallMiddle{190, 70};
inline constexpr int kBallReach = 60;
inline constexpr int kSealHalf = 10;  // a placed seal is taken within 20 x 20 pixels
inline constexpr std::uint8_t kMostOfASeal = 99;

[[nodiscard]] Edit edit(ConstBytes capsules, std::size_t capsule);
enum class Taken : std::uint8_t { Yes, NoRoom, NoneLeft };
// A seal from the case under the pen at (x, y): in the first free place, in front; the case has one less at once.
[[nodiscard]] Taken takeNew(Edit &edit, Counts counts, std::uint8_t seal, std::array<int, 2> at);
// The placed seal at (x, y), the front one, comes to the front.
[[nodiscard]] std::optional<std::size_t> takePlaced(Edit &edit, std::array<int, 2> at);
void move(Edit &edit, std::size_t place, std::array<int, 2> at);
// The pen lets go: a seal off the ball goes back to the case. Returns whether it stays.
bool letGo(Edit &edit, Counts counts, std::size_t place);

// CONFIRM: the design is the capsule's, and its member's own; a bare capsule loses its member.
void confirm(const Edit &edit, Bytes capsules, std::vector<HeldCapsule> &held, Party party);
// The next step in the grid puts the capsule's seals in their order from the front, the empty places last; the
// member's own design stays as it was.
void sort(const Edit &edit, Bytes capsules);

}  // namespace pt::sim::capsules
