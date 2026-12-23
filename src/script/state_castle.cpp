// The Battle Castle's part of the Frontier's state (frontier-castle.md): its work block and the CP window.

#include "script/state_parts.h"

namespace pt::script::state_parts {

void putCastle(std::vector<std::uint8_t> &out, const frontier::State &f) {
	put(out, f.pointsShown ? 1 : 0, 1);
	put(out, f.castle ? 1 : 0, 1);
	const frontier::CastleWork w = f.castle.value_or(frontier::CastleWork{});
	for (const std::uint8_t v : {w.mode, w.battle}) {
		put(out, v, 1);
	}
	for (const bool b : {w.fainted, w.announced, w.won, w.setWon}) {
		put(out, b ? 1 : 0, 1);
	}
	for (const std::uint16_t v : {w.streak, w.setsCleared, w.pointsBefore}) {
		put(out, v, 2);
	}
	for (const std::uint8_t v : w.slots) {
		put(out, v, 1);
	}
	for (const std::uint16_t v : w.trainers) {
		put(out, v, 2);
	}
	for (const std::uint16_t v : w.foes) {
		put(out, v, 2);
	}
	for (const TowerFoeMon &p : w.foeMons) {
		putMon(out, p);
	}
}

Result<void> getCastle(Reader &r, frontier::State &f) {
	const auto shown = r.get(1), has = r.get(1);
	frontier::CastleWork w;
	w.mode = static_cast<std::uint8_t>(r.get(1));
	w.battle = static_cast<std::uint8_t>(r.get(1));
	std::uint64_t flags = 0;
	for (bool *b : {&w.fainted, &w.announced, &w.won, &w.setWon}) {
		const auto v = r.get(1);
		flags |= v;
		*b = v == 1;
	}
	for (std::uint16_t *v : {&w.streak, &w.setsCleared, &w.pointsBefore}) {
		*v = static_cast<std::uint16_t>(r.get(2));
	}
	for (std::uint8_t &v : w.slots) {
		v = static_cast<std::uint8_t>(r.get(1));
	}
	for (std::uint16_t &v : w.trainers) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	for (std::uint16_t &v : w.foes) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	for (TowerFoeMon &p : w.foeMons) {
		getMon(r, p);
	}
	if (shown > 1 || has > 1 || flags > 1 || (has == 0 && w != frontier::CastleWork{}) ||
		w.battle >= frontier::kCastleTrainers) {
		return fail("the script state has a bad Battle Castle block");
	}
	f.pointsShown = shown == 1;
	if (has == 1) {
		f.castle = w;
	}
	return {};
}

}  // namespace pt::script::state_parts
