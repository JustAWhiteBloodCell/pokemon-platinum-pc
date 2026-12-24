"""Evolution after a battle (docs/re/evolution.md). From two-wild-interp.dst (made by `battle_turns.py state ROM`),
party member 0 becomes the case's Pokémon in every copy of its entry, one point of experience short of the case's
level, and the wild one gets 1 HP: the win gives the level. A is pressed until the field draws again after the battle; in a `stop` or a
`press-` case one press of B comes in the scene, and `held` holds B from before the change. The `heard` cases print the
sounds, cries and music from the scene's start. The time of day and the zone the check reads are the case's. Printed:
the check's calls, when the species changes in the save's party, the entry, the bag's Poké Balls, the party's size, the
Pokédex bits, and every write to the field's generator from the check on. With SHOTS=N a picture every N frames goes to
the folder OUT. Interpreter, a process a case, about 20 s.
usage: run.sh evolution_battle.py ROM [CASE ...]
"""
import os
import struct
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(1, str(Path(__file__).resolve().parents[1] / "re"))
import battle_turns as bt  # noqa: E402
from battle_doubles import ITEM, MOVES, PP  # noqa: E402
from nds import Nds, lcg_draws  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

BLOCK0 = 0x0227E1B0
PARTY, ENTRY = BLOCK0 + 0xA0, 0xEC
CLOCK_HOUR, ZONE = BLOCK0 + 0x24, BLOCK0 + 0x1280
CAUGHT, SEEN = BLOCK0 + 0x132C, BLOCK0 + 0x136C
BALLS, POKE_BALL = BLOCK0 + 0x630 + 0x6BC, 4
FIELD_RNG = 0x021BFB14
CHECK = 0x02076B94     # the check of one member (the explainer named it)
SCENE = 0x0207AE68     # the scene's start (the same)
OPEN = 3               # an entry's flags while the game reads or changes it
# The routines that start a sound, a cry and music, stop a sound, and fade music (sound.md).
HEARD = {"sound": 0x02005748, "cry": 0x02005844, "music": 0x0200549C, "field-music": 0x02004550, "stop": 0x020057A4, "fade": 0x0200564C}
MUSIC = 0x021BEB04      # the music that plays, and the word beside it (sound.md)
SETTLE = 300
PRESS_FRAMES, B_HELD_AT, HELD_FRAMES = 6, 120, 1000
FRAMES = 9000          # the most a case takes
TWISTER = (0x021BFB18, 624 * 4)   # the other generator's table (rng.md, G2)
BACK_LR = 0x022460EB   # the field's first draw as it is loaded again after the battle
RIBBONS = (("A", 0x1C), ("B", 0x14), ("C", 0x18))  # the three ribbon words (saves.md, Party entry)
OUTLASTS = 999         # the HP of the trainer's second in a lost case


# One press of B this many frames after the scene's start, and whether it stops the change.
B_PRESSES = {p: 248 <= p <= 640 for p in (120, 240, 242, 244, 246, 248, 250, 280, 400, 600, 610, 620, 630, 640, 650, 850)}


class Case(NamedTuple):
	species: int
	level: int                   # the level the win gives
	becomes: int                 # the species expected after the battle
	friendship: int = 70         # before the win, which adds to it (battle.md, Friendship)
	item: int = 0
	moves: tuple = (33,)
	personality: int = 0
	attack: int = 0              # IVs
	defence: int = 0
	beauty: int = 0
	hour: int = 12
	value: int | None = None     # the map's value, put in the check's argument
	zone: int = 0                # the zone as the battle starts, from the field; 0: as it is
	second: tuple = ()           # member 1: (species, item, level the battle can give it)
	members: int = 2
	balls: int = 0               # Poké Balls in the bag
	stop: bool = False           # B in the scene
	held: bool = False           # B held down from B_HELD_AT frames after the scene's start
	marked: bool = False         # markings and ribbons on the member
	press: int = 0               # one press of B this many frames after the scene's start
	name: tuple = ()             # a nickname's character codes
	hp: int = 0                  # the HP it fights with; 0: as it is
	heard: bool = False          # the sounds, cries and music the scene asks for are printed
	lost: bool = False           # a trainer's first gives the level, the second beats the player


EXP_SHARE, EVERSTONE, OVAL_STONE, RAZOR_FANG, RAZOR_CLAW = 216, 229, 110, 327, 326
BOX = 301                        # a character code for a nickname


