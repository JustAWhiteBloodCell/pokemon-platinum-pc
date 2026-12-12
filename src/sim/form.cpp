#include "sim/form.h"

#include <algorithm>
#include <array>
#include <format>

#include "fs/tree.h"
#include "sim/battle/party.h"

namespace pt::sim::form {

namespace {

// A species with forms of their own records: its forms 1 to `last` read members `first` + form - 1.
struct FormMembers {
	std::uint16_t species = 0;
	std::uint8_t last = 0;
	std::uint16_t first = 0;
};
constexpr std::uint16_t kDeoxys = 386, kWormadam = 413, kRotom = 479, kShaymin = 492, kShedinja = 292;
constexpr std::array<FormMembers, 5> kFormMembers{{
	{kDeoxys, 3, 496},
	{kWormadam, 2, 499},
	{script::kGiratina, 1, 501},
	{kShaymin, 1, 502},
	{kRotom, 5, 503},
}};
constexpr std::uint16_t kFirstFormMember = 496, kLastFormMember = 507;

}  // namespace

std::uint16_t personalMember(std::uint16_t species, std::uint8_t form) {
	for (const FormMembers &f : kFormMembers) {
		if (f.species == species && form >= 1 && form <= f.last) {
			return static_cast<std::uint16_t>(f.first + form - 1);
		}
	}
	return species;
}

rom::Result<Records> readRecords(const rom::Image &image) {
	const fs::Tree tree(image);
	auto personal = tree.archive("poketool/personal/pl_personal.narc");
	auto items = tree.archive("itemtool/itemdata/pl_item_data.narc");
	if (!personal || !items) {
		return std::unexpected(!personal ? personal.error() : items.error());
	}
	Records out;
	for (std::uint16_t member = kFirstFormMember; member <= kLastFormMember; ++member) {
		auto bytes = personal->member(member);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		auto record = formats::readSpecies(*bytes, items->size());
		if (!record) {
			return std::unexpected(rom::Error{std::format("form record {}: {}", member, record.error().message)});
		}
		out[member] = *record;
	}
	return out;
}

const formats::SpeciesRecord *recordOf(std::uint16_t species, std::uint8_t form,
									   std::span<const formats::SpeciesRecord> speciesRecords, const Records &forms) {
	const std::uint16_t member = personalMember(species, form);
	if (member != species) {
		const auto found = forms.find(member);
		return found == forms.end() ? nullptr : &found->second;
	}
	return species < speciesRecords.size() ? &speciesRecords[species] : nullptr;
}

void setForm(battle::Battler &b, std::uint8_t form, const formats::SpeciesRecord &record) {
	const std::uint16_t oldHp = b.hp, oldMax = b.maxHp;
	b.form = form;
	b.types = record.types;
	b.ability = battle::abilityOf(record, b.personality);
	battle::setStats(b, record);
	if (oldHp == 0 && oldMax != 0) {
		return;  // fainted: stays at 0
	}
	if (b.species == kShedinja) {
		b.hp = 1;
	} else if (oldHp == 0) {
		b.hp = b.maxHp;  // a new Pokémon
	} else if (const int hp = oldHp + b.maxHp - oldMax; hp != 0) {
		b.hp = static_cast<std::uint16_t>(hp);
	}
}

void setRotomForm(battle::Battler &b, const script::RotomForm &change, const formats::SpeciesRecord &record,
				  const std::function<std::uint8_t(std::uint16_t)> &movePp) {
	const std::uint16_t move = kRotomMoves[change.form];
	const auto give = [&](std::size_t slot, std::uint16_t id) {
		b.moves[slot] = id;
		b.pp[slot] = movePp(id);
	};
	bool found = false;
	for (std::size_t slot = 0; slot < b.moves.size();) {
		const bool formMove = b.moves[slot] != 0 && std::ranges::find(kRotomMoves, b.moves[slot]) != kRotomMoves.end();
		found = found || formMove;
		if (formMove && move == 0) {
			std::shift_left(b.moves.begin() + static_cast<std::ptrdiff_t>(slot), b.moves.end(), 1);
			std::shift_left(b.pp.begin() + static_cast<std::ptrdiff_t>(slot), b.pp.end(), 1);
			b.moves.back() = 0;
			b.pp.back() = 0;
			continue;
		}
		if (formMove) {
			give(slot, move);
		}
		++slot;
	}
	if (!found && move != 0) {
		const auto empty = std::ranges::find(b.moves, std::uint16_t{0});
		give(empty != b.moves.end() ? static_cast<std::size_t>(empty - b.moves.begin()) : change.moveSlot, move);
	}
	if (b.moves[0] == 0) {
		give(0, kRotomLastMove);
	}
	setForm(b, change.form, record);
}

std::uint8_t giratinaForm(const battle::Battler &b, script::GiratinaForms rule) {
	return rule == script::GiratinaForms::Other || b.item == script::kFormItem ? kOrigin : kAltered;
}

bool setGiratinaForms(std::span<battle::Battler> party, script::GiratinaForms rule,
					  std::span<const formats::SpeciesRecord> speciesRecords, const Records &forms) {
	for (battle::Battler &b : party) {
		if (b.species != script::kGiratina || b.egg) {
			continue;
		}
		const std::uint8_t form = giratinaForm(b, rule);
		const formats::SpeciesRecord *record = recordOf(b.species, form, speciesRecords, forms);
		if (record == nullptr) {
			return false;
		}
		setForm(b, form, *record);
	}
	return true;
}

}  // namespace pt::sim::form
