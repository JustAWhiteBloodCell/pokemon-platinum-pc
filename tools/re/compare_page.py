"""Compare the facts of a page before and after a rewrite (docs/steering/docs.md, Pages in docs/re).

    tools/re/compare_page.py docs/re/options.md [REV]     the old page from git (default HEAD), the new from disk
    tools/re/compare_page.py --old OLD.md NEW.md          two files

Counts the tokens that carry facts: hex and decimal numbers, confidence words, file names, run and open-item ids,
"Command N", code spans, formula lines and headings. Prints LOST for each token the new page has fewer times than the
old, and NEW for each token only the new page has. Exits 1 when anything is lost: each LOST line needs a reason (a
fact said once instead of twice, a range turned into rows) or a fix."""
import argparse
import re
import subprocess
import sys
from collections import Counter

CONFIDENCE = ("confirmed", "likely", "guess")
FILE_EXTENSIONS = ("py", "cpp", "h", "md", "narc", "dst", "txt", "lua", "json")

KINDS = {
	"hex": re.compile(r"0x[0-9A-Fa-f]+"),
	"number": re.compile(r"(?<![\w.])\d+(?:[.,]\d+)*(?![\w])"),
	"confidence": re.compile(r"\b(?:%s)\b" % "|".join(CONFIDENCE)),
	"file": re.compile(r"\b[\w./-]+\.(?:%s)\b" % "|".join(FILE_EXTENSIONS)),
	"id": re.compile(r"\b[Oo]\d+\b"),
	"command": re.compile(r"\bCommands? \d+"),
	"code": re.compile(r"`[^`\n]+`"),
	"heading": re.compile(r"^#+ .*$", re.M),
}

FENCE = re.compile(r"^```.*?^```[ \t]*$", re.M | re.S)
INDENTED = re.compile(r"^(?: {4}|\t)(\S.*)$", re.M)


def formulas(text):
	"""Lines of fenced or indented blocks, as written, and the text with fenced blocks taken out."""
	lines = []
	for block in FENCE.findall(text):
		lines += [line.strip() for line in block.splitlines()[1:-1] if line.strip()]
	rest = FENCE.sub("", text)
	lines += [m.group(1).strip() for m in INDENTED.finditer(rest) if not m.group(1).lstrip().startswith(("-", "|", "*"))]
	return lines, rest


def tokens(text):
	"""Counter of (kind, token) over the page."""
	found = Counter()
	lines, rest = formulas(text)
	for line in lines:
		found[("formula", " ".join(line.split()))] += 1
	for kind, pattern in KINDS.items():
		for m in pattern.finditer(rest):
			found[(kind, m.group(0).strip())] += 1
	return found


def compare(old, new):
	"""(lost, added): lists of (kind, token, count)."""
	a, b = tokens(old), tokens(new)
	lost = sorted((k, t, a[(k, t)] - b[(k, t)]) for (k, t) in a if a[(k, t)] > b[(k, t)])
	added = sorted((k, t, b[(k, t)]) for (k, t) in b if (k, t) not in a)
	return lost, added


def report(lost, added, out):
	for kind, token, n in lost:
		print(f"LOST  {n}x {kind}: {token}", file=out)
	for kind, token, n in added:
		print(f"NEW   {n}x {kind}: {token}", file=out)


def main(argv=None):
	parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	parser.add_argument("page", help="the new page (with --old: the new file)")
	parser.add_argument("rev", nargs="?", default="HEAD", help="git revision of the old page")
	parser.add_argument("--old", help="the old page as a file, in place of git")
	args = parser.parse_args(argv)
	if args.old:
		with open(args.old, encoding="utf-8") as f:
			old = f.read()
	else:
		shown = subprocess.run(["git", "show", f"{args.rev}:{args.page}"], capture_output=True, text=True)
		if shown.returncode != 0:
			print(shown.stderr.strip(), file=sys.stderr)
			return 2
		old = shown.stdout
	with open(args.page, encoding="utf-8") as f:
		new = f.read()
	lost, added = compare(old, new)
	report(lost, added, sys.stdout)
	return 1 if lost else 0


if __name__ == "__main__":
	sys.exit(main())
