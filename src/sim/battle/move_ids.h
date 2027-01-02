#pragma once

#include <array>
#include <cstdint>

// The moves the battle engine knows by number; constants.h has its other numbers.
namespace pt::sim::battle {

// Moves the engine names (moves.md: move ids).
enum class MoveId : std::uint16_t {
	SonicBoom = 49,
	GyroBall = 360,
	TrickRoom = 433,
	Earthquake = 89,
	Magnitude = 222,
	Blizzard = 59,
	Transform = 144,
	Mimic = 102,
	Sketch = 166,
	MirrorMove = 119,
	Encore = 227,
	Struggle = 165,
	LeechSeed = 73,
	Spikes = 191,
	ToxicSpikes = 390,
	StealthRock = 446,
	SeismicToss = 69,
	NightShade = 101,
	FutureSight = 248,
	HelpingHand = 270,
	SleepTalk = 214,
	Snatch = 289,
	Acupressure = 367,
	Tailwind = 366,
	Reflect = 115,
	LightScreen = 113,
	Mist = 54,
	Safeguard = 219,
	LuckyChant = 381,
	Gravity = 356,
	Roar = 46,
	Whirlwind = 18,
	Snore = 173,
	Imprison = 286,
	DoomDesire = 353,
	Discharge = 435,
	Surf = 57,
	Protect = 182,
	Endure = 203,
	Detect = 197,
	Growl = 45,
	Sing = 47,
	Supersonic = 48,
	Screech = 103,
	Uproar = 253,
	HyperVoice = 304,
	MetalSound = 319,
	GrassWhistle = 320,
	BugBuzz = 405,
	Chatter = 448,
};

// Soundproof (battle.md, Abilities): the sound moves it blocks, and the trainer AI's list, which leaves out
// Hyper Voice.
inline constexpr std::array kSoundMoves{
	MoveId::Growl,      MoveId::Roar,         MoveId::Sing,       MoveId::Supersonic,
	MoveId::Screech,    MoveId::Snore,        MoveId::Uproar,     MoveId::MetalSound,
	MoveId::GrassWhistle, MoveId::HyperVoice, MoveId::BugBuzz,    MoveId::Chatter};
inline constexpr std::array kAiSoundMoves{
	MoveId::Growl,      MoveId::Roar,         MoveId::Sing,       MoveId::Supersonic,
	MoveId::Screech,    MoveId::Snore,        MoveId::Uproar,     MoveId::MetalSound,
	MoveId::GrassWhistle, MoveId::BugBuzz,    MoveId::Chatter};

}  // namespace pt::sim::battle
