#!/usr/bin/env python3
"""The music the story gives a zone in place of its own (docs/design/play-audio.md, The story's music), from the state
of audio_battle_music.py: a script warps to the zone's first warp with the row's flag set or clear in RAM, and the
sequence players are read after the warp's fade.
Checked, for each zone and flag of ROWS: the row's music by day, and by night, with the flag set; and the zone's own
by day with every flag of the table clear. Then, without a number: in zone 201, a script that sets the row's flag
changes nothing until it stops the music (81) and starts it again (82), which chooses anew; and a battle won in the
house after 20:00 comes gives the house's night music.
Interpreter, about 12 min in all. usage: run.sh tools/harness/audio_story_music.py ROM [ZONE...]"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
from audio_battle_music import GIFT, MUSIC, Bed  # noqa: E402
from audio_play import playing  # noqa: E402
from audio_zone import ZONES, ZONE_SIZE  # noqa: E402
from check_events import EVENTS, read_events  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from script_commands import words  # noqa: E402

ZONE = 0x0227F430
DAY, NIGHT = 12, 21
ENTER, POLL, HEARD = 300, 5, 100  # frames until the warp must be over, between looks, after it until the music is read
# (zones, flag, the music by day, by night): the first row whose flag is set counts
ROWS = [
	(range(72, 76), 0x987, 1013, 1042),
	([185], 0x98B, 1001, 1001),
	([201], 0x988, 1023, 1052),
	([251], 0x995, 1069, 1069),
	([256], 0x989, 1006, 1035),
	([*range(305, 311), 494, 497], 0x985, 1016, 1045),
	([305], 0x986, 1067, 1067),
	([312], 0x98E, 1070, 1070),
	([314], 0x984, 1070, 1070),
	([316], 0x984, 1065, 1065),
	([318], 0x98F, 1070, 1070),
	([399], 0x98A, 1006, 1035),
	([422], 0x993, 1098, 1098),
]
END, RESULT = words(2), 0x8004
LATER, LATER_FLAG, LATER_MUSIC = 201, 0x988, 1023
AFTER = 200  # frames for a script's part after its warp
SET_FLAG = words(3, 30, RESULT, 30, LATER_FLAG)
TRAINER, HOUSE_ZONE = 14, 415
FLAGS = sorted({flag for _, flag, _, _ in ROWS})


def first_warps(path: str) -> dict:
	"""Each zone's first warp's tile."""
	rom = Rom(Path(path).read_bytes())
	events = Narc(rom.file(next(i for i, p in rom.names.items() if p == EVENTS)))
	h = rom.header
	arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
	out = {}
	for zone in {z for zones, *_ in ROWS for z in zones}:
		event = struct.unpack_from("<H", arm9, ZONES - h.arm9[2] + ZONE_SIZE * zone + 0x10)[0]
		warps = read_events(events.member(event))["warps"]
		if warps:
			out[zone] = struct.unpack_from("<HH", warps[0])
	return out


def heard(bed: Bed, zone: int, tile: tuple, flags: list, hour: int, then: bytes = END, more: int = 0) -> tuple:
	"""The field's music some time after a warp to `zone` and `then`, and the flags of the table then."""
	nds, done = bed.nds, []
	nds.load(str(bed.state))
	nds.lib.desmume_harness_fix_rtc(2026, 1, 1, hour, 0, 0)
	for n in FLAGS:
		at, bit = sc.flag(n)
		nds.write(at, bytes([nds.u8(at) | bit if n in flags else nds.u8(at) & ~bit]))
	handler = sc.handler(nds, 73)

	def replace(a, n):
		if not done:
			done.append(nds.frame)
			nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, zone, 0, *tile, 1) + then)

	nds.hook("exec", handler, replace)
	nds.hold("a")
	nds.run(4)
	nds.hold()
	for _ in range(0, ENTER, POLL):
		if nds.u16(ZONE) == zone:
			break
		nds.run(POLL)
	nds.hook("exec", handler, None)
	nds.run(HEARD + more)
	now = [n for n in FLAGS if nds.u8(sc.flag(n)[0]) & sc.flag(n)[1]]
	return [s for s, _ in playing(nds) if s in MUSIC], now


def chosen_again(bed: Bed, tile: tuple) -> bool:
	"""When the music is chosen again in the zone the player is in."""
	own = struct.unpack("<H", bed.nds.read(ZONES + ZONE_SIZE * LATER + 0xA, 2))[0]
	kept, flags = heard(bed, LATER, tile, [], DAY, SET_FLAG + END, AFTER)
	anew, _ = heard(bed, LATER, tile, [], DAY, SET_FLAG + words(81, own, 82) + END, AFTER)
	bed.nds.load(str(bed.state))
	bed.nds.lib.desmume_harness_fix_rtc(2026, 1, 1, DAY, 0, 0)
	day, night = struct.unpack("<HH", bed.nds.read(ZONES + ZONE_SIZE * HOUSE_ZONE + 0xA, 4))
	battle = sc.handler(bed.nds, 229)
	bed.nds.hook("exec", battle, lambda a, n: bed.nds.lib.desmume_harness_fix_rtc(2026, 1, 1, NIGHT, 0, 0))
	won = bed.play(GIFT + words(229, TRAINER, 0) + END, 6000, won=True)
	bed.nds.hook("exec", battle, None)
	results = ((kept == [own] and flags == [LATER_FLAG], f"zone {LATER}, its flag set there: {kept}"),
			   (anew == [LATER_MUSIC], f"then 81 and 82: {anew}"),
			   (day != night and won[-1:] == [night], f"the house, {day} and {night}, after a battle past 20:00: {won}"))
	for ok, text in results:
		print("ok  " if ok else "FAIL", text, flush=True)
	return all(ok for ok, _ in results)


def main() -> int:
	asked = [int(a) for a in sys.argv[2:]]
	bed, warps, failed = Bed(sys.argv[1]), first_warps(sys.argv[1]), False

	def claim(zone: int, flags: list, hour: int, want: int) -> None:
		nonlocal failed
		on, now = heard(bed, zone, warps[zone], flags, hour)
		ok = on == [want]
		failed = failed or not ok
		print("ok  " if ok else "FAIL", f"zone {zone}, flags {[hex(f) for f in flags]}, {hour}:00: {want}"
			  + ("" if ok else f", heard {on}, flags after {[hex(f) for f in now]}"), flush=True)

	for zones, flag, day, night in ROWS:
		for zone in zones:
			if asked and zone not in asked:
				continue
			if zone not in warps:
				print(f"     zone {zone}: no warp to go to, not run")
				continue
			own = struct.unpack("<H", bed.nds.read(ZONES + ZONE_SIZE * zone + 0xA, 2))[0]
			claim(zone, [], DAY, own)
			claim(zone, [flag], DAY, day)
			if night != day:
				claim(zone, [flag], NIGHT, night)
	if not asked:
		failed = not chosen_again(bed, warps[LATER]) or failed
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
