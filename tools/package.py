#!/usr/bin/env python3
"""Builds the Flatpak of the engine and writes its bundle (docs/design/release.md).

It checks first that the manifest's pinned files are those of cmake/sources.cmake, then runs flatpak-builder (the host's,
or Flathub's org.flatpak.Builder) into build/package/ and writes build/<app id>.flatpak. The bundle holds no game content.

usage: package.py [--install-deps]     --install-deps: fetch the runtime and SDK from Flathub first (as CI does)
"""
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import fetch  # noqa: E402

APP_ID = "io.github.justawhitebloodcell.PtEngine"
MANIFEST = ROOT / "packaging" / f"{APP_ID}.yml"
OUT = ROOT / "build" / "package"
BUNDLE = ROOT / "build" / f"{APP_ID}.flatpak"
FLATHUB = "https://dl.flathub.org/repo/flathub.flatpakrepo"
FILE = re.compile(r"^\s+- type: file\n\s+url: (\S+)\n\s+sha256: ([0-9a-f]{64})\n\s+dest: pinned\n\s+dest-filename: (\S+)$",
                  re.M)


def manifest_pins(text: str) -> set:
	"""The manifest's pinned files: (file, url, sha256)."""
	return {(file, url, sha) for url, sha, file in FILE.findall(text)}


def pin_problems(manifest: str, sources: str) -> list:
	"""What differs between the manifest's pinned files and cmake/sources.cmake's, as lines to print."""
	want = {(file, url, sha) for _, file, url, sha in fetch.pins(sources)}
	have = manifest_pins(manifest)
	return [f"missing from the manifest: {p[0]}" for p in sorted(want - have)] + \
		[f"not in cmake/sources.cmake: {p[0]}" for p in sorted(have - want)]


def builder() -> list:
	if shutil.which("flatpak-builder"):
		return ["flatpak-builder"]
	# The sandboxed builder looks for the SDK in its own user installation unless told the host's: a CI runner's
	# `flatpak install --user` puts it there (release.md, check 7).
	user_dir = pathlib.Path.home() / ".local" / "share" / "flatpak"
	return ["flatpak", "run", "--filesystem=" + str(ROOT), f"--filesystem={user_dir}", f"--env=FLATPAK_USER_DIR={user_dir}",
	        "org.flatpak.Builder"]


def main() -> int:
	problems = pin_problems(MANIFEST.read_text(), (ROOT / "cmake" / "sources.cmake").read_text())
	if problems:
		print("\n".join(problems), file=sys.stderr)
		return 1
	sources = fetch.fetch()
	deps = ["--install-deps-from=flathub"] if "--install-deps" in sys.argv[1:] else []
	OUT.mkdir(parents=True, exist_ok=True)
	# Without rofiles-fuse: a CI runner has no FUSE for it, and the build is the same without.
	subprocess.run([*builder(), "--user", "--force-clean", "--disable-rofiles-fuse", *deps, f"--extra-sources={sources}",
	                f"--state-dir={OUT / 'state'}", f"--repo={OUT / 'repo'}", str(OUT / "app"), str(MANIFEST)],
	               check=True)
	subprocess.run(["flatpak", "build-bundle", f"--runtime-repo={FLATHUB}", str(OUT / "repo"), str(BUNDLE), APP_ID],
	               check=True)
	print(BUNDLE)
	return 0


if __name__ == "__main__":
	sys.exit(main())
