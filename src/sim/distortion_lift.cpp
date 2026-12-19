#include <algorithm>
#include <cstdlib>
#include <format>
#include <string>
#include <utility>

#include "sim/distortion.h"

// The Distortion World's lifts between zones (docs/design/distortion-world.md, Lifts).
namespace pt::sim::distortion {
namespace {

std::unexpected<rom::Error> fail(std::string message) {
	return std::unexpected(rom::Error{std::move(message)});
}


// The other end of a lift: the lift with its link in another zone.
std::optional<std::pair<std::uint16_t, const Lift *>> otherEnd(const Tables &tables, std::uint16_t zone,
															   const Lift &lift) {
	for (const auto &[number, list] : tables.lifts) {
		if (number == zone) {
			continue;
		}
		const auto end = std::ranges::find(list, lift.link, &Lift::link);
		if (end != list.end()) {
			return std::pair{number, &*end};
		}
	}
	return std::nullopt;
}

// The steps of a ride's move: the move over the speed (rides move in y only; parseLifts refuses others).
std::uint16_t stepsOf(const RideRow &row) {
	if (row.speed[1] == 0) {
		return 0;
	}
	return static_cast<std::uint16_t>(std::abs(row.move.y) * FieldWorld::kTileUnits / std::abs(row.speed[1]));
}

}  // namespace

bool placed(const Lift &lift, const State &state) {
	return lift.when == kLiftAlways || (lift.when < kLiftBits && (state.liftBits >> lift.when & 1u) != 0);
}

Result<bool> rideLift(const Tables &tables, std::uint16_t number, const Zone &zone, FieldState &field, State &state,
					  const script::ScriptState &) {
	const auto list = tables.lifts.find(number);
	if (list == tables.lifts.end()) {
		return false;
	}
	const Tile at = tileOf(zone, field);
	for (std::size_t i = 0; i < list->second.size(); ++i) {
		const Lift &l = list->second[i];
		if (l.kind == LiftKind::Platform || l.at.x != at.x || l.at.z != at.z) {
			continue;
		}
		if (placed(l, state)) {
			state.ride = Ride{number, static_cast<std::uint8_t>(i), 0, l.row};
			const auto keyed = std::ranges::find(kKeyBits, l.row, &KeyBits::key);
			if (keyed != kKeyBits.end()) {
				state.liftBits = static_cast<std::uint16_t>((state.liftBits | keyed->sets) & ~keyed->clears);
			}
			field.y = (l.at.y - zone.origin.y) * FieldWorld::kTileUnits;
			return true;
		}
	}
	return false;
}

Result<void> rideFrame(const Tables &tables, FieldState &field, State &state) {
	Ride &r = *state.ride;
	const auto list = tables.lifts.find(r.zone);
	if (list == tables.lifts.end() || r.lift >= list->second.size()) {
		return fail(std::format("distortion: no lift {} in zone {}", r.lift, r.zone));
	}
	const Lift &lift = list->second[r.lift];
	if (r.row >= tables.rides.size()) {
		return fail(std::format("distortion: no ride row {}", r.row));
	}
	if (lift.row >= tables.rides.size()) {
		return fail(std::format("distortion: lift {} of zone {} has no ride row {}", r.lift, r.zone, lift.row));
	}
	const RideRow &row = tables.rides[r.row];
	const bool last = row.word == kBitsWord;
	if (!last && row.word >= tables.rides.size()) {
		return fail(std::format("distortion: ride row {} goes on with no row {}", r.row, row.word));
	}
	const std::uint16_t steps = stepsOf(row);
	++r.frame;
	if (r.frame < kRideStart || (r.frame - kRideStart) % kRideEvery != 0) {
		// The zone changes on the frame after the step past half the last row's move.
		const auto done = r.frame < kRideStart ? 0 : (r.frame - kRideStart) / kRideEvery + 1;
		if (last && r.frame > kRideStart && done == steps / 2 + 1 && field.zone == r.zone) {
			const auto end = otherEnd(tables, r.zone, lift);
			const auto from = tables.zones.find(r.zone);
			const auto to = end ? tables.zones.find(end->first) : tables.zones.end();
			if (from == tables.zones.end() || to == tables.zones.end()) {
				return fail(std::format("distortion: lift {} of zone {} leads nowhere", r.lift, r.zone));
			}
			field.zone = end->first;
			// The bits are the lift's own row's, the first of a chain (576's row 8 sets 5; row 9 names none).
			const RideRow &first = tables.rides.at(lift.row);
			const auto bit = [](std::uint16_t b) { return b < kLiftBits ? 1u << b : 0u; };
			state.liftBits = static_cast<std::uint16_t>((state.liftBits | bit(first.sets)) & ~bit(first.clears));
			field.x += from->second.origin.x - to->second.origin.x;
			field.z += from->second.origin.z - to->second.origin.z;
			field.y += (from->second.origin.y - to->second.origin.y) * FieldWorld::kTileUnits;
		}
		return {};
	}
	const std::uint16_t step = static_cast<std::uint16_t>((r.frame - kRideStart) / kRideEvery + 1);
	field.y += row.speed[1];  // 1/16 tiles as 20.12, the field's own units
	if (step >= steps && last) {
		if (r.row == kLoopRow) {
			state.liftBits = static_cast<std::uint16_t>(state.liftBits | 1u << kLoopBit);
		}
		state.ride.reset();
	} else if (step >= steps) {
		r.row = row.word;
		r.frame = kRideStart - 1;
	}
	return {};
}

}  // namespace pt::sim::distortion
