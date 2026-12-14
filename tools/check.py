#!/usr/bin/env python3
"""The gate for every commit: repository rules, build, tests. See AGENTS.md.

usage: check.py [--staged]   --staged (the commit hook): a commit of docs alone skips the build
"""
import contextlib
import fcntl
import os
import pathlib
import re
import subprocess
import sys

import claim
import command_refs
import fetch
import style

ROOT = pathlib.Path(__file__).resolve().parent.parent
MAX_BYTES = 256 * 1024
TEXT = {".md", ".yml", ".h", ".cpp", ".py", ".sh", ".txt", ".env", ".patch", ".json", ".vert", ".frag", ".cmake", ".lua", ""}
TEXT_NAMES = {".gitignore", ".clang-format", "pre-commit", "LICENSE"}
# DS ROM headers carry the Nintendo logo at 0xC0; its first bytes betray a pasted ROM or part of one.
ROM_LOGO = bytes.fromhex("24ffae51699aa2213d84820a84e409ad")
# Dependencies go one way (docs/architecture.md), and only platform uses SDL. A module is named by its folder, as in
# "fs/tree.h", so <fstream> or <filesystem> is no module; libraries outside by theirs, as in <SDL3/SDL.h>.
def includes(modules, outside=()):
	names = "|".join(modules)
	libraries = "|".join(re.escape(name) for name in outside)
	return re.compile(rf'#include\s*(?:"(?:{names})/' + (rf'|<(?:{libraries})/' if outside else "") + ")")


OUTWARD = ["render", "platform", "audio", "ui", "apps"]
LIBRARIES = ["SDL3", "vulkan", "GL", "EGL"]
INCLUDE_RULES = [("src/rom/", includes(["fs", "formats", "convert", "cache", "assets", "script", "sim", "lua", *OUTWARD], LIBRARIES)),
                 ("src/fs/", includes(["formats", "convert", "cache", "assets", "script", "sim", "lua", *OUTWARD], LIBRARIES)),
                 ("src/user/", includes(["rom", "fs", "formats", "convert", "cache", "assets", "script", "sim", "lua", *OUTWARD], LIBRARIES)),
                 ("src/cache/", includes(["rom", "fs", "formats", "convert", "assets", "script", "sim", "lua", *OUTWARD], LIBRARIES)),
                 ("src/formats/", includes(["convert", "cache", "assets", "script", "sim", "lua", *OUTWARD], LIBRARIES)),
                 ("src/convert/", includes(["rom", "fs", "user", "assets", "script", "sim", "lua", *OUTWARD], LIBRARIES)),
                 ("src/assets/", includes(["script", "sim", "lua", *OUTWARD], LIBRARIES)),
                 ("src/sim/", includes(["input", *OUTWARD], LIBRARIES)),
                 ("src/script/", includes(["sim", "lua", "input", *OUTWARD], LIBRARIES)),
                 # Controls make the step's input from what was pressed; the platform names the presses.
                 ("src/input/", includes(["rom", "fs", "formats", "convert", "cache", "assets", "script", "lua", "user", *OUTWARD], LIBRARIES)),
                 ("src/render/", includes(["platform", "audio", "ui", "apps"], ["SDL3"])),
                 ("src/", includes(["apps"]))]  # programs may share parts among themselves only
def forbidden_includes(path, text):
	return [found.group(0) for prefix, rule in INCLUDE_RULES
	        if path.startswith(prefix) and not (prefix == "src/" and path.startswith("src/apps/"))
	        for found in [rule.search(text)] if found]


# The simulation is a function of its state and inputs: no host clock, no unseeded randomness, no unordered iteration.
NONDETERMINISM = re.compile(r"std::(random_device|chrono::\w*clock|unordered_\w+)|\b(rand|time|clock)\(|SDL_GetTicks")
DETERMINISTIC = ("src/sim/", "src/script/", "src/lua/")
# Manual memory (docs/steering/code.md, Memory): a new or delete expression, or the C allocator. `= delete;` is not one.
MANUAL_MEMORY = re.compile(r"\bnew\b\s*[A-Za-z_:(]|\bdelete\b\s*(\[\s*\])?\s*[A-Za-z_(*]|(?:(?<![\w.>:])|(?<=std::))(malloc|calloc|realloc|free)\s*\(")
CPP = (".h", ".cpp")


