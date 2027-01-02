#include "sim/battle/party.h"

#include <algorithm>
#include <bit>
#include <format>
#include <utility>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

using formats::move::Move;
using formats::move::TypeTable;

// Friendship's bands (battle.md, Friendship): below 100, below 200, and the rest.
constexpr std::array<std::uint8_t, 2> kFriendshipBands{100, 200};

// The band of a friendship value: 0, 1 or 2.
std::size_t friendshipBand(std::uint8_t friendship) {
	return static_cast<std::size_t>(std::ranges::count_if(kFriendshipBands, [&](std::uint8_t at) { return friendship >= at; }));
}

}  // namespace

std::uint8_t befriended(std::uint8_t friendship, const std::array<int, 3> &steps) {
	const int changed = friendship + steps[friendshipBand(friendship)];
	return static_cast<std::uint8_t>(std::clamp(changed, 0, int{kFriendshipTop}));
}

std::uint8_t raised(const Battler &member, const std::array<int, 3> &steps, std::uint8_t place) {
	int step = steps[friendshipBand(member.friendship)];
	if (step > 0) {
		step += member.ball == kLuxuryBall ? 1 : 0;
		step += member.eggPlace != 0 && member.eggPlace == place ? 1 : 0;
	}
	return static_cast<std::uint8_t>(std::clamp(member.friendship + step, 0, int{kFriendshipTop}));
}

void setStats(Battler &b, const formats::SpeciesRecord &record) {
	auto part = [&](std::size_t i) { return 2u * record.baseStats[i] + (b.ivs >> (5 * i) & 31u) + b.effort[i] / 4u; };
	b.maxHp = b.species == kShedinja ? 1 : static_cast<std::uint16_t>(part(0) * b.level / 100 + b.level + 10);
	std::array<std::uint16_t *, 5> stats{&b.attack, &b.defence, &b.speed, &b.spAttack, &b.spDefence};
	const std::uint32_t nature = b.personality % 25, raised = nature / 5, lowered = nature % 5;
	for (std::uint32_t i = 0; i < 5; ++i) {
		std::uint32_t v = part(i + 1) * b.level / 100 + 5;
		if (raised != lowered) {
			v = i == raised ? v * 11 / 10 : i == lowered ? v * 9 / 10 : v;
		}
		*stats[i] = static_cast<std::uint16_t>(v);
	}
}

namespace {

// A Pokémon's battle fields from its species, level, personality and IVs (battle.md, "The wild Pokémon"): stats with
// no effort values and the nature personality mod 25, full HP, and `moves` or else the last four learnt by the level.
Result<Battler> built(std::uint16_t species, std::uint8_t level, std::uint32_t personality, std::uint32_t ivs,
                      const std::optional<std::array<std::uint16_t, 4>> &moves, const Data &data) {
	const formats::SpeciesRecord &record = data.species[species];
	Battler b;
	b.species = species;
	b.level = level;
	b.friendship = record.friendship;
	b.types = record.types;
	b.personality = personality;
	b.ivs = ivs;
	b.ability = abilityOf(record, personality);
	setStats(b, record);
	b.hp = b.maxHp;
	std::vector<std::uint16_t> known;
	if (moves) {
		for (const std::uint16_t m : *moves) {
			if (m != 0) {
				known.push_back(m);
			}
		}
	} else {
		for (const formats::LearnedMove &m : data.learnsets[species]) {
			if (m.level <= level && std::find(known.begin(), known.end(), m.move) == known.end()) {
				known.push_back(m.move);
			}
		}
	}
	const std::size_t from = known.size() > 4 ? known.size() - 4 : 0;
	for (std::size_t i = from; i < known.size(); ++i) {
		const std::uint16_t id = known[i];
		if (id >= data.moves.size()) {
			return fail(std::format("battle: no move {}", id));
		}
		b.moves[i - from] = id;
		b.pp[i - from] = data.moves[id].pp;
	}
	return b;
}

}  // namespace

