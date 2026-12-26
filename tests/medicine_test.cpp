// Medicine used from the field bag (docs/design/field-menus.md, Medicine) on members and records built here.

#include <array>
#include <cstdint>
#include <optional>
#include <utility>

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

// The harness's cases (tools/harness/menu_bag_items.py): an effort value up to 100 and the six up to 510, a berry taking
// 10 off, or down to 100, and the friendship steps with each.
void efforts() {
	const auto trainer = [](std::size_t stat, int amount, std::array<int, 3> steps) {
		formats::item::Item out = record(0, 0, false, 0);
		if (stat + 1 < medicine::kEffortStats) {
			out.partyParameters[medicine::kHpKinds] = static_cast<std::uint8_t>(medicine::kFirstEffortBit << stat);
		}
		out.partyParameters[medicine::kFriendKinds] = static_cast<std::uint8_t>(
			medicine::kBefriends | (stat + 1 == medicine::kEffortStats ? medicine::kLastEffortBit : 0));
		out.partyParameters[medicine::kEffortAmounts + stat] = static_cast<std::uint8_t>(amount);
		for (std::size_t band = 0; band < steps.size(); ++band) {
			out.partyParameters[medicine::kFriendSteps + band] = static_cast<std::uint8_t>(steps[band]);
		}
		return out;
	};
	constexpr std::array<int, 3> kVitamin{5, 3, 2}, kBerry{10, 5, 2};
	const auto fed = [&](std::size_t stat, int amount, std::array<std::uint8_t, 6> effort, std::uint8_t friendship) {
		sim::battle::Battler b = member(kMaxHp);
		b.effort = effort;
		b.friendship = friendship;
		formats::item::Item item = trainer(stat, amount, amount > 0 ? kVitamin : kBerry);
		item.fieldUse = amount > 0 ? medicine::kPartyMedicine : medicine::kPartyBerry;
		PT_CHECK(medicine::played(item) && medicine::effortStat(item) == stat);
		return medicine::effect(b, item);
	};
	struct Case {
		int amount;
		std::uint8_t effort, friendship;
		std::optional<std::pair<int, int>> after;  // the effort value, and the friendship's step
	};
	for (const Case &c : {Case{10, 0, 70, {{10, 5}}}, Case{10, 95, 120, {{100, 3}}}, Case{10, 100, 120, {}},
						  Case{10, 0, 255, {{10, 0}}}, Case{-10, 50, 70, {{40, 10}}}, Case{-10, 5, 70, {{0, 10}}},
						  Case{-10, 150, 70, {{100, 10}}}, Case{-10, 0, 70, {{0, 10}}}, Case{-10, 0, 210, {{0, 2}}},
						  Case{-10, 0, 255, {}}, Case{-10, 50, 255, {{40, 0}}}}) {
		for (std::size_t stat = 0; stat < medicine::kEffortStats; ++stat) {
			std::array<std::uint8_t, 6> effort{};
			effort[stat] = c.effort;
			const auto got = fed(stat, c.amount, effort, c.friendship);
			PT_CHECK(got.has_value() == c.after.has_value());
			if (got && c.after) {
				effort[stat] = static_cast<std::uint8_t>(c.after->first);
				PT_CHECK(got->effort == effort && got->friendship == c.after->second && got->hp == kMaxHp);
			}
		}
	}
	const auto last = fed(1, 10, {0, 0, 254, 254, 0, 0}, 210);
	PT_CHECK(last && last->effort[1] == 2 && last->friendship == 2 && !fed(2, 10, {0, 0, 0, 255, 255, 0}, 70));
	// A bitter powder heals and takes friendship, no lower than 0; at full HP it does nothing.
	formats::item::Item powder = record(0, 0, true, 50);
	powder.partyParameters[medicine::kFriendKinds] = medicine::kBefriends;
	for (std::size_t band = 0; band < 3; ++band) {
		powder.partyParameters[medicine::kFriendSteps + band] = static_cast<std::uint8_t>(band == 2 ? -10 : -5);
	}
	sim::battle::Battler hurt = member(5);
	hurt.friendship = 70;
	PT_CHECK(medicine::effect(hurt, powder)->friendship == -5);
	hurt.friendship = 3;
	PT_CHECK(medicine::effect(hurt, powder)->friendship == -3);
	hurt.hp = kMaxHp;
	PT_CHECK(!medicine::effect(hurt, powder));
}

