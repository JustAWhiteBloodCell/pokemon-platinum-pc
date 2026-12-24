// The party and the bag: what the engine does for each command
// (docs/design/script-runner.md). What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"
#include "script/score.h"

namespace pt::script {

namespace {

// 123-126 (script-commands/100-199.md, Commands 123 and 124, Commands 125 and 126): an item and a count, each a value.
Result<std::pair<std::uint16_t, std::uint16_t>> itemAndCount(Machine &m) {
	auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!item) {
		return std::unexpected(item.error());
	}
	auto n = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!n) {
		return std::unexpected(n.error());
	}
	return std::pair{*item, *n};
}

// 808 (script-commands/800-899.md, Command 808): a value, 0 for the form by the held item, else form 1 for every
// Giratina; the script goes on in the next frame.
Result<Flow> onGiratinaForms(Machine &m) {
	auto rule = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!rule) {
		return std::unexpected(rule.error());
	}
	m.state().giratinaForms = *rule == 0 ? GiratinaForms::ByItem : GiratinaForms::Other;
	m.context().until = Until::Frames;
	m.context().wait = 0;
	return Flow::Yield;
}

// 815 (script-commands/800-899.md, Command 815): an item and a variable, which gets 1 when a party member, eggs
// included, holds the item, else 0.
Result<Flow> onPartyHolds(Machine &m) {
	auto item = values<1>(m);
	auto out = item ? m.u16() : std::unexpected(item.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().partyHeldItems) {
		return fail("815 asks for the party's held items, and no party is given here");
	}
	const bool held = std::ranges::contains(*m.input().partyHeldItems, (*item)[0]);
	return setVariable(m.state(), *out, held ? 1 : 0).transform([] { return Flow::Continue; });
}

// 797 (script-commands/700-799.md, Command 797): a variable. Each Griseous Orb the party holds goes to the bag; when
// the bag has no room for them all, the variable gets kOrbsRefused and nothing changes. Otherwise it gets 0 and the
// party's forms go back to 0; the script goes on a frame later when orbs moved, else at once.
Result<Flow> onOrbsBack(Machine &m) {
	constexpr std::uint16_t kGriseousOrb = 112, kOrbsRefused = 0xFF;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().partyHeldItems) {
		return fail("797 asks for the party's held items, and no party is given here");
	}
	const auto orbs = static_cast<std::uint16_t>(std::ranges::count(*m.input().partyHeldItems, kGriseousOrb));
	if (orbs != 0) {
		if (!m.input().itemRoom) {
			return fail("797 asks for the bag, and no bag is given here");
		}
		auto fits = m.input().itemRoom(kGriseousOrb, orbs, m.state().items);
		if (!fits) {
			return fail(std::format("797: {}", fits.error().message));
		}
		if (!*fits) {
			return setVariable(m.state(), *out, kOrbsRefused).transform([] { return Flow::Continue; });
		}
		m.state().items.push_back({kGriseousOrb, orbs, false});
	}
	if (auto set = setVariable(m.state(), *out, 0); !set) {
		return std::unexpected(set.error());
	}
	m.state().orbsBack = orbs != 0;
	if (orbs == 0) {
		return Flow::Continue;
	}
	m.context().until = Until::Frames;
	m.context().wait = 0;
	return Flow::Yield;
}

