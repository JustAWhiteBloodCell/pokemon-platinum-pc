// 477's team pick over the field (field-menus.md, The Tower's team pick): the party screen opened as the script asks,
// its member menu, CONFIRM's checks, and the picks handed back for the script.

#include "apps/field_menu.h"
#include "apps/pointing.h"

namespace pt::apps {

void FieldMenus::openTeam(const Game &game) {
	const auto &asked = game.scripts().teamPickScreen;
	if (!asked) {
		if (team_) {
			team_.reset();  // a state loaded without 477's screen closes it
			partyCursor_.reset();
		}
		return;
	}
	if (team_ || teamPick_) {
		return;
	}
	team_ = TeamOpen{*asked, {}, std::nullopt, std::nullopt};
	partyCursor_ = 0;
	partyFrames_ = 0;
}

bool FieldMenus::stepTeam(const Game &game, const input::Actions &pressed) {
	using input::Action;
	if (!team_ || !partyCursor_) {
		return false;
	}
	++partyFrames_;
	const auto &party = game.wild().party;
	const auto close = [&](std::optional<std::vector<std::uint8_t>> picks) {
		teamPick_.emplace(std::move(picks));
		team_.reset();
		partyCursor_.reset();
	};
	if (team_->refusal) {
		// The refusal stays until a key or a click.
		if (pressed.any() || pointer_.clicked) {
			team_->refusal.reset();
		}
		return true;
	}
	if (TeamMenu *menu = team_->menu ? &*team_->menu : nullptr) {
		// The mouse: the menu's window at the picture's bottom right, as the contest pick's.
		const auto rows = menu->items.size();
		const int width = rightWindowWidth(kContestMenuColumns), height = static_cast<int>(2 * rows + 2) * kTilePixels;
		const input::Actions keys = pointing::pickRow(
			menu->cursor, pointing::rowAt(pointer_, pointing::kWidth - width, pointing::kHeight - height, width, rows),
			pressed, pointer_);
		bool moved = false;
		const std::optional<TeamItem> item = stepTeamMenu(*menu, keys, moved);
		if (moved || item) {
			sounds_.push_back(kChoiceSound);
		}
		if (item == TeamItem::Enter || item == TeamItem::Remove) {
			changeTeam(team_->picks, menu->member, *item);
		}
		if (item) {
			team_->menu.reset();  // SUMMARY too: play has no summary screen (O190)
		}
		return true;
	}
	const std::size_t members = std::min<std::size_t>(party.size(), kPartyPanels.size());
	const auto confirmStop = static_cast<std::uint8_t>(members), cancelStop = static_cast<std::uint8_t>(members + 1);
	const auto stops = static_cast<std::uint8_t>(members + 2);
	std::uint8_t &cursor = *partyCursor_;
	const std::uint8_t before = cursor;
	const input::Actions keys = pointedParty(cursor, members, pressed, pointer_, true);
	if (input::has(keys, Action::Up) || input::has(keys, Action::Left)) {
		cursor = static_cast<std::uint8_t>((cursor + stops - 1) % stops);
	}
	if (input::has(keys, Action::Down) || input::has(keys, Action::Right)) {
		cursor = static_cast<std::uint8_t>((cursor + 1) % stops);
	}
	if (cursor != before) {
		sounds_.push_back(kChoiceSound);
	}
	const bool confirm = input::has(keys, Action::Confirm);
	if (input::has(keys, Action::Cancel) || (confirm && cursor == cancelStop)) {
		sounds_.push_back(kChoiceSound);
		close(std::nullopt);
	} else if (confirm && cursor == confirmStop) {
		team_->refusal = refuseTeam(party, team_->picks, team_->ask.size);
		sounds_.push_back(team_->refusal ? kBuzzerSound : kTeamPickSound);
		if (!team_->refusal) {
			close(team_->picks);
		}
	} else if (confirm && cursor < members) {
		const bool picked = std::ranges::find(team_->picks, cursor) != team_->picks.end();
		team_->menu = TeamMenu{cursor, teamItems(teamPickable(party[cursor], team_->ask, game.frontierBanned()), picked), 0};
		sounds_.push_back(kTeamPickSound);
	}
	return true;
}

}  // namespace pt::apps
