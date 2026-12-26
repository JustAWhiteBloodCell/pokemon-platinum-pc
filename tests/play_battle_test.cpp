// Battles from the field: from the grass, doubles, and the game's recorded walks.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <numbers>
#include <optional>
#include <sstream>
#include <set>
#include <string>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "apps/pocket_screen_menu.h"
#include "apps/swirl_screen.h"
#include "assets/zone_people.h"
#include "rom_fixture.h"
#include "sim/eggs.h"

using namespace pt;
#include "play.h"

using namespace pt;

namespace pt::play_test {

// Walks right into the grass until its battle. The people nearby draw from the field's generator too, so it is
// pinned at every update.
void walkToBattle(apps::Game &g) {
	for (int frames = 0; frames < 60 && !g.battle() && !g.doubles(); ++frames) {
		g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
		PT_CHECK(g.step({.dx = 1}));
	}
}

// One turn with the first move: of a single battle, or of the one against two wild Pokémon beside a companion.
rom::Result<sim::battle::Turn> attack(apps::Game &g) {
	if (!g.doubles()) {
		return g.choose({});
	}
	const std::uint8_t foe = g.doubles()->battlers[1].hp > 0 ? 1 : 3;
	return g.chooseDouble({sim::battle::Choice{.slot = 0, .target = foe}, sim::battle::Choice{}});
}

void grassToBattle(const rom::Image &image) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler lead;  // a level 6 Turtwig as the save's (saves.md, Party entry)
	lead.species = 387;
	lead.level = 6;
	lead.attack = 14;
	lead.defence = 13;
	lead.speed = 9;
	lead.spAttack = 11;
	lead.spDefence = 13;
	lead.hp = lead.maxHp = 23;
	lead.moves = {33, 110, 0, 0};
	lead.pp = {35, 40, 0, 0};
	options.party = {lead};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		std::fprintf(stderr, "%s\n", made.error().message.c_str());
		return;
	}
	apps::Game &g = **made;
	walkToBattle(g);
	PT_CHECK(g.battle() && g.state().x == 116 && g.state().motion == sim::Motion::Stand);
	if (!g.battle()) {
		return;
	}
	const sim::FieldState field = g.state();
	const auto &enemy = g.battle()->battlers[1];
	PT_CHECK(enemy.species != 0 && enemy.level >= 2 &&
			 enemy.level <= 3 && g.battle()->battlers[0].types[0] != 0);
	PT_CHECK(g.step({.dx = 1}) && g.state() == field && g.battle());
	const auto bytes = g.save();
	PT_CHECK(g.load(bytes) && g.save() == bytes);
	// Running: away ends the battle ran, back on the same field; a failed try leaves the battle on. Then the saved
	// battle is taken back to fight it out.
	PT_CHECK(g.choose({.kind = sim::wild::Choice::Kind::Run}));
	PT_CHECK(g.battle() || (g.wild().last == sim::wild::Outcome::Ran && g.state() == field));
	PT_CHECK(g.load(bytes) && g.save() == bytes);
	int turns = 0;
	for (; turns < 30 && g.battle(); ++turns) {
		auto t = g.choose({});
		PT_CHECK(t.has_value());
		if (!t) {
			std::fprintf(stderr, "%s\n", t.error().message.c_str());
			return;
		}
	}
	PT_CHECK(!g.battle() && g.wild().last == sim::wild::Outcome::Won && g.state() == field);
	PT_CHECK(g.wild().party[0].pp[0] == 35 - turns && g.wild().party[0].hp > 0);
	PT_CHECK(g.step({.dx = 1}) && g.state().motion != sim::Motion::Stand);
	std::printf("play_test: into the grass, a battle with species %u, won in %d turn(s)\n", enemy.species, turns);

	// Lost (battle.md, Losing): the player wakes at home, the respawn of a new game, facing up, with 8 × level 6 less
	// money; flag 0x961 is cleared, variable 0x403F set to 0, and home's script (0x7E4) runs.
	apps::PlayOptions weak = options;
	weak.party[0].hp = 1;
	weak.party[0].attack = 1;
	weak.money = 3500;
	PT_CHECK(script::setFlag(weak.scripts, 0x961, true) && script::setVariable(weak.scripts, 0x403F, 7));
	auto losing = apps::Game::create(image, weak);
	PT_CHECK(losing.has_value());
	if (!losing) {
		return;
	}
	apps::Game &l = **losing;
	walkToBattle(l);
	std::uint32_t paid = 0;
	PT_CHECK(l.doubles().has_value());  // the companion's flag is set, with trainer 7: two wild Pokémon
	for (int i = 0; i < 30 && (l.battle() || l.doubles()); ++i) {
		auto turn = attack(l);
		PT_CHECK(turn.has_value());
		if (!turn) {
			std::fprintf(stderr, "%s\n", turn.error().message.c_str());
			return;
		}
		paid = turn->moneyLost;
	}
	PT_CHECK(!l.battle() && !l.doubles() && l.wild().last == sim::wild::Outcome::Lost);
	PT_CHECK(l.state().zone == 414 && l.state().x == 8 && l.state().z == 8 && l.state().facing == sim::Facing::Up);
	// The white-out makes home's outside tile the escape location (field-movement.md, From the party menu).
	PT_CHECK(l.state().escape == (sim::Location{411, 116, 886, sim::Facing::Down}));
	PT_CHECK(paid == 48 && l.wild().money == 3500 - 48 && l.wild().respawn == sim::wild::homeRespawn);
	PT_CHECK(!*script::flag(l.scripts(), 0x961) && *script::variable(l.scripts(), 0x403F) == 0);
	PT_CHECK(!l.scripts().contexts.empty() && l.scripts().number == 0x7E4);
	int woke = 0;
	for (; woke < 3000 && !l.scripts().contexts.empty(); ++woke) {
		PT_CHECK(l.step({}, woke % 8 == 0));
	}
	std::printf("play_test: lost, woke in zone %u at (%d, %d); home's script %s after %d frames%s%s; HP %u\n",
	            l.state().zone, l.state().x, l.state().z, l.scripts().contexts.empty() ? "ended" : "still runs", woke,
	            l.scriptError().empty() ? "" : ", error: ", l.scriptError().c_str(), l.wild().party[0].hp);

	// Both down with nobody left is lost too (battle.md, The order at the turn's end), and wakes the player at home.
	apps::PlayOptions both = options;
	both.money = 3500;
	both.party.resize(1);
	both.party[0].moves = {120, 0, 0, 0};  // Self-Destruct
	both.party[0].pp = {5, 0, 0, 0};
	both.party[0].attack = both.party[0].speed = 500;
	auto blast = apps::Game::create(image, both);
	PT_CHECK(blast.has_value());
	if (!blast) {
		return;
	}
	apps::Game &x = **blast;
	walkToBattle(x);
	const auto boom = x.battle() ? x.choose({}) : std::unexpected(rom::Error{"no battle"});
	PT_CHECK(boom && !x.battle() && x.wild().last == sim::wild::Outcome::Lost && boom->gains.empty() && boom->moneyLost == 48);
	PT_CHECK(x.state().zone == 414 && !x.scripts().contexts.empty() && x.scripts().number == 0x7E4);

	// With respawn id 2 the player wakes in the Pokémon Center of zone 420, whose script (0x7E5) heals the party.
	weak.respawn = 2;
	auto atCentre = apps::Game::create(image, weak);
	PT_CHECK(atCentre.has_value());
	if (!atCentre) {
		return;
	}
	apps::Game &c = **atCentre;
	walkToBattle(c);
	for (int i = 0; i < 30 && (c.battle() || c.doubles()); ++i) {
		PT_CHECK(attack(c));
	}
	PT_CHECK(c.state().zone == 420 && c.state().x == 8 && c.state().z == 6 && c.scripts().number == 0x7E5);
	PT_CHECK(c.wild().party[0].hp == 0 && c.wild().party[0].pp[0] < 35);
	int healed = 0;
	for (; healed < 6000 && !c.scripts().contexts.empty(); ++healed) {
		PT_CHECK(c.step({}, healed % 8 == 0));
	}
	PT_CHECK(c.scripts().contexts.empty() && c.scriptError().empty());
	PT_CHECK(c.wild().party[0].hp == c.wild().party[0].maxHp && c.wild().party[0].pp[0] == 35 &&
	         c.wild().party[0].pp[1] == 40);
	std::printf("play_test: lost, woke in zone 420; the Pokémon Center's script %s after %d frames%s%s; HP %u of %u\n",
	            c.scripts().contexts.empty() ? "ended" : "still runs", healed, c.scriptError().empty() ? "" : ", error: ",
	            c.scriptError().c_str(), c.wild().party[0].hp, c.wild().party[0].maxHp);

	// 235's white-out (script-commands/200-299.md, Command 235): the same wake as a lost battle's, with the party as it
	// is (the common script's 334 heals it) and no money taken.
	weak.scripts.whiteOut = true;
	weak.respawn = sim::wild::homeRespawn;
	auto scripted = apps::Game::create(image, weak);
	PT_CHECK(scripted.has_value());
	if (!scripted) {
		return;
	}
	apps::Game &w = **scripted;
	PT_CHECK(w.step({}));
	PT_CHECK(w.state().zone == 414 && w.state().x == 8 && w.state().z == 8 && w.scripts().number == 0x7E4);
	PT_CHECK(!w.scripts().whiteOut && w.wild().money == 3500 && w.wild().party[0].hp == 1);
	PT_CHECK(w.state().escape == (sim::Location{411, 116, 886, sim::Facing::Down}));
	weak.scripts.whiteOut = false;
	// The Cycling Road's gate (zone 80) keeps the player on the Bicycle by a flag that its script sets on the first idle
	// frame after the way in from the road. The way out puts it out (map-load.md), and Eterna City allows the Bicycle
	// with the flag set before the entry.
	apps::PlayOptions gate = weak;
	PT_CHECK(script::setFlag(gate.scripts, sim::kCompanionFlag, false));
	gate.zone = 80;
	gate.at = std::array<std::int32_t, 2>{7, 12};
	auto ridden = apps::Game::create(image, gate);
	PT_CHECK(ridden.has_value());
	const auto kept = [](const apps::Game &at) { return script::flag(at.scripts(), sim::kKeepBikeFlag).value_or(false); };
	constexpr int kFrames = 200;
	int set = 0, out = 0;
	for (; ridden && set < kFrames && !kept(**ridden); ++set) {
		PT_CHECK((*ridden)->step({}));
	}
	for (; ridden && out < kFrames && (*ridden)->state().zone == 80; ++out) {
		PT_CHECK((*ridden)->step({.dz = 1}));
	}
	std::printf("play_test: the gate's flag set after %d frames, out after %d\n", set, out);
	PT_CHECK(ridden && set < kFrames && (*ridden)->state().zone == 350 && !kept(**ridden));
	PT_CHECK(script::setFlag(gate.scripts, sim::kKeepBikeFlag, true));
	gate.zone = 65;
	gate.at = std::array<std::int32_t, 2>{305, 531};
	auto rides = apps::Game::create(image, gate);
	PT_CHECK(rides.has_value() && (*rides)->checkBike() == sim::BikeCheck::Allowed);
	// 348's badges join the player's.
	weak.scripts.badgesGiven = 0x01;
	auto badged = apps::Game::create(image, weak);
	PT_CHECK(badged.has_value() && (*badged)->step({}) && (*badged)->wild().badges == 0x01 &&
			 (*badged)->scripts().badgesGiven == 0);
	weak.scripts.badgesGiven = 0;
	// 419's money leaves the player's, down to 0.
	for (const auto &[taken, left] : {std::pair{500u, 3000u}, std::pair{9000u, 0u}}) {
		weak.scripts.moneyTaken = taken;
		auto charged = apps::Game::create(image, weak);
		PT_CHECK(charged.has_value() && (*charged)->step({}) && (*charged)->wild().money == left &&
				 (*charged)->scripts().moneyTaken == 0);
	}
	weak.scripts.moneyTaken = 0;
	// 332's respawn becomes the player's.
	weak.scripts.respawnGiven = 9;
	auto respawned = apps::Game::create(image, weak);
	PT_CHECK(respawned.has_value() && (*respawned)->step({}) && (*respawned)->wild().respawn == 9 &&
			 (*respawned)->scripts().respawnGiven == 0);
	weak.scripts.respawnGiven = 0;

	// A script's request for a trainer's battle (as 229 makes): the battle begins at once, the field waits, and its end
	// gives the scripts the result and ends their wait. The trainer: the first single one with one Pokémon, no item,
	// and only moves of plain damage (effect 0), which the trainer AI plays; the enemy is held to its first move.
	auto world = sim::wild::readWorld(image);
	PT_CHECK(world.has_value());
	if (!world) {
		return;
	}
	std::uint16_t chosen = 0;
	for (std::uint16_t n = 1; n < world->battle.trainers.size() && chosen == 0; ++n) {
		auto party = sim::battle::trainerParty(n, world->battle);
		if (!party || party->size() != 1 || world->battle.trainers[n].battleKind != 0 || party->front().item != 0) {
			continue;
		}
		const auto &moves = party->front().moves;
		if (std::all_of(moves.begin(), moves.end(), [&](std::uint16_t m) {
				return m == 0 || (m < world->battle.moves.size() && world->battle.moves[m].effect == 0);
			})) {
			chosen = n;
		}
	}
	PT_CHECK(chosen != 0);
	options.scripts.battle = script::BattleRequest{.enemy1 = chosen};
	auto asked = apps::Game::create(image, options);
	PT_CHECK(asked.has_value());
	if (!asked) {
		return;
	}
	apps::Game &t = **asked;
	t.pin({.battleSeed = 0x310CFF19u});
	const sim::FieldState still = t.state();
	PT_CHECK(t.step({.dx = 1}) && t.battle() && t.battle()->kind == sim::battle::Kind::Trainer && t.state() == still);
	turns = 0;
	for (; turns < 60 && t.battle(); ++turns) {
		auto turn = t.choose({.enemySlot = 0});
		PT_CHECK(turn.has_value());
		if (!turn) {
			std::fprintf(stderr, "%s\n", turn.error().message.c_str());
			return;
		}
	}
	PT_CHECK(!t.battle() && !t.scripts().battle && t.scripts().battleResult == apps::battleResult(*t.wild().last));
	std::printf("play_test: trainer %u's battle from a script's request, result %u in %d turn(s)\n", chosen,
				t.scripts().battleResult, turns);
	// A script's gift (150): it joins the party on the next frame and the scripts learn it was added; with six in the
	// party it is dropped and they learn that.
	for (const std::size_t members : {std::size_t{1}, std::size_t{6}}) {
		apps::PlayOptions gifted = options;
		gifted.scripts = {};
		gifted.scripts.gift = script::Gift{396, 3, 0};
		gifted.party.assign(members, options.party.front());
		auto giving = apps::Game::create(image, gifted);
		PT_CHECK(giving.has_value());
		if (!giving) {
			return;
		}
		apps::Game &k = **giving;
		PT_CHECK(k.step({}).has_value() && !k.scripts().gift && k.scripts().giftAdded == (members == 1));
		PT_CHECK(k.wild().party.size() == (members == 1 ? 2u : 6u) && k.wild().party.back().species == (members == 1 ? 396 : options.party.front().species));
	}
}

