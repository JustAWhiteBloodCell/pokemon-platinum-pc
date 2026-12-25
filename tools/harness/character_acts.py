"""The look (+0x10 of the player's record) of the boy and the girl, by the profile's gender byte, while they water berries
(388), save (600 to 601), hand over their balls (203 0x100 and 204) and fish (a rod on Y), on foot, on the bike and on
the water (looks.md, The player's looks). Prints each look with the frame it comes, and checks the last look
of the act: after the usual one, in the order boy and girl. Then the boy casts from the water in each way, and nothing
bites or no one answers: the look's own shift from his place (+0x7C, x, y and z, 20.12 pixels) by frame from the press.
About 2 min. usage: run.sh character_acts.py ROM"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from berry_plants import FIRST_PATCH, PATCHES_AT, RECORD, records  # noqa: E402
from field_snow_ice import BIKE  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GENDER, LOOK, OLD_ROD = 0x0227E230, 0x10, 445
REGISTERED = 0x0227E1B0 + 0xDA0  # the item on Y
WARP, WAIT, VARIABLE, END = 190, 3, 0x8004, 2
UP, DOWN, LEFT, RIGHT = 0, 1, 2, 3
FRAMES, FISH_AT = 900, 600
WALKS, RIDES, SURFS = (0, 97), (21, 98), (178, 179)
HOLD = words(WAIT, 60, VARIABLE)
BANK = words(WARP, 411, 0, 107, 891, RIGHT)  # a warp puts up the look by the gender byte
ACTS = {
	"water": words(WARP, 120, 0, 609, 829, UP, 388, 0, 388, 1),
	"save": BANK + HOLD + words(600) + HOLD + words(601),
	"hand over": BANK + HOLD + words(203, 0x100, 204) + HOLD + words(203, 1, 204),
	"save, on the bike": BANK + BIKE + HOLD + words(600) + HOLD + words(601),
	"hand over, on the bike": BANK + BIKE + HOLD + words(203, 0x100, 204) + HOLD + words(203, 1, 204),
	"fish": BANK,
	"fish, on the bike": BANK + BIKE,
	"fish, surfing": words(WARP, 411, 0, 108, 890, DOWN, 192, 0),
}
ACTS_ONLY = {"surf": ACTS["fish, surfing"]}
SHIFT, POOL = 0x7C, ROOT / ".harness/work/fishing/pool.dst"

# The boy's and the girl's; none where the usual look stays.
LOOKS = {"water": (180, 181), "save": (198, 199), "hand over": (200, 201), "save, on the bike": None,
         "hand over, on the bike": (200, 201), "fish": (188, 189), "fish, on the bike": (188, 189), "fish, surfing": (188, 189)}


def run(nds: Nds, girl: int, name: str) -> list[int]:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	nds.write(PATCHES_AT + RECORD * FIRST_PATCH, records([(7, 3, 0)] * 4))
	started = []

	def on73(_a, _n):
		if not started:
			started.append(1)
			nds.write(GENDER, bytes([girl]))
			nds.write(nds.u32(nds.register("r0") + 8) + 2, (ACTS | ACTS_ONLY)[name] + words(END))

	hook, seen = sc.handler(nds, 73), []
	nds.hook("exec", hook, on73)
	for f in range(FRAMES):
		if f == FISH_AT - 10:
			nds.w16(REGISTERED, OLD_ROD)
		nds.hold(*(["a"] if f < 4 else ["y"] if name.startswith("fish") and FISH_AT <= f < FISH_AT + 4 else []))
		nds.run(1)
		look = nds.u32(sc.PLAYER_RECORD + LOOK)
		if look < 1000 and (not seen or seen[-1][1] != look):
			seen.append((f, look))
	nds.hook("exec", hook, None)
	print(f"\n{'girl' if girl else 'boy'}, {name}: {seen}", flush=True)
	return [look for _, look in seen]


def shifts(nds: Nds) -> bool:
	"""The shift of each way's pictures: at the first two, 4 frames before each shows, and at the last two."""
	want = {"up": (0, 0, 0), "down": (1, 0, 6), "left": (0, 1, -5), "right": (0, -1, 5)}  # axis as in SHIFT, near, far
	run(nds, 0, "surf")
	for key in ("right", "right", "right", "down"):
		nds.press(key, frames=12, release=24)
	POOL.parent.mkdir(parents=True, exist_ok=True)
	nds.save(POOL)
	good = True
	for way, (axis, near, far) in want.items():
		nds.load(POOL)
		nds.hold(way)
		nds.run(2)
		nds.hold()
		nds.run(30)
		nds.w16(REGISTERED, OLD_ROD)
		nds.hold("y")
		seen = {}
		for f in range(1, 60):
			nds.run(1)
			if f == 3:
				nds.hold()
			got = tuple(v / 4096 for v in struct.unpack("<3i", nds.read(sc.PLAYER_RECORD + SHIFT, 12)))
			if not seen or list(seen.values())[-1] != got:
				seen[f] = got
		late = seen[max(seen)]
		cast = nds.u32(sc.PLAYER_RECORD + LOOK) == LOOKS["fish"][0]
		ok = cast and late == tuple(far if k == 2 * axis else 0 for k in range(3))
		ok &= not near or any(v[2 * axis] == near for v in seen.values())
		print(f"\n{way}: {seen}\n{'ok' if ok else 'FAIL'}", flush=True)
		good &= ok
	return good


def main() -> int:
	nds, failed = Nds(sys.argv[1], jit=False), 0
	for name in ACTS:
		for girl in (0, 1):
			seen = run(nds, girl, name)
			usual = {WALKS[0], WALKS[girl], RIDES[girl], SURFS[girl]}
			acts = [look for look in seen if look not in usual]
			ok = acts == ([] if LOOKS[name] is None else [LOOKS[name][girl]])
			failed += not ok
			print("ok" if ok else "FAIL", flush=True)
	failed += not shifts(nds)
	nds.close()
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
