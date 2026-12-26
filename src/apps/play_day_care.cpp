#include <algorithm>
#include <format>

#include "apps/play.h"
#include "apps/play_types.h"

// The Day Care in play (script-commands/400-499.md, The Day Care): its slots from the save, what the scripts are told
// of them, and the leaving, taking back and refusing they ask for.
namespace pt::apps {

using rom::Error;

rom::Result<sim::battle::Battler> savedBattler(const formats::PartyMember &m) {
	sim::battle::Battler b;
	b.species = m.species();
	b.level = m.level();
	b.attack = m.stat(0);
	b.defence = m.stat(1);
	b.speed = m.stat(2);
	b.spAttack = m.stat(3);
	b.spDefence = m.stat(4);
	b.hp = m.hp();
	b.maxHp = m.maxHp();
	for (std::size_t i = 0; i < 4; ++i) {
		b.moves[i] = m.move(i);
		b.pp[i] = m.pp(i);
		b.ppUps[i] = std::min(m.ppUps(i), sim::battle::kPpUpsMost);
	}
	b.personality = m.personality;
	b.ivs = m.ivs();
	b.experience = m.experience();
	b.trainerId = m.trainerId();
	b.nickname = m.nickname();
	constexpr std::size_t kHeldItemAt = 0x02, kFriendshipAt = 0x0C;  // section A (saves.md, Party entry)
	b.item = static_cast<std::uint16_t>(m.section(0)[kHeldItemAt] | m.section(0)[kHeldItemAt + 1] << 8);
	b.friendship = m.section(0)[kFriendshipAt];
	b.egg = m.egg();
	for (std::size_t i = 0; i < 6; ++i) {
		b.effort[i] = m.effort(i);
	}
	// The ability (A + 0x0D) and the form (B + 0x18 bits 3-7) (saves.md, Party entry).
	constexpr std::size_t kAbilityAt = 0x0D, kFormAt = 0x18;
	constexpr unsigned kFormShift = 3;
	b.ability = m.section(0)[kAbilityAt];
	b.form = static_cast<std::uint8_t>(m.section(1)[kFormAt] >> kFormShift);
	// The ball (D + 0x1B) and the egg's place (D + 0x16, or B + 0x1C where that is "far away") (saves.md, Party entry).
	constexpr std::size_t kBallAt = 0x1B, kEggPlaceAt = 0x16, kOwnEggPlaceAt = 0x1C;
	constexpr std::uint16_t kFarAwayPlace = 3002;
	b.ball = m.section(3)[kBallAt];
	b.eggPlace = rom::le16(m.section(3), kEggPlaceAt);
	if (const std::uint16_t own = rom::le16(m.section(1), kOwnEggPlaceAt); b.eggPlace == kFarAwayPlace && own != 0) {
		b.eggPlace = own;
	}
	if (b.hp > b.maxHp) {
		return std::unexpected(Error{"the save's party has a Pokémon with more HP than its maximum"});
	}
	return b;
}

rom::Result<void> Game::loadDayCare() {
	dayCare_ = {};
	if (!startSave_) {
		return {};
	}
	const sim::battle::Data &data = wildWorld_->battle;
	for (std::size_t n = 0; n < sim::day_care::kSlots; ++n) {
		const formats::DayCareSlot &saved = startSave_->dayCare[n];
		if (!saved.pokemon) {
			continue;
		}
		auto b = savedBattler(*saved.pokemon);
		if (!b) {
			return std::unexpected(b.error());
		}
		// A box entry keeps no level or stats: the level from the experience, the stats from it.
		if (b->species >= data.species.size() || data.species[b->species].growthRate >= data.growth.size()) {
			return std::unexpected(Error{std::format("the Day Care's slot {}: no species {}", n, b->species)});
		}
		const formats::SpeciesRecord &record = data.species[b->species];
		sim::day_care::Slot slot{*b, 0};
		b->level = *sim::day_care::levelWithGain(slot, data);
		sim::battle::setStats(*b, record);
		b->hp = b->maxHp;
		dayCare_.slots[n] = sim::day_care::Slot{*b, saved.gained};
	}
	dayCare_.egg = startSave_->eggWaiting;
	return {};
}

void Game::giveDayCare(script::Input &told) const {
	const sim::battle::Data &data = wildWorld_->battle;
	std::array<std::optional<script::DayCareMember>, script::kDayCareSlots> slots;
	for (std::size_t n = 0; n < slots.size(); ++n) {
		if (const auto &s = dayCare_.slots[n]) {
			slots[n] = script::DayCareMember{s->pokemon.species, sim::day_care::levelWithGain(*s, data).value_or(0),
											 sim::day_care::levelsGained(*s, data).value_or(0), s->pokemon.form};
		}
	}
	told.dayCare = slots;
	told.dayCareCompatibility = sim::day_care::compatibility(dayCare_, data);
	told.eggWaiting = dayCare_.egg != 0;
}

rom::Result<void> Game::orbReturned(sim::battle::Battler &b) const {
	constexpr std::uint16_t kShaymin = 492;
	if (b.item == sim::battle::kGriseousOrb) {
		b.item = 0;
	}
	const bool formed = b.species == script::kRotom || b.species == script::kGiratina || b.species == kShaymin;
	if (!formed || b.form == 0) {
		return {};
	}
	const formats::SpeciesRecord *record = sim::form::recordOf(b.species, 0, wildWorld_->battle.species, formRecords_);
	if (record == nullptr) {
		return std::unexpected(Error{std::format("species {} has no form 0 record", b.species)});
	}
	if (b.species == script::kRotom) {
		const auto &moves = wildWorld_->battle.moves;
		sim::form::setRotomForm(b, script::RotomForm{0, 0, 0}, *record,
								[&moves](std::uint16_t id) -> std::uint8_t { return id < moves.size() ? moves[id].pp : 0; });
	} else {
		sim::form::setForm(b, 0, *record);
	}
	return {};
}

rom::Result<void> Game::serveDayCare(sim::wild::State &wild, script::ScriptState &scripts) {
	const auto asked = std::exchange(scripts.dayCareAsk, std::nullopt);
	if (!asked) {
		return {};
	}
	switch (asked->action) {
	case script::DayCareAction::Leave:
		if (auto left = sim::day_care::leave(dayCare_, wild.party, asked->index); !left) {
			return std::unexpected(Error{"432: " + left.error().message});
		}
		return {};
	case script::DayCareAction::TakeBack: {
		auto species = sim::day_care::takeBack(dayCare_, wild.party, asked->index, wildWorld_->battle);
		if (!species) {
			return std::unexpected(Error{"420: " + species.error().message});
		}
		// Word 0 is its nickname, now the last party member's.
		scripts.buffers[0] = script::Text::MemberName;
		scripts.bufferValues[0] = static_cast<std::uint16_t>(wild.party.size() - 1);
		if (auto set = script::setVariable(scripts, asked->variable, *species); !set) {
			return std::unexpected(Error{"420: " + set.error().message});
		}
		return {};
	}
	case script::DayCareAction::GiveEgg: {
		// The game does not check for room; its script does (`guess`), so a full party is refused here.
		if (constexpr std::size_t kPartyLimit = 6; wild.party.size() >= kPartyLimit) {
			return std::unexpected(Error{"425: the party is full"});
		}
		auto egg = sim::day_care::makeEgg(dayCare_, wild.field, wild.trainerId, wildWorld_->battle, eggData_);
		if (!egg) {
			return std::unexpected(Error{"425: " + egg.error().message});
		}
		constexpr std::uint8_t kEggTerrain = 0;
		egg->ball = sim::battle::kPokeBall;
		egg->eggPlace = sim::day_care::kDayCarePlace;
		wild.caught.push_back({egg->personality, sim::battle::kPokeBall, 0, kEggTerrain, 0, sim::day_care::kDayCarePlace});
		wild.party.push_back(*egg);
		dayCare_.egg = 0;
		eggSteps_ = 0;
		return {};
	}
	case script::DayCareAction::ReturnOrb:
		if (asked->index >= wild.party.size()) {
			return std::unexpected(Error{std::format("798: party slot {} is past the party", asked->index)});
		}
		return orbReturned(wild.party[asked->index]);
	case script::DayCareAction::Refuse:
		dayCare_.egg = 0;
		eggSteps_ = 0;
		return {};
	}
	return {};
}

std::vector<std::uint16_t> Game::dayCareTrainer(std::size_t slot) const {
	std::vector<std::uint16_t> out;
	if (slot >= dayCare_.slots.size() || !dayCare_.slots[slot]) {
		return out;
	}
	const sim::battle::Battler &b = dayCare_.slots[slot]->pokemon;
	const auto names = [&](std::span<const std::uint16_t> codes) {
		for (const std::uint16_t c : codes) {
			if (c == script::kNameEnd) {
				break;
			}
			out.push_back(c);
		}
	};
	// The saved entry's name (D + 0), else a trade's, else the player's.
	if (const formats::PartyMember *m = savedEntry(b)) {
		constexpr std::size_t kNameLetters = 8;
		std::array<std::uint16_t, kNameLetters> name{};
		for (std::size_t i = 0; i < name.size(); ++i) {
			name[i] = static_cast<std::uint16_t>(m->section(3)[2 * i] | m->section(3)[2 * i + 1] << 8);
		}
		names(name);
	} else if (const auto t = std::ranges::find(wild_.traded, b.personality, &sim::trade::Traded::personality);
			   t != wild_.traded.end()) {
		names(t->trainerName);
	} else {
		names(playerName_);
	}
	return out;
}

const formats::PartyMember *Game::savedEntry(const sim::battle::Battler &b) const {
	if (!startSave_) {
		return nullptr;
	}
	const std::uint16_t first = sim::evolution::firstSpecies(wild_.evolved, b);
	const auto same = [&](const formats::PartyMember &m) {
		return m.personality == b.personality && m.trainerId() == b.trainerId && m.species() == first;
	};
	for (const formats::DayCareSlot &s : startSave_->dayCare) {
		if (s.pokemon && same(*s.pokemon)) {
			return &*s.pokemon;
		}
	}
	for (const std::optional<formats::PartyMember> &m : startSave_->boxes) {
		if (m && same(*m)) {
			return &*m;
		}
	}
	const auto m = std::ranges::find_if(startSave_->party, same);
	return m == startSave_->party.end() ? nullptr : &*m;
}

}  // namespace pt::apps
