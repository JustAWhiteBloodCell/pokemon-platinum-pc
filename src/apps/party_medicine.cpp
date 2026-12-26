#include "apps/party_medicine.h"

#include <algorithm>
#include <array>
#include <bit>
#include <string>
#include <utility>

#include "apps/menu_draw.h"
#include "apps/party_screen_contest.h"
#include "sim/battle/constants.h"

namespace pt::apps {

namespace {

constexpr char kMessages[] = "msgdata/pl_msg.narc";
constexpr std::uint16_t kPartyMessages = 453, kStatNames = 551;  // 551's entries 0-5 in the effort values' order

std::vector<std::uint16_t> digitsOf(unsigned n) {
	std::vector<std::uint16_t> out;
	for (const char d : std::to_string(n)) {
		out.push_back(static_cast<std::uint16_t>(kFirstDigit + (d - '0')));
	}
	return out;
}

constexpr std::uint16_t kPlus = 0x1BD;  // the font's

// A single status's cure and its answer.
struct CureAnswer {
	std::uint8_t bit;
	std::uint16_t entry;
};
constexpr std::array kCureAnswers{
	CureAnswer{sim::medicine::kSleepCure, kSleepCuredEntry},
	CureAnswer{sim::medicine::kPoisonCure, kPoisonCuredEntry},
	CureAnswer{sim::medicine::kBurnCure, kBurnCuredEntry},
	CureAnswer{sim::medicine::kFreezeCure, kFreezeCuredEntry},
	CureAnswer{sim::medicine::kParalysisCure, kParalysisCuredEntry},
};

// The answer to a changed effort value, or to friendship alone.
std::uint16_t effortAnswer(const sim::battle::Battler &before, const sim::medicine::Effect &effect, std::size_t stat) {
	if (effect.effort[stat] > before.effort[stat]) {
		return kTrainedEntry;
	}
	return effect.effort[stat] == before.effort[stat] ? kFriendlierEntry
		   : effect.friendship > 0					  ? kLoweredFriendlierEntry
													  : kLoweredEntry;
}

// The answer (field-menus.md, Medicine): a revive's, the HP's when it rose, an effort value's, a single cure's, else
// "became healthy".
std::uint16_t answerOf(const formats::item::Item &item, const sim::battle::Battler &before,
					   const sim::medicine::Effect &effect) {
	const auto &p = item.partyParameters;
	if (before.hp == 0 && effect.hp > 0) {
		return kRevivedEntry;
	}
	if (effect.hp > before.hp) {
		return kRestoredEntry;
	}
	if (const auto stat = sim::medicine::effortStat(item)) {
		return effortAnswer(before, effect, *stat);
	}
	if (effect.ppUps != before.ppUps) {
		return kPpRaisedEntry;
	}
	if (effect.pp != before.pp) {
		return kPpRestoredEntry;
	}
	const std::uint8_t cures = p[sim::medicine::kCures] & static_cast<std::uint8_t>(~sim::medicine::kConfusionCure);
	if (std::popcount(cures) == 1 && p[sim::medicine::kHpKinds] == 0) {
		for (const CureAnswer &c : kCureAnswers) {
			if (cures == c.bit) {
				return c.entry;
			}
		}
	}
	return kHealthyEntry;
}

// The frame the HP's answer starts printing: with the last point, or the first when none is restored.
std::uint16_t hpAnswerAt(const Medicine &m) {
	const auto points = static_cast<std::uint16_t>(std::max(1, m.to - m.from));
	return static_cast<std::uint16_t>(kCountFrom - kCountEvery + kCountEvery * points);
}

void startAnswer(Medicine &m, const MedicineArt &art, MedicineStage stage, std::uint16_t entry, std::uint8_t each) {
	m.stage = stage;
	m.entry = entry;
	const formats::Message &message = entry < art.entries.size() ? art.entries[entry] : formats::Message{};
	startBagPrinting(m.print, lineBreaksOf(message, 0, medicineBuffers(m)), each);
}

}  // namespace

rom::Result<MedicineArt> readMedicineArt(const fs::Tree &tree, std::size_t glyphs) {
	auto bytes = tree.member(kMessages, kPartyMessages);
	auto bank = bytes ? formats::readBank(*bytes, glyphs) : std::unexpected(rom::Error{bytes.error().message});
	if (!bank) {
		return std::unexpected(rom::Error{"USE: bank 453: " + bank.error().message});
	}
	if (bank->size() <= std::max({kMedicinePromptEntry, kNoEffectEntry, kRestoredEntry, kRevivedEntry, kHealthyEntry,
								  kSleepCuredEntry, kFriendlierEntry, kLevelLearnedEntry})) {
		return std::unexpected(rom::Error{"USE: bank 453 has too few entries"});
	}
	MedicineArt out;
	out.prompt = characters((*bank)[kMedicinePromptEntry]);
	out.evolves = characters((*bank)[kEvolvesLabelEntry]);
	out.notEvolves = characters((*bank)[kNotEvolvesLabelEntry]);
	out.entries = std::move(*bank);
	for (std::size_t row = 0; row < out.levelStats.size(); ++row) {
		out.levelStats[row] = characters(out.entries[kFirstStatEntry + row]);
	}
	auto statBytes = tree.member(kMessages, kStatNames);
	auto stats = statBytes ? formats::readBank(*statBytes, glyphs) : std::unexpected(rom::Error{statBytes.error().message});
	if (!stats || stats->size() < out.stats.size()) {
		return std::unexpected(rom::Error{"USE: bank 551: " + (stats ? std::string("too few entries") : stats.error().message)});
	}
	for (std::size_t stat = 0; stat < out.stats.size(); ++stat) {
		out.stats[stat] = characters((*stats)[stat]);
	}
	return out;
}

void pickForMedicine(Medicine &medicine, const MedicineArt &art, const formats::item::Item &record, std::uint8_t member,
					 const sim::battle::Battler &before, const std::optional<sim::medicine::Effect> &effect,
					 std::vector<std::uint16_t> name, std::uint8_t each) {
	medicine.member = member;
	medicine.name = std::move(name);
	medicine.frames = 1;
	if (!sim::medicine::wholeParty(record)) {
		medicine.sounds = {kPocketChoiceSound};
	}
	const bool picked = sim::medicine::picksMove(record);
	medicine.usedAt = picked ? kMovePickedAt : kMedicineUsedAt;
	medicine.answerAt = picked ? kMovePickedAt : kCureAnswerAt;
	medicine.from = before.hp;
	medicine.to = effect ? effect->hp : before.hp;
	if (!effect) {
		startAnswer(medicine, art, MedicineStage::NoEffect, kNoEffectEntry, each);
		return;
	}
	const auto &p = record.partyParameters;
	medicine.counts = (p[sim::medicine::kHpKinds] & sim::medicine::kRestoresHp) != 0 ||
					  (p[sim::medicine::kKinds] & sim::medicine::kRevives) != 0;
	medicine.stage = MedicineStage::Counting;
	medicine.entry = answerOf(record, before, *effect);
	medicine.soundAt = medicine.counts ? kCountFrom : picked ? kMovePickedAt : kCureSoundAt;
	if (const auto stat = sim::medicine::effortStat(record)) {
		medicine.soundAt = medicine.entry == kTrainedEntry ? kTrainedSoundAt : std::uint16_t{0};
		medicine.stat = art.stats[*stat];
	}
	medicine.print = {};
}

void askMove(Medicine &medicine, const MedicineArt &art, std::uint8_t member, std::vector<std::uint16_t> name,
			 std::array<std::vector<std::uint16_t>, sim::medicine::kMoves> moves, std::uint8_t each) {
	medicine.member = member;
	medicine.name = std::move(name);
	medicine.moves = std::move(moves);
	medicine.row = 0;
	medicine.sounds = {kPocketChoiceSound};
	startAnswer(medicine, art, MedicineStage::Picking, kWhichMoveEntry, each);
}

LevelStats levelStatsOf(const sim::battle::Battler &b) {
	return {b.maxHp, b.attack, b.defence, b.spAttack, b.spDefence, b.speed};
}

void startLevel(Medicine &medicine, const MedicineArt &art, std::uint8_t member, std::vector<std::uint16_t> name,
				MedicineLevel level, std::uint8_t each) {
	medicine.member = member;
	medicine.name = std::move(name);
	medicine.level = std::move(level);
	startAnswer(medicine, art, MedicineStage::Elevated, kElevatedEntry, each);
}

std::optional<MedicineEnd> nextLevelMove(Medicine &medicine, const MedicineArt &art, std::uint8_t each) {
	MedicineLevel &level = *medicine.level;
	if (!level.learnt.empty()) {
		level.move = std::move(level.learnt.front());
		level.learnt.erase(level.learnt.begin());
		startAnswer(medicine, art, MedicineStage::Learned, kLevelLearnedEntry, each);
		return std::nullopt;
	}
	medicine.stage = MedicineStage::Asking;
	return level.waits ? MedicineEnd::Asks : MedicineEnd::LevelDone;
}

namespace {

// A level's lines and windows: A or B goes on, from a line once it is out.
std::optional<MedicineEnd> stepLevel(Medicine &medicine, const MedicineArt &art, const input::Actions &pressed,
									 std::uint8_t each) {
	const bool window = medicine.stage == MedicineStage::Gains || medicine.stage == MedicineStage::Totals;
	const bool goes = input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Cancel);
	if (!goes || medicine.stage == MedicineStage::Asking ||
		!(window || (medicine.print.box.printed() && medicine.print.after >= each))) {
		if (!window) {
			(void)bagPrintingFrame(medicine.print, each);
		}
		return std::nullopt;
	}
	medicine.sounds.push_back(kPocketChoiceSound);
	switch (medicine.stage) {
	case MedicineStage::Elevated: medicine.stage = MedicineStage::Gains; return std::nullopt;
	case MedicineStage::Gains: medicine.stage = MedicineStage::Totals; return std::nullopt;
	default: return nextLevelMove(medicine, art, each);
	}
}

// The list of moves: Up and Down go over the ones known, not round; A picks, and B asks for a member again.
std::optional<MedicineEnd> stepMoves(Medicine &medicine, const input::Actions &pressed, std::uint8_t each) {
	using input::Action;
	(void)bagPrintingFrame(medicine.print, each);
	if (input::has(pressed, Action::Confirm)) {
		return MedicineEnd::Picked;
	}
	if (input::has(pressed, Action::Cancel)) {
		medicine.sounds.push_back(kPocketChoiceSound);
		medicine.stage = MedicineStage::Choosing;
		return std::nullopt;
	}
	const std::uint8_t before = medicine.row;
	if (input::has(pressed, Action::Up) && medicine.row > 0) {
		--medicine.row;
	} else if (input::has(pressed, Action::Down) && medicine.row + std::size_t{1} < medicine.moves.size() &&
			   !medicine.moves[medicine.row + std::size_t{1}].empty()) {
		++medicine.row;
	}
	if (medicine.row != before) {
		medicine.sounds.push_back(kPocketChoiceSound);
	}
	return std::nullopt;
}

}  // namespace

