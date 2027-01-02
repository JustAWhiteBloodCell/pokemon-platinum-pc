// With PT_ROM and PT_BATTLE_TURNS set (tools/harness/battle_turns.py writes the file), every recorded turn
// of the game is played by the engine from the same state and must end the same; with PT_RANK_MOVES, the
// refusals ranked by trainers.

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <algorithm>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <set>
#include <tuple>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "battle_fixture.h"
#include "record_format.h"
#include "battle_turn.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle/effects.h"
#include "sim/battle/party.h"
#include "sim/battle/turn.h"
#include "sim/rng.h"

using namespace pt;
using namespace pt::test::battle;

// PT_BATTLE_TURNS: lines from battle_turns.py. "case NAME KIND FLAGS CRITS SEED FORCED ACTION", two "battler" lines,
// then one "turn" line per turn the game played: the generator and both battlers after it, and who moved first (2: the
// player ran away). ACTION is "move" (slot 0), "run", "turn1" (a switch to the "member" line's Pokémon on the first turn,
// then slot 0), "faint" (slot 0, and the member sent in after the player's faints, before the next turn's line) or
// "enemy" (slot 0, and the trainer's member sent in after its first faints: the "member" line's, or with "reserve"
// lines, the one nextMember picks of those).
struct Recorded {
	std::string name;
	BattleState start;
	std::optional<std::uint8_t> forced;
	bool run = false;
	std::string action;
	std::optional<Battler> member, other;
	struct Reserve {
		std::uint16_t species;
		std::array<std::uint16_t, 4> moves;
		std::uint32_t personality;
		std::optional<std::uint8_t> ability;  // the case's own, else the copied entry's
	};
	std::vector<Reserve> reserves;
	std::vector<Reserve> mine;  // the player's members after the first, copies of it (battle_turns.py)
	struct After {
		std::uint32_t rng;
		std::array<Battler, 2> battlers;
		int first;
	};
	std::vector<After> turns;
	bool growth = false;  // format 3: the battlers' experience, IVs and move-effect words are recorded
	bool counted = false;  // format 4: the counter word too
};

// The words of a battler in each format: 2, 3 and 4.
constexpr std::size_t kPlainWords = 30, kGrowthWords = 41, kCountedWords = 42;
constexpr unsigned kLockMarkShift = 3;  // the target's move-effect word, bits 3-4

// A battler's `words`: with kGrowthWords (format 3) the eleven after the condition word too, and with
// kCountedWords (format 4) the counter word, of which the engine plays only Magnet Rise's, Mimic's and
// Embargo's bits.
bool readBattler(std::istringstream &in, Battler &b, std::size_t words) {
	const bool growth = words >= kGrowthWords;
	unsigned v[kCountedWords];
	for (std::size_t i = 0; i < words; ++i)
		if (!(in >> v[i]))
			return false;
	b.species = std::uint16_t(v[0]);
	b.types = {std::uint8_t(v[1]), std::uint8_t(v[2])};
	b.level = std::uint8_t(v[3]);
	b.attack = std::uint16_t(v[4]);
	b.defence = std::uint16_t(v[5]);
	b.speed = std::uint16_t(v[6]);
	b.spAttack = std::uint16_t(v[7]);
	b.spDefence = std::uint16_t(v[8]);
	b.hp = std::uint16_t(v[9]);
	b.maxHp = std::uint16_t(v[10]);
	for (std::size_t i = 0; i < 4; ++i) {
		b.moves[i] = std::uint16_t(v[11 + i]);
		b.pp[i] = std::uint8_t(v[15 + i]);
	}
	for (std::size_t i = 0; i < 8; ++i)
		b.stages[i] = std::uint8_t(v[19 + i]);
	b.ability = std::uint8_t(v[27]);
	b.status = v[28];
	b.condition = v[29];
	if (growth) {
		b.personality = v[30];
		b.ivs = v[31];
		b.experience = v[32];
		for (std::size_t i = 0; i < 6; ++i)
			b.effort[i] = std::uint8_t(v[33 + i]);
		b.trainerId = v[39];
		b.moveEffects = v[40];
		if ((b.moveEffects & kAbilityOut) != 0 && b.ability != Ability::Multitype) {
			b.ability = 0;  // the battler keeps its own there, which nothing reads (battle-moves-4.md, Gastro Acid)
		}
	}
	if (words == kCountedWords) {
		b.counters = v[41] & (kRiseTurns | kMimicked | kEmbargoTurns | kHealBlockTurns | kAgainTimes | kAimed);
	}
	return true;
}