namespace {

// A battler as battle_walk.py prints it: species, types, level, the five stats, HP, maximum HP, moves, PP, stages.
bool readBattler(std::istringstream &in, sim::battle::Battler &b) {
	unsigned v[27];
	for (unsigned &x : v) {
		if (!(in >> x)) {
			return false;
		}
	}
	b.species = static_cast<std::uint16_t>(v[0]);
	b.types = {static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2])};
	b.level = static_cast<std::uint8_t>(v[3]);
	b.attack = static_cast<std::uint16_t>(v[4]);
	b.defence = static_cast<std::uint16_t>(v[5]);
	b.speed = static_cast<std::uint16_t>(v[6]);
	b.spAttack = static_cast<std::uint16_t>(v[7]);
	b.spDefence = static_cast<std::uint16_t>(v[8]);
	b.hp = static_cast<std::uint16_t>(v[9]);
	b.maxHp = static_cast<std::uint16_t>(v[10]);
	for (std::size_t i = 0; i < 4; ++i) {
		b.moves[i] = static_cast<std::uint16_t>(v[11 + i]);
		b.pp[i] = static_cast<std::uint8_t>(v[15 + i]);
	}
	for (std::size_t i = 0; i < 8; ++i) {
		b.stages[i] = static_cast<std::uint8_t>(v[19 + i]);
	}
	return true;
}