std::optional<MedicineEnd> stepMedicine(Medicine &medicine, const MedicineArt &art, const input::Actions &pressed,
										std::uint8_t each) {
	medicine.sounds.clear();
	if (medicine.stage == MedicineStage::Choosing) {
		return std::nullopt;
	}
	if (medicine.stage == MedicineStage::Picking) {
		return stepMoves(medicine, pressed, each);
	}
	if (medicine.level) {
		return stepLevel(medicine, art, pressed, each);
	}
	++medicine.frames;
	const bool answering = medicine.stage == MedicineStage::NoEffect || medicine.stage == MedicineStage::Answer;
	if (answering && medicine.print.box.printed() && medicine.print.after >= each &&
		(input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Cancel))) {
		return MedicineEnd::Back;
	}
	if (answering) {
		(void)bagPrintingFrame(medicine.print, each);
	}
	if (medicine.stage == MedicineStage::NoEffect) {
		return std::nullopt;
	}
	if (medicine.frames == medicine.soundAt) {
		medicine.sounds.push_back(kHealSound);
	}
	if (medicine.stage == MedicineStage::Counting &&
		medicine.frames >= (medicine.counts ? hpAnswerAt(medicine) : medicine.answerAt)) {
		startAnswer(medicine, art, MedicineStage::Answer, medicine.entry, each);
	}
	return medicine.frames == medicine.usedAt ? std::optional(MedicineEnd::Used) : std::nullopt;
}

