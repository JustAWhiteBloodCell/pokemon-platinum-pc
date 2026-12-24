"""The harness scripts, read and not run: no script uses a name that nothing defines, and each that imports a neighbour
puts its folder on the path, which run.sh leaves off (python3 -I)."""
import builtins
import functools
import re
import symtable
import tempfile
import unittest
from pathlib import Path

HARNESS = Path(__file__).resolve().parent / "harness"
KNOWN = set(dir(builtins)) | {"__file__"}
IMPORT = re.compile(r"^[ \t]*(?:from[ \t]+(\w+)[\w.]*[ \t]+import|import[ \t]+([^#\n;]+))", re.M)
OWN_FOLDER = re.compile(r"str\((?:HERE|(?:pathlib\.)?Path\(__file__\)\.resolve\(\)\.parent)\)")


def undefined(source: str, name: str) -> set[str]:
	"""The names a script reads as globals and never sets. One hidden by a wrong local of the same name is not seen."""
	top = symtable.symtable(source, name, "exec")
	todo, tables = [top], []
	while todo:
		tables.append(todo.pop())
		todo += tables[-1].get_children()
	symbols = [(t is top, s) for t in tables for s in t.get_symbols()]
	is_set = {s.get_name() for at_top, s in symbols
	          if (at_top or s.is_declared_global()) and (s.is_assigned() or s.is_imported() or s.is_namespace())}
	return {s.get_name() for at_top, s in symbols if s.is_referenced() and (at_top or s.is_global())} - is_set - KNOWN


@functools.cache
def imported(source: str) -> set[str]:
	names = set()
	for module, several in IMPORT.findall(source):
		names |= {module} if module else {part.split()[0].split(".")[0] for part in several.split(",") if part.strip()}
	return names


@functools.cache
def path_lines(source: str) -> list[str]:
	return [line for line in source.splitlines() if "sys.path" in line]


def unreachable(name: str, sources: dict[str, str], others: set[str]) -> set[str]:
	"""The neighbours (`sources`) and modules of tools/re (`others`) that script `name` imports with no way to find them.
	A neighbour may put tools/re on the path for it."""
	own = any(OWN_FOLDER.search(line) for line in path_lines(sources[name]))
	missing = set() if own else imported(sources[name]) & sources.keys()
	seen, todo = set(), {name}
	while todo:
		one = todo.pop()
		seen.add(one)
		if any('"re"' in line for line in path_lines(sources[one])):
			return missing
		todo |= (imported(sources[one]) & sources.keys()) - seen
	return missing | (imported(sources[name]) & others - sources.keys())


def faults(folder: Path) -> list[str]:
	sources = {p.stem: p.read_text() for p in sorted(folder.glob("*.py"))}
	others = {p.stem for p in (folder.parent / "re").glob("*.py")}
	return [f"{name}.py: {what} {', '.join(sorted(found))}" for name, source in sources.items()
	        for what, found in (("nothing defines", undefined(source, name)),
	                            ("no folder on the path for", unreachable(name, sources, others))) if found]


class HarnessScripts(unittest.TestCase):
	def test_todays(self):
		self.assertEqual(faults(HARNESS), [])

	def check(self, source: str, expected: list[str]):
		with tempfile.TemporaryDirectory() as d:
			folder, re_tools = Path(d) / "harness", Path(d) / "re"
			folder.mkdir()
			re_tools.mkdir()
			(folder / "nds.py").write_text("class Nds: pass\n")
			(re_tools / "ndsfs.py").write_text("")
			(folder / "a.py").write_text(source)
			self.assertEqual(faults(folder), expected)

	def test_name_that_is_gone(self):
		self.check("def run(name):\n\tk = {}\n\tprint(f'{name} {c[0]} {k}')\n", ["a.py: nothing defines c"])

	def test_names_set_elsewhere(self):
		self.check("def f():\n\tglobal n\n\tn = [x for x in range(3)]\ndef g():\n\treturn n, len(n), __file__\n", [])

	def test_neighbour(self):
		own = "import sys\nfrom pathlib import Path\nsys.path.insert(0, str(Path(__file__).resolve().parent))\n"
		self.check("from nds import Nds\nNds()\n", ["a.py: no folder on the path for nds"])
		self.check(own + "from nds import Nds\nNds()\n", [])
		self.check(own + "import ndsfs\n", ["a.py: no folder on the path for ndsfs"])
		self.check(own.replace(".parent)", '.parents[1] / "re")') + "import ndsfs, nds\n",
		           ["a.py: no folder on the path for nds"])


if __name__ == "__main__":
	unittest.main()