// What the game's battler shows of the engine's: the fields the walk records (not personality or IVs).
bool sameShown(sim::battle::Battler engine, const sim::battle::Battler &game) {
	engine.personality = game.personality;
	engine.ivs = game.ivs;
	return engine == game;
}

struct Walk {
	unsigned steps = 0;
	std::vector<std::uint32_t> seeds;
	struct Step {
		int x = 0, z = 0;
		unsigned steps = 0;
		bool battle = false;
	};
	std::vector<Step> walked;
	std::optional<std::uint32_t> battleSeed;
	std::array<sim::battle::Battler, 2> start{}, turn{};
};

std::vector<Walk> readWalks(const char *path) {
	std::ifstream file(path);
	std::vector<Walk> walks;
	std::string line;
	while (std::getline(file, line)) {
		std::istringstream in(line);
		std::string kind;
		in >> kind;
		if (kind == "walk") {
			Walk w;
			in >> w.steps;
			std::string seed;
			while (in >> seed) {
				w.seeds.push_back(static_cast<std::uint32_t>(std::stoul(seed, nullptr, 16)));
			}
			walks.push_back(w);
			continue;
		}
		if (walks.empty()) {
			PT_CHECK(!"a walk file line before its walk");
			return {};
		}
		Walk &w = walks.back();
		if (kind == "step") {
			Walk::Step st;
			int battle = 0;
			in >> st.x >> st.z >> st.steps >> battle;
			st.battle = battle == 1;
			w.walked.push_back(st);
		} else if (kind == "battle") {
			std::string seed;
			in >> seed;
			w.battleSeed = static_cast<std::uint32_t>(std::stoul(seed, nullptr, 16));
		} else if (kind == "start" || kind == "turn") {
			auto &pair = kind == "start" ? w.start : w.turn;
			PT_CHECK(readBattler(in, pair[0]) && readBattler(in, pair[1]));
		}
	}
	return walks;
}

}  // namespace

