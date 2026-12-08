"""The Bicycle on Y, the registered item (field-movement.md, The bicycle), from the house state of
script_commands.py: as the test-bed script's 73 starts, save section 3's registered item (+0x770) is written, and for
the outdoor cases the script after 73 becomes `190 411 0 105 876 3` (Twinleaf below the house's door) and 2. 200
frames later Y is pressed for 2 frames, and the frames after watched: the player record's state word (+0x1C), the map
object's tile, and the routines named below (the explainer's names).
Checked, each from a fresh load:
- in the house state section 3 + 0x770 is 0;
- in Twinleaf with the Bicycle (item 450) registered, Y runs the Bicycle's check (0x02068948) and gets on (state 1);
  Y again gets off (state 0);
- with nothing registered, Y runs item 0's routine (0x02068EFC, the "a key item can be registered" message) and the
  player stays on foot;
- with flag 0x979 set, Y runs neither the check nor item 0's routine;
- in the house (the zone has no bike bit) Y runs the check, then the refusal (0x020692E4), and the player stays on
  foot. From 150 frames on, right held for 40 frames, then B, four times: the player stays through the first three
  (the professor's line takes several boxes), and walks right after the fourth B;
- in Twinleaf with the bike bit (12) of its zone header's u16 +0x16 cleared (the table at 0x020E601C, 0x18 bytes a
  zone), Y runs the check and the refusal, and the player stays on foot.
About 1 min. usage: run.sh field_bicycle.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SECTION_TABLE, SECTION_ROW, BAG_SECTION, REGISTERED = 0x2002C, 16, 3, 0x770
FLAGS = 0x0227E1B0 + 0x0FEC
BICYCLE, NOTHING_FLAG = 450, 0x979
CHECK, NOTHING, REFUSAL = 0x02068948, 0x02068EFC, 0x020692E4
FIELD_SYSTEM, PLAYER, MAP_OBJECT, STATE, TILE_X = 0x80, 0x3C, 0x30, 0x1C, 0x58
OUTSIDE = words(190, 411, 0, 105, 876, 3)
PRINTED = 150  # frames after Y by which the refusal's message has printed
PAGE, CLOSING_PRESSES = 20, 4  # B pressed every 60 frames (40 with right held, then 20)


def registered_at(nds: Nds) -> int:
	return 0x0227E1B0 + nds.u32(SAVE + SECTION_TABLE + SECTION_ROW * BAG_SECTION) + REGISTERED


ZONES, ZONE_ROW, ZONE_FLAGS, BIKES_BIT, TWINLEAF = 0x020E601C, 0x18, 0x16, 0x1000, 411


def ready(nds: Nds, item: int, outside: bool, flag: bool = False, no_bikes: bool = False) -> dict:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	got = {"found": nds.u32(registered_at(nds)), "calls": []}

	def on73(addr, size):
		got["fs"] = nds.u32(nds.register("r0") + FIELD_SYSTEM)
		nds.w32(registered_at(nds), item)
		if no_bikes:
			at = ZONES + ZONE_ROW * TWINLEAF + ZONE_FLAGS
			nds.w16(at, nds.u16(at) & ~BIKES_BIT)
		if flag:
			at = FLAGS + NOTHING_FLAG // 8
			nds.write(at, bytes([nds.u8(at) | 1 << NOTHING_FLAG % 8]))
		nds.write(nds.u32(nds.register("r0") + 8) + 2, (OUTSIDE if outside else b"") + words(2))

	start = sc.handler(nds, 73)
	nds.hook("exec", start, on73)
	nds.hold("a")
	for f in range(200):
		if f == 4:
			nds.hold()
		nds.run(1)
	nds.hook("exec", start, None)
	got["player"] = nds.u32(got["fs"] + PLAYER)
	for name, at in (("check", CHECK), ("nothing", NOTHING), ("refusal", REFUSAL)):
		nds.hook("exec", at, lambda a, n, name=name: got["calls"].append(name))
	return got


def press(nds: Nds, *keys: str, then: int = 40) -> None:
	nds.hold(*keys)
	nds.run(2)
	nds.hold()
	nds.run(then)


def state(nds: Nds, got: dict) -> int:
	return nds.u32(got["player"] + STATE)


def tile_x(nds: Nds, got: dict) -> int:
	return nds.u32(nds.u32(got["player"] + MAP_OBJECT) + TILE_X)


def unhook(nds: Nds) -> None:
	for at in (CHECK, NOTHING, REFUSAL):
		nds.hook("exec", at, None)


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = 0

	def check(name: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	got = ready(nds, BICYCLE, True)
	check("nothing registered in the house state", got["found"] == 0, got["found"])
	press(nds, "y")
	on = state(nds, got)
	press(nds, "y")
	check("Y with the Bicycle: on, then off", (on, state(nds, got)) == (1, 0) and got["calls"][:1] == ["check"],
	      (on, state(nds, got), got["calls"]))
	unhook(nds)
	got = ready(nds, 0, True)
	press(nds, "y")
	check("Y with nothing registered: item 0's message", got["calls"] == ["nothing"] and state(nds, got) == 0,
	      got["calls"])
	unhook(nds)
	got = ready(nds, BICYCLE, True, flag=True)
	press(nds, "y")
	check("Y with flag 0x979: nothing runs", got["calls"] == [] and state(nds, got) == 0, got["calls"])
	unhook(nds)
	got = ready(nds, BICYCLE, False)
	x = tile_x(nds, got)
	press(nds, "y", then=PRINTED)
	refused = list(got["calls"])
	held = []
	for _ in range(CLOSING_PRESSES):
		nds.hold("right")
		nds.run(40)
		nds.hold()
		held.append(tile_x(nds, got))
		press(nds, "b", then=PAGE)
	nds.hold("right")
	nds.run(40)
	nds.hold()
	walked = tile_x(nds, got)
	check("Y in the house: refused, the player held until the 4th B", refused == ["check", "refusal"] and
	      state(nds, got) == 0 and held == [x] * CLOSING_PRESSES and walked > x, (refused, x, held, walked))
	unhook(nds)
	got = ready(nds, BICYCLE, True, no_bikes=True)
	press(nds, "y")
	check("Y in Twinleaf without its bike bit: refused", got["calls"] == ["check", "refusal"] and state(nds, got) == 0,
	      got["calls"])
	unhook(nds)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
