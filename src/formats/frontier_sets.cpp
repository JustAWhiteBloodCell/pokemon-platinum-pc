#include "formats/frontier_sets.h"

#include <format>

namespace pt::formats::frontier {

namespace {

using rom::Error;

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

constexpr std::size_t kTrainerHeader = 4, kTrainerCount = 2;
constexpr std::size_t kSetMovesAt = 2, kSetEffort = 0xA, kSetNature = 0xB, kSetItem = 0xC, kSetForm = 0xE;
constexpr unsigned kSpeciesBits = 11;
constexpr std::uint16_t kSpeciesMask = (1u << kSpeciesBits) - 1;
constexpr std::uint8_t kNatures = 25;
constexpr std::uint16_t kForms = 32;

}  // namespace

Result<FacilityTrainer> readFacilityTrainer(Bytes data) {
	if (data.size() < kTrainerHeader) {
		return fail(std::format("a Frontier trainer of {} bytes has no header", data.size()));
	}
	const std::size_t n = rom::le16(data, kTrainerCount);
	if (data.size() < kTrainerHeader + 2 * n) {
		return fail(std::format("a Frontier trainer of {} bytes cannot hold its {} sets", data.size(), n));
	}
	FacilityTrainer out{rom::le16(data, 0), {}};
	out.sets.reserve(n);
	for (std::size_t i = 0; i < n; ++i) {
		out.sets.push_back(rom::le16(data, kTrainerHeader + 2 * i));
	}
	return out;
}

Result<FacilitySet> readFacilitySet(Bytes data) {
	if (data.size() != kSetBytes) {
		return fail(std::format("a Frontier set is {} bytes, not {}", data.size(), kSetBytes));
	}
	FacilitySet out;
	out.species = rom::le16(data, 0) & kSpeciesMask;
	for (std::size_t i = 0; i < kSetMoves; ++i) {
		out.moves[i] = rom::le16(data, kSetMovesAt + 2 * i);
	}
	out.effortStats = data[kSetEffort];
	out.nature = data[kSetNature];
	out.item = rom::le16(data, kSetItem);
	if (out.nature >= kNatures) {
		return fail(std::format("a Frontier set has nature {}", out.nature));
	}
	const std::uint16_t form = rom::le16(data, kSetForm);
	if (form >= kForms || rom::le16(data, 0) > kSpeciesMask) {
		return fail(std::format("a Frontier set has form {:#x} and species word {:#x}", form, rom::le16(data, 0)));
	}
	out.form = static_cast<std::uint8_t>(form);
	return out;
}

}  // namespace pt::formats::frontier
