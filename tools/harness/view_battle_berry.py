#!/usr/bin/env python3
"""A held berry's heal on the battle screen (docs/design/battle-view.md, Held items).

	run.sh view_battle_berry.py ROM self|hit [ITEM]

As view_battle_scene.py with the scene on: trainer 195's battle from two-wild-interp.dst. At the first command menu
the player's battler holds ITEM (158, Sitrus Berry, unless given) and its HP is set to half its maximum (self: the
berry heals after its own move) or one more (hit: for a foe's move that brings it to half).
The battle generator is pinned and the player uses its first move, Tackle. Prints, by frame from the touch, each
message fetched (bank handle, entry), each message printed, each sequence started, each change of the two battlers' HP and of the player's held item. Interpreter;
about a minute. Prints numbers only. With PT_BERRY_SHOTS set to a folder (in .harness/, never the repository) and
PT_BERRY_SHOT_FRAMES to frames from the touch, both screens are saved on those frames."""
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE, STATES  # noqa: E402
from battle_turns import HP, MAX_HP, u16  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import patched, words  # noqa: E402
from view_battle_scene import (BLOCK0, FIGHT, FIRST_MOVE, MENU_SETTLES, MESSAGE_FETCH, OPTIONS, PARTY_BYTES,  # noqa: E402
                               PARTY_SECTION, SCENE_OFF_BIT, TRAINER, WHAT_WILL)

SEQUENCE, PRINT = 0x02005748, 0x0201D738  # a sequence started (r0), a message printed to the box
ITEM = 0x78  # u16: the battler's held item (battle-moves.md, Held items)
SITRUS = 158
START_HP = {"self": 0, "hit": 1}  # over half the maximum


def main() -> int:
	if len(sys.argv) not in (3, 4) or sys.argv[2] not in START_HP:
		print(__doc__)
		return 2
	item = int(sys.argv[3]) if len(sys.argv) == 4 else SITRUS
	n = Nds(sys.argv[1], jit=False)
	n.load(STATES / "two-wild-interp.dst")
	party = bytes(n.read(BLOCK0 + PARTY_SECTION, PARTY_BYTES))

	def before(m: Nds) -> None:
		m.write(BLOCK0 + PARTY_SECTION, party)
		m.write(OPTIONS, u16(m.u16(OPTIONS) & ~SCENE_OFF_BIT))

	patched(n, words(229, TRAINER, 0, 0), before=before)
	log: list[tuple[int, int, int]] = []
	n.hook("exec", MESSAGE_FETCH, lambda a, s: log.append((n.frame, n.register("r0"), n.register("r1"))))
	events: list[tuple[int, str, int]] = []
	n.hook("exec", SEQUENCE, lambda a, s: events.append((n.frame, "sound", n.register("r0"))))
	n.hook("exec", PRINT, lambda a, s: events.append((n.frame, "print", 0)))
	for _ in range(6000):
		n.run(1)
		if any(entry == WHAT_WILL for _, _, entry in log):
			break
	n.run(MENU_SETTLES)
	full = n.u16(BATTLERS + MAX_HP)
	n.write(BATTLERS + ITEM, u16(item))
	n.write(BATTLERS + HP, u16(full // 2 + START_HP[sys.argv[2]]))
	n.w32(BATTLE_RNG, 0x12345678)
	for x, y in (FIGHT, FIRST_MOVE):
		n.touch(x, y)
		n.run(6)
		n.touch(None)
		n.run(40)
	start = n.frame - 46

	def seen() -> tuple:
		return n.u16(BATTLERS + HP), n.u16(BATTLERS + BATTLER_SIZE + HP), n.u16(BATTLERS + ITEM)

	now = seen()
	print("hp", 0, *now)
	shots = os.environ.get("PT_BERRY_SHOTS")
	shot_at = {int(f) for f in os.environ.get("PT_BERRY_SHOT_FRAMES", "").split(",") if f}
	for _ in range(1500):
		ahead = n.frame + 1 - start
		n.run(1, render=1 if shots and (ahead in shot_at or ahead + 1 in shot_at) else 0)
		if shots and n.frame - start in shot_at:
			n.screenshot(Path(shots) / f"berry-{n.frame - start:04d}.png", "both")
		if seen() != now:
			now = seen()
			print("hp", n.frame - start, *now)
	for f, bank, entry in log:
		if f >= start:
			print("line", f - start, f"{bank:#x}", entry)
	for f, kind, number in events:
		if f >= start:
			print(kind, f - start, number)
	return 0


if __name__ == "__main__":
	sys.exit(main())