// 610 (script-commands/600-699.md, Command 610): 1 into the variable when a party member is of the species (a value),
// else 0; the script goes on a frame later. Eggs count as no species here, as 408 gives them (not tried in the game).
Result<Flow> onHasSpecies(Machine &m) {
	auto species = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	auto out = species ? m.u16() : std::unexpected(species.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto &party = m.input().partySpecies;
	if (!party) {
		return fail("610 with no party given");
	}
	const bool has = std::ranges::contains(*party, *species);
	if (auto set = setVariable(m.state(), *out, has ? 1 : 0); !set) {
		return fail(std::format("610: {}", set.error().message));
	}
	m.context().until = Until::Frames;
	m.context().wait = 0;
	return Flow::Yield;
}

// 811 (script-commands/800-899.md, Command 811): 1 when a party member that is not an egg is of kEventSpecies and has
// its event bit, else 0.
Result<std::uint16_t> hasEventMemberAnswer(Machine &m) {
	const auto &party = m.input().partySpecies;
	const auto &events = m.input().partyEventSlots;
	if (!party || !events) {
		return fail("811 asks for the party, and no party is given here");
	}
	for (std::size_t slot = 0; slot < party->size(); ++slot) {
		if ((*party)[slot] == kEventSpecies && (*events >> slot & 1) != 0) {
			return 1;
		}
	}
	return 0;
}

// 148 (script-commands/100-199.md, Command 148): a seal (1-80) and a signed count N, both values. N below 0 takes N
// from the case unless that would go below 0; else it gives N unless the seal's held count, the case's and the
// capsules' together, would pass kMostSeals. Nothing is told to the script; goes on at once.
Result<Flow> onGiveSeals(Machine &m) {
	constexpr int kMostSeals = 99;
	auto seal = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!seal) {
		return std::unexpected(seal.error());
	}
	// A negative count such as 0xFFFE names no variable and is the number itself.
	auto raw = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!raw) {
		return std::unexpected(raw.error());
	}
	const auto &sealCase = m.input().sealCase;
	if (!sealCase) {
		return fail("148 asks for the seal case, and no save is given here");
	}
	if (*seal == 0 || *seal > kSealKinds) {
		return fail(std::format("148: seal {}", *seal));
	}
	const auto n = static_cast<std::int16_t>(*raw);
	int waiting = 0;
	for (const SealChange &c : m.state().seals) {
		waiting += c.seal == *seal ? c.n : 0;
	}
	const int stored = sealCase->stored[*seal - 1u] + waiting, held = sealCase->held[*seal - 1u] + waiting;
	if (n < 0 ? stored + n >= 0 : held + n <= kMostSeals) {
		m.state().seals.push_back({static_cast<std::uint8_t>(*seal), n});
	}
	return Flow::Continue;
}

