#!/usr/bin/env python3
"""A TM taught from the field bag and the member's friendship (docs/design/field-menus.md, TMs and HMs), from
`grass-jit.dst`. The TM pocket (block 0 + 0x630 + 0x35C, saves.md) holds TM 06 (Toxic, item 333) alone; party entry
0's friendship is set to the case's value. The bag opens from the field menu, the TM tab, A on the TM, USE, then A
through the messages and YES, and A on the first member. Prints, by case, each call of the friendship change
(0x02075C74: r1 the event, r2 the place; battle_friendship.py) and the friendship after. With SHOTS, a folder, the
lower screen at each step as NAME-STEP.ppm. About 1 minute, without the JIT.
usage: run.sh tools/harness/bag_tm_friendship.py ROM [SHOTS]
"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from battle_friendship import CHANGE, friendship, set_friendship  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

STATE = ROOT / ".harness/states/grass-jit.dst"
BLOCK0, PARTY_AT = 0x0227E1B0, 0x0227E1B0 + 0x98 + 8
TM_POCKET = BLOCK0 + 0x630 + 0x35C
TOXIC_TM = 333
CASES = (50, 99, 150, 199, 200, 254, 255)


def main() -> int:
	rom = sys.argv[1]
	shots = Path(sys.argv[2]) if len(sys.argv) > 2 else None
	n = Nds(rom, jit=False)
	for value in CASES[:1] if shots else CASES:
		n.load(str(STATE))
		n.write(TM_POCKET, struct.pack("<HH", TOXIC_TM, 1) + bytes(4))
		set_friendship(n, PARTY_AT, value)
		calls: list[tuple[int, int]] = []
		n.hook("exec", CHANGE, lambda a, s: calls.append((n.register("r1"), n.register("r2"))))
		n.run(10)
		step = 0

		def tap(key: str, wait: int) -> None:
			nonlocal step
			n.hold(key)
			n.run(2)
			n.hold()
			n.run(wait, render=3 if shots else 0)
			step += 1
			if shots:
				(shots / f"tm{value}-{step:02}.ppm").write_bytes(
					b"P6\n256 384\n255\n" + bytes(n.screens()[:256 * 384 * 3]))

		tap("x", 30)
		tap("down", 12)
		tap("a", 90)  # the bag, on the Items tab
		for _ in range(3):
			tap("right", 30)  # to the TMs & HMs tab
		tap("a", 40)  # the TM's menu
		tap("a", 60)  # USE: "Booted up a TM."
		for _ in range(4):
			tap("a", 60)  # through "It contained Toxic." to "Teach Toxic to a Pokemon?" and YES/NO
		tap("a", 150)  # YES: the party screen
		tap("a", 150)  # the first member: "learned Toxic!"
		for _ in range(3):
			tap("a", 60)
		n.hook("exec", CHANGE, None)
		print(f"friendship {value}: calls {calls} -> {friendship(n, PARTY_AT)}", flush=True)
	return 0


if __name__ == "__main__":
	sys.exit(main())
