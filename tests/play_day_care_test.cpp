// The Day Care in play (script-commands/400-499.md, The Day Care), on synthetic saves (play_test.cpp runs them).
#include <cstdio>
#include <optional>
#include <vector>

#include "apps/play.h"
#include "rom_fixture.h"

using namespace pt;
#include "play.h"

using namespace pt;

namespace pt::play_test {

// The Day Care in play (script-commands/400-499.md, The Day Care; tools/harness/script_day_care.py): 432's request
// leaves the only member in slot 0 and the save keeps it there; with 500 experience gained in the save, 420's takes it
// back at level 10 with Absorb learnt on the way, its species in the variable, and the save has it in the party.
void dayCareServed(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kTurtwig = 387, kTackle = 33, kWithdraw = 110, kAbsorb = 71;
	constexpr std::uint32_t kLevel5 = 135, kGained = 500;  // medium slow: 635 is level 10 (560 to 741)
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.trainerId = 0xC8CE7175;
	formats::PartyMember m;
	m.personality = 0x8F5A81AF;
	m.section(0)[0] = kTurtwig & 0xFF;
	m.section(0)[1] = kTurtwig >> 8;
	for (std::size_t i = 0; i < 4; ++i) {
		m.section(0)[4 + i] = static_cast<std::uint8_t>(0xC8CE7175u >> 8 * i);
		m.section(0)[8 + i] = static_cast<std::uint8_t>(kLevel5 >> 8 * i);
	}
	m.section(1)[0] = kTackle;
	m.section(1)[2] = kWithdraw;
	m.battle[4] = 5;
	m.battle[6] = m.battle[8] = 20;
	s.party = {m};
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : blank;
	PT_CHECK(file && save);
	if (!file || !save)
		return;
	const auto served = [&](const std::vector<std::uint8_t> &chip, script::DayCareAsk ask)
		-> std::optional<std::pair<std::unique_ptr<apps::Game>, formats::Save>> {
		auto loaded = formats::readSave(chip);
		apps::PlayOptions o = base;
		PT_CHECK(loaded && apps::startFromSave(*loaded, o).has_value());
		o.saveFile = chip;
		o.scripts.dayCareAsk = ask;
		auto game = apps::Game::create(image, o);
		PT_CHECK(game.has_value());
		if (!game)
			return std::nullopt;
		PT_CHECK((*game)->step({}).has_value() && !(*game)->scripts().dayCareAsk);
		auto out = (*game)->saveBytes();
		auto back = out ? formats::readSave(*out) : std::unexpected(out.error());
		PT_CHECK(back.has_value());
		if (!back)
			return std::nullopt;
		return std::pair{std::move(*game), *back};
	};
	auto left = served(*file, {script::DayCareAction::Leave, 0, 0});
	if (!left)
		return;
	PT_CHECK(left->first->wild().party.empty() && left->first->dayCare().slots[0]);
	const formats::DayCareSlot &slot = left->second.dayCare[0];
	PT_CHECK(left->second.party.empty() && slot.pokemon && slot.pokemon->species() == kTurtwig && slot.gained == 0);
	formats::Save grown = left->second;
	grown.dayCare[0].gained = kGained;
	auto grownFile = formats::writeSave(*file, grown);
	PT_CHECK(grownFile.has_value());
	if (!grownFile)
		return;
	auto back = served(*grownFile, {script::DayCareAction::TakeBack, 0, 0x8004});
	if (!back)
		return;
	const auto &party = back->first->wild().party;
	PT_CHECK(party.size() == 1 && party[0].level == 10 && party[0].experience == kLevel5 + kGained);
	PT_CHECK(party.size() == 1 && party[0].moves[2] == kAbsorb && party[0].hp == party[0].maxHp);
	PT_CHECK(script::variable(back->first->scripts(), 0x8004) == kTurtwig && !back->first->dayCare().slots[0]);
	PT_CHECK(back->second.party.size() == 1 && back->second.party[0].level() == 10 && !back->second.dayCare[0].pokemon);
}

// 798's request served (script-commands/700-799.md, Command 798): a Giratina in its Origin form holding the Griseous
// Orb, which 798 has put in the bag, loses it and goes back to form 0 with that form's stats.
void orbReturned(const rom::Image &image, const apps::PlayOptions &base) {
	apps::PlayOptions o = base;
	o.scripts = {};
	sim::battle::Battler giratina;
	giratina.species = script::kGiratina;
	giratina.level = 50;
	giratina.form = 1;
	giratina.item = sim::battle::kGriseousOrb;
	giratina.hp = giratina.maxHp = 100;
	o.party = {giratina};
	o.scripts.dayCareAsk = script::DayCareAsk{script::DayCareAction::ReturnOrb, 0, 0};
	auto game = apps::Game::create(image, o);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	PT_CHECK((*game)->step({}).has_value() && !(*game)->scripts().dayCareAsk);
	const auto &b = (*game)->wild().party.at(0);
	PT_CHECK(b.item == 0 && b.form == 0 && b.maxHp != 100);
	o.scripts.dayCareAsk = script::DayCareAsk{script::DayCareAction::ReturnOrb, 1, 0};
	auto past = apps::Game::create(image, o);
	PT_CHECK(past && !(*past)->step({}));
}

}  // namespace pt::play_test
