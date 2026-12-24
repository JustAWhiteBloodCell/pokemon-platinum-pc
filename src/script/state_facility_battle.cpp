// The Frontier's battle in its state (frontier-scripts.md, The Battle Tower's battle): 135's battle and its result.

#include <algorithm>

#include "script/state_parts.h"

namespace pt::script::state_parts {

namespace {

constexpr std::size_t kMembersLimit = 6;
constexpr std::uint64_t kNoResult = 0xFF;

void putMembers(std::vector<std::uint8_t> &out, const std::vector<FacilityMember> &members) {
	put(out, members.size(), 1);
	for (const FacilityMember &m : members) {
		putMember(out, m);
	}
}

bool getMembers(Reader &r, std::vector<FacilityMember> &members) {
	const auto count = r.get(1);
	if (count > kMembersLimit) {
		return false;
	}
	members.resize(count);
	return std::ranges::all_of(members, [&](FacilityMember &m) { return getMember(r, m); });
}

}  // namespace

void putFacilityBattle(std::vector<std::uint8_t> &out, const frontier::State &f) {
	put(out, f.battle ? 1 : 0, 1);
	const frontier::FacilityBattle b = f.battle.value_or(frontier::FacilityBattle{});
	put(out, b.aiFlags, 4);
	put(out, b.members.size(), 1);
	for (const std::uint8_t v : b.members) {
		put(out, v, 1);
	}
	put(out, b.foes.size(), 1);
	for (const TowerFoeMon &p : b.foes) {
		putMon(out, p);
	}
	putMembers(out, b.copies);
	put(out, b.foeLevels.size(), 1);
	for (const std::uint8_t v : b.foeLevels) {
		put(out, v, 1);
	}
	put(out, b.foeStatus.size(), 1);
	for (const std::uint32_t v : b.foeStatus) {
		put(out, v, 4);
	}
	for (const bool v : {b.membersCut, b.foesCut, b.swapped}) {
		put(out, v ? 1 : 0, 1);
	}
	put(out, b.membersRaised, 1);
	put(out, b.condition, 2);
	putMembers(out, f.fought.party);
	put(out, f.fought.foeItems.size(), 1);
	for (const std::uint16_t v : f.fought.foeItems) {
		put(out, v, 2);
	}
	put(out, f.fought.turns, 4);
	put(out, f.battleResult ? static_cast<std::uint8_t>(*f.battleResult) : kNoResult, 1);
}

Result<void> getFacilityBattle(Reader &r, frontier::State &f) {
	const auto has = r.get(1);
	frontier::FacilityBattle b;
	b.aiFlags = static_cast<std::uint32_t>(r.get(4));
	const auto members = r.get(1);
	if (has > 1 || members > kMembersLimit) {
		return fail("the script state has a bad Frontier battle");
	}
	for (std::uint64_t i = 0; i < members; ++i) {
		b.members.push_back(static_cast<std::uint8_t>(r.get(1)));
	}
	const auto foes = r.get(1);
	if (foes > kMembersLimit) {
		return fail("the script state has a bad Frontier battle");
	}
	b.foes.resize(foes);
	for (TowerFoeMon &p : b.foes) {
		getMon(r, p);
	}
	const bool copies = getMembers(r, b.copies);
	const auto levels = r.get(1);
	if (!copies || levels > kMembersLimit) {
		return fail("the script state has a bad Frontier battle");
	}
	for (std::uint64_t i = 0; i < levels; ++i) {
		b.foeLevels.push_back(static_cast<std::uint8_t>(r.get(1)));
	}
	const auto statuses = r.get(1);
	if (statuses > kMembersLimit) {
		return fail("the script state has a bad Frontier battle");
	}
	for (std::uint64_t i = 0; i < statuses; ++i) {
		b.foeStatus.push_back(static_cast<std::uint32_t>(r.get(4)));
	}
	std::uint64_t flags = 0;
	for (bool *v : {&b.membersCut, &b.foesCut, &b.swapped}) {
		const auto flag = r.get(1);
		flags |= flag;
		*v = flag == 1;
	}
	b.membersRaised = static_cast<std::uint8_t>(r.get(1));
	b.condition = static_cast<std::uint16_t>(r.get(2));
	const bool fought = getMembers(r, f.fought.party);
	const auto items = r.get(1);
	if (flags > 1 || !fought || items > kMembersLimit) {
		return fail("the script state has bad copies of a Frontier battle");
	}
	for (std::uint64_t i = 0; i < items; ++i) {
		f.fought.foeItems.push_back(static_cast<std::uint16_t>(r.get(2)));
	}
	f.fought.turns = static_cast<std::uint32_t>(r.get(4));
	const auto result = r.get(1);
	if (result != kNoResult && result > static_cast<std::uint8_t>(frontier::BattleResult::Won)) {
		return fail("the script state has a bad Frontier battle result");
	}
	if (has == 1) {
		f.battle = std::move(b);
	}
	if (result != kNoResult) {
		f.battleResult = static_cast<frontier::BattleResult>(result);
	}
	return {};
}

}  // namespace pt::script::state_parts
