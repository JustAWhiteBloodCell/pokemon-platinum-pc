#include "formats/trade.h"

#include <string>

namespace pt::formats::trade {

namespace {

constexpr std::size_t kWord = 4;
constexpr std::size_t kSpecies = 0x00, kIvs = 0x04, kUnread1C = 0x1C, kTrainerId = 0x20, kContest = 0x24,
					  kPersonality = 0x38, kItem = 0x3C, kTrainerGender = 0x40, kUnread44 = 0x44, kLanguage = 0x48,
					  kWanted = 0x4C;
constexpr std::uint32_t kLastSpecies = 493, kMaxIv = 31, kMaxByte = 0xFF, kMaxHalf = 0xFFFF, kMaxGender = 1;

std::unexpected<Error> fail(const std::string &why) { return std::unexpected(Error{"trade record: " + why}); }

}  // namespace

Result<Record> readRecord(Bytes r) {
	if (r.size() != kRecordSize) {
		return fail(std::to_string(r.size()) + " bytes, not 80");
	}
	const auto word = [&](std::size_t at) { return rom::le32(r, at); };
	const auto fits = [&](std::size_t at, std::uint32_t max) { return word(at) <= max; };
	if (word(kSpecies) == 0 || !fits(kSpecies, kLastSpecies) || word(kWanted) == 0 || !fits(kWanted, kLastSpecies)) {
		return fail("a species of 0 or past " + std::to_string(kLastSpecies));
	}
	Record out;
	for (std::size_t i = 0; i < out.ivs.size(); ++i) {
		if (!fits(kIvs + kWord * i, kMaxIv)) {
			return fail("IV " + std::to_string(i) + " past 31");
		}
		out.ivs[i] = static_cast<std::uint8_t>(word(kIvs + kWord * i));
	}
	for (std::size_t i = 0; i < out.contest.size(); ++i) {
		if (!fits(kContest + kWord * i, kMaxByte)) {
			return fail("contest value " + std::to_string(i) + " past a byte");
		}
		out.contest[i] = static_cast<std::uint8_t>(word(kContest + kWord * i));
	}
	if (!fits(kItem, kMaxHalf) || !fits(kTrainerGender, kMaxGender) || !fits(kLanguage, kMaxByte)) {
		return fail("the item, the trainer's gender or the language too wide");
	}
	out.species = static_cast<std::uint16_t>(word(kSpecies));
	out.wanted = static_cast<std::uint16_t>(word(kWanted));
	out.trainerId = word(kTrainerId);
	out.personality = word(kPersonality);
	out.item = static_cast<std::uint16_t>(word(kItem));
	out.trainerGender = static_cast<std::uint8_t>(word(kTrainerGender));
	out.language = static_cast<std::uint8_t>(word(kLanguage));
	out.unread1C = word(kUnread1C);
	out.unread44 = word(kUnread44);
	return out;
}

Result<std::vector<Record>> readRecords(const fs::Tree &tree) {
	auto archive = tree.archive(kArchive);
	if (!archive) {
		return std::unexpected(Error{std::string(kArchive) + ": " + archive.error().message});
	}
	if (archive->size() < kTradeCount) {
		return fail(std::to_string(archive->size()) + " members, fewer than 4");
	}
	std::vector<Record> out;
	for (std::size_t i = 0; i < kTradeCount; ++i) {
		auto member = archive->member(i);
		auto record = member ? readRecord(*member) : std::unexpected(member.error());
		if (!record) {
			return std::unexpected(Error{"trade " + std::to_string(i) + ": " + record.error().message});
		}
		out.push_back(*record);
	}
	return out;
}

}  // namespace pt::formats::trade
