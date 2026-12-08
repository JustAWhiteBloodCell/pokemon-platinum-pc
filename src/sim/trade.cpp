#include "sim/trade.h"

#include <algorithm>
#include <format>

#include "sim/battle/party.h"

namespace pt::sim::trade {

namespace {

constexpr std::uint16_t kNameEnd = 0xFFFF;
constexpr std::uint8_t kMaxLevel = 100;
constexpr unsigned kIvBits = 5;

std::unexpected<rom::Error> fail(std::string why) { return std::unexpected(rom::Error{"trade: " + std::move(why)}); }

// The species' bit in a Pokédex bitfield (saves.md); species past the bits are left alone.
void mark(wild::DexBits &bits, std::uint16_t species) {
	const std::size_t at = species - 1u;
	if (species != 0 && at < bits.size() * 8) {
		bits[at / 8] = static_cast<std::uint8_t>(bits[at / 8] | 1u << (at % 8));
	}
}

}  // namespace

Result<Received> received(const formats::trade::Record &record, std::uint8_t level,
                          std::span<const std::uint16_t> nickname, std::span<const std::uint16_t> trainerName,
                          const battle::Data &data) {
	if (record.species >= data.species.size() || data.species[record.species].growthRate >= data.growth.size()) {
		return fail(std::format("no species {} or its growth table", record.species));
	}
	if (level == 0 || level > kMaxLevel) {
		return fail(std::format("level {}", level));
	}
	Received out;
	// The entry ends each name with kNameEnd, so a name fills one code less than its field.
	if (nickname.size() >= out.pokemon.nickname.size() || trainerName.size() >= out.traded.trainerName.size()) {
		return fail("a name too long for the entry");
	}
	std::uint32_t ivs = 0;
	for (std::size_t i = 0; i < record.ivs.size(); ++i) {
		ivs |= std::uint32_t{record.ivs[i]} << (kIvBits * i);
	}
	auto pokemon = battle::fixedPokemon(record.species, level, record.personality, ivs, data);
	if (!pokemon) {
		return std::unexpected(pokemon.error());
	}
	out.pokemon = *pokemon;
	out.pokemon.trainerId = record.trainerId;
	out.pokemon.item = record.item;
	out.pokemon.experience = data.growth[data.species[record.species].growthRate][level];
	std::ranges::copy(nickname, out.pokemon.nickname.begin());
	out.pokemon.nickname[nickname.size()] = kNameEnd;
	out.traded.personality = record.personality;
	std::ranges::copy(trainerName, out.traded.trainerName.begin());
	out.traded.trainerName[trainerName.size()] = kNameEnd;
	out.traded.trainerGender = record.trainerGender;
	out.traded.language = record.language;
	out.traded.level = level;
	out.traded.contest = record.contest;
	return out;
}

Result<Traded> swap(wild::State &state, std::uint8_t slot, const formats::trade::Record &record,
                    std::span<const std::uint16_t> nickname, std::span<const std::uint16_t> trainerName,
                    const battle::Data &data) {
	if (slot >= state.party.size()) {
		return fail(std::format("no party member {}", slot));
	}
	auto r = received(record, state.party[slot].level, nickname, trainerName, data);
	if (!r) {
		return std::unexpected(r.error());
	}
	state.party[slot] = r->pokemon;
	mark(state.dexCaught, record.species);
	mark(state.dexSeen, record.species);
	return r->traded;
}

}  // namespace pt::sim::trade