std::optional<std::uint16_t> medicineHpShown(const Medicine &m) {
	if (m.stage != MedicineStage::Counting && m.stage != MedicineStage::Answer) {
		return std::nullopt;
	}
	if (m.frames < kCountFrom) {
		return m.from;
	}
	const int counted = (m.frames - kCountFrom) / kCountEvery + 1;  // a point on kCountFrom, then every kCountEvery
	return static_cast<std::uint16_t>(std::min<int>(m.to, m.from + counted));
}

MessageBuffers medicineBuffers(const Medicine &medicine) {
	MessageBuffers out;
	out[0] = medicine.name;
	if (medicine.level) {
		out[1] = medicine.stage == MedicineStage::Learned ? medicine.level->move : digitsOf(medicine.level->level);
		return out;
	}
	if (!medicine.stat.empty()) {
		out[1] = medicine.stat;
		return out;
	}
	out[1] = digitsOf(static_cast<unsigned>(std::max(0, medicine.to - medicine.from)));
	return out;
}

render::Picture levelWindow(const MenuArt &frame, const formats::Font &font,
							std::span<const std::vector<std::uint16_t>> names, const LevelStats &points, bool gained,
							std::uint16_t ink, std::uint16_t shadow, LevelColumns columns) {
	constexpr std::uint32_t kColumns = 14, kRowTiles = 2;
	constexpr std::int64_t kTile = 8;  // the window's frame is a tile wide
	render::Picture out = menuWindow(frame, kColumns, kRowTiles * static_cast<std::uint32_t>(kLevelStats));
	for (std::size_t row = 0; row < std::min(names.size(), points.size()); ++row) {
		const std::int64_t y = kTile + kRowTiles * kTile * static_cast<std::int64_t>(row);
		writeLetters(out, font, names[row], kTile, y, ink, shadow);
		const std::vector<std::uint16_t> digits = digitsOf(points[row]);
		writeLetters(out, font, digits, columns.right - lettersWidth(font, digits), y, ink, shadow);
		if (gained) {
			writeLetters(out, font, std::array{kPlus}, columns.plus, y, ink, shadow);
		}
	}
	return out;
}

