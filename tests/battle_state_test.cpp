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
#include "sim/battle/play_on.h"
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
	s.battlers[0].ppUps = {3, 0, 1, 2};
	s.chant = {3, 0};
	s.trapper = {1, kNoBattler, kNoBattler, kNoBattler};
	s.trapMove = {35, 0, 0, 250};
	s.foeHpSeen = 613;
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
	// The version before, whole and with its own checksum (FNV-1a over all but the last 4 bytes), is refused as such.
	const auto sealed = [](std::vector<std::uint8_t> file) {
		std::uint32_t h = 2166136261u;
		for (std::size_t i = 0; i + 4 < file.size(); ++i) {
			h = (h ^ file[i]) * 16777619u;
		}
		for (std::size_t i = 0; i < 4; ++i) {
			file[file.size() - 4 + i] = static_cast<std::uint8_t>(h >> (8 * i));
		}
		return file;
	};
	PT_CHECK(sealed(bytes) == bytes);
	auto older = bytes;
	--older[4];
	const auto refused = load(sealed(older));
	PT_CHECK(!refused && refused.error().message == "a battle state of another version");
	BattleState high = s;
	high.battlers[1].stages[Speed] = 13;
	PT_CHECK(!load(save(high)));
	BattleState chanted = s;
	chanted.chant[1] = 6;
	PT_CHECK(!load(save(chanted)));
	BattleState screened = s;
	screened.screens[0][kLightScreen] = kScreenTurns + kLongerTurns + 1;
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

// The foe's HP as anyone last came in: from the start, not changed by a hit, taken anew by a switch; a turn played again
// from a save gives the same.
void foesHpSeen() {
	const Data d = data();
	BattleState s = begin(Kind::Wild, wild(9).battlers[0], wild(9).battlers[1], 9, false, d);
	const std::uint16_t full = s.battlers[1].hp;
	PT_CHECK(full > 0 && s.foeHpSeen == full);
	s.battlers[1].hp = s.battlers[1].maxHp = 300;
	s.battlers[0].moves[0] = 99;
	auto hit = step(s, {.enemySlot = 0}, d);
	PT_CHECK(hit && s.battlers[1].hp < 300 && s.foeHpSeen == full);
	const auto kept = save(s);
	Battler newcomer = s.battlers[0];
	newcomer.species = 1;
	const std::uint16_t before = s.battlers[1].hp;
	auto t = step(s, {.enemySlot = 0, .switchTo = newcomer}, d);
	PT_CHECK(t && s.foeHpSeen == before);
	auto again = load(kept);
	PT_CHECK(again && again->foeHpSeen == full && step(*again, {.enemySlot = 0, .switchTo = newcomer}, d) && *again == s);
}

// A called move the data does not have, in a state that loads: no reading past the table; the turn is refused and
// changes nothing, or with playing on the battler struggles.
void calledPastTheTable() {
	for (const bool playsOn : {false, true}) {
		Data d = data();
		if (playsOn) {
			playOnIn(d, {});
		}
		BattleState s = wild(9);
		s.battlers[0].called = static_cast<std::uint16_t>(d.moves.size());
		s.battlers[0].condition |= kChargeLock;
		auto back = load(save(s));
		PT_CHECK(back && *back == s);
		PT_CHECK(!airborne(s.battlers[0], d) && !underground(s.battlers[0], d) && !vanished(s.battlers[0], d));
		const auto slot = lockedSlot(s.battlers[0], d);
		PT_CHECK(slot && aimed(s, 0, {.slot = *slot, .target = 1}, d).has_value() == playsOn);
		PT_CHECK(step(s, {.player = {Choice{.slot = *slot, .target = 1}}, .enemySlot = 0}, d).has_value() == playsOn);
		PT_CHECK(playsOn || (back && s == *back));
	}
}

}  // namespace

int main() {
	saveAndLoad();
	calledPastTheTable();
	foesHpSeen();
	return test::finish("battle_state_test");
}
