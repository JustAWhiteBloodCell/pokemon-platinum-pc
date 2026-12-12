"""Command 579, one phrase word to choose (script-commands/500-599.md, Command 579), from the house state of
script_commands.py: as the test-bed script's 73 starts, saved variables 0x4100 and 0x4101 are set to 7 and 5 and the
script after 73 is rewritten to `579 0 0x4100 0x4101` and a cry. The phrase app's start (0x0203D80C) is hooked.
Checked, from a fresh load:
- in 579's frame the app's start is called with A's address and 0 for a second word (one word, not 580's two);
- 0x4101 (A) is 0xFFFF at once and 0x4100 (R) keeps its 7 while the app is open;
- no cry within 120 frames: the script waits for the app.
About 1 min. usage: run.sh script_phrase_word.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PICK = 579
APP = 0x0203D80C
R, A = 0x4100, 0x4101


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        nds.write(sc.variable(R), (7).to_bytes(2, "little") + (5).to_bytes(2, "little"))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(PICK, 0, R, A) + words(76, 1, 0, 2))

    def onapp(addr, size):
        got.setdefault("app", (frame[0], nds.register("r2") == sc.variable(A), nds.register("r3")))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, PICK): lambda a, n: got.setdefault("start", frame[0]),
             APP: onapp, sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(120):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if f == 60:
            got["vars"] = (nds.u16(sc.variable(R)), nds.u16(sc.variable(A)))
    for a in hooks:
        nds.hook("exec", a, None)
    ok = (got.get("app") == (got.get("start"), True, 0) and got.get("vars") == (7, 0xFFFF) and "cry" not in got)
    print(f"{'ok  ' if ok else 'FAIL'} 579: {got}", flush=True)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
