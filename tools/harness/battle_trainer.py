#!/usr/bin/env python3
"""A trainer's Pokémon as the game builds them, recorded for the engine (docs/re/trainers.md, "Building a trainer's
Pokémon").

	battle_trainer.py record ROM [--out FILE] [--trainers N ...]   one line per trainer

The trainers: the first single-battle trainer of each class, and the first of each difficulty and of each party format
not already among them. Each battle is started by command 229 written into a script (script_commands.py's `patched`,
from its house state, where the player has no Pokémon), and 900 frames later the enemy battler is read: species,
level, the five stats, HP, maximum HP, moves, PP, the IVs word (+0x14), the personality (+0x68), then the two types
(+0x24) and the ability (+0x27). --trainers records those trainers in place of the chosen ones. Prints numbers
only. Interpreter; run with the host's Python: each batch runs in its own process through run.sh."""
import argparse
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT  # noqa: E402

HERE = Path(__file__).resolve().parent
ENTRY = {0: 8, 1: 16, 2: 10, 3: 18}   # party entry size by format (trainers.md)


def chosen(rom_path: str) -> list[int]:
	rom = Rom(Path(rom_path).read_bytes())
	names = {p: i for i, p in rom.names.items()}
	records = Narc(rom.file(names["poketool/trainer/trdata.narc"]))
	parties = Narc(rom.file(names["poketool/trainer/trpoke.narc"]))
	classes, difficulties, formats, out = set(), set(), set(), []
	for t in range(1, 928):
		r = records.member(t)
		if r[3] == 0 or r[0x10] != 0:
			continue
		lead = parties.member(t)[:ENTRY[r[0]]]
		new = r[1] not in classes or lead[0] not in difficulties or r[0] not in formats
		classes.add(r[1])
		difficulties.add(lead[0])
		formats.add(r[0])
		if new:
			out.append(t)
	return out


def run_batch(rom: str, trainers: list[int], out: Path) -> None:
	from battle_force import BATTLERS, BATTLER_SIZE  # noqa: E402
	from script_commands import ROOT as R, Nds, patched, words  # noqa: E402
	n = Nds(rom, jit=False, battery=R / ".harness/battery/field_timing")
	lines = []
	for t in trainers:
		patched(n, words(229, t, 0, 2))
		n.run(900)
		b = n.read(BATTLERS + BATTLER_SIZE, BATTLER_SIZE)
		w = lambda o: b[o] | b[o + 1] << 8  # noqa: E731
		d = lambda o: int.from_bytes(b[o:o + 4], "little")  # noqa: E731
		fields = [w(0), b[0x34], *(w(2 + 2 * k) for k in range(5)), w(0x4C), w(0x50), *(w(0xC + 2 * k) for k in range(4)),
		          *b[0x2C:0x30]]
		lines.append(f"trainer {t} " + " ".join(map(str, fields)) + f" {d(0x14):08x} {d(0x68):08x}"
		             f" {b[0x24]} {b[0x25]} {b[0x27]}")
	out.write_text("\n".join(lines) + "\n")
	n.close()


def record(rom: str, out: Path, only: list[int]) -> int:
	trainers = only or chosen(rom)
	workers = max(1, (os.cpu_count() or 2) // 2)
	parts = [ROOT / ".harness" / "work" / f"battle_trainer-{i}.txt" for i in range(workers)]
	for stale in (ROOT / ".harness" / "work").glob("battle_trainer-*.txt"):
		stale.unlink()   # an earlier run's parts, perhaps more of them
	procs = [subprocess.Popen([str(HERE / "run.sh"), __file__, "batch", rom, str(parts[i]),
	                           *map(str, trainers[i::workers])], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
	                          text=True) for i in range(workers) if trainers[i::workers]]
	failed = 0
	for p in procs:
		_, err = p.communicate()
		if p.returncode != 0:
			failed += 1
			print(f"a batch failed\n{err[-1500:]}")
	lines = [line for part in parts if part.exists() for line in part.read_text().splitlines()]
	out.write_text("\n".join(lines) + "\n")
	print(f"recorded {len(lines)} of {len(trainers)} trainers in {out}")
	return 1 if failed or len(lines) != len(trainers) else 0


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("command", choices=["record", "batch"])
	ap.add_argument("rom")
	ap.add_argument("rest", nargs="*")
	ap.add_argument("--out", type=Path, default=ROOT / "build" / "battle_trainer.txt")
	ap.add_argument("--trainers", type=int, nargs="*", default=[])
	a = ap.parse_args()
	if a.command == "batch":
		run_batch(a.rom, [int(t) for t in a.rest[1:]], Path(a.rest[0]))
		return 0
	return record(a.rom, a.out, a.trainers)


if __name__ == "__main__":
	sys.exit(main())
