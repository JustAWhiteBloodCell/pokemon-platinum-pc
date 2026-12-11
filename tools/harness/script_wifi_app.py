"""Command 758 (script-commands/700-799.md, Command 758), from the house state of script_commands.py, whose save has
no Nintendo
Wi-Fi Connection settings: as the test-bed script's 73 starts, the script after 73 is rewritten to `40 0x800C 7`,
`758 A B 0x800C` and a cry of 0x800C plus 1. Checked, each from a fresh load:
- A 0x8005, B 0x8004 (its use in file 211) and A 0, B 0 give 0;
- the cry comes a frame after 758 (it holds the script one frame and opens no app).
The explainer named the routine and its test of the save's Wi-Fi settings. About 1 min.
usage: run.sh script_wifi_app.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

COMMAND, SET_VARIABLE, ADD, CRY = 758, 40, 38, 76


def asked(nds: Nds, a: int, b: int):
    """758's answer and the frames from 758 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        patch = words(SET_VARIABLE, 0x800C, 7, COMMAND, a, b, 0x800C, ADD, 0x800C, 1, CRY, 0x800C, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, COMMAND): lambda x, n: got.setdefault("at", frame[0]),
             sc.CRY: lambda x, n: got.setdefault("cry", (frame[0], nds.register("r0") - 1))}
    for addr, f in hooks.items():
        nds.hook("exec", addr, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for addr in hooks:
        nds.hook("exec", addr, None)
    return (got["cry"][1], got["cry"][0] - got["at"]) if "cry" in got and "at" in got else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for a, b in ((0x8005, 0x8004), (0, 0)):
        got = asked(nds, a, b)
        ok = got == (0, 1)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 758 {a:#x} {b:#x}: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