// The record's formats (tools/harness/battle_turns.py, FORMAT), the newest first, and the words of each line
// that carries battlers: a file of another version, or a line of another length, is refused whole rather than
// misread. Version 3 adds the personality, IVs, experience, effort values, trainer id and move-effect
// word; version 4 the counter word.
constexpr std::string_view kFormat = "format battle_turns 4", kFormatThree = "format battle_turns 3",
                           kFormatTwo = "format battle_turns 2";
std::map<std::string, std::size_t> lineWords(std::size_t battlerWords) {
	return {{"battler", 2 + battlerWords}, {"member", 1 + battlerWords}, {"turn", 3 + 2 * battlerWords}, {"items", 6},
	        {"compared", 3}, {"held", 3}, {"claw", 3}, {"hazards", 4}, {"spikes", 3}};
}

std::vector<Recorded> readTurns(const char *path) {
	std::vector<Recorded> out;
	std::ifstream file(path);
	std::string line;
	const int version = pt::test::recordFormatOf(file, {kFormat, kFormatThree, kFormatTwo}, path);
	if (version < 0) {
		PT_CHECK(false);
		return out;
	}
	const bool growth = version <= 1, counted = version == 0;
	const std::size_t battlerWords = counted ? kCountedWords : growth ? kGrowthWords : kPlainWords;
	const auto kLineWords = lineWords(battlerWords);
	for (std::size_t number = 2; std::getline(file, line); ++number) {
		std::istringstream in(line);
		std::string word;
		in >> word;
		if (auto words = kLineWords.find(word); words != kLineWords.end()) {
			std::istringstream count(line);
			const auto n = static_cast<std::size_t>(std::distance(std::istream_iterator<std::string>(count),
			                                                      std::istream_iterator<std::string>()));
			if (n != words->second) {
				std::printf("battle_turn_test: %s line %zu: %zu words, not %zu: record it again\n", path,
				            number, n, words->second);
				PT_CHECK(false);
				return {};
			}
		}
		if (word == "case") {
			Recorded r;
			std::string kind, forced, action;
			unsigned flags = 0, crits = 0, seed = 0;
			in >> r.name >> kind >> std::hex >> flags >> std::dec >> crits >> std::hex >> seed >> std::dec >> forced >> action;
			r.run = action == "run";
			r.action = action;
			r.start.kind = kind == "trainer" ? Kind::Trainer : Kind::Wild;
			r.start.aiFlags = flags;
			r.start.criticals = crits != 0;
			r.start.rng.state = seed;
			r.growth = growth;
			r.counted = counted;
			if (forced != "-")
				r.forced = std::uint8_t(std::stoi(forced));
			out.push_back(r);
		} else if (word == "member" && !out.empty()) {
			Battler m;
			PT_CHECK(readBattler(in, m, battlerWords));
			out.back().member = m;
		} else if (word == "other" && !out.empty()) {
			// what the trainer's reserves are copies of, where `member` is the player's
			Battler m;
			PT_CHECK(readBattler(in, m, battlerWords));
			out.back().other = m;
		} else if ((word == "reserve" || word == "mine") && !out.empty()) {
			unsigned species = 0, personality = 0;
			std::array<unsigned, 4> moves{};
			in >> species >> moves[0] >> moves[1] >> moves[2] >> moves[3] >> personality;
			unsigned ability = 0;
			// a reserve's own ability, when the case gives one
			std::optional<std::uint8_t> own;
			if (in >> ability)
				own = std::uint8_t(ability);
			(word == "mine" ? out.back().mine : out.back().reserves)
			    .push_back({std::uint16_t(species),
			                {std::uint16_t(moves[0]), std::uint16_t(moves[1]), std::uint16_t(moves[2]),
			                 std::uint16_t(moves[3])},
			                personality, own});
		} else if (word == "terrain" && !out.empty()) {
			// the battle's terrain word, which Camouflage reads (battle-moves.md, Camouflage)
			unsigned terrain = 0;
			in >> terrain;
			out.back().start.terrain = std::uint8_t(terrain);
		} else if (word == "compared" && !out.empty()) {
			// the speeds the game's last compare stored, which the AI's Gyro Ball estimate reads (battle-moves.md,
			// Gyro Ball)
			for (std::uint32_t &speed : out.back().start.compared | std::views::take(2)) {
				in >> speed;
			}
		} else if (word == "hazards" && !out.empty()) {
			// Stealth Rock and Toxic Spikes' layers on a side as the case begins (battle_cases_hazards.py)
			unsigned side = 0, rocks = 0, layers = 0;
			in >> side >> rocks >> layers;
			out.back().start.rocks[side & 1] = rocks != 0;
			out.back().start.toxicSpikes[side & 1] = static_cast<std::uint8_t>(layers);
		} else if (word == "spikes" && !out.empty()) {
			unsigned side = 0, layers = 0;  // Spikes' there as well
			in >> side >> layers;
			out.back().start.spikes[side & 1] = static_cast<std::uint8_t>(layers);
		} else if (word == "substitute" && !out.empty()) {
			// the HP of a substitute that stands as the case begins (battle_cases_walls.py)
			in >> out.back().start.substitute[0] >> out.back().start.substitute[1];
		} else if (word == "held" && !out.empty()) {
			// each battler's held item, for a case that sets one (battle_turns.py; battle-moves.md, Natural Gift)
			for (Battler &b : out.back().start.battlers | std::views::take(2)) {
				unsigned item = 0;
				in >> item;
				b.item = std::uint16_t(item);
			}
		} else if (word == "claw" && !out.empty()) {
			// the last opening's draws, which the first order reads for a Quick Claw (battle-moves.md, Held items)
			in >> out.back().start.claw[0] >> out.back().start.claw[1];
		} else if (word == "items" && !out.empty()) {
			// the trainer's four bag items and how many it had at the start (battle.md, The trainer's items)
			unsigned item = 0, size = 0;
			for (std::uint16_t &slot : out.back().start.trainerItems) {
				in >> item;
				slot = std::uint16_t(item);
			}
			in >> size;
			out.back().start.trainerItemCount = std::uint8_t(size);
		} else if (word == "battler" && !out.empty()) {
			int i = 0;
			in >> i;
			PT_CHECK(readBattler(in, out.back().start.battlers[i & 1], battlerWords));
		} else if (word == "turn" && !out.empty()) {
			Recorded::After a{};
			in >> std::hex >> a.rng >> std::dec >> a.first;
			PT_CHECK(readBattler(in, a.battlers[0], battlerWords) &&
			         readBattler(in, a.battlers[1], battlerWords));
			out.back().turns.push_back(a);
		}
	}
	return out;
}

