#include "apps/party_machine.h"

#include <algorithm>
#include <string>
#include <utility>

#include "apps/menu_draw.h"
#include "apps/party_give.h"
#include "apps/party_screen_contest.h"
#include "apps/play_message.h"
#include "apps/pocket_screen.h"

namespace pt::apps {

namespace {

// The labels' place from the panel's, in tiles, and the names' colours (as the contest's labels).
constexpr std::int64_t kLabelColumn = 6, kLabelRow = 4, kTile = 8;
constexpr std::size_t kInk = 15, kShadow = 14;

const formats::Message &answerOf(const MachineArt &art, std::uint16_t entry) {
	switch (entry) {
	case kLearnedEntry:
		return art.learned;
	case kKnownEntry:
		return art.known;
	case kNotLearnedEntry:
		return art.notLearned;
	default:
		return art.notCompatible;
	}
}

const formats::Message &messageOf(const MachineArt &art, const Teach &teach) {
	switch (teach.stage) {
	case TeachStage::Booted:
		return teach.hidden ? art.hm : art.tm;
	case TeachStage::Contained:
	case TeachStage::Asking:
	case TeachStage::Choosing:
		return art.contained;
	case TeachStage::Forget:
		return art.forget;
	case TeachStage::Stop:
		return art.stop;
	case TeachStage::Picking:
		return teach.hmKept ? art.hmKept : art.which;
	case TeachStage::Forgot:
		return art.forgot;
	case TeachStage::Answer:
		return answerOf(art, teach.answer);
	}
	return art.contained;
}

MessageBuffers buffersOf(const Teach &teach) {
	MessageBuffers out;
	if (teach.stage <= TeachStage::Choosing) {
		out[0] = teach.moveName;
		return out;
	}
	out[0] = teach.name;
	out[1] = teach.stage == TeachStage::Forgot ? teach.knownNames[teach.slot] : teach.moveName;
	return out;
}

void startPage(Teach &teach, const MachineArt &art, TeachStage stage, std::uint16_t page, std::uint8_t each) {
	teach.stage = stage;
	startBagPrinting(teach.print, lineBreaksOf(messageOf(art, teach), page, buffersOf(teach)), each, page > 0);
	teach.print.box.page = page;
}

bool done(const Teach &teach, std::uint8_t each) { return teach.print.box.printed() && teach.print.after >= each; }

bool aOrB(const input::Actions &pressed) {
	return input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Cancel);
}

// A message's pages: a printed page waits for A or B; returns whether its last page is done.
bool stepPages(Teach &teach, const MachineArt &art, const input::Actions &pressed, std::uint8_t each) {
	const std::uint16_t page = teach.print.box.page;
	const bool last = page + 1 >= pagesOf(messageOf(art, teach));
	if (!last && teach.print.box.printed()) {
		if (aOrB(pressed)) {
			teach.sounds.push_back(kPageSound);
			startPage(teach, art, teach.stage, static_cast<std::uint16_t>(page + 1), each);
		}
		return false;
	}
	(void)bagPrintingFrame(teach.print, each);
	return last && done(teach, each);
}

// YES/NO: Up and Down move the cursor, not round; A or B answers, B as NO.
std::optional<bool> stepYesNo(Teach &teach, const input::Actions &pressed) {
	using input::Action;
	constexpr std::uint8_t kYes = 0, kNo = 1;
	if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
		const std::uint8_t before = teach.cursor;
		teach.cursor = input::has(pressed, Action::Up) ? kYes : kNo;
		if (teach.cursor != before) {
			teach.sounds.push_back(kPocketChoiceSound);
		}
		return std::nullopt;
	}
	if (!aOrB(pressed)) {
		return std::nullopt;
	}
	teach.sounds.push_back(kPocketChoiceSound);
	return input::has(pressed, Action::Confirm) && teach.cursor == kYes;
}

// A question's pages, then YES/NO kGiveYesNoAfter frames after its last.
std::optional<bool> stepQuestion(Teach &teach, const MachineArt &art, const input::Actions &pressed, std::uint8_t each) {
	if (teach.asking) {
		return stepYesNo(teach, pressed);
	}
	if (stepPages(teach, art, pressed, each) && teach.print.after >= each + kGiveYesNoAfter) {
		teach.asking = true;
		teach.cursor = 0;
	}
	return std::nullopt;
}

void ask(Teach &teach, const MachineArt &art, TeachStage stage, std::uint8_t each) {
	teach.asking = false;
	startPage(teach, art, stage, 0, each);
}

void answer(Teach &teach, const MachineArt &art, std::uint16_t entry, std::uint8_t each) {
	teach.answer = entry;
	startPage(teach, art, TeachStage::Answer, 0, each);
}

