"""Tiles a walker enters and the bike does not (field-movement.md, The bicycle), from the house state of
script_commands.py: the test-bed script after 73 is rewritten to `190 ZONE 0 X Z 3` (two open tiles left of the
tile tried, facing right), with `200 1` after it for the bike, then 2. 200 frames later right is held for 120 frames,
the map object's tile x traced and the sound routine (0x02005748) hooked.
Checked, each from a fresh load:
- deep grass (behaviour 3) in zone 407 at (822, 418): walking, the player goes on through it with sound 0x653 each
  step; on the bike (gear 0), one tile on, then bumps with sound 0x601 every 33 or 34 frames and stays;
- behaviour 0xA4 in zone 371 at (538, 846): walking, through it with sound 0x655 each step; on the bike, the same
  bumps.
About 1 min. usage: run.sh field_bike_tiles.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

ON = bytes([0xC8, 0x00, 0x01])  # 200 and its byte
PLAY = 0x02005748  # the sound routine; r0 the sound
FIELD_SYSTEM, PLAYER, MAP_OBJECT, STATE, TILE_X = 0x80, 0x3C, 0x30, 0x1C, 0x58
RIGHT, HELD = 3, 120
BUMP_SOUND, BUMP_GAPS = 0x601, {33, 34}
# (what, zone, the tile tried, its step sound)
CASES = [("deep grass (3)", 407, (822, 418), 0x653), ("0xA4", 371, (538, 846), 0x655)]


def start(nds: Nds, zone: int, x: int, z: int, bike: bool) -> tuple[int, int]:
	"""The player warped to (x, z) facing right; returns the player record and map object."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	got = {}

	def on73(addr, size):
		got["fs"] = nds.u32(nds.register("r0") + FIELD_SYSTEM)
		script = words(190, zone, 0, x, z, RIGHT) + (ON if bike else b"") + words(2)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

	at = sc.handler(nds, 73)
	nds.hook("exec", at, on73)
	nds.hold("a")
	for f in range(200):
		if f == 4:
			nds.hold()
		nds.run(1)
	nds.hook("exec", at, None)
	player = nds.u32(got["fs"] + PLAYER)
	return player, nds.u32(player + MAP_OBJECT)


def ride(nds: Nds, obj: int) -> tuple[list[int], list[tuple[int, int]]]:
	"""Tile x each frame with right held, and the sounds as (frame, sound)."""
	xs, sounds = [], []
	nds.hook("exec", PLAY, lambda a, n: sounds.append((len(xs), nds.register("r0"))))
	nds.hold("right")
	for _ in range(HELD):
		nds.run(1)
		xs.append(nds.u32(obj + TILE_X))
	nds.hold()
	nds.hook("exec", PLAY, None)
	return xs, sounds


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = 0

	def check(name: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	for what, zone, (x, z), step in CASES:
		player, obj = start(nds, zone, x - 2, z, False)
		xs, sounds = ride(nds, obj)
		heard = {s for _, s in sounds if s != BUMP_SOUND}
		check(f"{what}: walked through", xs[-1] > x and heard == {step}, (xs[-1], [hex(s) for s in heard]))
		player, obj = start(nds, zone, x - 2, z, True)
		xs, sounds = ride(nds, obj)
		bumps = [f for f, s in sounds if s == BUMP_SOUND]
		gaps = {b - a for a, b in zip(bumps, bumps[1:])}
		check(f"{what}: the bike bumps", nds.u32(player + STATE) == 1 and max(xs) == x - 1 and
		      len(bumps) >= 3 and gaps <= BUMP_GAPS and len(bumps) == len(sounds), (max(xs), sounds))
	return failed


if __name__ == "__main__":
	sys.exit(1 if main() else 0)
