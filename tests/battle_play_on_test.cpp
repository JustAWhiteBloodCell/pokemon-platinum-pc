// Playing on where a rule is not measured (docs/design/battle-engine.md, Playing on): every trainer battle on the
// story's required path is played to its end, from the player's ROM, by two parties and several seeds, with no choice
// refused. PT_PLAY_ON_SEEDS sets the seeds; PT_PLAY_ON_STRICT=1 counts instead how many battles stop without it.

#include "sim/battle/play_on.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "rom_fixture.h"
#include "sim/wild.h"

using namespace pt;
using namespace pt::sim;

namespace {

struct Fight {
	const char *name;
	std::uint16_t first, partner, second;
};
constexpr std::array<Fight, 26> kFights{{
	{"rival, Hearthome", 471, 0, 0}, {"Gardenia", 315, 0, 0}, {"Jupiter, Eterna", 406, 0, 0},
	{"Fantina", 318, 0, 0}, {"Maylene", 317, 0, 0}, {"Veilstone's pair", 848, 624, 849},
	{"rival, Pastoria", 474, 0, 0}, {"Wake", 316, 0, 0}, {"grunt, Celestic", 416, 0, 0},
	{"Cyrus, Celestic", 913, 0, 0}, {"rival, Canalave", 477, 0, 0}, {"Byron", 250, 0, 0},
	{"Saturn, Valor", 408, 0, 0}, {"Mars, Verity", 405, 0, 0}, {"Candice", 319, 0, 0}, {"Cyrus, HQ", 403, 0, 0},
	{"Saturn, HQ", 409, 0, 0}, {"Spear Pillar", 528, 619, 407}, {"Cyrus, Distortion", 404, 0, 0},
	{"Volkner", 320, 0, 0}, {"rival, League", 480, 0, 0}, {"Aaron", 261, 0, 0}, {"Bertha", 262, 0, 0},
	{"Flint", 263, 0, 0}, {"Lucian", 264, 0, 0}, {"Champion", 267, 0, 0},
}};

struct Member {
	std::uint16_t species;
	std::array<std::uint16_t, 4> moves;
};
using Party = std::array<Member, 6>;
constexpr std::array<Party, 2> kParties{{
	// most of them species with two abilities, which the trainer's AI has to guess
	{{{389, {89, 75, 431, 44}}, {398, {98, 97, 332, 36}}, {405, {209, 44, 242, 98}}, {419, {453, 57, 127, 129}},
	  {443, {337, 28, 163, 82}}, {437, {95, 326, 157, 60}}}},
	// one ability each
	{{{392, {53, 157, 332, 89}}, {395, {57, 58, 89, 430}}, {389, {89, 75, 157, 231}}, {445, {337, 89, 157, 163}},
	  {466, {85, 9, 129, 89}}, {467, {53, 85, 129, 94}}}},
}};
constexpr std::uint8_t kFullPp = 30;
constexpr int kTurnsMost = 400;

// The slot with the best power by type and accuracy.
std::uint8_t bestMove(const battle::Battler &me, const battle::Battler &foe, const battle::Data &data) {
	double best = -1;
	std::uint8_t pick = 0;
	for (std::uint8_t i = 0; i < me.moves.size(); ++i) {
		if (me.moves[i] == 0 || me.pp[i] == 0) {
			continue;
		}
		const auto &m = data.moves[me.moves[i]];
		const bool own = m.type == me.types[0] || m.type == me.types[1];
		const double score = m.power * (own ? 1.5 : 1.0) * battle::typeScore(m.type, foe.types, data.types, 40) *
		                     (m.accuracy != 0 ? m.accuracy : 100);
		if (score > best) {
			best = score;
			pick = i;
		}
	}
	return pick;
}

// One choice of the battle that is on: the first of the party able to replace a fainted one, else the best move.
rom::Result<void> choice(wild::State &s, const wild::World &world) {
	const auto done = [](const auto &r) { return r ? rom::Result<void>{} : std::unexpected(r.error()); };
	if (s.switchOffered) {
		return wild::answer(s, world, std::nullopt);
	}
	if (s.doubles) {
		const battle::BattleState &d = *s.doubles;
		if (d.replacing != battle::kNoBattler) {
			for (std::uint8_t m = 0; m < s.party.size(); ++m) {
				if (battle::able(s.party[m]) && !std::ranges::contains(s.doublesMembers, m)) {
					return wild::replaceDouble(s, world, m);
				}
			}
		}
		const std::uint8_t foe = d.battlers[1].hp != 0 ? 1 : 3;
		return done(wild::chooseDouble(
			s, world, {{{.slot = bestMove(d.battlers[0], d.battlers[foe], world.battle), .target = foe},
		                {.slot = bestMove(d.battlers[2], d.battlers[foe], world.battle), .target = foe}}}));
	}
	if (wild::waiting(s)) {
		const auto next = std::ranges::find_if(s.party, [](const auto &p) { return battle::able(p); });
		const auto member = static_cast<std::uint8_t>(next - s.party.begin());
		return done(wild::choose(s, world, {.kind = wild::Choice::Kind::Switch, .member = member}));
	}
	const auto &b = s.battle->battlers;
	return done(wild::choose(s, world, {.slot = bestMove(b[0], b[1], world.battle)}));
}

// The refusal that stopped the battle, or none.
std::string play(wild::State &s, const wild::World &world) {
	for (int turn = 0; turn < kTurnsMost && (s.battle || s.doubles); ++turn) {
		if (auto r = choice(s, world); !r) {
			return r.error().message;
		}
	}
	return s.battle || s.doubles ? "not over" : "";
}

// The party at `level`, each move with full PP.
wild::State partyOf(const wild::World &world, const Party &members, std::uint8_t level) {
	wild::State s;
	Lcg rng{1234};
	for (const Member &m : members) {
		auto made = battle::givenPokemon(rng, m.species, level, world.battle);
		PT_CHECK(made.has_value());
		if (made) {
			made->moves = m.moves;
			made->pp.fill(kFullPp);
			s.party.push_back(*made);
		}
	}
	return s;
}

// Each fight by each party, `seeds` times: how many stopped, and why.
int playAll(const wild::World &world, int seeds, std::map<std::string, int> &why) {
	int stopped = 0;
	for (const Fight &f : kFights) {
		for (const Party &members : kParties) {
			const wild::TrainerStart start{.enemy1 = f.first, .partner = f.partner, .enemy2 = f.second};
			std::uint8_t level = 1;
			for (const std::uint16_t t : {f.first, f.second}) {
				for (const auto &m : world.battle.parties[t]) {
					level = std::max(level, static_cast<std::uint8_t>(m.level));
				}
			}
			const wild::State from = partyOf(world, members, level);
			int here = 0;
			for (int seed = 0; seed < seeds; ++seed) {
				wild::State s = from;
				s.battleSeed = static_cast<std::uint32_t>(seed * 7919 + 13);
				auto begun = wild::beginTrainer(s, world, start);
				const std::string stop = begun ? play(s, world) : begun.error().message;
				if (!stop.empty()) {
					++here;
					++why[stop];
				}
			}
			if (here != 0) {
				std::printf("battle_play_on_test: %s, party %d: %d of %d stopped\n", f.name,
				            static_cast<int>(&members - kParties.data()), here, seeds);
			}
			stopped += here;
		}
	}
	return stopped;
}

// A lead at 1 HP under each loss of the turn's end faints there; the battle waits for the next member and goes on to
// its end. A scripted wild battle begins with each lead whose ability is not played, and a held item that is not
// played with the one move left barred by Torment leaves a choice.
void namedCases(const wild::World &world) {
	struct Case {
		const char *name;
		std::uint32_t condition, moveEffects;
		battle::Weather weather;
	};
	constexpr std::array<Case, 5> kFaints{{
		{"a hold", battle::kTrapTurns, 0, battle::Weather::None},
		{"a curse", battle::kCursed, 0, battle::Weather::None},
		{"Leech Seed", 0, battle::kSeeded | 1, battle::Weather::None},
		{"sand", 0, 0, battle::Weather::Sand},
		{"hail", 0, 0, battle::Weather::Hail},
	}};
	constexpr std::uint16_t kSplashMove = 150, kTrainer = 4, kZone = 342;
	for (const Case &c : kFaints) {
		wild::State s = partyOf(world, kParties[1], 30);
		PT_CHECK(wild::beginTrainer(s, world, {.enemy1 = kTrainer}).has_value() && s.battle);
		if (!s.battle) {
			return;
		}
		battle::Battler &lead = s.battle->battlers[0];
		lead.hp = 1;
		lead.condition = c.condition;
		lead.moveEffects = c.moveEffects;
		lead.moves[0] = kSplashMove;
		s.battle->battlers[1].moves = {kSplashMove, 0, 0, 0};
		s.battle->trapper[0] = 1;
		s.battle->weather = c.weather;
		s.battle->weatherLeft = 3;
		PT_CHECK(wild::choose(s, world, {.slot = 0}).has_value());
		const bool waits = s.battle && s.battle->battlers[0].hp == 0 && wild::waiting(s);
		const std::string stop = play(s, world);
		if (!waits || !stop.empty()) {
			std::printf("battle_play_on_test: %s: waits %d, %s\n", c.name, waits ? 1 : 0, stop.c_str());
		}
		PT_CHECK(waits && stop.empty() && s.last == wild::Outcome::Won);
	}

	for (const auto lead : {battle::Ability::Synchronize, battle::Ability::CuteCharm, battle::Ability::CompoundEyes}) {
		wild::State s = partyOf(world, kParties[1], 30);
		s.party[0].ability = battle::raw(lead);
		PT_CHECK(wild::beginScripted(s, world, kZone, 0, 442, 25).has_value() && play(s, world).empty());
	}

	// Fly from the player, and Giratina with its own move, which has no rule yet.
	constexpr std::uint16_t kFly = 19, kShadowForce = 467, kGiratina = 487;
	wild::State fly = partyOf(world, kParties[1], 47);
	fly.party[0].moves = {kFly, 0, 0, 0};
	PT_CHECK(wild::beginScripted(fly, world, kZone, 0, kGiratina, 47).has_value() && fly.battle);
	if (fly.battle) {
		fly.battle->battlers[1].moves = {kShadowForce, 0, 0, 0};
		PT_CHECK(play(fly, world).empty());
	}

	wild::State s = partyOf(world, kParties[1], 30);
	constexpr std::uint16_t kLifeOrb = 270;
	s.party[0].item = kLifeOrb;
	PT_CHECK(wild::beginTrainer(s, world, {.enemy1 = kTrainer}).has_value() && s.battle);
	s.battle->battlers[0].pp = {5, 0, 0, 0};
	s.battle->battlers[0].condition = battle::kTormented;
	s.battle->used[0] = s.battle->battlers[0].moves[0];
	PT_CHECK(wild::choose(s, world, {.slot = 0}).has_value() && play(s, world).empty());
}

void sameTwice(const wild::World &world) {
	std::array<std::uint32_t, 2> ends{};
	for (std::uint32_t &end : ends) {
		wild::State s;
		Lcg rng{1234};
		s.party.push_back(*battle::givenPokemon(rng, 437, 62, world.battle));
		s.battleSeed = 77;
		PT_CHECK(wild::beginTrainer(s, world, {.enemy1 = 267}).has_value());
		PT_CHECK(choice(s, world).has_value());
		end = s.battle ? s.battle->rng.state : 0;
	}
	PT_CHECK(ends[0] == ends[1]);
}

// The policy alone, with no ROM: off, a rule not measured is an error; on, it is noted and passed.
void policy() {
	battle::Data data;
	data.moves.resize(3);
	data.moves[1].power = 40;
	data.moves[1].effect = 5;
	data.moves[2].kind = battle::raw(battle::MoveKind::Status);
	PT_CHECK(!battle::unmeasured(data, "a rule").has_value());
	int noted = 0;
	battle::playOnIn(data, [&](const std::string &m) { noted += m == "a rule"; });
	PT_CHECK(battle::unmeasured(data, "a rule").has_value() && noted == 1);
	const battle::Data &plain = *data.playOn->plain;
	PT_CHECK(plain.moves[1].effect == battle::raw(battle::Effect::PlainDamage) && data.moves[1].effect == 5);
	PT_CHECK(plain.moves[2].effect == battle::raw(battle::Effect::Splash));

	battle::BattleState state;
	state.battlers[0].ability = 9;
	battle::Turn turn;
	int tries = 0;
	bool skipped = false;
	const auto never = [&](const battle::Data &) -> battle::Result<void> {
		++tries;
		state.battlers[0].hp = 7;
		return std::unexpected(rom::Error{"a part"});
	};
	PT_CHECK(battle::orLess(state, turn, data, never, [] {}, [&] { skipped = true; }).has_value());
	PT_CHECK(tries == 3 && skipped && state.battlers[0].hp == 0 && state.battlers[0].ability == 9);
}

}  // namespace

