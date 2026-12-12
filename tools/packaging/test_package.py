"""tools/package.py: the manifest's pinned files against cmake/sources.cmake's."""
import pathlib
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
import package  # noqa: E402

SOURCES = "pt_source(lua lua-1.tar.gz https://example.org/lua-1.tar.gz " + "a" * 64 + ")\n"
ENTRY = "      - type: file\n        url: {url}\n        sha256: {sha}\n        dest: pinned\n        dest-filename: {file}\n"


class Pins(unittest.TestCase):
	def test_match(self):
		manifest = ENTRY.format(url="https://example.org/lua-1.tar.gz", sha="a" * 64, file="lua-1.tar.gz")
		self.assertEqual(package.pin_problems(manifest, SOURCES), [])

	def test_other_hash(self):
		manifest = ENTRY.format(url="https://example.org/lua-1.tar.gz", sha="b" * 64, file="lua-1.tar.gz")
		self.assertEqual(len(package.pin_problems(manifest, SOURCES)), 2)

	def test_missing(self):
		self.assertEqual(package.pin_problems("", SOURCES), ["missing from the manifest: lua-1.tar.gz"])

	def test_repository_manifest(self):
		self.assertEqual(package.pin_problems(package.MANIFEST.read_text(),
		                                      (package.ROOT / "cmake" / "sources.cmake").read_text()), [])


if __name__ == "__main__":
	unittest.main()
