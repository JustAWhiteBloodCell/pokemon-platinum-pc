#include "apps/party_medicine.h"

#include <algorithm>
#include <array>
#include <bit>
#include <string>
#include <utility>

#include "apps/menu_draw.h"
#include "sim/battle/constants.h"

namespace pt::apps {

namespace {

constexpr char kMessages[] = "msgdata/pl_msg.narc";
constexpr std::uint16_t kPartyMessages = 453;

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

// The answer (field-menus.md, Medicine): a revive's, the HP's when it rose, a single cure's, else "became healthy".
std::uint16_t answerOf(const formats::item::Item &item, std::uint16_t from, std::uint16_t to) {
	const auto &p = item.partyParameters;
	if (from == 0 && to > 0) {
		return kRevivedEntry;
	}
	if (to > from) {
		return kRestoredEntry;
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
								  kSleepCuredEntry})) {
		return std::unexpected(rom::Error{"USE: bank 453 has too few entries"});
	}
	MedicineArt out;
	out.prompt = characters((*bank)[kMedicinePromptEntry]);
	out.entries = std::move(*bank);
	return out;
}

void pickForMedicine(Medicine &medicine, const MedicineArt &art, const formats::item::Item &record, std::uint8_t member,
					 const sim::battle::Battler &before, const std::optional<sim::medicine::Effect> &effect,
					 std::vector<std::uint16_t> name, std::uint8_t each) {
	medicine.member = member;
	medicine.name = std::move(name);
	medicine.frames = 1;
	medicine.sounds = {kPocketChoiceSound};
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
	medicine.entry = answerOf(record, medicine.from, medicine.to);
	medicine.print = {};
}

std::optional<MedicineEnd> stepMedicine(Medicine &medicine, const MedicineArt &art, const input::Actions &pressed,
										std::uint8_t each) {
	medicine.sounds.clear();
	if (medicine.stage == MedicineStage::Choosing) {
		return std::nullopt;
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
	if (medicine.frames == (medicine.counts ? kCountFrom : kCureSoundAt)) {
		medicine.sounds.push_back(kHealSound);
	}
	if (medicine.stage == MedicineStage::Counting &&
		medicine.frames >= (medicine.counts ? hpAnswerAt(medicine) : kCureAnswerAt)) {
		startAnswer(medicine, art, MedicineStage::Answer, medicine.entry, each);
	}
	return medicine.frames == kMedicineUsedAt ? std::optional(MedicineEnd::Used) : std::nullopt;
}

std::uint16_t medicineHpShown(const Medicine &m) {
	if (m.stage == MedicineStage::Choosing || m.stage == MedicineStage::NoEffect || m.frames < kCountFrom) {
		return m.from;
	}
	const int counted = (m.frames - kCountFrom) / kCountEvery + 1;  // a point on kCountFrom, then every kCountEvery
	return static_cast<std::uint16_t>(std::min<int>(m.to, m.from + counted));
}

MessageBuffers medicineBuffers(const Medicine &medicine) {
	MessageBuffers out;
	out[0] = medicine.name;
	for (const char d : std::to_string(medicine.to - medicine.from)) {
		out[1].push_back(static_cast<std::uint16_t>(kFirstDigit + (d - '0')));
	}
	return out;
}

void drawMedicine(render::Picture &out, const MedicineArt &art, const formats::Font &font, const MessageArt &box,
				  const Medicine &medicine) {
	const bool answering = medicine.stage == MedicineStage::NoEffect || medicine.stage == MedicineStage::Answer;
	if (!answering || medicine.entry >= art.entries.size()) {
		return;
	}
	pasteOpaque(out,
				messagePicture(art.entries[medicine.entry], 0, font, box, medicineBuffers(medicine), {},
							   bagLettersShown(medicine.print)),
				kMessageBoxAt[0], kMessageBoxAt[1]);
}

}  // namespace pt::apps
