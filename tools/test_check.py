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


if __name__ == "__main__":
	unittest.main()
