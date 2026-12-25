"""Tests of the gate's rules that need no build."""
import contextlib
import fcntl
import io
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check  # noqa: E402
import style  # noqa: E402


forbidden = check.forbidden_includes


class OptionsTest(unittest.TestCase):
	def ended(self, *options):
		"""main's exit code and output; the first of its work, reading the tracked files, fails the test."""
		out, err = io.StringIO(), io.StringIO()
		with mock.patch.object(sys, "argv", ["check.py", *options]), \
		     mock.patch.object(check, "tracked", side_effect=AssertionError(f"{options} began the check")), \
		     contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
			return check.main(), out.getvalue(), err.getvalue()

	def test_help_ends_before_any_work(self):
		for options in (["--help"], ["-h"], ["--staged", "--help"]):
			code, out, err = self.ended(*options)
			self.assertEqual((code, err), (0, ""), options)
			self.assertIn("usage: check.py", out)

	def test_an_unknown_option_ends_before_any_work(self):
		for options in (["--stagd"], ["--staged", "--fast"], ["tests"]):
			code, out, err = self.ended(*options)
			self.assertEqual((code, out), (2, ""), options)
			self.assertIn(f"unknown: {options[-1]}\n", err)

	def test_the_known_options_begin_the_check(self):
		for options in ([], ["--staged"], ["--again"]):
			with self.assertRaisesRegex(AssertionError, "began the check"):
				self.ended(*options)


class IncludeRulesTest(unittest.TestCase):
	def test_standard_headers_are_no_modules(self):
		for header in ("fstream", "filesystem", "format", "utility", "simd", "span", "ranges", "array"):
			self.assertEqual(forbidden("src/rom/rom.cpp", f"#include <{header}>\n"), [], header)

	def test_modules_by_folder(self):
		self.assertTrue(forbidden("src/rom/rom.cpp", '#include "fs/tree.h"\n'))
		self.assertTrue(forbidden("src/sim/state.cpp", '#include "render/types.h"\n'))
		self.assertTrue(forbidden("src/sim/state.cpp", '#include "apps/pattern.h"\n'))
		self.assertEqual(forbidden("src/fs/tree.cpp", '#include "rom/rom.h"\n'), [])
		self.assertEqual(forbidden("src/apps/pt_view.cpp", '#include "apps/pattern.h"\n'), [])

	def test_libraries(self):
		self.assertTrue(forbidden("src/sim/state.cpp", "#include <SDL3/SDL.h>\n"))
		self.assertTrue(forbidden("src/render/vulkan.cpp", "#include <SDL3/SDL_vulkan.h>\n"))
		self.assertEqual(forbidden("src/render/vulkan.cpp", "#include <vulkan/vulkan.h>\n"), [])
		self.assertEqual(forbidden("src/sim/state.cpp", "#include <vector>\n"), [])

	def test_nondeterminism(self):
		self.assertTrue(check.NONDETERMINISM.search("std::unordered_map<int, int> m;"))
		self.assertTrue(check.NONDETERMINISM.search("auto t = std::chrono::steady_clock::now();"))
		self.assertFalse(check.NONDETERMINISM.search("std::map<int, int> m;"))


class SizeLimitTest(unittest.TestCase):
	def problems(self, lengths, limits=""):
		return check.size_problems(lengths, limits)

	def test_new_file_past_the_limit(self):
		self.assertEqual(self.problems({"src/a.cpp": 800}), [])
		self.assertTrue(self.problems({"src/a.cpp": 801}))

	def test_listed_file_within_its_ceiling(self):
		self.assertEqual(self.problems({"src/a.cpp": 1000}, "src/a.cpp 1100\n"), [])
		self.assertTrue(self.problems({"src/a.cpp": 1101}, "src/a.cpp 1100\n"))

	def test_ceiling_only_goes_down(self):
		self.assertTrue(self.problems({"src/a.cpp": 900}, "src/a.cpp 1100\n"))
		self.assertTrue(self.problems({"src/a.cpp": 700}, "src/a.cpp 1100\n"))

	def test_list_is_kept_clean(self):
		self.assertTrue(self.problems({}, "src/gone.cpp 900\n"))
		self.assertTrue(self.problems({}, "src/a.cpp lots\n"))
		self.assertEqual(self.problems({}, "# a comment\n\n"), [])


