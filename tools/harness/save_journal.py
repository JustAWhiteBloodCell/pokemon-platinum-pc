"""The journal's newest page, section 18 (docs/re/saves.md, The journal). Four groups of cases, one emulator each:
- a boot of the p0 save (`.harness/battery/p0`) with the journal's flag and given pages, continued on 2026-01-01: which
  pages the section holds then. `midnight` starts at 23:58:30 and stands until the clock has the next day;
- the same boot, then a wild battle in the grass won or caught, with the wins on this map (field system + 0x7A) and the
  play time's minutes set first: the page's four bytes at + 0x14;
- from the house state of script_commands.py, 460 and then warps (190): the list as each warp starts and at the end;
- from there, 460 and a trainer battle (229) that is won: the list and the four bytes at + 0x18.
Each is checked against the table below. Up to a minute a case. usage: run.sh save_journal.py ROM [CASE ...]
"""
import shutil
import struct
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(1, str(Path(__file__).resolve().parents[1] / "re"))
import battle_turns as bt  # noqa: E402
import save_boot as sb  # noqa: E402
import script_commands as sc  # noqa: E402
from check_events import EVENTS, ZONE_SIZE, ZONE_TABLE, read_events  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from save_hall_block import crc16  # noqa: E402
from script_commands import words  # noqa: E402

FLAG = 0x963
SAVE, BLOCK0 = 0x021C0794, 0x0227E1B0       # the pointer to the save object; block 0's copy as the flag's address counts it
SECTION, PAGE, PAGES = 0x5720, 0x70, 10
LIST, POKEMON, TRAINER = 0x04, 0x14, 0x18   # in a page
CLOCK_DAY, MINUTES = 0x1C, 0x8C             # in block 0: the clock's day of the month, the play time's minutes
BAG, BALLS = 0x630, 0x6BC
HALF, CRC_AT, DATA = 0x40000, 0xCF2C - 2, 0xCF18
FIELD_PAGE, FIELD_WINS = 0x9C, 0x7A         # in the field system: the page's address, the wins on this map
HP = 0x4C
GRASS = 342                                 # the p0 save's zone
HOUSE = 412                                 # the house state's
GIVE, WRITE, WARP, FIGHT, CRY = 460, 461, 190, 229, 76


def day(year, month, date, weekday, zone):
	return year - 2000 | month << 7 | weekday << 11 | date << 14 | zone << 19


def word(kind, value=0, second=0):
	return kind | second << 6 | value << 16


TODAY = day(2026, 1, 1, 4, GRASS)
SAME = day(2026, 1, 1, 4, 411)              # today, begun in another zone
YESTERDAY, BEFORE = day(2025, 12, 31, 3, 411), day(2025, 12, 30, 2, 411)
TOMORROW, WRONG_WEEKDAY = day(2026, 1, 2, 5, 411), day(2026, 1, 1, 5, 411)
OLD = [day(2025, 12, 31 - i, 0, 411) for i in range(PAGES)]
NOON, LATE = (2026, 1, 1, 12, 0, 0), (2026, 1, 1, 23, 58, 30)


class Boot(NamedTuple):
	pages: list      # the days of the section's pages before
	after: list      # and after; each old page keeps its list, a new one has none
	given: bool = True
	rtc: tuple = NOON


class Wild(NamedTuple):
	wins: int        # on this map before the battle
	minutes: int
	line: tuple      # kind, wording; None: nothing written
	catch: bool = False


class Zones(NamedTuple):
	chain: tuple
	lists: list      # as each warp starts, then at the end


class Trainer(NamedTuple):
	trainer: int
	list: list
	line: tuple = (0, 0)
	before: tuple = ()