// The move list (bag-tm-forget, The move list).
void stepPicking(Teach &teach, const MachineArt &art, const input::Actions &pressed, std::uint8_t each) {
	using input::Action;
	(void)bagPrintingFrame(teach.print, each);
	if (teach.hmKept) {
		if (aOrB(pressed)) {
			teach.hmKept = false;
			startPage(teach, art, TeachStage::Picking, 0, each);
			teach.print.box.letters = static_cast<std::uint16_t>(teach.print.box.breaks.size());
		}
		return;
	}
	const std::uint8_t before = teach.row;
	if (input::has(pressed, Action::Up) && teach.row > 0) {
		--teach.row;
	} else if (input::has(pressed, Action::Down) && std::size_t{teach.row} + 1 < kForgetRows) {
		++teach.row;
	}
	if (teach.row != before) {
		teach.sounds.push_back(kForgetCursorSound);
		return;
	}
	if (input::has(pressed, Action::Cancel) || (input::has(pressed, Action::Confirm) && teach.row == kNewMoveRow)) {
		teach.sounds.push_back(kForgetPickSound);
		ask(teach, art, TeachStage::Stop, each);
	} else if (input::has(pressed, Action::Confirm)) {
		teach.sounds.push_back(kForgetPickSound);
		if (teach.knownHidden[teach.row]) {
			teach.hmKept = true;
			startPage(teach, art, TeachStage::Picking, 0, each);
		} else {
			teach.slot = teach.row;
			startPage(teach, art, TeachStage::Forgot, 0, each);
		}
	}
}

}  // namespace

rom::Result<MachineArt> readMachineArt(const fs::Tree &tree, std::size_t glyphs) {
	const auto bank = [&](std::uint16_t n, std::uint16_t last) -> rom::Result<std::vector<formats::Message>> {
		auto bytes = tree.member(kBankArchive, n);
		auto read = bytes ? formats::readBank(*bytes, glyphs) : std::unexpected(rom::Error{bytes.error().message});
		if (read && read->size() <= last) {
			return std::unexpected(rom::Error{"TMs: bank " + std::to_string(n) + " has too few entries"});
		}
		return read;
	};
	auto bag = bank(kBagBank, kContainedEntry);
	auto party = bag ? bank(kPartyBank, kAbleLabelEntry + 2) : std::unexpected(bag.error());
	auto summary = party ? bank(kSummaryBank, kHmKeptEntry) : std::unexpected(party.error());
	if (!summary) {
		return std::unexpected(summary.error());
	}
	MachineArt out;
	out.tm = (*bag)[kTmBootedEntry];
	out.hm = (*bag)[kHmBootedEntry];
	out.contained = (*bag)[kContainedEntry];
	out.prompt = characters((*party)[kTeachPromptEntry]);
	for (std::size_t n = 0; n < out.labels.size(); ++n) {
		out.labels[n] = characters((*party)[kAbleLabelEntry + n]);
	}
	out.learned = (*party)[kLearnedEntry];
	out.notCompatible = (*party)[kNotCompatibleEntry];
	out.known = (*party)[kKnownEntry];
	out.forget = (*party)[kForgetEntry];
	out.stop = (*party)[kStopEntry];
	out.notLearned = (*party)[kNotLearnedEntry];
	out.which = (*party)[kWhichEntry];
	out.forgot = (*party)[kForgotEntry];
	out.hmKept = (*summary)[kHmKeptEntry];
	return out;
}

Teach openTeach(const MachineArt &art, std::uint16_t item, std::uint16_t move, bool hidden,
				std::vector<std::uint16_t> moveName, std::uint8_t each) {
	Teach teach;
	teach.item = item;
	teach.move = move;
	teach.hidden = hidden;
	teach.moveName = std::move(moveName);
	startPage(teach, art, TeachStage::Booted, 0, each);
	return teach;
}