def cases() -> dict[str, Case]:
	turtwig = Case(387, 18, 388)
	out = {
		"level": turtwig,
		"level-below": turtwig._replace(level=17, becomes=387),
		"level-above": turtwig._replace(level=25),
		"stop": turtwig._replace(becomes=387, stop=True),
		"ability-even": Case(403, 15, 404), "ability-odd": Case(403, 15, 404, personality=0x7D),
		"four": Case(5, 36, 6, moves=(33, 45, 39, 43)),
		"fang-stop": Case(207, 30, 207, item=RAZOR_FANG, hour=22, stop=True),
		"everstone": turtwig._replace(becomes=387, item=EVERSTONE),
		"named": turtwig._replace(name=(BOX, BOX + 1)),
		"hurt": turtwig._replace(hp=9),
		"lost": turtwig._replace(becomes=387, lost=True, members=1),
		"beauty-169": Case(349, 30, 349, beauty=169), "beauty-170": Case(349, 30, 350, beauty=170),
		"friend-219": Case(42, 30, 42, friendship=217), "friend-220": Case(42, 30, 169, friendship=218),
		"above": Case(236, 20, 106, attack=31), "below": Case(236, 20, 107, defence=31), "equal": Case(236, 20, 237),
		"above-19": Case(236, 19, 236, attack=31),
		"high-4": Case(265, 7, 266, personality=0x00040000), "high-5": Case(265, 7, 268, personality=0x00050000),
		"high-14": Case(265, 7, 266, personality=0x000E0003), "high-19": Case(265, 7, 268, personality=0x00130003),
		"move-without": Case(108, 40, 108), "move": Case(108, 40, 463, moves=(33, 205)),
		"beside-without": Case(458, 20, 458), "beside": Case(458, 20, 226, second=(223, 0, 5)),
		"male": Case(412, 20, 414, personality=0xFF), "female": Case(412, 20, 413, personality=0),
		"combee-male": Case(415, 21, 415, personality=0xFF), "combee-female": Case(415, 21, 416, personality=0),
		"oval-day": Case(440, 10, 113, item=OVAL_STONE), "oval-night": Case(440, 10, 440, item=OVAL_STONE, hour=22),
		"oval-stop": Case(440, 10, 440, item=OVAL_STONE, stop=True),
		"fang-day": Case(207, 30, 207, item=RAZOR_FANG), "fang-night": Case(207, 30, 472, item=RAZOR_FANG, hour=22),
		"claw-fang": Case(215, 30, 215, item=RAZOR_FANG, hour=22), "claw-night": Case(215, 30, 461, item=RAZOR_CLAW, hour=22),
		"shed-none": Case(290, 20, 291), "shed": Case(290, 20, 291, balls=3),
		"shed-named": Case(290, 20, 291, balls=1, name=(BOX, BOX + 1), item=17), "shed-hurt": Case(290, 20, 291, balls=1, hp=9),
		"shed-six": Case(290, 20, 291, balls=3, members=6), "shed-stop": Case(290, 20, 290, balls=3, stop=True),
		"both": turtwig._replace(second=(265, EXP_SHARE, 7)),
		"traded": Case(64, 40, 64),
		"value-24": Case(82, 40, 462, value=24), "value-24-nose": Case(299, 40, 476, value=24),
		"value-0": Case(82, 40, 82, value=0), "value-25-magneton": Case(82, 40, 82, value=25),
		"value-25": Case(133, 20, 470, value=25), "value-26": Case(133, 20, 471, value=26),
		"value-first": Case(133, 20, 470, value=25, friendship=240),
		"zone-203": Case(133, 20, 470, zone=203), "zone-385": Case(133, 20, 471, zone=385), "zone-207": Case(82, 40, 462, zone=207),
		"zone-208": Case(82, 40, 462, zone=208), "zone-343": Case(82, 40, 82, zone=343), "zone-other": Case(133, 20, 133, zone=342),
	}
	for hour in (3, 4, 9, 10, 17, 19, 20, 23):
		night = hour >= 20 or hour < 4
		out[f"eevee-{hour}"] = Case(133, 20, 197 if night else 196, friendship=240, hour=hour)
	out["held"] = turtwig._replace(held=True)
	for press, stops in B_PRESSES.items():
		out[f"press-{press}"] = turtwig._replace(press=press, becomes=387 if stops else 388)
	out["heard"], out["heard-stop"] = turtwig._replace(heard=True), turtwig._replace(heard=True, becomes=387, stop=True)
	out["heard-four"] = Case(5, 36, 6, moves=(33, 45, 39, 43), heard=True)
	out["shed-marked"] = Case(290, 20, 291, balls=1, marked=True)
	out["known"] = Case(290, 20, 291, moves=(33, 104))
	return out


