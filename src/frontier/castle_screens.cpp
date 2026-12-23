#include "frontier/castle_screens.h"

#include <algorithm>
#include <array>
#include <format>

#include "frontier/engine.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

struct Price {
	std::uint16_t cost;
	std::uint16_t rank;  // the rank it needs
};
// By Heal (frontier-castle.md, The screens; `confirmed` but for the PP's cost, 8).
constexpr std::array<Price, 3> kHeals{{{10, 1}, {8, 2}, {12, 3}}};
// By CastleRank, the cost from rank 1 and from rank 2, and the rank the screen stops at.
struct RankStep {
	std::array<std::uint16_t, 2> cost;
	std::uint16_t top;
};
constexpr std::array<RankStep, 3> kRanks{{{{100, 100}, 3}, {{100, 150}, 3}, {{50, 50}, 2}}};
// By FoeAction.
constexpr std::array<Price, 5> kFoe{{{1, 1}, {1, 1}, {15, 1}, {2, 1}, {5, 2}}};
constexpr std::array<CastleRecord, 3> kRankRecord{CastleRecord::HealRank, CastleRecord::RentRank,
												  CastleRecord::InfoRank};

// The cost paid when the CP cover it; PointsShort when they do not.
script::Result<Bought> pay(script::ScriptState &s, const script::Input *in, std::uint8_t mode, std::uint16_t cost) {
	auto points = castleRecord(s, in, mode, CastleRecord::Points);
	if (!points) {
		return std::unexpected(points.error());
	}
	if (*points < cost) {
		return Bought::PointsShort;
	}
	if (auto spent = spendCastlePoints(s, in, mode, cost); !spent) {
		return std::unexpected(spent.error());
	}
	return Bought::Done;
}

}  // namespace

script::Result<Bought> castleHeal(script::ScriptState &s, const script::Input *in, CastleWork &w, std::size_t member,
								  Heal heal) {
	const auto kind = static_cast<std::size_t>(heal);
	if (member >= kCastleTeam || kind >= kHeals.size()) {
		return fail(std::format("the Castle's healing of copy {} by {}", member, kind));
	}
	auto rank = castleRecord(s, in, w.mode, CastleRecord::HealRank);
	if (!rank) {
		return std::unexpected(rank.error());
	}
	if (*rank < kHeals[kind].rank) {
		return Bought::RankLow;
	}
	script::FacilityMember &c = w.party[member];
	const bool hp = heal != Heal::Pp, pp = heal != Heal::Hp;
	if ((!hp || c.hp == c.maxHp) && (!pp || c.pp == c.maxPp)) {
		return Bought::NoEffect;
	}
	auto paid = pay(s, in, w.mode, kHeals[kind].cost);
	if (paid && *paid == Bought::Done) {
		c.hp = hp ? c.maxHp : c.hp;
		c.pp = pp ? c.maxPp : c.pp;
	}
	return paid;
}

script::Result<Bought> castleRankUp(script::ScriptState &s, const script::Input *in, std::uint8_t mode,
									CastleRank rank) {
	const auto which = static_cast<std::size_t>(rank);
	if (which >= kRanks.size()) {
		return fail(std::format("the Castle's rank {}", which));
	}
	auto now = castleRecord(s, in, mode, kRankRecord[which]);
	if (!now) {
		return std::unexpected(now.error());
	}
	if (*now >= kRanks[which].top) {
		return Bought::AtTop;
	}
	if (*now == 0) {
		return fail(std::format("the Castle's rank {} is 0", which));
	}
	auto paid = pay(s, in, mode, kRanks[which].cost[*now - 1u]);
	if (paid && *paid == Bought::Done) {
		(void)setCastleRecord(s, mode, kRankRecord[which], static_cast<std::uint16_t>(*now + 1));
	}
	return paid;
}

script::Result<Bought> castleFoeAction(script::ScriptState &s, const script::Input *in, CastleWork &w, std::size_t foe,
									   FoeAction action) {
	const auto kind = static_cast<std::size_t>(action);
	if (foe >= kCastleTeam || kind >= kFoe.size()) {
		return fail(std::format("the Castle's foe {} choice {}", foe, kind));
	}
	auto rank = castleRecord(s, in, w.mode, CastleRecord::InfoRank);
	if (!rank) {
		return std::unexpected(rank.error());
	}
	if (*rank < kFoe[kind].rank) {
		return Bought::RankLow;
	}
	CastleFoeLooks &l = w.looks;
	bool *seen = action == FoeAction::Check     ? &l.checked[foe]
				 : action == FoeAction::Summary ? &l.summary[foe]
				 : action == FoeAction::Moves   ? &l.moves[foe]
												: nullptr;
	if (seen != nullptr && *seen) {
		return Bought::Done;
	}
	const FoeLevel toward = action == FoeAction::Raise ? FoeLevel::Raised : FoeLevel::Lowered;
	if (seen == nullptr && l.level[foe] == toward) {
		return Bought::NoEffect;
	}
	auto paid = pay(s, in, w.mode, kFoe[kind].cost);
	if (!paid || *paid != Bought::Done) {
		return paid;
	}
	if (seen != nullptr) {
		*seen = true;
	} else {
		l.level[foe] = l.level[foe] == FoeLevel::Normal ? toward : FoeLevel::Normal;
	}
	return paid;
}

}  // namespace pt::frontier
