"""Deep snow and ice (field-movement.md, Deep snow and ice), from the house state of script_commands.py: the test-bed
script after 73 is rewritten to `190 ZONE 0 X Z FACING`, with `200 1` after it for the bike, then 2. 200 frames later
the case's keys are held and the map object's tile traced each frame. Each from a fresh load:
- snow, Route 217 (zone 340), right held along a row of one kind: a step from 0xA3 takes 64 frames, from 0xA2 32,
  from 0xA1 16; with the running shoes (346) and B held, from 0xA1 and 0xA2 the player still walks at 16 and 32, and
  from 0xA8 between them runs at 8, as on Twinleaf's ground. On the bike the player bumps (sound 0x601) and stays,
  on 0xA1-0xA3 and on 0xA8 alike, so the bike's pace on snow is not seen here;
- ice, zone 283, from (2, 8) facing right, right held 2 frames: one step onto the ice in 16 frames, then a tile every
  8 frames, with no key held, to (15, 8) before the wall; with up held instead of let go, the slide is the same and
  up is taken only after it ends.
About 2 min.
usage: run.sh field_snow_ice.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

BIKE = bytes([0xC8, 0x00, 0x01])  # 200 and its byte
FIELD_SYSTEM, PLAYER, MAP_OBJECT, TILE_X, TILE_Z, FACING = 0x80, 0x3C, 0x30, 0x58, 0x60, 0x28
RIGHT, READY, PLAY, BUMP = 3, 200, 0x02005748, 0x601
SNOW, ICE, SHOES, TWINLEAF = 340, 283, 346, 411
ICE_ROW, ICE_FROM, ICE_TO = 8, 2, 15


def start(nds: Nds, zone: int, x: int, z: int, bike: bool = False, shoes: bool = False) -> int:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	got = {}

	def on73(addr, size):
		got["fs"] = nds.u32(nds.register("r0") + FIELD_SYSTEM)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, zone, 0, x, z, RIGHT) + (BIKE if bike else b"")
		          + (words(SHOES) if shoes else b"") + words(2))

	at = sc.handler(nds, 73)
	nds.hook("exec", at, on73)
	nds.hold("a")
	for f in range(READY):
		if f == 4:
			nds.hold()
		nds.run(1)
	nds.hook("exec", at, None)
	return nds.u32(nds.u32(got["fs"] + PLAYER) + MAP_OBJECT)


def trace(nds: Nds, obj: int, plan: list[tuple[tuple[str, ...], int]]) -> list[tuple[int, int, int]]:
	rows, last, f = [], None, 0
	nds.hook("exec", PLAY, lambda a, n: rows.append(("sound", f, hex(nds.register("r0")))) if nds.register("r0") == BUMP else None)
	for keys, frames in plan:
		nds.hold(*keys)
		for _ in range(frames):
			nds.run(1)
			row = (nds.u32(obj + TILE_X), nds.u32(obj + TILE_Z))
			if row != last:
				rows.append((f, *row))
				last = row
			f += 1
	nds.hold()
	nds.hook("exec", PLAY, None)
	return rows


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	cases = {
		"snow 0xA3": (SNOW, 316, 230, False, [(("right",), 300)]),
		"snow 0xA2": (SNOW, 317, 233, False, [(("right",), 120)]),
		"snow 0xA1": (SNOW, 306, 235, False, [(("right",), 120)]),

		"snow 0xA3 bike": (SNOW, 316, 230, True, [(("right",), 60)]),
		"snow 0xA1 bike": (SNOW, 306, 235, True, [(("right",), 60)]),
		"bike onto 0xA1": (SNOW, 305, 234, True, [(("right",), 80)]),
		"bike on 0xA8": (SNOW, 316, 231, True, [(("right",), 60)]),
		"snow 0xA2 bike": (SNOW, 317, 233, True, [(("right",), 60)]),
		"ground running": (TWINLEAF, 105, 876, False, [(("right", "b"), 60)], True),
		"snow 0xA1 running": (SNOW, 306, 235, False, [(("right", "b"), 120)], True),
		"snow 0xA2 running": (SNOW, 317, 233, False, [(("right", "b"), 120)], True),
		"ice": (ICE, 2, 8, False, [(("right",), 2), ((), 200)]),
		"ice, up held": (ICE, 2, 8, False, [(("right",), 2), (("up",), 200)]),
	}
	got = {}
	for name, (zone, x, z, bike, plan, *shoes) in cases.items():
		rows = trace(nds, start(nds, zone, x, z, bike, bool(shoes)), plan)
		tiles = [r for r in rows if r[0] != "sound"]
		got[name] = (tiles, [b[0] - a[0] for a, b in zip(tiles, tiles[1:])], len(rows) - len(tiles))
		print(f"{name}: {tiles[:16]} gaps {got[name][1][:16]} bumps {got[name][2]}", flush=True)
	ice_row = [(x, ICE_ROW) for x in range(ICE_FROM, ICE_TO + 1)]
	checks = {
		"snow: a step from 0xA3 takes 64 frames": got["snow 0xA3"][1][1:] == [64] * 3,
		"snow: a step from 0xA2 takes 32 frames": got["snow 0xA2"][1][1:3] == [32] * 2,
		"snow: a step from 0xA1 takes 16 frames": set(got["snow 0xA1"][1][1:]) == {16},
		"running on open ground: 8 frames a tile": set(got["ground running"][1]) == {8},
		"running from 0xA1 walks, 16 frames; from 0xA8 between, runs": got["snow 0xA1 running"][1][1:] == [
			16, 16, 16, 16, 8, 8, 16],
		"running from 0xA2 walks, 32 frames": got["snow 0xA2 running"][1][1:3] == [32] * 2,
		"on the bike in zone 340 the player bumps, on snow or not": all(
			got[k][2] >= 2 and len(got[k][0]) == 1 for k in ("snow 0xA3 bike", "bike onto 0xA1", "bike on 0xA8")),
		"ice: one step on, then a tile every 8 frames to the wall": [t[1:] for t in got["ice"][0]] == ice_row
		and got["ice"][1][1:] == [8] * (len(ice_row) - 2),
		"ice: a direction held while sliding is not taken until the slide ends": [
			t[1:] for t in got["ice, up held"][0]][:len(ice_row)] == ice_row
		and got["ice, up held"][0][len(ice_row)][1:] == (ICE_TO, ICE_ROW - 1),
	}
	failed = 0
	for name, ok in checks.items():
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)
	nds.close()
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
