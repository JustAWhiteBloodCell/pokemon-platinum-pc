#!/usr/bin/env python3
"""A move's frames with the battle scene ON and OFF (docs/design/battle-view.md, Battle scene).

	run.sh view_battle_scene.py ROM on|off

From two-wild-interp.dst, command 229 starts a battle with trainer 195, the save's party kept and the options word's
bit 7 (scene) cleared for on or set for off. At the first command menu the battle generator is pinned, and the player
touches FIGHT (128, 95) and the first move, Tackle (64, 45). Prints, by frame from the touch, each message fetched
(0x0200B1EC: bank handle, entry) and each change of the two battlers' HP. Interpreter; about a minute. Prints numbers
only."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE, STATES  # noqa: E402
from battle_turns import HP, u16  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import patched, words  # noqa: E402

BLOCK0 = 0x0227E1B0
PARTY_SECTION, PARTY_BYTES = 0x98, 0x598
OPTIONS = BLOCK0 + 0x64
SCENE_OFF_BIT = 0x80
MESSAGE_FETCH = 0x0200B1EC
WHAT_WILL = 921  # the command menu's line, bank 368
TRAINER = 195
FIGHT, FIRST_MOVE = (128, 95), (64, 45)
MENU_SETTLES = 400  # frames from the menu's line to its buttons taking touches


def main() -> int:
	if len(sys.argv) != 3 or sys.argv[2] not in ("on", "off"):
		print(__doc__)
		return 2
	off = sys.argv[2] == "off"
	n = Nds(sys.argv[1], jit=False)
	n.load(STATES / "two-wild-interp.dst")
	party = bytes(n.read(BLOCK0 + PARTY_SECTION, PARTY_BYTES))

	def before(m: Nds) -> None:
		m.write(BLOCK0 + PARTY_SECTION, party)
		word = m.u16(OPTIONS)
		m.write(OPTIONS, u16(word | SCENE_OFF_BIT if off else word & ~SCENE_OFF_BIT))

	patched(n, words(229, TRAINER, 0, 0), before=before)
	log: list[tuple[int, int, int]] = []
	n.hook("exec", MESSAGE_FETCH, lambda a, s: log.append((n.frame, n.register("r0"), n.register("r1"))))
	for _ in range(6000):
		n.run(1)
		if any(entry == WHAT_WILL for _, _, entry in log):
			break
	n.run(MENU_SETTLES)
	n.w32(BATTLE_RNG, 0x12345678)
	for x, y in (FIGHT, FIRST_MOVE):
		n.touch(x, y)
		n.run(6)
		n.touch(None)
		n.run(40)
	start = n.frame - 46
	hp = (n.u16(BATTLERS + HP), n.u16(BATTLERS + BATTLER_SIZE + HP))
	print("hp", 0, *hp)
	for _ in range(1500):
		n.run(1)
		now = (n.u16(BATTLERS + HP), n.u16(BATTLERS + BATTLER_SIZE + HP))
		if now != hp:
			hp = now
			print("hp", n.frame - start, *hp)
	for f, bank, entry in log:
		if f >= start:
			print("line", f - start, f"{bank:#x}", entry)
	return 0


if __name__ == "__main__":
	sys.exit(main())
