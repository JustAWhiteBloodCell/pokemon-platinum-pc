// The Battle Castle's part of the Frontier's state (frontier-castle.md): its work block and the CP window.

#include <algorithm>

#include "script/state_parts.h"

namespace pt::script::state_parts {

void putMember(std::vector<std::uint8_t> &out, const FacilityMember &p) {
	for (const std::uint16_t v : {p.species, p.hp, p.maxHp, p.item}) {
		put(out, v, 2);
	}
	for (const std::uint8_t v : {p.form, p.level, p.ability}) {
		put(out, v, 1);
	}
	put(out, p.status, 4);
	put(out, p.egg ? 1 : 0, 1);
	for (std::size_t k = 0; k < kTowerMoves; ++k) {
		put(out, p.moves[k], 2);
		put(out, p.pp[k], 1);
		put(out, p.maxPp[k], 1);
	}
}

bool getMember(Reader &r, FacilityMember &p) {
	for (std::uint16_t *v : {&p.species, &p.hp, &p.maxHp, &p.item}) {
		*v = static_cast<std::uint16_t>(r.get(2));
	}
	for (std::uint8_t *v : {&p.form, &p.level, &p.ability}) {
		*v = static_cast<std::uint8_t>(r.get(1));
	}
	p.status = static_cast<std::uint32_t>(r.get(4));
	const auto egg = r.get(1);
	p.egg = egg == 1;
	for (std::size_t k = 0; k < kTowerMoves; ++k) {
		p.moves[k] = static_cast<std::uint16_t>(r.get(2));
		p.pp[k] = static_cast<std::uint8_t>(r.get(1));
		p.maxPp[k] = static_cast<std::uint8_t>(r.get(1));
	}
	return egg <= 1;
}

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
	for (const FacilityMember &p : w.party) {
		putMember(out, p);
	}
	for (const auto &pp : w.ppBefore) {
		for (const std::uint8_t v : pp) {
			put(out, v, 1);
		}
	}
	for (std::size_t k = 0; k < frontier::kCastleTeam; ++k) {
		for (const bool b : {w.looks.checked[k], w.looks.summary[k], w.looks.moves[k]}) {
			put(out, b ? 1 : 0, 1);
		}
		put(out, static_cast<std::uint8_t>(w.looks.level[k]), 1);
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
	bool members = true;
	for (FacilityMember &p : w.party) {
		members = getMember(r, p) && members;
	}
	for (auto &pp : w.ppBefore) {
		for (std::uint8_t &v : pp) {
			v = static_cast<std::uint8_t>(r.get(1));
		}
	}
	constexpr std::uint64_t kLevels = 3;
	std::uint64_t levels = 0;
	for (std::size_t k = 0; k < frontier::kCastleTeam; ++k) {
		for (bool *b : {&w.looks.checked[k], &w.looks.summary[k], &w.looks.moves[k]}) {
			const auto v = r.get(1);
			flags |= v;
			*b = v == 1;
		}
		const auto level = r.get(1);
		levels = std::max(levels, level);
		w.looks.level[k] = static_cast<frontier::FoeLevel>(level);
	}
	if (shown > 1 || has > 1 || flags > 1 || !members || levels >= kLevels ||
		(has == 0 && w != frontier::CastleWork{}) ||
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
