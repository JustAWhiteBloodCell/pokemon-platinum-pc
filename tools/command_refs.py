"""References to a script command's paragraph: "game-scripts.md, Command N" where N's paragraph is in
docs/re/script-commands/ (one file per hundred ids) is out of date. check.py fails on it; --fix rewrites each to the
file that holds N, and changes nothing else.

usage: python3 tools/command_refs.py [--fix]   from a checkout's root
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
COMMANDS = "docs/re/script-commands"
GAME_SCRIPTS = "docs/re/game-scripts.md"
SUFFIXES = (".cpp", ".h", ".py", ".md", ".lua", ".txt", ".cmake")
# A paragraph's heading: bold at the start of a line, holding the ids ("**Command 568**", "**Commands 302 and 303**",
# "**Commands 475-477**"); or a bold id inside a paragraph ("**102** makes the same person").
HEADING = re.compile(r"^\*\*([^*]*\d[^*]*)\*\*")
BOLD_ID = re.compile(r"\*\*(\d+)\*\*")
# Ids game-scripts.md documents itself, in its tables ("| 48 | none |") or its own bold ids.
TABLE_ID = re.compile(r"^\| (\d+) \|", re.M)
# The old form, plain or as a markdown link, across a line break and a comment's marks: the groups are the link's
# path before the file name (None when plain), the words between the file and the id, and the id.
GAP = r"(?:\s|//|#)+"
OLD = re.compile(r"(?<![\w/])(?:\[game-scripts\.md\]\(([^)]*?)game-scripts\.md\)|game-scripts\.md)"
				 rf"(,{GAP}Commands?{GAP})(\d+)")


def homes(root=ROOT):
	"""Each id with a paragraph in script-commands/, and the file's name; ids game-scripts.md documents are left
	out."""
	found = {}
	for f in sorted((root / COMMANDS).glob("*.md")):
		for line in f.read_text().split("\n"):
			ids = []
			if (m := HEADING.match(line)):
				for a, z in re.findall(r"(\d+)-(\d+)", m.group(1)):
					ids += range(int(a), int(z) + 1)
				ids += [int(n) for n in re.findall(r"\d+", m.group(1))]
			ids += [int(n) for n in BOLD_ID.findall(line)]
			for n in ids:
				found.setdefault(n, f.name)
	own = (root / GAME_SCRIPTS).read_text()
	for n in TABLE_ID.findall(own) + BOLD_ID.findall(own):
		found.pop(int(n), None)
	return found


def stale(text, where):
	"""Each old reference in `text` whose id has a paragraph in script-commands/: (line number, id)."""
	return [(text.count("\n", 0, m.start()) + 1, int(m.group(3))) for m in OLD.finditer(text)
			if int(m.group(3)) in where]


def fixed(text, where, inside=False):
	"""`text` with each old reference pointed at its file; `inside` for a file in script-commands/ itself."""
	def to(m):
		n = int(m.group(3))
		if n not in where:
			return m.group(0)
		name = where[n] if inside else f"script-commands/{where[n]}"
		if m.group(1) is None:
			return f"{name}{m.group(2)}{n}"
		return f"[{name}]({'' if inside else m.group(1)}{name}){m.group(2)}{n}"
	return OLD.sub(to, text)


def files(root=ROOT, paths=None):
	paths = paths if paths is not None else [str(p.relative_to(root)) for p in root.rglob("*") if p.is_file()]
	return [p for p in paths if p.endswith(SUFFIXES) and not p.startswith(("build", ".harness", ".git"))
	        and p != "tools/test_command_refs.py"]


def check(root=ROOT, paths=None):
	"""The problems check.py reports: each old reference to a paragraph in script-commands/."""
	where = homes(root)
	return [f"{p}:{n}: game-scripts.md, Command {i}: its paragraph is in {COMMANDS}/{where[i]} "
			"(python3 tools/command_refs.py --fix)"
			for p in files(root, paths) for n, i in stale((root / p).read_text(errors="replace"), where)]


def main():
	if "--fix" not in sys.argv[1:]:
		problems = check()
		print("\n".join(problems) or "no old references")
		return 1 if problems else 0
	where = homes()
	for p in files():
		text = (ROOT / p).read_text(errors="replace")
		new = fixed(text, where, inside=p.startswith(COMMANDS + "/"))
		if new != text:
			(ROOT / p).write_text(new)
			print(p)
	return 0


if __name__ == "__main__":
	sys.exit(main())
