"""Command 169, the PC's Ball Capsule editor (docs/design/ball-capsules.md): the test-bed script's 73 is followed by 169,
over a made seal case, capsules and party in RAM. Checked, each case from a fresh load, after its keys and touches:
- the counts of the seals and the capsules' bytes in the save's section 21;
- each member's capsule number (battle values + 5) and its own design (+ 0x4C);
- the sounds of the last step.
About 4 min. usage: run.sh ball_capsules.py ROM [CASE...]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mail_letter as ml  # noqa: E402
import script_commands as sc  # noqa: E402
import shop_goods_buy as shop  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

CAPSULES, SECTION = 169, 21
COUNTS, DESIGN = 0x120, 24                # of section 21, in bytes
NUMBER_AT, COPY_AT = 5, 0x4C              # of a member's battle values
PLAY_SOUND = 0x02005748
MOVE, BACK, CONFIRM, PICK, LET_GO, REFUSED = 0x5DC, 0x5DD, 0x5E2, 0x5EB, 0x5EA, 0x5F2
FIRST, HELD, TAP, POINT = 200, 3, 4, 2    # frames: 169's opening, a key, a tap, a point of a drag
SHORT, LONG = 40, 200                     # after a step; LONG through the fades
EDITOR, DONE, CANCEL, YES = (190, 70), (104, 171), (192, 171), (224, 64)  # touches: the capsule opens the editor
CELL_1, CELL_2, CELL_5 = (19, 22), (19, 46), (75, 22)  # the list's cells of seals 1, 50 and 5
OFF = (100, 100)

TWO, ONE = bytes([1, 190, 70, 50, 170, 60]), bytes([5, 200, 90])
FULL = b"".join(bytes([1, 170 + 5 * n, 70]) for n in range(8))
SEALS = {1: 3, 5: 99, 50: 0}
USED = [(1, TWO), (4, ONE), (0, b"")]     # members: a capsule's number and their own design
FREE = [(0, b"")] * 3


def drag(start, end, points=12):
	return [tuple(a + (b - a) * n // points for a, b in zip(start, end)) for n in range(points + 1)] + [end] * 4


ROW = ("down", SHORT)
OPEN, CLOSE = (EDITOR, 90), (DONE, 150)
SHIFT = [("a", SHORT), ROW, ROW, ("a", 60)]
# Each case: capsules before, members before, steps, and after them the capsules, the members, the counts that differ, and
# the last step's sounds. A touch lands one pixel right of and under the place that is given.
CASES = {
	"set": ({0: TWO}, FREE, [("a", SHORT), ("a", LONG), ("a", 60), ("a", LONG), ("a", LONG)],
	        {0: TWO}, [(1, TWO), (0, b""), (0, b"")], {}, [MOVE]),
	"remove": ({0: TWO, 3: ONE}, USED, [("a", SHORT), ("a", 60)],
	           {0: TWO, 3: ONE}, [(0, TWO), (4, ONE), (0, b"")], {}, [MOVE]),
	"shift": ({0: TWO, 3: ONE}, USED, SHIFT + [("right", 20)] * 3 + [("a", 60)],
	          {0: ONE, 3: TWO}, [(4, TWO), (1, ONE), (0, b"")], {}, [MOVE]),
	"shift-back": ({0: TWO, 3: ONE}, USED, SHIFT + [("right", 20), ("b", 40)],
	               {0: TWO, 3: ONE}, USED, {}, [BACK]),
	"picked": ({0: TWO}, FREE, [OPEN, (drag(CELL_5, (200, 80)), SHORT)], {0: TWO}, FREE, {5: 98}, [PICK, LET_GO]),
	"confirm": ({0: TWO, 3: ONE}, USED, [OPEN, (drag(CELL_5, (200, 80)), SHORT), CLOSE],
	            {0: TWO + bytes([5, 201, 81]), 3: ONE}, [(1, TWO + bytes([5, 201, 81])), (4, ONE), (0, b"")], {5: 98}, [CONFIRM]),
	"sorted": ({0: TWO, 3: ONE}, USED, [OPEN, (drag(CELL_5, (200, 80)), SHORT), CLOSE, ("right", SHORT)],
	           {0: bytes([5, 201, 81]) + TWO[3:] + TWO[:3], 3: ONE}, [(1, TWO + bytes([5, 201, 81])), (4, ONE), (0, b"")], {5: 98},
	           [MOVE]),
	"stays": ({0: TWO}, FREE, [OPEN, (drag(CELL_1, (249, 70)), SHORT), CLOSE],
	          {0: TWO + bytes([1, 250, 71])}, FREE, {1: 2}, [CONFIRM]),
	"goes": ({0: TWO}, FREE, [OPEN, (drag(CELL_1, (250, 70)), SHORT), CLOSE], {0: TWO}, FREE, {}, [CONFIRM]),
	"emptied": ({0: ONE}, [(1, ONE), (0, b""), (0, b"")], [OPEN, (drag((200, 90), OFF), SHORT), CLOSE],
	            {}, [(0, ONE), (0, b""), (0, b"")], {5: 99}, [CONFIRM]),
	"no-room": ({0: FULL}, FREE, [OPEN, (CELL_1, 60)], {0: FULL}, FREE, {}, [REFUSED]),
	"none-left": ({0: TWO}, FREE, [OPEN, (CELL_2, 60)], {0: TWO}, FREE, {}, [REFUSED]),
	"cancel": ({0: TWO}, FREE, [OPEN, (drag((190, 70), OFF), SHORT), (CANCEL, 80), (YES, 150)], {0: TWO}, FREE, {}, [0x5E4]),
	"bare": ({}, USED, [], {}, [(0, TWO), (0, ONE), (0, b"")], {}, []),
}
# "emptied" starts at 98, so that the seal that comes back shows.
COUNTED = {"emptied": {5: 98}}


def put_party(nds: Nds, members) -> None:
	ml.party(nds, (387, 0, False), (390, 0, False), (393, 0, False))
	for place, (number, design) in enumerate(members):
		m = ml.Member(nds, place)
		values = bytearray(struct.pack("<50H", *m.battle))
		values[NUMBER_AT] = number
		values[COPY_AT:COPY_AT + DESIGN] = design.ljust(DESIGN, b"\0")
		m.battle[:] = struct.unpack("<50H", values)
		m.put(place)


def held(nds: Nds, count: int):
	for place in range(count):
		values = struct.pack("<50H", *ml.Member(nds, place).battle)
		yield values[NUMBER_AT], values[COPY_AT:COPY_AT + DESIGN].rstrip(b"\0")


def ran(nds: Nds, capsules, members, steps, seals):
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	heard, at = [], []

	def on73(addr, n):
		if at:
			return
		at.append(shop.section(nds, SECTION))
		nds.write(at[0], bytes(COUNTS + 80))
		for seal, count in seals.items():
			nds.write(at[0] + COUNTS + seal - 1, bytes([count]))
		for capsule, design in capsules.items():
			nds.write(at[0] + DESIGN * capsule, design)
		put_party(nds, members)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, words(CAPSULES, 2))

	hooks = {sc.handler(nds, 73): on73, PLAY_SOUND: lambda a, n: heard.append(nds.register("r0"))}
	for addr, fn in hooks.items():
		nds.hook("exec", addr, fn)
	nds.hold("a")
	nds.run(4)
	nds.hold()
	nds.run(FIRST - 4)
	heard.clear()
	for what, after in steps:
		heard.clear()
		if isinstance(what, str):
			nds.hold(what)
			nds.run(HELD)
			nds.hold()
		else:
			points, frames = ([what], TAP) if isinstance(what, tuple) else (what, POINT)
			for point in points:
				nds.touch(*point)
				nds.run(frames)
			nds.touch(None)
		nds.run(after)
	for addr in hooks:
		nds.hook("exec", addr, None)
	case = nds.read(at[0], COUNTS + 80)
	designs = {n: case[DESIGN * n:DESIGN * (n + 1)].rstrip(b"\0") for n in range(12)}
	return ({n: d for n, d in designs.items() if d}, list(held(nds, len(members))),
	        {seal: case[COUNTS + seal - 1] for seal in seals}, list(heard))


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	bad = 0
	wanted = sys.argv[2:] or list(CASES)
	for name in wanted:
		capsules, members, steps, after, holders, counts, sounds = CASES[name]
		seals = SEALS | COUNTED.get(name, {})
		got = ran(nds, capsules, members, steps, seals)
		want = (after, holders, SEALS | counts, sounds)
		for what, g, w in zip(("capsules", "members", "counts", "sounds"), got, want):
			if g != w:
				bad += 1
				print(f"\n{name}: {what} {g}, expected {w}")
		print(f"\n{name}: ran", flush=True)
	print(f"\n{len(wanted)} cases, {bad} differences")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
