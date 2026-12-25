#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

// The Battle Tower's field command 477's cases (script-commands/400-499.md, Command 477): which the engine plays, so
// that pt_story can refuse the others by their case.
namespace pt::script {

enum class TowerCase : std::uint16_t {
	PartyMakesTeam = 1,  // 1 when V (W + 0xE for 0) party members may make a team
	Reset = 2,           // the game resets to the title, after the rest save
	ClearChallenge = 3,  // the challenge record (section 23 + 0x8E0) cleared
	ChallengeSaved = 4,  // its saved bit (bit 1 of its first byte)
	RankLoss = 9,     // a lost link-room set: the counter, and the rank down after enough of them
	Rank = 10,        // the link room's rank, the points record's + 3
	SetFlag5 = 11,    // flag bit 5 of the points record: cleared for V 0, else set
	Flag5 = 12,       // flag bit 5
	Unsaved = 14,     // a set left unsaved: its streak lost
	Stored = 15,      // whether a downloaded Tower record is kept (section 23 + 0xBDA)
	WifiRecords = 16,  // the Wi-Fi records app; with no Wi-Fi, 1
	SaveReturn = 5,   // the return point into save section 6's record 3, and flag 0x966
	ClearReturn = 6,  // flag 0x966 cleared
	Mode = 43,        // the block's mode
	Print = 45,       // bits 1-2 of its flags
	SetPartner = 50,  // bits 5-7 of its flags = V
	SetOver = 35,     // as the Frontier's 132 0x23
	SetLost = 37,     // the set's end, lost: as 132 0x25
	SetWon = 38,      // won: as 132 0x26
	KeepChallenge = 39,  // the challenge record from the block: as 132 0x27
	FoeLook = 41,     // foe V's look, as the Frontier's 132 0x29
	Partner = 51,     // those bits
	PickTeam = 30,    // the party screen's team pick, waited on
	TakeTeam = 31,    // the picks into W: R 1, or 0 when the screen was left
	CheckTeam = 32,   // R 1 when two picks share a species, else 2 when two hold the same item, else 0
	Trainers = 52,    // the set's seven trainers, drawn by the Tower's generator
	Slot = 53,        // party slot V
	Partners = 56,    // the five partners to choose from, their teams drawn
	RankUp = 54,      // a won link-room set: the rank up, W + 0x10 bit 4 from rank 5
	Looks = 55,       // V 2 the partner, V 1 the partner's look, V 0 the player's
	PrintRibbon = 48,  // a print's ribbon to the team (mode 0)
	StreakRibbon = 49,  // a streak's ribbon to the team (modes 1-4, W + 0x10 bit 4)
	Seed = 57,        // the generator from the day's seed
	ClearLink = 58,   // the link message's 0x46 bytes cleared (the engine keeps none)
	NoBlock = 100,    // 1 when there is no work block
};
inline constexpr std::array<TowerCase, 35> kMadeTowerCases{
	TowerCase::PartyMakesTeam, TowerCase::Reset, TowerCase::Partners, TowerCase::PrintRibbon, TowerCase::StreakRibbon,
	TowerCase::WifiRecords, TowerCase::Looks,
	TowerCase::ClearChallenge, TowerCase::ChallengeSaved, TowerCase::RankLoss, TowerCase::Rank, TowerCase::SetFlag5,
	TowerCase::Flag5, TowerCase::Stored, TowerCase::RankUp, TowerCase::Unsaved, TowerCase::PickTeam,
	TowerCase::TakeTeam, TowerCase::CheckTeam, TowerCase::SaveReturn, TowerCase::ClearReturn, TowerCase::SetOver,
	TowerCase::SetLost, TowerCase::SetWon, TowerCase::KeepChallenge, TowerCase::FoeLook, TowerCase::Mode,
	TowerCase::Print, TowerCase::SetPartner, TowerCase::Partner, TowerCase::Trainers, TowerCase::Slot,
	TowerCase::Seed, TowerCase::ClearLink, TowerCase::NoBlock};

// The set is over (bit 0 of W + 0x10) once past its seventh battle; 477 35 and 132 0x23 set the bit and give it.
constexpr bool towerSetOver(std::uint8_t &flags, std::uint8_t battle) {
	constexpr std::uint8_t kOverBit = 0x01, kSetBattles = 7;
	if ((flags & kOverBit) == 0 && battle > kSetBattles) {
		flags = static_cast<std::uint8_t>(flags | kOverBit);
	}
	return (flags & kOverBit) != 0;
}

// The cases the game's switch leaves empty, and its last case: these and any case past it give 0.
inline constexpr std::array<std::uint16_t, 23> kEmptyTowerCases{0,    7,    13,   17,   18,   19,   20,   21,
																 22,   23,   24,   25,   26,   27,   28,   29,
																 33,   34,   36,   40,   42,   44,   46};
inline constexpr std::uint16_t kLastTowerCase = 0x3A;

constexpr bool towerCaseEmpty(std::uint16_t s) {
	return (s > kLastTowerCase && s != static_cast<std::uint16_t>(TowerCase::NoBlock)) ||
		   std::ranges::contains(kEmptyTowerCases, s);
}

// The Battle Tower's work block, which 475 makes and 476 frees (script-commands/400-499.md, Commands 474-478): the
// game keeps it in memory while the player is in the Tower; its offsets are the game's.
inline constexpr std::size_t kTowerTrainers = 14, kTowerSlots = 4, kTowerPartners = 8;
// The partners the game gives in mode 2, whose looks the ARM9's table (0x020EBC78) and overlay 104's agree on
// (tools/harness/script_tower_looks.py).
inline constexpr std::size_t kTowerGivenPartners = 5;
inline constexpr std::uint16_t kNoTowerTrainer = 0xFFFF;
inline constexpr std::uint8_t kNoTowerSlot = 0xFF;
inline constexpr std::size_t kChallengeBytes = 0x74, kTowerPointsBytes = 0x18, kFrontierRecordCount = 100;
// A foe's Pokémon as the Frontier's 132 0x28 makes it (frontier-scripts.md, The Battle Tower's 132): its ability is
// the species' second when it has one and the personality is odd, else its first; its level is 50 in battle.
inline constexpr std::size_t kTowerFoes = 2, kTowerTeam = 4, kTowerStats = 6, kTowerMoves = 4, kTowerPartnerChoices = 5;
// The partners' trainers, 300 to 304 (477 56).
inline constexpr std::uint16_t kFirstTowerPartner = 300;
struct TowerFoeMon {
	std::uint16_t species = 0;
	std::uint8_t form = 0;
	std::uint16_t item = 0;
	std::array<std::uint16_t, kTowerMoves> moves{};
	std::uint32_t trainerId = 0;    // the team's, two draws: low half, then high half
	std::uint32_t personality = 0;  // its nature the set's, and not shiny for trainerId
	std::uint8_t ivs = 0;           // all six
	std::array<std::uint8_t, kTowerStats> effort{};
	std::uint8_t friendship = 0;
	bool operator==(const TowerFoeMon &) const = default;
};
// A party member as the Frontier's facilities copy it (frontier-castle.md, The party's copies): above level 50 brought
// to 50 with its stats worked out again; its held item as the party's.
struct FacilityMember {
	std::uint16_t species = 0;
	std::uint8_t form = 0;
	std::uint8_t level = 0;
	std::uint16_t hp = 0, maxHp = 0;
	std::array<std::uint16_t, kTowerMoves> moves{};
	std::array<std::uint8_t, kTowerMoves> pp{}, maxPp{};
	std::uint32_t status = 0;  // the battler's status bits
	std::uint16_t item = 0;
	std::uint8_t ability = 0;
	bool egg = false;
	bool operator==(const FacilityMember &) const = default;
};
struct TowerFoe {
	std::uint16_t trainer = kNoTowerTrainer;
	std::uint16_t trainerClass = 0;
	std::array<TowerFoeMon, kTowerTeam> team{};  // the first partySize
	bool operator==(const TowerFoe &) const = default;
};

struct TowerWork {
	std::uint32_t random = 0;      // + 8, the Tower's own generator
	std::uint8_t battle = 1;       // + 0xC, the battle in the set, from 1
	std::uint8_t won = 0;          // + 0xD
	std::uint8_t partySize = 0;    // + 0xE
	std::uint8_t mode = 0;         // + 0xF: 0 single, 1 double, 2 multi with a partner the game gives (`guess`)
	std::uint8_t flags = 0;        // + 0x10: bit 0 set over, bits 1-2 Palmer's print, bit 3, bit 4, bits 5-7 partner
	std::uint8_t gender = 0;       // + 0x11, the player's
	std::uint16_t streak = 0;      // + 0x1A, the mode's current streak when one runs
	std::uint16_t setsPlayed = 0;  // + 0x1C, the mode's counter in the points record
	std::array<std::uint8_t, kTowerSlots> slots{kNoTowerSlot, kNoTowerSlot, kNoTowerSlot, kNoTowerSlot};  // + 0x2A
	std::array<std::uint16_t, kTowerSlots> species{};  // + 0x2E, the picked members' (477 31)
	std::array<std::uint16_t, kTowerSlots> items{};    // + 0x36, their held items
	std::array<std::uint16_t, kTowerTrainers> trainers{};  // + 0x3E, the set's trainers, kNoTowerTrainer not drawn
	std::array<TowerFoe, kTowerFoes> foes{};               // + 0x78, the battle's foes, 0x110 bytes each in the game
	std::array<TowerFoe, kTowerPartnerChoices> partners{};  // + 0x298, the partners to choose from (477 56)
	bool operator==(const TowerWork &) const = default;
};

// The party size of each mode (475): 3 for 0, 4 and 5, 4 for 1, 2 for 2, 3 and 6, else 0.
constexpr std::uint8_t towerPartySize(std::uint8_t mode) {
	constexpr std::array<std::uint8_t, 7> kSizes{3, 4, 2, 2, 3, 3, 2};
	return mode < kSizes.size() ? kSizes[mode] : 0;
}

// The Tower's generator (frontier-tower.txt, `likely`; one step per won battle `confirmed` by
// tools/harness/frontier_tower_cases.py): x' = x * 0x02E90EDD + 1.
constexpr std::uint32_t towerRandomStep(std::uint32_t x) {
	constexpr std::uint32_t kTowerMultiplier = 0x02E90EDD;
	return x * kTowerMultiplier + 1;
}

// A draw: the generator steps, and the draw is its state / 0xFFFF, as 16 bits (tools/harness/script_tower_set.py).
constexpr std::uint16_t towerDraw(std::uint32_t &x) {
	constexpr std::uint32_t kDrawDivisor = 0xFFFF;
	x = towerRandomStep(x);
	return static_cast<std::uint16_t>(x / kDrawDivisor);
}

// The day's seed: a new day makes it from today's number (sim::daily; tools/harness/day_change.py), and a new run steps
// it (tools/harness/script_tower_set.py).
constexpr std::uint32_t towerDayStep(std::uint32_t s) {
	constexpr std::uint32_t kDayMultiplier = 0x5D588B65;
	return s * kDayMultiplier + 1;
}

// The Battle Tower's Frontier command 132's cases (frontier-scripts.md, The Battle Tower's 132) the engine plays.
enum class TowerSceneCase : std::uint16_t {
	SaveReturn = 2,    // as 477 5
	Battle = 0x21,     // W + 0xC
	Won = 0x22,        // W + 0xD + 1, the generator stepped, W + 0xC + 1, which it gives
	SetOver = 0x23,    // as 477 35
	Streak = 0x24,     // W + 0x1A + W + 0xD
	SetLost = 0x25,    // the set's end, lost (477 37)
	SetWon = 0x26,     // won (477 38)
	KeepChallenge = 0x27,  // the challenge record from the block (477 39)
	Mode = 0x2B,       // W + 0xF
	SetPrint = 0x2C,   // bits 1-2 of W + 0x10 = V
	Look = 0x37,       // a person's look by V
	FoeTeam = 0x28,    // the battle's foe team, from the Tower's sets
	FoeLook = 0x29,    // foe V's look, by its class
	SetPoints = 0x2E,  // the set's battle points
	ClearLink = 0x3A,  // the link message cleared (not kept)
	LinkReady = 0x3B,  // a link state marked (not kept)
	NoBlock = 0x64,    // 1 with no work block
};
inline constexpr std::array<TowerSceneCase, 17> kMadeTowerSceneCases{
	TowerSceneCase::SaveReturn, TowerSceneCase::Battle,    TowerSceneCase::Won,       TowerSceneCase::SetOver,
	TowerSceneCase::Streak,     TowerSceneCase::SetLost,   TowerSceneCase::SetWon,    TowerSceneCase::KeepChallenge,
	TowerSceneCase::FoeTeam,    TowerSceneCase::FoeLook,   TowerSceneCase::Mode,      TowerSceneCase::SetPrint,
	TowerSceneCase::SetPoints,  TowerSceneCase::Look,      TowerSceneCase::ClearLink, TowerSceneCase::LinkReady,
	TowerSceneCase::NoBlock};

// The trainer classes' overworld looks, overlay 104's table at file offset 0x115B8 (63 class, look pairs; the ARM9's
// copy is the same); a class not in it looks like 3 (tools/harness/frontier_tower_team.py).
inline constexpr std::size_t kClassLooks = 63;
inline constexpr std::uint16_t kNoClassLook = 3;
using ClassLooks = std::array<std::array<std::uint16_t, 2>, kClassLooks>;
constexpr std::uint16_t classLook(const ClassLooks &looks, std::uint16_t trainerClass) {
	const auto at = std::ranges::find_if(looks, [&](const auto &pair) { return pair[0] == trainerClass; });
	return at == looks.end() ? kNoClassLook : (*at)[1];
}

constexpr bool towerSceneCaseMade(std::uint16_t s) {
	return std::ranges::contains(kMadeTowerSceneCases, static_cast<TowerSceneCase>(s));
}

// Whether the engine plays case `s`.
constexpr bool towerCaseMade(std::uint16_t s) {
	return towerCaseEmpty(s) || std::ranges::contains(kMadeTowerCases, static_cast<TowerCase>(s));
}

}  // namespace pt::script
