// The Battle Tower's field command 477: what the engine does for each case it plays (docs/design/script-runner.md).
// What each case does, with its evidence, is in script-commands/400-499.md (Command 477).

#include <algorithm>
#include <format>

#include "script/command_parts.h"
#include "script/tower.h"

namespace pt::script {

namespace {

// Flag 0x966: set with the return point case 5 writes, cleared by case 6.
constexpr std::uint16_t kTowerReturnFlag = 0x966;
// The challenge record (save section 23 + 0x8E0): its first byte's bits, and where the rest is.
constexpr std::uint8_t kSavedBit = 0x02, kModeShift = 2, kModeBits = 7, kPartnerShift = 5, kPartnerBits = 7;
constexpr std::size_t kRecordBattle = 2, kRecordSlots = 8, kRecordTrainers = 0xC, kRecordRandom = 0x28;
// The points record (+ 0x954): the flags at + 8 (bit 8 + mode: a streak runs) and the modes' counters at + 0xA.
constexpr std::size_t kPointsFlags = 8, kPointsCounters = 0xA;
constexpr unsigned kStreakRunsBit = 8;
// The modes 475 plays: 5 has no counter and 6 (Wi-Fi, `guess`) keeps its streak in a record past the hundred.
constexpr std::uint8_t kNoCounterMode = 5, kWifiMode = 6;
constexpr std::uint8_t kPartnerMode = 2;

// 474: the work block is forgotten (the game stops on a link error if one was there).
Result<Flow> onForgetTower(Machine &m) {
	m.state().tower.reset();
	return Flow::Continue;
}

// 475 (value A, value B): a work block for a new challenge in mode B (A 0), or for the one the challenge record keeps
// (A 1); either way the record is marked not saved, and the block gets the player's gender and, when a streak runs in
// the mode, the streak and the mode's counter (tools/harness/script_tower_work.py).
Result<Flow> onMakeTower(Machine &m) {
	auto v = values<2>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	const auto [resume, given] = *v;
	ScriptState &s = m.state();
	std::array<std::uint8_t, kTowerChallengeBytes> &record = s.towerChallenge;
	TowerWork w;
	if (resume == 0) {
		w.mode = static_cast<std::uint8_t>(given);
		record = {};
		record[0] = static_cast<std::uint8_t>((given & kModeBits) << kModeShift);
	} else {
		w.mode = static_cast<std::uint8_t>(record[0] >> kModeShift & kModeBits);
		w.battle = record[kRecordBattle];
		w.won = static_cast<std::uint8_t>(w.battle - 1);
		std::copy_n(record.begin() + kRecordSlots, kTowerSlots, w.slots.begin());
		for (std::size_t i = 0; i < kTowerTrainers; ++i) {
			w.trainers[i] = rom::le16(record, kRecordTrainers + 2 * i);
		}
		w.random = rom::le32(record, kRecordRandom);
		if (w.mode == kPartnerMode) {
			w.flags = static_cast<std::uint8_t>((record[0] >> kPartnerShift & kPartnerBits) << kPartnerShift);
		}
	}
	if (resume == 0 && given > kWifiMode) {
		return fail(std::format("475: no mode {}", given));
	}
	if (w.mode == kWifiMode) {
		return fail("475: the Wi-Fi mode is not played");
	}
	w.partySize = towerPartySize(w.mode);
	if (resume == 0) {
		w.trainers.fill(kNoTowerTrainer);
	}
	record[0] = static_cast<std::uint8_t>(record[0] & ~kSavedBit);
	w.gender = s.gender;
	if (w.mode != kNoCounterMode) {
		const auto &points = m.input().towerPoints;
		const auto &records = m.input().frontierRecords;
		if (!points || !records) {
			return fail("475 needs the Tower's points record and the Frontier's records");
		}
		if ((rom::le16(*points, kPointsFlags) >> (kStreakRunsBit + w.mode) & 1) != 0) {
			w.streak = (*records)[2 * std::size_t{w.mode} + 1];
		}
		w.setsPlayed = rom::le16(*points, kPointsCounters + 2 * std::size_t{w.mode});
	}
	s.tower = w;
	return Flow::Continue;
}

// 476: the work block is freed.
Result<Flow> onFreeTower(Machine &m) {
	m.state().tower.reset();
	return Flow::Continue;
}

// 477 (raw u16 S, value V, variable R): case S of the Tower's command. The engine keeps no work block yet, so case 100
// gives 1; the cases the game leaves empty give 0 (the game's link-error check does nothing outside a link); a
// case that needs the work block fails.
Result<Flow> onTower(Machine &m) {
	auto which = m.u16();
	auto given = which ? values<1>(m) : std::unexpected(which.error());
	auto out = given ? m.u16() : std::unexpected(given.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto setOut = [&](std::uint16_t v) -> Result<Flow> {
		auto set = setVariable(m.state(), *out, v);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
	const auto value = (*given)[0];
	std::optional<TowerWork> &tower = m.state().tower;
	switch (static_cast<TowerCase>(*which)) {
	case TowerCase::NoBlock:
		return setOut(tower ? 0 : 1);
	case TowerCase::SaveReturn: {
		if (!m.input().zone || !m.input().playerAt) {
			return fail("477 5 needs the zone and the player's tile");
		}
		m.state().returnPoint = ReturnPoint{*m.input().zone, kNoReturnWarp, (*m.input().playerAt)[0],
											(*m.input().playerAt)[1], 0};
		auto set = setFlag(m.state(), kTowerReturnFlag, true);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	case TowerCase::ClearReturn: {
		auto set = setFlag(m.state(), kTowerReturnFlag, false);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	default:
		break;
	}
	if (towerCaseEmpty(*which)) {
		return setOut(0);
	}
	if (!tower) {
		return fail(std::format("477 case {:#x} needs the Tower's work block, which 475 makes", *which));
	}
	constexpr std::uint8_t kPrintShift = 1, kPrintBits = 3, kPartnerKeep = 0x1F;
	switch (static_cast<TowerCase>(*which)) {
	case TowerCase::Mode:
		return setOut(tower->mode);
	case TowerCase::Print:
		return setOut(tower->flags >> kPrintShift & kPrintBits);
	case TowerCase::SetPartner:
		tower->flags = static_cast<std::uint8_t>((tower->flags & kPartnerKeep) | (value & kPartnerBits) << kPartnerShift);
		return Flow::Continue;
	case TowerCase::Partner:
		return setOut(tower->flags >> kPartnerShift & kPartnerBits);
	case TowerCase::Slot:
		if (value >= kTowerSlots) {
			return fail(std::format("477 53: no party slot {}", value));
		}
		return setOut(tower->slots[value]);
	case TowerCase::ClearLink:
		return Flow::Continue;
	default:
		break;
	}
	return fail(std::format("477 case {:#x} needs the Tower's work block, which is not made", *which));
}

}  // namespace

void addTowerCommands(Commands &c) {
	c.set(Command::Tower, onTower);
	c.set(Command::ForgetTower, onForgetTower);
	c.set(Command::MakeTower, onMakeTower);
	c.set(Command::FreeTower, onFreeTower);
}

}  // namespace pt::script