// 796 (script-commands/700-799.md, Command 796): a variable, then a species (a value); the variable gets the first slot
// whose member, not an egg, is of the species and has its event bit, else kNoSlot; goes on at once.
Result<Flow> onFindEventMember(Machine &m) {
	constexpr std::uint16_t kNoSlot = 0xFF;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto species = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!species) {
		return std::unexpected(species.error());
	}
	const auto &party = m.input().partySpecies;
	const auto &events = m.input().partyEventSlots;
	if (!party || !events) {
		return fail("796 asks for the party, and no party is given here");
	}
	std::uint16_t found = kNoSlot;
	for (std::size_t slot = 0; slot < party->size(); ++slot) {
		if ((*party)[slot] != 0 && (*party)[slot] == *species && (*events >> slot & 1) != 0) {
			found = static_cast<std::uint16_t>(slot);
			break;
		}
	}
	if (auto set = setVariable(m.state(), *out, found); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 695 (script-commands/600-699.md, Command 695): 1 when a party member's data is marked bad, else 0. The game's scan
// takes 2 or 3 frames when it finds none; the engine goes on at once.
Result<std::uint16_t> hasBadEggAnswer(Machine &m) {
	if (!m.input().partyBadSlots) {
		return fail("695 asks for the party, and no party is given here");
	}
	return *m.input().partyBadSlots != 0 ? 1 : 0;
}

Result<std::uint16_t> giveItemAnswer(Machine &m) {
	auto asked = itemAndCount(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	if (!m.input().itemRoom) {
		return fail("123 asks for the bag, and no bag is given here");
	}
	auto fits = m.input().itemRoom(asked->first, asked->second, m.state().items);
	if (!fits) {
		return fail(std::format("123: {}", fits.error().message));
	}
	if (*fits) {
		m.state().items.push_back({asked->first, asked->second, false});
	}
	return static_cast<std::uint16_t>(*fits);
}

Result<std::uint16_t> takeItemAnswer(Machine &m) {
	auto asked = itemAndCount(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	if (!m.input().itemCount) {
		return fail("124 asks for the bag, and no bag is given here");
	}
	auto held = m.input().itemCount(asked->first, m.state().items);
	if (!held) {
		return fail(std::format("124: {}", held.error().message));
	}
	const bool enough = *held && **held >= asked->second;
	if (enough) {
		m.state().items.push_back({asked->first, asked->second, true});
	}
	return static_cast<std::uint16_t>(enough);
}

// The fossils, in the order of the game's fossil table (ARM9 0x020EBFFC, pairs of item and species), which 497 and
// 501 walk (script-commands/400-499.md, Command 497).
constexpr std::array<std::uint16_t, 7> kFossils{103, 101, 102, 99, 100, 104, 105};
// The species each of kFossils revives into, in its order (500).
constexpr std::array<std::uint16_t, kFossils.size()> kRevived{142, 138, 140, 345, 347, 410, 408};

// Each fossil's count in the bag, in kFossils' order, or a failure naming `command` where no bag is given.
Result<std::array<std::uint16_t, kFossils.size()>> fossilCounts(Machine &m, std::uint16_t command) {
	if (!m.input().itemCount) {
		return fail(std::format("{} asks for the bag, and no bag is given here", command));
	}
	std::array<std::uint16_t, kFossils.size()> out{};
	for (std::size_t i = 0; i < kFossils.size(); ++i) {
		auto held = m.input().itemCount(kFossils[i], m.state().items);
		if (!held) {
			return fail(std::format("{}: {}", command, held.error().message));
		}
		out[i] = held->value_or(0);
	}
	return out;
}

// 497: a variable, which gets the sum of the fossils' counts.
Result<Flow> onFossilCount(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto counts = fossilCounts(m, 497);
	if (!counts) {
		return std::unexpected(counts.error());
	}
	unsigned sum = 0;
	for (const std::uint16_t c : *counts) {
		sum += c;
	}
	auto set = setVariable(m.state(), *out, static_cast<std::uint16_t>(sum));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 500 (script-commands/500-599.md, Command 500): a variable and an item (a value). The variable gets the species the
// fossil revives into, or 0 for an item that is no fossil.
Result<Flow> onRevivedSpecies(Machine &m) {
	auto out = m.u16();
	auto item = out.and_then([&](std::uint16_t) { return values<1>(m); });
	if (!item) {
		return std::unexpected(item.error());
	}
	const auto at = std::ranges::find(kFossils, (*item)[0]);
	const std::uint16_t species = at == kFossils.end() ? 0 : kRevived[static_cast<std::size_t>(at - kFossils.begin())];
	return setVariable(m.state(), *out, species).transform([] { return Flow::Continue; });
}

// 501 (script-commands/500-599.md, Command 501): a variable for an item, one for an index, and n (a value). The first
// fossil at which the running sum of counts reaches n gives its item and index in kFossils; none gives 0 and 0.
Result<Flow> onNthFossil(Machine &m) {
	auto item = m.u16();
	auto index = item.and_then([&](std::uint16_t) { return m.u16(); });
	auto n = index.and_then([&](std::uint16_t) { return values<1>(m); });
	if (!n) {
		return std::unexpected(n.error());
	}
	auto counts = fossilCounts(m, 501);
	if (!counts) {
		return std::unexpected(counts.error());
	}
	std::uint16_t gotItem = 0, gotIndex = 0;
	unsigned sum = 0;
	for (std::size_t i = 0; i < kFossils.size(); ++i) {
		sum += (*counts)[i];
		if (sum >= (*n)[0]) {
			gotItem = kFossils[i];
			gotIndex = static_cast<std::uint16_t>(i);
			break;
		}
	}
	auto set = setVariable(m.state(), *item, gotItem).and_then([&] { return setVariable(m.state(), *index, gotIndex); });
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 766 (script-commands/700-799.md, Command 766): an item (a value) and a variable, which gets the item's count in the
// bag.
Result<Flow> onItemCount(Machine &m) {
	auto item = values<1>(m);
	auto out = item.and_then([&](std::array<std::uint16_t, 1>) { return m.u16(); });
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().itemCount) {
		return fail("766 asks for the bag, and no bag is given here");
	}
	auto held = m.input().itemCount((*item)[0], m.state().items);
	if (!held) {
		return fail(std::format("766: {}", held.error().message));
	}
	auto set = setVariable(m.state(), *out, held->value_or(0));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

Result<std::uint16_t> bagRoomAnswer(Machine &m) {
	auto asked = itemAndCount(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	if (!m.input().itemRoom) {
		return fail("125 asks for the bag, and no bag is given here");
	}
	auto fits = m.input().itemRoom(asked->first, asked->second, m.state().items);
	if (!fits) {
		return fail(std::format("125: {}", fits.error().message));
	}
	return static_cast<std::uint16_t>(*fits);
}

Result<std::uint16_t> bagHasAnswer(Machine &m) {
	auto asked = itemAndCount(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	if (!m.input().itemCount) {
		return fail("126 asks for the bag, and no bag is given here");
	}
	auto held = m.input().itemCount(asked->first, m.state().items);
	if (!held) {
		return fail(std::format("126: {}", held.error().message));
	}
	return static_cast<std::uint16_t>(*held && **held >= asked->second);
}

// 127, 128 and 679 (script-commands/100-199.md, Commands 127 and 128, Command 679): an item, a value.
Result<std::uint16_t> isMachineAnswer(Machine &m) {
	constexpr std::uint16_t kFirstMachine = 328, kLastMachine = 427;
	auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!item) {
		return std::unexpected(item.error());
	}
	return static_cast<std::uint16_t>(*item >= kFirstMachine && *item <= kLastMachine);
}

Result<std::uint16_t> isPlateAnswer(Machine &m) {
	constexpr std::uint16_t kFirstPlate = 298, kLastPlate = 313;
	auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!item) {
		return std::unexpected(item.error());
	}
	return static_cast<std::uint16_t>(*item >= kFirstPlate && *item <= kLastPlate);
}

Result<std::uint16_t> itemPocketAnswer(Machine &m) {
	auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!item) {
		return std::unexpected(item.error());
	}
	if (!m.input().itemPocket) {
		return fail("128 asks for the item data, and none is given here");
	}
	auto pocket = m.input().itemPocket(*item);
	if (!pocket) {
		return fail(std::format("128: {}", pocket.error().message));
	}
	return std::uint16_t{*pocket};
}

// 408 (script-commands/400-499.md, Command 408): the index comes from a variable, never a number.
Result<std::uint16_t> partyMemberSpeciesAnswer(Machine &m) {
	auto index = m.u16().and_then([&](std::uint16_t o) { return variable(m.state(), o); });
	if (!index) {
		return fail(std::format("408: {}", index.error().message));
	}
	if (!m.input().partySpecies) {
		return fail("408 asks for the party, and no party is given here");
	}
	if (*index >= m.input().partySpecies->size()) {
		return fail(std::format("408 asks for party member {} of {}", *index, m.input().partySpecies->size()));
	}
	return (*m.input().partySpecies)[*index];
}

// 409 (script-commands/400-499.md, Command 409): 0 when the party slot in a variable has the player as its original
// trainer, else 1.
Result<std::uint16_t> notPlayersAnswer(Machine &m) {
	auto index = m.u16().and_then([&](std::uint16_t o) { return variable(m.state(), o); });
	if (!index) {
		return fail(std::format("409: {}", index.error().message));
	}
	if (!m.input().partySpecies || !m.input().playersSlots) {
		return fail("409 asks for the party, and no party is given here");
	}
	if (*index >= m.input().partySpecies->size()) {
		return fail(std::format("409 asks for party member {} of {}", *index, m.input().partySpecies->size()));
	}
	return static_cast<std::uint16_t>((unsigned{*m.input().playersSlots} >> *index & 1u) == 0 ? 1 : 0);
}

// 375 (script-commands/300-399.md, Command 375): eggs count.
Result<std::uint16_t> partyCountAnswer(Machine &m) {
	if (!m.input().partySpecies) {
		return fail("375 asks for the party, and no party is given here");
	}
	return static_cast<std::uint16_t>(m.input().partySpecies->size());
}

// 441 (script-commands/400-499.md, Command 441): a variable, then a party slot (a value); the variable gets the
// member's friendship.
Result<Flow> onFriendship(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!slot) {
		return std::unexpected(slot.error());
	}
	const auto &friendship = m.input().partyFriendship;
	if (!friendship) {
		return fail("441 asks for the party, and no party is given here");
	}
	if (*slot >= friendship->size()) {
		return fail(std::format("441 reads party slot {} of {}", *slot, friendship->size()));
	}
	if (auto set = setVariable(m.state(), *out, (*friendship)[*slot]); !set) {
		return fail(std::format("441: {}", set.error().message));
	}
	return Flow::Continue;
}

// 641 (script-commands/600-699.md, Command 641): a party slot and a condition (values), then a variable, which gets the
// member's condition. The game checks neither value; here a slot past the party or a condition past the five is
// refused.
Result<Flow> onCondition(Machine &m) {
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto [slot, condition] = *read;
	const auto &conditions = m.input().partyConditions;
	if (!conditions) {
		return fail("641 asks for the party, and no party is given here");
	}
	if (slot >= conditions->size() || condition >= kConditions) {
		return fail(std::format("641 reads condition {} of party slot {} of {}", condition, slot, conditions->size()));
	}
	if (auto set = setVariable(m.state(), *out, (*conditions)[slot][condition]); !set) {
		return fail(std::format("641: {}", set.error().message));
	}
	return Flow::Continue;
}

// 448 (script-commands/200-299.md, Command 448): 1 if a party member that is not an egg is of the species (a value),
// else 0.
Result<Flow> onPartyHasSpecies(Machine &m) {
	auto out = m.u16();
	auto species = out.and_then([&](std::uint16_t) { return m.u16(); }).and_then([&](std::uint16_t o) {
		return value(m.state(), o);
	});
	if (!species) {
		return std::unexpected(species.error());
	}
	if (!m.input().partySpecies) {
		return fail("448 asks for the party, and no party is given here");
	}
	const bool has = *species != 0 && std::ranges::find(*m.input().partySpecies, *species) != m.input().partySpecies->end();
	if (auto set = setVariable(m.state(), *out, has ? 1 : 0); !set) {
		return fail(std::format("448: {}", set.error().message));
	}
	return Flow::Continue;
}

// 583 (script-commands/500-599.md, Command 583): the first party slot that is not an egg, or 0 with none.
Result<std::uint16_t> firstNotEggAnswer(Machine &m) {
	if (!m.input().partySpecies) {
		return fail("583 asks for the party, and no party is given here");
	}
	const std::vector<std::uint16_t> &party = *m.input().partySpecies;
	const auto it = std::ranges::find_if(party, [](std::uint16_t species) { return species != 0; });
	return static_cast<std::uint16_t>(it == party.end() ? 0 : it - party.begin());
}

Result<std::uint16_t> hasWatchAnswer(Machine &m) {
	return static_cast<std::uint16_t>(m.state().watch.given);
}

Result<std::uint16_t> hasWatchAppAnswer(Machine &m) {
	auto app = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!app) {
		return std::unexpected(app.error());
	}
	if (*app >= kWatchAppCount) {
		return fail(std::format("308 reads Pokétch app {}, past the {} the game keeps", *app, kWatchAppCount));
	}
	return static_cast<std::uint16_t>(script::watch::holds(m.state().watch, static_cast<script::watch::App>(*app)));
}

Result<std::uint16_t> regionalSeenCountAnswer(Machine &m) {
	if (!m.input().regionalSeen) {
		return fail("286 asks for the Pokédex, and none is given here");
	}
	return *m.input().regionalSeen;
}

// 488 (script-commands/400-499.md, Command 488): 1 when the regional seen count is kRegionalSpecies, else 0.
Result<std::uint16_t> regionalCompleteAnswer(Machine &m) {
	constexpr std::uint16_t kRegionalSpecies = 210;
	if (!m.input().regionalSeen) {
		return fail("488 asks for the Pokédex, and none is given here");
	}
	return static_cast<std::uint16_t>(*m.input().regionalSeen >= kRegionalSpecies ? 1 : 0);
}

// 631 (script-commands/600-699.md, Command 631): variable kDailyNumberVariable's value.
Result<std::uint16_t> dailyNumberAnswer(Machine &m) {
	constexpr std::uint16_t kDailyNumberVariable = 0x4041;
	return value(m.state(), kDailyNumberVariable);
}

// 736 (script-commands/700-799.md, Command 736): 1 when the value is 9 or more, else 0.
Result<std::uint16_t> nineOrMoreAnswer(Machine &m) {
	constexpr std::uint16_t kNine = 9;
	auto v = values<1>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	return (*v)[0] >= kNine ? 1 : 0;
}

// 632 (script-commands/600-699.md, Command 632): a variable, then a party slot (a value); the variable gets the
// member's level, 0 for an egg. Past the party the game goes to its error routine, and the engine fails.
Result<Flow> onMemberLevel(Machine &m) {
	auto out = m.u16();
	auto slot = out.and_then([&](std::uint16_t) { return values<1>(m); });
	if (!slot) {
		return std::unexpected(slot.error());
	}
	const auto &levels = m.input().partyLevels;
	if (!levels) {
		return fail("632 asks for the party, and no party is given here");
	}
	if ((*slot)[0] >= levels->size()) {
		return fail(std::format("632 asks for party member {} of {}", (*slot)[0], levels->size()));
	}
	auto set = setVariable(m.state(), *out, (*levels)[(*slot)[0]]);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 413 (script-commands/400-499.md, Command 413) and 502 (500-599.md, Command 502): a variable gets how many party
// members are eggs, or are not eggs and have a level of at most a value; fainted members count.
Result<Flow> onEggCount(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto &levels = m.input().partyLevels;
	if (!levels) {
		return fail("413 asks for the party, and no party is given here");
	}
	auto set = setVariable(m.state(), *out, static_cast<std::uint16_t>(std::ranges::count(*levels, 0)));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}
Result<Flow> onLevelAtMost(Machine &m) {
	auto out = m.u16();
	auto most = out.and_then([&](std::uint16_t) { return values<1>(m); });
	if (!most) {
		return std::unexpected(most.error());
	}
	const auto &levels = m.input().partyLevels;
	if (!levels) {
		return fail("502 asks for the party, and no party is given here");
	}
	const auto n = std::ranges::count_if(*levels, [&](std::uint8_t l) { return l != 0 && l <= (*most)[0]; });
	auto set = setVariable(m.state(), *out, static_cast<std::uint16_t>(n));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 453 (script-commands/400-499.md, Command 453): variable 0x4035 gets 0x8200.
Result<Flow> onSetPassValue(Machine &m) {
	constexpr std::uint16_t kPassVariable = 0x4035, kPassValue = 0x8200;
	auto set = setVariable(m.state(), kPassVariable, kPassValue);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 530 (script-commands/500-599.md, Command 530): a variable, then a party slot (a value); the variable gets the
// member's nature, 0 for an egg or a slot past the party.
Result<Flow> onMemberNature(Machine &m) {
	auto out = m.u16();
	auto slot = out.and_then([&](std::uint16_t) { return values<1>(m); });
	if (!slot) {
		return std::unexpected(slot.error());
	}
	const auto &natures = m.input().partyNatures;
	if (!natures) {
		return fail("530 asks for the party, and no party is given here");
	}
	const std::uint16_t nature = (*slot)[0] < natures->size() ? (*natures)[(*slot)[0]] : 0;
	auto set = setVariable(m.state(), *out, nature);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 619 (script-commands/600-699.md, Command 619): 1 when the party holds each of 377, 378 and 379, an egg's species
// counting, else 0.
Result<std::uint16_t> hasRegisAnswer(Machine &m) {
	constexpr std::array<std::uint16_t, 3> kRegis{377, 378, 379};
	const auto &held = m.input().partyHeldSpecies;
	if (!held) {
		return fail("619 asks for the party, and no party is given here");
	}
	return std::ranges::all_of(kRegis, [&](std::uint16_t s) { return std::ranges::contains(*held, s); }) ? 1 : 0;
}

// 823 (script-commands/800-899.md, Command 823): a species (a value) and a variable, which gets 1 when the Pokédex
// has seen it, counting those 794 and 520 marked this step.
Result<Flow> onSpeciesSeen(Machine &m) {
	auto species = values<1>(m);
	auto out = species.and_then([&](auto) { return m.u16(); });
	if (!out) {
		return std::unexpected(out.error());
	}
	const std::uint16_t s = (*species)[0];
	if (!m.input().dexSeen) {
		return fail("823 asks for the Pokédex, and none is given here");
	}
	if (s == 0 || s > kLastSpecies) {
		return fail(std::format("823: species {} is not one of 1-{}", s, kLastSpecies));
	}
	const bool seen = (((*m.input().dexSeen)[(s - 1u) / 8] >> ((s - 1u) % 8)) & 1) != 0 ||
					  std::ranges::contains(m.state().seenSpecies, s);
	auto set = setVariable(m.state(), *out, seen ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 737 (script-commands/700-799.md, Command 737): an index (a value) and a variable, which gets that entry of
// Amity Square's table; the game does not check the index, and the engine fails past the table.
Result<Flow> onStrollEntry(Machine &m) {
	auto index = values<1>(m);
	auto out = index.and_then([&](auto) { return m.u16(); });
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto &table = m.input().strollTable;
	if ((*index)[0] >= table.size()) {
		return fail(std::format("737 reads entry {} of a table of {}", (*index)[0], table.size()));
	}
	auto set = setVariable(m.state(), *out, table[(*index)[0]]);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 288 (script-commands/300-399.md, Command 288): every seen species counts, with or without a regional number.
Result<std::uint16_t> seenCountAnswer(Machine &m) {
	if (!m.input().seen) {
		return fail("288 asks for the Pokédex, and none is given here");
	}
	return *m.input().seen;
}

// 644 (script-commands/600-699.md, Command 644).
Result<std::uint16_t> unownSeenCountAnswer(Machine &m) {
	if (!m.input().unownSeen) {
		return fail("644 asks for the Pokédex, and none is given here");
	}
	return *m.input().unownSeen;
}

Result<std::uint16_t> hatchedCountAnswer(Machine &m) {
	if (!m.input().hatched) {
		return fail("410 asks for the party, and no party is given here");
	}
	return std::uint16_t{*m.input().hatched};
}

// 281 (script-commands/200-299.md, Command 281): eggs and fainted slots count.
Result<std::uint16_t> anyVirusAnswer(Machine &m) {
	if (!m.input().infected) {
		return fail("281 asks for the party's virus marks, and no party is given here");
	}
	return std::uint16_t{*m.input().infected};
}

Result<std::uint16_t> readDexAnswer(Machine &m) {
	return std::uint16_t{m.state().dexGiven};
}

Result<std::uint16_t> readShoesAnswer(Machine &m) {
	return std::uint16_t{m.state().runningShoes};
}

}  // namespace

void addPartyCommands(Commands &c) {
	c.set(Command::GiratinaForms, onGiratinaForms);
	c.set(Command::FossilCount, onFossilCount);
	c.set(Command::NthFossil, onNthFossil);
	c.set(Command::RevivedSpecies, onRevivedSpecies);
	c.set(Command::ItemCount, onItemCount);
	c.set(Command::OrbsBack, onOrbsBack);
	c.set(Command::PartyHolds, onPartyHolds);
	c.set(Command::HasSpecies, onHasSpecies);
	c.set(Command::HasBadEgg, given(Command::HasBadEgg, hasBadEggAnswer));
	c.set(Command::HasEventMember, given(Command::HasEventMember, hasEventMemberAnswer));
	c.set(Command::FindEventMember, onFindEventMember);
	c.set(Command::GiveSeals, onGiveSeals);
	c.set(Command::GiveItem, given(Command::GiveItem, giveItemAnswer));
	c.set(Command::TakeItem, given(Command::TakeItem, takeItemAnswer));
	c.set(Command::BagRoom, given(Command::BagRoom, bagRoomAnswer));
	c.set(Command::BagHas, given(Command::BagHas, bagHasAnswer));
	c.set(Command::IsMachine, given(Command::IsMachine, isMachineAnswer));
	c.set(Command::IsPlate, given(Command::IsPlate, isPlateAnswer));
	c.set(Command::ItemPocket, given(Command::ItemPocket, itemPocketAnswer));
	c.set(Command::PartyMemberSpecies, given(Command::PartyMemberSpecies, partyMemberSpeciesAnswer));
	c.set(Command::PartyCount, given(Command::PartyCount, partyCountAnswer));
	c.set(Command::FirstNotEgg, given(Command::FirstNotEgg, firstNotEggAnswer));
	c.set(Command::NotPlayersMember, given(Command::NotPlayersMember, notPlayersAnswer));
	c.set(Command::PartyHasSpecies, onPartyHasSpecies);
	c.set(Command::Friendship, onFriendship);
	c.set(Command::Condition, onCondition);
	c.set(Command::HasWatch, given(Command::HasWatch, hasWatchAnswer));
	c.set(Command::HasWatchApp, given(Command::HasWatchApp, hasWatchAppAnswer));
	c.set(Command::RegionalSeenCount, given(Command::RegionalSeenCount, regionalSeenCountAnswer));
	c.set(Command::RegionalComplete, given(Command::RegionalComplete, regionalCompleteAnswer));
	c.set(Command::DailyNumber, given(Command::DailyNumber, dailyNumberAnswer));
	c.set(Command::SpeciesSeen, onSpeciesSeen);
	c.set(Command::SetPassValue, onSetPassValue);
	c.set(Command::MemberNature, onMemberNature);
	c.set(Command::HasRegis, given(Command::HasRegis, hasRegisAnswer));
	c.set(Command::NineOrMore, given(Command::NineOrMore, nineOrMoreAnswer));
	c.set(Command::MemberLevel, onMemberLevel);
	c.set(Command::EggCount, onEggCount);
	c.set(Command::LevelAtMost, onLevelAtMost);
	c.set(Command::StrollEntry, onStrollEntry);
	c.set(Command::SeenCount, given(Command::SeenCount, seenCountAnswer));
	c.set(Command::UnownSeenCount, given(Command::UnownSeenCount, unownSeenCountAnswer));
	c.set(Command::HatchedCount, given(Command::HatchedCount, hatchedCountAnswer));
	c.set(Command::AnyVirus, given(Command::AnyVirus, anyVirusAnswer));
	c.set(Command::ReadDex, given(Command::ReadDex, readDexAnswer));
	c.set(Command::ReadShoes, given(Command::ReadShoes, readShoesAnswer));
}

}  // namespace pt::script
