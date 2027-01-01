#!/usr/bin/env python3
"""Tests for claim.py's sharing: a holder lets another branch change some of its files."""
import os
import pathlib
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import claim  # noqa: E402

TABLE = """| Capability | Words | Paths |
|---|---|---|
| shared | | README.md |
| field | field walk | src/field* tools/field_* |
"""


def git(where, *args):
	clean = {key: value for key, value in os.environ.items() if not key.startswith("GIT_")}
	subprocess.run(["git", *args], cwd=where, env=clean, check=True, capture_output=True)


class ShareTest(unittest.TestCase):
	def setUp(self):
		# A commit hook runs this with GIT_DIR and GIT_INDEX_FILE set, which would point every git call at the real repository.
		self.env = {key: os.environ.pop(key) for key in list(os.environ) if key.startswith("GIT_")}
		self.dir = tempfile.TemporaryDirectory()
		top = pathlib.Path(self.dir.name)
		self.main, self.guest = top / "main", top / "guest"
		self.main.mkdir()
		git(self.main, "init", "-q", "-b", "main")
		(self.main / "docs").mkdir()
		(self.main / "docs/capabilities.md").write_text(TABLE)
		git(self.main, "add", ".")
		git(self.main, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "-m", "start")
		git(self.main, "checkout", "-q", "-b", "holder")
		git(self.main, "worktree", "add", "-q", "-b", "guest", str(self.guest))
		self.holder_repo, self.guest_repo = claim.Repo(self.main), claim.Repo(self.guest)
		claim.take(self.holder_repo, "field", "field walk past the town")
		(self.guest / "tools").mkdir()
		(self.guest / "tools/field_probe.py").write_text("")

	def tearDown(self):
		self.dir.cleanup()
		os.environ.update(self.env)

	def test_a_guest_may_change_only_what_was_shared(self):
		self.assertEqual(len(claim.guard(self.guest_repo)), 1)
		claim.share(self.holder_repo, "field", "guest", ["tools/field_probe.py"])
		self.assertEqual(claim.guard(self.guest_repo), [])
		(self.guest / "src").mkdir()
		(self.guest / "src/field.cpp").write_text("")
		self.assertEqual([line.split(":")[0] for line in claim.guard(self.guest_repo)], ["src/field.cpp"])
		self.assertIn("shared with guest: tools/field_probe.py", claim.board(self.holder_repo)[0])

	def test_the_hook_list_names_holders_and_no_files(self):
		claim.share(self.holder_repo, "field", "guest", ["tools/field_probe.py"])
		self.assertEqual(claim.brief(self.guest_repo), "holder: field")
		self.assertEqual(claim.brief(self.holder_repo), "you: field")

	def test_unshare_takes_it_back(self):
		claim.share(self.holder_repo, "field", "guest", ["tools/field_*"])
		claim.unshare(self.holder_repo, "field", "guest")
		self.assertEqual(len(claim.guard(self.guest_repo)), 1)
		with self.assertRaises(claim.Refused):
			claim.unshare(self.holder_repo, "field", "guest")

	def test_only_the_holder_shares_and_only_its_own_files(self):
		with self.assertRaises(claim.Refused):
			claim.share(self.guest_repo, "field", "guest", ["tools/field_probe.py"])
		with self.assertRaises(claim.Refused):
			claim.share(self.holder_repo, "field", "guest", ["README.md"])
		with self.assertRaises(claim.Refused):
			claim.share(self.holder_repo, "field", "guest", [])


if __name__ == "__main__":
	unittest.main()
