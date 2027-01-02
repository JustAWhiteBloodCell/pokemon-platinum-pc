#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "sim/battle/ai_constants.h"
#include "sim/battle/move_ids.h"

// The numbers the battle engine reads, by name (docs/design/battle-engine.md, Constants). What each one means in the
// game, and how it was measured, is in docs/re/battle.md.
namespace pt::sim::battle {

// Move effects: the move record's effect field (moves.md; battle.md names each family).
enum class Effect : std::uint16_t {
	PlainDamage = 0,
	PutToSleep = 1,
	PoisonChance = 2,
	Drain = 3,
	BurnChance = 4,
	FreezeChance = 5,  // damage, then a chance to freeze
	Thunder = 152,     // the paralysis chance's; sure to hit in rain, accuracy 50 in sun, and reaches a flier
	Blizzard = 260,    // the freeze chance's; sure to hit in hail
	ParalysisChance = 6,
	RaiseAttack = 10,
	RaiseDefence = 11,
	RaiseSpAttack = 13,
	RaiseEvasion = 16,
	NeverMiss = 17,  // Swift
	SkyAttack = 75,  // charges a turn, then strikes: a critical hit one stage likelier, and a chance to flinch
	VitalThrow = 78,  // a hit that never misses, at its move's priority of -1
	LowerAttack = 18,
	LowerDefence = 19,
	LowerSpeed = 20,
	LowerAccuracy = 23,
	LowerEvasion = 24,
	Haze = 25,
	Bide = 26,
	Recharge = 80,  // damage, then the user's next turn spent recharging
	MultiHit = 29,
	FlinchChance = 31,
	Trap = 42,  // Wrap, Bind
	DoubleHit = 44,  // two strikes, no count draw
	CrashOnMiss = 45,  // Jump Kick: the user crashes on a miss
	Mist = 46,  // five turns on the user's side: foes cannot lower its stages
	FocusEnergy = 47,
	Recoil = 48,
	Confuse = 49,
	SharplyRaiseAttack = 50,
	SharplyRaiseDefence = 51,
	SharplyRaiseSpeed = 52,
	SharplyRaiseSpAttack = 53,
	SharplyRaiseSpDefence = 54,
	HarshlyLowerAttack = 58,
	HarshlyLowerDefence = 59,
	HarshlyLowerSpeed = 60,
	HarshlyLowerSpDefence = 62,
	LightScreen = 35,  // special damage at the user's side cut for five turns
	Reflect = 65,      // physical damage at the user's side cut for five turns
	RazorWind = 39,     // charges a turn, then strikes both foes, a critical hit one stage likelier
	HighCritical = 43,  // Slash, Razor Leaf: a critical hit one stage likelier
	Poison = 66,  // Poison Powder
	Mimic = 82,  // the target's last used move in place of Mimic for the battle
	LowerAttackChance = 68,  // 68-73: a chance to lower one stage, in lowerChanceStages' order
	LowerDefenceChance = 69,
	LowerSpeedChance = 70,
	LowerSpAttackChance = 71,
	LowerSpDefenceChance = 72,
	LowerAccuracyChance = 73,
	ConfusionChance = 76,
	Paralyse = 67,  // Thunder Wave
	Metronome = 83,  // a move picked by draws, played as if chosen
	Stockpile = 160,  // a count up to 3, each with a Defense and a Sp. Def stage
	SpitUp = 161,     // power 100 per count, no random factor; the count and its stages go
	Swallow = 162,    // a heal of a quarter, a half or all the maximum HP by the count; the count and its stages go
	Copycat = 242,   // the last move any battler used, played as if chosen
	Assist = 180,    // a move of another party member's, picked by a draw
	MirrorMove = 9,  // the last move that hit the user, played as if chosen
	OneHitKnockOut = 38,  // Horn Drill, Guillotine, Fissure: the target's HP, by a level-weighted draw
	LevelDamage = 87,
	Psywave = 88,  // the user's level times 5 to 15, over 10, from a draw
	Counter = 89,  // twice the last physical hit taken this turn, at its dealer
	Conversion2 = 93, LockOn = 94, Present = 122, Dive = 255, Fly = 155, ShadowForce = 272, DreamEater = 8,
	MeanLook = 106,
	Minimize = 108,  // evasion one stage up, and the user marked
	Foresight = 113,
	FollowMe = 172,  // the other side's single-target moves go to the user this turn
	Spout = 190,     // Eruption and Water Spout: the power scaled by the user's HP share
	Imprison = 192,  // the user's moves blocked for its foes while it stays in
	Pursuit = 128,  // double power at a battler switching out
	FutureSight = 148,  // damage worked out now, dealt to the slot two turns' ends later
	PriorityDamage = 103,  // Quick Attack: plain damage at the record's priority
	BurnAndThaw = 125,     // Flame Wheel, Sacred Fire
	SonicBoom = 130,
	SuperFang = 40,    // half the target's HP, at least 1
	DragonRage = 41,   // 40 damage
	Recover = 32,      // half the maximum HP back
	Rest = 37,         // the user's other status cleared, asleep for three turns' tries, healed in full
	Refresh = 193,     // the user's poison, burn or paralysis cured
	Acupressure = 226,  // one stage below +6, drawn, of the user or its partner +2
	Tailwind = 225,     // the user's side's speed doubled for three turn ends
	Sandstorm = 115,    // sand for five turn ends: a sixteenth of the maximum HP lost at each
	SunnyDay = 137,     // sun for five turn ends: Fire hits harder and Water ones softer
	RainDance = 136,    // rain for five turn ends: Water hits harder and Fire ones softer
	Hail = 164,         // hail for five turn ends: a sixteenth of the maximum HP lost at each but by Ice
	BeatUp = 154,       // a strike for the user and each other member standing with no status
	Snatch = 195,       // the next move a battler uses on itself this turn is the user's
	Grudge = 194,       // the move that fells the user loses its PP
	PsychoShift = 234,  // the user's status goes to the target
	GastroAcid = 239,   // the target has no ability while it is out
	HealingWish = 220,  // the user falls, and who comes in for it is whole
	Spikes = 112,       // layers on the foes' side, at most three: who comes in on the ground there loses HP
	ToxicSpikes = 249,  // poison layers on the foes' side, at most two: a newcomer there is poisoned
	StealthRock = 266,  // rocks on the foes' side: each battler coming in there loses HP by its Rock weakness
	FuryCutter = 119,  // power doubled for each hit in a row before it, up to 16 times
	MorningSun = 132,  // Morning Sun, Synthesis, Moonlight: the user heals by the weather
	RaiseAllChance = 140,  // AncientPower: a chance to raise the user's five stats by one
	RaiseAttackChance = 139,  // Metal Claw: a chance to raise the user's attack by one
	RaiseSpAttackChance = 276,  // Charge Beam: a chance to raise the user's special attack by one
	RaiseDefenceChance = 138,  // Steel Wing: a chance to raise the user's defence by one
	Twister = 146,
	Gust = 149,  // plain damage; double at a target in the air (Bounce)
	SkullBash = 145,  // charges a turn, with a stage of Defence, then strikes
	Stomp = 150,
	Teleport = 153,
	Roar = 28,  // and Whirlwind
	RapidSpin = 129,  // a hit, then the user's bind, Leech Seed and hazards cleared
	BatonPass = 127,  // the user goes back, and what it keeps passes to the member that comes in
	SuckerPunch = 248,  // damage only at a target about to use a move with power
	Swagger = 118,      // the target's Attack two stages up, then confused
	Attract = 120,      // the target, of the user's other gender, infatuated with the user
	DestinyBond = 98,   // a foe that knocks the user out before its next action falls with it
	Revenge = 185,  // Revenge and Avalanche: double power after damage from the target this turn
	Toxic = 33,  // badly poisoned: each turn's end loses 1/16 of the maximum HP times a counter that rises
	WillOWisp = 167,  // a burn
	Safeguard = 124,  // five turns on the user's side: no status or confusion from moves
	Flail = 99,       // Flail and Reversal: power from the user's HP left
	Protect = 111,    // Protect and Detect: moves that respect it miss the user this turn
	MagicCoat = 183,  // the next bounceable move at the user this turn goes back
	Camouflage = 213,  // the user takes the type the battle's terrain gives
	Punishment = 245,  // power from the target's raised stages
	Wish = 179,       // the battler in the user's place heals half its maximum HP at the next turn's end but one
	Taunt = 175,      // the target cannot use moves of power 0 for 3 to 5 turns
	Torment = 165,    // the target cannot use the move it used last twice in a row
	Splash = 85,      // nothing happens
	HealBlock = 236,  // the target cannot heal for five turns
	Embargo = 232,    // the target's held and bag items do nothing for five turns
	HealBell = 102,   // Heal Bell and Aromatherapy: the user's side loses its statuses, the bench too
	Substitute = 79,  // a quarter of the user's maximum HP makes a substitute that takes the hits
	PainSplit = 91,   // the user and the target each get the average of their HP
	Snore = 92,       // a hit with a chance to flinch, only while its user sleeps
	Sketch = 95,      // the target's last move takes Sketch's slot for good, with its full PP
	Magnitude = 126,  // every other battler, at a power one draw per use picks from 10 to 150
	Selfdestruct = 7,  // Self-Destruct and Explosion: the user faints, every other battler hit at half defence
	Encore = 90,      // the target repeats its last move: a count of 3-7, so 4-8 turn ends, the use's included
	HiddenPower = 135,  // type and power from the user's IVs
	Rage = 81,        // damage; while the mark lasts, each hit the user takes raises its attack
	LeechSeed = 84,   // the target loses an eighth of its maximum HP at each turn's end to the seeder's slot
	Endure = 116,     // Protect's success rule; the user keeps 1 HP through this turn's hits
	Return = 121,       // power from the user's friendship
	Frustration = 123,  // power from 255 less the user's friendship
	Rollout = 117,    // locked for five uses, the power doubling at each; twice more after Defense Curl
	Endeavor = 189,   // the target's HP down to the user's; fails at a target with no more HP
	Charge = 174,     // sp. def +1; the user's Electric moves at double power to the next turn's end
	Spite = 100,      // the target's last move loses 4 PP, or what it has left
	Curse = 109,      // a Ghost's: half its HP for a curse on the target; else Speed down, Attack and Defense up
	Earthquake = 147,  // every other battler, the partner too; double power at a battler underground (Dig)
	DefenseCurl = 156,
	FakeOut = 158,
	WeightPower = 196,  // Low Kick and Grass Knot: power from the target's weight
	PoisonFang = 202,  // a damaging hit with a chance to poison badly
	TriAttack = 36,     // a damaging hit with a chance to burn, freeze or paralyse, picked by a draw
	CrossPoison = 209,  // Cross Poison, Poison Tail: a critical hit one stage likelier and a chance to poison
	BlazeKick = 200,    // the same with a burn
	TripleKick = 104,   // three strikes, each with its own accuracy draw and 10 more power than the last
	Bounce = 263,      // a turn in the air, then a hit with a chance to paralyse
	Dig = 256,         // a turn underground, then a hit
	UTurn = 228,       // a hit, then the user goes back for a member of its side
	Roost = 214,       // half the maximum HP back, and no Flying type for the rest of the turn
	MudSport = 201,  // while its user carries the mark, Electric moves' power is halved
	WaterSport = 210,  // while its user carries the mark, Fire moves' power is halved
	SkyUppercut = 207, CosmicPower = 206,  // the first a hit that reaches a flier; the user's Defence and Sp. Def +1
	CalmMind = 211,
	DragonDance = 212,  // the user's Attack and Speed +1
	Disable = 86,     // the target's last move barred for 3 to 6 turns
	WorrySeed = 247,  // the target's ability becomes Insomnia
	HelpingHand = 176,  // the partner's moves this turn at one and a half times the power
	Tickle = 205,     // the target's Attack and Defense one stage down each
	BrickBreak = 186,  // a hit that ignores Reflect and Light Screen and breaks both at the target's side
	FalseSwipe = 101,  // a hit that leaves its target at least 1 HP
	Thief = 105,       // Thief and Covet: a hit; the user takes the target's item, never on the foes' side
	Payback = 230,    // double power at a target that has acted this turn
	Assurance = 231,  // double power at a target that has lost HP this turn
	Brine = 221,      // double power at a target at half its maximum HP or less
	Yawn = 187,       // the target falls asleep at the end of the next turn
	PerishSong = 114,  // every battler without a count or Soundproof faints at the fourth turn's end
	PsychUp = 143,    // the user takes the target's stages and Focus Energy
	MirrorCoat = 144,  // Counter for special hits
	Fling = 233,      // throws the held item; with none it fails
	Recycle = 184,    // gives back the held item the user used up
	BugBite = 224,    // Bug Bite and Pluck: the target's berry eaten; plain damage where no item is held
	Uproar = 159,     // locked for 3 to 6 turns at a random foe; nobody sleeps meanwhile
	Rampage = 27,     // Petal Dance: locked for 2 or 3 turns at a random foe, then confused
	Memento = 168,    // the user faints, then the target's Attack and Special Attack fall by two
	Whirlpool = 261,  // Wrap's hold, which also reaches a target under water
	SpAttackFall = 204,  // Leaf Storm: a hit, then the user's Special Attack falls by two
	HammerArm = 218,     // a hit, then the user's Speed falls by one with no draw
	PowerSwap = 243,     // the user and target swap their Attack and Special Attack stages
	GuardSwap = 244,     // the same with Defence and Special Defence
	BellyDrum = 142,     // half the user's maximum HP for its Attack at +6
	NaturalGift = 222,   // the held berry's power and type, the berry used up
	MiracleEye = 216,    // the target marked: Psychic moves reach it if Dark, its raised evasion not read
	WringOut = 237,   // power from the target's share of its HP, 1 to 121
	SolarBeam = 151,  // charges a turn, then strikes; at once in sun
	LastResort = 246,  // fails until the user has used each of its other moves
	RolePlay = 178,   // the user takes the target's ability
	Chatter = 267,    // plain damage; a Chatot's confusion chance by its recorded cry
	Trick = 177,      // Trick and Switcheroo: the two battlers' held items change places
	KnockOff = 188,   // the target's item knocked off; plain damage where no item is held
	GyroBall = 219,  // power from the target's speed over the user's
	LuckyChant = 240,
	AquaRing = 251,  // the user heals at each turn's end while it carries the mark
	Ingrain = 181,   // the same, rooted
	MagnetRise = 252,  // the user is out of Ground moves' reach for five turns
	WakeUpSlap = 217,  // double power at a sleeping target, which it wakes
	Gravity = 215,  // five turns: accuracy up, Flying and Levitate grounded, some moves barred
	Feint = 223,       // damage only at a target that protected itself this turn
	Captivate = 265,   // the special attack of a foe of the other gender, two stages down
	FlareBlitz = 253,  // a third of the HP lost back, then a chance to burn
	HeadSmash = 269,   // half of the HP lost back
	Surf = 257,        // every other battler, the partner too; double power at a diver
	RecoilThird = 198,       // Brave Bird: a third of the HP lost back
	MetalBurst = 227,  // 15/10 of the last hit the user took this turn, at its dealer
	Superpower = 182,        // the user's attack, then defence, one stage down
	Facade = 169,            // double power with the user poisoned, burned or paralysed
	TeeterDance = 199,       // every other battler confused
	LowerOwnDefences = 229,  // Close Combat: the user's defence, then special defence, one stage down
	Struggle = 254,
	FireFang = 273,
	IceFang = 274,
	ThunderFang = 275,
};

// Abilities the engine reads (species.md: the ability numbers).
enum class Ability : std::uint8_t {
	BattleArmor = 4,
	SuctionCups = 21,
	Damp = 6,
	Limber = 7,
	SuperLuck = 105,
	ShellArmor = 75,
	Sniper = 97,
	VoltAbsorb = 10,
	Oblivious = 12,
	CompoundEyes = 14,
	SandVeil = 8,
	StickyHold = 60,
	CloudNine = 13,
	AirLock = 76,
	WaterAbsorb = 11,
	Insomnia = 15,
	Immunity = 17,
	FlashFire = 18,
	ShieldDust = 19,
	OwnTempo = 20,
	ShadowTag = 23,
	WonderGuard = 25,
	Levitate = 26,
	Synchronize = 28,
	LightningRod = 31,
	ClearBody = 29,
	SereneGrace = 32,
	InnerFocus = 39,
	MagmaArmor = 40,
	WaterVeil = 41,
	MagnetPull = 42,
	Soundproof = 43,
	Pressure = 46,
	RunAway = 50,
	KeenEye = 51,
	HyperCutter = 52,
	CuteCharm = 56,
	Guts = 62,
	LiquidOoze = 64,
	Overgrow = 65,
	Blaze = 66,
	Torrent = 67,
	Swarm = 68,
	RockHead = 69,
	ArenaTrap = 71,
	VitalSpirit = 72,
	WhiteSmoke = 73,
	MotorDrive = 78,
	Simple = 86,
	Adaptability = 91,
	QuickFeet = 95,
	Normalize = 96,
	MagicGuard = 98,
	NoGuard = 99,
	PoisonHeal = 90,
	Hydration = 93,
	SwiftSwim = 33,
	Chlorophyll = 34,
	RainDish = 44,
	SnowCloak = 81,
	IceBody = 115,
	DrySkin = 87,
	SolarPower = 94,
	FlowerGift = 122,
	LeafGuard = 102,
	MoldBreaker = 104,
	Reckless = 120,
	Trace = 36,
	Forecast = 59,
	Multitype = 121,
	SpeedBoost = 3,  // the abilities Role Play's flag 2 seeks (battle-moves.md, Role Play)
	Static = 9,
	EffectSpore = 27,
	HugePower = 37,
	ShedSkin = 61,
	MarvelScale = 63,
	PurePower = 74,
	Unaware = 109,
	TintedLens = 110,
	Filter = 111,
	SlowStart = 112,
	SolidRock = 116,
	// The rest of the game's abilities, for the table of those the engine plays (battle.md, Abilities)
	Stench = 1,
	Drizzle = 2,
	Sturdy = 5,
	ColorChange = 16,
	Intimidate = 22,
	RoughSkin = 24,
	NaturalCure = 30,
	Illuminate = 35,
	PoisonPoint = 38,
	SandStream = 45,
	ThickFat = 47,
	EarlyBird = 48,
	FlameBody = 49,
	Pickup = 53,
	Hustle = 55,
	Plus = 57,
	Minus = 58,
	Drought = 70,
	TangledFeet = 77,
	Rivalry = 79,
	Steadfast = 80,
	Gluttony = 82,
	AngerPoint = 83,
	Unburden = 84,
	Heatproof = 85,
	Download = 88,
	IronFist = 89,
	SkillLink = 92,
	Stall = 100,
	Technician = 101,
	Klutz = 103,
	Aftermath = 106,
	Anticipation = 107,
	Forewarn = 108,
	Scrappy = 113,
	StormDrain = 114,
	SnowWarning = 117,
	HoneyGather = 118,
	Frisk = 119,
	BadDreams = 123,
	Truant = 54,
};

// Types, as the type table numbers them (moves.md).
enum class Type : std::uint8_t {
	Normal = 0,
	Fighting = 1,
	Flying = 2,
	Poison = 3,
	Ground = 4,
	Rock = 5,
	Bug = 6,
	Ghost = 7,
	Steel = 8,
	Fire = 10,
	Water = 11,
	Grass = 12,
	Electric = 13,
	Psychic = 14,
	Ice = 15,
	Dragon = 16,
	Dark = 17,
	Typeless = 0xFF,  // confusion's hit on itself
};

// A move record's target field (moves.md): one chosen battler, both foes, every battler but the user, the user, or
// the user's side, or one the move picks.
enum class Target : std::uint16_t {
	Chosen = 0x00,
	Varies = 0x01,  // the move picks its own target (Metronome)
	RandomFoe = 0x02,  // a foe drawn as the move starts (Uproar)
	BothFoes = 0x04,
	AllOthers = 0x08,
	User = 0x10,
	UserSide = 0x20,
	Field = 0x40,
	FoeSide = 0x80,  // the foes' side (Stealth Rock)
	Ally = 0x100,  // the user's partner (Helping Hand)
	UserOrAlly = 0x200  // the user, or its partner when chosen (Acupressure)
};
// A move record's kind.
enum class MoveKind : std::uint8_t { Physical = 0, Special = 1, Status = 2 };

// The status word, battler +0x6C (battle.md, Battlers): sleep's turns, then poison, burn, freeze, paralysis, bad poison.
inline constexpr std::uint32_t kSleepTurns = 0x07, kPoisoned = 0x08, kBurned = 0x10, kFreezeBit = 0x20, kParalysed = 0x40;
inline constexpr std::uint32_t kSleepBits = kSleepTurns, kOtherStatusBits = 0xD8;
inline constexpr std::uint8_t kSpikesMost = 3;       // Spikes' layers
inline constexpr std::uint8_t kToxicSpikesMost = 2;  // Toxic Spikes' layers: one poisons, two badly
inline constexpr std::uint32_t kRestSleep = 3;  // Rest's sleep counter: asleep two tries, awake at the third
// Badly poisoned (battle-moves.md, Toxic): the bit, and the counter in bits 8-11 that rises by 1 to 15 at
// each turn's end. A switch-out or the battle's end keeps the bit and clears the counter.
inline constexpr std::uint32_t kBadlyPoisoned = 0x80, kToxicCounter = 0x0F00, kToxicStep = 0x100, kToxicMost = 15;
inline constexpr std::uint32_t kFacadeStatuses = kPoisoned | kBurned | kParalysed | kBadlyPoisoned;  // battle-moves-2.md, Facade
inline constexpr std::uint32_t kToxicShift = 8;
// The condition word, battler +0x70 (battle.md, Battlers): confusion, Bide's turns and lock, a hold, Defense Curl.
inline constexpr std::uint32_t kConfusionTurns = 0x7, kBideTurn = 0x100, kBideTurns = 0x300, kBideLock = 0x1000;
inline constexpr std::uint32_t kTrapTurn = 0x2000, kTrapTurns = 0xE000, kCurled = 0x40000000;
// The mark a recharge move's hit leaves on its user: its next action is spent recharging (battle-moves.md, Recharge).
inline constexpr std::uint32_t kRecharging = 0x00400000;
// Uproar's turns in the condition word, bits 4-6, which also lock its user; set after its first hit to a draw
// % 4 + 3, and lowered by 1 at each turn's end (battle-moves.md, Uproar).
inline constexpr std::uint32_t kUproarTurns = 0x70, kUproarTurn = 0x10;
inline constexpr unsigned kUproarShift = 4;
inline constexpr std::uint32_t kUproarSpread = 4, kUproarLeast = 3;
// Petal Dance's turns in the condition word, bits 10-11, which also lock its user; set after its first hit to
// a draw % 2 + 2, and lowered by 1 at each turn's end, the first included (battle-moves.md, Petal Dance).
inline constexpr std::uint32_t kRampageTurns = 0xC00, kRampageTurn = 0x400;
inline constexpr unsigned kRampageShift = 10;
inline constexpr std::uint32_t kRampageSpread = 2, kRampageLeast = 2;
// Memento's fall in the target's Attack and Special Attack stages (battle-moves.md, Memento).
inline constexpr std::int8_t kMementoDrop = -2;
// Leaf Storm's fall in its user's Special Attack stage after the hit (battle-moves.md, Leaf Storm).
inline constexpr int kLeafStormFall = -2;
// Wring Out's power: 1 plus this much times the target's HP over its maximum (battle-moves.md, Wring Out).
inline constexpr std::uint32_t kWringSpan = 120;
// The moves Last Resort needs known, itself among them (battle-moves.md, Last Resort).
inline constexpr std::size_t kLastResortFewest = 2;
// Haze clears Focus Energy's bit; Mean Look's hold; Foresight's identified mark (battle.md: Haze; Mean Look; Foresight).
inline constexpr std::uint32_t kFocused = 0x00100000, kHeld = 0x04000000, kIdentified = 0x20000000;
// A Ghost's Curse on the battler: it loses a quarter of its maximum HP at each turn's end (battle-moves.md,
// Curse).
inline constexpr std::uint32_t kCursed = 0x10000000;
inline constexpr std::uint32_t kTormented = 0x80000000;  // no move it used last (battle-moves.md, Torment)
// Destiny Bond's bond on its user, until the user's next action (battle-moves.md, Destiny Bond).
inline constexpr std::uint32_t kDestinyBond = 0x02000000;
// The condition word's substitute bit; its HP is kept apart (battle-moves.md, Substitute).
inline constexpr std::uint32_t kSubstitute = 0x01000000;
// Rage's mark on its user: each damaging hit it takes raises its attack by 1 (battle-moves.md, Rage).
inline constexpr std::uint32_t kRaging = 0x00800000;
// Bide's two turns of storing (battle-moves.md, Bide)
inline constexpr std::uint32_t kBideStart = 2 * kBideTurn;
inline constexpr unsigned kTrapShift = 13;                 // the hold's counter, bits 13-15
// Gyro Ball's power: 25 times the target's speed over the user's, plus 1, at most 150 (battle-moves.md, Gyro
// Ball).
inline constexpr std::uint32_t kGyroScale = 25, kGyroCap = 150;
// The move-effect word, battler +0x80 (battle.md, Battlers): Imprison's mark on its user, and the mark every use of it
// leaves on both foes (battle-moves.md, Imprison).
inline constexpr std::uint32_t kImprisoning = 0x2000, kImprisonSeen = 0x40000000;
// Magnet Rise's move-effect bit; Ingrain's roots keep a battler on the ground (battle-moves.md, Magnet Rise; Ingrain).
inline constexpr std::uint32_t kMagnetRisen = 0x08000000, kRooted = 0x0400;
// Embargo's bit in the move-effect word, and its turns in the counter word, bits 19-21 (battle-moves.md, Embargo).
inline constexpr std::uint32_t kEmbargoed = 0x04000000;
// Heal Block's bit in the move-effect word, and the moves it bars (battle-moves-2.md, Heal Block).
inline constexpr std::uint32_t kHealBlocked = 0x02000000;
inline constexpr std::array<std::uint16_t, 14> kHealBarred{105, 135, 156, 208, 234, 235, 236, 256, 273, 303, 355, 361, 456, 461};
// Gastro Acid's mark on its target, and Grudge's on its user until it acts again (battle-moves-4.md, Gastro Acid; Grudge).
inline constexpr std::uint32_t kAbilityOut = 0x00200000, kGrudging = 0x4000;
// Camouflage's bit in the move-effect word, set with the user's new types; read by nothing known (battle-moves.md).
inline constexpr std::uint32_t kTypeChanged = 0x10000000;
// Miracle Eye's mark in the move-effect word (battle-moves-2.md, Miracle Eye).
inline constexpr std::uint32_t kMiracleEyed = 0x00400000;
// The move-effect word's marks between a two-turn move's turns (battle-moves.md, Bounce; Dig; battle-moves-2.md, Shadow Force).
inline constexpr std::uint32_t kInAir = 0x40, kUnderground = 0x80, kUnderwater = 0x40000, kVanished = 0x20000000;
// Perish Song's mark in the move-effect word, and its count's start (battle-moves.md, Perish Song).
inline constexpr std::uint32_t kPerishing = 0x20;
inline constexpr std::uint8_t kPerishStart = 3;
// The move-effect word's drowsy count from Yawn: set to 2 at the move, 1 off at each turn's end, asleep at 0
// (battle-moves.md, Yawn).
inline constexpr std::uint32_t kDrowsy = 0x1800, kDrowsyStart = 0x1000, kDrowsyTurn = 0x0800;
// What Baton Pass hands on of the condition word and of the move-effect word (battle-moves.md, Baton Pass).
inline constexpr std::uint32_t kPassedCondition = 0x15100007, kPassedMoveEffects = 0x0FA3843F;
// Mud Sport's and Water Sport's marks in the move-effect word (battle-moves.md, Mud Sport; Water Sport).
inline constexpr std::uint32_t kMudSport = 0x10000, kWaterSport = 0x20000;
// What a move's power is divided by under the Sport of its type, rounded down (battle-moves.md, Mud Sport).
inline constexpr std::uint8_t kMudSportShare = 2;
// Wake-Up Slap's power at a sleeping target, in tenths of the move's (battle-moves.md, Wake-Up Slap).
inline constexpr std::uint16_t kSlapTenths = 20, kTenths = 10;
inline constexpr std::uint16_t kRevengeTenths = 20;  // battle-moves.md, Revenge and Avalanche
inline constexpr std::uint16_t kPaybackTenths = 20;  // battle-moves.md, Payback
inline constexpr std::uint16_t kAssuranceTenths = 20;  // battle-moves.md, Assurance
inline constexpr std::uint16_t kBrineTenths = 20;      // battle-moves.md, Brine
// Gust and Twister at a battler in the air (battle-moves.md, Bounce).
inline constexpr std::uint16_t kAloftTenths = 20;
inline constexpr std::uint16_t kHelpedTenths = 15;   // battle-moves.md, Helping Hand
// Acupressure's raise (battle-moves.md, Acupressure).
inline constexpr std::uint8_t kAcupressureRise = 2;
// Fury Cutter's count of hits in a row: the power doubles for each, up to this (battle-moves-2.md,
// Fury Cutter).
inline constexpr std::uint8_t kFuryMost = 4;
// Low Kick and Grass Knot's power by the target's weight in hectograms: the first row whose limit is at least the weight,
// else kHeaviestPower (battle-moves.md, Low Kick and Grass Knot).
struct WeightRow {
	std::uint32_t limit;
	std::uint16_t power;
};
inline constexpr std::array<WeightRow, 5> kWeightPowers{{{100, 20}, {250, 40}, {500, 60}, {1000, 80}, {2000, 100}}};
inline constexpr std::uint16_t kHeaviestPower = 120;
// Metronome's pick: (value mod 467) + 1; the engine gives up after kMetronomeTries picks (battle-moves.md,
// Metronome).
inline constexpr std::uint16_t kMetronomeSpan = 467;
inline constexpr std::uint32_t kMetronomeTries = 1000;
// Minimize's mark in the move-effect word, set even when the stage cannot rise (battle-moves.md, Minimize).
inline constexpr std::uint32_t kMinimized = 0x100;
// Aqua Ring's mark in the move-effect word, and the share of maximum HP it heals at each turn's end
// (battle-moves.md, Aqua Ring).
inline constexpr std::uint32_t kAquaRing = 0x1000000;
// The condition word's lock of a move over two turns: Bounce's user holds it between its turns, in the air
// (battle-moves.md, Bounce). Bide's lock is the same bit, with Bide's turns beside it.
inline constexpr std::uint32_t kChargeLock = kBideLock;
// Leech Seed's mark and the seeder's battler in the bits below it (battle-moves.md, Leech Seed).
inline constexpr std::uint32_t kSeeded = 0x4, kSeeder = 0x3;
inline constexpr std::uint16_t kSeedShare = 8;
inline constexpr std::uint16_t kAquaRingShare = 16;
inline constexpr std::uint16_t kIngrainShare = 16;  // battle-moves.md, Ingrain
// Magnitude's power (battle-moves.md, Magnitude): one draw modulo kMagnitudeSpan per use, and the first band
// whose top it is below.
inline constexpr std::uint32_t kMagnitudeSpan = 100;
inline constexpr std::array<std::pair<std::uint8_t, std::uint8_t>, 7> kMagnitudeBands{
	{{5, 10}, {15, 30}, {35, 50}, {65, 70}, {85, 90}, {95, 110}, {100, 150}}};
// Hidden Power (battle-moves.md, Hidden Power): from each IV a bit, weighted 1 for HP up to 32 for sp. def,
// summed to 0-63; the power is the least plus the second bits' sum x the span / the top; the type is 1 plus
// the lowest bits' sum x the types / the top, one more from the skipped type (9, none) on.
inline constexpr std::uint32_t kHiddenLeast = 30, kHiddenSpan = 40, kHiddenTypes = 15, kHiddenTop = 63;
inline constexpr std::uint8_t kHiddenSkipped = 9;
// The IV word, battler +0x14: six IVs of five bits, HP first.
inline constexpr std::uint32_t kIvCount = 6, kIvBits = 5, kIvMask = 31;
// Encore (battle-moves.md, Encore): its count, the least and the draw's spread above it, so 3 to 7; it ends
// at the turn end after the count reaches 0, so 4 to 8 turn ends, the use's included. And the moves whose
// effect it cannot hold a battler to.
// Rollout's chain: five uses, the base power doubled once for each use before (battle-moves.md, Rollout).
// Stockpile's count and Spit Up's power for each (battle-moves.md, Stockpile, Spit Up and Swallow).
inline constexpr std::uint8_t kStockpileMost = 3;
// Return's and Frustration's power: the friendship (or 255 less it) times 10 / 25 (battle-moves.md,
// Frustration and Return).
inline constexpr std::uint16_t kFriendshipTop = 255, kFriendScale = 10, kFriendShare = 25;
inline constexpr std::uint16_t kSpitPower = 100;
inline constexpr std::uint8_t kRolloutUses = 5, kCurlFactor = 2;  // doubled once more after Defense Curl
inline constexpr std::uint32_t kRollLock = kBideLock;  // the lock bit Bide shares
inline constexpr std::uint8_t kEncoreLeast = 3, kEncoreSpread = 5, kEncoreMost = kEncoreLeast + kEncoreSpread - 1;
// The ROM's list Encore and Mirror Move compare effects with (battle-moves.md, Encore; Mirror Move).
inline constexpr std::array<MoveId, 6> kEncoreBarred{MoveId::Transform,  MoveId::Mimic,  MoveId::Sketch,
                                                     MoveId::MirrorMove, MoveId::Encore, MoveId::Struggle};
// Self-Destruct and Explosion halve the defender's defence before its stage (battle-moves.md, Self-Destruct).
inline constexpr std::uint32_t kExplosionShare = 2;
// Charge's mark in the move-effect word: the user's Electric moves at double power; and the turn ends it lasts, the
// use's included (battle-moves.md, Charge).
inline constexpr std::uint32_t kCharged = 0x200;
inline constexpr std::uint8_t kChargeTurns = 2, kChargeFactor = 2;
// The counter word, battler +0x8C (battle.md, Battlers): Magnet Rise's turns in bits 13-15, 5 at its use.
inline constexpr std::uint32_t kRiseTurn = 0x2000, kRiseTurns = 0xE000, kRiseStart = 5 * kRiseTurn;
inline constexpr std::uint32_t kEmbargoTurn = 0x80000, kEmbargoTurns = 0x380000,
                               kEmbargoStart = 5 * kEmbargoTurn;
// Heal Block's turns in bits 16-18 (battle-moves-2.md, Heal Block).
inline constexpr std::uint32_t kHealBlockTurn = 0x10000, kHealBlockTurns = 0x70000,
                               kHealBlockStart = 5 * kHealBlockTurn;

// Stat stages (battle.md, Stages): 0-12, 6 neutral.
inline constexpr std::uint8_t kMinStage = 0, kNeutralStage = 6, kMaxStage = 12;
inline constexpr std::uint8_t kSwaggerStages = 2;  // battle-moves.md, Swagger
inline constexpr std::uint8_t kStageCount = kMaxStage + 1;

// Draws and odds (battle.md, A move's draws).
inline constexpr std::uint32_t kPercent = 100;       // a chance or an accuracy: draw % 100 below it
// A critical hit's odds by its stage, 1 in each (battle.md, Critical hits): stage 0 for a plain move, +2 under Focus
// Energy, +1 for a move of effect 43; past the last row, the last.
inline constexpr std::array<std::uint32_t, 5> kCriticalOdds{16, 8, 4, 3, 2};
inline constexpr std::uint8_t kFocusedCriticalStages = 2, kHighCriticalStages = 1, kLuckyCriticalStages = 1;
inline constexpr std::uint32_t kRandomSpan = 16;     // the random factor: 100 - draw % 16, so 85-100
inline constexpr std::uint8_t kRandomTop = 100, kRandomBottom = kRandomTop - kRandomSpan + 1;
inline constexpr std::uint32_t kFullParalysisOdds = 4;  // 1 in 4 (battle.md, Paralysis)
inline constexpr std::uint32_t kThawOdds = 5;           // 1 in 5 (battle.md, Freeze)
inline constexpr std::uint32_t kConfusionCoin = 2;      // 1 in 2 hurts itself (battle.md, Confusion)
inline constexpr std::uint32_t kLengthSpan = 4;         // sleep and confusion: 2-5 turns, a hold 3-6
inline constexpr std::uint32_t kSleepShortest = 2, kConfusionShortest = 2, kHoldShortest = 3;
inline constexpr std::uint32_t kMultiHitSpan = 4;       // 2-5 strikes (battle.md, Multi-hit moves)
inline constexpr std::uint32_t kMultiHitFewest = 2;
inline constexpr std::uint32_t kDoubleHitStrikes = 2;  // battle-moves.md, Double Hit
inline constexpr std::uint32_t kSkillLinkStrikes = 5;  // battle.md, Abilities

// The damage formula's steps (battle.md, Damage): the level's part, level × 2 / 5 + 2; the divisor and the 2 added;
// a boost of half again (same type, a pinch ability); a burn's half; a spread move's 3/4; a critical hit's double;
// paralysis's quarter of the speed (battle.md, Paralysis); a pinch at a third of the HP.
inline constexpr std::uint32_t kLevelScale = 2, kLevelShare = 5, kLevelBase = 2, kFormulaDivisor = 50, kFormulaBase = 2;
// Beat Up's strike (battle-moves.md, Beat Up): base Attack times kBeatUpPower times the level term, over the
// target's base Defence, over kBeatUpShare, plus kBeatUpLeast.
inline constexpr std::uint32_t kBeatUpPower = 10, kBeatUpShare = kFormulaDivisor, kBeatUpLeast = kFormulaBase;
inline constexpr std::size_t kBaseAttack = 1, kBaseDefence = 2;  // species.md, Personal records: base stats
inline constexpr std::uint64_t kBoostTenths = 15, kRecklessTenths = 12, kAdaptabilityFactor = 2;  // battle.md, Abilities
inline constexpr std::uint64_t kBurnShare = 2, kSpreadTop = 3, kSpreadShare = 4, kCriticalFactor = 2, kSniperFactor = 3;
inline constexpr std::uint32_t kParalysedSpeedShare = 4, kPinchShare = 3;

// Shares of HP, as divisors: a hold's loss and poison's or a burn's of the maximum, a drain's and recoil's of the
// damage (battle-moves.md, Wrap and Bind; battle.md, Burn and poison; Drain; battle-moves.md, Recoil).
inline constexpr int kTrapShare = 16, kResidualShare = 8, kToxicShare = 16;
inline constexpr int kHeatproofBurnShare = 2;  // a Heatproof battler's burn loss, halved again
// The choice of a battler with no move that has PP: Struggle, from no slot (battle-moves.md, Struggle).
inline constexpr std::uint8_t kStruggleSlot = 4;
// Struggle's cost: a quarter of its user's maximum HP, at least 1.
inline constexpr std::uint16_t kStruggleShare = 4;
inline constexpr std::uint16_t kDrainShare = 2, kRecoilShare = 4, kRecoilThirdShare = 3, kRecoilHalfShare = 2,
                                 kCrashShare = 2;
inline constexpr unsigned kPursuitFactor = 2;  // Pursuit's power at a battler switching out

// Lasting effects' turns (battle-moves.md, Lucky Chant; Lock-On).
inline constexpr std::uint8_t kChantTurns = 5, kLockTurns = 2;
// Reflect's and Light Screen's places in BattleState::screens, and their turns (battle-moves.md, Reflect and
// Light Screen). Light Clay adds 3 turns (held_items.cpp).
enum Screen : std::uint8_t { kReflect = 0, kLightScreen = 1 };
inline constexpr std::uint8_t kScreenTurns = 5;
// The most turns an item adds to a screen or a weather (battle-moves.md, Held items).
inline constexpr std::uint8_t kLongerTurns = 3;
inline constexpr std::uint8_t kSafeguardTurns = 5;  // battle-moves.md, Safeguard
// Wish: its turn ends to the heal, and the heal's share of the maximum HP (battle-moves.md, Wish).
inline constexpr std::uint8_t kWishTurns = 2;
// The battle's terrain where it is not known; Camouflage's table covers terrains 0-12, and past 12 takes 12's type
// (battle-moves.md, Camouflage).
inline constexpr std::uint8_t kNoTerrain = 0xFF;
inline constexpr std::size_t kCamouflageTerrains = 13;
inline constexpr std::uint16_t kWishShare = 2;
inline constexpr std::uint8_t kMistTurns = 5;       // battle-moves.md, Mist
// Tailwind's count of turn ends, and what it multiplies its side's speed by in the turn-order compare (battle.md,
// Tailwind).
inline constexpr std::uint8_t kTailwindTurns = 3;
inline constexpr std::uint32_t kTailwindFactor = 2;
// The weather (battle-moves.md, Sandstorm; Sunny Day): what a move set, and its turn ends. Cloud Nine or Air
// Lock on the field stops its effects while it lasts.
enum class Weather : std::uint8_t { None = 0, Sand = 1, Sun = 2, Rain = 3, Hail = 4 };
inline constexpr std::uint8_t kWeatherTurns = 5;
// The count of a weather an ability set: it does not end (battle.md, Abilities).
inline constexpr std::uint8_t kWeatherEndless = 0xFF;
// Sand's loss at each turn's end, as a share of the maximum HP, at least 1; a Rock defender's Special Defence
// in sand, in tenths; Sand Veil's accuracy in sand, in hundredths; Morning Sun's heal in a weather other than
// sun, as a share of the maximum HP, at least 1 (battle-moves.md, Sandstorm).
inline constexpr std::uint16_t kSandShare = 16;
inline constexpr std::uint32_t kSandDefenceTenths = 15, kFlowerGiftTenths = 15;
inline constexpr std::uint32_t kSandVeilPercent = 80;
inline constexpr std::uint32_t kCompoundEyesPercent = 130;
// Psywave's tenths of the user's level: the least, and how many values from it (battle-moves.md, Psywave).
inline constexpr std::uint32_t kPsywaveLeast = 5, kPsywaveSpan = 11, kPsywaveShare = 10;  // its holder's accuracy (battle.md, Abilities)
inline constexpr std::uint16_t kWeatherHealShare = 4;
// Sun's and rain's damage step after the spread 3/4: the move of the type it favours x 15 / 10, the other / 2
// (battle-moves.md, Sunny Day; Rain Dance and Hail); Morning Sun's heal in sun, the maximum HP x 20 / 30, at
// least 1 (battle-moves.md, Sunny Day).
inline constexpr std::uint64_t kWeatherBoostTenths = 15, kWeatherCutShare = 2;
inline constexpr std::uint32_t kSunHealTop = 20, kSunHealShare = 30;
// Flail and Reversal (battle-moves.md, Flail and Reversal): the user's HP in 64ths of its maximum, at least 1
// while it stands, and the power of the first band whose top it does not pass.
inline constexpr std::uint32_t kFlailScale = 64;
inline constexpr std::array<std::pair<std::uint8_t, std::uint8_t>, 6> kFlailBands{
	{{1, 200}, {5, 150}, {12, 100}, {21, 80}, {42, 40}, {64, 20}}};
// The move flags of the moves a protection stops and of those Magic Coat bounces; Protect's 16-bit draw's top for each
// use in a row, stopping at the last (battle-moves.md, Protect and Detect; battle-moves-2.md, Magic Coat).
inline constexpr std::uint8_t kProtectable = 0x02, kBounceable = 0x04, kSnatchable = 0x08;  // Snatch takes the last (battle-moves-4.md)
inline constexpr std::array<std::uint16_t, 4> kProtectOdds{0xFFFF, 0x7FFF, 0x3FFF, 0x1FFF};
// Static and Cute Charm (battle.md, Abilities): the move flag of a move that touches its target, and the draw
// % kTouchRoll below kTouchOdds that paralyses or infatuates the toucher.
inline constexpr std::uint8_t kContact = 0x01;
inline constexpr std::uint32_t kTouchRoll = 10, kTouchOdds = 3;
// Thick Fat (battle.md, Abilities): a Fire or Ice move's power over this at its holder.
inline constexpr std::uint64_t kHalvedPowerShare = 2;  // Thick Fat, Heatproof
// Hustle and Pure Power (battle.md, Abilities): Hustle's Attack and its physical accuracy, in hundredths;
// Pure Power's Attack factor.
inline constexpr std::uint32_t kMarvelScalePercent = 150;  // battle.md, Abilities: Marvel Scale
inline constexpr std::uint32_t kGutsPercent = 150;         // battle.md, Guts
inline constexpr std::uint32_t kHustleAttackPercent = 150, kHustleAccuracyPercent = 80, kPurePowerFactor = 2;
inline constexpr std::uint32_t kTangledFeetPercent = 50;  // battle.md, Abilities: Tangled Feet
// Technician (battle.md, Abilities): the highest power it raises, and the power's hundredths then.
inline constexpr std::uint32_t kTechnicianTop = 60, kTechnicianPercent = 150;
// Water Absorb and Volt Absorb heal a quarter of the holder's HP, at least 1 (battle.md).
inline constexpr int kAbsorbShare = 4;
// Rivalry (battle.md, Abilities): the power's hundredths at a defender of the attacker's gender, and of the
// other.
inline constexpr std::uint64_t kRivalSame = 125, kRivalOther = 75;
// Infatuation (battle.md, Infatuation): condition bit kInfatuatedBy << n for each holder n, and the
// before-move draw that stops the move when its low bit is clear.
inline constexpr std::uint32_t kInfatuatedBy = 0x10000, kInfatuation = 0xF0000, kInfatuationGoes = 1;
// Curse (battle-moves.md, Curse): a Ghost user pays its maximum HP over this, a cursed battler loses its
// maximum HP over that at each turn's end, each at least 1.
inline constexpr std::uint16_t kCurseCostShare = 2, kCurseLossShare = 4;
inline constexpr std::uint8_t kSpitePp = 4;  // the PP Spite takes, at most (battle-moves.md, Spite)
// Taunt's turns: the least, and the draw's spread above it, so 3 to 5; the turn's end of the use counts (battle.md,
// Taunt). The item Worry Seed fails at (battle-moves-2.md, Worry Seed).
inline constexpr std::uint16_t kGriseousOrb = 112;
inline constexpr std::uint16_t kFirstBerry = 149, kLastBerry = 212;
// Disable's count: 3 to 6 (battle-moves.md, Disable).
inline constexpr std::uint8_t kDisableLeast = 3, kDisableSpread = 4,
                              kDisableMost = kDisableLeast + kDisableSpread - 1;
inline constexpr std::uint8_t kTauntLeast = 3, kTauntSpread = 3, kTauntMost = kTauntLeast + kTauntSpread - 1;
// The moves that keep the counter when they were the user's last: Protect, Detect, Endure.
inline constexpr std::array<MoveId, 3> kProtectChain{MoveId::Protect, MoveId::Detect, MoveId::Endure};
// Gravity's turns, and its accuracy factor, applied last: accuracy x 10 / 6 (battle-moves.md, Gravity).
inline constexpr std::uint8_t kGravityTurns = 5;
inline constexpr std::uint32_t kGravityAccuracyTop = 10, kGravityAccuracyShare = 6;
// The moves no battler may choose or use under Gravity: Fly, Bounce, Jump Kick, Hi Jump Kick, Splash, Magnet Rise.
inline constexpr std::array<std::uint16_t, 6> kGrounded{19, 340, 26, 136, 150, 393};
// The moves Mimic cannot copy: Metronome, Struggle, Sketch, Mimic, Chatter (battle-moves.md, Mimic).
inline constexpr std::array<std::uint16_t, 5> kUnmimicable{118, 165, 166, 102, 448};
// The last moves Sketch cannot copy: Struggle, Sketch and Chatter (battle-moves.md, Sketch).
inline constexpr std::array<std::uint16_t, 3> kUnsketchable{165, 166, 448};
// Mimic's copy: at most this PP; the copied slot's bit, kMimickedFirst << slot, in the counter word (battle-moves.md, Mimic).
inline constexpr std::uint8_t kMimicPp = 5;
// The times in a row a Metronome's holder has used its move, up to ten, and the mark a Micle Berry leaves for the next one
// (battle-moves.md, Held items).
inline constexpr std::uint32_t kAgain = 0x800000, kAgainTimes = 0x7800000, kAgainMost = 10;
inline constexpr std::uint32_t kAimed = 0x8000000;
inline constexpr std::uint32_t kMimickedFirst = 0x04, kMimicked = 0x3C;
// The held items' hold effects the engine plays (battle-moves.md, Held items): none, a flat heal (Oran
// Berry's 10) and a share of the maximum HP in percent (Sitrus Berry's 25), each at half the maximum HP or
// less, once.
enum class HoldEffect : std::uint8_t {
	None = 0, HealFlat = 0x01, CureParalysis = 0x05, CureSleep = 0x06, CurePoison = 0x07, CureBurn = 0x08, CureFreeze = 0x09,
	CureConfusion = 0x0B, RestorePp = 10, CureAll = 0x0C, HealShare = 0x0D, HealSpicy = 14, HealDry, HealSweet, HealBitter, HealSour,
	ResistFire = 19, ResistNormal = 35, RaiseAttack = 36, RaiseDefence, RaiseSpeed, RaiseSpAttack, RaiseSpDefence, RaiseCritical,
	RaiseAny = 42, MachoBrace = 50, ExpShare = 0x33, QuickClaw = 52, SootheBell = 53,
	ChoiceBand = 55, KingsRock = 56, BoostBug = 57, Everstone = 64, FocusBand = 65, LuckyEgg = 0x42, ScopeLens = 67, BoostSteel = 68,
	Leftovers = 69, BoostGround = 72, BoostRock, BoostGrass, BoostDark, BoostFighting, BoostElectric, BoostWater, BoostFlying,
	BoostPoison, BoostIce, BoostGhost, BoostPsychic, BoostFire, BoostDragon, BoostNormal, ShellBell = 88, WideLens = 93,
	MuscleBand = 94, WiseGlasses = 95, ExpertBelt = 96, LifeOrb = 98, ToxicOrb = 100, FlameOrb = 101, FocusSash = 103, ZoomLens = 104,
	IronBall = 106, LaggingTail = 107, BlackSludge = 109, ChoiceScarf = 115, StickyBarb = 116, PowerBracer = 117, PowerBelt, PowerLens,
	PowerBand, PowerAnklet, PowerWeight, ChoiceSpecs = 125, PlateFire, PlateWater, PlateElectric, PlateGrass, PlateIce, PlateFighting,
	PlatePoison, PlateGround, PlateFlying, PlatePsychic, PlateBug, PlateRock, PlateGhost, PlateDragon, PlateDark, PlateSteel = 141,
	BrightPowder = 48, WhiteHerb = 49,
	GriseousOrb = 2, AdamantOrb, LustrousOrb, Enigma = 43, Micle, Custap, Jaboca, Rowap, MentalHerb = 54, AmuletCoin = 58, SoulDew = 60, DeepSeaTooth,
	DeepSeaScale, SmokeBall, LightBall = 71, LuckyPunch = 89, MetalPowder, ThickClub, Stick, LightClay = 97, PowerHerb = 99, QuickPowder = 102,
	Metronome = 105, DestinyKnot = 108, IcyRock = 110, SmoothRock, HeatRock, DampRock, GripClaw, ShedShell = 123, BigRoot,
	CleanseTag = 59, DragonScale = 70, UpGrade = 87, Protector = 142, Electirizer, Magmarizer, DubiousDisc, ReaperCloth,
};
inline constexpr std::uint32_t kHealPercent = 100, kBerryShare = 2;
inline constexpr std::uint8_t kKlutz = 103;  // its holder's item does nothing (battle-moves.md, Held items)
// Morning Sun's heal with no weather: the maximum HP over this (battle-moves.md, Morning Sun).
inline constexpr std::uint16_t kSunlessHealShare = 2;
// Chatot, whose Chatter can confuse, and the chance of a foe's, with no recorded cry: confused when the
// draw % 100 is at most this (battle-moves.md, Chatter).
inline constexpr std::uint16_t kChatot = 441;
inline constexpr std::uint8_t kFoeChatterChance = 0;
// A screen halves the damage, or in a double battle with both battlers of the defender's side standing takes it to 2/3.
inline constexpr std::uint64_t kScreenShare = 2, kDoubleScreenTop = 2, kDoubleScreenShare = 3;
// Future Sight's countdown, set at use and lowered at each turn's end: it lands at 0 (battle-moves.md, Future Sight).
inline constexpr std::uint8_t kForeseeTurns = 3;
// SonicBoom's damage (battle.md, Fixed damage).
inline constexpr std::uint16_t kSonicBoomDamage = 20;
// Dragon Rage's damage (battle.md, Fixed damage).
inline constexpr std::uint16_t kDragonRageDamage = 40;
// Confusion's hit on itself: typeless, physical, power 40 (battle.md, Confusion).
inline constexpr std::uint8_t kConfusionPower = 40;

// The AI's chance steps pass when draw & 0xFF is at least the threshold (battle.md, The enemy's choice).
inline constexpr std::uint32_t kChanceMask = 0xFF;

// Effectiveness as the AI scores it: 40 × the chart's factors (battle.md, Flag 7).
inline constexpr std::uint32_t kNeutralScore = 40, kHalfScore = 20, kQuarterScore = 10, kDoubleScore = 80, kFourTimesScore = 160;
// Stealth Rock (battle-moves.md, Stealth Rock): the share of the maximum HP a battler coming in loses, at
// least 1, by the chart's score for Rock against it; a score of 0 loses nothing.
inline constexpr std::array<std::pair<std::uint32_t, std::uint16_t>, 5> kRockShares{
	{{kFourTimesScore, 2}, {kDoubleScore, 4}, {kNeutralScore, 8}, {kHalfScore, 16}, {kQuarterScore, 32}}};
// The chart's factors are in tenths (moves.md, Type table).
inline constexpr std::uint8_t kFactorUnit = 10;

// A record's or a battler's raw field against a named id: the fields keep the ROM's numbers, the engine names them
// (docs/design/battle-engine.md, Constants).
template <typename Id>
concept NamedId = std::is_same_v<Id, Effect> || std::is_same_v<Id, Ability> || std::is_same_v<Id, Type> ||
                  std::is_same_v<Id, MoveId> || std::is_same_v<Id, Target> || std::is_same_v<Id, MoveKind> ||
                  std::is_same_v<Id, HoldEffect>;

// A named id as the raw number a record or battler field holds.
template <NamedId Id>
constexpr std::underlying_type_t<Id> raw(Id id) {
	return std::to_underlying(id);
}

template <NamedId Id>
constexpr bool operator==(std::underlying_type_t<Id> raw, Id id) {
	return raw == std::to_underlying(id);
}

}  // namespace pt::sim::battle
