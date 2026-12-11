"""Tests of the check for references to a script command's paragraph in the old file."""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from command_refs import check, fixed, homes, stale  # noqa: E402

COMMANDS = {
	"100-199.md": "**Command 190** (a warp). **102** makes a person.\n\n**Commands 150 and 151** (gifts).\n",
	"400-499.md": "**Commands 475-477** (a session).\n",
}
GAME_SCRIPTS = "| 48 | none | wait |\n| 190 | five values | a warp |\n\n**94** takes a person.\n"


def tree(root):
	(root / "docs/re/script-commands").mkdir(parents=True)
	for name, text in COMMANDS.items():
		(root / "docs/re/script-commands" / name).write_text(text)
	(root / "docs/re/game-scripts.md").write_text(GAME_SCRIPTS)


class CommandRefsTest(unittest.TestCase):
	def setUp(self):
		self.dir = tempfile.TemporaryDirectory()
		self.root = Path(self.dir.name)
		tree(self.root)
		self.where = homes(self.root)

	def tearDown(self):
		self.dir.cleanup()

	def test_homes(self):
		self.assertEqual(self.where[190], "100-199.md")  # its paragraph, though game-scripts.md's table lists it
		self.assertEqual(self.where[102], "100-199.md")
		self.assertEqual(self.where[151], "100-199.md")
		self.assertEqual(self.where[476], "400-499.md")
		self.assertNotIn(48, self.where)  # game-scripts.md's own table
		self.assertNotIn(94, self.where)

	def test_stale(self):
		self.assertEqual(stale("x (game-scripts.md, Command 190)", self.where), [(1, 190)])
		self.assertEqual(stale("// a (game-scripts.md, Command\n// 151): b", self.where), [(1, 151)])
		self.assertEqual(stale("[game-scripts.md](../re/game-scripts.md), Commands 150", self.where), [(1, 150)])
		self.assertEqual(stale("game-scripts.md, Command 48; game-scripts.md, Command files", self.where), [])
		self.assertEqual(stale("script-commands/100-199.md, Command 190", self.where), [])

	def test_fixed(self):
		self.assertEqual(fixed("(game-scripts.md, Command\n// 151)", self.where),
		                 "(script-commands/100-199.md, Command\n// 151)")
		self.assertEqual(fixed("[game-scripts.md](../re/game-scripts.md), Command 190", self.where),
		                 "[script-commands/100-199.md](../re/script-commands/100-199.md), Command 190")
		self.assertEqual(fixed("[game-scripts.md](../game-scripts.md), Command 190", self.where, inside=True),
		                 "[100-199.md](100-199.md), Command 190")
		self.assertEqual(fixed("game-scripts.md, Command 48", self.where), "game-scripts.md, Command 48")

	def test_check(self):
		(self.root / "a.h").write_text("// x\n// (game-scripts.md, Command 102)\n")
		(self.root / "b.md").write_text("(script-commands/400-499.md, Command 475)\n")
		problems = check(self.root, ["a.h", "b.md"])
		self.assertEqual(len(problems), 1)
		self.assertTrue(problems[0].startswith("a.h:2: "))


if __name__ == "__main__":
	unittest.main()
