#pragma once

// The trainer AI's flags and scores (battle.md, The enemy's choice), apart from the rest of the battle's
// constants.

#include <cstdint>
#include <utility>

namespace pt::sim::battle {

// The trainer AI's flags word (trainers.md; battle.md, The flags), one bit a flag, lowest scored first.
namespace aiFlag {
enum class Bit : unsigned {
	Basic = 0,       // useless and harmful moves
	Attack = 1,      // knock-outs and weaker moves
	Expert = 2,      // the long list of effect blocks
	Setup = 3,       // set-up moves on the first turn
	Flag4 = 4,
	Status = 5,      // status moves
	Flag6 = 6,
	Strongest = 7,   // the strongest move; ORed in by a double battle
	Flag8 = 8,
	Flag9 = 9,       // +5 to every move
	SetupList = 10,  // the effects of its list
};
inline constexpr std::uint32_t mask(Bit bit) {
	return 1u << std::to_underlying(bit);
}
inline constexpr bool has(std::uint32_t flags, Bit bit) {
	return (flags & mask(bit)) != 0;
}
inline constexpr unsigned kCount = 32;  // bits in the flags word
// The flags measured with Lucky Chant, Lock-On, Teleport and Swift: 0, 1, 5 and 7.
inline constexpr std::uint32_t kChantFlags = mask(Bit::Basic) | mask(Bit::Attack) | mask(Bit::Status) | mask(Bit::Strongest);
// The flags measured with Bide: 0, 1, 2 and 7.
inline constexpr std::uint32_t kBideFlags = mask(Bit::Basic) | mask(Bit::Attack) | mask(Bit::Expert) | mask(Bit::Strongest);
}  // namespace aiFlag

// The trainer AI's scores (battle.md, The enemy's choice).
namespace score {
inline constexpr int kUsable = 100, kEmpty = -1;
// A slot Taunt or Disable bars starts here, and no flag reads it (battle.md: Taunt; Disable).
inline constexpr int kBarred = 0;
inline constexpr int kUseless = -10;      // flag 0: a move that cannot work
inline constexpr int kAbsorbed = -12;     // flag 0: an ability that takes the move (battle.md, The AI's ability guess)
inline constexpr int kCalmMindHalf = -8;  // flag 0: Calm Mind or Tickle, only the second stage at its limit
inline constexpr int kConfused = -5;      // flag 0: confusing a confused target
// flag 0: Encore at a target already encored (battle-moves.md, Encore)
inline constexpr int kEncored = -8;
// flag 0: Disable at a target already disabled (battle-moves.md, Disable)
inline constexpr int kDisabled = -8;
inline constexpr int kLastBlast = -1;     // flag 0: Self-Destruct with both sides on their last (battle.md)
inline constexpr int kMementoSpAttack = -8;  // flag 0: Memento at a target's Special Attack at the limit
inline constexpr int kScreenUp = -8;      // flag 0: a screen already on the side
inline constexpr int kFullHp = -8;        // flag 0: Morning Sun at full HP
inline constexpr int kSnoreAwake = -8;      // flag 0: Snore by a battler awake (battle-moves.md, Snore)
inline constexpr int kCurseDefenceTop = -8;  // flag 0: Curse with only the Defence stage at the limit
inline constexpr int kSafeguardUp = -8;   // flag 0: Safeguard already on the side
inline constexpr int kMistUp = -8;        // flag 0: Mist already on the side (battle-moves.md, Mist)
inline constexpr int kWeatherUp = -8;     // flag 0: Sandstorm or Sunny Day with its weather already up
inline constexpr int kKnockOut = 4, kQuickKnockOut = 6, kWeaker = -1;  // flag 1
inline constexpr int kFlag9 = 5;
// Flag 7 beside a partner that knows Helping Hand: a move with a damage estimate (battle-moves.md, Helping
// Hand).
inline constexpr int kHelpedAttack = 1;
// Flag 7 at the AI's own partner: Helping Hand on a draw of 64 or more, below it; any other move (battle.md,
// Helping Hand).
inline constexpr int kHelpWell = 2, kHelpPoorly = -1, kAllyMove = -30;
// Flag 7's Acupressure at the AI's partner by its HP: low; high, on the draws (battle-moves.md, Acupressure).
inline constexpr int kPressLow = -1, kPressWell = 2;
// Flag 0's Acupressure with one of the AI's own stages at +6 (battle-moves.md, Acupressure).
inline constexpr int kPressTop = -10;
// Flag 7's partner term for Discharge and Surf (battle-doubles.md, Discharge; Surf): a partner it cannot hurt, one weak to
// it, any other.
inline constexpr int kRodShown = -1, kRodGround = -8;  // flag 7: the target's partner with a Lightning Rod it has shown
inline constexpr int kPartnerSafe = 3, kPartnerWeak = -10, kPartnerHit = -3;
// Flag 7's partner term for Earthquake (battle-moves.md, Earthquake): a partner that floats, one it hurts
// badly, any other.
inline constexpr int kQuakeFloats = 2, kQuakeWeak = -10, kQuakeHit = -3;
inline constexpr int kForeseen = -12;  // flag 0: Future Sight while one is due on either side
// Flag 7's terms for Gravity (battle-moves.md, Gravity): already up; for each battler of the AI's side that
// floats; for each foe that floats, on a draw of 64 or more.
inline constexpr int kGravityUp = -30, kOwnFloats = -5, kFoeFloats = 3;
// Flag 7: Sandstorm, for the AI and for its partner, each a Rock type or with Sand Veil.
inline constexpr int kSandSheltered = 2;
// Flag 7: Hail, for the AI and for its partner that knows Blizzard; flag 2: Hail's further rise when the AI
// knows Blizzard (battle-moves.md, Rain Dance and Hail).
inline constexpr int kBlizzardKnown = 2;
}  // namespace score

}  // namespace pt::sim::battle
