#include "apps/party_machine.h"

#include <algorithm>
#include <string>
#include <utility>

#include "apps/menu_draw.h"
#include "apps/party_give.h"
#include "apps/play_message.h"
#include "apps/pocket_screen.h"

namespace pt::apps {

namespace {

// The labels' place from the panel's, in tiles, and the names' colours (as the contest's labels).
constexpr std::int64_t kLabelColumn = 6, kLabelRow = 4, kTile = 8;
constexpr std::size_t kInk = 15, kShadow = 14;

const formats::Message &messageOf(const MachineArt &art, const Teach &teach) {
	if (teach.stage == TeachStage::Booted) {
		return teach.hidden ? art.hm : art.tm;
	}
	if (teach.stage == TeachStage::Answer) {
		return teach.answer == kLearnedEntry ? art.learned : teach.answer == kKnownEntry ? art.known : art.notCompatible;
	}
	return art.contained;
}

MessageBuffers buffersOf(const Teach &teach) {
	MessageBuffers out;
	if (teach.stage == TeachStage::Answer) {
		out[0] = teach.name;
		out[1] = teach.moveName;
	} else {
		out[0] = teach.moveName;
	}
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

std::optional<TeachEnd> stepYesNo(Teach &teach, const input::Actions &pressed) {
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
	if (input::has(pressed, Action::Confirm) && teach.cursor == kYes) {
		teach.stage = TeachStage::Choosing;
		return TeachEnd::Choose;
	}
	return TeachEnd::Back;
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
	if (!party) {
		return std::unexpected(party.error());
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
		return stepYesNo(teach, pressed);
	case TeachStage::Choosing:
		return std::nullopt;
	case TeachStage::Answer:
		return stepPages(teach, art, pressed, each) && aOrB(pressed) ? std::optional(TeachEnd::Back) : std::nullopt;
	}
	return std::nullopt;
}

std::optional<TeachEnd> pickForTeach(Teach &teach, const MachineArt &art, std::uint8_t member, sim::machine::Fit fit,
									 bool free, std::vector<std::uint16_t> name, bool egg, std::uint8_t each) {
	using sim::machine::Fit;
	if (egg || (fit == Fit::Able && !free)) {
		return std::nullopt;
	}
	teach.sounds = {kPocketChoiceSound};
	teach.member = member;
	teach.name = std::move(name);
	teach.answer = fit == Fit::Able ? kLearnedEntry : fit == Fit::Learned ? kKnownEntry : kNotCompatibleEntry;
	startPage(teach, art, TeachStage::Answer, 0, each);
	return fit == Fit::Able ? std::optional(TeachEnd::Taught) : std::nullopt;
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

void drawTeachInParty(render::Picture &out, const MachineArt &art, const PartyArt &party, const Teach &teach,
					  std::span<const std::optional<sim::machine::Fit>> fits) {
	const std::uint16_t ink = party.colors.colors[kInk], shadow = party.colors.colors[kShadow];
	for (std::size_t n = 0; n < std::min(fits.size(), kPartyPanels.size()); ++n) {
		if (!fits[n]) {
			continue;
		}
		const std::int64_t x = (kPartyPanels[n][0] + kLabelColumn) * kTile;
		const std::int64_t y = (kPartyPanels[n][1] + kLabelRow) * kTile;
		writeLetters(out, party.font, art.labels[static_cast<std::size_t>(*fits[n])], x, y, ink, shadow);
	}
	if (teach.stage == TeachStage::Answer) {
		pasteOpaque(out,
					messagePicture(messageOf(art, teach), teach.print.box.page, party.font, party.box, buffersOf(teach),
								   {}, bagLettersShown(teach.print)),
					kMessageBoxAt[0], kMessageBoxAt[1]);
	}
}

}  // namespace pt::apps
