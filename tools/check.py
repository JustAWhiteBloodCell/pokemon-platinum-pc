#!/usr/bin/env python3
"""The gate for every commit: repository rules, build, tests. See CLAUDE.md.

usage: check.py [--staged]   --staged (the commit hook): a commit of docs alone skips the build
"""
import os
import pathlib
import re
import subprocess
import sys

import claim

ROOT = pathlib.Path(__file__).resolve().parent.parent
MAX_BYTES = 256 * 1024
TEXT = {".md", ".yml", ".h", ".cpp", ".py", ".sh", ".txt", ".env", ".patch", ".json", ".vert", ".frag", ""}
TEXT_NAMES = {".gitignore", ".clang-format", "pre-commit", "LICENSE"}
# DS ROM headers carry the Nintendo logo at 0xC0; its first bytes betray a pasted ROM or part of one.
ROM_LOGO = bytes.fromhex("24ffae51699aa2213d84820a84e409ad")
# Dependencies go one way (docs/architecture.md), and only platform uses SDL.
OUTWARD = r"render|platform|audio|ui|apps|SDL|vulkan|GL/|EGL/"
INCLUDE_RULES = [("src/rom/", re.compile(rf'#include [<"](fs|formats|convert|cache|assets|script|sim|lua|{OUTWARD})')),
                 ("src/fs/", re.compile(rf'#include [<"](formats|convert|cache|assets|script|sim|lua|{OUTWARD})')),
                 ("src/formats/", re.compile(rf'#include [<"](convert|cache|assets|script|sim|lua|{OUTWARD})')),
                 ("src/sim/", re.compile(rf'#include [<"]({OUTWARD})')),
                 ("src/script/", re.compile(rf'#include [<"](sim|lua|{OUTWARD})')),
                 ("src/render/", re.compile(r'#include [<"](platform|audio|ui|apps|SDL)')),
                 ("src/", re.compile(r'#include "apps/'))]  # programs may share parts among themselves only
# The simulation is a function of its state and inputs: no host clock, no unseeded randomness, no unordered iteration.
NONDETERMINISM = re.compile(r"std::(random_device|chrono::\w*clock|unordered_\w+)|\b(rand|time|clock)\(|SDL_GetTicks")
DETERMINISTIC = ("src/sim/", "src/script/", "src/lua/")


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
			continue
		if b"\0" in data:
			problems.append(f"{p}: binary data")
			continue
		if len(data) > MAX_BYTES:
			problems.append(f"{p}: larger than {MAX_BYTES} bytes")
		if ROM_LOGO in data:
			problems.append(f"{p}: contains ROM header bytes")
		if not p.startswith("src/"):
			continue
		text = data.decode("utf-8", errors="replace")
		for prefix, rule in INCLUDE_RULES:
			if p.startswith(prefix) and not (prefix == "src/" and p.startswith("src/apps/")) and (found := rule.search(text)):
				problems.append(f"{p}: forbidden include ({found.group(0)})")
		if p.startswith(DETERMINISTIC) and (found := NONDETERMINISM.search(text)):
			problems.append(f"{p}: nondeterministic ({found.group(0)})")
		if re.search(r"\b(TODO|FIXME|HACK)\b", text):
			problems.append(f"{p}: put it in docs/open-items.md instead")
	return problems


def run(*cmd):
	print("+", *cmd, flush=True)
	return subprocess.run(cmd, cwd=ROOT).returncode == 0


# The host lacks development headers, so everything is built and run in the Flatpak SDK, without a graphics card: the
# render tests draw on software drivers. devel: LeakSanitizer needs ptrace. One compiler cache for every worktree.
def sdk():
	shared = subprocess.run([str(ROOT / "tools" / "build_env.sh")], check=True, capture_output=True, text=True).stdout
	return ["flatpak", "run", "--allow=devel", f"--filesystem={ROOT}", *shared.split(),
	        "--env=SDL_VIDEODRIVER=dummy", "--env=SDL_AUDIODRIVER=dummy",
	        "--command=sh", "org.freedesktop.Sdk//26.08", "-c", 'cd "$0" && exec "$@"', str(ROOT)]


# Text only, nothing that is built or run: a commit of these alone needs the rules, not the build.
DOCS_ONLY = re.compile(r"(docs/.*\.md|README\.md)")


def only_docs(paths):
	return bool(paths) and all(DOCS_ONLY.fullmatch(p) for p in paths)


def staged():
	out = subprocess.run(["git", "diff", "--cached", "--name-only", "-z"], cwd=ROOT, check=True, capture_output=True).stdout
	return [p for p in out.decode().split("\0") if p]


def main():
	repo = claim.Repo(ROOT)
	problems = lint(tracked()) + claim.unlisted(repo, tracked()) + claim.guard(repo)
	for p in problems:
		print(p, file=sys.stderr)
	if problems:
		return 1
	if "--staged" in sys.argv[1:] and only_docs(staged()):
		print("only docs staged: rules checked, build and tests skipped")
		return 0
	tests = sorted(str(p) for p in (ROOT / "tools").rglob("test_*.py"))
	if not run(sys.executable, "-m", "unittest", "-q", *tests):
		return 1
	# The tests share nothing, so they run side by side.
	jobs = str(max(2, (os.cpu_count() or 4) // 2))
	env = sdk()
	ok = (run(*env, "cmake", "-S", ".", "-B", "build/check-sdk", "-G", "Ninja", "-DPT_SANITIZE=ON")
	      and run(*env, "cmake", "--build", "build/check-sdk")
	      and run(*env, "ctest", "--test-dir", "build/check-sdk", "--output-on-failure", "-j", jobs))
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main())