CASES = cases()


def decoded(n: Nds, at: int) -> tuple[int, int, dict, bytearray]:
	pid, flags, check = struct.unpack("<IHH", n.read(at, 8))
	halves, values = list(struct.unpack("<64H", n.read(at + 8, 128))), list(struct.unpack("<50H", n.read(at + 0x88, 100)))
	if not flags & OPEN:   # else the game is at work on the entry, which is plain meanwhile
		halves, values = bt.crypt(halves, check), bt.crypt(values, pid)
	order = bt.ORDERS[(pid >> 13 & 31) % 24]
	sections = {c: bytearray(struct.pack("<16H", *halves[16 * k:16 * k + 16])) for k, c in enumerate(order)}
	return pid, flags, sections, bytearray(struct.pack("<50H", *values))


def whole(n: Nds, at: int) -> bool:
	"""Whether the entry's checksum holds."""
	_, _, sections, _ = decoded(n, at)
	return sum(sum(struct.unpack("<16H", bytes(v))) for v in sections.values()) & 0xFFFF == n.u16(at + 6)


def encode(n: Nds, at: int, pid: int, flags: int, sections: dict, values: bytearray) -> None:
	halves = list(struct.unpack("<64H", b"".join(bytes(sections[c]) for c in bt.ORDERS[(pid >> 13 & 31) % 24])))
	check = sum(halves) & 0xFFFF
	n.write(at, struct.pack("<IHH", pid, flags, check) + struct.pack("<64H", *bt.crypt(halves, check))
	        + struct.pack("<50H", *bt.crypt(list(struct.unpack("<50H", bytes(values))), pid)))


def line(n: Nds, at: int) -> str:
	pid, fl, s, v = decoded(n, at)
	a, b, c, d = (s[k] for k in "ABCD")
	name = list(struct.unpack_from("<11H", c))
	name = name[:name.index(0xFFFF)] if 0xFFFF in name else name
	return (f"species {a[0] | a[1] << 8} item {a[2] | a[3] << 8} exp {struct.unpack_from('<I', a, 8)[0]} friendship {a[12]} "
	        f"ability {a[13]} moves {struct.unpack_from('<4H', b)} pp {tuple(b[8:12])} named {b[0x13] >> 7} gender {b[0x18]:#x} "
	        f"level {v[4]} stats {struct.unpack_from('<7H', v, 6)} status {struct.unpack_from('<I', v)[0]} ball {d[0x1B]} "
	        f"markings {a[0x0E]:#x} ribbons {[s[name][at] for name, at in RIBBONS]} "
	        f"name {name} pid {pid:#x} flags {fl}")


def member(n: Nds, at: int, c: Case, rom: Rom, species: int, hp: tuple | None) -> None:
	ids = {path: i for i, path in rom.names.items()}
	personal = Narc(rom.file(ids["poketool/personal/pl_personal.narc"])).member(species)
	table = Narc(rom.file(ids["poketool/personal/pl_growtbl.narc"])).member(personal[0x13])
	_, flags, s, v = decoded(n, at)
	struct.pack_into("<H", s["A"], 0, species)
	struct.pack_into("<H", s["A"], 2, c.item)
	struct.pack_into("<I", s["A"], 8, struct.unpack_from("<I", table, 4 * c.level)[0] - 1)
	s["A"][12], s["A"][13] = c.friendship, personal[0x16]
	s["A"][16:22] = bytes(6)
	s["A"][0x17] = c.beauty
	if c.marked:
		s["A"][0x0E] = 0x3F
		for section, word in RIBBONS:
			s[section][word] = 1
	moves = (*c.moves, 0, 0, 0)[:4]
	struct.pack_into("<4H", s["B"], 0, *moves)
	s["B"][8:12] = bytes(35 if m else 0 for m in moves)
	struct.pack_into("<I", s["B"], 0x10, c.attack << 5 | c.defence << 10 | (1 << 31 if c.name else 0))
	ratio, low = personal[0x10], c.personality & 0xFF
	female = ratio == 254 or (ratio not in (0, 255) and low < ratio)
	s["B"][0x18] = s["B"][0x18] & ~6 | (4 if ratio == 255 else 2 if female else 0)
	if c.name:
		struct.pack_into(f"<{len(c.name) + 1}H", s["C"], 0, *c.name, 0xFFFF)
	v[4] = c.level - 1
	if hp:
		struct.pack_into("<2H", v, 6, *hp)
	encode(n, at, c.personality, flags, s, v)