Result<Battler> wildPokemon(Lcg &field, std::uint16_t species, std::uint8_t level, const Data &data) {
	if (species == 0 || species >= data.species.size() || species >= data.learnsets.size() || level == 0 ||
	    level > 100) {
		return fail(std::format("battle: no wild species {} at level {}", species, level));
	}
	const std::uint32_t nature = field.next() / 0xA3Eu;
	std::uint32_t personality = 0;
	for (int tries = 0;; ++tries) {
		if (tries == 1 << 20) {
			return fail("battle: no personality value with the drawn nature");
		}
		const std::uint32_t low = field.next();
		personality = low | std::uint32_t{field.next()} << 16;
		if (personality % 25 == nature) {
			break;
		}
	}
	const std::uint32_t ivs = (field.next() & 0x7FFFu) | (field.next() & 0x7FFFu) << 15;
	field.next();  // always one more; what it decides is not known
	return built(species, level, personality, ivs, std::nullopt, data);
}

Result<Battler> givenPokemon(Lcg &field, std::uint16_t species, std::uint8_t level, const Data &data) {
	if (species == 0 || species >= data.species.size() || species >= data.learnsets.size() || level == 0 ||
	    level > 100) {
		return fail(std::format("battle: no given species {} at level {}", species, level));
	}
	const std::uint32_t low = field.next();
	const std::uint32_t personality = low | std::uint32_t{field.next()} << 16;
	const std::uint32_t ivs = (field.next() & 0x7FFFu) | (field.next() & 0x7FFFu) << 15;
	return built(species, level, personality, ivs, std::nullopt, data);
}

Result<Battler> fixedPokemon(std::uint16_t species, std::uint8_t level, std::uint32_t personality, std::uint32_t ivs,
                             const Data &data) {
	if (species == 0 || species >= data.species.size() || species >= data.learnsets.size() || level == 0 ||
	    level > 100) {
		return fail(std::format("battle: no species {} at level {}", species, level));
	}
	return built(species, level, personality, ivs, std::nullopt, data);
}

// A personality and OT id whose halves XOR below this are shiny; an IV of this or more is drawn (trainers.md).
constexpr std::uint32_t kShinyBelow = 8;
constexpr std::uint8_t kIvLimit = 32;

Result<std::vector<Battler>> trainerParty(std::uint16_t trainer, const Data &data) {
	if (trainer >= data.trainers.size() || trainer >= data.parties.size()) {
		return fail(std::format("battle: no trainer {}", trainer));
	}
	const formats::trainer::Trainer &t = data.trainers[trainer];
	if (t.trainerClass >= data.classGenders.size()) {
		return fail(std::format("battle: trainer {}'s class {} is past the class table", trainer, t.trainerClass));
	}
	std::vector<Battler> party;
	for (const formats::trainer::Member &m : data.parties[trainer]) {
		const std::string which = std::format("battle: trainer {}'s species {}", trainer, m.species);
		if (m.species == 0 || m.species >= data.species.size() || m.species >= data.learnsets.size() || m.level == 0 ||
		    m.level > 100) {
			return fail(which + std::format(" at level {} is not one of the ROM's", m.level));
		}
		Lcg seeded{static_cast<std::uint32_t>(m.difficulty + m.level + m.species + trainer)};
		std::uint16_t drawn = 0;
		for (std::uint8_t i = 0; i < t.trainerClass; ++i) {
			drawn = seeded.next();
		}
		const std::uint32_t personality =
			std::uint32_t{drawn} << 8 | (data.classGenders[t.trainerClass] == 1 ? 0x78u : 0x88u);
		// The OT id: pairs drawn until it is not shiny with the personality (trainers.md, Building a trainer's
		// Pokémon). Only the draws matter here.
		for (int tries = 0;; ++tries) {
			if (tries == 1 << 20) {
				return fail(which + ": no OT id that is not shiny");
			}
			const std::uint32_t ot = seeded.next() | std::uint32_t{seeded.next()} << 16;
			if (!isShiny(personality, ot)) {
				break;
			}
		}
		// The IV, kept to a byte: below 32 all six take it; else they are drawn after the OT id, 15 bits a draw.
		const auto iv = static_cast<std::uint8_t>(m.difficulty * 31u / 255u);
		std::uint32_t ivs = 0;
		if (iv < kIvLimit) {
			for (int i = 0; i < 6; ++i) {
				ivs |= std::uint32_t{iv} << (5 * i);
			}
		} else {
			ivs = (seeded.next() & 0x7FFFu) | (seeded.next() & 0x7FFFu) << 15;
		}
		auto b = built(m.species, static_cast<std::uint8_t>(m.level), personality, ivs, m.moves, data);
		if (!b) {
			return std::unexpected(b.error());
		}
		b->item = m.item;
		b->form = m.form;  // built as form 0, types too; the form is only drawn (trainers.md, Forms)
		party.push_back(*b);
	}
	if (party.empty()) {
		return fail(std::format("battle: trainer {} has no Pokémon", trainer));
	}
	return party;
}

