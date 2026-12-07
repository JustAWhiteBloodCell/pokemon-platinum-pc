"""The town map Fly opens (town-map.md), from `grass-jit.dst` (Route 201, every badge written, Fly picked as
field_party_use.py picks it). The app's work is the first argument of the cursor's step routine (ARM9 overlay 80,
0x021D18F8; the explainer named it): +0x2C the map buffer, +0x34 the page, whose +0x18 and +0x1C are the cursor's
block. A frame number counts from the first frame a key is held. Checked, each from a fresh load:
- the map opens with the cursor on the player's block (3, 26), the page's zone (+0x20) Route 201's 342, and the
  buffer's open bytes (+0x124, one a slot) 1 for slot 0 (Twinleaf) only;
- a held key moves the cursor one block on frame 2, then one block every 6 or 7 frames; held right, up, left and down
  it stops at x 28, z 6, x 1 and z 28;
- down once from the start, then A: the cursor is on (3, 27), Twinleaf's zone 411, and the buffer gets +0x10 = 1,
  +0x14 = 3, +0x18 = 27, +0x1C = 411, and the screen closes (the step routine runs no more);
- the cursor on Jubilife City's block (5, 24, zone 3), whose slot 7 is closed: A changes nothing in 60 frames, nor
  with its open byte written 1 after the map opened and the cursor moved off and back; with flag 0x9B7 set before
  Fly is used, the open byte is 1 and A gives the buffer +0x10 = 1 and +0x1C = 3;
- B: the screen closes with +0x10 = 0.
About 1 min. usage: run.sh town_map_fly.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_fly as ff  # noqa: E402
import field_party_use as fp  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

STEP = 0x021D18F8  # the cursor's step routine, called each frame while the map is up


class Map:
    def __init__(self, nds: Nds, opened: int | None = None):
        self.nds, self.work, self.calls = nds, None, 0

        def seen(addr, size):
            self.calls += 1
            if self.work is None:
                self.work = nds.register("r0")
        nds.load(str(ROOT / ".harness/states/grass-jit.dst"))
        nds.hook("exec", STEP, seen)
        def setup():
            nds.write(fp.BADGES, b"\xff")
            if opened is not None:
                ff.set_flag(nds, ff.TOWNS + opened, True)
        fp.used(nds, "fly", setup, frames=120)
        nds.run(2)
        self.page, self.buffer = nds.u32(self.work + 0x34), nds.u32(self.work + 0x2C)

    def cursor(self) -> tuple:
        return self.nds.u32(self.page + 0x18), self.nds.u32(self.page + 0x1C)

    def tap(self, key: str, times: int = 1) -> None:
        for _ in range(times):
            self.nds.hold(key)
            self.nds.run(3)
            self.nds.hold()
            self.nds.run(30)

    def held(self, key: str, frames: int) -> list:
        """The frames (from 1) on which the cursor's block changed, and where it ended."""
        changes, last = [], self.cursor()
        self.nds.hold(key)
        for f in range(frames):
            self.nds.run(1)
            if self.cursor() != last:
                last = self.cursor()
                changes.append(f + 1)
        self.nds.hold()
        self.nds.run(12)
        return changes

    def chosen(self) -> tuple:
        b = self.buffer
        return tuple(self.nds.u32(b + o) for o in (0x10, 0x14, 0x18, 0x1C))

    def closed_after(self, key: str, frames: int = 60) -> bool:
        self.nds.hold(key)
        self.nds.run(4)
        self.nds.hold()
        self.nds.run(frames)
        before = self.calls
        self.nds.run(4)
        return self.calls == before


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    (ROOT / "build/town_map_fly.log").unlink(missing_ok=True)
    results = []

    def check(name, got, want):
        ok = want(got) if callable(want) else got == want
        results.append(ok)
        line = f"{'ok  ' if ok else 'FAIL'} {name}: {got}"
        print(line, flush=True)
        with open(ROOT / "build/town_map_fly.log", "a") as log:
            log.write(line + "\n")

    m = Map(nds)
    check("at open", (m.cursor(), nds.u32(m.page + 0x20), list(nds.read(m.buffer + 0x124, 20))),
          ((3, 26), 342, [1] + [0] * 19))
    right = m.held("right", 200)
    gaps = {b - a for a, b in zip(right, right[1:])}
    check("held right: first step, gaps, end", (right[0], sorted(gaps), m.cursor()), (2, [6, 7], (28, 26)))
    m.held("up", 200)
    check("held up", m.cursor(), (28, 6))
    m.held("left", 200)
    check("held left", m.cursor(), (1, 6))
    m.held("down", 200)
    check("held down", m.cursor(), (1, 28))

    m = Map(nds)
    m.tap("down")
    check("down once", (m.cursor(), nds.u32(m.page + 0x20)), ((3, 27), 411))
    closed = m.closed_after("a")
    check("A on Twinleaf", (m.chosen(), closed), ((1, 3, 27, 411), True))

    m = Map(nds)
    m.tap("right", 2)
    m.tap("up", 2)
    check("on Jubilife", (m.cursor(), nds.u32(m.page + 0x20)), ((5, 24), 3))
    closed = m.closed_after("a")
    check("A on closed Jubilife", (m.chosen()[0], closed), (0, False))
    nds.write(m.buffer + 0x124 + 7, b"\x01")
    m.tap("left")
    m.tap("right")
    check("open byte written after opening", (m.chosen()[0], m.closed_after("a")), (0, False))

    m = Map(nds, opened=7)
    check("open byte with flag 0x9B7", nds.u8(m.buffer + 0x124 + 7), 1)
    m.tap("right", 2)
    m.tap("up", 2)
    closed = m.closed_after("a")
    check("A on Jubilife opened", (m.chosen()[0], m.chosen()[3], closed), (1, 3, True))

    m = Map(nds)
    check("B", (m.closed_after("b"), m.chosen()[0]), (True, 0))
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
