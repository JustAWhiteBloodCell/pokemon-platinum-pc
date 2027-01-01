"""Getting off the bicycle where it is not allowed (field-movement.md, The bicycle): on the bike in Twinleaf as
field_bike.py puts the player there, in gear 1, then into another zone. Bit 12 of the zone header's u16 +0x16 allows
the bike. Read once the new zone stands: the player record's state word and level, the map object's look, the gear,
the music override of save section 6 and the music.
Checked, each from a fresh load:
- a 190 warp into a zone with the bit clear (the house 412, the Pokemon Center 6): state 0, look 0, level 0, no
  override, and not the bike's music; the gear stays 1;
- a 190 warp into a zone with the bit set (Mt. Coronet 207, the gate house 80): still on the bike, but with no override
  and the zone's own music;
- ridden in by the house's own door: off, as by the warp; walked out again: still off.
About 1 min. usage: run.sh field_bike_zone.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_bike as fb  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

ZONE = 0x0227E1B0 + 0x1280  # save section 6's location: the zone first
HOUSE, CENTER, CAVE, GATE, TWINLEAF = 412, 6, 207, 80, 411
ALLOWED = {CAVE: True, GATE: True, HOUSE: False, CENTER: False}
AT = {HOUSE: (4, 6), CENTER: (8, 7), CAVE: (13, 23), GATE: (6, 5)}
LOAD = 250  # frames a warp's load and fades take, and some


def now(nds: Nds, fs: int) -> dict:
	player = nds.u32(fs + fb.PLAYER)
	obj = nds.u32(player + fb.MAP_OBJECT)
	return {"zone": nds.u32(ZONE), "state": nds.u32(player + fb.STATE), "look": nds.u32(obj + fb.LOOK),
	        "level": nds.u32(player + fb.SPEED), "gear": nds.u16(fb.GEAR), "override": nds.u16(fb.OVERRIDE),
	        "music": nds.u16(fb.MUSIC), "at": (nds.u32(obj + fb.TILE_X), nds.u32(obj + fb.TILE_Z))}


def on_bike(nds: Nds, tail: bytes = b"") -> int:
	"""In Twinleaf on the bike in gear 1, the script's `tail` still to run; returns the field system."""
	got = {}
	start = fb.sc.handler(nds, 73)

	def on73(addr, size):
		got["fs"] = nds.u32(nds.register("r0") + fb.FIELD_SYSTEM)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, TWINLEAF, 0, 105, 876, 1) + fb.ON + tail + words(2))

	nds.load(str(fb.sc.HOUSE))
	fb.sc.keys(nds, fb.sc.TO_HER)
	nds.write(fb.GEAR, (1).to_bytes(2, "little"))
	nds.hook("exec", start, on73)
	nds.hold("a")
	nds.run(4)
	nds.hold()
	nds.run(196)
	nds.hook("exec", start, None)
	return got["fs"]


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = 0
	rows = []  # printed at the end: the emulator writes between

	def check(name: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		rows.append(f"{'ok  ' if ok else 'FAIL'} {name}: {got}")

	def off(s: dict) -> bool:
		return (s["state"], s["look"], s["level"], s["override"]) == (0, 0, 0, 0) and s["music"] != fb.BIKE_MUSIC

	def riding(s: dict) -> bool:
		return (s["state"], s["look"]) == (1, fb.BIKE_LOOK)

	def rides_quietly(s: dict) -> bool:
		return riding(s) and s["override"] == 0 and s["music"] != fb.BIKE_MUSIC

	for zone, allowed in ALLOWED.items():
		fs = on_bike(nds, words(190, zone, 0, *AT[zone], 0))
		nds.run(LOAD)
		s = now(nds, fs)
		check(f"190 into zone {zone}, the bike {'allowed' if allowed else 'not allowed'}",
		      s["zone"] == zone and s["gear"] == 1 and (rides_quietly(s) if allowed else off(s)), s)
	fs = on_bike(nds)
	before = now(nds, fs)
	nds.hold("up")
	nds.run(60)
	nds.hold()
	nds.run(LOAD)
	inside = now(nds, fs)
	check("by the house's door: on before, off inside", riding(before) and before["override"] == fb.BIKE_MUSIC and inside["zone"] == HOUSE and off(inside),
	      (before, inside))
	nds.hold("down")
	nds.run(60)
	nds.hold()
	nds.run(LOAD)
	outside = now(nds, fs)
	check("out again: still off", outside["zone"] == TWINLEAF and off(outside), outside)
	print("\n" + "\n".join(rows), flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
