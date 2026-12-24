// What a trainer says during a single battle and after it: when, and the screen's beats for it.

#include "apps/battle_screen.h"

#include <algorithm>
#include <array>
#include <utility>

#include "apps/battle_screen_parts.h"

namespace pt::apps {

using namespace battle_parts;

namespace {

// Frames a line stays once its letters are out: the trainer's, and the one that says they are beaten (battle-view.md,
// Trainers' lines).
constexpr std::uint32_t kSaidHold = 54, kDefeatedHold = 32;
constexpr std::uint16_t kDefeated = 839, kPrizeWon = 33;

}  // namespace

void TrainerLines::played(const sim::battle::Turn &turn, bool foeCameIn) {
	if (foeCameIn) {
		hits_ = 0;
		halfSaid_ = lastSaid_ = lastHalfSaid_ = false;
		return;
	}
	for (const sim::battle::Action &action : turn.actions) {
		if (action.hit && action.damage > 0) {
			hits_ += std::max<unsigned>(action.strikes, 1);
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
		{TrainerSays::HitOnce, hits_ == 1 && !hitSaid_, &hitSaid_},
		{TrainerSays::Half, half && !halfSaid_, &halfSaid_},
		{TrainerSays::Last, last && !lastSaid_ && !halfSaid_, &lastSaid_},
		{TrainerSays::LastHalf, last && half && !lastHalfSaid_, &lastHalfSaid_},
	}};
	for (const Test &test : tests) {
		const auto found = test.holds ? entry(test.kind) : std::nullopt;
		if (found) {
			*test.said = true;
			// The game keeps one mark for both: the half's stops the last one's line too, and the other way round.
			halfSaid_ = halfSaid_ || test.kind == TrainerSays::Last;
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
	const formats::Message *message = messageOf(text, kTrainerLines, entry);
	if (message == nullptr) {
		return;
	}
	screen.beats.push_back({.kind = Beat::Kind::Trainer, .number = 1});
	const std::uint16_t pages = pagesOf(*message);
	for (std::uint16_t page = 0; page < pages; ++page) {
		const auto out = static_cast<std::uint32_t>(lettersOf(*message, page)) * pacing.letter;
		screen.beats.push_back({.bank = kTrainerLines, .entry = entry,
								.frames = out + (page + 1 < pages ? pacing.waited : kSaidHold), .out = out, .page = page});
	}
	if (!stays) {
		screen.beats.push_back({.kind = Beat::Kind::Trainer, .number = 0});
	}
}

void playBeaten(BattleScreen &screen, std::uint32_t prize, std::optional<std::uint16_t> entry, const BattleText &text,
				const Pacing &pacing) {
	const std::uint32_t out = lettersOf(text, kBattleBank, kDefeated,
										{screen.trainerNames[0].size(), screen.trainerNames[1].size(), 0}) * pacing.letter;
	screen.beats.push_back({.bank = kBattleBank, .entry = kDefeated, .side = kFoeTrainer, .frames = out + kDefeatedHold, .out = out});
	if (entry) {
		sayTrainer(screen, *entry, true, text, pacing);
	}
	Beat paid = line(text, pacing, kBattleBank, kPrizeWon, kPlayerSide, pacing.hold, screen.playerName.size());
	paid.number = prize;
	screen.beats.push_back(paid);
}

}  // namespace pt::apps
