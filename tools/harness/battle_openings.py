#!/usr/bin/env python3
"""A battle's opening, from its start to the first choice (docs/re/battle-doubles.md, Double battles: the opening).

	battle_openings.py record ROM [--kinds one pair multi single] [--out FILE]   play every case below in each kind

The kinds, started as battle_doubles.py starts them: `one`, a trainer with two Pokemon; `pair`, two single trainers;
`multi`, a partner beside the player; `single`, one trainer in a single battle, battlers 0 and 1 only. The state is kept from the battle's start; each case writes its battler fields
there, long before the leads' abilities act, and lets the opening play. Recorded: the battlers at the start, the
generator before the first draw and before the first draw of the enemies' choice, each draw's return address, then the
battlers and the weather. Interpreter; each kind runs in its own process. Prints numbers only."""
import argparse
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_doubles  # noqa: E402
from battle_doubles import (ABILITY, BATTLE_RNG, BATTLER_SIZE, BATTLERS, CONTEXT, FIRST_CHOICE, ITEM, SETUP,  # noqa: E402
                            SWITCH_DRAWS, WORK, battler_line, moves, start, u16)
from nds import ROOT, Nds  # noqa: E402

FORMAT = "format battle_openings 1"
KINDS = {"one": {}, "pair": {"pair": True}, "multi": {"multi": True}, "single": {}}
SINGLE = 204   # a trainer of one Pokemon
SPEED, WEATHER = 0x06, 0x180   # WEATHER in the battle context
LIMIT = 9000   # frames from the start by which the first choice has come: each ability that acts prints its lines
PLAIN, TRACE, INTIMIDATE, DRIZZLE, SAND, PRESSURE, FOREWARN, ANTICIPATION, FRISK, HYPER_CUTTER, MOLD_BREAKER = \
	50, 36, 22, 2, 45, 46, 108, 107, 119, 52, 104
SPLASH, TACKLE, GROWL, EMBER, FISSURE = 150, 33, 45, 52, 90
RISING, FALLING, TIED = (10, 20, 30, 40), (40, 30, 20, 10), (20, 20, 20, 20)
BLANK = {f: v for b in range(4) for f, v in {**moves(b, TACKLE), (b, ITEM): u16(0)}.items()}


def case(held: dict, speeds: tuple = RISING, edits: dict | None = None) -> dict:
	"""The writes of one case: `held` by battler, Run Away elsewhere."""
	return {**BLANK, **{(b, ABILITY): bytes([held.get(b, PLAIN)]) for b in range(4)},
	        **{(b, SPEED): u16(s) for b, s in enumerate(speeds)}, **(edits or {})}


CASES = {
	**{f"plain-{name}": case({}, speeds) for name, speeds in (("rising", RISING), ("tied", TIED), ("two", (20, 10, 20, 9)))},
	**{f"intimidate-{b}": case({b: INTIMIDATE}) for b in range(4)},
	"intimidate-all": case({b: INTIMIDATE for b in range(4)}, TIED),
	"intimidate-kept": case({0: INTIMIDATE, 1: HYPER_CUTTER}),
	**{f"weather-{name}": case({0: DRIZZLE, 3: SAND}, speeds) for name, speeds in (("rising", RISING), ("falling", FALLING))},
	"weather-tied": case({0: DRIZZLE, 3: SAND}, TIED),
	"weather-allies": case({1: SAND, 3: DRIZZLE}, FALLING),
	**{f"pressure-{b}": case({b: PRESSURE}) for b in (0, 3)},
	**{f"mold-{b}": case({b: MOLD_BREAKER}) for b in (0, 3)},
	**{f"forewarn-tie-{b}": case({b: FOREWARN}) for b in (0, 3)},
	"forewarn-none-0": case({0: FOREWARN}, edits={**moves(1, SPLASH), **moves(3, GROWL, SPLASH)}),
	"forewarn-none-3": case({3: FOREWARN}, edits={**moves(0, SPLASH), **moves(2, GROWL, SPLASH)}),
	"forewarn-one-0": case({0: FOREWARN}, edits={**moves(1, FISSURE), **moves(3, TACKLE, TACKLE)}),
	**{f"anticipation-{b}": case({b: ANTICIPATION}, edits={f: v for x in range(4) for f, v in moves(x, EMBER, FISSURE).items()})
	   for b in (0, 3)},
	**{f"frisk-{b}": case({b: FRISK}, edits={(x, ITEM): u16(78) for x in range(4) if x != b}) for b in (0, 3)},
	**{f"trace-{b}{'-tied' if speeds is TIED else ''}": case({b: TRACE, b ^ 1: INTIMIDATE, b ^ 3: DRIZZLE}, speeds)
	   for b in range(4) for speeds in (RISING, TIED)},
	**{f"frisk-none-{b}": case({b: FRISK}) for b in (0, 3)},
	**{f"frisk-at-{b}": case({0: FRISK}, edits={(b, ITEM): u16(78)}) for b in (1, 3)},
	"forewarn-late": case({0: FOREWARN}, edits={**moves(1, GROWL, TACKLE), **moves(3, SPLASH, EMBER)}),
	**{f"order-{name}": case({0: FRISK, 3: FOREWARN}, speeds) for name, speeds in (("rising", RISING), ("falling", FALLING))},
	"trace-both": case({0: TRACE, 2: TRACE, 1: INTIMIDATE, 3: SAND}, TIED),
	"trace-foe": case({0: TRACE, 3: TRACE, 1: INTIMIDATE, 2: DRIZZLE}),
}


