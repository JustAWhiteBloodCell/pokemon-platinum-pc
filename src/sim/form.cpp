#include "sim/form.h"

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
