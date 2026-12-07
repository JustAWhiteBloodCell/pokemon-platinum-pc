"""A new game from the title state, dumped when play begins, for tests/new_game_test.cpp (docs/re/new-game.md).

Plays make_states' new game from title-jit.dst without the JIT. Hooks record each reseed's frame counter and seed and
the frame counter when section 12 is filled. Blocks 0 and 1 are dumped when the play time starts (the end of the
"after intro" step). Writes .harness/work/NAME.{b0,b1,json}. About 30 s.

    tools/harness/run.sh tools/harness/save_new_game.py ROM newgame1
    tools/harness/run.sh tools/harness/save_new_game.py ROM newgame2 --rtc 2031 7 19 15 43 27 --wait 37
"""
import argparse
import json
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_states as ms  # noqa: E402
from nds import DEFAULT_RTC, Nds  # noqa: E402

FRAME_COUNTER = 0x021BF67C + 0x2C
BLOCK0, BLOCK0_SIZE = 0x0227E1B0, 0xCF18
BLOCK1, BLOCK1_SIZE = 0x0228B0DC, 0x121D0
RESEED, SEEDED = 0x02001028, 0x0201D318  # the reseed's entry, and where the seed is in r0
SECTION12_INIT = 0x02028574
PLAY_TIME = 0x021BF658  # written when the play time starts


def main() -> None:
	p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	p.add_argument("rom")
	p.add_argument("name")
	p.add_argument("--rtc", type=int, nargs=6, default=list(DEFAULT_RTC), help="year month day hour minute second")
	p.add_argument("--wait", type=int, default=0, help="frames to wait at the title first")
	a = p.parse_args()
	work = Path(".harness/work")
	work.mkdir(parents=True, exist_ok=True)
	battery = Path(".harness/battery") / a.name
	shutil.rmtree(battery, ignore_errors=True)
	n = Nds(a.rom, jit=False, rtc=tuple(a.rtc), battery=str(battery.resolve()))
	n.load(ms.STATES / "title-jit.dst")
	rec: dict = {"rtc": a.rtc, "wait": a.wait, "reseeds": [], "section12": []}

	def reseed(_a, _s):
		rec["reseeds"].append({"frame": n.frame, "fc": n.u32(FRAME_COUNTER)})

	def seeded(_a, _s):
		if rec["reseeds"]:
			rec["reseeds"][-1]["seed"] = n.register("r0")

	def started(_a, _s):
		if len(rec["reseeds"]) >= 2 and "dumped" not in rec:
			rec["dumped"] = n.frame
			b0 = n.read(BLOCK0, BLOCK0_SIZE)
			(work / f"{a.name}.b0").write_bytes(b0)
			(work / f"{a.name}.b1").write_bytes(n.read(BLOCK1, BLOCK1_SIZE))
			clock = struct.unpack_from("<7I", b0, 0x14)
			rec["after_intro_clock"] = list(clock)
			rec["section20_key"] = struct.unpack_from("<H", b0, 0x636A)[0]
			rec["online_id"] = b0[0x9BFC:0x9C08].hex()

	n.hook("exec", RESEED, reseed)
	n.hook("exec", SEEDED, seeded)
	n.hook("exec", SECTION12_INIT, lambda _a, _s: rec["section12"].append(n.u32(FRAME_COUNTER)))
	n.hook("write", PLAY_TIME, started, size=4)
	d = ms.Driver(n)
	d.wait(a.wait)
	ms.newgame(d)
	(work / f"{a.name}.json").write_text(json.dumps(rec, indent=1))
	print("RESULT", json.dumps(rec))
	n.close()


if __name__ == "__main__":
	main()
