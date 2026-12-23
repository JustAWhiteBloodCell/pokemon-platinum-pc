#!/usr/bin/env python3
"""The field's music (docs/design/play-audio.md, The field's music): what starts it, what ends it and how long the old
one fades. From the house state of script_commands.py, the script of the woman there is replaced by each case's
commands, with the clock set first (the harness's, not the save's); an exec hook on the sequence start (0x02005748)
gives the sounds, and reads of the zone and the sequence players each frame when each music starts and ends, counted
from the script's first command.
Checked: the zone's night music from 20:00 to 3:59 by the hour of the entry and not after; the fades across a border,
after a warp and on and off the bicycle and the water; the surfing music on the way across a border and after a warp;
the bicycle's after both; 80, which does not fade.
Interpreter, about 3 min in all. usage: run.sh tools/harness/audio_field_music.py ROM [CASE...]"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from audio_play import playing  # noqa: E402
from audio_zone import ZONES, ZONE_SIZE  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SEQUENCE, ZONE = 0x02005748, 0x0227F430
BIKE_SOUND, BIKE, SURF, SCRIPTED, WILD = 1560, 1152, 1151, 1098, 1116
HOP, LANDING = 1547, 1607
RESULT = 0x8004
ROUTE, TWINLEAF, SEA = 342, 411, 395
ROUTE_TILE, POND = (111, 861), (108, 890)
MUSIC = range(1000, 1200)
SURF_MEMBER = words(150, 387, 5, 0, 0x800D)


def warp(zone: int, tile: tuple, facing: int = 1) -> bytes:
	return words(190, zone, 0, *tile, facing)


def wait(frames: int) -> bytes:
	return words(3, frames, RESULT)


def bike(on: int) -> bytes:
	return bytes([200, 0, on])


END = words(2)


class Log:
	"""One case's run: each sound started, and each frame's zone and playing sequences."""

	def __init__(self, nds: Nds, script: bytes, keys: dict, frames: int, hour: int = 12, hours: dict = {}):
		nds.load(str(sc.HOUSE))
		nds.lib.desmume_harness_fix_rtc(2026, 1, 1, hour, 0, 0)
		sc.keys(nds, sc.TO_HER)
		nds.run(120)
		began = []
		self.sounds, self.rows = [], []

		def replace(a, n):
			if not began:
				began.append(nds.frame)
				nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

		handler = sc.handler(nds, 73)
		nds.hook("exec", handler, replace)
		nds.hook("exec", SEQUENCE,
				 lambda a, n: began and self.sounds.append((nds.frame - began[0], nds.register("r0"))))
		nds.hold("a")
		nds.run(4)
		nds.hold()
		for _ in range(frames):
			at = nds.frame - began[0] if began else -1
			if at in keys:
				nds.hold(*([keys[at]] if keys[at] else []))
			if at in hours:
				nds.lib.desmume_harness_fix_rtc(2026, 1, 1, hours[at], 0, 0)
			nds.run(1)
			if began:
				self.rows.append((nds.frame - began[0], nds.u16(ZONE), {s for s, v in playing(nds)}))
		nds.hook("exec", handler, None)
		nds.hook("exec", SEQUENCE, None)

	def sound(self, sequence: int, after=0):
		return next((f for f, s in self.sounds if s == sequence and f >= (after or 0)), None)

	def started(self, music: int, after=0):
		return next((f for f, _, on in self.rows if f >= (after or 0) and music in on), None)

	def ended(self, music: int, after=0):
		"""The first frame from `after` it no longer plays."""
		return next((f for f, _, on in self.rows if f >= (after or 0) and music not in on), None)

	def entered(self, zone: int):
		return next((f for f, z, _ in self.rows if z == zone), None)

	def seen(self) -> tuple:
		return self.music(), self.sounds

	def music(self) -> list:
		"""The field's music in turn."""
		order = []
		for _, _, on in self.rows:
			order += [s for s in on if s in MUSIC and s not in order[-1:]]
		return order


def musics(nds: Nds, zone: int) -> tuple:
	return struct.unpack("<HH", nds.read(ZONES + ZONE_SIZE * zone + 0xA, 4))


def apart(first, then, low: int, high: int) -> bool:
	"""Both came, and `then` came low to high frames after `first`."""
	return first is not None and then is not None and low <= then - first <= high


def hour_case(hour: int, night: bool):
	def run(nds: Nds):
		log = Log(nds, wait(120) + warp(ROUTE, ROUTE_TILE) + END, {}, 420, hour)
		return log.music()[-1:] == [musics(nds, ROUTE)[night]], log.seen()
	return run


def later(nds: Nds):
	log = Log(nds, warp(ROUTE, ROUTE_TILE) + END, {}, 700, 19, {250: 21})
	return log.music()[1:] == [musics(nds, ROUTE)[0]], log.seen()