def play(rom: str, kind: str, out: Path) -> None:
	n = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
	count = 2 if kind == "single" else 4
	if kind == "single":
		battle_doubles.TRAINER = SINGLE
	start(n, kind == "pair", **KINDS[kind])
	WORK.mkdir(parents=True, exist_ok=True)
	begin = WORK / f"opening-{kind}.dst"
	n.save(begin)
	lines: list[str] = []
	draws: list[tuple[int, int]] = []
	for k, (name, edits) in enumerate(CASES.items()):
		n.load(begin)
		n.run(2)
		for (b, offset), data in edits.items():
			if b < count:
				n.write(BATTLERS + BATTLER_SIZE * b + offset, data)
		seed = (0x3C000000 + 0x2F4051F * k) & 0xFFFFFFFF
		n.w32(BATTLE_RNG, seed)
		before = [battler_line(n, b) for b in range(count)]
		from_frame = n.frame
		draws.clear()
		after: list[str] = []

		def on_draw(a, s):
			lr = n.register("r14")
			if lr in SWITCH_DRAWS | {SETUP} and not after:
				if lr == SETUP and draws and draws[-1][0] == FIRST_CHOICE:
					draws.pop()   # the choice's own pick of a foe; an earlier one is Forewarn's
				after.extend(f"end {b} {battler_line(n, b)}" for b in range(count))
				after.append(f"weather {n.u32(CONTEXT + WEATHER)}")
			if not after:
				draws.append((lr, n.u32(BATTLE_RNG)))
		n.hook("write", BATTLE_RNG, on_draw, size=4)
		while not after and n.frame - from_frame < LIMIT:
			n.run(1)
		n.hook("write", BATTLE_RNG, None)
		if not after:
			raise SystemExit(f"battle_openings: {kind}-{name}: no choice in {LIMIT} frames")
		lines += [f"opening {kind}-{name}", *(f"battler {b} {line}" for b, line in enumerate(before)),
		          f"rng {seed:08x} {draws[-1][1] if draws else seed:08x}",
		          "draws " + " ".join(f"{lr:08x}" for lr, _ in draws), *after]
	out.write_text("\n".join(lines) + "\n")
	n.close()


def main() -> None:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("what", choices=("record", "play"))
	ap.add_argument("rom")
	ap.add_argument("--kinds", nargs="+", default=list(KINDS), choices=list(KINDS))
	ap.add_argument("--out", type=Path, default=WORK / "battle_openings.txt")
	a = ap.parse_args()
	if a.what == "play":
		play(a.rom, a.kinds[0], a.out)
		return
	text = [FORMAT]
	for kind in a.kinds:
		part = a.out.with_suffix(f".{kind}")
		subprocess.run([sys.executable, __file__, "play", a.rom, "--kinds", kind, "--out", str(part)], check=True)
		text.append(part.read_text().rstrip("\n"))
		part.unlink()
	a.out.write_text("\n".join(text) + "\n")
	print(f"wrote {a.out}: {sum(t.count('opening ') for t in text)} openings")


if __name__ == "__main__":
	main()
