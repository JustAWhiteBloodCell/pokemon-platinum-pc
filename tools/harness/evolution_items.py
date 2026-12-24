"""Evolution by an item from the field bag (docs/re/evolution.md, By an item). From grass-jit.dst the first member becomes
the case's Pokémon, the pocket holds the case's item alone, and the bag's USE gives it to that member: X, Down, A, A,
A, A. Then A is pressed until the scene and its messages are over, or B from the scene's start in a `stop` case.
Printed: the check's calls and its result, the scene's start, the entry and the item's count after it.
Interpreter, a process a case, under a minute each.
usage: run.sh evolution_items.py ROM [CASE ...]
"""
import os
import struct
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import evolution_battle as eb  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Rom  # noqa: E402

ITEMS, MEDICINE = 0x0227E7E0, 0x0227E7E0 + 0x51C   # the pockets of stones and of Rare Candy (saves.md, Bag)
RARE_CANDY, STOCK = 50, 1
FRAMES = 3000


class Case(NamedTuple):
	item: int
	becomes: int
	member: eb.Case
	stop: bool = False


def stone(species: int, used: int, becomes: int, **more) -> Case:
	return Case(used, becomes, eb.Case(species, 20, becomes, **{k: v for k, v in more.items() if k != "stop"}),
	            more.get("stop", False))


THUNDER, DAWN, WATER, SUN = 83, 109, 84, 80
MALE, FEMALE = 0xFF, 0
CASES = {
	"stone": stone(25, THUNDER, 26), "stone-other": stone(25, WATER, 25), "stone-everstone": stone(25, THUNDER, 26, item=eb.EVERSTONE),
	"stone-stop": stone(25, THUNDER, 26, stop=True), "eevee-water": stone(133, WATER, 134),
	"dawn-male": stone(281, DAWN, 475, personality=MALE), "dawn-male-not": stone(281, DAWN, 281, personality=FEMALE),
	"dawn-female": stone(361, DAWN, 478, personality=FEMALE), "dawn-female-not": stone(361, DAWN, 361, personality=MALE),
	"candy": Case(RARE_CANDY, 388, eb.Case(387, 18, 388)), "candy-below": Case(RARE_CANDY, 387, eb.Case(387, 17, 387)),
	"candy-everstone": Case(RARE_CANDY, 387, eb.Case(387, 18, 387, item=eb.EVERSTONE)),
	"candy-stop": Case(RARE_CANDY, 387, eb.Case(387, 18, 387), stop=True),
}


def run(path: str, label: str) -> None:
	c, rom = CASES[label], Rom(Path(path).read_bytes())
	n = Nds(path, rtc=(2026, 1, 1, 12, 5, 0), jit=False)
	n.load(bt.STATES / "grass-jit.dst")
	eb.member(n, eb.PARTY, c.member, rom, c.member.species, (30, 30))
	pocket = MEDICINE if c.item == RARE_CANDY else ITEMS
	n.write(pocket, struct.pack("<HHHH", c.item, STOCK, 0, 0))
	n.run(10)
	frame, scene, log = [0], [], []

	def check(_a, _s):
		log.append(f"check@{frame[0]} mode {n.register('r2')} item {n.register('r3')}")

	def started(_a, _s):
		scene.append(frame[0])
		sp = n.register("r13")
		log.append(f"scene@{frame[0]} stack {[hex(n.u32(sp + 4 * k)) for k in range(6)]}")

	n.hook("exec", eb.CHECK, check)
	n.hook("exec", eb.SCENE, started)

	def tap(key: str, wait: int) -> None:
		n.hold(key)
		n.run(2)
		n.hold()
		n.run(wait)
	tap("x", 30)
	tap("down", 12)
	tap("a", 90)
	if pocket == MEDICINE:
		tap("right", 30)
	tap("a", 40)
	tap("a", 90)   # USE: the party screen
	log.append("|")
	for f in range(FRAMES):
		frame[0] = f
		key = "b" if c.stop and scene else "a"
		n.hold(*((key,) if f % 20 < eb.PRESS_FRAMES and (f == 0 or f > 40) and not (scene and f > scene[0] + 1700) else ()))
		n.run(1)
		if not scene and f > 400:
			break
		if os.environ.get("SHOTS") and f % int(os.environ["SHOTS"]) == 0:
			n.run(1, render=1)
			n.screenshot(Path(os.environ.get("OUT", ".")) / f"{label}-{f:05d}.png")
	species = struct.unpack_from("<H", eb.decoded(n, eb.PARTY)[2]["A"])[0]
	print(f"\n== {label} expected {c.becomes} {'ok' if species == c.becomes else 'DIFFERS'}: {'; '.join(log)}")
	print(f"   0: {eb.line(n, eb.PARTY)}\n   pocket {n.u16(pocket)}x{n.u16(pocket + 2)}", flush=True)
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