def tracked():
	out = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
	                     cwd=ROOT, check=True, capture_output=True).stdout
	return [p for p in out.decode().split("\0") if p and (ROOT / p).is_file()]


# AGENTS.md rule 1's one exception: a few small pictures of our own engine's output, for the README.
SCREENSHOTS, MAX_SCREENSHOTS, MAX_SCREENSHOT_BYTES = "docs/screenshots/", 8, 64 * 1024
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def manual_memory(text):
	"""Each line with manual memory, outside comments and string literals: (line number, what was found)."""
	found = []
	for n, line in enumerate(text.splitlines(), 1):
		code = style.without_strings(line).split("//")[0]
		if (m := MANUAL_MEMORY.search(code)):
			found.append((n, m.group(0).strip()))
	return found


# A code line ending in two comments: a rebase or a scripted insert that put a member after another's line and left
# that member's comment behind it (docs/steering/code.md, Comments).
TWO_COMMENTS = re.compile(r"^\s*[^\s/].*\s//\s.*\s//(\s|$)")


def two_comments(text):
	"""The numbers of the lines with code and then two trailing comments, outside string literals."""
	return [n for n, line in enumerate(text.splitlines(), 1) if TWO_COMMENTS.search(style.without_strings(line))]


# A source file past MAX_LINES is split by job (docs/steering/code.md, Short functions). The files already past it are
# listed in SIZE_LIMITS with a ceiling each, and a ceiling only goes down: at most HEADROOM above the file's length.
MAX_LINES, HEADROOM = 800, 100
SIZE_LIMITS = "tools/size_limits.txt"
SIZED = ("src/", "tests/")


def parse_limits(text):
	"""SIZE_LIMITS's ceilings by path, and the lines that do not parse."""
	limits, bad = {}, []
	for n, line in enumerate(text.splitlines(), 1):
		line = line.split("#")[0].strip()
		if not line:
			continue
		parts = line.split()
		if len(parts) != 2 or not parts[1].isdigit():
			bad.append(f"{SIZE_LIMITS}:{n}: write a path and a number of lines")
			continue
		limits[parts[0]] = int(parts[1])
	return limits, bad


def size_problems(lengths, limits_text):
	"""`lengths`: lines by path, for the sized C++ files. What breaks the limit or its list."""
	limits, problems = parse_limits(limits_text)
	for path, lines in sorted(lengths.items()):
		ceiling = limits.get(path)
		if ceiling is None:
			if lines > MAX_LINES:
				problems.append(f"{path}: {lines} lines, at most {MAX_LINES}; split it by job "
				                "(docs/steering/code.md, Short functions)")
		elif lines <= MAX_LINES:
			problems.append(f"{path}: {lines} lines, within {MAX_LINES}; take it out of {SIZE_LIMITS}")
		elif lines > ceiling:
			problems.append(f"{path}: {lines} lines, past its ceiling of {ceiling} in {SIZE_LIMITS}; split it, "
			                "do not raise the ceiling")
		elif ceiling - lines > HEADROOM:
			problems.append(f"{path}: {lines} lines; lower its ceiling in {SIZE_LIMITS} to {lines + HEADROOM} or less")
	problems += [f"{SIZE_LIMITS}: {path} is not a sized source file; take it out" for path in sorted(limits)
	             if path not in lengths]
	return problems


def sizes(paths):
	return {p: (ROOT / p).read_bytes().count(b"\n") for p in paths if p.startswith(SIZED) and p.endswith(CPP)}


