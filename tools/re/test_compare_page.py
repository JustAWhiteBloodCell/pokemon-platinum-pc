"""Tests of compare_page on pages written here: a loss of any kind is reported, a faithful rewrite is clean."""
import io
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import compare_page  # noqa: E402

OLD = """# Example

## The word

A u16 at block 0 + 0x64. A new game writes 0x0001 (`confirmed`, `tools/harness/example.py`, run o1). The
frame waits 8, 4 or 1 frames; see script-commands/700-799.md, Command 763 and O101. Bit 15 is not used (`likely`).

    frames = 32 × wait + 7
"""

REWRITE = """# Example

## The word

A u16 at block 0 + 0x64. `confirmed` by `tools/harness/example.py`, run o1:

| Fact | Value |
|---|---|
| A new game writes | 0x0001 |
| Waits | 8, 4 or 1 frames |
| Bit 15 | not used (`likely`) |

See script-commands/700-799.md, Command 763 and O101.

    frames = 32 × wait + 7
"""


def lost_kinds(old, new):
	lost, _ = compare_page.compare(old, new)
	return {(kind, token) for kind, token, _ in lost}


class CompareTest(unittest.TestCase):
	def test_faithful_rewrite_is_clean(self):
		lost, added = compare_page.compare(OLD, REWRITE)
		self.assertEqual(lost, [])
		self.assertEqual(added, [])

	def test_each_kind_of_loss_is_reported(self):
		cases = {
			("hex", "0x64"): REWRITE.replace("0x64", "0x65"),
			("number", "15"): REWRITE.replace("Bit 15", "Bit 14"),
			("confidence", "likely"): REWRITE.replace("(`likely`)", ""),
			("file", "tools/harness/example.py"): REWRITE.replace("tools/harness/example.py", "the run"),
			("id", "O101"): REWRITE.replace(" and O101", ""),
			("command", "Command 763"): REWRITE.replace("Command 763", "Command 764"),
			("formula", "frames = 32 × wait + 7"): REWRITE.replace("32 × wait + 7", "32 × wait + 8"),
			("heading", "## The word"): REWRITE.replace("## The word", "## Word"),
		}
		for token, new in cases.items():
			with self.subTest(token=token):
				self.assertIn(token, lost_kinds(OLD, new))

	def test_a_token_said_fewer_times_is_lost(self):
		old = "Slot 11 here, slot 11 there."
		lost, _ = compare_page.compare(old, "Slot 11 here.")
		self.assertEqual(lost, [("number", "11", 1)])

	def test_new_tokens_are_listed_and_do_not_fail(self):
		lost, added = compare_page.compare("Zone 3.", "Zone 3, state `grass-jit.dst`.")
		self.assertEqual(lost, [])
		self.assertIn(("code", "`grass-jit.dst`", 1), added)

	def test_fenced_formula_does_not_break_code_spans(self):
		old = "Uses `a` and `b`.\n\n```\nx = `y` + 1\n```\n"
		new = "Uses `a` and `b`.\n\n    x = `y` + 1\n"
		self.assertEqual(compare_page.compare(old, new)[0], [])

	def test_main_exit_codes(self):
		with tempfile.TemporaryDirectory() as d:
			old, same, worse = (Path(d) / n for n in ("old.md", "same.md", "worse.md"))
			old.write_text(OLD, encoding="utf-8")
			same.write_text(REWRITE, encoding="utf-8")
			worse.write_text(REWRITE.replace("0x64", ""), encoding="utf-8")
			out = io.StringIO()
			saved, sys.stdout = sys.stdout, out
			try:
				self.assertEqual(compare_page.main(["--old", str(old), str(same)]), 0)
				self.assertEqual(compare_page.main(["--old", str(old), str(worse)]), 1)
			finally:
				sys.stdout = saved
			self.assertIn("LOST  1x hex: 0x64", out.getvalue())


if __name__ == "__main__":
	unittest.main()
