#!/usr/bin/env python3
"""Downloads the pinned sources of cmake/sources.cmake into the shared cache, checking each one's SHA-256.

The build runs in the Flatpak SDK without network, so this runs on the host first; check.py and bench.py call it.
A file that is already there with the right hash is not downloaded again. A wrong hash is an error, never used.

usage: fetch.py      prints the folder
"""
import hashlib
import os
import pathlib
import re
import sys
import tempfile
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
LINE = re.compile(r"^pt_source\((\S+) (\S+) (\S+) ([0-9a-f]{64})\)$", re.M)


def folder():
	base = os.environ.get("XDG_CACHE_HOME") or str(pathlib.Path.home() / ".cache")
	return pathlib.Path(base) / "pokemon-platinum-pc-sources"


def pins(text=None):
	text = text if text is not None else (ROOT / "cmake" / "sources.cmake").read_text()
	return [m.groups() for m in LINE.finditer(text)]


def sha256(path):
	digest = hashlib.sha256()
	with open(path, "rb") as f:
		for block in iter(lambda: f.read(1 << 20), b""):
			digest.update(block)
	return digest.hexdigest()


def fetch(into=None):
	into = into or folder()
	into.mkdir(parents=True, exist_ok=True)
	for name, file, url, expected in pins():
		target = into / file
		if target.exists() and sha256(target) == expected:
			continue
		with tempfile.NamedTemporaryFile(dir=into, delete=False) as part:
			with urllib.request.urlopen(url, timeout=60) as response:
				part.write(response.read())
		actual = sha256(part.name)
		if actual != expected:
			os.unlink(part.name)
			raise SystemExit(f"{name}: {url} has SHA-256 {actual}, not the pinned {expected}")
		os.replace(part.name, target)
	return into


if __name__ == "__main__":
	print(fetch())
	sys.exit(0)
