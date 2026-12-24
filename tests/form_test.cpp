// A Pokémon's form (docs/re/saves.md, Forms): the member map, the recalculation on records built here, and with PT_ROM
// Giratina's stats and ability in both forms as tools/harness/save_form_stats.py saw them.

#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "rom_fixture.h"
#include "sim/battle/data.h"
#include "sim/battle/party.h"
#include "sim/form.h"

using namespace pt;
namespace form = sim::form;

namespace {

constexpr std::uint16_t kGiratina = 487, kShedinja = 292, kPikachu = 25;

void members() {
	PT_CHECK(form::personalMember(kGiratina, 0) == kGiratina && form::personalMember(kGiratina, 1) == 501);
	PT_CHECK(form::personalMember(kGiratina, 2) == kGiratina);
	PT_CHECK(form::personalMember(386, 1) == 496 && form::personalMember(386, 3) == 498);
	PT_CHECK(form::personalMember(413, 2) == 500 && form::personalMember(492, 1) == 502);
	PT_CHECK(form::personalMember(479, 1) == 503 && form::personalMember(479, 5) == 507 && form::personalMember(479, 6) == 479);
	PT_CHECK(form::personalMember(kPikachu, 1) == kPikachu);
}

formats::SpeciesRecord record(std::uint8_t hpBase, std::uint8_t attackBase, std::uint8_t ability) {
	formats::SpeciesRecord r;
	r.baseStats = {hpBase, attackBase, 50, 50, 50, 50};
	r.types = {7, 14};
	r.abilities = {ability, 0};
	return r;
}

// 772's moves, as tools/harness/script_rotom.py saw them: (form, moves, new form, move slot) -> (moves, PP). The
// moves had PP 5; a new move has its full PP (here 84 30, 315 5, 403 20).
void rotomMoves() {
	const auto pp = [](std::uint16_t id) -> std::uint8_t { return id == 84 ? 30 : id == 403 ? 20 : id == 315 ? 5 : 0; };
	struct Case {
		std::uint8_t form;
		std::array<std::uint16_t, 4> moves;
		std::uint8_t newForm, moveSlot;
		std::array<std::uint16_t, 4> wantMoves;
		std::array<std::uint8_t, 4> wantPp;
	};
	const std::array<Case, 7> cases{{
		{2, {56, 84, 0, 0}, 0, 3, {84, 0, 0, 0}, {5, 0, 0, 0}},
		{1, {315, 0, 0, 0}, 0, 3, {84, 0, 0, 0}, {30, 0, 0, 0}},
		{3, {33, 59, 45, 98}, 0, 3, {33, 45, 98, 0}, {5, 5, 5, 0}},
		{0, {33, 45, 52, 98}, 4, 1, {33, 403, 52, 98}, {5, 20, 5, 5}},
		{0, {33, 0, 0, 0}, 4, 3, {33, 403, 0, 0}, {5, 20, 0, 0}},
		{3, {33, 45, 59, 98}, 4, 0, {33, 45, 403, 98}, {5, 5, 20, 5}},
		{5, {437, 45, 0, 0}, 1, 3, {315, 45, 0, 0}, {5, 5, 0, 0}},
	}};
	for (const Case &c : cases) {
		sim::battle::Battler b;
		b.species = script::kRotom;
		b.level = 20;
		b.form = c.form;
		b.moves = c.moves;
		for (std::size_t i = 0; i < b.moves.size(); ++i) {
			b.pp[i] = b.moves[i] != 0 ? 5 : 0;
		}
		form::setRotomForm(b, script::RotomForm{0, c.newForm, c.moveSlot}, record(50, 50, 26), pp);
		PT_CHECK(b.moves == c.wantMoves && b.pp == c.wantPp && b.form == c.newForm);
	}
}

// The HP keeps the damage; fainted stays 0, Shedinja 1; types, ability and stats from the form's record.
void recalculated() {
	sim::battle::Battler b;
	b.species = kGiratina;
	b.level = 50;
	form::setForm(b, 0, record(100, 50, 46));
	PT_CHECK(b.hp == b.maxHp && b.ability == 46 && b.form == 0);
	const std::uint16_t attack = b.attack, max = b.maxHp;
	b.hp = static_cast<std::uint16_t>(max - 30);
	form::setForm(b, 1, record(120, 90, 26));
	PT_CHECK(b.form == 1 && b.ability == 26 && b.attack > attack && b.maxHp > max);
	PT_CHECK(b.hp == b.maxHp - 30 && b.types == (std::array<std::uint8_t, 2>{7, 14}));
	b.hp = 0;
	form::setForm(b, 0, record(100, 50, 46));
	PT_CHECK(b.hp == 0 && b.maxHp == max);
	sim::battle::Battler shed;
	shed.species = kShedinja;
	shed.level = 20;
	shed.hp = 1;
	shed.maxHp = 1;
	form::setForm(shed, 0, record(1, 90, 25));
	PT_CHECK(shed.hp == 1);
	// By the rule: with the orb Origin, else Altered; Other is Origin whatever it holds; an egg keeps its form.
	sim::battle::Battler held = b, plain = b, egg = b;
	held.item = script::kFormItem;
	egg.egg = true;
	PT_CHECK(form::giratinaForm(held, script::GiratinaForms::ByItem) == form::kOrigin);
	PT_CHECK(form::giratinaForm(plain, script::GiratinaForms::ByItem) == form::kAltered);
	PT_CHECK(form::giratinaForm(plain, script::GiratinaForms::Other) == form::kOrigin);
	std::vector<formats::SpeciesRecord> species(kGiratina + 1);
	species[kGiratina] = record(100, 50, 46);
	const form::Records forms{{501, record(100, 90, 26)}};
	std::array<sim::battle::Battler, 3> party{held, plain, egg};
	PT_CHECK(form::setGiratinaForms(party, script::GiratinaForms::ByItem, species, forms));
	PT_CHECK(party[0].form == 1 && party[0].ability == 26 && party[1].form == 0 && party[1].ability == 46);
	PT_CHECK(party[2].form == egg.form && party[2].ability == egg.ability);
	PT_CHECK(!form::setGiratinaForms(party, script::GiratinaForms::Other, species, {}));
}

// The harness's level-5 Giratina (personality 0xD9E2A6AC, IVs 0x0A818BD9, no effort): HP 31 in both forms; attack,
// defence, speed, special attack and special defence 17, 15, 14, 15, 17 and ability 46 Altered, 19, 13, 14, 17, 15
// and 26 Origin.
void fromRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("form_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	auto data = image ? sim::battle::readData(*image) : rom::Result<sim::battle::Data>(std::unexpected(image.error()));
	auto forms = image ? form::readRecords(*image) : rom::Result<form::Records>(std::unexpected(image.error()));
	PT_CHECK(data && forms && forms->size() == 12);
	if (!data || !forms) {
		return;
	}
	sim::battle::Battler b;
	b.species = kGiratina;
	b.level = 5;
	b.personality = 0xD9E2A6AC;
	b.ivs = 0x0A818BD9;
	using Stats = std::array<std::uint16_t, 7>;
	const auto stats = [&] { return Stats{b.hp, b.maxHp, b.attack, b.defence, b.speed, b.spAttack, b.spDefence}; };
	form::setForm(b, form::kAltered, *form::recordOf(kGiratina, form::kAltered, data->species, *forms));
	PT_CHECK(stats() == (Stats{31, 31, 17, 15, 14, 15, 17}) && b.ability == 46);
	form::setForm(b, form::kOrigin, *form::recordOf(kGiratina, form::kOrigin, data->species, *forms));
	PT_CHECK(stats() == (Stats{31, 31, 19, 13, 14, 17, 15}) && b.ability == 26);
	std::printf("form_test: Giratina's two forms' stats and abilities as the harness saw them\n");
}

// Shiny: the four halves of the personality and the trainer's id xor to under 8.
void shiny() {
	PT_CHECK(sim::battle::isShiny(0x12345678, 0x12345678) && sim::battle::isShiny(0x00010000, 0x00000006));
	PT_CHECK(!sim::battle::isShiny(0x00010000, 0x00000009) && !sim::battle::isShiny(0x80000000, 0));
}

}  // namespace

int main() {
	shiny();
	members();
	recalculated();
	rotomMoves();
	fromRom();
	return pt::test::finish("form_test");
}