class PassedBeforeTest(unittest.TestCase):
	def setUp(self):
		folder = tempfile.TemporaryDirectory()
		self.addCleanup(folder.cleanup)
		self.addCleanup(setattr, check, "ROOT", check.ROOT)
		self.root = check.ROOT = Path(folder.name)
		# A commit hook runs this with git's own variables set, which would name the real repository.
		for name in [n for n in os.environ if n.startswith("GIT_")]:
			self.addCleanup(os.environ.__setitem__, name, os.environ.pop(name))
		self.git("init", "-q")
		(self.root / ".gitignore").write_text("*.log\nbuild/\n")
		(self.root / "docs").mkdir()
		(self.root / "docs/a.md").write_text("one\n")
		(self.root / "a.cpp").write_text("one\n")
		self.git("add", ".")

	def git(self, *args):
		subprocess.run(["git", *args], cwd=self.root, check=True, capture_output=True)

	def key(self, around=("sdk",)):
		return check.code_key(check.index_entries(), around)

	def test_the_key_follows_code_and_machine_not_documents(self):
		first = self.key()
		(self.root / "docs/a.md").write_text("two\n")
		self.git("add", ".")
		self.assertEqual(self.key(), first)
		self.assertNotEqual(self.key(("another sdk",)), first)
		(self.root / "a.cpp").write_text("two\n")
		self.git("add", ".")
		self.assertNotEqual(self.key(), first)

	def test_files_that_are_not_in_the_commit_are_seen(self):
		self.assertTrue(check.built_files_match_index())
		(self.root / "build").mkdir()
		(self.root / "build/x.o").write_text("")
		self.assertTrue(check.built_files_match_index())
		for stray in ("new.h", "ignored.log"):
			(self.root / stray).write_text("")
			self.assertFalse(check.built_files_match_index(), stray)
			(self.root / stray).unlink()
		(self.root / "a.cpp").write_text("edited, not staged\n")
		self.assertFalse(check.built_files_match_index())

	def test_a_note_lasts_a_day(self):
		notes = self.root / "notes"
		check.note_pass(notes, "k", 0)
		written = (notes / "k").stat().st_mtime
		self.assertTrue(check.passed_before(notes, "k", written + 60))
		self.assertFalse(check.passed_before(notes, "k", written + check.PASS_LASTS))
		self.assertFalse(check.passed_before(notes, "other", written))
		self.assertFalse(check.passed_before(notes, None, written))
		check.note_pass(notes, "new", written + check.PASS_LASTS)
		self.assertFalse((notes / "k").exists())

	def test_a_retry_after_a_failed_speed_gate_runs_only_the_gate(self):
		runs, fast = [], [False, True, True]
		stubs = {"key_now": lambda: "k", "build_and_test": lambda _: runs.append("tests") or True,
		         "fast_enough": lambda _: runs.append("gate") or fast.pop(0)}
		for name, stub in stubs.items():
			self.addCleanup(setattr, check, name, getattr(check, name))
			setattr(check, name, stub)
		self.assertFalse(check.code_passes(self.root, False))
		self.assertTrue(check.code_passes(self.root, False))
		self.assertEqual(runs, ["tests", "gate", "gate"])
		self.assertTrue(check.code_passes(self.root, False))
		self.assertEqual(len(runs), 3)
		self.assertTrue(check.code_passes(self.root, True))
		self.assertEqual(runs[3:], ["tests", "gate"])

	def test_failed_tests_are_not_noted(self):
		for name, stub in {"key_now": lambda: "k", "build_and_test": lambda _: False}.items():
			self.addCleanup(setattr, check, name, getattr(check, name))
			setattr(check, name, stub)
		self.assertFalse(check.code_passes(self.root, False))
		self.assertFalse((self.root / check.TESTED).exists())


