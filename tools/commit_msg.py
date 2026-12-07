#!/usr/bin/env python3
"""Checks a commit message's form (CLAUDE.md, Commits). Run by .githooks/commit-msg.

usage: commit_msg.py FILE
"""
import sys

MAX_SUBJECT = 72
# Git writes these subjects itself; their length follows the commit they name.
GENERATED = ('Revert "', "fixup! ", "squash! ", "amend! ", "Merge ")


def problems(message):
	lines = [line for line in message.splitlines() if not line.startswith("#")]
	while lines and not lines[-1].strip():
		lines.pop()
	if not lines or not lines[0].strip():
		return ["the first line is empty"]
	subject, out = lines[0], []
	if subject.startswith(GENERATED):
		return []
	if len(subject) > MAX_SUBJECT:
		out.append(f"the first line has {len(subject)} characters, at most {MAX_SUBJECT}: say the change simply, "
		           "and put the details in the body")
	if subject.rstrip().endswith("."):
		out.append("the first line ends with a full stop")
	if len(lines) > 1 and lines[1].strip():
		out.append("the second line is not empty: put a blank line between the first line and the body")
	return out


def main():
	with open(sys.argv[1], encoding="utf-8") as f:
		found = problems(f.read())
	for p in found:
		print(f"commit message: {p} (CLAUDE.md, Commits)", file=sys.stderr)
	return 1 if found else 0


if __name__ == "__main__":
	sys.exit(main())
