#include "sim/machine.h"

#include <algorithm>

namespace pt::sim::machine {

namespace {
constexpr std::size_t kBitsPerByte = 8;
}  // namespace

std::optional<std::size_t> index(std::uint16_t item) {
	if (item < formats::item::firstMachine || item >= formats::item::firstMachine + formats::item::machineCount) {
		return std::nullopt;
	}
	return item - formats::item::firstMachine;
}

bool hidden(const Table &table, std::uint16_t move) {
	return move != 0 && std::ranges::contains(table.end() - kHiddenMachines, table.end(), move);
}

Fit fit(const battle::Battler &member, const formats::SpeciesRecord &species, std::size_t machine, std::uint16_t move) {
	if (member.egg || machine >= formats::item::machineCount) {
		return Fit::NotAble;
	}
	if (std::ranges::contains(member.moves, move)) {
		return Fit::Learned;
	}
	const std::uint8_t bits = species.machineMoves[machine / kBitsPerByte];
	return (bits >> (machine % kBitsPerByte)) & 1 ? Fit::Able : Fit::NotAble;
}

std::optional<std::uint8_t> freeSlot(const battle::Battler &member) {
	const auto slot = std::ranges::find(member.moves, std::uint16_t{0});
	if (slot == member.moves.end()) {
		return std::nullopt;
	}
	return static_cast<std::uint8_t>(slot - member.moves.begin());
}

void teach(battle::Battler &member, std::uint8_t slot, std::uint16_t move, std::uint8_t pp) {
	if (slot < member.moves.size()) {
		member.moves[slot] = move;
		member.pp[slot] = pp;
	}
}

}  // namespace pt::sim::machine
