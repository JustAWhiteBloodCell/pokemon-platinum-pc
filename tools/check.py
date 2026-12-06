#!/usr/bin/env python3
"""The gate for every commit: repository rules and tests. See CLAUDE.md."""
import pathlib
import subprocess
import sys

import claim

ROOT = pathlib.Path(__file__).resolve().parent.parent
MAX_BYTES = 256 * 1024
TEXT = {".md", ".yml", ".h", ".cpp", ".py", ".sh", ".txt", ".env", ".patch", ".json", ""}
TEXT_NAMES = {".gitignore", ".clang-format", "pre-commit", "LICENSE"}
# DS ROM headers carry the Nintendo logo at 0xC0; its first bytes betray a pasted ROM or part of one.
ROM_LOGO = bytes.fromhex("24ffae51699aa2213d84820a84e409ad")


def tracked():
	out = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
	                     cwd=ROOT, check=True, capture_output=True).stdout
	return [p for p in out.decode().split("\0") if p and (ROOT / p).is_file()]


def lint(paths):
	problems = []
	for p in paths:
		path = ROOT / p
		data = path.read_bytes()
		if path.suffix not in TEXT and path.name not in TEXT_NAMES:
			problems.append(f"{p}: not a known text type; game content and binaries never enter the repository")
		elif b"\0" in data:
			problems.append(f"{p}: binary data")
		if len(data) > MAX_BYTES:
			problems.append(f"{p}: larger than {MAX_BYTES} bytes")
		if ROM_LOGO in data:
			problems.append(f"{p}: contains ROM header bytes")
	return problems


def main():
	repo = claim.Repo(ROOT)
	problems = lint(tracked()) + claim.unlisted(repo, tracked()) + claim.guard(repo)
	for p in problems:
		print(p)
	if problems:
		return 1
	tests = sorted(str(p) for p in (ROOT / "tools").rglob("test_*.py"))
	r = subprocess.run([sys.executable, "-m", "unittest", "-q", *tests], cwd=ROOT)
	return r.returncode


if __name__ == "__main__":
	sys.exit(main())
