#pragma once

#include <cstdint>

// The numbers the battle engine reads, by name (docs/design/battle-engine.md, Constants). What each one means in the
// game, and how it was measured, is in docs/re/battle.md.
namespace pt::sim::battle {

// Move effects: the move record's effect field (moves.md; battle.md names each family).
namespace effect {
enum Id : std::uint16_t {
	plainDamage = 0,
	putToSleep = 1,
	poisonChance = 2,
	drain = 3,
	burnChance = 4,
	paralysisChance = 6,
	raiseAttack = 10,
	raiseDefence = 11,
	raiseSpAttack = 13,
	raiseEvasion = 16,
	neverMiss = 17,  // Swift
	lowerAttack = 18,
	lowerDefence = 19,
	lowerSpeed = 20,
	lowerAccuracy = 23,
	lowerEvasion = 24,
	bide = 26,
	multiHit = 29,
	flinchChance = 31,
	trap = 42,  // Wrap, Bind
	recoil = 48,
	confuse = 49,
	sharplyRaiseAttack = 50,
	sharplyRaiseDefence = 51,
	sharplyRaiseSpeed = 52,
	sharplyRaiseSpAttack = 53,
	sharplyRaiseSpDefence = 54,
	harshlyLowerAttack = 58,
	harshlyLowerDefence = 59,
	harshlyLowerSpeed = 60,
	harshlyLowerSpDefence = 62,
	poison = 66,  // Poison Powder
	lowerAttackChance = 68,  // 68-73: a chance to lower one stage, in lowerChanceStages' order
	lowerDefenceChance = 69,
	lowerSpeedChance = 70,
	lowerSpAttackChance = 71,
	lowerSpDefenceChance = 72,
	lowerAccuracyChance = 73,
	confusionChance = 76,
	paralyse = 67,  // Thunder Wave
	levelDamage = 87,
	lockOn = 94,
	priorityDamage = 103,  // Quick Attack: plain damage at the record's priority
	burnAndThaw = 125,     // Flame Wheel, Sacred Fire
	sonicBoom = 130,
	twister = 146,
	stomp = 150,
	teleport = 153,
	defenseCurl = 156,
	calmMind = 211,
	luckyChant = 240,
	flareBlitz = 253,
	iceFang = 274,
};
}  // namespace effect

// Abilities the engine reads (species.md: the ability numbers).
namespace ability {
enum Id : std::uint8_t {
	limber = 7,
	voltAbsorb = 10,
	waterAbsorb = 11,
	insomnia = 15,
	immunity = 17,
	flashFire = 18,
	shieldDust = 19,
	ownTempo = 20,
	shadowTag = 23,
	wonderGuard = 25,
	levitate = 26,
	synchronize = 28,
	clearBody = 29,
	sereneGrace = 32,
	innerFocus = 39,
	magmaArmor = 40,
	waterVeil = 41,
	magnetPull = 42,
	runAway = 50,
	keenEye = 51,
	hyperCutter = 52,
	guts = 62,
	liquidOoze = 64,
	overgrow = 65,
	blaze = 66,
	torrent = 67,
	swarm = 68,
	rockHead = 69,
	arenaTrap = 71,
	vitalSpirit = 72,
	whiteSmoke = 73,
	motorDrive = 78,
	simple = 86,
	adaptability = 91,
	quickFeet = 95,
	normalize = 96,
	magicGuard = 98,
	noGuard = 99,
	leafGuard = 102,
};
}  // namespace ability

// Types, as the type table numbers them (moves.md).
namespace type {
enum Id : std::uint8_t {
	normal = 0,
	fighting = 1,
	flying = 2,
	poison = 3,
	ground = 4,
	rock = 5,
	bug = 6,
	ghost = 7,
	steel = 8,
	fire = 10,
	water = 11,
	grass = 12,
	electric = 13,
	psychic = 14,
	ice = 15,
	dragon = 16,
	dark = 17,
	typeless = 0xFF,  // confusion's hit on itself
};
}  // namespace type

// Moves the engine names (moves.md: move ids).
namespace move {
enum Id : std::uint16_t {
	sonicBoom = 49,
	seismicToss = 69,
	nightShade = 101,
};
}  // namespace move

// A move record's target field (moves.md): one chosen battler, both foes, the user, or the user's side.
namespace target {
enum Field : std::uint16_t { chosen = 0x00, bothFoes = 0x04, user = 0x10, userSide = 0x20 };
}  // namespace target
// A move record's kind.
namespace kind {
enum Id : std::uint8_t { physical = 0, special = 1, status = 2 };
}  // namespace kind

// The status word, battler +0x6C (battle.md, Battlers): sleep's turns, then poison, burn, freeze, paralysis, bad poison.
inline constexpr std::uint32_t sleepTurns = 0x07, poisoned = 0x08, burned = 0x10, freezeBit = 0x20, paralysed = 0x40;
inline constexpr std::uint32_t sleepBits = sleepTurns, otherStatusBits = 0xD8;
// The condition word, battler +0x70 (battle.md, Battlers): confusion's turns, Bide's turns and lock, a hold's turns,
// Defense Curl.
inline constexpr std::uint32_t confusionTurns = 0x7, bideTurn = 0x100, bideTurns = 0x300, bideLock = 0x1000;
inline constexpr std::uint32_t trapTurn = 0x2000, trapTurns = 0xE000, curled = 0x40000000;
inline constexpr std::uint32_t bideStart = 2 * bideTurn;  // Bide's two turns of storing (battle.md, Bide)
inline constexpr unsigned trapShift = 13;                 // the hold's counter, bits 13-15

// Stat stages (battle.md, Stages): 0-12, 6 neutral.
inline constexpr std::uint8_t minStage = 0, neutralStage = 6, maxStage = 12;
inline constexpr std::uint8_t stageCount = maxStage + 1;

// Draws and odds (battle.md, A move's draws).
inline constexpr std::uint32_t percent = 100;       // a chance or an accuracy: draw % 100 below it
inline constexpr std::uint32_t criticalOdds = 16;   // a critical hit at stage 0: 1 in 16
inline constexpr std::uint32_t randomSpan = 16;     // the random factor: 100 - draw % 16, so 85-100
inline constexpr std::uint8_t randomTop = 100, randomBottom = randomTop - randomSpan + 1;
inline constexpr std::uint32_t fullParalysisOdds = 4;  // 1 in 4 (battle.md, Paralysis)
inline constexpr std::uint32_t thawOdds = 5;           // 1 in 5 (battle.md, Freeze)
inline constexpr std::uint32_t confusionCoin = 2;      // 1 in 2 hurts itself (battle.md, Confusion)
inline constexpr std::uint32_t lengthSpan = 4;         // sleep and confusion: 2-5 turns, a hold 3-6
inline constexpr std::uint32_t sleepShortest = 2, confusionShortest = 2, holdShortest = 3;
inline constexpr std::uint32_t multiHitSpan = 4;       // 2-5 strikes (battle.md, Multi-hit moves)
inline constexpr std::uint32_t multiHitFewest = 2;

// Shares of HP, as divisors: a hold's loss and poison's or a burn's of the maximum, a drain's and recoil's of the
// damage (battle.md, Wrap and Bind; Burn and poison; Drain; Recoil).
inline constexpr int trapShare = 16, residualShare = 8;
inline constexpr std::uint16_t drainShare = 2, recoilShare = 4;

// Lasting effects' turns (battle.md, Lucky Chant; Lock-On).
inline constexpr std::uint8_t chantTurns = 5, lockTurns = 2;
// SonicBoom's damage (battle.md, Fixed damage).
inline constexpr std::uint16_t sonicBoomDamage = 20;
// Confusion's hit on itself: typeless, physical, power 40 (battle.md, Confusion).
inline constexpr std::uint8_t confusionPower = 40;

// The trainer AI's flags word (trainers.md; battle.md, The flags), one bit a flag, lowest scored first.
namespace aiFlag {
enum Bit : unsigned {
	basic = 0,       // useless and harmful moves
	attack = 1,      // knock-outs and weaker moves
	expert = 2,      // the long list of effect blocks
	setup = 3,       // set-up moves on the first turn
	flag4 = 4,
	status = 5,      // status moves
	flag6 = 6,
	strongest = 7,   // the strongest move; ORed in by a double battle
	flag8 = 8,
	flag9 = 9,       // +5 to every move
	setupList = 10,  // the effects of its list
};
inline constexpr std::uint32_t mask(Bit bit) {
	return 1u << bit;
}
inline constexpr bool has(std::uint32_t flags, Bit bit) {
	return (flags & mask(bit)) != 0;
}
inline constexpr unsigned count = 32;  // bits in the flags word
// The flags measured with Lucky Chant, Lock-On, Teleport and Swift: 0, 1, 5 and 7.
inline constexpr std::uint32_t chantFlags = mask(basic) | mask(attack) | mask(status) | mask(strongest);
// The flags measured with Bide: 0, 1, 2 and 7.
inline constexpr std::uint32_t bideFlags = mask(basic) | mask(attack) | mask(expert) | mask(strongest);
}  // namespace aiFlag

// The trainer AI's scores (battle.md, The enemy's choice).
namespace score {
inline constexpr int usable = 100, empty = -1;
inline constexpr int useless = -10;      // flag 0: a move that cannot work
inline constexpr int calmMindHalf = -8;  // flag 0: Calm Mind with only its second stage at the limit
inline constexpr int confused = -5;      // flag 0: confusing a confused target
inline constexpr int knockOut = 4, quickKnockOut = 6, weaker = -1;  // flag 1
inline constexpr int flag9 = 5;
}  // namespace score

// The AI's chance steps pass when draw & 0xFF is at least the threshold (battle.md, The enemy's choice).
inline constexpr std::uint32_t chanceMask = 0xFF;

// Effectiveness as the AI scores it: 40 × the chart's factors (battle.md, Flag 7).
inline constexpr std::uint32_t neutralScore = 40, halfScore = 20, quarterScore = 10, doubleScore = 80, fourTimesScore = 160;
// The chart's factors are in tenths (moves.md, Type table).
inline constexpr std::uint8_t factorUnit = 10;

}  // namespace pt::sim::battle
