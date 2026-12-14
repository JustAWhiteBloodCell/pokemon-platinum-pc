// TMs and HMs used from the field bag (docs/design/field-menus.md, TMs and HMs) on members and records built here.

#include <cstdint>

#include "rom_fixture.h"
#include "sim/machine.h"

using namespace pt;
namespace machine = sim::machine;

namespace {

constexpr std::uint16_t kTm01 = 328, kHm08 = 427, kPotion = 17;
constexpr std::uint16_t kTackle = 33, kRockSmash = 249;
constexpr std::size_t kRockSmashMachine = 425 - 328;  // HM06

// A species record whose bit set allows only the machine at `allowed`.
formats::SpeciesRecord allowing(std::size_t allowed) {
	formats::SpeciesRecord r;
	r.machineMoves[allowed / 8] = static_cast<std::uint8_t>(1u << (allowed % 8));
	return r;
}

void items() {
	PT_CHECK(!machine::index(kPotion) && !machine::index(kTm01 - 1) && !machine::index(kHm08 + 1));
	PT_CHECK(machine::index(kTm01) == 0 && machine::index(kHm08) == formats::item::machineCount - 1);
	machine::Table table{};
	table[0] = kTackle;
	table[kRockSmashMachine] = kRockSmash;
	PT_CHECK(machine::hidden(table, kRockSmash) && !machine::hidden(table, kTackle) && !machine::hidden(table, 0));
}

void fits() {
	sim::battle::Battler b;
	b.moves = {kTackle, 0, 0, 0};
	const auto record = allowing(kRockSmashMachine);
	PT_CHECK(machine::fit(b, record, kRockSmashMachine, kRockSmash) == machine::Fit::Able);
	PT_CHECK(machine::fit(b, record, kRockSmashMachine - 1, kRockSmash) == machine::Fit::NotAble);
	PT_CHECK(machine::fit(b, record, formats::item::machineCount, kRockSmash) == machine::Fit::NotAble);
	b.moves[1] = kRockSmash;
	PT_CHECK(machine::fit(b, record, kRockSmashMachine, kRockSmash) == machine::Fit::Learned);
	b.moves[1] = 0;
	b.egg = true;
	PT_CHECK(machine::fit(b, record, kRockSmashMachine, kRockSmash) == machine::Fit::NotAble);
}

void slots() {
	sim::battle::Battler b;
	PT_CHECK(machine::freeSlot(b) == 0);
	b.moves = {kTackle, kTackle, 0, 0};
	PT_CHECK(machine::freeSlot(b) == 2);
	b.moves = {kTackle, kTackle, kTackle, kTackle};
	PT_CHECK(!machine::freeSlot(b));
	machine::teach(b, 2, kRockSmash, 15);
	PT_CHECK(b.moves[2] == kRockSmash && b.pp[2] == 15);
}

}  // namespace

int main() {
	items();
	fits();
	slots();
	return pt::test::finish("machine_test");
}
