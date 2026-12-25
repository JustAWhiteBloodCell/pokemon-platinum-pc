// What a trainer says during a single battle and after any: when, and the screen's beats for it.

#include "apps/battle_screen.h"

#include <algorithm>
#include <array>
#include <deque>
#include <utility>

#include "apps/battle_screen_parts.h"

namespace pt::apps {

using namespace battle_parts;

namespace {

// Frames a line stays once its letters are out, unless pressed: the trainer's, their page before another, and the one that says they are beaten (battle-view.md,
// Trainers' lines).
constexpr std::uint32_t kSaidHold = 54, kPageHold = 104, kDefeatedHold = 32;
constexpr std::uint16_t kDefeated = 839, kBothDefeated = 953, kPrizeWon = 33;

void speak(std::deque<Beat> &beats, std::uint8_t trainer, std::uint16_t entry, const BattleText &text, const Pacing &pacing) {
	const formats::Message *message = messageOf(text, kTrainerLines, entry);
	const std::uint16_t pages = message != nullptr ? pagesOf(*message) : std::uint16_t{0};
	for (std::uint16_t page = 0; page < pages; ++page) {
		const auto out = static_cast<std::uint32_t>(lettersOf(*message, page)) * pacing.letter;
		beats.push_back({.bank = kTrainerLines, .entry = entry, .side = trainer,
						 .frames = out + (page + 1 < pages ? kPageHold : kSaidHold), .out = out, .page = page});
	}
}

void slide(std::deque<Beat> &beats, std::uint8_t trainer, bool in) {
	beats.push_back({.kind = Beat::Kind::Trainer, .side = trainer, .number = in ? 1u : 0u});
}

void pay(std::deque<Beat> &beats, std::uint32_t prize, std::size_t playerName, const BattleText &text, const Pacing &pacing) {
	Beat paid = line(text, pacing, kBattleBank, kPrizeWon, kPlayerSide, pacing.hold, playerName);
	paid.number = prize;
	beats.push_back(paid);
}

}  // namespace

void TrainerLines::played(const sim::battle::Turn &turn, bool foeCameIn) {
	if (foeCameIn) {
		said_.hits = 0;
		said_.half = said_.last = said_.lastHalf = false;
		return;
	}
	for (const sim::battle::Action &action : turn.actions) {
		if (action.hit && action.damage > 0) {
			said_.hits += std::max<std::uint32_t>(action.strikes, 1);
		}
	}
}

std::optional<std::uint16_t> TrainerLines::due(const sim::battle::BattleState &state, const TrainerEntry &entry) {
	if (state.kind != sim::battle::Kind::Trainer || state.over) {
		return std::nullopt;
	}
	const sim::battle::Battler &foe = state.battlers[1];
	const bool half = foe.hp <= foe.maxHp / 2, last = state.reserves == 0;
	struct Test {
		TrainerSays kind;
		bool holds;
		bool *said;
	};
	const std::array<Test, 4> tests{{
		{TrainerSays::HitOnce, said_.hits == 1 && !said_.hit, &said_.hit},
		{TrainerSays::Half, half && !said_.half, &said_.half},
		{TrainerSays::Last, last && !said_.last && !said_.half, &said_.last},
		{TrainerSays::LastHalf, last && half && !said_.lastHalf, &said_.lastHalf},
	}};
	for (const Test &test : tests) {
		const auto found = test.holds ? entry(test.kind) : std::nullopt;
		if (found) {
			*test.said = true;
			// The game keeps one mark for both: the half's stops the last one's line too, and the other way round.
			said_.half = said_.half || test.kind == TrainerSays::Last;
			return found;
		}
	}
	return std::nullopt;
}

std::array<std::vector<std::uint16_t>, 2> trainerNames(std::uint16_t trainer, const sim::battle::Data &data,
													   const BattleText &text) {
	std::array<std::vector<std::uint16_t>, 2> names;
	if (trainer < data.trainers.size() && data.trainers[trainer].trainerClass < text.trainerClasses.size()) {
		names[0] = characters(text.trainerClasses[data.trainers[trainer].trainerClass]);
	}
	if (trainer < text.trainerNames.size()) {
		names[1] = characters(text.trainerNames[trainer]);
	}
	return names;
}

void sayTrainer(BattleScreen &screen, std::uint16_t entry, bool stays, const BattleText &text, const Pacing &pacing) {
	slide(screen.beats, 0, true);
	speak(screen.beats, 0, entry, text, pacing);
	if (!stays) {
		slide(screen.beats, 0, false);
	}
}

void playBeaten(BattleScreen &screen, std::uint32_t prize, std::optional<std::uint16_t> entry, const BattleText &text,
				const Pacing &pacing) {
	const std::uint32_t out = lettersOf(text, kBattleBank, kDefeated,
										{screen.trainerNames[0].size(), screen.trainerNames[1].size(), 0, 0}) * pacing.letter;
	screen.beats.push_back({.bank = kBattleBank, .entry = kDefeated, .side = kFoeTrainer, .frames = out + kDefeatedHold, .out = out});
	if (entry) {
		sayTrainer(screen, *entry, true, text, pacing);
	}
	pay(screen.beats, prize, screen.playerName.size(), text, pacing);
}

void playBeaten(DoubleScreen &screen, std::uint32_t prize, const std::array<std::vector<std::uint16_t>, 2> &entries,
				const BattleText &text, const Pacing &pacing) {
	const auto &[first, second] = screen.trainerNames;
	const bool two = !second[1].empty();
	const std::uint16_t beaten = two ? kBothDefeated : kDefeated;
	const std::uint32_t out = lettersOf(text, kBattleBank, beaten,
										{first[0].size(), first[1].size(), second[0].size(), second[1].size()}) * pacing.letter;
	screen.beats.push_back({.bank = kBattleBank, .entry = beaten, .side = kFoeTrainer, .frames = out + kDefeatedHold, .out = out});
	for (std::uint8_t trainer = 0; trainer < (two ? 2 : 1); ++trainer) {
		if (trainer == 1) {
			slide(screen.beats, 0, false);
		}
		slide(screen.beats, trainer, true);
		for (const std::uint16_t entry : entries[trainer]) {
			speak(screen.beats, trainer, entry, text, pacing);
		}
	}
	pay(screen.beats, prize, screen.playerName.size(), text, pacing);
}

}  // namespace pt::apps