def from_field(n: Nds, c: Case) -> None:
	"""battle_turns.make_two's wild battle with the case's party size and Poké Balls, the zone word written once the
	encounter is drawn."""
	n.load(bt.STATES / "grass-jit.dst")
	pid, flags, sections, values = decoded(n, PARTY)
	for k in range(1, c.members):   # copies told apart by their personality
		encode(n, PARTY + ENTRY * k, pid ^ k, flags, sections, values)
	n.write(PARTY - 4, bytes([c.members]))
	if c.balls:
		n.write(BALLS, bt.u16(POKE_BALL) + bt.u16(c.balls))
	n.write(0x0229F9F0, bytes([5]))
	n.pin_rng(0x12345678)
	n.hold("right")
	for _ in range(30):
		n.run(1)
		if lcg_draws(0x12345678, n.u32(FIELD_RNG), 10) == 3:
			break
	n.pin_rng(0xD7210DFF)
	if c.zone:
		n.w32(ZONE, c.zone)
	n.run(60)
	n.hold()
	n.run(900)


def lose(n: Nds) -> None:
	"""Once the trainer's second is out, it outlasts the player, whose Pokémon has 1 HP."""
	foe = bt.BATTLERS + bt.BATTLER_SIZE
	if n.u16(foe + bt.HP) > 1 and n.u16(bt.BATTLERS + bt.HP) > 0:
		n.write(foe + bt.MAX_HP, bt.u16(OUTLASTS))
		n.write(foe + bt.HP, bt.u16(OUTLASTS))
		n.write(bt.BATTLERS + bt.HP, bt.u16(1))


def keys(c: Case, f: int, since: int) -> tuple:
	"""The keys held on frame f, `since` frames after the scene's start: A pressed again and again, or the case's B."""
	first = B_HELD_AT if c.held else c.press
	if since and first and first - PRESS_FRAMES <= since < (HELD_FRAMES if c.held else first + PRESS_FRAMES):
		return ("b",) if since >= first else ()
	return ("b" if c.stop and since else "a",) if f % 20 < PRESS_FRAMES else ()