class SpeedGateTest(unittest.TestCase):
	def test_software_drawing_names(self):
		for device in ("llvmpipe (LLVM 19.1.7, 256 bits)", "lavapipe", "SwiftShader Device"):
			self.assertTrue(check.SOFTWARE_DRAWING.search(device), device)
		for device in ("NVIDIA GeForce RTX 4070", "AMD Radeon RX 7800 XT (RADV NAVI32)", "Intel(R) UHD Graphics 770"):
			self.assertFalse(check.SOFTWARE_DRAWING.search(device), device)

	def test_r1_judges_vulkan_only(self):
		fast = "vulkan  Virtio-GPU Venus (AMD Radeon Graphics (RADV RENOIR)): 900 steps/s, 15.0x the DS\n"
		slow_gl = "opengl  OpenGL: virgl (AMD Radeon Graphics): 74 steps/s, 1.2x the DS\n"
		self.assertEqual(check.judge_r1(fast + slow_gl, "opengl: below 10.0x\n"),
		                 (True, ["OpenGL not judged for R1 for now (O36)"]))
		self.assertEqual(check.judge_r1("vulkan  Virtio-GPU Venus (AMD): 0 steps/s, 0.0x\n" + slow_gl,
		                                "vulkan: below 10.0x\nopengl: below 10.0x\n"),
		                 (False, ["OpenGL not judged for R1 for now (O36)", "R1 failed: vulkan: below 10.0x"]))
		self.assertFalse(check.judge_r1(slow_gl, "vulkan: pt_play: vkCreateInstance failed: VkResult -1\n")[0])
		self.assertFalse(check.ran_vulkan("", "build failed\n"))
		self.assertTrue(check.ran_vulkan(slow_gl, "vulkan: pt_play: vkCreateInstance failed: VkResult -1\n"))
		self.assertTrue(check.ran_vulkan("vulkan  llvmpipe: 500 steps/s\n", ""))
		self.assertTrue(check.judge_r1("vulkan  llvmpipe (LLVM 22.1.8, 256 bits): 500 steps/s, 8.4x\n" + slow_gl,
		                               "vulkan: below 10.0x\n")[0])

	def test_an_unmeasured_run_fails_with_its_error(self):
		ok, notes = check.judge_r1("", "ninja: build stopped: subcommand failed.\n\n")
		self.assertFalse(ok)
		self.assertTrue(notes[0].startswith("R1 failed, not measured"), notes)
		self.assertTrue(notes[0].endswith("its last error: ninja: build stopped: subcommand failed."), notes)
		silent = notes[0].split("its last error: ")[0] + "its last error: no output"
		self.assertEqual(check.judge_r1("", ""), (False, [silent]))

	def test_the_gate_retries_once_then_fails_unmeasured(self):
		from unittest import mock
		import io, contextlib, subprocess
		ran = mock.Mock(return_value=subprocess.CompletedProcess([], 1, "", "flatpak: bwrap failed\n"))
		printed = io.StringIO()
		with mock.patch.dict(check.os.environ, {"PT_ROM": "rom"}), mock.patch.object(check.subprocess, "run", ran), \
		     mock.patch.object(check.pathlib.Path, "exists", return_value=True), \
		     contextlib.redirect_stdout(printed), contextlib.redirect_stderr(io.StringIO()):
			self.assertFalse(check.speed_gate())
		self.assertEqual(ran.call_count, check.BENCH_TRIES)
		self.assertIn("its last error: flatpak: bwrap failed", printed.getvalue())

	def test_a_run_past_its_timeout_is_killed_with_its_children(self):
		import os, time
		import bench
		# A run that never ends, as pt_play's deadlock: it starts a child that ignores SIGTERM, and both sleep.
		never = ("import signal, subprocess, sys, time; signal.signal(signal.SIGTERM, signal.SIG_IGN); "
		         "child = subprocess.Popen([sys.executable, '-c', 'import signal, time; "
		         "signal.signal(signal.SIGTERM, signal.SIG_IGN); time.sleep(600)']); "
		         "print('started', child.pid, file=sys.stderr, flush=True); time.sleep(600)")
		code, out, err = bench.run_bounded([sys.executable, "-c", never], 2)
		self.assertIsNone(code)
		child = int(err.split()[1])
		for _ in range(50):  # the child, reparented, is reaped by init soon after the kill
			try:
				os.kill(child, 0)
			except ProcessLookupError:
				break
			time.sleep(0.1)
		else:
			self.fail(f"process {child} still runs")
		line = bench.timed_out("vulkan", 2, err)
		self.assertTrue(line.startswith("vulkan: timed out after 2 s; its last lines: started "), line)

	def test_a_timed_out_run_fails_unmeasured(self):
		import bench
		err = bench.timed_out("vulkan", 300, "a\n\nb\nc\nd\n") + "\n"
		self.assertTrue(check.ran_vulkan("", err))
		self.assertEqual(check.judge_r1("", err), (False, ["R1 failed, not measured: timed out after 300 s; its last "
		                                                  "lines: b | c | d"]))
		self.assertEqual(bench.timed_out("opengl", 300, ""), "opengl: timed out after 300 s; its last lines: no output")