// A double trainer's battle from a script's request, played to its end as pt_play plays it: trainer 112, the first of
// the ROM's double trainers with only moves and AI choices the engine plays (battle-doubles.md, Double battles: the
// ROM's trainers), against three Turtwigs; the first at 1 HP, so a member comes in for it.
void doublesThrough(const rom::Image &image) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler member;
	member.species = 387;
	member.level = 30;
	member.attack = member.defence = member.spAttack = member.spDefence = 60;
	member.speed = 40;
	member.hp = member.maxHp = 90;
	member.moves = {33, 110, 0, 0};
	member.pp = {35, 40, 0, 0};
	options.party = {member, member, member};
	options.party[0].hp = 1;
	constexpr std::uint16_t trainer = 112;
	options.scripts.battle = script::BattleRequest{.enemy1 = trainer};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x2468ACE0u});
	PT_CHECK(g.step({}) && g.doubles().has_value());
	int turns = 0, replaced = 0;
	for (; turns < 100 && g.doubles(); ++turns) {
		const auto &d = *g.doubles();
		if (d.replacing != 4) {
			const std::uint8_t in = 2;  // the one member not out
			PT_CHECK(g.replaceDouble(in));
			++replaced;
			continue;
		}
		const std::uint8_t foe = d.battlers[1].hp > 0 ? 1 : 3;
		auto turn = g.chooseDouble({sim::battle::Choice{0, foe}, sim::battle::Choice{0, foe}});
		PT_CHECK(turn.has_value());
		if (!turn) {
			std::fprintf(stderr, "play_test: trainer %u's double battle: %s\n", trainer, turn.error().message.c_str());
			return;
		}
	}
	PT_CHECK(!g.doubles() && g.wild().last == sim::wild::Outcome::Won && replaced == 1);
	PT_CHECK(g.scripts().battleResult == script::battleEnd::kWon && !g.scripts().battle);
	PT_CHECK(g.wild().party[0].hp == 0 && g.wild().party[2].hp > 0);
	std::printf("play_test: trainer %u's double battle played through: won in %d turns, %d member sent in\n", trainer,
	            turns, replaced);
}

