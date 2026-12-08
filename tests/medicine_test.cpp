// Medicine used from the field bag (docs/design/field-menus.md, Medicine) on members and records built here.

#include <cstdint>

#include "rom_fixture.h"
#include "sim/battle/constants.h"
#include "sim/medicine.h"

using namespace pt;
namespace medicine = sim::medicine;

namespace {

constexpr std::uint8_t kPotionPoints = 20;
constexpr std::uint16_t kMaxHp = 23;

// A field medicine record: `cures` (byte 0), `kinds` (byte 1), `hp` restores HP by `amount`.
formats::item::Item record(std::uint8_t cures, std::uint8_t kinds, bool hp, std::uint8_t amount) {
	formats::item::Item out;
	out.partyUse = true;
	out.fieldUse = medicine::kPartyMedicine;
	out.partyParameters[medicine::kCures] = cures;
	out.partyParameters[medicine::kKinds] = kinds;
	out.partyParameters[medicine::kHpKinds] = hp ? medicine::kRestoresHp : 0;
	out.partyParameters[medicine::kHpAmount] = amount;
	return out;
}

sim::battle::Battler member(std::uint16_t hp, std::uint32_t status = 0) {
	sim::battle::Battler b;
	b.hp = hp;
	b.maxHp = kMaxHp;
	b.status = status;
	return b;
}

const formats::item::Item potion = record(0, 0, true, kPotionPoints);
const formats::item::Item maxPotion = record(0, 0, true, medicine::kAllHp);
const formats::item::Item revive = record(0, medicine::kRevives, true, medicine::kHalfHp);
const formats::item::Item antidote = record(medicine::kPoisonCure, 0, false, 0);
const formats::item::Item fullHeal = record(0x3F, 0, false, 0);
const formats::item::Item fullRestore = record(0x3F, 0, true, medicine::kAllHp);

// The harness's cases (tools/harness/menu_medicine.py): HP up to the most, a Revive to half, cures clearing their status.
void effects() {
	PT_CHECK(!medicine::effect(member(kMaxHp), potion));
	PT_CHECK(medicine::effect(member(3), potion)->hp == kMaxHp && medicine::effect(member(1), potion)->hp == 21);
	PT_CHECK(!medicine::effect(member(0), potion) && !medicine::effect(member(0), maxPotion));
	PT_CHECK(medicine::effect(member(0), revive)->hp == kMaxHp / 2 && !medicine::effect(member(5), revive));
	PT_CHECK(!medicine::effect(member(kMaxHp), antidote));
	const auto cured = medicine::effect(member(kMaxHp, sim::battle::kPoisoned), antidote);
	PT_CHECK(cured && cured->status == 0 && cured->hp == kMaxHp);
	PT_CHECK(medicine::effect(member(kMaxHp, sim::battle::kBadlyPoisoned | 0x300), antidote)->status == 0);
	PT_CHECK(!medicine::effect(member(kMaxHp, sim::battle::kBurned), antidote));
	PT_CHECK(medicine::effect(member(kMaxHp, 2), fullHeal)->status == 0);
	PT_CHECK(medicine::effect(member(kMaxHp, sim::battle::kPoisoned), fullRestore)->hp == kMaxHp);
	PT_CHECK(medicine::effect(member(13), fullRestore)->hp == kMaxHp);
	sim::battle::Battler egg = member(3);
	egg.egg = true;
	PT_CHECK(!medicine::effect(egg, potion));
	sim::battle::Battler tiny = member(0);
	tiny.maxHp = 1;
	PT_CHECK(medicine::effect(tiny, revive)->hp == 1);
}

// Only cures, revives and HP are played: PP, stats and the other fields' uses are not.
void played() {
	PT_CHECK(medicine::played(potion) && medicine::played(revive) && medicine::played(fullRestore));
	formats::item::Item ether = record(0, 0, false, 0);
	ether.partyParameters[medicine::kHpKinds] = 0x01;
	PT_CHECK(!medicine::played(ether));
	formats::item::Item notField = potion;
	notField.fieldUse = 0;
	PT_CHECK(!medicine::played(notField));
}

}  // namespace

int main() {
	effects();
	played();
	return pt::test::finish("medicine_test");
}
