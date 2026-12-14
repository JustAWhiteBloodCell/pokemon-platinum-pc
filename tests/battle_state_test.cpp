// Save and load of the battle state (docs/design/battle-engine.md, Save).

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "battle_fixture.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle/turn.h"
#include "sim/rng.h"

using namespace pt;
using namespace pt::test::battle;

namespace {

void saveAndLoad() {
	BattleState s = wild(0xDEADBEEF);
	s.battlers[1].personality = 0xB41DB491;
	s.battlers[1].ivs = 0x18A6CBD5;
	s.battlers[1].item = 0x1234;
	s.kind = Kind::Trainer;
	s.aiFlags = 0x23;
	s.criticals = false;
	s.turns = 3;
	s.battlers[0].stages[Attack] = 4;
	s.chant = {3, 0};
	s.arrived = {0, 2, 0, 0};
	s.followed = {kNoBattler, 1};
	s.screens = {{{2, 0}, {0, 5}}};
	s.used = {33, 0, 45, 102};
	s.gravity = 3;
	s.toxicSpikes = {0, 2};
	s.terrain = 7;
	auto bytes = save(s);
	auto back = load(bytes);
	PT_CHECK(back && *back == s);
	auto damaged = bytes;
	damaged[20] ^= 1;
	PT_CHECK(!load(damaged));
	PT_CHECK(!load(std::vector<std::uint8_t>(bytes.begin(), bytes.end() - 1)));
	auto other = bytes;
	other[4] ^= 0x40;
	PT_CHECK(!load(other));
	BattleState high = s;
	high.battlers[1].stages[Speed] = 13;
	PT_CHECK(!load(save(high)));
	BattleState chanted = s;
	chanted.chant[1] = 6;
	PT_CHECK(!load(save(chanted)));
	BattleState screened = s;
	screened.screens[0][kLightScreen] = kScreenTurns + 1;
	PT_CHECK(!load(save(screened)));
	BattleState spiked = s;
	spiked.toxicSpikes[0] = kToxicSpikesMost + 1;
	PT_CHECK(!load(save(spiked)));
	BattleState heavy = s;
	heavy.gravity = kGravityTurns + 1;
	PT_CHECK(!load(save(heavy)));
	BattleState locked = s;
	locked.locked[0] = 3;
	PT_CHECK(!load(save(locked)));
	BattleState over = s;
	over.battlers[0].hp = over.battlers[0].maxHp + 1;
	PT_CHECK(!load(save(over)));
	// A battler's egg byte and its form, before its ball and egg place, the last of its bytes: kept; the egg refused
	// past 1, the form past 31.
	Battler egg = s.battlers[0];
	egg.egg = true;
	egg.form = kFormMost;
	egg.ball = kLuxuryBall;
	egg.eggPlace = 2000;
	std::vector<std::uint8_t> one;
	saveBattler(one, egg);
	std::size_t at = 0;
	auto read = loadBattler(one, at);
	PT_CHECK(one.size() == kBattlerBytes && read && *read == egg && at == kBattlerBytes);
	constexpr std::size_t kFormFromEnd = 4, kEggFromEnd = 5;  // the ball, 1 byte, and the egg place, 2, after
	one[one.size() - kFormFromEnd] = kFormMost + 1;
	at = 0;
	PT_CHECK(!loadBattler(one, at));
	one[one.size() - kFormFromEnd] = kFormMost;
	one[one.size() - kEggFromEnd] = 2;
	at = 0;
	PT_CHECK(!loadBattler(one, at));
}

}  // namespace

int main() {
	saveAndLoad();
	return test::finish("battle_state_test");
}