class ScreenshotsTest(unittest.TestCase):
	def setUp(self):
		import tempfile
		self.dir = tempfile.TemporaryDirectory()
		self.root, check.ROOT = check.ROOT, Path(self.dir.name)
		(check.ROOT / "docs" / "screenshots").mkdir(parents=True)

	def tearDown(self):
		check.ROOT = self.root
		self.dir.cleanup()

	def write(self, name, data):
		(check.ROOT / "docs" / "screenshots" / name).write_bytes(data)
		return f"docs/screenshots/{name}"

	def test_small_pngs_pass(self):
		self.assertEqual(check.lint([self.write("a.png", check.PNG_SIGNATURE + b"\0" * 100)]), [])

	def test_limits(self):
		self.assertTrue(check.lint([self.write("a.png", check.PNG_SIGNATURE + b"\0" * check.MAX_SCREENSHOT_BYTES)]))
		self.assertTrue(check.lint([self.write("a.ppm", b"P6 1 1 255\n\0\0\0")]))
		self.assertTrue(check.lint([self.write("a.png", b"not a png\0")]))
		many = [self.write(f"{i}.png", check.PNG_SIGNATURE) for i in range(check.MAX_SCREENSHOTS + 1)]
		self.assertTrue(check.lint(many))


class StyleTest(unittest.TestCase):
	def test_tuple_counts_in_headers_only(self):
		line = "std::tuple<int, int> f();\n"
		self.assertEqual(style.counts_in("src/sim/a.h", line)[0]["tuple"], 1)
		self.assertEqual(style.counts_in("src/sim/a.cpp", line)[0]["tuple"], 0)

	def test_hex_counts_unless_the_line_names_it(self):
		self.assertEqual(style.counts_in("src/sim/a.cpp", "w.u8(0x1118, 1);\n")[0]["hex"], 1)
		self.assertEqual(style.counts_in("src/sim/a.cpp", "constexpr int kAt = 0x1118;\n")[0]["hex"], 0)
		self.assertEqual(style.counts_in("src/sim/a.cpp", 'f("0x1118");\n')[0]["hex"], 0)

	def test_chain_counts_ids_past_the_limit(self):
		text = "".join(f"if (move == Move::M{i}) {{}}\n" for i in range(style.CHAIN_LIMIT + 2))
		_, compared = style.counts_in("src/sim/a.cpp", text)
		self.assertEqual(len(compared["move"]), style.CHAIN_LIMIT + 2)

	def test_only_a_rise_fails(self):
		base = {"src/sim": {"tuple": 1, "hex": 5, "chain": 2}}
		self.assertEqual(style.risen({"src/sim": {"tuple": 0, "hex": 5, "chain": 1}}, base), [])
		self.assertTrue(style.risen({"src/sim": {"tuple": 1, "hex": 6, "chain": 2}}, base))
		self.assertTrue(style.risen({"src/new": {"tuple": 0, "hex": 1, "chain": 0}}, base))


