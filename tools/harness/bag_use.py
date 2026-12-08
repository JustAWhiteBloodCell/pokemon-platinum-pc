#!/usr/bin/env python3
"""USE on a Repel and an Escape Rope from the field bag (docs/design/field-menus.md, Repel and Escape Rope), from
`grass-jit.dst` (Route 201, zone 342, tile (115, 854), plain ground). The Items pocket (RAM 0x0227E7E0) holds the
case's items alone; the bag opens from the field menu and A on the first item opens its menu. A frame number counts
from the first frame of the A on USE as 1. The repel's step count is the byte REPEL (save block 0x19 + 0x14F in RAM:
the byte that went from 0 to the Repel's 100 on its use, the explainer's reading named the block and offset).
Prints, by case:
- repel: the frames the count changed, sounds played, the lower part of the upper screen first changed, and the
  step count; then the same from the A that closes the message; then a Super Repel's USE while the count is not 0;
- steps: from REPEL 2 and from 1, a step left: the count after it, the scripts started (their numbers) and sounds;
- rope: on the route as it is, then the closing A; with the zone header's map type 3 and bit 14 (Dig's test,
  field_party_use.py), with left held from 10 frames after the warp, the first frame the facing changes: the count's frames, sounds, the text's first frame, the location's change and to what.
With SHOTS, a folder, the upper screen at each case's end as NAME.ppm. About 3 minutes, without the JIT.
usage: run.sh tools/harness/bag_use.py ROM STATE.dst [SHOTS]
"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from nds import Nds  # noqa: E402
from party_give import region  # noqa: E402
import script_commands as sc  # noqa: E402  (sc.PLAYER: the player's facing)

ITEMS = 0x0227E7E0
REPEL = 0x02286223
LOCATION = 0x0227F430
ZONES, ROUTE = 0x020E601C, 342
PLAY = 0x02005748
START_SCRIPT = 0x0203E918  # field_party_use.py: starts a field script, its number in r1
OPTIONS, MID = 0x0227E214, 1
LOWER = (0, 136, 256, 192)  # the upper screen's part the messages print in
REPEL_ITEM, SUPER_REPEL, ESCAPE_ROPE = 79, 76, 78


class Run:
    def __init__(self, nds: Nds, shots: Path | None):
        self.nds, self.shots = nds, shots
        self.played: list[tuple[int, int]] = []
        self.scripts: list[tuple[int, int]] = []
        self.frame = 0
        nds.hook("exec", PLAY, lambda a, n: self.played.append((self.frame, nds.register("r0"))))
        nds.hook("exec", START_SCRIPT, lambda a, n: self.scripts.append((self.frame, nds.register("r1"))))

    def start(self, state: str, slots: list[tuple[int, int]], setup=lambda: None) -> None:
        nds = self.nds
        nds.load(state)
        nds.write(ITEMS, b"".join(struct.pack("<HH", i, n) for i, n in slots) + bytes(4))
        nds.w16(OPTIONS, nds.u16(OPTIONS) & ~0xF | MID)
        setup()
        nds.run(10)

    def tap(self, key: str, wait: int) -> None:
        self.nds.hold(key)
        self.nds.run(2)
        self.nds.hold()
        self.nds.run(wait)

    def watch(self, key: str | None, frames: int, held: int = 2, after: tuple[int, str] | None = None) -> dict:
        """Holds `key` for frames 1 to `held`, then runs: what changed on which frame. With `after`, (n, key2), holds
        key2 from n frames after the location changes, and gives the first frame the player's facing then changes."""
        nds = self.nds
        self.played.clear()
        self.scripts.clear()
        counts, text, shown, repel, moved, turned = [], [], None, [], None, None
        count, byte, where = nds.u16(ITEMS + 2), nds.u8(REPEL), struct.unpack("<5i", nds.read(LOCATION, 20))
        for f in range(1, frames + 1):
            self.frame = f
            if key and f <= held:
                nds.hold(key)
            elif after and moved and f >= moved[0] + after[0]:
                nds.hold(after[1])
            else:
                nds.hold()
            facing = nds.u32(sc.PLAYER)
            nds.run(1, render=1)
            now = region(bytes(nds.screens()[:256 * 192 * 3]), LOWER)
            if shown is not None and now != shown and not text:
                text.append(f)
            shown = now
            if nds.u16(ITEMS + 2) != count:
                count = nds.u16(ITEMS + 2)
                counts.append((f, count))
            if nds.u8(REPEL) != byte:
                byte = nds.u8(REPEL)
                repel.append((f, byte))
            loc = struct.unpack("<5i", nds.read(LOCATION, 20))
            if moved is None and loc != where:
                moved = (f, loc)
            elif after and moved and f > moved[0] + after[0] and turned is None and nds.u32(sc.PLAYER) != facing:
                turned = f
        self.frame = 0
        return {"counts": counts, "sounds": [(f, hex(s)) for f, s in self.played], "text": text, "repel": repel,
                "scripts": self.scripts[:], "moved": moved,
                "turned": turned}

    def shot(self, name: str) -> None:
        if self.shots:
            (self.shots / f"{name}.ppm").write_bytes(b"P6\n256 192\n255\n" + bytes(self.nds.screens()[:256 * 192 * 3]))

    def to_use(self) -> None:
        self.tap("x", 30)
        self.tap("down", 12)
        self.tap("a", 90)
        self.tap("a", 40)  # the first item's menu, USE on its first row


def main() -> int:
    rom, state = sys.argv[1], sys.argv[2]
    shots = Path(sys.argv[3]) if len(sys.argv) > 3 else None
    r = Run(Nds(rom, jit=False), shots)

    r.start(state, [(REPEL_ITEM, 5), (SUPER_REPEL, 2)])
    r.to_use()
    print("repel USE:", r.watch("a", 150), flush=True)
    r.shot("repel-used")
    print("  closing A:", r.watch("a", 60), flush=True)
    r.shot("repel-closed")
    r.tap("down", 12)
    r.tap("a", 40)
    print("super repel USE, count 100:", r.watch("a", 150), flush=True)
    r.shot("repel-refused")
    print("  closing A:", r.watch("a", 60), flush=True)

    for left in (2, 1):
        r.start(state, [(REPEL_ITEM, 5)], lambda: r.nds.write(REPEL, bytes([left])))
        print(f"a step from REPEL {left}:", r.watch("left", 200, held=17), flush=True)
        r.shot(f"steps-{left}")

    def cave() -> None:
        a = ZONES + 24 * ROUTE + 0x16
        r.nds.w16(a, r.nds.u16(a) & ~0x7F | 3 | 0x4000)

    for name, setup in (("rope-route", lambda: None), ("rope-cave", cave)):
        r.start(state, [(ESCAPE_ROPE, 3)], setup)
        r.to_use()
        print(f"{name}:", r.watch("a", 700 if name == "rope-cave" else 150,
                                       after=(10, "left") if name == "rope-cave" else None), flush=True)
        r.shot(name)
        if name != "rope-cave":
            print("  closing A:", r.watch("a", 60), flush=True)
    r.nds.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