std::optional<TeachEnd> stepTeach(Teach &teach, const MachineArt &art, const input::Actions &pressed,
								  std::uint8_t each) {
	teach.sounds.clear();
	switch (teach.stage) {
	case TeachStage::Booted:
		if (stepPages(teach, art, pressed, each) && aOrB(pressed)) {
			teach.sounds.push_back(kPocketChoiceSound);
			startPage(teach, art, TeachStage::Contained, 0, each);
		}
		return std::nullopt;
	case TeachStage::Contained:
		if (stepPages(teach, art, pressed, each) && teach.print.after >= each + kGiveYesNoAfter) {
			teach.stage = TeachStage::Asking;
			teach.cursor = 0;
		}
		return std::nullopt;
	case TeachStage::Asking:
		if (const auto yes = stepYesNo(teach, pressed)) {
			teach.stage = *yes ? TeachStage::Choosing : teach.stage;
			return *yes ? TeachEnd::Choose : TeachEnd::Back;
		}
		return std::nullopt;
	case TeachStage::Choosing:
		return std::nullopt;
	case TeachStage::Forget:
		if (const auto yes = stepQuestion(teach, art, pressed, each)) {
			teach.row = 0;
			teach.hmKept = false;
			startPage(teach, art, *yes ? TeachStage::Picking : TeachStage::Stop, 0, each);
			teach.asking = false;
		}
		return std::nullopt;
	case TeachStage::Stop:
		if (const auto yes = stepQuestion(teach, art, pressed, each)) {
			if (*yes) {
				answer(teach, art, kNotLearnedEntry, each);
			} else {
				ask(teach, art, TeachStage::Forget, each);
			}
		}
		return std::nullopt;
	case TeachStage::Picking:
		stepPicking(teach, art, pressed, each);
		return std::nullopt;
	case TeachStage::Forgot:
		if (stepPages(teach, art, pressed, each) && aOrB(pressed)) {
			teach.sounds.push_back(kPocketChoiceSound);
			answer(teach, art, kLearnedEntry, each);
			return TeachEnd::Taught;
		}
		return std::nullopt;
	case TeachStage::Answer:
		return stepPages(teach, art, pressed, each) && aOrB(pressed) ? std::optional(TeachEnd::Back) : std::nullopt;
	}
	return std::nullopt;
}

std::optional<TeachEnd> pickForTeach(Teach &teach, const MachineArt &art, TeachPick pick, std::uint8_t each) {
	using sim::machine::Fit;
	if (pick.egg) {
		return std::nullopt;
	}
	teach.sounds = {kPocketChoiceSound};
	teach.member = pick.member;
	teach.name = std::move(pick.name);
	teach.knownNames = std::move(pick.knownNames);
	teach.knownHidden = pick.knownHidden;
	if (pick.fit == Fit::Able && !pick.free) {
		ask(teach, art, TeachStage::Forget, each);
		return std::nullopt;
	}
	teach.slot = pick.free.value_or(0);
	answer(teach, art, pick.fit == Fit::Able ? kLearnedEntry : pick.fit == Fit::Learned ? kKnownEntry : kNotCompatibleEntry,
		   each);
	return pick.fit == Fit::Able ? std::optional(TeachEnd::Taught) : std::nullopt;
}

void drawTeachInBag(render::Picture &out, const MachineArt &art, const ItemMenuArt &items, const formats::Font &font,
					const Teach &teach) {
	pasteOpaque(out,
				messagePicture(messageOf(art, teach), teach.print.box.page, font, items.box, buffersOf(teach), {},
							   bagLettersShown(teach.print)),
				kMessageBoxAt[0], kMessageBoxAt[1]);
	if (teach.stage == TeachStage::Asking) {
		pasteOpaque(out, yesNoPicture(items.window, font, items.yes, items.no, teach.cursor, kTrashYesNoWidth),
					std::int64_t{kTrashYesNoColumn - 1} * kTile, std::int64_t{kTrashYesNoRow - 1} * kTile);
	}
}

void drawTeachInParty(render::Picture &out, const MachineArt &art, const PartyArt &party, const ItemMenuArt &items,
					  const MenuArt &frame, const Teach &teach, std::span<const std::optional<sim::machine::Fit>> fits) {
	const std::uint16_t ink = party.colors.colors[kInk], shadow = party.colors.colors[kShadow];
	for (std::size_t n = 0; n < std::min(fits.size(), kPartyPanels.size()); ++n) {
		if (!fits[n]) {
			continue;
		}
		const std::int64_t x = (kPartyPanels[n][0] + kLabelColumn) * kTile;
		const std::int64_t y = (kPartyPanels[n][1] + kLabelRow) * kTile;
		writeLetters(out, party.font, art.labels[static_cast<std::size_t>(*fits[n])], x, y, ink, shadow);
	}
	if (teach.stage <= TeachStage::Choosing) {
		return;
	}
	pasteOpaque(out,
				messagePicture(messageOf(art, teach), teach.print.box.page, party.font, party.box, buffersOf(teach), {},
							   bagLettersShown(teach.print)),
				kMessageBoxAt[0], kMessageBoxAt[1]);
	if (teach.asking) {
		pasteOpaque(out, yesNoPicture(items.window, party.font, items.yes, items.no, teach.cursor, kTrashYesNoWidth),
					std::int64_t{kTrashYesNoColumn - 1} * kTile, std::int64_t{kTrashYesNoRow - 1} * kTile);
	}
	if (teach.stage == TeachStage::Picking) {
		std::array<std::vector<std::uint16_t>, kForgetRows> rows;
		std::copy(teach.knownNames.begin(), teach.knownNames.end(), rows.begin());
		rows[kNewMoveRow] = teach.moveName;
		const render::Picture list = contestMenuPicture(frame, party, rows, teach.row);
		pasteOpaque(out, list, std::int64_t{out.extent.width} - list.extent.width, 0);
	}
}

}  // namespace pt::apps
