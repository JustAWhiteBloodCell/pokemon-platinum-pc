#pragma once

// Synthetic battle data and states for the battle tests: moves numbered as the ROM's, with the fields the harness
// runs used.

#include <cstdint>

#include "sim/battle.h"
#include "sim/rng.h"

namespace pt::test::battle {

using namespace pt::sim::battle;
using formats::move::Move;
using sim::Lcg;

inline Move mv(std::uint16_t effect, std::uint8_t kind, std::uint8_t power, std::uint8_t type, std::uint8_t accuracy,
        std::int8_t priority = 0) {
	Move m;
	m.effect = effect;
	m.kind = kind;
	m.power = power;
	m.type = type;
	m.accuracy = accuracy;
	m.pp = 30;
	m.priority = priority;
	return m;
}

inline Move mv(Effect effect, std::uint8_t kind, std::uint8_t power, std::uint8_t type, std::uint8_t accuracy,
               std::int8_t priority = 0) {
	return mv(raw(effect), kind, power, type, accuracy, priority);
}

// Moves numbered as the ROM's, with the fields the harness runs used.
inline Data data() {
	Data d;
	d.moves.resize(438);
	d.moves[10] = mv(0, 0, 40, 0, 100);
	d.moves[33] = mv(0, 0, 35, 0, 95);
	d.moves[43] = mv(19, 2, 0, 0, 100);
	d.moves[45] = mv(18, 2, 0, 0, 100);
	d.moves[52] = mv(227, 1, 40, 10, 100);  // not the ROM's: a Fire move of effect 227 (Metal Burst), which is not played
	d.moves[84] = mv(Effect::ParalysisChance, 1, 40, 12, 100);
	d.moves[84].effectChance = 10;
	d.moves[48] = mv(Effect::Confuse, 2, 0, 0, 55);
	d.moves[98] = mv(103, 0, 40, 0, 100, 1);
	d.moves[99] = mv(0, 0, 40, 0, 100, 1);  // not the ROM's: plain damage at priority +1
	d.moves[110] = mv(11, 2, 0, 11, 0);
	d.moves[101] = mv(Effect::NeverMiss, 1, 60, 0, 0);  // not the ROM's number: Swift, no accuracy
	d.moves[117] = mv(Effect::Bide, 0, 1, 0, 0, 1);
	d.moves[112] = mv(211, 2, 0, 14, 0);  // not the ROM's number: Calm Mind
	d.moves[113] = mv(Effect::LuckyChant, 2, 0, 0, 0);  // not the ROM's number: Lucky Chant
	d.moves[114] = mv(Effect::LockOn, 2, 0, 0, 0);       // not the ROM's number: Lock-On
	d.moves[115] = mv(0, 0, 40, 0, 1);           // not the ROM's: plain damage at accuracy 1
	d.moves[116] = mv(Effect::RecoilThird, 0, 120, 0, 100);       // not the ROM's number: Brave Bird, as Normal
	d.moves[118] = mv(Effect::LowerOwnDefences, 0, 120, 0, 100);  // not the ROM's number: Close Combat, as Normal
	d.moves[119] = mv(Effect::DoubleHit, 0, 35, 0, 100);          // not the ROM's number: Double Hit, accuracy 100
	d.moves[120] = mv(Effect::Foresight, 2, 0, 0, 0);             // not the ROM's number: Foresight
	d.moves[121] = mv(Effect::MeanLook, 2, 0, 0, 0);              // not the ROM's number: Mean Look
	d.moves[165] = mv(49, 0, 50, 0, 0);  // Struggle: power 50, no accuracy; its own effect is not read
	d.moves[340] = mv(Effect::Bounce, 0, 85, 2, 85);
	d.moves[340].effectChance = 30;
	d.moves[369] = mv(Effect::UTurn, 0, 70, 6, 100);
	d.moves[156] = mv(Effect::Rest, 2, 0, 14, 0);
	d.moves[349] = mv(Effect::DragonDance, 2, 0, 16, 0);
	d.moves[91] = mv(Effect::Dig, 0, 80, 4, 100);
	d.moves[211] = mv(Effect::RaiseDefenceChance, 0, 70, 8, 90);
	d.moves[80] = mv(Effect::Rampage, 1, 90, 12, 100);
	d.moves[262] = mv(Effect::Memento, 2, 0, 17, 100);
	d.moves[437] = mv(Effect::SpAttackFall, 1, 140, 12, 90);
	d.moves[437].effectChance = 100;
	d.moves[378] = mv(Effect::WringOut, 1, 1, 0, 100);
	d.moves[76] = mv(Effect::SolarBeam, 1, 120, 12, 100);
	d.moves[387] = mv(Effect::LastResort, 0, 130, 0, 100);
	d.moves[272] = mv(Effect::RolePlay, 2, 0, 14, 0);
	d.moves[80].target = raw(Target::RandomFoe);
	d.moves[244] = mv(Effect::PsychUp, 2, 0, 0, 0);
	d.moves[278] = mv(Effect::Recycle, 2, 0, 0, 0);
	d.moves[281] = mv(Effect::Yawn, 2, 0, 0, 0);
	d.moves[362] = mv(Effect::Brine, 1, 65, 11, 100);
	d.moves[374] = mv(Effect::Fling, 0, 0, 17, 100);
	d.moves[251] = mv(Effect::BeatUp, 0, 10, 17, 100);
	d.moves[390] = mv(Effect::ToxicSpikes, 2, 0, 3, 0);
	d.moves[390].target = raw(Target::FoeSide);
	d.moves[349].target = raw(Target::User);
	d.moves[156].target = raw(Target::User);
	d.moves[278].target = raw(Target::User);
	d.moves[355] = mv(Effect::Roost, 2, 0, 2, 0);
	d.moves[355].target = raw(Target::User);
	d.moves[372] = mv(Effect::Assurance, 1, 50, 17, 100);
	d.moves[122] = mv(Effect::Haze, 2, 0, 0, 0);                  // not the ROM's number: Haze
	d.moves[122].target = raw(Target::Field);
	d.moves[123] = mv(Effect::CrashOnMiss, 0, 85, 1, 1);          // not the ROM's: Jump Kick at accuracy 1
	d.moves[124] = mv(Effect::Pursuit, 1, 40, 0, 100);            // not the ROM's number: Pursuit, as Normal
	d.moves[125] = mv(Effect::FutureSight, 1, 80, 0, 100);        // not the ROM's number: Future Sight, as Normal
	d.moves[126] = mv(Effect::Imprison, 2, 0, 0, 0);              // not the ROM's number: Imprison, as Normal
	d.moves[127] = mv(Effect::MagnetRise, 2, 0, 0, 0);            // not the ROM's number: Magnet Rise, as Normal
	d.moves[128] = mv(Effect::GyroBall, 0, 1, 0, 100);            // not the ROM's number: Gyro Ball, as Normal
	d.moves[129] = mv(Effect::Captivate, 2, 0, 0, 100);           // not the ROM's number: Captivate
	d.moves[129].target = raw(Target::BothFoes);
	for (const std::size_t self : {110u, 112u, 117u, 126u, 127u}) {
		d.moves[self].target = raw(Target::User);
	}
	d.moves[113].target = raw(Target::UserSide);
	d.types.rows = {{0, 5, 5}, {0, 6, 20}, {0, 7, 0}};
	d.types.split = 3;
	d.species.resize(4);
	d.species[3].abilities = {50, 51};  // two abilities: the trainer AI guesses one (battle.md, The AI's ability guess)
	return d;
}

inline Battler measured() {  // the stage runs' attacker and defender (battle.md, "Stages")
	Battler b;
	b.level = 50;
	b.attack = b.spAttack = 137;
	b.defence = b.spDefence = 91;
	b.types = {1, 1};
	b.hp = b.maxHp = 999;
	return b;
}

inline BattleState wild(std::uint32_t seed) {
	BattleState s;
	s.rng.state = seed;
	Battler p, e;
	p.level = 6;
	p.attack = p.defence = p.spAttack = p.spDefence = 12;
	p.speed = 13;
	p.hp = p.maxHp = 23;
	p.moves = {33, 110, 0, 0};
	p.pp = {35, 40, 0, 0};
	e.level = 3;
	e.attack = e.defence = e.spAttack = e.spDefence = 8;
	e.speed = 7;
	e.hp = e.maxHp = 16;
	e.moves = {33, 45, 0, 0};
	e.pp = {35, 40, 0, 0};
	s.battlers = {p, e};
	return s;
}

inline std::uint32_t after(std::uint32_t seed, int draws) {
	Lcg r{seed};
	for (int i = 0; i < draws; ++i)
		r.next();
	return r.state;
}

// The generator's state `draws` draws before `state`.
inline std::uint32_t before(std::uint32_t state, int draws) {
	constexpr std::uint32_t inverse = 0xEEB9EB65;  // of 0x41C64E6D mod 2^32
	for (int i = 0; i < draws; ++i)
		state = (state - 0x6073u) * inverse;
	return state;
}

}  // namespace pt::test::battle
