// The party, the bag, shops, the Pokédex, the running shoes and the Pokétch: what the engine does for each command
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

// 559 (script-commands/500-599.md, Command 559): how many different ribbons the party holds. The game's scan takes 2
// frames a member; the engine goes on at once.
Result<std::uint16_t> ribbonCountAnswer(Machine &m) {
	if (!m.input().ribbonCount) {
		return fail("559 asks for the party, and no party is given here");
	}
	return std::uint16_t{*m.input().ribbonCount};
}

// Ribbon `k`'s field and bit (script-commands/500-599.md, Commands 560, 561 and 563), or a failure naming `command`.
// The game reads past the table's 80 rows; the engine fails there.
Result<std::pair<std::uint16_t, RibbonBit>> ribbonOf(Machine &m, std::uint16_t command, std::uint16_t k) {
	const std::span<const std::uint16_t> fields = m.input().ribbonFields;
	if (fields.size() != kRibbonCount) {
		return fail(std::format("{} needs the ribbon table from the ARM9 code", command));
	}
	if (k >= fields.size()) {
		return fail(std::format("{} asks for ribbon {}, past the {} in the table", command, k, fields.size()));
	}
	const auto bit = ribbonBit(fields[k]);
	if (!bit) {
		return fail(std::format("{}: ribbon {}'s field {} is no ribbon bit", command, k, fields[k]));
	}
	return std::pair{fields[k], *bit};
}

// The party's size, or a failure naming `command` where no party is given or `slot` is past it. The game checks no
// slot; the engine fails past the party.
Result<std::size_t> partySlot(std::size_t size, bool given, std::uint16_t command, std::uint16_t slot) {
	if (!given) {
		return fail(std::format("{} asks for the party, and no party is given here", command));
	}
	if (slot >= size) {
		return fail(std::format("{} asks for party slot {}, past the {} in the party", command, slot, size));
	}
	return size;
}

