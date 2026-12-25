// A member's menu on the party screen, and SWITCH (docs/design/field-menus.md, A member's menu).

#include "apps/field_menu.h"

#include <algorithm>
#include <utility>

#include "apps/menu_draw.h"
#include "apps/pointing.h"

namespace pt::apps {

bool FieldMenus::stepMemberMenu(const Game &game, const input::Actions &pressed) {
	using input::Action;
	if (switch_) {
		++partyFrames_;
		if (switch_->frames) {
			const std::uint32_t frame = ++*switch_->frames;
			if (std::ranges::contains(kSlideSounds, frame)) {
				sounds_.push_back(kSlideSound);
			}
			if (frame == kSwitchEnds) {
				switched_ = {switch_->from, switch_->to};
				std::swap(members_[switch_->from], members_[switch_->to]);  // this frame's picture
			}
			if (frame == kSwitchDone) {
				switch_.reset();
			}
			return true;
		}
		const auto [back, pick] = stepPartyCursor(game.wild().party.size(), pressed);
		if (pick) {
			sounds_.push_back(kChoiceSound);
		}
		if (pick && *partyCursor_ != switch_->from) {
			switch_->to = *partyCursor_;
			switch_->frames = 0;
		} else if (back || pick) {
			partyCursor_ = switch_->from;
			switch_.reset();
		}
		return true;
	}
	if (!memberMenu_) {
		return false;
	}
	MemberMenu &m = *memberMenu_;
	++partyFrames_;
	const auto rows = static_cast<std::uint8_t>(m.rows.size());
	const std::uint8_t before = m.cursor;
	// The mouse: the menu's window at the picture's bottom right.
	const int width = rightWindowWidth(kContestMenuColumns), height = static_cast<int>(2 * rows + 2) * kTilePixels;
	const input::Actions keys = pointing::pickRow(
		m.cursor, pointing::rowAt(pointer_, pointing::kWidth - width, pointing::kHeight - height, width, rows), pressed, pointer_);
	if (input::has(keys, Action::Up)) {
		m.cursor = static_cast<std::uint8_t>((m.cursor + rows - 1) % rows);
	}
	if (input::has(keys, Action::Down)) {
		m.cursor = static_cast<std::uint8_t>((m.cursor + 1) % rows);
	}
	const bool confirm = input::has(keys, Action::Confirm), cancel = input::has(keys, Action::Cancel);
	if (m.cursor != before || cancel || confirm) {
		sounds_.push_back(kChoiceSound);
	}
	const MemberRow row = m.rows[m.cursor];
	if (cancel || (confirm && row.item == MemberItem::Cancel)) {
		memberMenu_.reset();
	} else if (confirm && row.item == MemberItem::Switch) {
		switch_ = PartySwitch{m.member, 0, std::nullopt};
		memberMenu_.reset();
	} else if (confirm) {
		picked_ = {row.use, m.member};
	}
	return true;
}

}  // namespace pt::apps
