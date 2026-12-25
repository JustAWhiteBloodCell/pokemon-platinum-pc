"""What is behind the Distortion World (distortion-world.md, The backdrop): the picture on background layer 2 and the
nine turning sprites, from data/tw_arc_etc.narc. Read from OAM, palette memory and video memory, in 573, 580 and 582.
Checked: the picture's tiles and map are members 0 and 2; every colour of it and of the sprites is the file's, faded by
the height's level; each sprite is at its circle's place and turned with it; how far each circle turns in 20 steps of 2
frames, by variable 0x4055 as 582 is put up; and that a new value of it alone changes no speed.
About 2 min. usage: run.sh tools/harness/distortion_backdrop.py ROM"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import distortion_floors as df  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

OAM, BG_COLORS, OBJ_COLORS, VRAM, BG2 = 0x07000000, 0x05000000, 0x05000200, 0x06000000, 0x0400000C
HEAD, SCREEN_HEAD, COLOR_HEAD = 48, 36, 40  # a tile file's, a screen file's and a palette file's bytes before the data
BACK_FADED, FRONT_FADED = (4, 4, 8), (6, 6, 8)
FLOOR, TILES_A_LEVEL, MOST = 65, 56 / 3, 12
CENTER, OUTER = (128, 128), (128, 108)
# (first OAM entry, entries, centre, radius of their middle, start, the picture's turn at angle 0); in degrees, clockwise
SPRITES = [(4, 1, OUTER, 104, 0, 135), (5, 1, OUTER, 104, 180, 135), (6, 1, OUTER, 104, 90, 135),
           (7, 1, OUTER, 104, 270, 135), (8, 2, CENTER, 60, 0, 90), (10, 1, CENTER, 62, 180, 90),
           (11, 2, CENTER, 42, 315, 90), (13, 1, CENTER, 42, 135, 90), (14, 1, CENTER, 0, 0, 90)]
RATES = {104: (1.25, 5, -12.5), 60: (1, 3, -7), 62: (1, 3, -7), 42: (0.75, 1.5, -4.5), 0: (0.5, 0.5, -2)}
STEPS = 20
SIZES = [[(8, 8), (16, 16), (32, 32), (64, 64)], [(16, 8), (32, 8), (32, 16), (64, 32)]]


def signed(v: int, bits: int) -> int:
	return v - (1 << bits) if v >> (bits - 1) & 1 else v


def turned(a: float) -> float:
	return (a + 180) % 360 - 180


def sprites(nds: Nds) -> list[tuple]:
	"""Each sprite's centre on the screen and its turn: of two entries, the middle of both and the second's."""
	oam, out = nds.read(OAM, 1024), []
	half = lambda i, k: int.from_bytes(oam[i * 8 + k:i * 8 + k + 2], "little")
	for first, count, center, *_ in SPRITES:
		xs, ys = [], []
		for i in range(first, first + count):
			a, b = half(i, 0), half(i, 2)
			w, h = SIZES[a >> 14][b >> 14]
			xs.append(signed(b & 511, 9) + w)
			ys.append(((a & 255) + h - center[1] + 128) % 256 - 128 + center[1])
		m = [signed(half((half(first + count - 1, 2) >> 9 & 31) * 4 + k, 6), 16) for k in range(4)]
		out.append((sum(xs) / count, sum(ys) / count, -math.degrees(math.atan2(m[2], m[0]))))
	return out


def placed(now: list[tuple]) -> bool:
	"""Every sprite where its turn puts it on its circle."""
	ok = True
	for (x, y, turn), (_, _, center, radius, _, rest) in zip(now, SPRITES):
		a = math.radians(turn - rest)
		ok &= math.hypot(x - center[0] - radius * math.cos(a), y - center[1] - radius * math.sin(a)) < 2.5
	return ok


def colors(b: bytes) -> list[tuple]:
	return [(v & 31, v >> 5 & 31, v >> 10 & 31) for v in (int.from_bytes(b[i:i + 2], "little") for i in range(0, len(b), 2))]


def faded(file: list[tuple], goal: tuple, level: int) -> list[tuple]:
	return [tuple(c + ((to - c) * level >> 4) for c, to in zip(color, goal)) for color in file]


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	rom = Rom(Path(sys.argv[1]).read_bytes())
	art = Narc(rom.file({name: i for i, name in rom.names.items()}["data/tw_arc_etc.narc"]))
	member = lambda i, head: bytes(art.member(i))[head:]
	back, front = colors(member(1, COLOR_HEAD)[:32]), colors(member(24, COLOR_HEAD)[:160])
	# What the variable's value in 582 changes: (zone, place, facing, value, column of RATES or none)
	for zone, place, value, change in ((573, (40, 53, 1), 1, None), (580, (85, 88, 1), 6, None), (582, (15, 25, 0), 9, None),
	                                   (582, (15, 25, 0), 11, 1), (582, (15, 25, 0), 13, 2)):
		name = f"{zone}, 0x4055 = {value}"
		df.enter(nds, zone, *place, value)
		tile = nds.u32(sc.PLAYER_RECORD + 0x68) // 2
		level = MOST if value == 13 else min(max(int((tile - FLOOR) / TILES_A_LEVEL), 0), MOST)
		bank = lambda at, n: colors(nds.read(at, 32 * n))
		df.check(f"{name}: tile {tile} high fades to level {level}",
		         bank(BG_COLORS, 1)[1:] == faded(back, BACK_FADED, level)[1:] and
		         all(bank(OBJ_COLORS, 5)[i] == faded(front, FRONT_FADED, level)[i] for i in range(80) if i % 16))
		control = nds.u16(BG2)
		tiles, screen = member(0, HEAD), member(2, SCREEN_HEAD)
		df.check(f"{name}: the picture is members 0 and 2", nds.read(VRAM + (control >> 2 & 15) * 0x4000, 0x1000) == tiles[:0x1000]
		         and nds.read(VRAM + (control >> 8 & 31) * 0x800, len(screen)) == screen)
		before = sprites(nds)
		nds.run(2 * STEPS)
		after = sprites(nds)
		df.check(f"{name}: each sprite is on its circle", placed(before) and placed(after))
		went = [turned(b[2] - a[2]) for a, b in zip(before, after)]
		want = [turned(STEPS * (RATES[s[3]][0] + (RATES[s[3]][change] if change else 0))) for s in SPRITES]
		df.check(f"{name}: how far they turn in {STEPS} steps", all(abs(turned(a - b)) < 2 for a, b in zip(went, want)),
		         [round(w, 1) for w in went])
		if value == 1:  # one number of steps since the start gives every circle's angle
			found = [n / 2 for n in range(2880) if all(abs(turned(n / 2 * RATES[s[3]][0] - (t[2] - s[5] - s[4]))) < 2
			                                         for s, t in zip(SPRITES, before))]
			df.check(f"{name}: all began at their starts", bool(found), found[:3])
		if value == 9:
			for story in (11, 13):
				nds.write(sc.variable(df.STORY), story.to_bytes(2, "little"))
				means, at = [], sprites(nds)[0][2]
				for _ in range(12):
					nds.run(2 * 10)
					now = sprites(nds)[0][2]
					means.append(round(turned(now - at) / 10, 2))
					at = now
				df.check(f"582: a new value of {story} alone changes no speed", all(abs(m - RATES[104][0]) < 0.1 for m in means), means)
	nds.close()
	return 1 if df.FAILED else 0


if __name__ == "__main__":
	sys.exit(main())