// 560 (script-commands/500-599.md, Commands 560, 561 and 563): a variable, then a slot and a ribbon (values); the
// variable gets 1 if that member holds the ribbon, or 561 gave it, else 0.
Result<Flow> onHasRibbon(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto asked = values<2>(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto [slot, k] = *asked;
	const auto &party = m.input().partyRibbons;
	auto size = partySlot(party ? party->size() : 0, party.has_value(), 560, slot);
	auto ribbon = size ? ribbonOf(m, 560, k) : std::unexpected(size.error());
	if (!ribbon) {
		return std::unexpected(ribbon.error());
	}
	const auto [field, bit] = *ribbon;
	const bool given = std::ranges::find(m.state().ribbonsGiven, RibbonGiven{static_cast<std::uint8_t>(slot), field}) !=
					   m.state().ribbonsGiven.end();
	const bool held = ((*party)[slot][bit.run] >> bit.bit & 1) != 0;
	auto set = setVariable(m.state(), *out, held || given ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// A party member's form, after the forms 772 set (script-commands/700-799.md, Commands 771, 772 and 773).
std::uint8_t formOf(Machine &m, std::size_t slot) {
	std::uint8_t form = (*m.input().partyForms)[slot];
	for (const RotomForm &f : m.state().rotomForms) {
		form = f.slot == slot ? f.form : form;
	}
	return form;
}

// 771 (script-commands/700-799.md, Commands 771, 772 and 773): two variables; the first gets how many Rotom that are
// not eggs are in a form other than 0, the second the first one's slot, or 0xFF.
Result<Flow> onCountChangedRotom(Machine &m) {
	constexpr std::uint16_t kNoSlot = 0xFF;
	auto count = m.u16();
	auto first = count ? m.u16() : std::unexpected(count.error());
	if (!first) {
		return std::unexpected(first.error());
	}
	const auto &species = m.input().partySpecies;
	const auto &forms = m.input().partyForms;
	if (!species || !forms || forms->size() != species->size()) {
		return fail("771 needs the party's species and forms");
	}
	std::uint16_t n = 0, at = kNoSlot;
	for (std::size_t s = 0; s < species->size(); ++s) {
		if ((*species)[s] == kRotom && formOf(m, s) != 0) {
			at = n++ == 0 ? static_cast<std::uint16_t>(s) : at;
		}
	}
	auto set = setVariable(m.state(), *count, n);
	set = set ? setVariable(m.state(), *first, at) : set;
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 772 (script-commands/700-799.md, Commands 771, 772 and 773): a party slot, a move slot, an unused value and a form
// (values); a Rotom takes the form, another species does not change. The engine refuses a form past 5 and a move slot
// past 3. Whoever keeps the party changes its moves (sim::form::setRotomForm).
Result<Flow> onSetRotomForm(Machine &m) {
	constexpr std::uint16_t kMoveSlots = 4;
	auto asked = values<4>(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto [slot, moveSlot, unused, form] = *asked;
	const auto &species = m.input().partySpecies;
	auto size = partySlot(species ? species->size() : 0, species.has_value() && m.input().partyForms.has_value(), 772,
						  slot);
	if (!size) {
		return std::unexpected(size.error());
	}
	if (form >= kRotomForms || moveSlot >= kMoveSlots) {
		return fail(std::format("772: form {} or move slot {} is out of range", form, moveSlot));
	}
	if ((*species)[slot] == kRotom) {
		m.state().rotomForms.push_back(RotomForm{static_cast<std::uint8_t>(slot), static_cast<std::uint8_t>(form),
												 static_cast<std::uint8_t>(moveSlot)});
	}
	return Flow::Continue;
}

// 773 (script-commands/700-799.md, Commands 771, 772 and 773): a party slot (a value) and a variable, which gets the
// member's form.
Result<Flow> onFormOf(Machine &m) {
	auto asked = values<1>(m);
	auto out = asked ? m.u16() : std::unexpected(asked.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto &forms = m.input().partyForms;
	auto size = partySlot(forms ? forms->size() : 0, forms.has_value(), 773, (*asked)[0]);
	if (!size) {
		return std::unexpected(size.error());
	}
	auto set = setVariable(m.state(), *out, formOf(m, (*asked)[0]));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 561 (script-commands/500-599.md, Commands 560, 561 and 563): a slot and a ribbon (values); that member gets the
// ribbon. The game's record of a 15th to 35th ribbon (save section 27) is not kept.
Result<Flow> onGiveRibbon(Machine &m) {
	auto asked = values<2>(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto [slot, k] = *asked;
	const auto &party = m.input().partyRibbons;
	auto size = partySlot(party ? party->size() : 0, party.has_value(), 561, slot);
	auto ribbon = size ? ribbonOf(m, 561, k) : std::unexpected(size.error());
	if (!ribbon) {
		return std::unexpected(ribbon.error());
	}
	m.state().ribbonsGiven.push_back(RibbonGiven{static_cast<std::uint8_t>(slot), ribbon->first});
	return Flow::Continue;
}

// 563 (script-commands/500-599.md, Commands 560, 561 and 563): a variable, then a slot (a value); the variable gets
// the member's six effort values summed.
Result<Flow> onEffortTotal(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto asked = values<1>(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto &effort = m.input().partyEffort;
	if (auto size = partySlot(effort ? effort->size() : 0, effort.has_value(), 563, (*asked)[0]); !size) {
		return std::unexpected(size.error());
	}
	auto set = setVariable(m.state(), *out, (*effort)[(*asked)[0]]);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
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

Result<Flow> onHealParty(Machine &m) {
	m.state().heal = true;
	return Flow::Continue;
}

// 180 and 181 (script-commands/100-199.md, Commands 180 and 181): the starter screen, then its pick into
// kStarterVariable.
Result<Flow> onOpenStarters(Machine &m) {
	m.state().starterScreen = true;
	m.state().starterPick.reset();
	m.context().until = Until::Starter;
	return Flow::Yield;
}

Result<Flow> onTakeStarter(Machine &m) {
	if (!m.state().starterPick) {
		return fail("181 with no starter picked: the game reads a freed block there");
	}
	auto set = setVariable(m.state(), kStarterVariable, *m.state().starterPick);
	if (!set) {
		return std::unexpected(set.error());
	}
	m.state().starterPick.reset();
	return Flow::Continue;
}

// 150 (script-commands/100-199.md, Command 150): species, level and item (values), then the variable for the result.
Result<Flow> onGivePokemon(Machine &m) {
	auto read = values<3>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 3> v = *read;
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	if (auto known = variable(m.state(), *target); !known) {
		return fail(std::format("150: {}", known.error().message));
	}
	m.state().gift = Gift{v[0], static_cast<std::uint8_t>(v[1]), v[2]};
	m.state().giftAdded = false;
	m.context().answer = *target;
	m.context().until = Until::Gift;
	m.context().wait = kGiftFrames - 1;
	return Flow::Yield;
}

// 151 (script-commands/100-199.md, Command 151): an egg of a species from a place (values). A full party takes nothing
// and the script goes on; otherwise the egg is given as 150 gives a Pokémon.
Result<Flow> onGiveEgg(Machine &m) {
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 2> v = *read;
	const auto &party = m.input().partySpecies;
	if (!party) {
		return fail("151 with no party given");
	}
	if (party->size() >= kPartySize) {
		return Flow::Continue;
	}
	m.state().gift = Gift{v[0], 0, 0, static_cast<std::uint16_t>(kSpecialPlaces + v[1])};
	m.state().giftAdded = false;
	m.context().until = Until::Egg;
	m.context().wait = kGiftFrames - 1;
	return Flow::Yield;
}

// 187 (script-commands/100-199.md, Command 187): a party member's nickname from the naming screen. A slot (a value),
// then the variable that gets kNameWritten or kNameKept once the screen has closed.
Result<Flow> onNameMember(Machine &m) {
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	auto out = slot ? m.u16() : std::unexpected(slot.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto &party = m.input().partySpecies;
	if (!party) {
		return fail("187 with no party given");
	}
	if (*slot >= party->size()) {
		return fail(std::format("187 names party slot {} of {}", *slot, party->size()));
	}
	m.state().naming = Naming{static_cast<std::uint8_t>(*slot)};
	m.context().until = Until::Naming;
	m.context().answer = *out;
	return Flow::Yield;
}

// 550-554, 677 and 403 (script-commands/500-599.md, Commands 550-554): an in-game trade. 550 loads a record by its
// number (a byte), 552 gives the species its trainer wants, 553 trades a party member (a value) for it, 554 lets the
// record go.
Result<Flow> onLoadTrade(Machine &m) {
	auto n = m.u8();
	if (!n) {
		return std::unexpected(n.error());
	}
	if (*n >= m.input().tradeWanted.size()) {
		return fail(std::format("550 loads trade {}, and {} records are given here", *n, m.input().tradeWanted.size()));
	}
	m.state().trade = *n;
	return Flow::Continue;
}

Result<std::uint16_t> tradeWantedAnswer(Machine &m) {
	const std::optional<std::uint8_t> trade = m.state().trade;
	if (!trade || *trade >= m.input().tradeWanted.size()) {
		return fail("552 with no trade loaded: the game reads a freed block there");
	}
	return m.input().tradeWanted[*trade];
}

Result<Flow> onMakeTrade(Machine &m) {
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!slot) {
		return std::unexpected(slot.error());
	}
	if (!m.state().trade) {
		return fail("553 with no trade loaded: the game reads a freed block there");
	}
	if (*slot >= kPartySize) {
		return fail(std::format("553 trades party slot {}", *slot));
	}
	TradeDemo asked;
	asked.trade = *m.state().trade;
	asked.slot = static_cast<std::uint8_t>(*slot);
	m.state().tradeDemo = std::move(asked);
	m.context().until = Until::Trade;
	return Flow::Yield;
}

Result<Flow> onEndTrade(Machine &m) {
	m.state().trade.reset();
	return Flow::Continue;
}

// 677 opens the party screen to pick a member; 403 gives the pick, or kNoPartyPick. 401 opens the same screen without
// 677's check on the member picked, which the engine does not make either (script-commands/400-499.md, Command 401).
Result<Flow> onOpenPartyPick(Machine &m) {
	m.state().partyScreen = true;
	m.state().partyPick.reset();
	m.context().until = Until::PartyPick;
	return Flow::Yield;
}

Result<std::uint16_t> partyPickAnswer(Machine &m) {
	if (!m.state().partyPick) {
		return fail("403 with no party screen closed before it");
	}
	return *m.state().partyPick;
}

// 222 (script-commands/200-299.md, Command 222): the variable gets kStarterVariable's value.
Result<Flow> onReadStarter(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto species = variable(m.state(), kStarterVariable);
	if (!species) {
		return std::unexpected(species.error());
	}
	auto set = setVariable(m.state(), *out, *species);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 411 (script-commands/400-499.md, Command 411): a variable, then the slot left out (a value; 6 or more leaves none out).
Result<Flow> onCountFitBut(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto left = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!left) {
		return std::unexpected(left.error());
	}
	const auto fit = m.input().fitSlots;
	if (!fit) {
		return fail("411 needs the party");
	}
	std::uint16_t count = 0;
	for (std::uint16_t i = 0; i < kPartySlots; ++i) {
		if (i != *left && (*fit >> i & 1) != 0) {
			++count;
		}
	}
	if (auto set = setVariable(m.state(), *out, count); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 328 (script-commands/300-399.md, Command 328): waits until the shop is closed.
Result<Flow> onOpenShop(Machine &m) {
	auto list = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!list) {
		return std::unexpected(list.error());
	}
	if (*list >= kShopLists) {
		return fail(std::format("328: shop list {} is past the game's {}", *list, kShopLists));
	}
	m.state().shop = Shop{false, *list};
	m.context().until = Until::Shop;
	return Flow::Yield;
}

// 329 and 330 (script-commands/300-399.md, Commands 329 and 330): a shop of goods of the kind, its list a value; waits
// until the shop is closed.
Result<Flow> openGoodsShop(Machine &m, std::uint8_t kind) {
	auto list = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!list) {
		return std::unexpected(list.error());
	}
	const std::uint8_t lists = kGoodsLists[kind - kGoodsKind];
	if (*list >= lists) {
		return fail(std::format("shop of kind {}: list {} is past its {}", kind, *list, lists));
	}
	m.state().goodsShop = GoodsShop{kind, static_cast<std::uint8_t>(*list)};
	m.context().until = Until::GoodsShop;
	return Flow::Yield;
}

// 728 (script-commands/700-799.md, Command 728): a byte, the list as written; a shop of kind 3, paid in BP, waits until
// closed. The game does not check the list; one past the 2 lists is refused here.
Result<Flow> onOpenBattlePointsShop(Machine &m) {
	auto list = m.u8();
	if (!list) {
		return std::unexpected(list.error());
	}
	const std::uint8_t lists = kGoodsLists[kBattlePointsKind - kGoodsKind];
	if (*list >= lists) {
		return fail(std::format("728 with list {}: past its {}", *list, lists));
	}
	m.state().goodsShop = GoodsShop{kBattlePointsKind, *list};
	m.context().until = Until::GoodsShop;
	return Flow::Yield;
}

// The screen commands with no operands (game-scripts.md, Screens): each opens its screen and waits until it is left.
Commands::Meaning openScreen(Screen screen) {
	return [screen](Machine &m) -> Result<Flow> {
		m.state().screenFrames = 0;
		m.state().screen = screen;
		m.context().until = Until::Screen;
		return Flow::Yield;
	};
}

// 782 (script-commands/700-799.md, Command 782): a variable. Opens the phrase screen and waits until it is left; the
// variable gets 0 now, as quitting leaves it, and whoever runs the screen writes 1 there on CONFIRM.
Result<Flow> onPhraseScreen(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (auto set = setVariable(m.state(), *out, 0); !set) {
		return std::unexpected(set.error());
	}
	m.state().screenFrames = 0;
	m.state().screen = Screen::Phrase;
	m.state().screenVariable = *out;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 428 (script-commands/400-499.md, Command 428): no operands. Opens the hatch of the party's first egg whose counter is
// 0 and waits until it is over; the game halts where there is none, and so 428 fails.
Result<Flow> onHatch(Machine &m) {
	const auto &ready = m.input().eggReady;
	if (!ready) {
		return fail("428 asks whether an egg is ready to hatch, and no party is given here");
	}
	if (!*ready) {
		return fail("428 with no egg ready to hatch: the game halts");
	}
	m.state().screenFrames = 0;
	m.state().screen = Screen::Hatch;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 437 (script-commands/400-499.md, Command 437): a value picking the records screen, 0-5; waits until the screen is
// closed.
Result<Flow> onShowRecords(Machine &m) {
	auto screen = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!screen) {
		return std::unexpected(screen.error());
	}
	if (*screen >= kRecordScreens) {
		return fail(std::format("437 with {}: only 0-{} are known", *screen, kRecordScreens - 1));
	}
	m.state().recordsScreen = static_cast<std::uint8_t>(*screen);
	m.context().until = Until::Records;
	return Flow::Yield;
}

// 712 (script-commands/700-799.md, Command 712): three values, the first two cut to a byte as the game does; waits
// until the screen is closed.
Result<Flow> onShowFrontierRecord(Machine &m) {
	constexpr std::uint16_t kByte = 0xFF;
	auto v = values<3>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	m.state().frontierRecord = FrontierRecord{static_cast<std::uint8_t>((*v)[0] & kByte),
											  static_cast<std::uint8_t>((*v)[1] & kByte), (*v)[2]};
	m.context().until = Until::FrontierRecord;
	return Flow::Yield;
}

// 473 (script-commands/400-499.md, Command 473): two values; waits until the screen is closed.
Result<Flow> onShowTowerRecord(Machine &m) {
	auto v = values<2>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	m.state().towerRecord = TowerRecord{(*v)[0], (*v)[1]};
	m.context().until = Until::TowerRecord;
	return Flow::Yield;
}

// 327: its operand is read and not used.
Result<Flow> onOpenBadgeShop(Machine &m) {
	if (auto unused = m.u16(); !unused) {
		return std::unexpected(unused.error());
	}
	m.state().shop = Shop{true, 0};
	m.context().until = Until::Shop;
	return Flow::Yield;
}

// 154, 214 and 197 (script-commands/100-199.md, Commands 154, 214 and 197).
Result<Flow> onMemberWithMove(Machine &m) {
	auto target = m.u16();
	auto move = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!target || !move) {
		return std::unexpected(!target ? target.error() : move.error());
	}
	if (!m.input().partySpecies || !m.input().partyMoves ||
		m.input().partyMoves->size() != m.input().partySpecies->size()) {
		return fail("154 asks for the party's moves, and none are given here");
	}
	std::uint16_t slot = kNoMember;
	for (std::size_t i = 0; i < m.input().partyMoves->size() && slot == kNoMember; ++i) {
		if ((*m.input().partySpecies)[i] != 0 && std::ranges::contains((*m.input().partyMoves)[i], *move)) {
			slot = static_cast<std::uint16_t>(i);
		}
	}
	auto set = setVariable(m.state(), *target, slot);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 305-308 (script-commands/300-399.md, Commands 305-308).
Result<Flow> onGiveWatch(Machine &m) {
	if ((m.state().watch & kWatchGiven) != 0) {
		return fail("305 with the Pokétch given already, which held the game's script past 240 frames");
	}
	m.state().watch |= kWatchGiven;
	m.context().until = Until::Frames;
	m.context().wait = kWatchFrames - 1;
	return Flow::Yield;
}

Result<Flow> onAddWatchApp(Machine &m) {
	auto app = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!app) {
		return std::unexpected(app.error());
	}
	if (*app >= kWatchAppCount) {
		return fail(std::format("307 adds Pokétch app {}, past the {} the game keeps", *app, kWatchAppCount));
	}
	m.state().watchApps |= 1u << *app;
	if (*app == kWatchAppMarked) {
		m.state().watch |= kWatchAppMarkedBit;
	}
	return Flow::Continue;
}

// 345 and 346 (script-commands/300-399.md, Commands 345 and 346).
// 343 and 344 (script-commands/300-399.md, Commands 343 and 344): the Pokédex given, a byte of save section 7.
Result<Flow> onGiveDex(Machine &m) {
	m.state().dexGiven = true;
	return Flow::Continue;
}

// 556 (script-commands/500-599.md, Command 556): the Pokédex's gender page given, a byte of save section 7; goes on at
// once.
Result<Flow> onGiveDexGenders(Machine &m) {
	m.state().dexGenders = true;
	return Flow::Continue;
}

// 555 (script-commands/500-599.md, Command 555): the Pokédex's other languages' entries given, the next byte; goes on
// at once.
Result<Flow> onGiveDexLanguages(Machine &m) {
	m.state().dexLanguages = true;
	return Flow::Continue;
}

Result<Flow> onGiveShoes(Machine &m) {
	m.state().runningShoes = true;
	return Flow::Continue;
}

Result<std::uint16_t> hasBadgeAnswer(Machine &m) {
	auto operand = m.u16();
	auto badge = operand.and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!badge) {
		return std::unexpected(badge.error());
	}
	if (*badge >= kBadges) {
		return fail(std::format("347: there is no badge {}", *badge));
	}
	if (!m.input().badges) {
		return fail("347 asks for the badges, and no save is given here");
	}
	return static_cast<std::uint16_t>(((*m.input().badges | m.state().badgesGiven) >> *badge) & 1);
}

// 348 (script-commands/300-399.md, Command 348): a badge, a value. Badges 8 and more were not seen to change anything.
Result<Flow> onGiveBadge(Machine &m) {
	auto badge = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!badge) {
		return std::unexpected(badge.error());
	}
	if (*badge >= kBadges) {
		return fail(std::format("348: there is no badge {}", *badge));
	}
	m.state().badgesGiven = static_cast<std::uint8_t>(m.state().badgesGiven | 1u << *badge);
	return Flow::Continue;
}

// 349 (script-commands/300-399.md, Command 349): the badges held, 0-8, with those 348 gave.
Result<std::uint16_t> badgeCountAnswer(Machine &m) {
	if (!m.input().badges) {
		return fail("349 asks for the badges, and no save is given here");
	}
	return static_cast<std::uint16_t>(std::popcount(static_cast<std::uint8_t>(*m.input().badges | m.state().badgesGiven)));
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
	return static_cast<std::uint16_t>((m.state().watch & kWatchGiven) != 0);
}

Result<std::uint16_t> hasWatchAppAnswer(Machine &m) {
	auto app = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!app) {
		return std::unexpected(app.error());
	}
	if (*app >= kWatchAppCount) {
		return fail(std::format("308 reads Pokétch app {}, past the {} the game keeps", *app, kWatchAppCount));
	}
	return static_cast<std::uint16_t>((m.state().watchApps >> *app) & 1);
}

Result<std::uint16_t> regionalSeenCountAnswer(Machine &m) {
	if (!m.input().regionalSeen) {
		return fail("286 asks for the Pokédex, and none is given here");
	}
	return *m.input().regionalSeen;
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
	c.set(Command::HealParty, onHealParty);
	c.set(Command::GiratinaForms, onGiratinaForms);
	c.set(Command::OrbsBack, onOrbsBack);
	c.set(Command::HasSpecies, onHasSpecies);
	c.set(Command::HasBadEgg, given(Command::HasBadEgg, hasBadEggAnswer));
	c.set(Command::HasEventMember, given(Command::HasEventMember, hasEventMemberAnswer));
	c.set(Command::FindEventMember, onFindEventMember);
	c.set(Command::GiveSeals, onGiveSeals);
	c.set(Command::RibbonCount, given(Command::RibbonCount, ribbonCountAnswer));
	c.set(Command::HasRibbon, onHasRibbon);
	c.set(Command::GiveRibbon, onGiveRibbon);
	c.set(Command::EffortTotal, onEffortTotal);
	c.set(Command::CountChangedRotom, onCountChangedRotom);
	c.set(Command::SetRotomForm, onSetRotomForm);
	c.set(Command::FormOf, onFormOf);
	c.set(Command::HasBadge, given(Command::HasBadge, hasBadgeAnswer));
	c.set(Command::GiveBadge, onGiveBadge);
	c.set(Command::BadgeCount, given(Command::BadgeCount, badgeCountAnswer));
	c.set(Command::GiveItem, given(Command::GiveItem, giveItemAnswer));
	c.set(Command::TakeItem, given(Command::TakeItem, takeItemAnswer));
	c.set(Command::BagRoom, given(Command::BagRoom, bagRoomAnswer));
	c.set(Command::BagHas, given(Command::BagHas, bagHasAnswer));
	c.set(Command::OpenStarters, onOpenStarters);
	c.set(Command::TakeStarter, onTakeStarter);
	c.set(Command::GivePokemon, onGivePokemon);
	c.set(Command::GiveEgg, onGiveEgg);
	c.set(Command::NameMember, onNameMember);
	c.set(Command::ReadStarter, onReadStarter);
	c.set(Command::CountFitBut, onCountFitBut);
	c.set(Command::OpenShop, onOpenShop);
	c.set(Command::OpenBadgeShop, onOpenBadgeShop);
	c.set(Command::OpenGoodsShop, [](Machine &m) { return openGoodsShop(m, kGoodsKind); });
	c.set(Command::OpenShop330, [](Machine &m) { return openGoodsShop(m, kShop330Kind); });
	c.set(Command::OpenBattlePointsShop, onOpenBattlePointsShop);
	c.set(Command::ShowRecords, onShowRecords);
	c.set(Command::BallCapsules, openScreen(Screen::BallCapsules));
	c.set(Command::TownMapView, openScreen(Screen::TownMapView));
	c.set(Command::Overlay121, openScreen(Screen::Overlay121));
	c.set(Command::CardPick, openScreen(Screen::CardPick));
	c.set(Command::PhraseScreen, onPhraseScreen);
	c.set(Command::ContestRecord, openScreen(Screen::ContestRecord));
	c.set(Command::Unnamed634, openScreen(Screen::Unnamed634));
	c.set(Command::Geonet, openScreen(Screen::Geonet));
	c.set(Command::PhraseInterview, openScreen(Screen::PhraseInterview));
	c.set(Command::Hatch, onHatch);
	c.set(Command::Autograph, openScreen(Screen::Autograph));
	c.set(Command::Legend, openScreen(Screen::Legend));
	c.set(Command::ShowFrontierRecord, onShowFrontierRecord);
	c.set(Command::ShowTowerRecord, onShowTowerRecord);
	c.set(Command::IsMachine, given(Command::IsMachine, isMachineAnswer));
	c.set(Command::IsPlate, given(Command::IsPlate, isPlateAnswer));
	c.set(Command::ItemPocket, given(Command::ItemPocket, itemPocketAnswer));
	c.set(Command::PartyMemberSpecies, given(Command::PartyMemberSpecies, partyMemberSpeciesAnswer));
	c.set(Command::MemberWithMove, onMemberWithMove);
	c.set(Command::PartyCount, given(Command::PartyCount, partyCountAnswer));
	c.set(Command::FirstNotEgg, given(Command::FirstNotEgg, firstNotEggAnswer));
	c.set(Command::NotPlayersMember, given(Command::NotPlayersMember, notPlayersAnswer));
	c.set(Command::PartyHasSpecies, onPartyHasSpecies);
	c.set(Command::Friendship, onFriendship);
	c.set(Command::Condition, onCondition);
	c.set(Command::LoadTrade, onLoadTrade);
	c.set(Command::TradeWanted, given(Command::TradeWanted, tradeWantedAnswer));
	c.set(Command::MakeTrade, onMakeTrade);
	c.set(Command::EndTrade, onEndTrade);
	c.set(Command::OpenPartyPick, onOpenPartyPick);
	c.set(Command::OpenPlainPick, onOpenPartyPick);
	c.set(Command::PartyPick, given(Command::PartyPick, partyPickAnswer));
	c.set(Command::GiveWatch, onGiveWatch);
	c.set(Command::HasWatch, given(Command::HasWatch, hasWatchAnswer));
	c.set(Command::AddWatchApp, onAddWatchApp);
	c.set(Command::HasWatchApp, given(Command::HasWatchApp, hasWatchAppAnswer));
	c.set(Command::RegionalSeenCount, given(Command::RegionalSeenCount, regionalSeenCountAnswer));
	c.set(Command::SeenCount, given(Command::SeenCount, seenCountAnswer));
	c.set(Command::UnownSeenCount, given(Command::UnownSeenCount, unownSeenCountAnswer));
	c.set(Command::HatchedCount, given(Command::HatchedCount, hatchedCountAnswer));
	c.set(Command::AnyVirus, given(Command::AnyVirus, anyVirusAnswer));
	c.set(Command::GiveDex, onGiveDex);
	c.set(Command::GiveDexGenders, onGiveDexGenders);
	c.set(Command::GiveDexLanguages, onGiveDexLanguages);
	c.set(Command::ReadDex, given(Command::ReadDex, readDexAnswer));
	c.set(Command::GiveShoes, onGiveShoes);
	c.set(Command::ReadShoes, given(Command::ReadShoes, readShoesAnswer));
}

}  // namespace pt::script
