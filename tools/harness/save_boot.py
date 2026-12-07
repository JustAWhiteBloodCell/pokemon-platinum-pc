#!/usr/bin/env python3
"""Boot from a battery save and continue it, then print where the player stands and chosen u32s (docs/re/saves.md).

	save_boot.py ROM BATTERY [--read ADDR ...] [--shot PREFIX]

BATTERY is a folder holding desmume/<rom name>.dsv, as tools/harness/save_edit.py leaves it. The run powers on with
no save state, waits through the opening, presses A at the title and at Continue, and reads RAM about 3,300 frames
after power-on. By default it reads the two RAM copies of the money (0x0227E22C, 0x023A7AF0). Prints numbers only.
Run through tools/harness/run.sh."""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402

# Key and frames: the opening, A at the title, A at the menu's first entry (Continue), then the field fades in.
STEPS = [((), 2000), (("a",), 10), ((), 400), (("a",), 10), ((), 300), (("a",), 10), ((), 600)]
TILE_X, TILE_Y = 0x021C5CE6, 0x021C5CEE   # the player's tile in RAM (field-movement.md)
MONEY = [0x0227E22C, 0x023A7AF0]


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("rom")
	ap.add_argument("battery")
	ap.add_argument("--read", nargs="*", type=lambda s: int(s, 0), default=MONEY)
	ap.add_argument("--shot", help="write PREFIX-top.png and PREFIX-bottom.png of the last frame")
	a = ap.parse_args()
	if not (Path(a.battery) / "desmume").is_dir():
		print(f"{a.battery}: no desmume folder with a save in it", file=sys.stderr)
		return 1
	n = Nds(a.rom, battery=a.battery)
	for keys, frames in STEPS:
		n.hold(*keys)
		n.run(frames)
		n.hold()
	if a.shot:
		n.run(8, render=8)
		n.screenshot(a.shot + "-top.png", "top")
		n.screenshot(a.shot + "-bottom.png", "bottom")
	print("frame", n.frame, "tile", n.u16(TILE_X), n.u16(TILE_Y))
	for addr in a.read:
		print(f"0x{addr:08X}", int.from_bytes(n.read(addr, 4), "little"))
	n.close()
	return 0


if __name__ == "__main__":
	sys.exit(main())
