#include "sim/daily.h"

#include <algorithm>
#include <array>
#include <optional>

#include "sim/clock.h"

namespace pt::sim::daily {
namespace {

constexpr std::uint16_t kCountdown = 0x403B, kLottery = 0x403C, kDaily = 0x4041, kPick = 0x404E, kFifth = 0x405A;
constexpr std::uint32_t kGroupStep = 0x6C078965u;
constexpr std::uint32_t kLotteryMul = 0x41C64E6Du, kLotteryAdd = 0x3039u;
constexpr std::size_t kTodaysGroup = 1;  // the record whose number is today's

// 0x404E's pick: which of the three rows, by how many of the 20 flags are set.
constexpr std::uint16_t kPickFlags = 0x997, kPickFlagCount = 20;
constexpr std::array<std::uint16_t, 2> kPickCleared{0x9AB, 0x9AC};
constexpr std::array<std::uint16_t, 2> kPickZones{457, 464};  // here the pick is left as it is, with no draw
constexpr std::uint16_t kNoPick = 0xFF, kFifths = 5;
struct PickRow {
	std::uint16_t flags, chance, kinds;  // from this many flags; a draw mod 100 up to this picks; one of so many
};
constexpr std::array kPickRows{PickRow{12, 90, 15}, PickRow{8, 75, 12}, PickRow{0, 25, 4}};

// The flags two draws each clear, so that who or what they hide is there again.
struct Return {
	std::uint16_t zone, flag;  // not cleared with the player in `zone`
};
constexpr std::array kReturns{Return{291, 0x30E}, Return{292, 0x30F}, Return{293, 0x310}, Return{293, 0x311}};
constexpr std::array<std::uint16_t, 6> kOthers{0x314, 0x315, 0x3B5, 0x3B6, 0x3B7, 0x3B8};
constexpr std::uint16_t kOthersNotIn = 256;  // here these two draws are not made
constexpr int kDrawsEach = 2;

// Writes variables and clears flags, keeping the first refusal.
class Writer {
public:
	explicit Writer(script::ScriptState &s) : s_(s) {}
	void variable(std::uint16_t id, std::uint16_t value) { keep(script::setVariable(s_, id, value)); }
	void clear(std::uint16_t flag) { keep(script::setFlag(s_, flag, false)); }
	[[nodiscard]] script::Result<void> result() const { return result_; }

private:
	void keep(script::Result<void> r) {
		if (result_ && !r) {
			result_ = std::move(r);
		}
	}
	script::ScriptState &s_;
	script::Result<void> result_{};
};

int pickFlagsSet(const script::ScriptState &s) {
	int set = 0;
	for (std::uint16_t f = kPickFlags; f < kPickFlags + kPickFlagCount; ++f) {
		set += script::flag(s, f).value_or(false) ? 1 : 0;
	}
	return set;
}

void pick(const script::ScriptState &s, Writer &w, Lcg &field) {
	const int set = pickFlagsSet(s);
	const PickRow &row = *std::ranges::find_if(kPickRows, [&](const PickRow &r) { return set >= r.flags; });
	std::ranges::for_each(kPickCleared, [&](std::uint16_t f) { w.clear(f); });
	const bool picked = field.next() % 100 <= row.chance;
	w.variable(kPick, picked ? static_cast<std::uint16_t>(field.next() % row.kinds) : kNoPick);
	w.variable(kFifth, static_cast<std::uint16_t>(field.next() % kFifths));
}

void bringBack(Writer &w, Lcg &field, std::uint16_t zone) {
	for (int i = 0; i < kDrawsEach; ++i) {
		const Return &r = kReturns[field.next() % kReturns.size()];
		if (r.zone != zone) {
			w.clear(r.flag);
		}
	}
	if (zone == kOthersNotIn) {
		return;
	}
	for (int i = 0; i < kDrawsEach; ++i) {
		w.clear(kOthers[field.next() % kOthers.size()]);
	}
}

}  // namespace

script::Result<void> pass(script::ScriptState &scripts, Lcg &field, std::uint16_t zone, std::uint32_t days,
						  const script::TowerPoints &savedPoints) {
	auto countdown = script::variable(scripts, kCountdown);
	if (!countdown) {
		return std::unexpected(countdown.error());
	}
	Writer w(scripts);
	for (std::uint16_t f = clock::kFirstDailyFlag; f <= clock::kLastDailyFlag; ++f) {
		w.clear(f);
	}
	if (!scripts.groups) {
		scripts.groups = script::newGroupRecords();
	}
	for (script::GroupRecord &g : *scripts.groups) {
		for (std::uint32_t d = 0; d < days; ++d) {
			g.word = g.word * kGroupStep + 1u;
		}
	}
	const std::uint32_t today = (*scripts.groups)[kTodaysGroup].word;
	scripts.dayNumber = today;
	script::TowerPoints points = scripts.towerPoints.value_or(savedPoints);
	const std::uint32_t towerSeed = script::towerDayStep(today);
	for (std::size_t i = 0; i < sizeof towerSeed; ++i) {
		points[script::kPointsDaySeed + i] = static_cast<std::uint8_t>(towerSeed >> 8 * i);
	}
	scripts.towerPoints = points;
	w.variable(kCountdown, static_cast<std::uint16_t>(*countdown - std::min<std::uint32_t>(*countdown, days)));
	// Only the high half, into the first of the pair: 0x403D keeps its value, as after 592.
	w.variable(kLottery, static_cast<std::uint16_t>((today * kLotteryMul + kLotteryAdd) >> 16));
	w.variable(kDaily, static_cast<std::uint16_t>(field.next() % 98 + 2));
	if (std::ranges::find(kPickZones, zone) == kPickZones.end()) {
		pick(scripts, w, field);
	}
	bringBack(w, field, zone);
	return w.result();
}

}  // namespace pt::sim::daily
