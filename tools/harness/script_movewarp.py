"""Command 394, a new tile for a warp of the zone's event data (script-commands/300-399.md, Command 394), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands and a cry. The
event data is at field system (script context +0x80) +0x14, its warp list at the pointer at +0x18, 12 bytes each (+0
x, +2 z). Checked, each from a fresh load, as the cry comes:
- `394 1 7 9`: warp 1's +0 is 7 and +2 is 9, every other byte of the first two warps as before;
- `394 0 x z` with x and z in variables (3, 4), and the warp in a variable: warp 0 at (3, 4);
- `394 1 7 9`, then `190` to the house's own zone 412: warp 1 is as it was before 394;
- the cry comes in 394's frame.
About 1 min. usage: run.sh script_movewarp.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FIELD, WARP = 0x80, 12


def moved(nds: Nds, patch: bytes) -> tuple:
    """The first two warps as 73 starts and as the cry comes, the event data's first 0x20 bytes, and the frames from
    394 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen, field = [0], [], [], []

    def warps():
        events = nds.u32(field[0] + 0x14)
        return nds.read(nds.u32(events + 0x18), 2 * WARP)

    def on73(addr, size):
        field.append(nds.u32(nds.register("r0") + FIELD))
        seen.append(warps())
        seen.append(nds.read(nds.u32(field[0] + 0x14), 0x20))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        seen.append(warps())

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 394): lambda a, n: log.append(("394", frame[0])),
             sc.CRY: cried}
    for h, f in hooks.items():
        nds.hook("exec", h, f)
    nds.hold("a")
    for f in range(90):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if len(seen) == 3:
            break
    for h in hooks:
        nds.hook("exec", h, None)
    start = next((f for k, f in log if k == "394"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return seen[0], seen[2] if len(seen) == 3 else None, seen[1], None if None in (start, cry) else cry - start


def at(warps: bytes, w: int, x: int, z: int) -> bytes:
    out = bytearray(warps)
    out[w * WARP:w * WARP + 4] = x.to_bytes(2, "little") + z.to_bytes(2, "little")
    return bytes(out)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    before, after, events, gap = moved(nds, words(394, 1, 7, 9))
    print("event data:", events.hex(" "), "warps:", before.hex(" "))
    check("394 1 7 9", after == at(before, 1, 7, 9) and gap == 0, (after and after.hex(" "), gap))
    patch = words(40, 0x8004, 3) + words(40, 0x8005, 4) + words(40, 0x8006, 0) + words(394, 0x8006, 0x8004, 0x8005)
    before, after, _, gap = moved(nds, patch)
    check("through variables", after == at(before, 0, 3, 4) and gap == 0, (after and after.hex(" "), gap))
    before, after, _, gap = moved(nds, words(394, 1, 7, 9) + words(190, 412, 0, 5, 6, 1))
    check("lost on 190 to the same zone", after == before, (after and after.hex(" "), before.hex(" ")))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