def run(path: str, label: str) -> None:
	c, rom = CASES[label], Rom(Path(path).read_bytes())
	n = Nds(path, rtc=(2026, 1, 1, c.hour, 5, 0), jit=False)
	if c.zone or c.balls or c.members > 2:
		from_field(n, c)
	else:
		n.load(bt.STATES / (bt.TRAINER if c.lost else bt.TWO))
	if c.lost:   # the trainer has a copy of its first as a second
		for at in bt.TRAINER_PARTIES:
			n.write(at + ENTRY, n.read(at, ENTRY))
			n.write(at - 4, bytes([2]))
	hp = (c.hp or n.u16(bt.BATTLERS + bt.HP), n.u16(bt.BATTLERS + bt.MAX_HP))
	copies = bt.party_copies(n)
	firsts = [at for at in copies if n.u32(at - 4) <= 6]   # the count is the word before the first entry
	for at in firsts:
		if c.second:
			species, item, level = c.second
			member(n, at + ENTRY, Case(species, level, 0, item=item), rom, species, None)
		member(n, at, c, rom, c.species, hp)
		if c.members == 1:
			n.write(at - 4, bytes([1]))
	n.write(bt.BATTLERS, bt.u16(c.species))
	n.write(bt.BATTLERS + bt.HP, bt.u16(hp[0]))
	n.write(bt.BATTLERS + bt.LEVEL, bytes([c.level - 1]))
	moves = (*c.moves, 0, 0, 0)[:4]   # the battle writes these back over the entry's
	n.write(bt.BATTLERS + MOVES, struct.pack("<4H", *moves))
	n.write(bt.BATTLERS + PP, bytes(35 if m else 0 for m in moves))
	n.write(bt.BATTLERS + ITEM, bt.u16(c.item))
	n.write(bt.BATTLERS + bt.BATTLER_SIZE + bt.HP, bt.u16(1))
	frame, log, scene, draws, tables = [0], [], [], [], []

	def check(_a, _s):
		n.w32(CLOCK_HOUR, c.hour)
		if c.value is not None:
			n.set_register("r3", c.value)
		sp = n.register("r13")
		log.append(f"check@{frame[0]} hp {n.u16(bt.BATTLERS + bt.HP)} {n.u16(bt.BATTLERS + bt.BATTLER_SIZE + bt.HP)} lr {n.register('r14'):#x} r {[hex(n.register(f'r{k}')) for k in range(4)]} "
		           f"stack {[hex(n.u32(sp + 4 * k)) for k in range(3)]}")

	def started(_a, _s):
		if not scene:
			tables.append(n.read(*TWISTER))
		scene.append(frame[0])
		sp = n.register("r13")
		log.append(f"scene@{frame[0]} lr {n.register('r14'):#x} r {[hex(n.register(f'r{k}')) for k in range(4)]} "
		           f"stack {[hex(n.u32(sp + 4 * k)) for k in range(6)]}")
	n.hook("exec", CHECK, check)
	n.hook("exec", SCENE, started)
	n.hook("write", FIELD_RNG, lambda a, _s: draws.append((frame[0], hex(n.register("r14")))), size=4)
	if c.heard:
		for name, at in HEARD.items():
			n.hook("exec", at, lambda a, _s, name=name: scene and log.append(f"{name} {n.register('r0')}, {n.register('r1')} +{frame[0] - scene[0]}"))
	species, music = c.species, ()
	for f in range(FRAMES):
		frame[0] = f
		n.hold(*keys(c, f, f - scene[0] if scene else 0))
		n.run(1)
		if c.lost:
			lose(n)
		if c.heard and scene and (n.u16(MUSIC), n.u16(MUSIC + 2)) != music:
			music = (n.u16(MUSIC), n.u16(MUSIC + 2))
			log.append(f"playing {music} +{f - scene[0]}")
		if any(d[1] == hex(BACK_LR) for d in draws[-8:]):
			if tables:
				log.append(f"twister {'kept' if tables[0] == n.read(*TWISTER) else 'CHANGED'}")
			break
		if f % 4 == 0:
			now = struct.unpack_from("<H", decoded(n, PARTY)[2]["A"])[0]
			if now != species:
				log.append(f"species {now}@{f}")
				species = now
		if os.environ.get("SHOTS") and f % int(os.environ["SHOTS"]) == 0:
			n.run(1, render=1)
			n.screenshot(Path(os.environ.get("OUT", ".")) / f"{label}-{f:05d}.png")
	n.hold()
	n.run(60)   # the last writes
	for _ in range(SETTLE):   # a frame can end while the game has an entry open
		if all(whole(n, PARTY + ENTRY * k) for k in range(n.u8(PARTY - 4))):
			break
		n.run(1)
	species = struct.unpack_from("<H", decoded(n, PARTY)[2]["A"])[0]
	ok = species == c.becomes and any(entry.startswith("check") for entry in log) != c.lost
	print(f"\n== {label} expected {c.becomes} {'ok' if ok else 'DIFFERS'}: {'; '.join(log)}")
	for k in range(n.read(PARTY - 4, 1)[0]):
		print(f"   {k}: {line(n, PARTY + ENTRY * k)}")
	bits = [(s, n.u8(CAUGHT + (s - 1) // 8) >> (s - 1) % 8 & 1, n.u8(SEEN + (s - 1) // 8) >> (s - 1) % 8 & 1)
	        for s in sorted({c.species, c.becomes, 292})]
	print(f"   balls {n.u16(BALLS)}x{n.u16(BALLS + 2)} dex {bits} draws {draws[:12]}", flush=True)
	n.close()


def main() -> int:
	rom, names = sys.argv[1], sys.argv[2:]
	if len(names) == 1:
		run(rom, names[0])
		return 0
	for name in names or CASES:   # one emulator a process
		subprocess.run([sys.executable, __file__, rom, name], check=True)
	return 0


if __name__ == "__main__":
	sys.exit(main())