def lint(paths):
	problems = []
	pictures = [p for p in paths if p.startswith(SCREENSHOTS)]
	if len(pictures) > MAX_SCREENSHOTS:
		problems.append(f"{SCREENSHOTS}: {len(pictures)} files, at most {MAX_SCREENSHOTS} (AGENTS.md rule 1)")
	for p in paths:
		path = ROOT / p
		data = path.read_bytes()
		if p in pictures:
			if path.suffix != ".png" or not data.startswith(PNG_SIGNATURE):
				problems.append(f"{p}: only PNG pictures of our engine belong in {SCREENSHOTS}")
			elif len(data) > MAX_SCREENSHOT_BYTES:
				problems.append(f"{p}: larger than {MAX_SCREENSHOT_BYTES} bytes")
			continue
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
		if p.startswith(("src/", "tests/")) and p.endswith(CPP):
			problems += [f"{p}:{n}: manual memory ({found}); use a value or std::make_unique (docs/steering/code.md, Memory)"
			             for n, found in manual_memory(data.decode("utf-8", errors="replace"))]
			problems += [f"{p}:{n}: two comments on one line; each member's comment goes on its own line"
			             for n in two_comments(data.decode("utf-8", errors="replace"))]
		if not p.startswith("src/"):
			continue
		text = data.decode("utf-8", errors="replace")
		problems += [f"{p}: forbidden include ({found})" for found in forbidden_includes(p, text)]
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
	# Tests that read the player's ROM (PT_ROM) need to see it in the sandbox: read-only, and only that file.
	rom = [f"--filesystem={pathlib.Path(os.environ['PT_ROM']).resolve()}:ro"] if os.environ.get("PT_ROM") else []
	return ["flatpak", "run", "--allow=devel", f"--filesystem={ROOT}", *shared.split(), *rom,
	        "--env=SDL_VIDEODRIVER=dummy", "--env=SDL_AUDIODRIVER=dummy",
	        "--command=sh", "org.freedesktop.Sdk//26.08", "-c", 'cd "$0" && exec "$@"', str(ROOT)]


# Text only, nothing that is built or run: a commit of these alone needs the rules, not the build.
DOCS_ONLY = re.compile(r"(docs/.*\.md|README\.md)")


def only_docs(paths):
	return bool(paths) and all(DOCS_ONLY.fullmatch(p) for p in paths)


def staged():
	out = subprocess.run(["git", "diff", "--cached", "--name-only", "-z"], cwd=ROOT, check=True, capture_output=True).stdout
	return [p for p in out.decode().split("\0") if p]


def find_rom():
	"""PT_ROM, else `git config pt.rom`: set once for every worktree, so a hook does not skip the ROM's tests."""
	if not os.environ.get("PT_ROM"):
		configured = subprocess.run(["git", "config", "--get", "pt.rom"], cwd=ROOT, capture_output=True, text=True)
		if configured.stdout.strip():
			os.environ["PT_ROM"] = configured.stdout.strip()
	if not os.environ.get("PT_ROM"):
		print("the ROM's tests and R1 are skipped: set PT_ROM, or `git config pt.rom /path/to/your.nds`")


# Every worktree shares one lock in the common git directory. A sanitized build of every worktree at once ran the machine
# out of memory, and a build beside the speed gate fails R1, so builds, tests and the gate run one check at a time.
LOCK_FILE = "check.lock"


def git_common_dir():
	out = subprocess.run(["git", "rev-parse", "--git-common-dir"], cwd=ROOT, check=True, capture_output=True, text=True)
	return (ROOT / out.stdout.strip()).resolve()


@contextlib.contextmanager
def one_build_at_a_time(common):
	with open(common / LOCK_FILE, "w") as lock:
		try:
			fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
		except BlockingIOError:
			print("another check is building: waiting for it", flush=True)
			fcntl.flock(lock, fcntl.LOCK_EX)
		yield