void gamesWalks(const rom::Image &image) {
	const char *path = std::getenv("PT_WILD_WALK");
	if (path == nullptr) {
		std::printf("play_test: PT_WILD_WALK not set, the game's walks not replayed\n");
		return;
	}
	const std::vector<Walk> walks = readWalks(path);
	PT_CHECK(!walks.empty());
	if (walks.empty()) {
		return;
	}
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler lead = walks[0].start[0];
	lead.types = {};
	options.party = {lead};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	const std::vector<std::uint8_t> fresh = g.save();
	int same = 0, steps = 0;
	for (const Walk &w : walks) {
		PT_CHECK(g.load(fresh));
		g.pin({.battleSeed = w.battleSeed, .steps = static_cast<std::uint8_t>(w.steps)});
		bool ok = w.walked.size() <= w.seeds.size();
		for (std::size_t i = 0; ok && i < w.walked.size(); ++i) {
			g.pin({.field = w.seeds[i]});
			const std::int32_t x = g.state().x;
			for (int f = 0; f < 60 && !g.battle() && !(g.state().x != x && g.state().motion == sim::Motion::Stand); ++f) {
				ok = ok && g.step({.dx = 1}).has_value();
			}
			const Walk::Step &want = w.walked[i];
			const bool stepOk = ok && g.wild().steps == want.steps && g.battle().has_value() == want.battle &&
								(want.battle || (g.state().x == want.x && g.state().z == want.z));
			if (ok && !stepOk) {
				std::fprintf(stderr, "walk %08x step %zu: engine at %d,%d counter %u battle %d; game %d,%d counter %u battle %d\n",
							 w.seeds[0], i, g.state().x, g.state().z, g.wild().steps, g.battle().has_value(), want.x,
							 want.z, want.steps, want.battle);
			}
			ok = stepOk;
			++steps;
		}
		if (ok && g.battle()) {
			ok = sameShown(g.battle()->battlers[0], w.start[0]) && sameShown(g.battle()->battlers[1], w.start[1]);
			if (!ok) {
				const auto &e = g.battle()->battlers[1];
				std::fprintf(stderr, "walk %08x start: engine enemy %u lv %u hp %u; game %u lv %u hp %u\n", w.seeds[0],
							 e.species, e.level, e.maxHp, w.start[1].species, w.start[1].level, w.start[1].maxHp);
			}
			auto turn = g.choose({});
			if (ok && !turn) {
				std::fprintf(stderr, "walk %08x turn: %s\n", w.seeds[0], turn.error().message.c_str());
			}
			ok = ok && turn.has_value();
			if (ok && g.battle()) {
				ok = sameShown(g.battle()->battlers[0], w.turn[0]) && sameShown(g.battle()->battlers[1], w.turn[1]);
				if (!ok) {
					std::fprintf(stderr, "walk %08x turn: engine hp %u %u; game %u %u\n", w.seeds[0],
								 g.battle()->battlers[0].hp, g.battle()->battlers[1].hp, w.turn[0].hp, w.turn[1].hp);
				}
			} else if (ok) {
				ok = g.wild().party[0].hp == w.turn[0].hp && g.wild().party[0].pp == w.turn[0].pp;
				if (!ok) {
					std::fprintf(stderr, "walk %08x turn ended the battle: party hp %u; game %u %u\n", w.seeds[0],
								 g.wild().party[0].hp, w.turn[0].hp, w.turn[1].hp);
				}
			}
		}
		PT_CHECK(ok);
		same += ok ? 1 : 0;
	}
	std::printf("play_test: %d of %zu of the game's walks the same (%d steps), battles and first turns\n", same,
				walks.size(), steps);
}