int main() {
	policy();
	if (const char *rom = std::getenv("PT_ROM"); rom != nullptr) {
		const auto image = rom::Image::load(rom);
		PT_CHECK(image.has_value());
		if (!image) {
			return 1;
		}
		auto world = wild::readWorld(*image);
		PT_CHECK(world.has_value());
		const char *asked = std::getenv("PT_PLAY_ON_SEEDS");
		const int seeds = asked != nullptr ? std::atoi(asked) : 3;
		const bool strict = std::getenv("PT_PLAY_ON_STRICT") != nullptr;
		if (world) {
			std::map<std::string, int> passed, why;
			if (!strict) {
				battle::playOnIn(world->battle, [&](const std::string &m) { ++passed[m]; });
				sameTwice(*world);
				namedCases(*world);
			}
			const int stopped = playAll(*world, seeds, why);
			const auto battles = static_cast<int>(kFights.size() * kParties.size()) * seeds;
			std::printf("battle_play_on_test: %d of %d battles played to their end, %zu kinds of rule passed over\n",
			            battles - stopped, battles, passed.size());
			for (const auto &[message, times] : asked != nullptr && !strict ? passed : why) {
				std::printf("  %d %s\n", times, message.c_str());
			}
			for (const auto &[message, times] : why) {
				std::printf("  stopped %d: %s\n", times, message.c_str());
			}
			PT_CHECK(strict || stopped == 0);
		}
	}
	return pt::test::finish("battle_play_on_test");
}