def main():
	find_rom()
	repo = claim.Repo(ROOT)
	paths = tracked()
	limits = (ROOT / SIZE_LIMITS).read_text() if (ROOT / SIZE_LIMITS).is_file() else ""
	problems = (lint(paths) + size_problems(sizes(paths), limits) + claim.unlisted(repo, paths) + claim.guard(repo)
	            + command_refs.check(ROOT, paths))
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
	fetch.fetch()
	with one_build_at_a_time(pathlib.Path(git_common_dir())):
		# The tests share nothing, so they run side by side.
		jobs = str(max(2, (os.cpu_count() or 4) // 2))
		env = sdk()
		ok = (run(*env, "cmake", "-S", ".", "-B", "build/check-sdk", "-G", "Ninja", "-DPT_SANITIZE=ON")
		      and run(*env, "cmake", "--build", "build/check-sdk")
		      and run(*env, "ctest", "--test-dir", "build/check-sdk", "--output-on-failure", "-j", jobs))
		return 0 if ok and speed_gate() else 1


# R1 (docs/design/pc.md): 10x with every step drawn, as pt_play steps and draws the field, on the graphics card. It needs
# the player's ROM, so it runs only when PT_ROM names it; without a graphics card it is skipped, as software drivers
# say nothing about the machine R1 is for.
GATE_ZONE = "3"
BENCH_TRIES = 2
SOFTWARE_DRAWING = re.compile(r"llvmpipe|lavapipe|softpipe|swiftshader", re.I)


def speed_gate():
	if not os.environ.get("PT_ROM"):
		print("speed gate skipped: PT_ROM not set")
		return True
	if not pathlib.Path("/dev/dri").exists():
		print("speed gate skipped: no graphics card")
		return True
	# A bench that never reached Vulkan (its build or start failed, as under a busy machine's memory) runs once more.
	for attempt in range(BENCH_TRIES):
		done = subprocess.run([sys.executable, str(ROOT / "tools" / "bench.py"), "--play", GATE_ZONE, "--require", "10"],
		                      cwd=ROOT, capture_output=True, text=True)
		print(done.stdout, end="")
		print(done.stderr, end="", file=sys.stderr)
		if ran_vulkan(done.stdout, done.stderr):
			break
		print(f"the bench stopped before Vulkan ran (exit {done.returncode}): its build or start failed, output above"
		      + ("; running it again" if attempt + 1 < BENCH_TRIES else ""))
	ok, notes = judge_r1(done.stdout, done.stderr)
	for note in notes:
		print(note)
	return ok


def ran_vulkan(out, err):
	"""Whether the bench's output has a Vulkan result or a Vulkan failure: else it stopped before Vulkan ran."""
	return any(line.split()[:1] == ["vulkan"] for line in out.splitlines()) or any(
		line.startswith("vulkan:") for line in err.splitlines())


def judge_r1(out, err):
	"""R1 on the bench's output: (passed, the lines to print). Vulkan is judged; OpenGL is reported only, by the
	user's call (O36). The caller prints the lines, so the tests of this judge print nothing into the gate's log."""
	results = {line.split()[0]: line for line in out.splitlines() if line.split()[:1] in (["vulkan"], ["opengl"])}
	failures = {line.split(":")[0]: line for line in err.splitlines() if line.startswith(("vulkan:", "opengl:"))}
	if "vulkan" not in results and "vulkan" not in failures:
		last = next((line for line in reversed(err.splitlines()) if line.strip()), "no output")
		return False, [f"R1 failed, not measured: the bench stopped before Vulkan ran (its build or start, not the "
		               f"speed); its last error: {last.strip()}"]
	notes = ["OpenGL not judged for R1 for now (O36)"] if "opengl" in failures else []
	if failures.get("vulkan", "").startswith("vulkan: timed out"):
		return False, notes + [f"R1 failed, not measured: {failures['vulkan'].removeprefix('vulkan: ')}"]
	if "vulkan" not in failures:
		return True, notes
	if SOFTWARE_DRAWING.search(results.get("vulkan", "")):
		# A machine whose card cannot draw 3D (a VM's virtio GPU, say) falls back to software; R1 is not about it.
		return True, notes + ["R1 not judged: drawing is in software here; the reference figures are in "
		                      "docs/design/pc.md"]
	return False, notes + [f"R1 failed: {failures['vulkan']}"]


if __name__ == "__main__":
	sys.exit(main())