// Surfing onto Route 218's water (encounters.md, On water; tools/harness/script_surf_encounters.py): from the bank at
// (79, 745) facing right, A with badge 3 and a member who knows Surf runs Surf's script, which puts the player on the
// water at (80, 745). A step with the harness's seed 0x50CD13B5 meets nothing; the next, with 0x0172422D, meets the
// surf table's slot 0 at level 23, as the game did.
void surfToBattle(const rom::Image &image) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 388;
	options.at = std::array<std::int32_t, 2>{79, 745};
	options.facing = sim::Facing::Right;
	options.badges = 1u << 3;
	sim::battle::Battler member;
	member.species = 387;
	member.level = 50;
	member.hp = member.maxHp = 150;
	member.attack = member.defence = member.speed = member.spAttack = member.spDefence = 60;
	member.moves = {33, 57, 0, 0};
	member.pp = {35, 15, 0, 0};
	options.party = {member};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		std::fprintf(stderr, "%s\n", made.error().message.c_str());
		return;
	}
	apps::Game &g = **made;
	for (int k = 0; k < 900 && !(g.state().ride == sim::Ride::Surf && g.scripts().contexts.empty()); ++k) {
		PT_CHECK(g.step({}, k % 30 == 0).has_value());
	}
	PT_CHECK(g.state().ride == sim::Ride::Surf && g.state().x == 80 && g.state().z == 745);
	const auto stepTo = [&](std::uint32_t seed, std::int32_t x) {
		g.pin({.field = seed, .steps = 5});
		for (int k = 0; k < 60 && !g.battle() && !(g.state().x == x && g.state().motion == sim::Motion::Stand); ++k) {
			auto stepped = g.step({.dx = static_cast<std::int8_t>(k < 2 ? 1 : 0)});
			PT_CHECK(stepped.has_value());
			if (!stepped) {
				std::fprintf(stderr, "%s\n", stepped.error().message.c_str());
				return;
			}
		}
	};
	stepTo(0x50CD13B5u, 81);
	PT_CHECK(g.state().x == 81 && !g.battle());
	stepTo(0x0172422Du, 82);
	PT_CHECK(g.battle() && g.state().x == 82);
	if (g.battle()) {
		PT_CHECK(g.battle()->battlers[1].level == 23 && g.battle()->battlers[1].species != 0);
	}
}

