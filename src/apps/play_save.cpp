#include <algorithm>
#include <format>

#include "apps/play.h"

namespace pt::apps {
namespace {

rom::Result<std::vector<std::uint8_t>> fail(std::string message) {
	return std::unexpected(rom::Error{std::move(message)});
}

void put16(std::uint8_t *at, std::uint16_t v) {
	at[0] = static_cast<std::uint8_t>(v);
	at[1] = static_cast<std::uint8_t>(v >> 8);
}

// The battler's values that play changes, into its saved entry (saves.md, Party entry).
void update(formats::PartyMember &m, const sim::battle::Battler &b) {
	m.battle[4] = b.level;
	put16(&m.battle[6], b.hp);
	put16(&m.battle[8], b.maxHp);
	const std::array<std::uint16_t, 5> stats{b.attack, b.defence, b.speed, b.spAttack, b.spDefence};
	for (std::size_t i = 0; i < stats.size(); ++i) {
		put16(&m.battle[0x0A + 2 * i], stats[i]);
	}
	auto &a = m.section(0);
	put16(&a[8], static_cast<std::uint16_t>(b.experience));
	put16(&a[10], static_cast<std::uint16_t>(b.experience >> 16));
	std::ranges::copy(b.effort, a.begin() + 0x10);
	auto &moves = m.section(1);
	for (std::size_t i = 0; i < 4; ++i) {
		put16(&moves[2 * i], b.moves[i]);
		moves[8 + i] = b.pp[i];
	}
}

}  // namespace

rom::Result<std::vector<std::uint8_t>> Game::saveBytes() const {
	if (!startSave_ || saveFile_.empty()) {
		return fail("saving needs the battery save play started from (--save): a new game has none");
	}
	if (wild_.battle) {
		return fail("a battle is on: it cannot be saved");
	}
	if (!wild_.boxed.empty()) {
		return fail("a Pokémon caught into a box: building its entry is not played (O44)");
	}
	formats::Save s = *startSave_;
	s.zone = state_.zone;
	if (state_.x < 0 || state_.z < 0 || state_.x > 0xFFFF || state_.z > 0xFFFF) {
		return fail(std::format("the player's tile ({}, {}) cannot be saved", state_.x, state_.z));
	}
	s.x = static_cast<std::uint16_t>(state_.x);
	s.y = static_cast<std::uint16_t>(state_.z);
	s.facing = static_cast<std::uint32_t>(state_.facing);
	std::ranges::copy(scripts_.saved, s.variables.begin());
	std::ranges::copy(scripts_.flags, s.flags.begin());
	s.money = wild_.money;
	s.badges = wild_.badges;
	s.respawn = wild_.respawn;
	s.pockets = wild_.bag;
	s.currentBox = wild_.currentBox;
	// Each battler is the saved entry with the same personality and trainer id, taken once.
	std::vector<bool> used(startSave_->party.size());
	s.party.clear();
	for (const sim::battle::Battler &b : wild_.party) {
		std::optional<std::size_t> found;
		for (std::size_t i = 0; i < used.size() && !found; ++i) {
			const formats::PartyMember &m = startSave_->party[i];
			if (!used[i] && m.personality == b.personality && m.trainerId() == b.trainerId && m.species() == b.species) {
				found = i;
			}
		}
		if (!found) {
			return fail(std::format("species {} is not in the save: building a caught Pokémon's entry is not played (O44)",
			                        b.species));
		}
		used[*found] = true;
		formats::PartyMember m = startSave_->party[*found];
		update(m, b);
		s.party.push_back(m);
	}
	return formats::writeSave(saveFile_, s);
}

}  // namespace pt::apps