void gamesTurns() {
	const char *rom = std::getenv("PT_ROM"), *turnsPath = std::getenv("PT_BATTLE_TURNS");
	if (rom == nullptr || turnsPath == nullptr)
		return;
	auto image = rom::Image::load(rom);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	auto d = readData(*image);
	PT_CHECK(d.has_value());
	if (!d)
		return;
	std::size_t played = 0, same = 0, refused = 0, criticals = 0, misses = 0, faints = 0, forcedAway = 0, runs = 0,
	            escapes = 0, switches = 0, sentIn = 0, switchedOut = 0, throws = 0, caught = 0, shakes = 0, heals = 0,
	            paralyses = 0, fullyParalysed = 0, confused = 0, hurt = 0, drains = 0, inflicted = 0, slept = 0, frozen = 0, flinches = 0, strikes = 0, recoils = 0, residuals = 0, squeezes = 0, drops = 0, bides = 0;
	for (const Recorded &r : readTurns(turnsPath)) {
		BattleState s = r.start;
		// The records carry no friendship: the foe's is its species' own, as the game builds a trainer's or a wild
		// Pokémon (battle-moves.md, Frustration and Return).
		const auto ownFriendship = [&](Battler &b) { b.friendship = d->species[b.species].friendship; };
		ownFriendship(s.battlers[1]);
		bool enemySent = false;  // the trainer has one more
		const std::size_t switchesBefore = switches;
		// Each reserve: the member's copy with its species, types and moves (battle_turns.py). The ability stays the
		// copied entry's, as the game's battler shows, unless the case wrote its own.
		std::vector<Battler> reserves;
		for (const Recorded::Reserve &v : r.reserves) {
			Battler b = r.other ? *r.other : *r.member;
			b.species = v.species;
			b.types = d->species[v.species].types;
			b.moves = v.moves;
			b.ability = v.ability.value_or(b.ability);
			ownFriendship(b);
			reserves.push_back(b);
		}
		if (r.action == "enemy" && r.member && reserves.empty()) {
			reserves.push_back(*r.member);
			ownFriendship(reserves.back());
		}
		s.reserves = static_cast<std::uint8_t>(reserves.size());
		s.enemyParty = static_cast<std::uint8_t>(1 + reserves.size());
		// The player's members after the first, on the bench as the battle begins, built as the trainer's
		// are.
		for (std::size_t i = 0; i < r.mine.size() && r.member; ++i) {
			Battler b = *r.member;
			b.species = r.mine[i].species;
			b.types = d->species[r.mine[i].species].types;
			b.moves = r.mine[i].moves;
			b.ability = r.mine[i].ability.value_or(b.ability);
			s.playerBench[i] = b;
			s.playerBenchMember[i] = static_cast<std::uint8_t>(i + 1);
		}
		if (!r.mine.empty()) {
			s.playerReserves = static_cast<std::uint8_t>(r.mine.size());
			s.playerParty = static_cast<std::uint8_t>(1 + r.mine.size());
		} else if (r.action == "faint" && r.member) {
			s.playerReserves = 1;  // the member sent in after the player's faint
			s.playerParty = 2;
		}
		const Battler incoming = s.playerBench[0];
		for (std::size_t i = 0; i < reserves.size(); ++i) {
			s.reserve[i] = reserves[i];
			s.reserveMember[i] = static_cast<std::uint8_t>(i + 1);
		}
		for (std::size_t k = 0; k < r.turns.size(); ++k) {
			auto want = r.turns[k];
			ownFriendship(want.battlers[1]);
			const std::size_t sentBefore = sentIn;
			std::optional<Battler> switchTo;
			if (r.action == "turn1" && k == 0)
				switchTo = r.mine.empty() ? r.member : s.playerBench[0];
			std::optional<std::uint16_t> ball, heal;
			if (r.action.starts_with("ball"))
				ball = std::uint16_t(std::stoi(r.action.substr(4)));
			// A heal case uses its item whenever the fighter is hurt (battle_turns.py); the amounts are the items' (items.md).
			if (r.action.starts_with("heal") && s.battlers[0].hp < s.battlers[0].maxHp) {
				const std::map<int, std::uint16_t> amounts{{17, 20}, {26, 50}, {25, 200}, {24, 0xFFFF}, {23, 0xFFFF}};
				heal = amounts.at(std::stoi(r.action.substr(4)));
			}
			// A baton case picks the second member on the party screen after the player's Baton Pass.
			const auto passTo = r.action == "baton" || r.action == "wish" ? std::optional<std::uint8_t>{1} : std::nullopt;
			const std::array<std::array<std::uint8_t, 4>, 2> ppBefore{s.battlers[0].pp, s.battlers[1].pp};
			// Uproar's later turns spend no PP either (battle-moves.md, Uproar).
			constexpr std::uint32_t kLocked = kRampageTurns | kUproarTurns;
			// Rollout's chain past its first use spends no PP either (battle-moves.md, Rollout).
			const std::array<bool, 2> dancing{(s.battlers[0].condition & kLocked) != 0 || s.rolls[0] != 0,
			                                  (s.battlers[1].condition & kLocked) != 0 || s.rolls[1] != 0};
			const std::array<bool, 2> hiddenBefore{(s.battlers[0].condition & kChargeLock) != 0,
			                                       (s.battlers[1].condition & kChargeLock) != 0};
			const bool struggling = std::ranges::any_of(ppBefore, [](const auto &pp) {
				return std::ranges::all_of(pp, [](std::uint8_t v) { return v == 0; });
			});
			// The save's own Turtwig: never traded, and alone in the fight. It gains as the engine tells of the foe's
			// fall, before the steps of the turn's end (battle.md, The order at the turn's end).
			bool gained = false;
			const auto foeFell = [&](BattleState &now, Turn &soFar) -> Result<void> {
				gained = false;
				if (r.growth && now.battlers[0].hp > 0 && !soFar.playerForcedIn) {
					gained = gain(now.battlers[0], now.battlers[1], now.kind, *d).has_value();
				}
				return {};
			};
			auto t = step(s,
			              {.player = {Choice{.slot = 0, .passTo = passTo}}, .enemySlot = r.forced,
			               .run = r.run, .switchTo = switchTo, .ball = ball, .heal = heal, .foeFell = foeFell},
			              *d);
			switches += switchTo.has_value();
			faints += t && s.over && !s.ran && !s.caught;
			// With format 3 the fighter gains as the foe faints, as sim::wild gives it, before the next comes
			// in and before the record's line (battle.md, Experience; The trainer's next Pokémon). A format 2
			// record has no experience to replay.
			const bool foeDown =
				t && s.over && !s.ran && !s.caught && s.battlers[1].hp == 0 && s.battlers[0].hp > 0;
			const bool next = r.action == "enemy" || r.action == "free" || (r.action == "baton" && !r.reserves.empty());
			const bool sending = foeDown && next && r.member && !enemySent;
			if (r.growth && foeDown && !gained && !t->playerForcedIn) {  // the newcomer has no part (battle-moves.md, U-turn)
				PT_CHECK(switches == switchesBefore);  // the fighter alone took part
				// The save's own Turtwig: never traded. At the battle's last faint the record's line is taken
				// as the entry's experience is written, before the battler's level rises: only the experience
				// and effort values are compared then.
				Battler risen = s.battlers[0];
				PT_CHECK(gain(risen, s.battlers[1], s.kind, *d).has_value());
				if (sending) {
					s.battlers[0] = risen;
				} else {
					s.battlers[0].experience = risen.experience;
					s.battlers[0].effort = risen.effort;
				}
			}
			if (sending) {
				enemySent = true;
				PT_CHECK(sendInNext(s, *d).has_value());
				++sentIn;
				while (s.battlers[1].hp == 0 && s.reserves > 0) {  // it fell to the rocks
					PT_CHECK(gain(s.battlers[0], s.battlers[1], s.kind, *d).has_value() && sendInNext(s, *d).has_value());
					++sentIn;
				}
				if (r.action == "free") {
					PT_CHECK(shiftIn(s, incoming, *d).has_value());
				}
			}
			switchedOut += t && t->enemySwitched.has_value();
			const bool faller = t && (r.action == "faint" || r.action == "baton") && r.member && s.over && s.battlers[0].hp == 0 &&
			                    want.battlers[0].hp > 0;  // else the record ends with the battler down
			if (faller && s.battlers[1].hp == 0 && s.reserves > 0) {  // both fell: the trainer's next comes in too
				PT_CHECK(sendInNext(s, *d).has_value());
				++sentIn;
			}
			if (faller && s.battlers[1].hp > 0) {
				PT_CHECK(sendIn(s, r.mine.empty() ? *r.member : incoming, *d).has_value());
				++sentIn;
				if (r.mine.size() == 2 && s.playerReserves == 2) {  // seated anew, as sim::wild does
					s.playerMember = s.playerBenchMember[0];
					s.playerBench[0] = s.playerBench[1];
					s.playerBenchMember[0] = s.playerBenchMember[1];
					s.playerReserves = 1;
				}
			}
			// The player's that came in fell to the rocks, and the one after it is sent in.
			const bool came = r.action == "turn1" || r.action == "faint";
			if (t && came && r.mine.size() == 2 && s.over && s.battlers[0].hp == 0 && want.battlers[0].hp > 0) {
				PT_CHECK(sendIn(s, r.action == "turn1" ? *r.member : s.playerBench[1], *d).has_value());  // the one that left again
				++sentIn;
			}
			++played;
			if (!t) {
				++refused;
				std::printf("battle_turn_test: %s turn %zu refused: %s\n", r.name.c_str(), k + 1, t.error().message.c_str());
				break;
			}
			for (const Action &a : t->actions) {
				criticals += a.critical;
				misses += !a.hit;
				paralyses += a.paralysedTarget;
				confused += a.confusedTarget;
				drains += a.drained > 0;
				inflicted += a.statusTarget;
				drops += a.lowered;
				bides += a.move == 117 && a.damage > 0;
				strikes += a.strikes;
				recoils += a.recoiled > 0;
			}
			slept += std::size_t{t->slept[0]} + t->slept[1];
			frozen += std::size_t{t->frozen[0]} + t->frozen[1];
			flinches += std::size_t{t->flinched[0]} + t->flinched[1];
			residuals += std::size_t{t->residual[0] > 0} + (t->residual[1] > 0);
			squeezes += std::size_t{t->squeezed[0] > 0} + (t->squeezed[1] > 0);
			fullyParalysed += std::size_t{t->fullyParalysed[0]} + t->fullyParalysed[1];
			hurt += std::size_t{t->hurtItself[0]} + t->hurtItself[1];
			runs += r.run;
			escapes += s.ran;
			forcedAway += r.forced && *r.forced != t->enemyChoice;
			throws += t->thrown.has_value();
			heals += t->healed.has_value();
			caught += s.caught;
			if (t->thrown)
				shakes += t->thrown->shakes;
			// A battle that ends in a faint is compared without the generator (battle.md, Fainting).
			int first = s.ran ? 2 : s.caught ? 3 : t->actions.empty() ? -1 : t->actions.front().battler;
			// After a ball or an item the recorder names the foe the first mover, even one that sleeps through it.
			if (first == -1 && (t->thrown || t->healed)) {
				first = 1;
			}
			// And after a switch of the trainer's whose newcomer fell, as the PP it reads are another's.
			if (t->enemySwitched && sentIn > sentBefore) {
				first = 1;
			}
			// The recorder takes the first mover as the first side whose PP falls (battle_turns.py): in
			// Petal Dance's and Rollout's later turns, which spend none, the locked battler is passed over when
			// the other side's PP falls. SolarBeam's strike turn, which spends none either, is recorded by turn order.
			const auto spent = [&](int b) {
				const auto i = static_cast<std::size_t>(b);
				return b >= 0 && b < 2 && s.battlers[i].pp != ppBefore[i];
			};
			const bool dancer = first >= 0 && first < 2 && dancing[static_cast<std::size_t>(first)];
			if (dancer && !struggling && !spent(first) && spent(first ^ 1)) {
				first ^= 1;
			}
			// A battler back from hiding because it hit itself loses its lock as it does: with the higher speed, before the
			// other side's PP falls. It has no action in the engine's turn.
			for (std::size_t b = 0; b < 2; ++b) {
				if (hiddenBefore[b] && t->hurtItself[b] && s.battlers[b].speed > s.battlers[b ^ 1].speed) {
					first = static_cast<int>(b);
				}
			}
			// A format 2 record has no move-effect word (+0x80): Ingrain's roots show in the HP and draws.
			for (std::size_t b = 0; b < 2 && !r.growth; ++b) {
				want.battlers[b].moveEffects = s.battlers[b].moveEffects;
			}
			// Before format 4 no record has the counter word.
			for (std::size_t b = 0; b < 2 && !r.counted; ++b) {
				want.battlers[b].counters = s.battlers[b].counters;
			}
			// The game clears a fallen holder's Destiny Bond after the record is taken; the battle is over by then
			// (battle-moves.md, Destiny Bond).
			for (std::size_t b = 0; b < 2; ++b) {
				if (s.over && want.battlers[b].hp == 0) {
					want.battlers[b].condition &= ~kDestinyBond;
				}
			}
			// The game keeps a Lock-On's turns in the target's move-effect word, bits 3-4; the engine keeps them in
			// `locked` (battle-moves.md, Lock-On). Records before format 3 carry no such word.
			std::array<Battler, 2> got{s.battlers[0], s.battlers[1]};
			for (std::size_t b = 0; b < got.size() && r.growth; ++b) {
				got[b].moveEffects |= std::uint32_t{s.locked[b]} << kLockMarkShift;
			}
			// A turn line carries no held item: a berry Natural Gift used up shows only in the turns after it
			// (battle-moves.md, Natural Gift).
			for (std::size_t b = 0; b < got.size(); ++b) {
				got[b].item = want.battlers[b].item;
				want.battlers[b].friendship = got[b].friendship;  // nor a friendship, which a level gained raises
				want.battlers[b].called = got[b].called;          // nor the move a called one holds its user to
				want.battlers[b].kindled = got[b].kindled;        // nor Flash Fire's mark, which shows in the damage after it
			}
			// Perish Song's two faints end a wild battle; the record after them reads freed memory, but for the
			// player's HP of 0 (battle-moves.md, Perish Song).
			if (s.over && s.battlers[0].hp == 0 && s.battlers[1].hp == 0 && want.battlers[0].hp == 0) {
				want.battlers = {got[0], got[1]};
			}
			// A faint that leaves its side a member to send in: the record may come before the game's closing draws.
			const bool goesOn = (s.battlers[0].hp == 0 && s.playerReserves > 0) ||
			                    (s.battlers[1].hp == 0 && s.reserves > 0);
			// A foe that recharges makes no choice, and the record ends the turn before it at the next one's four opening
			// draws, past the sort's draw at equal speeds (battle-moves.md, Recharge).
			Lcg reached = s.rng;
			if (!s.over && (s.battlers[1].condition & kRecharging) != 0 && turnSpeed(s, 0, {}) == turnSpeed(s, 1, {})) {
				reached.next();
			}
			const bool ok = got[0] == want.battlers[0] && got[1] == want.battlers[1] &&
			                (reached.state == want.rng || (s.over && goesOn)) &&
			                first == want.first;
			same += ok;
			if (!ok) {
				std::printf("battle_turn_test: %s turn %zu differs: hp %u/%u vs %u/%u, rng %08x vs %08x, first %d vs %d\n",
				            r.name.c_str(), k + 1, s.battlers[0].hp, s.battlers[1].hp, want.battlers[0].hp,
				            want.battlers[1].hp, s.rng.state, want.rng, first, want.first);
				for (std::size_t b = 0; b < got.size(); ++b) {
					std::printf("  battler %zu: pp %u %u vs %u %u, status %x vs %x, condition %x vs %x, same stages %d\n",
					            b, got[b].pp[0], got[b].pp[1], want.battlers[b].pp[0], want.battlers[b].pp[1],
					            got[b].status, want.battlers[b].status, got[b].condition, want.battlers[b].condition,
					            got[b].stages == want.battlers[b].stages);
					const Battler &g = got[b], &w = want.battlers[b];
					std::printf("  species %u vs %u, level %u vs %u, speed %u vs %u, experience %u vs %u, move effects %x vs %x, "
					            "counters %x vs %x\n", g.species, w.species, g.level, w.level, g.speed, w.speed, g.experience,
					            w.experience, g.moveEffects, w.moveEffects, g.counters, w.counters);
				}
				break;
			}
		}
	}
	PT_CHECK(played > 0 && same == played);
	std::printf("battle_turn_test: the game's turns: %zu played, %zu the same, %zu refused; among them %zu critical hits, %zu "
	            "misses, %zu faints, %zu forced against the AI's choice, %zu runs, %zu escapes, %zu switches, %zu sent in "
	            "after a faint, %zu trainer switches out, %zu balls thrown, %zu shakes, %zu caught, %zu items used, %zu "
	            "kParalysed, %zu fully kParalysed, %zu confused, %zu hurt in confusion, %zu drains, %zu statuses given by a move, %zu turns asleep, %zu turns frozen, %zu flinch chances passed, %zu strikes of multi-hit moves, %zu recoils, %zu losses to poison or a burn, %zu to a hold, %zu stat drops by chance, %zu Bide releases\n",
	            played, same, refused, criticals, misses, faints, forcedAway, runs, escapes, switches, sentIn, switchedOut,
	            throws, shakes, caught, heals, paralyses, fullyParalysed, confused, hurt, drains, inflicted, slept, frozen, flinches, strikes, recoils, residuals, squeezes, drops, bides);
}

