// A move a level brings to a member that knows four: the player's answer (battle.md, A fifth move).

#include <algorithm>
#include <format>
#include <utility>

#include "sim/battle/party.h"
#include "sim/wild_internal.h"

namespace pt::sim::wild {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

// The battler `member` is out as, or null.
battle::Battler *outAs(State &state, std::uint8_t member) {
	if (state.battle && member == state.fighting) {
		return &state.battle->battlers[0];
	}
	if (state.doubles) {
		const std::size_t players = state.doubles->multi ? 1 : 2;  // a multi battle's battler 2 is the partner's
		for (std::size_t k = 0; k < players; ++k) {
			if (state.doublesMembers[k] == member) {
				return &state.doubles->battlers[2 * k];
			}
		}
	}
	return nullptr;
}

void put(battle::Battler &b, std::size_t slot, std::uint16_t move, std::uint8_t pp) {
	b.moves[slot] = move;
	b.pp[slot] = pp;
}

}  // namespace

void asksFor(State &state, std::uint8_t member, const battle::Gain &gain) {
	// Two foes that fall in one turn: the first's place goes on through the second's levels.
	if (gain.waits && !std::ranges::contains(state.learning, member, &Learning::member)) {
		state.learning.push_back({member, *gain.waits});
	}
}

std::optional<std::uint16_t> moveWaiting(const State &state, const battle::Data &data) {
	if (state.learning.empty() || state.learning.front().member >= state.party.size()) {
		return std::nullopt;
	}
	const auto [member, place] = state.learning.front();
	const std::uint16_t species = state.party[member].species;
	if (species >= data.learnsets.size() || place.entry >= data.learnsets[species].size()) {
		return std::nullopt;
	}
	const std::uint16_t move = data.learnsets[species][place.entry].move;
	return move < data.moves.size() ? std::optional(move) : std::nullopt;
}

Result<void> learn(State &state, const battle::Data &data, std::optional<std::uint8_t> slot) {
	const std::optional<std::uint16_t> move = moveWaiting(state, data);
	if (!move) {
		return fail("wild: no move waits for an answer");
	}
	State next = state;
	auto [member, place] = next.learning.front();
	battle::Battler &entry = next.party[member];
	if (slot && *slot >= entry.moves.size()) {
		return fail(std::format("wild: move {} cannot take slot {}", *move, *slot));
	}
	battle::Battler *out = outAs(next, member);
	if (slot) {
		const std::uint8_t pp = data.moves[*move].pp;
		put(entry, *slot, *move, pp);
		if (out != nullptr && (out->counters & battle::kMimickedFirst << *slot) == 0) {
			put(*out, *slot, *move, pp);
		}
	}
	// A double battle's entry takes its level back at the end only.
	battle::Battler known = entry;
	known.level = out != nullptr ? out->level : entry.level;
	++place.entry;
	std::vector<battle::Learnt> learnt;
	auto waits = battle::learnMoves(known, place, data, learnt);
	if (!waits) {
		return std::unexpected(waits.error());
	}
	next.learning.erase(next.learning.begin());
	if (*waits) {
		next.learning.insert(next.learning.begin(), {member, **waits});
	}
	state = std::move(next);
	return {};
}

}  // namespace pt::sim::wild