void drawMedicine(render::Picture &out, const MedicineArt &art, const PartyArt &party, const MenuArt &frame,
				  const Medicine &medicine, std::span<const std::optional<PartyMemberShown>> members) {
	for (std::size_t n = 0; n < std::min(members.size(), kPartyPanels.size()); ++n) {
		if (members[n] && members[n]->able) {
			drawPanelLabel(out, party, n, *members[n]->able ? art.evolves : art.notEvolves);
		}
	}
	const bool picking = medicine.stage == MedicineStage::Picking;
	const bool window = medicine.stage == MedicineStage::Gains || medicine.stage == MedicineStage::Totals;
	const bool saying = picking || window || medicine.stage == MedicineStage::Elevated ||
						medicine.stage == MedicineStage::Learned || medicine.stage == MedicineStage::NoEffect || medicine.stage == MedicineStage::Answer;
	if (!saying || medicine.entry >= art.entries.size()) {
		return;
	}
	pasteOpaque(out,
				messagePicture(art.entries[medicine.entry], 0, party.font, party.box, medicineBuffers(medicine), {},
							   bagLettersShown(medicine.print)),
				kMessageBoxAt[0], kMessageBoxAt[1]);
	if (window && medicine.level) {
		constexpr std::size_t kInk = 1, kShadow = 2;
		const bool gained = medicine.stage == MedicineStage::Gains;
		LevelStats points = medicine.level->after;
		for (std::size_t row = 0; gained && row < points.size(); ++row) {
			points[row] = static_cast<std::uint16_t>(points[row] - std::min(points[row], medicine.level->before[row]));
		}
		pasteOpaque(out, levelWindow(frame, party.font, art.levelStats, points, gained, party.colors.colors[kInk],
									 party.colors.colors[kShadow]), 0, 0);
	}
	if (picking) {
		const auto known = static_cast<std::size_t>(
			std::ranges::count_if(medicine.moves, [](const std::vector<std::uint16_t> &name) { return !name.empty(); }));
		const render::Picture list =
			contestMenuPicture(frame, party, std::span(medicine.moves).first(known), medicine.row);
		pasteOpaque(out, list, std::int64_t{out.extent.width} - list.extent.width, 0);
	}
}

}  // namespace pt::apps
