// The rules the story walks met in a double battle: a faint from Bide, Beat Up by a side's shared party (docs/re/battle-moves-3.md, Bide;
// battle-doubles.md, Beat Up).

#include <algorithm>

#include "battle_doubles.h"
#include "rom_fixture.h"
#include "sim/battle.h"

// Bide by the one foe that is struck: its release fells the last to strike it, and the battle goes on.
void bideFells() {
	constexpr std::uint16_t kBide = 88, kGrowl = 45;  // not the ROM's number for Bide
	Data d = data();
	d.moves[kBide] = mv(raw(Effect::Bide), raw(MoveKind::Physical), 0, raw(Target::User), 1);
	d.moves[kBide].accuracy = 0;
	BattleState s = four(20, 10, 19, 9, 0xB1DE);
	s.battlers[1].moves = {kBide, 0, 0, 0};
	s.battlers[2].moves = s.battlers[3].moves = {kGrowl, 0, 0, 0};
	s.battlers[0].hp = 3;
	bool fell = false;
	for (int turn = 0; turn < 3 && !fell; ++turn) {
		const auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		PT_CHECK(t.has_value());
		fell = s.battlers[0].hp == 0;
	}
	PT_CHECK(fell && !s.over);
}

// Beat Up strikes once for the user and once for its partner, where one trainer has both, but not for one with a status.
void beatUpDoubles() {
	constexpr std::uint16_t kBeatUp = 89, kGrowl = 45;  // not the ROM's number for Beat Up
	Data d = data();
	d.moves[kBeatUp] = mv(raw(Effect::BeatUp), raw(MoveKind::Physical), 100, raw(Target::Chosen));
	d.moves[kBeatUp].power = 10;
	for (const bool burned : {false, true}) {
		for (const std::uint8_t user : {std::uint8_t{0}, std::uint8_t{1}}) {
			BattleState s = four(20, 21, 19, 9, 0xBEA7);
			for (Battler &b : s.battlers) {
				b.moves = {kGrowl, 0, 0, 0};
			}
			s.battlers[user].moves = {kBeatUp, 0, 0, 0};
			s.battlers[user + 2u].status = burned ? kBurned : 0;
			const auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
			const auto at = t ? std::ranges::find(t->actions, user, &Action::battler) : decltype(t->actions.begin()){};
			PT_CHECK(t && at != t->actions.end() && at->hit && at->strikes == (burned ? 1 : 2));
		}
	}
}