bool isShiny(std::uint32_t personality, std::uint32_t trainerId) {
	const std::uint32_t both = personality ^ trainerId;
	return ((both >> 16 ^ both) & 0xFFFF) < kShinyBelow;
}

std::uint8_t abilityOf(const formats::SpeciesRecord &species, std::uint32_t personality) {
	return species.abilities[1] != 0 && personality % 2 == 1 ? species.abilities[1] : species.abilities[0];
}

Result<std::uint32_t> prize(std::uint16_t trainer, const Data &data) {
	if (trainer == 0 || trainer >= data.trainers.size() || trainer >= data.parties.size() || data.parties[trainer].empty()) {
		return fail(std::format("battle: trainer {} has no party to pay a prize by", trainer));
	}
	const std::uint8_t cls = data.trainers[trainer].trainerClass;
	if (cls >= data.prizeRates.size()) {
		return fail(std::format("battle: trainer class {} has no prize rate", cls));
	}
	return std::uint32_t{data.prizeRates[cls]} * 4 * data.parties[trainer].back().level;
}

bool holdsCoin(const BattleState &state, const Data &data) {
	const auto coined = [&](const Battler &b) {
		return b.item < data.holds.size() && data.holds[b.item][0] == raw(HoldEffect::AmuletCoin);
	};
	return coined(state.battlers[0]) || (state.count == kDoubleCount && coined(state.battlers[2]));
}

std::uint32_t prizeTimes(const BattleState &state, bool twoTrainers) {
	return (state.coined ? 2u : 1u) * (state.count == kDoubleCount && !twoTrainers ? 2u : 1u);
}

std::uint32_t moneyLost(std::span<const Battler> party, std::uint8_t badges, std::uint32_t money, const Data &data) {
	std::uint32_t level = 1;
	for (const Battler &b : party) {
		if (b.species != 0) {
			level = std::max<std::uint32_t>(level, b.level);
		}
	}
	const std::uint32_t loss = std::uint32_t{data.lossRates[static_cast<std::size_t>(std::popcount(badges))]} * 4 * level;
	return std::min(loss, money);
}

Result<std::optional<LearnPlace>> learnMoves(Battler &b, LearnPlace from, const Data &data, std::vector<Learnt> &learnt) {
	if (b.species >= data.learnsets.size()) {
		return fail(std::format("battle: no learnset for {}", b.species));
	}
	const std::vector<formats::LearnedMove> &learnset = data.learnsets[b.species];
	for (; from.level <= b.level; from = {.level = static_cast<std::uint8_t>(from.level + 1)}) {
		for (; from.entry < learnset.size(); ++from.entry) {
			const formats::LearnedMove &m = learnset[from.entry];
			if (m.level != from.level || std::ranges::contains(b.moves, m.move)) {
				continue;
			}
			if (m.move >= data.moves.size()) {
				return fail(std::format("battle: no move {}", m.move));
			}
			const auto empty = std::ranges::find(b.moves, std::uint16_t{0});
			if (empty == b.moves.end()) {
				return from;
			}
			setMove(b, static_cast<std::size_t>(empty - b.moves.begin()), m.move, data.moves[m.move].pp);
			learnt.push_back({m.move, from.level});
		}
	}
	return std::nullopt;
}