def border(nds: Nds):
	log = Log(nds, warp(ROUTE, ROUTE_TILE, 0) + END, {200: "down", 280: None}, 620)
	at = log.entered(TWINLEAF)
	old, new = musics(nds, ROUTE)[0], musics(nds, TWINLEAF)[0]
	end = log.ended(old, at)
	return apart(at, end, 120, 124) and apart(end, log.started(new, at), 0, 2), (at, end, log.seen())


def warped(nds: Nds):
	log = Log(nds, warp(ROUTE, ROUTE_TILE) + END, {}, 420)
	at, old = log.entered(ROUTE), musics(nds, 415)[0]
	end, start = log.ended(old, at), log.started(musics(nds, ROUTE)[0], at)
	return apart(at, end, 66, 70) and apart(at, start, 72, 76), (at, end, log.seen())


def bicycle(nds: Nds):
	log = Log(nds, warp(ROUTE, ROUTE_TILE) + wait(100) + bike(1) + wait(200) + bike(0) + END, {}, 1000)
	old = musics(nds, ROUTE)[0]
	on, bell = log.started(BIKE), log.sound(BIKE_SOUND)
	off = log.started(old, on)
	return apart(bell, on, 119, 123) and off is not None and log.music()[-1] == old, log.seen()


def bicycle_border(nds: Nds):
	log = Log(nds, warp(ROUTE, ROUTE_TILE, 0) + bike(1) + END, {400: "down", 480: None}, 900)
	at = log.entered(TWINLEAF)
	start = log.started(musics(nds, TWINLEAF)[0], at)
	return log.started(BIKE) is not None and apart(at, start, 120, 126), (at, log.seen())


def bicycle_warp(nds: Nds):
	log = Log(nds, warp(ROUTE, ROUTE_TILE) + bike(1) + wait(200) + warp(TWINLEAF, (105, 876), 3) + END, {}, 900)
	return log.music()[-2:] == [BIKE, musics(nds, TWINLEAF)[0]], log.seen()


def surf(nds: Nds):
	script = SURF_MEMBER + warp(TWINLEAF, POND) + words(192, 0) + END
	log = Log(nds, script, {400: "down", 440: None, 600: "up", 700: None}, 1100)
	town = musics(nds, TWINLEAF)[0]
	on, hop = log.started(SURF), log.sound(HOP)
	off_hop = log.sound(HOP, (hop or 0) + 1)
	off, land = log.started(town, on), log.sound(LANDING, off_hop)
	return (apart(on, hop, 0, 4) and apart(hop, log.sound(LANDING), 10, 24)
			and apart(land, off, 118, 126)), (on, hop, land, off, log.seen())


def surf_border(nds: Nds):
	script = SURF_MEMBER + warp(SEA, (827, 799), 3) + words(192, 0) + END
	log = Log(nds, script, {400: "right", 520: None}, 900)
	on = log.started(SURF) or 0
	crossed = next((f for f, z, _ in log.rows if f > on and z != SEA), None)
	wild = log.started(WILD) or log.rows[-1][0]
	return apart(crossed, wild, 130, 999) and log.ended(SURF, on) is None, (crossed, wild, log.sounds)


def surf_warp(nds: Nds):
	script = SURF_MEMBER + warp(TWINLEAF, POND) + words(192, 0) + wait(200) + warp(ROUTE, ROUTE_TILE) + END
	log = Log(nds, script, {}, 1000)
	return log.music()[-2:] == [SURF, musics(nds, ROUTE)[0]], log.seen()


def scripted(nds: Nds):
	log = Log(nds, wait(60) + words(80, SCRIPTED) + END, {}, 200)
	at = log.started(SCRIPTED)
	return at is not None and log.ended(musics(nds, 415)[0], at) - at <= 1, log.seen()


CASES = {
	"3:00, the night's music": hour_case(3, True),
	"4:00, the day's": hour_case(4, False),
	"19:00, the day's": hour_case(19, False),
	"20:00, the night's": hour_case(20, True),
	"20:00 comes in the zone: the day's goes on": later,
	"a border: fades 122 frames, then the next": border,
	"a warp: ends 68 frames after the entry, the next at 74": warped,
	"the bicycle: 1560 at once, 1152 after 120 frames; off, the zone's": bicycle,
	"the bicycle across a border: the zone's": bicycle_border,
	"the bicycle through a warp: the zone's": bicycle_warp,
	"surfing: 1151 as the hop (1547, 1607) begins; off, the zone's": surf,
	"surfing across a border: 1151 goes on": surf_border,
	"surfing, then a warp: the zone's": surf_warp,
	"80: at once": scripted,
}


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = False
	for name, case in CASES.items():
		if sys.argv[2:] and not any(a in name for a in sys.argv[2:]):
			continue
		ok, seen = case(nds)
		failed = failed or not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}{'' if ok else f': {seen}'}", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
