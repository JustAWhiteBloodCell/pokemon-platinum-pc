#include "apps/ball_capsules_screen.h"

#include <algorithm>
#include <span>

#include "apps/party_give.h"
#include "apps/play.h"
#include "apps/pointing.h"

namespace pt::apps {

namespace {

using input::Action;
namespace rules = sim::capsules;

constexpr std::uint16_t kMoveSound = 0x5DC, kBackSound = 0x5DD, kConfirmSound = 0x5E2, kAnswerSound = 0x5E4;
constexpr std::uint16_t kPickSound = 0x5EB, kLetGoSound = 0x5EA, kRefusedSound = 0x5F2, kSealPageSound = 0x6C5;
constexpr std::uint16_t kAppearSound = 0x6C6;
constexpr std::uint16_t kFadeFrames = 12, kBlackFrames = 4, kStepFrames = 2, kSteps = 6;
constexpr unsigned kFull = 16;
constexpr int kPenStep = 2, kPenRight = 255, kPenBottom = 191;
constexpr std::uint8_t kPressedFrames = 6;
constexpr std::uint32_t kFinishedStays = 6;  // CONFIRM's message, once the grid is back
constexpr std::size_t kMembers = 6;
// The preview, in frames from its button (docs/design/ball-capsules.md, Times).
constexpr std::uint32_t kAppears = 53, kGrowFrames = 16, kLeaves = 228, kPreviewEnds = 260;
constexpr int kWhole = 256;

bool anyKey(const CapsuleInput &in) {
	return (in.pointer.clicked && in.pointer.at) ||
		   std::ranges::any_of(std::array{Action::Confirm, Action::Cancel, Action::Up, Action::Down, Action::Left, Action::Right,
										  Action::Menu, Action::Item},
							   [&](Action a) { return input::has(in.pressed, a); });
}

std::uint8_t levelAfter(std::uint32_t frames) {
	return static_cast<std::uint8_t>(std::min<std::uint32_t>(frames / kStepFrames + 1, kSteps) * kFull / kSteps);
}

}  // namespace

void CapsuleScreen::open() {
	state_.emplace();
	state_->to = Stage::Grid;
	state_->fade = kFadeFrames;  // the field's black is on already
	asks_.push_back({OpenCapsules{}});
}

void CapsuleScreen::enter(Stage stage) {
	state_->stage = stage;
	state_->frames = 0;
}

// To another screen, through black.
void CapsuleScreen::go(Stage stage) {
	state_->to = stage;
	state_->fade = 0;
}

std::uint8_t CapsuleScreen::black() const {
	const State &s = *state_;
	if (s.to) {
		return s.fade < kFadeFrames ? levelAfter(s.fade) : std::uint8_t{kFull};
	}
	if (s.stage == Stage::Ended) {
		return kFull;
	}
	return s.fade > 0 ? static_cast<std::uint8_t>(kFull - levelAfter(kFadeFrames - s.fade)) : std::uint8_t{0};
}

void CapsuleScreen::sortNow() {
	if (state_->unsorted) {
		asks_.push_back({SortCapsule{*std::exchange(state_->unsorted, std::nullopt)}});
	}
}

void CapsuleScreen::step(const Game &game, const CapsuleInput &in) {
	if (!state_) {
		return;
	}
	State &s = *state_;
	++s.frames;
	if (s.to) {
		if (++s.fade >= kFadeFrames + kBlackFrames) {
			enter(*std::exchange(s.to, std::nullopt));
			s.fade = kFadeFrames;  // now the frames left of the way in
		}
		return;
	}
	if (s.fade > 0) {
		--s.fade;
		return;
	}
	switch (s.stage) {
	case Stage::Grid:
	case Stage::Shift:
		return stepGrid(game, in);
	case Stage::Menu:
		return stepMenu(game, in);
	case Stage::Says:
		if (s.says == CapsuleEntry::Finished ? s.frames >= kFinishedStays : anyKey(in)) {
			enter(Stage::Grid);
		}
		return;
	case Stage::Party:
		return stepParty(game, in);
	case Stage::PartyAsk:
		return stepPartyAsk(in);
	case Stage::PartySet:
		++s.partyFrames;
		if (anyKey(in)) {
			in.sounds.push_back(kMoveSound);
			asks_.push_back({SetCapsule{s.cursor, s.member}});
			go(Stage::Grid);
		}
		return;
	case Stage::Edit:
		return stepEdit(in);
	case Stage::QuitIt:
		return stepQuit(in);
	case Stage::Preview:
		return stepPreview(in);
	case Stage::Ended:
		return;
	}
}

void CapsuleScreen::stepGrid(const Game &game, const CapsuleInput &in) {
	State &s = *state_;
	constexpr std::size_t kCount = formats::kBallCapsules;
	const std::size_t before = s.cursor;
	bool confirm = input::has(in.pressed, Action::Confirm);
	const auto pixel = pointing::pixel(in.pointer);
	if (const auto under = pixel ? capsuleAt(*pixel) : std::nullopt; under && (in.pointer.moved || in.pointer.clicked)) {
		s.cursor = *under;
		confirm = confirm || in.pointer.clicked;
	} else if (input::has(in.pressed, Action::Right)) {
		s.cursor = (s.cursor + 1) % kCount;
	} else if (input::has(in.pressed, Action::Left)) {
		s.cursor = (s.cursor + kCount - 1) % kCount;
	} else if (input::has(in.pressed, Action::Down) && s.cursor + kCapsuleColumns < kCount) {
		s.cursor += kCapsuleColumns;
	} else if (input::has(in.pressed, Action::Up) && s.cursor >= kCapsuleColumns) {
		s.cursor -= kCapsuleColumns;
	}
	if (s.cursor != before) {
		in.sounds.push_back(kMoveSound);
		sortNow();
	}
	const bool shifting = s.stage == Stage::Shift;
	if (input::has(in.pressed, Action::Cancel)) {
		in.sounds.push_back(kBackSound);
		if (shifting) {
			s.cursor = s.first;
			enter(Stage::Grid);
		} else {
			sortNow();
			go(Stage::Ended);
		}
	} else if (confirm && shifting) {
		in.sounds.push_back(kMoveSound);
		asks_.push_back({ShiftCapsules{s.first, s.cursor}});
		s.says = CapsuleEntry::Shifted;
		enter(Stage::Says);
	} else if (confirm) {
		in.sounds.push_back(kMoveSound);
		const auto &capsules = game.goodsHeld().capsules;
		const bool sealed = !rules::bare(rules::designOf(capsules, s.cursor));
		const bool taken = rules::holderOf(game.scripts().heldCapsules, game.wild().party, s.cursor).has_value();
		s.rows = {CapsuleEntry::Edit, CapsuleEntry::Shift, CapsuleEntry::Quit};
		if (sealed) {
			s.rows.insert(s.rows.begin(), taken ? CapsuleEntry::Remove : CapsuleEntry::Set);
		}
		s.row = 0;
		enter(Stage::Menu);
	}
}

void CapsuleScreen::stepMenu(const Game &game, const CapsuleInput &in) {
	State &s = *state_;
	const std::size_t before = s.row;
	const auto [x, y] = capsuleMenuAt(s.rows.size());
	const input::Actions keys = pointing::pickRow(s.row, pointing::rowAt(in.pointer, x, y, kCapsuleMenuWidth, s.rows.size()),
												  in.pressed, in.pointer);
	if (input::has(keys, Action::Down) && s.row + 1 < s.rows.size()) {
		++s.row;
	} else if (input::has(keys, Action::Up) && s.row > 0) {
		--s.row;
	}
	const bool confirm = input::has(keys, Action::Confirm), back = input::has(keys, Action::Cancel);
	if (s.row != before || confirm || back) {
		in.sounds.push_back(kMoveSound);
	}
	if (back) {
		enter(Stage::Grid);
		return;
	}
	if (!confirm) {
		return;
	}
	switch (s.rows[s.row]) {
	case CapsuleEntry::Edit:
		startEdit(game);
		go(Stage::Edit);
		return;
	case CapsuleEntry::Set:
		sortNow();
		s.member = 0;
		s.partyFrames = 0;
		s.again = false;
		go(Stage::Party);
		return;
	case CapsuleEntry::Remove:
		asks_.push_back({RemoveCapsule{s.cursor}});
		s.says = CapsuleEntry::Removed;
		enter(Stage::Says);
		return;
	case CapsuleEntry::Shift:
		s.first = s.cursor;
		enter(Stage::Shift);
		return;
	default:
		enter(Stage::Grid);
	}
}

void CapsuleScreen::stepParty(const Game &game, const CapsuleInput &in) {
	State &s = *state_;
	const auto &party = game.wild().party;
	++s.partyFrames;
	const std::size_t members = std::min(party.size(), kMembers);
	const auto stops = static_cast<std::uint8_t>(members + 1);
	const std::uint8_t before = s.member;
	const input::Actions keys = pointedParty(s.member, members, in.pressed, in.pointer);
	if (input::has(keys, Action::Up) || input::has(keys, Action::Left)) {
		s.member = static_cast<std::uint8_t>((s.member + stops - 1) % stops);
	} else if (input::has(keys, Action::Down) || input::has(keys, Action::Right)) {
		s.member = static_cast<std::uint8_t>((s.member + 1) % stops);
	}
	const bool confirm = input::has(keys, Action::Confirm);
	const bool back = input::has(keys, Action::Cancel) || (confirm && s.member == members);
	const bool egg = confirm && !back && party[s.member].egg;
	if (egg) {
		in.sounds.push_back(kBuzzerSound);
	} else if (s.member != before || confirm || back) {
		in.sounds.push_back(kMoveSound);
	}
	if (back) {
		go(Stage::Grid);
	} else if (confirm && !egg) {
		s.row = 0;
		enter(Stage::PartyAsk);
	}
}

void CapsuleScreen::stepPartyAsk(const CapsuleInput &in) {
	State &s = *state_;
	++s.partyFrames;
	constexpr int kMenuLeft = 144, kMenuTop = 144, kMenuWidth = 112;
	const std::size_t before = s.row;
	const auto under = pointing::rowAt(in.pointer, kMenuLeft, kMenuTop, kMenuWidth, 2);
	const input::Actions keys = pointing::pickRow(s.row, under, in.pressed, in.pointer);
	if (input::has(keys, Action::Down)) {
		s.row = 1;
	} else if (input::has(keys, Action::Up)) {
		s.row = 0;
	}
	const bool confirm = input::has(keys, Action::Confirm);
	const bool back = input::has(keys, Action::Cancel) || (confirm && s.row == 1);
	if (s.row != before || confirm || back) {
		in.sounds.push_back(kMoveSound);
	}
	if (back) {
		s.again = true;
		enter(Stage::Party);
	} else if (confirm) {
		enter(Stage::PartySet);
	}
}

void CapsuleScreen::startEdit(const Game &game) {
	State &s = *state_;
	const auto &goods = game.goodsHeld();
	sortNow();
	s.edit = s.opened = rules::edit(goods.capsules, s.cursor);
	s.counts = s.countsBefore = goods.seals;
	s.kinds.clear();
	for (std::size_t id = 1; id <= s.counts.size(); ++id) {
		if (sim::mart::sealsHeld(goods, static_cast<std::uint16_t>(id)) > 0) {
			s.kinds.push_back(static_cast<std::uint8_t>(id));
		}
	}
	s.page = 0;
	s.held.reset();
	s.refused.reset();
	s.pressed.reset();
	s.penShown = false;
}

// What the pen is over: a button, a seal in the list, or a seal on the capsule.
void CapsuleScreen::grab(const CapsuleInput &in, bool byMouse) {
	State &s = *state_;
	s.refused.reset();
	if (const auto button = capsuleButtonAt(s.pen)) {
		press(*button, in);
		return;
	}
	if (const auto cell = sealCellAt(s.pen)) {
		const std::size_t n = s.page * kSealCells + *cell;
		const std::uint8_t seal = n < s.kinds.size() ? s.kinds[n] : std::uint8_t{0};
		const auto before = s.edit;
		const rules::Taken taken = rules::takeNew(s.edit, s.counts, seal, s.pen);
		if (taken == rules::Taken::Yes) {
			s.held = s.edit.front[0];
			s.byMouse = byMouse;
			in.sounds.push_back(kPickSound);
		} else if (taken == rules::Taken::NoRoom || seal != 0) {  // an empty cell is silent while there is room
			s.edit = before;
			s.refused = taken == rules::Taken::NoRoom ? CapsuleEntry::NoRoom : CapsuleEntry::NoneLeft;
			in.sounds.push_back(kRefusedSound);
		}
		return;
	}
	if (const auto placed = rules::takePlaced(s.edit, s.pen)) {
		s.held = placed;
		s.byMouse = byMouse;
		in.sounds.push_back(kPickSound);
	}
}

void CapsuleScreen::drop(const CapsuleInput &in) {
	State &s = *state_;
	(void)rules::letGo(s.edit, s.counts, *s.held);
	s.held.reset();
	in.sounds.push_back(kLetGoSound);
}

void CapsuleScreen::press(CapsuleButton button, const CapsuleInput &in) {
	State &s = *state_;
	s.pressed = button;
	s.pressedFrames = kPressedFrames;
	const std::size_t pages = std::max<std::size_t>((s.kinds.size() + kSealCells - 1) / kSealCells, 1);
	switch (button) {
	case CapsuleButton::Back:
		in.sounds.push_back(kSealPageSound);
		s.page = (s.page + pages - 1) % pages;
		return;
	case CapsuleButton::On:
		in.sounds.push_back(kSealPageSound);
		s.page = (s.page + 1) % pages;
		return;
	case CapsuleButton::Preview:
		in.sounds.push_back(kBackSound);
		enter(Stage::Preview);
		return;
	case CapsuleButton::Confirm:
		in.sounds.push_back(kConfirmSound);
		finish();
		return;
	case CapsuleButton::Cancel:
		in.sounds.push_back(kBackSound);
		if (s.edit == s.opened) {
			go(Stage::Grid);
		} else {
			s.row = 1;
			enter(Stage::QuitIt);
		}
		return;
	case CapsuleButton::Count:
		return;
	}
}

// CONFIRM, and the quit that puts the capsule back: both write it and score.
void CapsuleScreen::finish() {
	State &s = *state_;
	asks_.push_back({ConfirmCapsule{s.edit, s.counts}});
	if (s.edit != s.opened) {
		s.unsorted = s.edit;
	}
	s.says = CapsuleEntry::Finished;
	go(Stage::Says);
}

void CapsuleScreen::stepEdit(const CapsuleInput &in) {
	State &s = *state_;
	if (s.pressedFrames > 0 && --s.pressedFrames == 0) {
		s.pressed.reset();
	}
	const auto pixel = pointing::pixel(in.pointer);
	const auto direction = [&](Action less, Action more) {
		return (input::has(in.held, more) ? kPenStep : 0) - (input::has(in.held, less) ? kPenStep : 0);
	};
	const std::array<int, 2> by{direction(Action::Left, Action::Right), direction(Action::Up, Action::Down)};
	if (by != std::array{0, 0} && !(s.held && s.byMouse)) {
		s.pen = {std::clamp(s.pen[0] + by[0], 0, kPenRight), std::clamp(s.pen[1] + by[1], 0, kPenBottom)};
		s.penShown = true;
	} else if (pixel && (in.pointer.moved || in.pointer.clicked || in.pointer.held)) {
		s.pen = *pixel;
		s.penShown = false;
	}
	if (s.held) {
		rules::move(s.edit, *s.held, s.pen);
		const bool letGo = s.byMouse ? !in.pointer.held
									 : input::has(in.pressed, Action::Confirm) || input::has(in.pressed, Action::Cancel) ||
										   (in.pointer.clicked && pixel);
		if (letGo) {
			drop(in);
		}
		return;
	}
	if (in.pointer.clicked && pixel) {
		grab(in, true);
	} else if (input::has(in.pressed, Action::Confirm)) {
		if (s.penShown) {
			grab(in, false);
		}
		s.penShown = true;
	} else if (input::has(in.pressed, Action::Cancel)) {
		press(CapsuleButton::Cancel, in);
	} else if (input::has(in.pressed, Action::L)) {
		press(CapsuleButton::Back, in);
	} else if (input::has(in.pressed, Action::R)) {
		press(CapsuleButton::On, in);
	} else if (input::has(in.pressed, Action::Start)) {
		press(CapsuleButton::Confirm, in);
	} else if (input::has(in.pressed, Action::Select)) {
		press(CapsuleButton::Preview, in);
	}
}

void CapsuleScreen::stepQuit(const CapsuleInput &in) {
	State &s = *state_;
	constexpr int kYesNoWidth = 64;
	const input::Actions keys =
		pointing::pickRow(s.row, pointing::rowAt(in.pointer, kYesNoAt[0], kYesNoAt[1], kYesNoWidth, 2), in.pressed, in.pointer);
	if (input::has(keys, Action::Up) || input::has(keys, Action::Down)) {
		s.row = input::has(keys, Action::Down) ? 1 : 0;
		in.sounds.push_back(kMoveSound);
	} else if (input::has(keys, Action::Cancel) || (input::has(keys, Action::Confirm) && s.row == 1)) {
		in.sounds.push_back(kAnswerSound);
		enter(Stage::Edit);
	} else if (input::has(keys, Action::Confirm)) {
		in.sounds.push_back(kAnswerSound);
		s.counts = s.countsBefore;
		s.edit = s.opened;
		finish();
	}
}

void CapsuleScreen::stepPreview(const CapsuleInput &in) {
	State &s = *state_;
	if (s.frames == kAppears) {
		in.sounds.push_back(kAppearSound);
	}
	if (s.frames >= kPreviewEnds) {
		enter(Stage::Edit);
	}
}

int CapsuleScreen::previewSize() const {
	const std::uint32_t frames = state_->frames;
	if (frames < kAppears) {
		return 0;
	}
	if (frames < kLeaves) {
		return static_cast<int>(std::min((frames - kAppears) * kWhole / kGrowFrames, std::uint32_t{kWhole}));
	}
	const std::uint32_t gone = (frames - kLeaves) * kWhole / kGrowFrames;
	return gone >= kWhole ? 0 : kWhole - static_cast<int>(gone);
}

CapsuleGrid CapsuleScreen::grid(const Game &game) const {
	const State &s = *state_;
	CapsuleGrid out;
	for (std::size_t n = 0; n < out.sealed.size(); ++n) {
		out.sealed[n] = !rules::bare(rules::designOf(game.goodsHeld().capsules, n));
	}
	out.cursor = s.cursor;
	switch (s.stage) {
	case Stage::Menu:
		out.says = CapsuleEntry::What;
		out.rows = s.rows;
		out.row = s.row;
		break;
	case Stage::Shift:
		out.says = CapsuleEntry::ShiftWith;
		out.shifting = s.first;
		break;
	case Stage::Says:
		out.says = s.says;
		break;
	default:
		out.says = CapsuleEntry::Which;
	}
	return out;
}

CapsuleEditor CapsuleScreen::editor() const {
	const State &s = *state_;
	CapsuleEditor out;
	out.edit = &s.edit;
	for (std::size_t n = 0; n < kSealCells; ++n) {
		if (const std::size_t at = s.page * kSealCells + n; at < s.kinds.size()) {
			out.cells[n] = s.kinds[at];
			out.counts[n] = s.counts[s.kinds[at] - 1u];
		}
	}
	out.pressed = s.pressed;
	out.pen = s.penShown ? std::optional(s.pen) : std::nullopt;
	out.says = s.refused;
	out.name = s.held ? s.edit.design[*s.held * formats::kSealBytes] : std::uint8_t{0};
	out.asks = s.stage == Stage::QuitIt ? std::optional(static_cast<std::uint8_t>(s.row)) : std::nullopt;
	out.frames = s.frames;
	return out;
}

}  // namespace pt::apps
