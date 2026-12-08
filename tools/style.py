#!/usr/bin/env python3
"""Style rules of docs/steering/code.md that a script can see, as a ratchet.

Counts, per module under src/, the places that break a rule. The gate fails when a module's count rises above the
baseline in tools/style_baseline.json; a count may fall freely. The baseline is per module, not per file, so moving
code between files of one module changes nothing.

usage: style.py            print the counts and what rose
       style.py --update   write the current counts as the baseline (only lower them, unless the user says so)
"""
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
BASELINE = ROOT / "tools" / "style_baseline.json"
STEERING = "docs/steering/code.md"

# More than two values travel in a struct with named fields (code.md, Structure).
TUPLE = re.compile(r"\bstd::tuple\s*<")
# A number of three or more hex digits is an address, an id or a mask, and needs a name (code.md, Numbers).
HEX = re.compile(r"\b0[xX][0-9a-fA-F]{3,}\b")
# Where a name is given: a constant, an enumerator, or a table of them.
NAMING = re.compile(r"\bconstexpr\b|\bconst\s+[\w:<>, ]+\s+k[A-Z]\w*|^\s*k?[A-Z]\w*\s*=\s*0[xX]|^\s*\{?\s*0[xX][0-9a-fA-F]+\s*,")
# One subject compared with many ids is behaviour by kind in a chain, not a table of handlers (code.md, Structure).
COMPARE = re.compile(r"([A-Za-z_][\w.]*(?:->\w+)*(?:\(\))?)\s*==\s*([A-Za-z_]\w*::\w+|0[xX][0-9a-fA-F]+|\d+)\b")
CHAIN_LIMIT = 4  # distinct ids one subject may be compared with in a module before it wants a table
RULES = ("tuple", "hex", "chain")


def module_of(path):
	parts = pathlib.PurePosixPath(path).parts
	return "/".join(parts[:2]) if len(parts) > 2 else parts[0]


def without_strings(line):
	return re.sub(r'"(?:\\.|[^"\\])*"', '""', line)


def counts_in(path, text):
	"""Rule counts of one file, and the subjects it compares, for the module's chain count."""
	counts = dict.fromkeys(RULES, 0)
	compared = {}
	header = path.endswith(".h")
	for line in text.splitlines():
		code = without_strings(line)
		if header:
			counts["tuple"] += len(TUPLE.findall(code))
		if HEX.search(code) and not NAMING.search(code):
			counts["hex"] += len(HEX.findall(code))
		for subject, value in COMPARE.findall(code):
			compared.setdefault(subject, set()).add(value)
	return counts, compared


def measure(paths):
	modules = {}
	chains = {}
	for p in paths:
		if not p.startswith("src/") or not p.endswith((".h", ".cpp")):
			continue
		text = (ROOT / p).read_text(encoding="utf-8", errors="replace")
		counts, compared = counts_in(p, text)
		module = modules.setdefault(module_of(p), dict.fromkeys(RULES, 0))
		for rule in ("tuple", "hex"):
			module[rule] += counts[rule]
		for subject, values in compared.items():
			chains.setdefault(module_of(p), {}).setdefault(subject, set()).update(values)
	for module, subjects in chains.items():
		modules[module]["chain"] = sum(max(0, len(v) - CHAIN_LIMIT) for v in subjects.values())
	return modules


def risen(current, baseline):
	problems = []
	for module, counts in sorted(current.items()):
		allowed = baseline.get(module, {})
		for rule in RULES:
			if counts[rule] > allowed.get(rule, 0):
				problems.append(f"{module}: {rule} count {counts[rule]} is above the baseline {allowed.get(rule, 0)} "
				                f"({STEERING}; run tools/style.py to see the counts)")
	return problems


def tracked():
	out = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
	                     cwd=ROOT, check=True, capture_output=True).stdout
	return [p for p in out.decode().split("\0") if p and (ROOT / p).is_file()]


def load_baseline():
	return json.loads(BASELINE.read_text()) if BASELINE.exists() else {}


def check(paths):
	return risen(measure(paths), load_baseline())


def main():
	current = measure(tracked())
	if "--update" in sys.argv[1:]:
		BASELINE.write_text(json.dumps(current, indent=1, sort_keys=True) + "\n")
		print(f"wrote {BASELINE.relative_to(ROOT)}")
		return 0
	baseline = load_baseline()
	for module, counts in sorted(current.items()):
		was = baseline.get(module, {})
		print(module, " ".join(f"{r} {counts[r]}/{was.get(r, 0)}" for r in RULES))
	problems = risen(current, baseline)
	for p in problems:
		print(p, file=sys.stderr)
	return 1 if problems else 0


if __name__ == "__main__":
	sys.exit(main())
