"""Tests of the gate's rules that need no build."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check  # noqa: E402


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


class SpeedGateTest(unittest.TestCase):
	def test_software_drawing_names(self):
		for device in ("llvmpipe (LLVM 19.1.7, 256 bits)", "lavapipe", "SwiftShader Device"):
			self.assertTrue(check.SOFTWARE_DRAWING.search(device), device)
		for device in ("NVIDIA GeForce RTX 4070", "AMD Radeon RX 7800 XT (RADV NAVI32)", "Intel(R) UHD Graphics 770"):
			self.assertFalse(check.SOFTWARE_DRAWING.search(device), device)

	def test_r1_judges_vulkan_only(self):
		fast = "vulkan  Virtio-GPU Venus (AMD Radeon Graphics (RADV RENOIR)): 900 steps/s, 15.0x the DS\n"
		slow_gl = "opengl  OpenGL: virgl (AMD Radeon Graphics): 74 steps/s, 1.2x the DS\n"
		self.assertTrue(check.judge_r1(fast + slow_gl, "opengl: below 10.0x\n"))
		self.assertFalse(check.judge_r1("vulkan  Virtio-GPU Venus (AMD): 0 steps/s, 0.0x\n" + slow_gl,
		                                "vulkan: below 10.0x\nopengl: below 10.0x\n"))
		self.assertFalse(check.judge_r1(slow_gl, "vulkan: pt_play: vkCreateInstance failed: VkResult -1\n"))
		self.assertFalse(check.judge_r1("", "build failed\n"))
		self.assertTrue(check.judge_r1("vulkan  llvmpipe (LLVM 22.1.8, 256 bits): 500 steps/s, 8.4x\n" + slow_gl,
		                               "vulkan: below 10.0x\n"))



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


if __name__ == "__main__":
	unittest.main()
