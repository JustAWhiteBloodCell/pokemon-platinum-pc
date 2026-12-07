"""Tests of the commit message check."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from commit_msg import MAX_SUBJECT, problems  # noqa: E402


class CommitMessageTest(unittest.TestCase):
	def test_good(self):
		self.assertEqual(problems("Battles: start a wild battle from grass\n\nThe details.\n"), [])
		self.assertEqual(problems("Field: walk faster on ice\n"), [])
		self.assertEqual(problems("Saves: read the party\n# Please enter the commit message\n"), [])

	def test_subject(self):
		self.assertTrue(problems("x" * (MAX_SUBJECT + 1) + "\n"))
		self.assertEqual(problems("x" * MAX_SUBJECT + "\n"), [])
		self.assertTrue(problems("Battles: start a battle.\n"))
		self.assertTrue(problems("\n\nbody\n"))
		self.assertTrue(problems("# only a comment\n"))

	def test_blank_second_line(self):
		self.assertTrue(problems("Battles: start a battle\nmore words\n"))

	def test_generated(self):
		self.assertEqual(problems('Revert "' + "x" * 100 + '"\n\nThis reverts commit 0.\n'), [])


if __name__ == "__main__":
	unittest.main()
