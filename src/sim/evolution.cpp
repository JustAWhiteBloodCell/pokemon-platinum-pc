#include "sim/evolution.h"

#include <algorithm>
#include <format>
#include <utility>

#include "fs/tree.h"
#include "rom/bytes.h"
#include "sim/bag.h"
#include "sim/battle/party.h"
#include "sim/wild_internal.h"

namespace pt::sim::evolution {

namespace {

constexpr const char *kEvolutions = "poketool/personal/evo.narc";
constexpr std::size_t kPlaceBytes = 4;
constexpr std::uint16_t kShedinja = 292;  // its maximum HP is 1 at any level
constexpr std::uint32_t kPersonalityParts = 10, kLowParts = 5;  // the personality's high half mod 10, below 5 or not

std::unexpected<rom::Error> fail(std::string message) {
	return std::unexpected(rom::Error{"evolution: " + std::move(message)});
}

// What a method's rule reads.
struct Check {
	const Rules &rules;
	const battle::Data &data;
	std::span<const battle::Battler> party;
	const battle::Battler &member;
	const formats::Evolution &entry;
	std::uint8_t beauty;
	Moment moment;

	[[nodiscard]] bool night() const { return moment.hour >= kNightFrom || moment.hour < kNightUntil; }
	[[nodiscard]] bool grown() const { return member.level >= entry.parameter; }
	[[nodiscard]] bool friendly() const { return member.friendship >= kFriendshipNeeded; }
	[[nodiscard]] bool holding() const { return entry.parameter != 0 && member.item == entry.parameter; }
	[[nodiscard]] bool lowPersonality() const { return (member.personality >> 16) % kPersonalityParts < kLowParts; }
	[[nodiscard]] std::uint8_t gender() const { return battle::genderOf(member, data); }
	// The zone's value is the method's own number.
	[[nodiscard]] bool placed() const {
		const auto place = std::ranges::find(rules.places, moment.zone, &Place::zone);
		return place != rules.places.end() && place->value == entry.method;
	}
};

using Handler = bool (*)(const Check &);

// By Method; none for a method a level does not bring (trades, items, and Copy, which marks the copy's species).
constexpr std::array<Handler, kMethods> kHandlers = [] {
	std::array<Handler, kMethods> h{};
	const auto set = [&h](Method m, Handler f) { h[static_cast<std::size_t>(m)] = f; };
	set(Method::Friendship, [](const Check &c) { return c.friendly(); });
	set(Method::FriendshipByDay, [](const Check &c) { return c.friendly() && !c.night(); });
	set(Method::FriendshipByNight, [](const Check &c) { return c.friendly() && c.night(); });
	set(Method::Level, [](const Check &c) { return c.grown(); });
	set(Method::LevelAttackAbove, [](const Check &c) { return c.grown() && c.member.attack > c.member.defence; });
	set(Method::LevelAttackEqual, [](const Check &c) { return c.grown() && c.member.attack == c.member.defence; });
	set(Method::LevelAttackBelow, [](const Check &c) { return c.grown() && c.member.attack < c.member.defence; });
	set(Method::LevelPersonalityLow, [](const Check &c) { return c.grown() && c.lowPersonality(); });
	set(Method::LevelPersonalityHigh, [](const Check &c) { return c.grown() && !c.lowPersonality(); });
	set(Method::LevelAndCopy, [](const Check &c) { return c.grown(); });
	set(Method::Beauty, [](const Check &c) { return c.beauty >= c.entry.parameter; });
	set(Method::HoldingByDay, [](const Check &c) { return c.holding() && !c.night(); });
	set(Method::HoldingByNight, [](const Check &c) { return c.holding() && c.night(); });
	set(Method::KnowsMove, [](const Check &c) {
		return c.entry.parameter != 0 && std::ranges::contains(c.member.moves, c.entry.parameter);
	});
	set(Method::BesideSpecies, [](const Check &c) {
		return std::ranges::contains(c.party, c.entry.parameter, &battle::Battler::species);
	});
	set(Method::LevelMale, [](const Check &c) { return c.grown() && c.gender() == formats::kMale; });
	set(Method::LevelFemale, [](const Check &c) { return c.grown() && c.gender() == formats::kFemale; });
	set(Method::MagneticPlace, [](const Check &c) { return c.placed(); });
	set(Method::MossPlace, [](const Check &c) { return c.placed(); });
	set(Method::IcePlace, [](const Check &c) { return c.placed(); });
	return h;
}();

// Whether `item`, used on it, meets an entry's method.
bool itemHolds(const formats::Evolution &e, const battle::Battler &b, const battle::Data &data, std::uint16_t item) {
	if (item == 0 || e.parameter != item) {
		return false;
	}
	switch (static_cast<Method>(e.method)) {
	case Method::Item: return true;
	case Method::ItemMale: return battle::genderOf(b, data) == formats::kMale;
	case Method::ItemFemale: return battle::genderOf(b, data) == formats::kFemale;
	default: return false;
	}
}

Evolving evolvingInto(const wild::State &state, std::size_t member, const formats::Evolution &e) {
	return {.member = static_cast<std::uint8_t>(member),
			.from = state.party[member].species,
			.to = e.target,
			.method = static_cast<std::uint8_t>(e.method),
			.asked = {}};
}

Result<wild::State *> changed(wild::State &state) {
	if (!state.evolving || !state.evolving->changed || state.evolving->member >= state.party.size()) {
		return fail("no member of the party has evolved");
	}
	if (state.evolving->asked) {
		return fail(std::format("move {} waits for its answer", *state.evolving->asked));
	}
	return &state;
}

// `b` in `species`, with its caught and seen bits.
Result<void> take(wild::State &state, battle::Battler &b, std::uint16_t species, const battle::Data &data,
				  const form::Records &forms) {
	const formats::SpeciesRecord *record = form::recordOf(species, b.form, data.species, forms);
	if (species == 0 || record == nullptr) {
		return fail(std::format("species {} in form {} has no record", species, b.form));
	}
	b.species = species;
	form::setForm(b, b.form, *record);
	if (species == kShedinja) {
		b.maxHp = 1;
	}
	wild::markDex(state.dexCaught, species);
	wild::markDex(state.dexSeen, species);
	return {};
}

void teach(battle::Battler &b, std::size_t slot, std::uint16_t move, const battle::Data &data) {
	b.moves[slot] = move;
	b.pp[slot] = data.moves[move].pp;
}

}  // namespace

Result<Rules> readRules(const rom::Image &image, std::size_t speciesCount) {
	const fs::Tree tree(image);
	auto archive = tree.archive(kEvolutions);
	auto places = rom::codeAt(image, kPlacesTable, kPlaces * kPlaceBytes);
	if (!archive || !places) {
		return std::unexpected(!archive ? archive.error() : places.error());
	}
	if (speciesCount == 0 || archive->size() < speciesCount) {
		return fail(std::format("{} records for {} species", archive->size(), speciesCount));
	}
	Rules out;
	for (std::size_t s = 0; s < speciesCount; ++s) {
		auto bytes = archive->member(s);
		auto entries = bytes ? formats::readEvolutions(*bytes, speciesCount - 1) : std::unexpected(bytes.error());
		if (!entries) {
			return fail(std::format("species {}: {}", s, entries.error().message));
		}
		out.species.push_back(std::move(*entries));
	}
	for (std::size_t i = 0; i < kPlaces; ++i) {
		out.places[i] = {rom::le16(*places, kPlaceBytes * i), rom::le16(*places, kPlaceBytes * i + 2)};
	}
	return out;
}

std::optional<formats::Evolution> due(const Rules &rules, const battle::Data &data,
									  std::span<const battle::Battler> party, std::size_t member, std::uint8_t beauty,
									  Moment moment) {
	if (member >= party.size() || party[member].species >= rules.species.size()) {
		return std::nullopt;
	}
	const battle::Battler &b = party[member];
	if (b.egg || (b.item < data.holds.size() && data.holds[b.item][0] == kNoEvolutionHold)) {
		return std::nullopt;
	}
	for (const formats::Evolution &e : rules.species[b.species]) {
		const Handler holds = e.method < kHandlers.size() ? kHandlers[e.method] : nullptr;
		if (holds != nullptr && holds(Check{rules, data, party, b, e, beauty, moment})) {
			return e;
		}
	}
	return std::nullopt;
}

std::optional<formats::Evolution> dueWithItem(const Rules &rules, const battle::Data &data,
											  std::span<const battle::Battler> party, std::size_t member,
											  std::uint16_t item) {
	if (member >= party.size() || party[member].egg || party[member].species >= rules.species.size()) {
		return std::nullopt;
	}
	const battle::Battler &b = party[member];
	const auto &entries = rules.species[b.species];
	const auto e = std::ranges::find_if(entries, [&](const formats::Evolution &one) { return itemHolds(one, b, data, item); });
	return e == entries.end() ? std::nullopt : std::optional(*e);
}

bool beginWithItem(wild::State &state, const Rules &rules, const battle::Data &data, std::size_t member,
				   std::uint16_t item) {
	const auto e = state.evolving ? std::nullopt : dueWithItem(rules, data, state.party, member, item);
	if (e) {
		state.evolving = evolvingInto(state, member, *e);
	}
	return e.has_value();
}

bool begin(wild::State &state, const Rules &rules, const battle::Data &data, std::span<const std::uint8_t> beauties,
		   Moment moment) {
	for (std::size_t m = 0; m < wild::partyLimit && !state.evolving; ++m) {
		const auto bit = static_cast<std::uint8_t>(1u << m);
		if ((state.levelled & bit) == 0) {
			continue;
		}
		state.levelled = static_cast<std::uint8_t>(state.levelled & ~bit);
		const std::uint8_t beauty = m < beauties.size() ? beauties[m] : 0;
		if (const auto e = due(rules, data, state.party, m, beauty, moment)) {
			state.evolving = evolvingInto(state, m, *e);
		}
	}
	return state.evolving.has_value();
}

bool stoppable(const Evolving &evolving) {
	const auto method = static_cast<Method>(evolving.method);
	return method != Method::Item && method != Method::ItemMale && method != Method::ItemFemale;
}

void stop(wild::State &state) { state.evolving.reset(); }

Result<void> change(wild::State &state, const battle::Data &data, const form::Records &forms, bool named) {
	if (!state.evolving || state.evolving->changed || state.evolving->member >= state.party.size()) {
		return fail("no member of the party is about to evolve");
	}
	Evolving &e = *state.evolving;
	battle::Battler b = state.party[e.member];
	if (auto taken = take(state, b, e.to, data, forms); !taken) {
		return taken;
	}
	if (!named) {
		b.nickname = {};
	}
	state.evolved.push_back({b.personality, b.trainerId, e.from, e.to});
	state.party[e.member] = b;
	e.changed = true;
	return {};
}

Result<std::optional<Offer>> offer(wild::State &state, const battle::Data &data) {
	if (auto ready = changed(state); !ready) {
		return std::unexpected(ready.error());
	}
	Evolving &e = *state.evolving;
	battle::Battler &b = state.party[e.member];
	if (b.species >= data.learnsets.size()) {
		return fail(std::format("species {} has no learnset", b.species));
	}
	const std::vector<formats::LearnedMove> &learnset = data.learnsets[b.species];
	while (e.nextMove < learnset.size()) {
		const formats::LearnedMove &m = learnset[e.nextMove++];
		if (m.level != b.level || std::ranges::contains(b.moves, m.move)) {
			continue;
		}
		if (m.move >= data.moves.size()) {
			return fail(std::format("species {} learns move {}, which has no record", b.species, m.move));
		}
		const auto empty = std::ranges::find(b.moves, std::uint16_t{0});
		if (empty == b.moves.end()) {
			e.asked = m.move;
			return Offer{m.move, false};
		}
		teach(b, static_cast<std::size_t>(empty - b.moves.begin()), m.move, data);
		return Offer{m.move, true};
	}
	return std::nullopt;
}

Result<void> answer(wild::State &state, const battle::Data &data, std::optional<std::uint8_t> slot) {
	if (!state.evolving || !state.evolving->asked || state.evolving->member >= state.party.size()) {
		return fail("no move waits for an answer");
	}
	battle::Battler &b = state.party[state.evolving->member];
	if ((slot && *slot >= b.moves.size()) || *state.evolving->asked >= data.moves.size()) {
		return fail(std::format("move {} cannot take slot {}", *state.evolving->asked, slot.value_or(0)));
	}
	if (slot) {
		teach(b, *slot, *state.evolving->asked, data);
	}
	state.evolving->asked.reset();
	return {};
}

Result<void> finish(wild::State &state, const Rules &rules, const wild::World &world, const form::Records &forms) {
	if (auto ready = changed(state); !ready) {
		return std::unexpected(ready.error());
	}
	const Evolving e = *state.evolving;
	const auto method = static_cast<Method>(e.method);
	if (method == Method::HoldingByDay || method == Method::HoldingByNight) {
		state.party[e.member].item = 0;
	}
	if (method == Method::LevelAndCopy && e.from < rules.species.size()) {
		const auto &entries = rules.species[e.from];
		const auto copied = std::ranges::find(entries, std::to_underlying(Method::Copy), &formats::Evolution::method);
		auto balls = bag::count(state.bag, world.itemPockets, battle::kPokeBall);
		if (!balls) {
			return std::unexpected(balls.error());
		}
		if (copied != entries.end() && *balls > 0 && state.party.size() < wild::partyLimit) {
			battle::Battler b = state.party[e.member];
			b.item = 0;
			b.status = 0;
			b.nickname = {};
			b.ball = static_cast<std::uint8_t>(battle::kPokeBall);
			if (auto taken = take(state, b, copied->target, world.battle, forms); !taken) {
				return taken;
			}
			if (auto used = bag::take(state.bag, world.itemPockets, battle::kPokeBall, 1); !used) {
				return used;
			}
			state.evolved.push_back({b.personality, b.trainerId, e.from, b.species, true});
			state.party.push_back(b);
		}
	}
	state.evolving.reset();
	return {};
}

std::uint16_t firstSpecies(std::span<const Evolved> evolved, const battle::Battler &b) {
	std::uint16_t species = b.species;
	for (std::size_t i = evolved.size(); i-- > 0;) {
		const Evolved &e = evolved[i];
		if (e.personality == b.personality && e.trainerId == b.trainerId && e.to == species) {
			species = e.from;
		}
	}
	return species;
}

bool isCopy(std::span<const Evolved> evolved, const battle::Battler &b) {
	return std::ranges::any_of(evolved, [&b](const Evolved &e) {
		return e.copy && e.personality == b.personality && e.trainerId == b.trainerId && e.to == b.species;
	});
}

}  // namespace pt::sim::evolution