// The harness's cases: an Ether's 10 for the move picked, a Max Ether's all, an Elixir's 10 for each; none at full PP.
void powerPoints() {
	const auto restorer = [](std::uint8_t kind, std::uint8_t points) {
		formats::item::Item out = record(0, 0, false, 0);
		out.partyParameters[medicine::kHpKinds] = kind;
		out.partyParameters[medicine::kPpAmount] = points;
		return out;
	};
	const formats::item::Item ether = restorer(medicine::kOnePp, 10), maxEther = restorer(medicine::kOnePp, medicine::kAllPp),
							  elixir = restorer(medicine::kEveryPp, 10);
	PT_CHECK(medicine::played(ether) && medicine::picksMove(ether) && !medicine::picksMove(elixir));
	sim::battle::Battler b = member(kMaxHp);
	b.moves = {33, 110, 0, 0};
	b.pp = {5, 3, 0, 0};
	using Pp = std::array<std::uint8_t, medicine::kMoves>;
	const Pp full{35, 40, 0, 0};
	const auto after = [&](const formats::item::Item &item, std::uint8_t slot) {
		const auto got = medicine::effect(b, item, {full, slot});
		return got ? got->pp : Pp{};
	};
	PT_CHECK((after(ether, 0) == Pp{15, 3, 0, 0}) && (after(ether, 1) == Pp{5, 13, 0, 0}));
	PT_CHECK((after(maxEther, 0) == Pp{35, 3, 0, 0}) && (after(elixir, 0) == Pp{15, 13, 0, 0}));
	b.pp = {35, 39, 0, 0};
	PT_CHECK(!medicine::effect(b, ether, {full, 0}) && (after(elixir, 0) == Pp{35, 40, 0, 0}));
	b.pp = full;
	PT_CHECK(!medicine::effect(b, elixir, {full, 0}) && !medicine::effect(b, ether, {full, 3}));
	b.pp = {3, 40, 0, 0};
	b.ppUps = {2, 1, 0, 0};
	PT_CHECK((after(maxEther, 0) == Pp{49, 40, 0, 0}) && (after(elixir, 0) == Pp{13, 48, 0, 0}));
}

// PP Up and PP Max (menu_bag_items.py): the PP rise by what the most PP do; none at three, for an empty slot or for a
// move of 1 PP.
void ppUps() {
	using Four = std::array<std::uint8_t, medicine::kMoves>;
	const auto raiser = [](std::uint8_t kind) {
		formats::item::Item out = record(0, 0, false, 0);
		out.partyParameters[medicine::kPpUpKinds] = kind;
		return out;
	};
	const formats::item::Item up = raiser(medicine::kPpUp), most = raiser(medicine::kPpMax);
	PT_CHECK(medicine::played(up) && medicine::played(most) && medicine::picksMove(up) && medicine::picksMove(most));
	struct Case {
		const formats::item::Item &item;
		std::uint8_t base, pp, ups, ppAfter, upsAfter;
	};
	for (const Case &c : {Case{up, 35, 35, 0, 42, 1}, Case{up, 35, 3, 0, 10, 1}, Case{up, 35, 10, 2, 17, 3},
						  Case{up, 5, 2, 0, 3, 1}, Case{most, 35, 3, 0, 24, 3}, Case{most, 30, 7, 2, 13, 3}}) {
		sim::battle::Battler b = member(kMaxHp);
		b.moves = {33, 110, 0, 0};
		b.pp = {c.pp, 40, 0, 0};
		b.ppUps = {c.ups, 1, 0, 0};
		const auto got = medicine::effect(b, c.item, {Four{c.base, 40, 0, 0}, 0});
		PT_CHECK(got && got->pp == (Four{c.ppAfter, 40, 0, 0}) && got->ppUps == (Four{c.upsAfter, 1, 0, 0}));
	}
	sim::battle::Battler b = member(kMaxHp);
	b.moves = {33, 166, 0, 0};
	b.pp = {3, 1, 0, 0};
	b.ppUps = {3, 0, 0, 0};
	const Four base{35, 1, 0, 0};
	for (std::uint8_t slot = 0; slot < 3; ++slot) {
		PT_CHECK(!medicine::effect(b, up, {base, slot}) && !medicine::effect(b, most, {base, slot}));
	}
}

// Only cures, revives, HP, effort values and PP are played: levels and the other fields' uses are not.
void played() {
	PT_CHECK(medicine::played(potion) && medicine::played(revive) && medicine::played(fullRestore));
	formats::item::Item other = record(0, 0, false, 0), ash = record(0, medicine::kRevives | medicine::kWholeParty, true, medicine::kAllHp);
	other.partyParameters[4] = 0x10;
	PT_CHECK(!medicine::played(other) && medicine::played(ash) && medicine::wholeParty(ash) && !medicine::wholeParty(revive));
	formats::item::Item notField = potion;
	notField.fieldUse = 0;
	PT_CHECK(!medicine::played(notField));
}

}  // namespace

int main() {
	effects();
	efforts();
	powerPoints();
	ppUps();
	played();
	return pt::test::finish("medicine_test");
}
