"""Deep mud: walks the player onto behaviours 0xA5 and 0xA7 and presses directions, logging each change of the player's
tile, facing and movement, each sound and each wild battle with its frame (docs/re/field-movement.md, Deep mud).

    tools/harness/run.sh tools/harness/field_mud.py ROM.nds [CASE...]
"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_snow_ice as fs  # noqa: E402
from nds import Nds  # noqa: E402

ZONE = 371
PLAY = 0x02005748
WILD = 0x02050E78


def plan(text):
	out = []
	for part in text.split():
		keys, n = part.split(":")
		out.append((() if keys == "-" else tuple(keys.split("+")), int(n)))
	return out


def cycles(n):
	a = "down:6 up:6 down:6 up:6 down:6 -:20 down:16 -:10 "
	b = "up:6 down:6 up:6 down:6 up:6 -:20 up:16 -:10 "
	return (a + b) * n


CASES = {
	"a7": (32, 79, "right:4 -:10 up:6 -:4 up:16 -:20 " + cycles(12), False, 506),
	"a7b": (33, 82, "right:4 -:33 up:6 -:4 up:16 -:20 " + cycles(12), False, 506),
	"a5": (538, 846, "-:4 up:6 -:4 up:16 -:20 right:6 left:6 right:6 left:6 right:6 -:20 right:16 -:10 " + ("left:6 right:6 left:6 right:6 left:6 -:20 left:16 -:10 right:6 left:6 right:6 left:6 right:6 -:20 right:16 -:10 " * 12)),
	"same": (526, 848, "right:140"),
	"alternate": (526, 848, "right:17 -:40 left:4 -:26 right:4 -:26 left:4 -:26 right:4 -:26 left:4 -:60 right:60"),
	"held5": (526, 848, "right:17 -:40 left:30 right:30 left:30 right:30 left:60 -:30 left:60"),
	"updown": (526, 848, "right:17 -:40 up:4 -:26 down:4 -:26 up:4 -:26 up:4 -:26 up:4 -:26 left:4 -:26 up:4 -:40 up:40"),
	"through": (526, 848, "right:17 -:40 left:12 up:12 left:12 up:12 left:40 -:20 right:80 -:10"),
	"early": (526, 848, "right:20 left:8 right:8 left:8 right:8 left:8 right:8 left:8 right:60"),
	"fast": (526, 848, "right:10 " + "left:3 right:3 " * 12),
	"faster": (526, 848, "right:10 " + "left:5 right:5 " * 8),
	"walkfast": (520, 852, "-:4 " + "left:3 right:3 " * 8),
	"menu": (526, 848, "right:17 -:20 x:4 -:40 b:4 -:40 left:4 -:20 x:4 -:40 b:4 -:40 right:4 -:20 left:4 -:20 right:4 -:20 left:4 -:60 x:4 -:40 b:4 -:40 right:60"),
	"run": (524, 854, "right+b:200", True),
}


def main():
	nds = Nds(sys.argv[1], jit=False)
	for name in sys.argv[2:] or CASES:
		x, z, text, *more = CASES[name]
		obj = fs.start(nds, more[1] if len(more) > 1 else ZONE, x, z, False, bool(more and more[0]))
		f, last = [0], [None]
		rows = []
		nds.hook("exec", PLAY, lambda a, n: rows.append(f"{f[0]}:S{nds.register('r0'):x}"))
		nds.hook("exec", WILD, lambda a, n: rows.append(f"{f[0]}:WILD"))
		for keys, frames in plan(text):
			rows.append(f"[{'+'.join(keys) or '-'}]")
			nds.hold(*keys)
			for _ in range(frames):
				nds.run(1)
				f[0] += 1
				now = (nds.u32(obj + 0x58), nds.u32(obj + 0x60), nds.u32(obj + 0x28), nds.u32(obj + 0xA0), nds.u32(obj) >> 27 & 1)
				if now != last[0]:
					rows.append(f"{f[0]}:{now[0]},{now[1]} f{now[2]} a{now[3]:x} m{now[4]}")
					last[0] = now
		nds.hook("exec", PLAY, None)
		nds.hook("exec", WILD, None)
		print(f"\n== {name}\n" + " ".join(rows), flush=True)
	nds.close()


main()
