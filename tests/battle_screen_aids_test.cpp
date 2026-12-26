// What the battle says of a bag item used on a battler that is out (docs/design/battle-view.md, An item used).

#include <cstdint>
#include <utility>
#include <vector>

#include "apps/battle_screen_aids.h"
#include "battle_screen.h"
#include "rom_fixture.h"

namespace pt::battle_screen_test {

namespace {

using sim::battle::Stage;
using Aid = sim::battle::Turn::Aid;
using Lines = std::vector<std::uint16_t>;

constexpr std::uint16_t kItem = 17;

// The beats of `aid`, used on its battler at `hp`, in a trainer's battle.
std::vector<Beat> told(const Aid &aid, std::uint16_t hp = 10, const apps::Pacing &pacing = {}) {
	const auto words = text();
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Trainer), data(), words, {});
	s.beats.clear();
	s.trainerNames = {{{1}, {2}}};
	std::array<std::uint16_t, 2> now{hp, hp};
	apps::battle_parts::tellAid(apps::battle_parts::tellerOf(s, words, pacing), aid, now);
	PT_CHECK(aid.item == 0 || now[aid.battler] == aid.hp);
	return {s.beats.begin(), s.beats.end()};
}

Lines linesOf(const std::vector<Beat> &beats) {
	Lines out;
	for (const Beat &b : beats) {
		if (b.kind == Beat::Kind::Line) {
			out.push_back(b.entry);
		}
	}
	return out;
}

void players() {
	const auto potion = told({.item = kItem, .hp = 15, .heals = true});
	PT_CHECK((linesOf(potion) == Lines{1206, 1214}) && potion.front().item == kItem && potion.front().moveFirst && potion.back().number == 5);
	PT_CHECK(potion[potion.size() - 2].kind == Beat::Kind::Drain && potion[potion.size() - 2].hp == 15);
	const auto after = [](Aid aid) {
		aid.item = kItem;
		aid.hp = 10;
		const Lines lines = linesOf(told(aid));
		PT_CHECK(lines.size() == 2 && lines.front() == 1206);
		return lines.back();
	};
	PT_CHECK(after({.cured = sim::battle::kPoisoned}) == 1207 && after({.cured = sim::battle::kParalysed}) == 1208);
	PT_CHECK(after({.cured = sim::battle::kBurned}) == 1209 && after({.cured = 2}) == 1210 && after({.cured = sim::battle::kFreezeBit}) == 1211);
	PT_CHECK(after({.calmed = true}) == 1212 && after({.unloved = true}) == 1213);
	PT_CHECK(after({.calmed = true, .broad = true}) == 1229 && after({.cured = sim::battle::kBurned, .broad = true, .heals = true}) == 1250);
	PT_CHECK(after({.raised = Stage::Attack}) == 1203 && after({.guards = true}) == 1204 && after({.focuses = true}) == 1205);
	// With the battle scene off the lines alone, and the HP bar; nothing for an action with no item's name.
	apps::Pacing still;
	still.move = still.moveNoScene;
	PT_CHECK(told({.item = kItem, .hp = 15}, 10, still).size() == 3 && told({.hp = 15}).empty());
}

void trainers() {
	const auto potion = told({.item = kItem, .battler = 1, .hp = 15, .heals = true});
	PT_CHECK(linesOf(potion) == Lines{858} && potion[0].number == 1516 && potion[1].side == apps::kFoeTrainer && potion[1].item == kItem);
	PT_CHECK(std::ranges::count(potion, Beat::Kind::Drain, &Beat::kind) == 1);
	const auto after = [](Aid aid) {
		aid.item = kItem;
		aid.battler = 1;
		aid.hp = 10;
		const auto beats = told(aid);
		PT_CHECK((linesOf(beats).size() == 2) && beats.back().item == kItem);
		return beats.back().entry;
	};
	PT_CHECK(after({.cured = sim::battle::kPoisoned}) == 880 && after({.cured = sim::battle::kParalysed}) == 877 && after({.cured = 1}) == 889);
	PT_CHECK(after({.cured = sim::battle::kBurned}) == 883 && after({.cured = sim::battle::kFreezeBit}) == 886 && after({.calmed = true}) == 892);
	PT_CHECK(after({.raised = Stage::Speed}) == 758);
}

// In a turn a trainer's item is told before the player's move, the player's before the foe's.
void inTurns() {
	auto d = data();
	const auto words = text();
	for (const std::uint8_t b : {std::uint8_t{0}, std::uint8_t{1}}) {
		apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Trainer), d, words, {});
		s.beats.clear();
		s.trainerNames = {{{1}, {2}}};
		sim::battle::Turn turn;
		turn.aids.push_back({.item = kItem, .battler = b, .hp = s.shown.battlers[b].hp, .raised = Stage::Attack});
		turn.actions.push_back({.battler = static_cast<std::uint8_t>(b ^ 1u), .target = b, .move = 33, .hit = true, .damage = 1});
		apps::playTurn(s, turn, std::nullopt, std::nullopt, d, words, {});
		const Lines lines = linesOf({s.beats.begin(), s.beats.end()});
		PT_CHECK(lines.size() == 3 && lines[0] == (b == 0 ? 1206 : 858) && lines[1] == (b == 0 ? 1203 : 758));
	}
}

}  // namespace

void aids() {
	players();
	trainers();
	inTurns();
}

}  // namespace pt::battle_screen_test
