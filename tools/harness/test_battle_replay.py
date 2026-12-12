"""Tests of battle_replay.py's judging, with synthetic files and outputs; none runs a battle."""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_replay  # noqa: E402


class RecordedTest(unittest.TestCase):
	def test_only_recorded_formats(self):
		with tempfile.TemporaryDirectory() as d:
			folder = Path(d)
			(folder / "a.txt").write_text("format battle_turns 3\n$1\n")
			(folder / "b.txt").write_text("format battle_turns 2\n")
			(folder / "c.txt").write_text("format battle_turns 1\n")
			(folder / "d.txt").write_text("some log\n")
			(folder / "e.txt").write_text("format battle_turns 3\n")
			names = [p.name for p in battle_replay.recorded(folder, ("e.",))]
			self.assertEqual(names, ["a.txt", "b.txt"])

	def test_empty_folder(self):
		with tempfile.TemporaryDirectory() as d:
			self.assertEqual(battle_replay.recorded(Path(d)), [])


class VerdictTest(unittest.TestCase):
	def test_agrees(self):
		self.assertTrue(battle_replay.verdict("x: 36 played, 32 the same, 4 refused")[0])

	def test_differs(self):
		self.assertFalse(battle_replay.verdict("x: 68 played, 57 the same, 0 refused")[0])

	def test_no_summary(self):
		self.assertEqual(battle_replay.verdict("crashed"), (False, "no summary"))

	def test_nothing_played(self):
		self.assertFalse(battle_replay.verdict("0 played, 0 the same, 0 refused")[0])


class JudgeTest(unittest.TestCase):
	def test_zero_files_fail(self):
		self.assertEqual(len(battle_replay.judge([], 0)), 1)

	def test_too_few_files_fail(self):
		self.assertEqual(len(battle_replay.judge([("a.txt", True, "")], 2)), 1)

	def test_all_agree(self):
		self.assertEqual(battle_replay.judge([("a.txt", True, ""), ("b.txt", True, "")], 2), [])

	def test_one_differs(self):
		problems = battle_replay.judge([("a.txt", True, ""), ("b.txt", False, "1 played, 0 the same, 0 refused")], 1)
		self.assertEqual(problems, ["b.txt: 1 played, 0 the same, 0 refused"])


if __name__ == "__main__":
	unittest.main()
