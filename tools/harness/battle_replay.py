"""Replays every recorded battle file through battle_turn_test and fails unless each one agrees (docs/harness.md).

A recorded file is one whose first line is "format battle_turns 2" or "3" (battle_turns.py writes them). The run
fails when no file is replayed, when fewer than --at-least are, when a replay prints no summary, or when a turn
that was played differs. A silent pass on an empty or misread set is the failure this tool is here to stop.

    python3 tools/harness/battle_replay.py build --test build/check-sdk/battle_turn_test --at-least 137
"""
import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

FORMATS = ("format battle_turns 2", "format battle_turns 3", "format battle_turns 4")
SUMMARY = re.compile(r"(\d+) played, (\d+) the same, (\d+) refused")


def recorded(folder: Path, skip: tuple[str, ...] = ()) -> list[Path]:
	"""The recorded battle files in `folder`, by name, without those whose name holds one of `skip`."""
	found = []
	for path in sorted(folder.glob("*.txt")):
		if any(s in path.name for s in skip):
			continue
		with path.open(encoding="utf-8", errors="replace") as f:
			if f.readline().rstrip("\n") in FORMATS:
				found.append(path)
	return found


def verdict(output: str) -> tuple[bool, str]:
	"""Whether one replay's output agrees: every turn played but refused is the same. Returns (agrees, summary)."""
	m = SUMMARY.search(output)
	if not m:
		return False, "no summary"
	played, same, refused = (int(x) for x in m.groups())
	return played - refused == same and played > 0, m.group(0)


def judge(results: list[tuple[str, bool, str]], at_least: int) -> list[str]:
	"""The problems with a whole run: too few files, then each file that does not agree."""
	problems = []
	if len(results) == 0 or len(results) < at_least:
		problems.append(f"replayed {len(results)} files, expected at least {max(at_least, 1)}")
	problems += [f"{name}: {summary}" for name, agrees, summary in results if not agrees]
	return problems


def main() -> int:
	p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	p.add_argument("folder", type=Path)
	p.add_argument("--test", type=Path, required=True, help="the built battle_turn_test")
	p.add_argument("--at-least", type=int, default=1, help="the fewest files the run must replay")
	p.add_argument("--skip", action="append", default=[], help="leave out files whose name holds this")
	a = p.parse_args()
	results = []
	for path in recorded(a.folder, tuple(a.skip)):
		run = subprocess.run([str(a.test)], env={**os.environ, "PT_BATTLE_TURNS": str(path)},
		                     capture_output=True, text=True, check=False)
		agrees, summary = verdict(run.stdout + run.stderr)
		results.append((path.name, agrees, summary))
	problems = judge(results, a.at_least)
	for line in problems:
		print(line)
	print(f"replayed {len(results)} files, {len(problems)} problems")
	return 1 if problems else 0


if __name__ == "__main__":
	sys.exit(main())
