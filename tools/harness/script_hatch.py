"""Command 428, an egg hatched (script-commands/400-499.md, Command 428), from the house state of script_commands.py (no Pokémon
in the party): as the test-bed script's 73 starts, her script after 73 is rewritten to `151 387 11` (an egg), 428,
`40 0x4080 1` and 2. As 428 starts, the egg's friendship (section A + 0x0C, an egg's hatch counter) may be set to 0,
the section data encrypted again with the new checksum (as script_firstnotegg.py does). The 40's handler marks the
script going on (the scene plays the hatched Pokémon's cry, so a cry would not). Keys are pressed for 2 frames every
30 frames from frame 450. Checked, each from a fresh load:
- the counter left as 151 gives it: the game's check routine (0x02022974) is reached with r0 0 in 428's frame and the
  script does not go on in 600 frames: the game halts;
- the counter 0, no key: the script does not go on in 3,000 frames (a scene, then a question whether to nickname it);
  slot 0's egg bit (section B + 0x10, bit 30) is clear and its friendship 120, the species the same;
- the counter 0, B: the script goes on, slot 0 hatched as above;
- the counter 0, A: the script goes on later than with B (the naming screen opens and is left).
The explainer named the routines. About 2 min. usage: run.sh script_hatch.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

HATCH, SET_VARIABLE, SPECIES = 428, 40, 387
CHECK = 0x02022974
FRIENDSHIP, IV_WORD, EGG_BIT, HATCHED_FRIENDSHIP = 0x0C, 0x10, 30, 120
FRAMES, PRESS_FROM, PRESS_EVERY = 3000, 450, 30


def section(nds: Nds, name: str) -> tuple[int, bytearray, int]:
    at = bt.PARTY
    e = nds.read(at, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    raw = bytearray(struct.pack("<64H", *bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)))
    return at, raw, 32 * bt.ORDERS[(pid >> 13 & 31) % 24].index(name)


def slot0(nds: Nds) -> dict:
    _, raw, a = section(nds, "A")
    _, _, b = section(nds, "B")
    return {"species": struct.unpack_from("<H", raw, a)[0], "friendship": raw[a + FRIENDSHIP],
            "egg": struct.unpack_from("<I", raw, b + IV_WORD)[0] >> EGG_BIT & 1}


def ran(nds: Nds, ready: bool, key: str | None, frames: int = FRAMES) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(151, SPECIES, 11, HATCH, SET_VARIABLE, 0x4080, 1, 2))

    def on428(addr, size):
        got.setdefault("at", frame[0])
        if ready:
            at, raw, a = section(nds, "A")
            raw[a + FRIENDSHIP] = 0
            halves = list(struct.unpack("<64H", raw))
            check = sum(halves) & 0xFFFF
            nds.write(at + 6, struct.pack("<H", check))
            nds.write(at + 8, struct.pack("<64H", *bt.crypt(halves, check)))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, HATCH): on428,
             sc.handler(nds, SET_VARIABLE): lambda a, s: got.setdefault("next", frame[0]),
             CHECK: lambda a, s: got.setdefault("check", (frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        if key and f >= PRESS_FROM and (f - PRESS_FROM) % PRESS_EVERY == 0:
            nds.hold(key)
        if key and f >= PRESS_FROM + 2 and (f - PRESS_FROM - 2) % PRESS_EVERY == 0:
            nds.hold()
        nds.run(1)
        if "next" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["slot0"] = slot0(nds)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    hatched = {"species": SPECIES, "friendship": HATCHED_FRIENDSHIP, "egg": 0}

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    got = ran(nds, False, None, 600)
    check("no egg ready: the check reached with 0 in 428's frame, no going on",
          got.get("check") == (got.get("at"), 0) and "next" not in got and got["slot0"]["egg"] == 1, got)
    got = ran(nds, True, None)
    check(f"ready, no key: no going on in {FRAMES} frames, slot 0 hatched", "next" not in got
          and got["slot0"] == hatched, got)
    b = ran(nds, True, "b")
    check("ready, B: goes on, slot 0 hatched", "next" in b and b["slot0"] == hatched, b)
    a = ran(nds, True, "a")
    check("ready, A: goes on later than with B", "next" in a and a["next"] > b.get("next", FRAMES)
          and a["slot0"]["egg"] == 0, (a, b.get("next")))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
