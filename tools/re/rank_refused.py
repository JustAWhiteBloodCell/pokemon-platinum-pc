#!/usr/bin/env python3
"""Rank the script commands the engine refuses by how many of the pass's stopping entries they hold up.

For each entry that the script pass (tests/script_test.cpp with PT_SCRIPT_STOPS) found stopping at a command with no
meaning, the commands reachable from it in its own file are found by the same walk as check_game_scripts.py,
following every jump and call within the file whether taken or not. Those not in src/script/command_ids.h, nor
flow commands, are its refused commands. A command that is an entry's only refused command is its sole blocker: if
the command worked, that entry would no longer stop at a refused command (it may still stop for another reason, and
the walk counts branches the pass would not take). The commands of game-scripts.md's table "Link-only and out of
scope" are left out of the ranking; entries that only they hold up are counted apart. Prints ids and counts only.

Usage: rank_refused.py ROM.nds STOPS.txt [TOP]"""
import collections
import pathlib
import re
import sys

from ndsfs import Narc, Rom
import check_game_scripts as g

ROOT = pathlib.Path(__file__).resolve().parents[2]
IDS = ROOT / "src/script/command_ids.h"
FLOW = {g.END, g.RETURN, g.JUMP, g.IF_JUMP, g.CALL, g.IF_CALL, g.MOVE, g.START}
DOC = ROOT / "docs/re/game-scripts.md"
OUT_OF_SCOPE = "## Link-only and out of scope"


def known() -> set[int]:
	return {int(v) for v in re.findall(r"=\s*(\d+),", IDS.read_text())} | FLOW


def out_of_scope() -> set[int]:
	"""The command ids in the first column of the out-of-scope table, up to the next heading."""
	text = DOC.read_text()
	if OUT_OF_SCOPE not in text:
		raise SystemExit(f"{DOC} has no section '{OUT_OF_SCOPE}'")
	section = text.split(OUT_OF_SCOPE, 1)[1].split("\n## ", 1)[0]
	return {int(m) for m in re.findall(r"^\| (\d+) \|", section, re.M)}


def main() -> int:
	if len(sys.argv) not in (3, 4):
		print(__doc__)
		return 2
	top = int(sys.argv[3]) if len(sys.argv) == 4 else 30
	rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
	ids = {path: i for i, path in rom.names.items()}
	scripts = Narc(rom.file(ids[g.SCRIPTS]))
	lengths, modes, _ = g.source_tables()
	ok = known()
	skipped = out_of_scope()
	only_skipped = 0
	stopping = []
	for line in pathlib.Path(sys.argv[2]).read_text().splitlines():
		parts = line.split()
		if len(parts) == 4 and parts[2] == "command":
			stopping.append((int(parts[0]), int(parts[1]), int(parts[3])))
	appears, sole, pairs = collections.Counter(), collections.Counter(), collections.Counter()
	walked, mismatched = 0, 0
	for f, e, first in stopping:
		s = g.Script(scripts.member(f), lengths, modes)
		if e >= len(s.entries):
			continue
		s.flow([s.entries[e]])
		refused = {op for op, _ in s.commands.values() if op not in ok}
		walked += 1
		mismatched += first not in refused
		if refused and refused <= skipped:
			only_skipped += 1
		refused -= skipped
		for op in refused:
			appears[op] += 1
		if len(refused) == 1:
			sole[next(iter(refused))] += 1
		elif len(refused) == 2:
			pairs[tuple(sorted(refused))] += 1
	print(f"{walked} entries stop at a refused command; {mismatched} whose first stop the walk does not reach")
	print(f"{only_skipped} held up only by the out-of-scope commands {sorted(skipped)} (game-scripts.md), not ranked")
	print("command: entries it alone holds up, entries it holds up with others")
	for op, n in sorted(appears.items(), key=lambda kv: (-sole[kv[0]], -kv[1]))[:top]:
		print(f"  {op}: {sole[op]}, {n}")
	print("pairs that together alone hold up entries:")
	for (a, b), n in pairs.most_common(top // 2):
		print(f"  {a} and {b}: {n}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
