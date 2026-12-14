// Ribbons, effort and Rotom's forms: what the engine does for each command (docs/design/script-runner.md).

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <limits>
#include <string_view>
#include <utility>

#include "formats/species.h"
#include "script/command_parts.h"
#include "script/movement.h"
#include "script/score.h"

namespace pt::script {

namespace {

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

// 770 (script-commands/700-799.md, Command 770): five variables, set to 0, then the k-th to 1 where a Rotom of form
// k (1-5) that is not an egg is in the party (with 772's forms), the Day Care or a PC box. Refused without all three.
Result<Flow> onOwnedRotomForms(Machine &m) {
	std::array<std::uint16_t, kOwnedRotomForms> outs{};
	for (std::uint16_t &out : outs) {
		auto got = m.u16();
		if (!got) {
			return std::unexpected(got.error());
		}
		out = *got;
	}
	const Input &in = m.input();
	if (!in.partySpecies || !in.partyForms || !in.dayCare || !in.boxMembers) {
		return fail("770 with no party, Day Care or boxes given");
	}
	std::array<bool, kRotomForms> owned{};
	const auto own = [&](std::uint16_t species, bool egg, std::uint8_t form) {
		if (species == kRotom && !egg && form < owned.size()) {
			owned[form] = true;
		}
	};
	for (std::size_t slot = 0; slot < in.partySpecies->size() && slot < in.partyForms->size(); ++slot) {
		own((*in.partySpecies)[slot], false, formOf(m, slot));  // an egg's species is 0 here
	}
	for (const auto &d : *in.dayCare) {
		if (d) {
			own(d->species, false, d->form);
		}
	}
	for (const auto &b : *in.boxMembers) {
		if (b) {
			own(b->species, b->egg, b->form);
		}
	}
	for (std::size_t k = 0; k < kOwnedRotomForms; ++k) {
		if (auto set = setVariable(m.state(), outs[k], owned[k + 1] ? 1 : 0); !set) {
			return std::unexpected(set.error());
		}
	}
	return Flow::Continue;
}

// 149 (script-commands/100-199.md, Command 149): a party slot (a value) and a variable, which gets that member's form
// (formOf). Goes on at once.
Result<Flow> onMemberForm(Machine &m) {
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	auto out = slot ? m.u16() : std::unexpected(slot.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto &forms = m.input().partyForms;
	auto size = partySlot(forms ? forms->size() : 0, forms.has_value(), 149, *slot);
	if (!size) {
		return std::unexpected(size.error());
	}
	auto set = setVariable(m.state(), *out, formOf(m, *slot));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 147 (script-commands/100-199.md, Command 147): a seal (1-80, a value) and a variable, which gets how many of it are
// held, in the case and on the capsules, after 148's changes. Goes on at once.
Result<Flow> onSealsHeld(Machine &m) {
	auto seal = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	auto out = seal ? m.u16() : std::unexpected(seal.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto &sealCase = m.input().sealCase;
	if (!sealCase) {
		return fail("147 asks for the seal case, and no save is given here");
	}
	if (*seal == 0 || *seal > kSealKinds) {
		return fail(std::format("147: seal {}, which the game reads outside the case", *seal));
	}
	int held = sealCase->held[*seal - 1u];
	for (const SealChange &c : m.state().seals) {
		held += c.seal == *seal ? c.n : 0;
	}
	auto set = setVariable(m.state(), *out, static_cast<std::uint16_t>(held));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 536 (script-commands/500-599.md, Command 536): a variable, which gets a seen species with a regional Pokédex number,
// the one a field draw mod how many there are picks in regional order. The engine fails with none, where the game
// divides by 0.
Result<Flow> onSeenRegional(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto &seen = m.input().dexSeen;
	const std::span<const std::uint16_t> numbers = m.input().regionalNumbers;
	if (!seen || numbers.empty()) {
		return fail("536 asks for the Pokédex, and none is given here");
	}
	std::vector<std::pair<std::uint16_t, std::uint16_t>> picks;  // regional number, species
	for (std::uint16_t s = 1; s < numbers.size() && s <= kLastSpecies; ++s) {
		const bool bit = (((*seen)[(s - 1u) / 8] >> ((s - 1u) % 8)) & 1) != 0;
		if (numbers[s] != 0 && (bit || std::ranges::contains(m.state().seenSpecies, s))) {
			picks.emplace_back(numbers[s], s);
		}
	}
	if (picks.empty()) {
		return fail("536 with no seen species in the regional Pokédex: the game divides by 0");
	}
	std::ranges::sort(picks);
	auto draw = fieldDraw(m, "536");
	if (!draw) {
		return std::unexpected(draw.error());
	}
	auto set = setVariable(m.state(), *out, picks[*draw % picks.size()].second);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 612 (script-commands/600-699.md, Command 612): a variable, which gets how many of the two genders the party's
// Combee (not eggs) have: 2 for a male and a female, 1 for one of them, 0 for none. Goes on at once.
Result<Flow> onCombeePair(Machine &m) {
	constexpr std::uint16_t kCombee = 415;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto &species = m.input().partySpecies;
	const auto &genders = m.input().partyGenders;
	if (!species || !genders || genders->size() != species->size()) {
		return fail("612 asks for the party, and no party is given here");
	}
	bool male = false, female = false;
	for (std::size_t i = 0; i < species->size(); ++i) {
		male |= (*species)[i] == kCombee && (*genders)[i] == formats::kMale;
		female |= (*species)[i] == kCombee && (*genders)[i] == formats::kFemale;
	}
	auto set = setVariable(m.state(), *out, static_cast<std::uint16_t>(int{male} + int{female}));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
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

// 570 (script-commands/500-599.md, Command 570): variables A and B, then a party slot (a value). B gets the member's
// kind of footprint and A 1 when it leaves one, from `Input::footprints`; Giratina's Origin Forme leaves none. Refused:
// a slot past the party, a species past the table.
Result<Flow> onFootprint(Machine &m) {
	constexpr std::uint16_t kGiratina = 487;
	auto leaves = m.u16();
	auto kind = leaves ? m.u16() : std::unexpected(leaves.error());
	auto slot = kind ? m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); })
					 : std::unexpected(kind.error());
	if (!slot) {
		return std::unexpected(slot.error());
	}
	const auto &species = m.input().partySpecies;
	const auto &forms = m.input().partyForms;
	auto size = partySlot(species ? species->size() : 0, species && forms && forms->size() == species->size(), 570,
						  *slot);
	if (!size) {
		return std::unexpected(size.error());
	}
	const std::uint16_t member = (*species)[*slot];
	const auto &table = m.input().footprints;
	if (member >= table.size()) {
		return fail(std::format("570: species {} is past the footprint table", member));
	}
	const Footprint row = table[member];
	const bool origin = member == kGiratina && formOf(m, *slot) != 0;
	auto set = setVariable(m.state(), *leaves, row.leaves && !origin ? 1 : 0);
	set = set ? setVariable(m.state(), *kind, row.kind) : set;
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 772 (script-commands/700-799.md, Commands 771, 772 and 773): a party slot, a move slot, an unused value and a form
// (values); a Rotom takes the form, another species does not change. The engine refuses a form past 5 and a move slot
// past 3. Whoever keeps the party changes its moves (sim::form::setRotomForm).
Result<Flow> onSetRotomForm(Machine &m) {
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

// 442 (script-commands/400-499.md, Command 442): an amount and a party slot (values). Whoever keeps the party adds the
// amount to the member's friendship with its bonuses; an amount of 0 adds nothing.
Result<Flow> onAddFriendship(Machine &m) {
	auto asked = values<2>(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto [amount, slot] = *asked;
	const auto &species = m.input().partySpecies;
	auto size = partySlot(species ? species->size() : 0, species.has_value(), 442, slot);
	if (!size) {
		return std::unexpected(size.error());
	}
	if (amount > std::numeric_limits<std::uint8_t>::max()) {
		return fail(std::format("442 adds {} friendship, past any friendship", amount));
	}
	if (amount != 0) {
		m.state().friendshipGains.push_back(
			FriendshipGain{static_cast<std::uint8_t>(slot), static_cast<std::uint8_t>(amount)});
	}
	return Flow::Continue;
}

// 611 (script-commands/600-699.md, Command 611): a form (a value) for every Deoxys in the party; whoever holds the
// party sets it and the stats. The script goes on in the next frame.
Result<Flow> onSetDeoxysForm(Machine &m) {
	auto form = values<1>(m);
	if (!form) {
		return std::unexpected(form.error());
	}
	if ((*form)[0] >= kDeoxysForms) {
		return fail(std::format("611: Deoxys has no form {}", (*form)[0]));
	}
	m.state().deoxysForm = static_cast<std::uint8_t>((*form)[0]);
	return Flow::Yield;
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

}  // namespace

void addRibbonCommands(Commands &c) {
	c.set(Command::RibbonCount, given(Command::RibbonCount, ribbonCountAnswer));
	c.set(Command::HasRibbon, onHasRibbon);
	c.set(Command::OwnedRotomForms, onOwnedRotomForms);
	c.set(Command::GiveRibbon, onGiveRibbon);
	c.set(Command::EffortTotal, onEffortTotal);
	c.set(Command::CountChangedRotom, onCountChangedRotom);
	c.set(Command::SetRotomForm, onSetRotomForm);
	c.set(Command::Footprint, onFootprint);
	c.set(Command::SetDeoxysForm, onSetDeoxysForm);
	c.set(Command::AddFriendship, onAddFriendship);
	c.set(Command::FormOf, onFormOf);
	c.set(Command::MemberForm, onMemberForm);
	c.set(Command::SealsHeld, onSealsHeld);
	c.set(Command::SeenRegional, onSeenRegional);
	c.set(Command::CombeePair, onCombeePair);
}

}  // namespace pt::script
