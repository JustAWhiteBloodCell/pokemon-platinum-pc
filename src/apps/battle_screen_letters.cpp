#include "apps/battle_screen_letters.h"

#include <algorithm>
#include <utility>

namespace pt::apps::battle_parts {

namespace {

// The frame a line's last letter comes on with no key held.
std::uint32_t lastLetterAt(const std::vector<bool> &breaks, std::uint8_t each) {
	MessageBox box;
	box.breaks = breaks;
	std::uint32_t frames = 0;
	while (!box.printed()) {
		printFrame(box, each, false);
		++frames;
	}
	return frames;
}

// The line's letters are out `early` frames before their time.
void hasten(std::deque<Beat> &beats, std::uint32_t early) {
	Beat &said = beats.front();
	const bool whole = said.out >= said.frames;  // no key ends it before its time
	said.frames = std::max(said.least, said.frames - std::min(said.frames, early));
	said.out = whole ? said.frames : said.out - std::min(said.out, early);
	if (beats.size() < 2) {
		return;
	}
	// Pages that last a time together: the next one stays for what this one gave up.
	Beat &next = beats[1];
	if (next.kind == Beat::Kind::Line && next.entry == said.entry && next.page == said.page + 1 && next.least > 0) {
		const bool all = next.out >= next.frames;
		next.least += early;
		next.frames = std::max(next.frames, next.least);
		next.out = all ? next.frames : next.out;
	}
}

void hastenClocks(BattleScreen &screen, std::uint32_t early) {
	if (screen.nextFoe) {
		screen.nextFoe->hasten(early);
	}
	screen.own.hasten(early);
}

void hastenClocks(DoubleScreen &screen, std::uint32_t early) {
	for (NextFoe &next : screen.nextFoes) {
		next.hasten(early);
	}
	for (OwnSwitch &own : screen.own) {
		own.hasten(early);
	}
}

template <typename Screen>
void printLineOf(Screen &screen, const BattleText &text, const Pacing &pacing, bool held, bool fresh) {
	if (screen.learn || !printingFor(screen)) {
		screen.printing.reset();
		return;
	}
	const auto each = static_cast<std::uint8_t>(pacing.letter);
	if (screen.beatFrame == 1) {
		const SaidLine said = saidLine(screen, text);
		screen.printing.emplace();
		if (said.message != nullptr) {
			screen.printing->breaks = lineBreaksOf(*said.message, said.page, said.buffers);
		}
	}
	if (!screen.printing || screen.printing->printed()) {
		return;
	}
	MessageBox &box = *screen.printing;
	printFrame(box, each, held, fresh);
	if (!box.printed() || !box.sped) {
		return;
	}
	const std::uint32_t last = lastLetterAt(box.breaks, each);
	if (last > screen.beatFrame) {
		hasten(screen.beats, last - screen.beatFrame);
		hastenClocks(screen, last - screen.beatFrame);
	}
}

}  // namespace

SaidLine saidLine(const BattleScreen &screen, const BattleText &text) {
	MessageBuffers buffers;
	const formats::Message *message = nullptr;
	if (screen.asking && (screen.menu == BattleMenu::Question || screen.menu == BattleMenu::Members ||
						  (screen.line && screen.line->entry == kSwitchQuestion))) {
		message = messageOf(text, kBattleBank, kSwitchQuestion);
		buffers[0] = (*screen.asking)[0];
		buffers[1] = (*screen.asking)[1];
		buffers[2] = battlerName(screen.shown.battlers[1], text);
	} else if (screen.line) {
		message = messageOf(text, screen.line->bank, screen.line->entry);
		if (screen.line->side == kFoeTrainer) {
			std::ranges::copy(screen.trainerNames, buffers.begin());
			buffers[2] = screen.line->item != 0 ? itemName(text, screen.line->item) : battlerName(screen.shown.battlers[1], text);
		} else {
			const std::uint8_t side = screen.line->side;
			const std::size_t member = side - std::min(side, kFirstMember);
			buffers[0] = side == kPlayerSide										 ? screen.playerName
						 : side >= kFirstMember && member < screen.party.size() ? battlerName(screen.party[member], text)
																				 : battlerName(screen.shown.battlers[side & 1], text);
			buffers[1] = secondBuffer(*screen.line, text);
			laterBuffers(buffers, *screen.line, text, [&](std::uint8_t b) { return battlerName(screen.shown.battlers[b & 1u], text); });
			if (screen.line->moveFirst) {
				std::swap(buffers[0], buffers[1]);
			}
		}
	} else if (screen.menu == BattleMenu::Forfeit) {
		message = messageOf(text, kBattleBank, kForfeitQuestion);
	} else if (screen.menu != BattleMenu::None) {
		message = messageOf(text, kBattleBank, kWhatWill);
		buffers[0] = battlerName(screen.shown.battlers[0], text);
	}
	if (screen.learn) {
		message = messageOf(text, kBattleBank, std::to_underlying(screen.learn->line));
		buffers = learnBuffers(*screen.learn);
	}
	// With no line the box is empty, as on a turn's first frame.
	const std::uint16_t page = screen.learn ? screen.learn->page : screen.line ? screen.line->page : std::uint16_t{0};
	return {message, page, std::move(buffers)};
}

SaidLine saidLine(const DoubleScreen &screen, const BattleText &text) {
	MessageBuffers buffers;
	const formats::Message *message = nullptr;
	if (screen.line) {
		message = messageOf(text, screen.line->bank, screen.line->entry);
		if (screen.line->side == kFoeTrainer) {
			buffers = doubleOpeningNames(screen, screen.line->entry, text);
			if (screen.line->entry == kSentOut || screen.line->entry == kWithdrew || screen.line->entry == kTrainerUsed) {
				const auto b = static_cast<std::uint8_t>(screen.line->number & 3);
				std::ranges::copy(screen.trainerNames[trainerOf(screen, b)], buffers.begin());
				buffers[2] = screen.line->item != 0 ? itemName(text, screen.line->item) : battlerName(screen.shown.battlers[b], text);
			}
		} else {
			const std::uint8_t side = screen.line->side;
			const std::size_t member = side - std::min(side, kFirstMember);
			buffers[0] = side == kPlayerSide ? screen.playerName
						 : side >= kFirstMember && member < screen.party.size()
							 ? battlerName(screen.party[member], text)
							 : battlerName(screen.shown.battlers[side & 3], text);
			buffers[1] = secondBuffer(*screen.line, text);
			laterBuffers(buffers, *screen.line, text, [&](std::uint8_t b) { return battlerName(screen.shown.battlers[b & 3u], text); });
			if (screen.line->moveFirst) {
				std::swap(buffers[0], buffers[1]);
			}
		}
	} else if (screen.menu != BattleMenu::None) {
		message = messageOf(text, kBattleBank, kWhatWill);
		buffers[0] = battlerName(screen.shown.battlers[screen.asking & 3], text);
	}
	if (screen.learn) {
		message = messageOf(text, kBattleBank, std::to_underlying(screen.learn->line));
		buffers = learnBuffers(*screen.learn);
	}
	// With no line the box is empty, as on a turn's first frame.
	const std::uint16_t page = screen.learn ? screen.learn->page : screen.line ? screen.line->page : std::uint16_t{0};
	return {message, page, std::move(buffers)};
}

void printLine(BattleScreen &screen, const BattleText &text, const Pacing &pacing, bool held, bool fresh) {
	printLineOf(screen, text, pacing, held, fresh);
}

void printLine(DoubleScreen &screen, const BattleText &text, const Pacing &pacing, bool held, bool fresh) {
	printLineOf(screen, text, pacing, held, fresh);
}

}  // namespace pt::apps::battle_parts
