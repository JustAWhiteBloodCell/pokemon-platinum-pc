#!/usr/bin/env python3
"""When the field's music is chosen again while the player stays in a zone (docs/design/play-audio.md, The story's
music), from the state of audio_battle_music.py: a script warps the player and night comes, 21:00 in place of 12:00,
after the zone's day music has started. Checked: the zone's night music plays once the player gets off the bicycle
(200's 1, then 0 60 frames later), or steps from the water to the bank (192, a tile south, two north); the day's still plays after the
start menu's bag, trainer card, save question or options is opened and left, and after the party screen, from grass-jit.dst
on Route 201, where the menu has a party.
Then the music of a warp into Route 206: walked in from either gate house, its field start runs 703 before the warp's
music starts, and that is the Cycling Road's from the first; by a 190 to the same tiles, or from the south, the zone's own.
Interpreter, about 5 min. usage: run.sh tools/harness/audio_choose.py ROM"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from audio_battle import STATES  # noqa: E402
from audio_battle_music import GIFT, MUSIC, Bed  # noqa: E402
from audio_play import playing  # noqa: E402
from audio_zone import ZONES, ZONE_SIZE  # noqa: E402
from script_commands import words  # noqa: E402

DAY, NIGHT = 12, 21
TOWN, BANK = 411, (108, 890)  # Twinleaf, beside its pond, the player facing it
TO_BANK = GIFT + words(190, TOWN, 0, *BANK, 1)
# On the bicycle, then off it 60 frames later: the game reads the clock now and then, not at each command
RIDE = words(200) + bytes([1]) + words(3, 60, 0x8004) + words(200) + bytes([0])
END, BIKE_MUSIC, SURF_MUSIC = words(2), 1152, 1151
ENTRIES = ("the bag", "the trainer card", "the save question", "the options")
PARTY_STATE = STATES / "grass-jit.dst"
ROUTE_201 = 342
ROAD, ROAD_MUSIC, NORTH_GATE, SOUTH_GATE = 350, 1189, 80, 351  # Route 206
WALK, SETTLE = 60, 200
WARPED, PRESS, MENU, SCREEN = 400, 6, 14, 200  # frames for a warp, a press, the menu to answer, a screen to open or close
# Frames each key is held on the water, as script_surf.py: a step down, then back up to the bank
WATER = ((None, 300), ("down", 14), (None, 40), ("up", 60), (None, 200))


class Stay:
	def __init__(self, bed: Bed):
		self.bed, self.nds, self.heard, self.done = bed, bed.nds, [], False

	def clock(self, hour: int) -> None:
		self.nds.lib.desmume_harness_fix_rtc(2026, 1, 1, hour, 0, 0)

	def begin(self, script: bytes) -> None:
		"""Runs `script` as the state's first 73 comes."""
		self.nds.load(str(self.bed.state))
		self.clock(DAY)
		self.heard, self.done = [], False
		handler = sc.handler(self.nds, 73)

		def replace(a, n):
			if not self.done:
				self.done = True
				self.nds.write(self.nds.u32(self.nds.register("r0") + 8) + 2, script)
		self.nds.hook("exec", handler, replace)
		self.run(4, "a")
		self.run(WARPED)
		self.nds.hook("exec", handler, None)

	def run(self, frames: int, *keys: str) -> None:
		self.nds.hold(*keys)
		for _ in range(frames):
			self.nds.run(1)
			now = [s for s, _ in playing(self.nds) if s in MUSIC or s in (BIKE_MUSIC, SURF_MUSIC)]
			if now and now != self.heard[-1:]:
				self.heard += now
		self.nds.hold()


def main() -> int:
	stay, results = Stay(Bed(sys.argv[1])), []
	day, night = struct.unpack("<HH", stay.nds.read(ZONES + ZONE_SIZE * TOWN + 0xA, 4))

	def night_at(command: int) -> None:
		stay.nds.hook("exec", sc.handler(stay.nds, command), lambda a, n: stay.clock(NIGHT))

	night_at(200)
	stay.begin(TO_BANK + RIDE + END)
	stay.run(SCREEN)
	stay.nds.hook("exec", sc.handler(stay.nds, 200), None)
	results.append(("off the bicycle", stay.heard, night))
	night_at(192)
	stay.begin(TO_BANK + words(192, 0) + END)
	for key, frames in WATER:
		stay.run(frames, *([key] if key else []))
	stay.nds.hook("exec", sc.handler(stay.nds, 192), None)
	results.append(("off the water", stay.heard, night))
	for down, name in enumerate(ENTRIES):
		stay.begin(TO_BANK[len(GIFT):] + END)
		stay.clock(NIGHT)
		stay.run(PRESS, "x")
		stay.run(3 * MENU)
		for _ in range(down):
			stay.run(PRESS, "down")
			stay.run(MENU)
		stay.run(PRESS, "a")
		stay.run(SCREEN)
		stay.run(PRESS, "b")
		stay.run(SCREEN)
		results.append((name, stay.heard, day))
	stay.nds.load(str(PARTY_STATE))
	route_day, route_night = struct.unpack("<HH", stay.nds.read(ZONES + ZONE_SIZE * ROUTE_201 + 0xA, 4))
	stay.clock(DAY)
	stay.heard = []
	stay.run(SETTLE)
	stay.clock(NIGHT)
	for key, frames in (("x", 3 * MENU), ("a", SCREEN), ("b", SCREEN), ("b", SCREEN)):
		stay.run(PRESS, key)
		stay.run(frames)
	party = stay.heard
	road = []
	gate_music = struct.unpack("<H", stay.nds.read(ZONES + ZONE_SIZE * NORTH_GATE + 0xA, 2))[0]
	own = struct.unpack("<H", stay.nds.read(ZONES + ZONE_SIZE * ROAD + 0xA, 2))[0]
	for name, zone, tile, key, want in (("the north gate", NORTH_GATE, (7, 11), "down", ROAD_MUSIC),
										("the south gate", SOUTH_GATE, (7, 3), "up", ROAD_MUSIC),
										("a 190 to the south gate", ROAD, (302, 681), None, own)):
		stay.begin(words(190, zone, 0, *tile, 1) + END)
		if key:
			stay.heard = []
			stay.run(WALK, key)
			stay.run(SCREEN)
		road.append((name, stay.heard == [gate_music if key else day, want], stay.heard))
	failed = day == night or route_day == route_night or party != [route_day]
	print("FAIL" if party != [route_day] else "ok  ", f"the party screen, {route_day} by day and {route_night} by night: {party}", flush=True)
	for name, heard, want in results:
		ok = day in heard and heard[-1:] == [want]
		failed = failed or not ok
		print("ok  " if ok else "FAIL", f"{name}, {day} by day and {night} by night: {heard}", flush=True)
	for name, ok, heard in road:
		failed = failed or not ok
		print("ok  " if ok else "FAIL", f"into Route 206 by {name}: {heard}", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
