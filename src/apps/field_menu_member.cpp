// A member's menu on the party screen, and SWITCH (docs/design/field-menus.md, A member's menu).

#include "apps/field_menu.h"

#include <algorithm>
#include <utility>

#include "apps/menu_draw.h"
#include "apps/pointing.h"
#include "sim/mailbox.h"

namespace pt::apps {

namespace {

// "The <item> can't be held.": bank 7's, its buffer 0 the item.
constexpr std::uint16_t kNotHeldEntry = 46;

}  // namespace

void FieldMenus::startMemberTake(const Game &game, std::uint8_t member) {
	const std::uint16_t item = game.wild().party.at(member).item;
	const auto room = item == 0 ? sim::bag::Result<bool>(true) : sim::bag::room(game.wild().bag, game.itemPockets(), item, 1);
	const Taking answer = item == 0 ? Taking::NothingHeld : room && *room ? Taking::Taken : Taking::NoRoom;
	take_ = startTake(memberArt_, member, answer, members_.at(member) ? members_[member]->name : std::vector<std::uint16_t>{},
					  item < pocketArt_.names.size() ? characters(pocketArt_.names[item]) : std::vector<std::uint16_t>{},
					  letterFrames_);
	if (answer == Taking::Taken) {
		memberAsks_.taken = member;
	}
}

void FieldMenus::giveFromMember(const Game &game, std::uint16_t item) {
	if (!readGiveParts() || item >= itemMenuArt_->records.size()) {
		return;  // the bag stays, as for a choice not done
	}
	const formats::item::Item &record = itemMenuArt_->records[item];
	if ((record.flags & kItemNoGive) != 0) {
		if (auto message = messageOf({kBagBank, kNotHeldEntry})) {
			bagMessage_ = BagMessage{std::move(*message), characters(pocketArt_.names.at(item)), true, std::nullopt, true};
		}
		return;
	}
	const bool mail = sim::mailbox::kindOf(item).has_value();
	if (mail && game.wild().party.at(*bagFor_).item == 0) {
		mail_.paper = item;
		writeLetter(game, *bagFor_, item);  // straight from the bag; stepLetter goes on
		return;
	}
	const std::uint8_t member = *std::exchange(bagFor_, std::nullopt);
	pocketMemory_ = pockets_->at;
	pockets_.reset();
	give_ = Give{};
	give_->item = item;
	give_->fromMember = true;
	give_->mail = mail;
	const std::uint16_t held = game.wild().party.at(member).item;
	const auto &shown = members_.at(member);
	if (pickForGive(*give_, *giveArt_, *itemMenuArt_, member, held, shown && shown->held == HeldMark::Mail,
					shown ? shown->name : std::vector<std::uint16_t>{}, letterFrames_)) {
		given_ = {member, item};
	}
	give_->sounds.clear();  // the bag's A played its own
}

bool FieldMenus::stepMemberMenu(const Game &game, const input::Actions &pressed) {
	using input::Action;
	if (mail_.take) {
		++partyFrames_;
		stepTakeLetter(game, pressed);
		return true;
	}
	if (take_) {
		++partyFrames_;
		if (stepTake(*take_, pointing::goesOn(pressed, pointer_), letterFrames_)) {
			take_.reset();
		}
		return true;
	}
	if (switch_) {
		++partyFrames_;
		if (switch_->frames) {
			const std::uint32_t frame = ++*switch_->frames;
			if (std::ranges::contains(kSlideSounds, frame)) {
				sounds_.push_back(kSlideSound);
			}
			if (frame == kSwitchEnds) {
				memberAsks_.switched = {switch_->from, switch_->to};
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
	} else if (confirm && row.item == MemberItem::Item) {
		memberMenu_ = itemMenuOf(m.member);
	} else if (confirm && row.item == MemberItem::Mail) {
		memberMenu_ = mailMenuOf(m.member);
	} else if (confirm && m.kind == MemberMenuKind::Mail) {
		mailOfMember(game, m.member, row.item);
	} else if (confirm && row.item == MemberItem::Take) {
		const std::uint8_t member = m.member;
		memberMenu_.reset();
		startMemberTake(game, member);
	} else if (confirm && row.item == MemberItem::Give) {
		bagFor_ = m.member;
		memberMenu_.reset();
		pockets_ = openPocketScreen(pocketMemory_, bag_);
	} else if (confirm) {
		picked_ = {row.use, m.member};
	}
	return true;
}

}  // namespace pt::apps