HOME, TOWN, LAB, LAB_TOWN, GYM, GYM_TOWN = 414, 411, 422, 418, 35, 33
CAVE, BUILDING = 201, 8                     # of the place names 47 and 91
W1, W13, W2, W9, W13B = word(1), word(13, LAB_TOWN), word(2), word(9, 6), word(13, GYM_TOWN)
W14, W15 = word(14, 47), word(15, 91)
CASES = {
	"new-day": Boot([YESTERDAY, BEFORE], [TODAY, YESTERDAY, BEFORE]),
	"later": Boot([TOMORROW], [TODAY, TOMORROW]),
	"weekday": Boot([WRONG_WEEKDAY], [TODAY, WRONG_WEEKDAY]),
	"same-day": Boot([SAME, YESTERDAY], [SAME, YESTERDAY]),
	"empty": Boot([0, YESTERDAY], [TODAY, YESTERDAY]),
	"full": Boot(OLD, [TODAY, *OLD[:-1]]),
	"no-flag": Boot([YESTERDAY], [YESTERDAY], given=False),
	"midnight": Boot([SAME], [SAME], rtc=LATE),
	"fourth-win": Wild(3, 0, None),
	"fifth-win": Wild(4, 0, (2, 2)),
	"win-10": Wild(4, 10, (2, 0)),
	"win-25": Wild(4, 25, (2, 1)),          # the tens digit, not the last one
	"caught": Wild(0, 0, (1, 0), catch=True),
	"caught-10": Wild(0, 10, (1, 1), catch=True),
	"caught-50": Wild(0, 50, (1, 2), catch=True),
	"towns": Zones((HOME, TOWN, LAB, LAB_TOWN, LAB, LAB_TOWN, GYM, GYM_TOWN),
	               [[], [], [W1], [W1], [W1, W13], [W1, W13], [W1, W13, W2], [W1, W13, W2, W9], [W13, W2, W9, W13B]]),
	"places": Zones((CAVE, GRASS, CAVE, GRASS, BUILDING, GRASS, BUILDING, GRASS),
	                [[], [], [W14], [W14], [W14], [W14], [W14, W15], [W14, W15], [W14, W15]]),
	"trainer": Trainer(1, [], (1 + 2 * 1, HOUSE)),
	"leader": Trainer(246, [word(10, 0, 246)]),
	"leader-after": Trainer(250, [word(40), word(10, 6, 250)], before=(word(9, 6), word(40))),
}


def booted(path, label, pages, given=True, rtc=NOON):
	"""The field after Continue from the p0 save with these pages; block 0's address."""
	d = bytearray(next((ROOT / ".harness/battery/p0/desmume").glob("*.dsv")).read_bytes())
	at, bit = sc.flag(FLAG)
	if given:
		d[HALF + at - BLOCK0] |= bit
	d[HALF + SECTION:HALF + SECTION + PAGE * PAGES] = bytes(PAGE * PAGES)
	for i, when in enumerate(pages):
		struct.pack_into("<II", d, HALF + SECTION + PAGE * i, when, 16 + i if when else 0)
	struct.pack_into("<H", d, HALF + CRC_AT, crc16(d[HALF:HALF + DATA]))
	folder = ROOT / ".harness/battery" / f"journal-{label}"
	shutil.rmtree(folder, ignore_errors=True)
	(folder / "desmume").mkdir(parents=True)
	(folder / "desmume" / (Path(path).stem + ".dsv")).write_bytes(d)
	n = Nds(path, rtc=rtc, battery=str(folder))
	for keys, frames in sb.STEPS:
		n.hold(*keys)
		n.run(frames)
		n.hold()
	return n, n.u32(SAVE) + 0x14


def boot(path, label, c):
	n, block = booted(path, label, c.pages, c.given, c.rtc)
	n.run(300)
	first = n.u32(block + SECTION)
	tap(n, "b", 200, 3)                     # closes the journal's screen, which comes first for an empty page
	turned = True
	if c.rtc == LATE:
		n.run(6000)
		turned = n.u32(block + CLOCK_DAY) == 2
	got = [struct.unpack("<II", n.read(block + SECTION + PAGE * i, 8)) for i in range(PAGES)]
	old = {when: 16 + i for i, when in enumerate(c.pages) if when}
	want = [(when, old.get(when, 0)) for when in c.after]
	want += [(0, 0)] * (PAGES - len(want))
	n.close()
	return turned and got == want, f"day 300 frames in {first:#x}, clock moved {turned}, pages {[(hex(a), b) for a, b in got]}"


def touch(n, at, wait=60):
	n.touch(*at)
	n.run(8)
	n.touch(None)
	n.run(wait)


def tap(n, key, wait, times=1):
	for _ in range(times):
		n.hold(key)
		n.run(8)
		n.hold()
		n.run(wait)


def wild(path, label, c):
	n, block = booted(path, label, [SAME])
	n.run(300)
	page = block + SECTION
	ram = n.read(0x02000000, 0x400000)
	field = [i - FIELD_PAGE for i in range(FIELD_PAGE, len(ram), 4) if struct.unpack_from("<I", ram, i)[0] == page]
	for at in field:
		n.write(0x02000000 + at + FIELD_WINS, struct.pack("<H", c.wins))
	n.write(block + MINUTES, bytes([c.minutes]))
	if c.catch:
		n.write(block + BAG + BALLS, struct.pack("<HH", 1, 5))
	for i in range(40):
		n.hold("right" if i % 2 else "left")
		n.run(20)
	n.hold()
	n.run(500)
	foe = bt.BATTLERS + bt.BATTLER_SIZE
	species = n.u16(foe)
	if c.catch:
		for at in (bt.BAG_BUTTON, bt.BALL_POCKET, (64, 30), bt.USE_BUTTON):
			touch(n, at, 150)
		n.run(1200)
		for i in range(30):
			tap(n, "b", 100)
			if i % 4 == 1:
				touch(n, (128, 140))        # No to the nickname
	else:
		for _ in range(3):
			n.write(foe + HP, struct.pack("<I", 1))
			touch(n, (128, 90))
			touch(n, (64, 50))
			tap(n, "b", 40, 12)
	kind, how, name = struct.unpack("<BBH", n.read(page + POKEMON, 4))
	wins, minutes = [n.u16(0x02000000 + at + FIELD_WINS) for at in field], n.u8(block + MINUTES)
	n.close()
	ok = (kind, how & 3, name) == (*c.line, species) if c.line else (kind, how, name) == (0, 0, 0) and c.wins + 1 in wins
	return ok and minutes // 10 == c.minutes // 10, f"species {species}, line {(kind, how & 3, name)}, wins {wins}, minutes {minutes}"


