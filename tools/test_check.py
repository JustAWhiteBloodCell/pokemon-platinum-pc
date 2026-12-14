"""Tests of the gate's rules that need no build."""
import fcntl
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check  # noqa: E402
import style  # noqa: E402


forbidden = check.forbidden_includes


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


class BuildLockTest(unittest.TestCase):
	def test_a_second_check_waits_for_the_first(self):
		with tempfile.TemporaryDirectory() as common:
			with check.one_build_at_a_time(Path(common)):
				with open(Path(common) / check.LOCK_FILE, "w") as other:
					with self.assertRaises(BlockingIOError):
						fcntl.flock(other, fcntl.LOCK_EX | fcntl.LOCK_NB)
			with open(Path(common) / check.LOCK_FILE, "w") as other:
				fcntl.flock(other, fcntl.LOCK_EX | fcntl.LOCK_NB)


if __name__ == "__main__":
	unittest.main()

