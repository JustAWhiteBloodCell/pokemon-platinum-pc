"""What the Pokédex screen lists (pokedex.md, The list). From `grass-jit.dst` (Route 201: Turtwig caught, Chimchar
seen), the start menu's first row opens the Pokédex once the save's Pokédex section (0x0227F4D8) has +0x31A set. The
explainer named the list builder (overlay 21 0x021D3464, called from 0x021D369C): r0 the list's work, r1 the sort, r2
the name group, r3 the first type, and on the stack the second type, the shape, the mode, a heap and the search flag.
Its output: entries {species, 1 seen or 2 caught} at work+4 with their count at +0xF70, slots at +0xF74 with their
count at +0x172C, the seen and caught counts at +0x1738 and +0x173C. A case sets bits in the section and the builder's
arguments as it starts, and compares the output with `predicted`, the rule the doc states, over the ROM's lists.
Checked, each from a fresh load:
- in the state, the builder gets mode 0 and every criterion 0; with +0x31B set it gets mode 1;
- with +0x31A clear, A on the start menu runs no builder;
- the regional and national lists with gaps, every sort, both types, the shape, the name groups, the search flag, and
  filters that leave nothing; a species with its caught bit and not its seen bit is never listed.
About 3 min. usage: run.sh dex_list.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
from nds import ROOT, Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

DEX = 0x0227F4D8  # the save's Pokédex section (block 0 + 0x1328)
CAUGHT, SEEN, HAS, NATIONAL = 0x4, 0x44, 0x31A, 0x31B
BUILD, CALLED = 0x021D3464, 0x021D36A0  # the builder, and where the screen's call returns
GAP = 0x1EE
LISTS = "application/zukanlist/zkn_data/zukan_data.narc"


class Model:
    """The doc's rule over the ROM's lists (list n is member n + 11)."""

    def __init__(self, rom: Rom):
        ids = {p: i for i, p in rom.names.items()}
        a = Narc(rom.file(ids[LISTS]))
        self.lists = [list(struct.unpack(f"<{len(a.member(m)) // 2}H", a.member(m))) for m in range(11, 58)]

    def predicted(self, seen: set, caught: set, mode=0, sort=0, group=0, type1=0, type2=0, shape=0, searching=0):
        caught = caught & seen
        base = self.lists[0 if mode else 1]
        work = [s for s in base if s in seen]
        if sort:
            keep = seen if sort == 1 else caught
            work = [s for s in self.lists[sort + 1] if s in work and s in keep]
        for arg, first, keep in ((group, 6, seen), (type1, 15, caught), (type2, 15, caught), (shape, 32, seen)):
            if arg:
                filt = set(self.lists[first + arg])
                work = [s for s in work if s in filt and s in keep]
        entries = [(s, 2 if s in caught else 1) for s in work]
        if not entries:
            return 0, [], [], (0, 0)
        if searching or sort or group or type1 or type2 or shape:
            slots = list(range(len(entries)))
        else:
            index = {s: i for i, s in enumerate(work)}
            slots = [index.get(s, GAP) for s in base]
            while slots[-1] == GAP:
                slots.pop()
        return 1, entries, slots, (len(entries), sum(st == 2 for _, st in entries))


def bit(nds: Nds, off: int, s: int, on: bool) -> None:
    a = DEX + off + (s - 1) // 8
    v, m = nds.u8(a), 1 << (s - 1) % 8
    nds.write(a, bytes([v | m if on else v & ~m]))


def bits(nds: Nds, off: int) -> set:
    d = nds.read(DEX + off, 0x40)
    return {s for s in range(1, 494) if d[(s - 1) // 8] >> (s - 1) % 8 & 1}


def opened(nds: Nds, setup=lambda: None, regs: dict = {}, stack: dict = {}) -> dict:
    """Open the Pokédex from the start menu with `setup` done first and the builder's arguments changed as it starts:
    its arguments as given, the bits, and what it returned and wrote."""
    nds.load(str(ROOT / ".harness/states/grass-jit.dst"))
    nds.run(2)
    nds.write(DEX + HAS, b"\x01")
    setup()
    out = {"seen": bits(nds, SEEN), "caught": bits(nds, CAUGHT)}

    def start(addr, size):
        if nds.register("r14") & ~1 != CALLED or "work" in out:
            return
        sp = nds.register("r13")
        out["work"] = nds.register("r0")
        out["args"] = [nds.register(f"r{i}") for i in (1, 2, 3)] + [nds.u32(sp + 4 * i) for i in (0, 1, 2, 4)]
        for r, v in regs.items():
            nds.set_register(r, v)
        for i, v in stack.items():
            nds.w32(sp + 4 * i, v)

    def done(addr, size):
        if "work" not in out or "got" in out:
            return
        w = out["work"]
        n, k = nds.u32(w + 0xF70), nds.u32(w + 0x172C)
        entries = [struct.unpack_from("<II", nds.read(w + 4 + 8 * i, 8)) for i in range(min(n, 494))]
        slots = [nds.u32(w + 0xF74 + 4 * i) for i in range(min(k, 494))]
        out["got"] = (nds.register("r0"), entries, slots, (nds.u32(w + 0x1738), nds.u32(w + 0x173C)))

    nds.hook("exec", BUILD, start)
    nds.hook("exec", CALLED, done)
    nds.press("x", frames=4, release=40)
    nds.press("a", frames=4, release=200)
    nds.hook("exec", BUILD, None)
    nds.hook("exec", CALLED, None)
    return out


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    model = Model(rom)
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/dex_list")
    results = []

    def check(name, got, want):
        results.append(got == want)
        short = got if len(str(got)) < 160 else str(got)[:160] + "..."
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {short}", flush=True)

    def more():
        for s in (393, 54):
            bit(nds, CAUGHT, s, True)
            bit(nds, SEEN, s, True)
        for s in (396, 399):
            bit(nds, SEEN, s, True)
        bit(nds, CAUGHT, 403, True)

    def case(name, setup=lambda: None, **args):
        regs = {r: args[k] for k, r in (("sort", "r1"), ("group", "r2"), ("type1", "r3")) if k in args}
        stack = {i: args[k] for k, i in (("type2", 0), ("shape", 1), ("mode", 2), ("searching", 4)) if k in args}
        o = opened(nds, setup, regs, stack)
        check(name, o.get("got"), model.predicted(o["seen"], o["caught"], **args))
        return o

    o = case("the state's list")
    check("the state's arguments", o.get("args"), [0] * 7)
    o = case("national flag", lambda: nds.write(DEX + NATIONAL, b"\x01"), mode=1)
    check("the national flag gives mode 1", o.get("args"), [0, 0, 0, 0, 0, 1, 0])
    check("no Pokédex, no list", opened(nds, lambda: nds.write(DEX + HAS, b"\x00")).get("args"), None)
    case("regional, more seen", more)
    case("national, more seen", more, mode=1)
    for sort in range(1, 6):
        case(f"sort {sort}", more, sort=sort, mode=1)
    case("searching", more, searching=1)
    case("first type 12 (grass)", more, type1=12)
    case("second type 12", more, type2=12)
    case("first type 10 (fire), seen only", more, type1=10)
    case("types 11 and 12", more, type1=11, type2=12)
    case("name sort, type 11 (water)", more, sort=1, type1=11, mode=1)
    case("name group 1", more, group=1)
    case("name sort, name group 6", more, sort=1, group=6, mode=1)
    case("name group 5, none", more, group=5)
    case("Starly's shape", more, shape=1 + Narc(rom.file({p: i for i, p in rom.names.items()}[LISTS])).member(2)[396])
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