// With PT_ROM and PT_RANK_MOVES set, the moves the engine refuses ranked by the trainers that hold them, single
// battles first (battle-moves.md, The refused moves by use): each move's id, effect, the party slots that know
// it, the trainers it holds up and those it alone holds up, held items left aside. Ids and counts only.
void rankRefusedMoves() {
	const char *rom = std::getenv("PT_ROM");
	if (rom == nullptr || std::getenv("PT_RANK_MOVES") == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(Error{"no ROM"}));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	struct Use {
		int slots = 0, trainers = 0, alone = 0;
	};
	std::map<std::uint16_t, Use> singles, doubles;
	int playable = 0, counted = 0;
	for (std::uint16_t t = 1; t < d->trainers.size(); ++t) {
		auto party = trainerParty(t, *d);
		if (!party || party->empty())
			continue;
		++counted;
		auto &uses = d->trainers[t].battleKind == 2 ? doubles : singles;
		std::set<std::uint16_t> refused;
		for (const Battler &b : *party) {
			for (std::uint16_t m : b.moves) {
				if (m != 0 && !played(m, *d)) {
					uses[m].slots += 1;
					refused.insert(m);
				}
			}
		}
		for (std::uint16_t m : refused) {
			uses[m].trainers += 1;
			uses[m].alone += refused.size() == 1;
		}
		playable += refused.empty();
	}
	std::printf("battle_turn_test: %d trainers, %d with no refused move\n", counted, playable);
	// battle.md, Coverage: the hold effects the ROM's items have.
	std::map<std::uint8_t, bool> effects;
	for (std::uint16_t item = 1; item < d->holds.size(); ++item) {
		if (d->holds[item][0] != 0) {
			effects[d->holds[item][0]] = holdPlayed(item, *d);
		}
	}
	std::printf("battle_turn_test: %zu hold effects, %td played\n", effects.size(),
	            std::ranges::count_if(effects, [](const auto &e) { return e.second; }));
	// Every kind of refusal a party holds up front: its moves, its held items and abilities the engine does
	// not play (battle.md, Abilities), and in a party of more than one the abilities the switch-out test and
	// the estimate after a faint refuse (ai_switch.cpp).
	std::map<std::string, Use> kinds;
	int clear = 0;
	for (std::uint16_t t = 1; t < d->trainers.size(); ++t) {
		auto party = trainerParty(t, *d);
		if (!party || party->empty() || d->trainers[t].battleKind == 2)
			continue;
		std::set<std::string> refused;
		for (const Battler &b : *party) {
			for (std::uint16_t m : b.moves) {
				if (m != 0 && !played(m, *d))
					refused.insert(std::format("move {} (effect {})", m, d->moves[m].effect));
			}
			if (!holdPlayed(b.item, *d) || (!holdInert(b.item, *d) && b.ability == kKlutz))
				refused.insert(std::format("item {}", b.item));
			if (!abilityPlayed(b, false))
				refused.insert(std::format("ability {}", b.ability));
			if (party->size() > 1 && (b.ability == Ability::Adaptability || b.ability == Ability::Normalize ||
			                          b.ability == Ability::WonderGuard))
				refused.insert(std::format("ability {} (switch or estimate)", b.ability));
		}
		for (const std::string &k : refused) {
			kinds[k].trainers += 1;
			kinds[k].alone += refused.size() == 1;
		}
		clear += refused.empty();
	}
	std::printf("battle_turn_test: single battles with nothing refused up front: %d\n", clear);
	std::vector<std::pair<std::string, Use>> top(kinds.begin(), kinds.end());
	std::ranges::sort(top, [](const auto &a, const auto &b) {
		return std::tie(b.second.trainers, b.second.alone) < std::tie(a.second.trainers, a.second.alone);
	});
	for (std::size_t i = 0; i < std::min<std::size_t>(top.size(), 30); ++i)
		std::printf("refused single %s: %d trainers, %d alone\n", top[i].first.c_str(),
		            top[i].second.trainers, top[i].second.alone);
	for (const auto &[kind, uses] : {std::pair{"single", &singles}, std::pair{"double", &doubles}}) {
		std::vector<std::pair<std::uint16_t, Use>> ranked(uses->begin(), uses->end());
		std::ranges::sort(ranked, [](const auto &a, const auto &b) {
			return std::tie(b.second.trainers, b.second.slots) < std::tie(a.second.trainers, a.second.slots);
		});
		for (const auto &[m, u] : ranked)
			std::printf("refused %s move %u effect %u: %d slots, %d trainers, %d alone\n", kind, m, d->moves[m].effect,
			            u.slots, u.trainers, u.alone);
	}
}
