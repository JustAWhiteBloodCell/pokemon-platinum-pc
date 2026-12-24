// The Battle Arcade's part of the Frontier's state (frontier-arcade.md): its work block.

#include "script/state_parts.h"

namespace pt::script::state_parts {

void putArcade(std::vector<std::uint8_t> &out, const frontier::State &f) {
	put(out, f.arcade ? 1 : 0, 1);
	const frontier::ArcadeWork w = f.arcade.value_or(frontier::ArcadeWork{});
	for (const std::uint8_t v : {w.mode, w.battle, w.panel, w.speed, w.score}) {
		put(out, v, 1);
	}
	for (const bool b : {w.random, w.announced, w.noEffect, w.won, w.setWon, w.playerCut, w.playerRaised,
						 w.foeSide.cut, w.foeSide.raised}) {
		put(out, b ? 1 : 0, 1);
	}
	for (const std::uint16_t v : {w.streak, w.setsCleared, w.condition, w.boardDraw}) {
		put(out, v, 2);
	}
	for (const std::uint8_t v : w.slots) {
		put(out, v, 1);
	}
	for (const auto *list : {&w.heldBefore, &w.foes, &w.foeSide.items}) {
		for (const std::uint16_t v : *list) {
			put(out, v, 2);
		}
	}
	for (const std::uint16_t v : w.trainers) {
		put(out, v, 2);
	}
	for (const TowerFoeMon &p : w.foeMons) {
		putMon(out, p);
	}
	for (const FacilityMember &p : w.party) {
		putMember(out, p);
	}
	for (const std::uint32_t v : w.foeSide.status) {
		put(out, v, 4);
	}
	put(out, f.arcadeBoard ? 1 : 0, 1);
	const frontier::ArcadeBoard board = f.arcadeBoard.value_or(frontier::ArcadeBoard{});
	for (const std::uint8_t v : board.cells) {
		put(out, v, 1);
	}
	for (const std::uint8_t v : {board.cursor, board.counter, board.stepFrames}) {
		put(out, v, 1);
	}
	put(out, board.random ? 1 : 0, 1);
	put(out, board.opening, 2);
	put(out, board.timer, 2);
}

Result<void> getArcade(Reader &r, frontier::State &f) {
	const auto has = r.get(1);
	frontier::ArcadeWork w;
	for (std::uint8_t *v : {&w.mode, &w.battle, &w.panel, &w.speed, &w.score}) {
		*v = static_cast<std::uint8_t>(r.get(1));
	}
	std::uint64_t flags = 0;
	for (bool *b : {&w.random, &w.announced, &w.noEffect, &w.won, &w.setWon, &w.playerCut, &w.playerRaised,
					&w.foeSide.cut, &w.foeSide.raised}) {
		const auto v = r.get(1);
		flags |= v;
		*b = v == 1;
	}
	for (std::uint16_t *v : {&w.streak, &w.setsCleared, &w.condition, &w.boardDraw}) {
		*v = static_cast<std::uint16_t>(r.get(2));
	}
	for (std::uint8_t &v : w.slots) {
		v = static_cast<std::uint8_t>(r.get(1));
	}
	for (auto *list : {&w.heldBefore, &w.foes, &w.foeSide.items}) {
		for (std::uint16_t &v : *list) {
			v = static_cast<std::uint16_t>(r.get(2));
		}
	}
	for (std::uint16_t &v : w.trainers) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	for (TowerFoeMon &p : w.foeMons) {
		getMon(r, p);
	}
	bool members = true;
	for (FacilityMember &p : w.party) {
		members = getMember(r, p) && members;
	}
	for (std::uint32_t &v : w.foeSide.status) {
		v = static_cast<std::uint32_t>(r.get(4));
	}
	const auto open = r.get(1);
	frontier::ArcadeBoard board;
	bool cells = true;
	for (std::uint8_t &v : board.cells) {
		v = static_cast<std::uint8_t>(r.get(1));
		cells = cells && v <= frontier::kNoPanel;
	}
	for (std::uint8_t *v : {&board.cursor, &board.counter, &board.stepFrames}) {
		*v = static_cast<std::uint8_t>(r.get(1));
	}
	const auto random = r.get(1);
	board.random = random == 1;
	board.opening = static_cast<std::uint16_t>(r.get(2));
	board.timer = static_cast<std::uint16_t>(r.get(2));
	if (open > has || random > 1 || !cells || board.cursor >= frontier::kBoardCells ||
		(open == 0 && board != frontier::ArcadeBoard{})) {
		return fail("the script state has a bad Battle Arcade board");
	}
	constexpr std::uint8_t kMostSpeed = 7, kSetBattles = 7;
	if (has > 1 || flags > 1 || !members || (has == 0 && w != frontier::ArcadeWork{}) || w.battle > kSetBattles ||
		w.panel > frontier::kNoPanel || w.speed > kMostSpeed) {
		return fail("the script state has a bad Battle Arcade block");
	}
	if (has == 1) {
		f.arcade = w;
	}
	if (open == 1) {
		f.arcadeBoard = board;
	}
	return {};
}

}  // namespace pt::script::state_parts
