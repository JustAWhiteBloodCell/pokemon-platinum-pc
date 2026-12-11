"""Commands 375 and 305-308 (script-commands/300-399.md, Command 375 and Commands 305-308), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands
and a cry of 0x800C. 150 gives Turtwig (387) where a party is needed (script_gift.py). The error routine (0x02022974) is
hooked. Save section 5 is read at block 0 + 0x1160 (RAM 0x0227F310): byte 0 flags, byte 1 the app count, byte 3 + N
app N. Checked, each from a fresh load:
- 375 gives 0, 1 and 2 with 0, 1 and 2 Pokémon given, into a temporary or a saved variable, in its own frame;
- the house state has section 5 at 00 01 00 01 (app 0, count 1);
- 305 sets byte 0 bit 0 and lets the script go on 18 frames later than without it; 306 reads 0 before, 1 after;
- a second 305 holds the script past 240 frames;
- 307 0, 1, 3, 4 set bytes 3, 4, 6, 7 (app 0 already set), the count goes to 4, and byte 0 bit 1 is set by app 3;
  307 1 twice adds 1 once; 307 with a variable holding 4 adds app 4; 308 reads 1 for an added app and 0 for another;
- 307 24 adds app 24 with no error; 307 25 calls the error routine, the count still goes up, and the script goes on;
  308 25 reads 0.
About 15 s. usage: run.sh script_watch.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ERROR = 0x02022974
SECTION5 = 0x0227F310
GIFT = words(150, 387, 5, 0, 0x800D)


def ran(nds: Nds, patch: bytes, frames: int = 40) -> tuple[list, bytes]:
    """The cries and errors by frame, and section 5's first 28 bytes after the run."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 0x800C, 0) + words(2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.append((frame[0], nds.register("r0"))),
             ERROR: lambda a, n: got.append(("error", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got, nds.read(SECTION5, 28)


def section(*apps: int, flags: int = 0) -> bytes:
    b = bytearray(28)
    b[0], b[1] = flags, len(apps)
    for a in apps:
        b[3 + a] = 1
    return bytes(b)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    put = words(40, 0x800C, 0x1234)
    cases = [
        ("375, no party", words(375, 0x800C), [(1, 0)], section(0)),
        ("375, one", GIFT + words(375, 0x800C), [(4, 1)], section(0)),
        ("375, two", GIFT + GIFT + words(375, 0x800C), [(7, 2)], section(0)),
        ("375 into 0x4000", GIFT + GIFT + words(375, 0x4000) + words(41, 0x800C, 0x4000), [(7, 2)], section(0)),
        ("nothing", put, [(1, 0x1234)], section(0)),
        ("306 before 305", words(306, 0x800C), [(1, 0)], section(0)),
        ("305, 306", words(305) + words(306, 0x800C), [(19, 1)], section(0, flags=1)),
        ("307 0 1 3 4", words(307, 0) + words(307, 1) + words(307, 3) + words(307, 4) + words(308, 4, 0x800C),
         [(1, 1)], section(0, 1, 3, 4, flags=2)),
        ("307 1 twice", words(307, 1) + words(307, 1) + words(308, 1, 0x800C), [(1, 1)], section(0, 1)),
        ("307 variable 4", words(40, 0x8004, 4) + words(307, 0x8004) + words(308, 2, 0x800C), [(1, 0)],
         section(0, 4)),
        ("307 24", words(307, 24) + words(308, 24, 0x800C), [(1, 1)], section(0, 24)),
        ("307 25", words(307, 25) + put, [("error", 1), (1, 0x1234)], None),
        ("308 25", put + words(308, 25, 0x800C), [(1, 0)], section(0)),
    ]
    failed = 0
    for name, patch, want, bytes_ in cases:
        got, sec = ran(nds, patch)
        ok = got == want and (bytes_ is None or sec == bytes_)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got} {sec.hex()}", flush=True)
    got, _ = ran(nds, words(305) + words(305) + put, frames=240)
    failed += got != []
    print(f"{'ok  ' if got == [] else 'FAIL'} 305 twice: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