namespace {

// `winner`'s experience for `foe` (battle.md, Experience shared), each step rounded down.
std::uint32_t experienceFor(const Battler &winner, const Battler &foe, Kind kind, const Data &data, const GainTerms &terms) {
	const std::uint32_t all = std::uint32_t{data.species[foe.species].experienceYield} * foe.level / 7;
	const std::uint32_t pool = terms.holders != 0 ? all / 2 : all;
	const auto split = [&](std::uint8_t among) { return std::max<std::uint32_t>(pool / std::max<std::uint32_t>(among, 1), 1); };
	const HoldEffect held = holdOf(winner.item, data);
	std::uint32_t out = (terms.wasOut ? split(terms.out) : 0) + (held == HoldEffect::ExpShare ? split(terms.holders) : 0);
	for (const bool more : {held == HoldEffect::LuckyEgg, kind == Kind::Trainer, terms.traded}) {
		out = more ? out * 3 / 2 : out;
	}
	return out;
}

// What a fallen foe's yield of `i` (the IVs' stat order) gives the holder of `item`: twice as much with a Macho Brace, and with a
// Power item its parameter more in its stat (battle-moves.md, Held items).
unsigned effortFrom(unsigned yield, std::size_t i, std::uint16_t item, const Data &data) {
	using enum HoldEffect;
	constexpr std::array kPowerItems{PowerWeight, PowerBracer, PowerBelt, PowerAnklet, PowerLens, PowerBand};
	const HoldEffect held = holdOf(item, data);
	return held == MachoBrace ? 2 * yield : held == kPowerItems[i] ? yield + data.holds[item][1] : yield;
}

}  // namespace

bool gains(const Battler &member, bool wasOut, const Data &data) {
	return member.hp > 0 && member.level < kTopLevel && (wasOut || holdOf(member.item, data) == HoldEffect::ExpShare);
}

Result<Gain> gain(Battler &winner, const Battler &foe, Kind kind, const Data &data, const GainTerms &terms) {
	if (winner.species == 0 || winner.species >= data.species.size() || foe.species == 0 ||
	    foe.species >= data.species.size() || winner.species >= data.learnsets.size()) {
		return fail(std::format("battle: no species record for {} or {}", winner.species, foe.species));
	}
	const formats::SpeciesRecord &record = data.species[winner.species], &foes = data.species[foe.species];
	if (record.growthRate >= data.growth.size()) {
		return fail(std::format("battle: no growth table {}", record.growthRate));
	}
	const formats::ExperienceTable &table = data.growth[record.growthRate];
	Battler next = winner;
	Gain g;
	g.experience = experienceFor(winner, foe, kind, data, terms);
	next.experience = std::min(next.experience + g.experience, table[kTopLevel]);
	unsigned total = 0;
	for (std::uint8_t e : next.effort) {
		total += e;
	}
	for (std::size_t i = 0; i < 6 && total < 510; ++i) {
		const unsigned add = std::min({effortFrom(foes.effortYield >> (2 * i) & 3u, i, winner.item, data), 510u - total, 255u - next.effort[i]});
		next.effort[i] = static_cast<std::uint8_t>(next.effort[i] + add);
		total += add;
	}
	const auto stats = [](const Battler &b) {
		return std::array{b.maxHp, b.attack, b.defence, b.spAttack, b.spDefence, b.speed};
	};
	while (next.level < kTopLevel && next.experience >= table[next.level + 1u]) {
		if (g.stats.empty()) {
			g.stats.push_back(stats(next));
		}
		next.level += 1;
		g.levels += 1;
		next.friendship = raised(next, kLevelUpFriendship, terms.place);
		const std::uint16_t oldMax = next.maxHp;
		setStats(next, record);
		if (next.hp > 0) {
			next.hp = static_cast<std::uint16_t>(std::min<unsigned>(next.hp + unsigned(next.maxHp) - oldMax, next.maxHp));
		}
		g.stats.push_back(stats(next));
		if (!g.waits) {
			auto waits = learnMoves(next, {.level = next.level}, data, g.learnt);
			if (!waits) {
				return std::unexpected(waits.error());
			}
			g.waits = *waits;
		}
	}
	winner = std::move(next);
	return g;
}