// Route 218 crossed on the water (zone 388; encounters.md, On water): Surf from the west bank at (79, 745), then
// right with the field generator pinned each frame to a seed whose first draw fails the steps gate, so no Pokémon
// comes, until the player stands on the east bank; Surf again there and back to the west bank. No error on the way.
void surfAcross(const rom::Image &image) {
	constexpr std::int32_t kWestBank = 79, kRow = 745;
	static constexpr std::uint32_t kNoMeeting = 0x50CD13B5;  // first bucket 8: the gate's draw fails (rng_test, water)
	static constexpr std::uint8_t kGateSteps = 5;
	constexpr int kFrames = 4000, kPressEvery = 30;
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 388;
	options.at = std::array<std::int32_t, 2>{kWestBank, kRow};
	options.facing = sim::Facing::Right;
	options.badges = 1u << 3;
	sim::battle::Battler member;
	member.species = 387;
	member.level = 50;
	member.hp = member.maxHp = 150;
	member.moves = {33, 57, 0, 0};
	member.pp = {35, 15, 0, 0};
	options.party = {member};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	// Surf with A facing `dx`, then hold `dx` until the hop ashore begins (held on, the player would walk past the bank),
	// pinning the generator on every frame.
	const auto cross = [&](std::int8_t dx) {
		bool surfed = false, rode = false, landing = false;
		for (int k = 0; k < kFrames; ++k) {
			surfed = surfed || g.state().ride == sim::Ride::Surf;
			rode = rode || (surfed && g.state().motion == sim::Motion::Walk);
			landing = landing || (rode && g.state().motion == sim::Motion::Hop);
			if (surfed && g.state().ride != sim::Ride::Surf && g.state().motion == sim::Motion::Stand) {
				return true;
			}
			g.pin({.field = kNoMeeting, .steps = kGateSteps});
			const bool idle = g.scripts().contexts.empty();
			// Before Surf: face the water (a press of `dx` against it turns the player), then A. The press is two frames,
			// as the field reads the pad on every other one (field-movement.md, Timings).
			const bool push = idle && !landing && (surfed || k % kPressEvery / 2 == kPressEvery / 4);
			auto stepped = g.step(push ? sim::FieldInput{.dx = dx} : sim::FieldInput{}, !surfed && k % kPressEvery == 0);
			PT_CHECK(stepped.has_value() && !g.battle());
			if (!stepped || g.battle()) {
				std::fprintf(stderr, "Route 218 at x %d: %s\n", g.state().x,
							 stepped ? "a battle" : stepped.error().message.c_str());
				return false;
			}
		}
		return false;
	};
	const bool east = cross(1);
	const std::int32_t eastBank = g.state().x;
	const bool west = east && cross(-1);
	std::printf("play_test: Route 218 crossed: east %d at x %d, back west %d at x %d, z %d\n", east, eastBank, west,
				g.state().x, g.state().z);
	PT_CHECK(east && eastBank > kWestBank + 2 && west && g.state().x == kWestBank && g.state().z == kRow);
}

}  // namespace pt::play_test