def house(path, made):
	"""The house state with `made()`'s commands after 460 in the script that starts, up to its cry."""
	n = Nds(path, jit=False, battery=ROOT / ".harness/battery/field_timing")
	n.load(str(sc.HOUSE))
	program = words(GIVE) + made(n) + words(CRY, 25, 0, 2)
	sc.keys(n, sc.TO_HER)
	field = []

	def start(_a, _s):
		if not field:
			field.append(n.u32(n.register("r0") + 0x80))
			n.write(n.u32(n.register("r0") + 8) + 2, program)
	n.hook("exec", sc.handler(n, 73), start)
	return n, field


def listed(n, page):
	got = list(struct.unpack("<4I", n.read(page + LIST, 16)))
	return [w for w in got if w]


def zones(path, _label, c):
	rom = Rom(Path(path).read_bytes())
	events = Narc(rom.file({p: i for i, p in rom.names.items()}[EVENTS]))

	def warps(n):
		out = b""
		for z in c.chain:
			x, y = 115, 854                 # a free tile of the grass zone; elsewhere the first warp's
			if z != GRASS:
				number = struct.unpack("<12H", n.read(ZONE_TABLE + ZONE_SIZE * z, ZONE_SIZE))[8]
				x, y = struct.unpack_from("<HH", read_events(events.member(number))["warps"][0])
			out += words(WARP, z, 0, x, y, 0)
		return out
	n, field = house(path, warps)
	lists, over = [], []

	def note(_a, _s):
		lists.append(listed(n, n.u32(field[0] + FIELD_PAGE)))
	n.hook("exec", sc.handler(n, WARP), note)
	n.hook("exec", sc.CRY, lambda a, s: over or (note(a, s), over.append(1)))
	n.hold("a")
	n.run(4)
	n.hold()
	for _ in range(60 * len(c.chain) // 2 + 20):
		n.run(20)
		if over:
			break
	n.close()
	return lists == c.lists, f"lists {[[hex(w) for w in ws] for ws in lists]}"


def trainer(path, _label, c):
	member = words(150, 387, 100, 0, 0x8004)    # a Turtwig of level 100
	n, field = house(path, lambda _n: member + words(FIGHT, c.trainer, 0))
	n.hold("a")
	n.run(4)
	n.hold()
	n.run(60)
	page = n.u32(field[0] + FIELD_PAGE)
	for i, w in enumerate(c.before):
		n.write(page + LIST + 4 * i, struct.pack("<I", w))
	n.run(700)
	start = n.read(page, PAGE)
	foe = bt.BATTLERS + bt.BATTLER_SIZE
	for _ in range(24):
		if 1 < n.u32(foe + HP) < 1000:
			n.write(foe + HP, struct.pack("<I", 1))
		if 1 < n.u32(bt.BATTLERS + HP) < 245:
			n.write(bt.BATTLERS + HP, struct.pack("<I", 245))
		touch(n, (128, 90))
		touch(n, (190, 110))
		tap(n, "b", 50, 9)
		if n.read(page, PAGE) != start:
			break
	got, line = listed(n, page), struct.unpack("<HH", n.read(page + TRAINER, 4))
	n.close()
	return got == c.list and line == c.line, f"list {[hex(w) for w in got]}, trainer's line {line}"


RUN = {Boot: boot, Wild: wild, Zones: zones, Trainer: trainer}


def main() -> int:
	path, names = sys.argv[1], sys.argv[2:]
	if len(names) == 1:
		c = CASES[names[0]]
		ok, seen = RUN[type(c)](path, names[0], c)
		print(f"== {names[0]} {'ok' if ok else 'DIFFERS'}: {seen}", flush=True)
		return 0 if ok else 1
	bad = [name for name in names or CASES
	       if subprocess.run([sys.executable, __file__, path, name], check=False).returncode != 0]
	print("save_journal:", f"differ: {bad}" if bad else "all ok")
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main())
