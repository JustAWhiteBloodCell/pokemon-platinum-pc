#!/usr/bin/env python3
"""Dry Skin (87) in whole turns (battle.md, Abilities), recorded as battle_turns.py records its cases, for the engine's
battle_turn_test to replay. Each case starts from ai-wild-interp.dst with the wild battler given Dry Skin:
- fire: the player's Ember (52) at it, also from a Mold Breaker (104) player;
- water: the player's Water Gun (55) at it, at 100 of 200 HP and at full;
- rain / sun: the wild one's only move Rain Dance (240) or Sunny Day (241), at 100 of 200 HP, the player using Growl
  (45), the sun for 3 turns (the fourth would faint it); and in rain at full HP.

	battle_dryskin.py record ROM [--out FILE] [--cases PREFIX]
	battle_dryskin.py compare ROM     record, then run build/check-sdk/battle_turn_test on the record

About a minute a case, several at once. Prints numbers and ids only."""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
from battle_turns import ABILITY, HP, LONG, WILD, Case, player_move, u16  # noqa: E402

DRY_SKIN, MOLD_BREAKER = 87, 104
EMBER, WATER_GUN, GROWL, RAIN_DANCE, SUNNY_DAY = 52, 55, 45, 240, 241
DRY = {**LONG, (1, ABILITY): bytes([DRY_SKIN])}
HURT = {(1, HP): u16(100)}


def wild_only(move: int) -> dict:
	return {(1, 0x0C): u16(move) + u16(0) + u16(0) + u16(0), (1, 0x2C): bytes([5, 0, 0, 0])}


def cases(base: int, name: str, edits: dict, count: int, turns: int = 4) -> dict:
	return {f"dryskin-{name}{k}": Case(WILD, (base + 0x4D5E6F7 * k) & 0xFFFFFFFF, None, turns, {**DRY, **edits})
	        for k in range(count)}


CASES = {
	**cases(0x9A000000, "fire", player_move(EMBER, 25), 4),
	**cases(0x9A100000, "firemold", {**player_move(EMBER, 25), (0, ABILITY): bytes([MOLD_BREAKER])}, 2),
	**cases(0x9A200000, "water", {**player_move(WATER_GUN, 25), **HURT}, 3),
	**cases(0x9A300000, "waterfull", player_move(WATER_GUN, 25), 2),
	**cases(0x9A400000, "rain", {**player_move(GROWL), **wild_only(RAIN_DANCE), **HURT}, 3),
	**cases(0x9A500000, "rainfull", {**player_move(GROWL), **wild_only(RAIN_DANCE)}, 1),
	**cases(0x9A600000, "sun", {**player_move(GROWL), **wild_only(SUNNY_DAY), **HURT}, 3, turns=3),
}


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("command", choices=["record", "compare", "case"])
	ap.add_argument("rom")
	ap.add_argument("name", nargs="?", choices=list(CASES))
	ap.add_argument("--out", type=Path, default=bt.ROOT / "build" / "battle_dryskin.txt")
	ap.add_argument("--cases", default="", help="only the cases whose names start with this")
	a = ap.parse_args()
	bt.CASES.clear()
	bt.CASES.update({n: c for n, c in CASES.items() if n.startswith(a.cases)})
	bt.__file__ = __file__   # record() starts this file for each case
	if a.command == "case":
		bt.run_case(a.rom, a.name, a.out)
		return 0
	if a.command == "record":
		return bt.record(a.rom, a.out)
	return bt.compare(a.rom, a.out)


if __name__ == "__main__":
	sys.exit(main())