class ManualMemoryTest(unittest.TestCase):
	def found(self, line):
		return [what for _, what in check.manual_memory(line)]

	def test_new_and_delete_are_refused(self):
		for line in ("auto *p = new Thing();", "std::unique_ptr<T> t(new T(a));", "new (buffer) T;", "delete p;",
		             "delete[] items;", "void *m = malloc(8);", "std::free(m);"):
			self.assertTrue(self.found(line), line)

	def test_what_is_not_manual_memory(self):
		for line in ("Window(const Window &) = delete;", "auto w = std::make_unique<Window>(Made{});",
		             "// a new game makes new people", 'fail("a new game has none");', "const bool newline = true;",
		             "pool.free(handle);", "vkFreeMemory(device, memory, nullptr);"):
			self.assertEqual(self.found(line), [], line)


class TwoCommentsTest(unittest.TestCase):
	def test_a_comment_pushed_behind_another_is_refused(self):
		self.assertEqual(check.two_comments("int a;  // a's  // b's: pushed here"), [1])
		self.assertEqual(check.two_comments("x\n\tstd::vector<int> v_;  // 250's  // 762's"), [2])

	def test_what_is_one_comment(self):
		for text in ("int a;  // a's, see https://example.org", "// a comment // with slashes", 'f("a // b");  // c',
		             "int a;  // one", "\t// int a;  // b"):
			self.assertEqual(check.two_comments(text), [], text)


def free(path, how=fcntl.LOCK_EX):
	with open(path, "w") as f:
		try:
			fcntl.flock(f, how | fcntl.LOCK_NB)
			return True
		except BlockingIOError:
			return False


class BuildLockTest(unittest.TestCase):
	def setUp(self):
		folder = tempfile.TemporaryDirectory()
		self.addCleanup(folder.cleanup)
		self.common = Path(folder.name)

	def test_slots_follow_the_memory(self):
		for gib, want in ((8, 1), (15, 1), (27, 1), (31, 2), (128, 2)):
			self.assertEqual(check.slots(gib << 30), want, gib)

	def test_as_many_checks_as_slots(self):
		first, second = (self.common / name for name in check.SLOT_FILES)
		with check.build_slot(self.common, 2):
			self.assertEqual((free(first), free(second)), (False, True))
			with check.build_slot(self.common, 2):
				self.assertEqual((free(first), free(second)), (False, False))
			self.assertTrue(free(second))
		self.assertTrue(free(first))

	def another_check(self):
		script = ("import sys, pathlib; sys.path.insert(0, sys.argv[1]); import check\n"
		          "with check.build_slot(pathlib.Path(sys.argv[2]), 1): print('in', flush=True)")
		other = subprocess.Popen([sys.executable, "-c", script, str(Path(check.__file__).parent), str(self.common)],
		                         stdout=subprocess.PIPE, text=True)
		self.addCleanup(other.stdout.close)
		return other

	def test_a_new_check_waits_behind_the_one_that_is_next(self):
		with open(self.common / check.SLOT_QUEUE, "w") as queue:
			fcntl.flock(queue, fcntl.LOCK_EX)
			other = self.another_check()
			self.assertIn("waiting", other.stdout.readline())
			self.assertTrue(free(self.common / check.SLOT_FILES[0]))
		self.assertEqual(other.stdout.readline(), "in\n")
		self.assertEqual(other.wait(), 0)

	def test_a_check_past_the_slots_waits(self):
		with check.build_slot(self.common, 1):
			other = self.another_check()
			self.assertIn("waiting", other.stdout.readline())
		self.assertEqual(other.stdout.readline(), "in\n")
		self.assertEqual(other.wait(), 0)

	def test_builds_run_together_and_the_speed_gate_alone(self):
		quiet, turn = self.common / check.QUIET_FILE, self.common / check.TURN_FILE
		with check.beside_others(self.common):
			with check.beside_others(self.common):
				self.assertFalse(free(quiet))
				self.assertTrue(free(quiet, fcntl.LOCK_SH))
				self.assertTrue(free(turn))
		with check.alone(self.common):
			self.assertFalse(free(quiet, fcntl.LOCK_SH))
			self.assertFalse(free(turn))
		self.assertTrue(free(quiet))


if __name__ == "__main__":
	unittest.main()