Result<std::optional<LearnPlace>> answerMove(Battler &b, LearnPlace place, std::optional<std::uint8_t> slot,
                                             const Data &data, std::vector<Learnt> &learnt) {
	if (b.species >= data.learnsets.size() || place.entry >= data.learnsets[b.species].size()) {
		return fail(std::format("battle: no move at {} in the learnset of {}", place.entry, b.species));
	}
	const std::uint16_t move = data.learnsets[b.species][place.entry].move;
	if (move >= data.moves.size() || (slot && *slot >= b.moves.size())) {
		return fail(std::format("battle: move {} cannot take slot {}", move, slot.value_or(0)));
	}
	Battler next = b;
	if (slot) {
		setMove(next, *slot, move, data.moves[move].pp);
	}
	++place.entry;
	auto waits = learnMoves(next, place, data, learnt);
	if (waits) {
		b = std::move(next);
	}
	return waits;
}

Result<Gain> levelUp(Battler &b, const Data &data) {
	if (b.level >= kTopLevel || b.species == 0 || b.species >= data.species.size() ||
	    data.species[b.species].growthRate >= data.growth.size()) {
		return fail(std::format("battle: no level above {} for species {}", b.level, b.species));
	}
	const formats::SpeciesRecord &record = data.species[b.species];
	Battler next = b;
	Gain g;
	g.levels = 1;
	next.level += 1;
	next.experience = data.growth[record.growthRate][next.level];
	g.experience = next.experience - std::min(b.experience, next.experience);
	setStats(next, record);
	next.hp = static_cast<std::uint16_t>(std::min<int>(next.hp + std::max(next.maxHp - b.maxHp, 0), next.maxHp));
	auto waits = learnMoves(next, {.level = next.level}, data, g.learnt);
	if (!waits) {
		return std::unexpected(waits.error());
	}
	g.waits = *waits;
	b = std::move(next);
	return g;
}

Result<std::uint32_t> catchValue(const Battler &foe, std::uint32_t tenths, std::uint32_t rate,
                                 std::uint32_t status) {
	if (foe.maxHp == 0 || foe.hp > foe.maxHp) {
		return fail("battle: a catch needs an HP within a maximum above 0");
	}
	std::uint32_t a = rate * tenths / 10 * (3u * foe.maxHp - 2u * foe.hp) / (3u * foe.maxHp);
	if ((status & (kSleepBits | kFreezeBit)) != 0) {
		a *= 2;
	} else if ((status & kOtherStatusBits) != 0) {
		a = a * 3 / 2;
	}
	return a;
}

std::uint16_t shakeThreshold(std::uint32_t value) {
	const auto root = [](std::uint32_t n) {
		std::uint32_t r = 0;
		while ((r + 1) * (r + 1) <= n) {
			++r;
		}
		return r;
	};
	const std::uint32_t q = root(root(16711680u / std::max<std::uint32_t>(value, 1)));
	return static_cast<std::uint16_t>(std::min<std::uint32_t>(1048560u / q, 0xFFFF));
}

namespace {

constexpr unsigned kPercent = 100;

std::size_t findRow(const Battler &member) {
	return std::min<std::size_t>((std::max<unsigned>(member.level, 1) - 1) / kFindLevels, kFindRows - 1);
}

std::uint16_t pickedUp(const Battler &member, Lcg &rng, const Finds &finds) {
	constexpr unsigned kOneIn = 10;
	if (rng.next() % kOneIn != 0) {
		return 0;
	}
	const unsigned drawn = rng.next() % kPercent;
	const std::size_t row = findRow(member);
	if (const unsigned fromTop = kPercent - 1 - drawn; fromTop < kRareFinds) {
		return finds.rare[row + fromTop];
	}
	const auto chance = std::ranges::find_if(finds.chances, [&](std::uint8_t below) { return drawn < below; });
	return chance == finds.chances.end() ? 0 : finds.common[row + static_cast<std::size_t>(chance - finds.chances.begin())];
}

std::uint16_t gathered(const Battler &member, Lcg &rng, const Finds &finds) {
	return rng.next() % kPercent < finds.honey[findRow(member)] ? kHoney : 0;
}

}  // namespace

void findItems(std::span<Battler> party, Lcg &rng, const Data &data) {
	for (Battler &member : party) {
		if (member.species == 0 || member.egg || member.item != 0) {
			continue;
		}
		if (member.ability == std::to_underlying(Ability::Pickup)) {
			member.item = pickedUp(member, rng, data.finds);
		} else if (member.ability == std::to_underlying(Ability::HoneyGather)) {
			member.item = gathered(member, rng, data.finds);
		}
	}
}

}  // namespace pt::sim::battle
