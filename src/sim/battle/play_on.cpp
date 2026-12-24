#include "sim/battle/play_on.h"

#include <array>
#include <utility>

namespace pt::sim::battle {

void playOnIn(Data &data, std::function<void(const std::string &)> note) {
	data.playOn.reset();
	auto plain = std::make_shared<Data>(data);
	for (formats::move::Move &m : plain->moves) {
		if (m.power > 0 && m.kind != raw(MoveKind::Status)) {
			m.effect = raw(Effect::PlainDamage);
			if (m.target != raw(Target::BothFoes) && m.target != raw(Target::AllOthers)) {
				m.target = raw(Target::Chosen);
			}
		} else {
			m.effect = raw(Effect::Splash);
			m.target = raw(Target::User);
		}
	}
	for (auto &hold : plain->holds) {
		hold = {};
	}
	plain->playOn = std::make_shared<const PlayOn>(PlayOn{.plain = nullptr, .note = note});
	data.playOn = std::make_shared<const PlayOn>(PlayOn{.plain = std::move(plain), .note = std::move(note)});
}

bool past(const Data &data, const Error &error) {
	if (!data.playOn) {
		return false;
	}
	if (data.playOn->note) {
		data.playOn->note(error.message);
	}
	return true;
}

Result<void> unmeasured(const Data &data, std::string message) {
	Error error{std::move(message)};
	if (past(data, error)) {
		return {};
	}
	return std::unexpected(std::move(error));
}

Result<void> orLess(BattleState &state, Turn &turn, const Data &data, const Part &part,
                    const std::function<void()> &freed, const std::function<void()> &least) {
	if (!data.playOn || !data.playOn->plain) {
		return part(data);
	}
	const BattleState before = state;
	const Turn turnBefore = turn;
	const auto played = part(data);
	if (played || !past(data, played.error())) {
		return played;
	}
	for (const bool hushed : {false, true}) {
		state = before;
		turn = turnBefore;
		freed();
		if (hushed) {
			for (Battler &b : state.battlers) {
				b.ability = 0;
			}
		}
		if (part(*data.playOn->plain)) {
			for (std::size_t b = 0; hushed && b < state.battlers.size(); ++b) {
				state.battlers[b].ability = before.battlers[b].ability;
			}
			return {};
		}
	}
	state = before;
	turn = turnBefore;
	freed();
	least();
	return {};
}

}  // namespace pt::sim::battle
