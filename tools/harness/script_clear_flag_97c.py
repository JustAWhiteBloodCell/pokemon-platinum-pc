"""Command 614, clearing event flag 0x97C (script-commands/600-699.md, Command 614), from the house state of script_commands.py:
as the test-bed script's 73 starts, flag 0x97C (and, to see that no other moves, its neighbours 0x97B and 0x97D) is
set in the saved block and the script after 73 is rewritten to `614` and a cry; the block's flag bytes are read as
73 starts and as the cry comes. Checked, from a fresh load: 0x97C is clear, no other flag byte changed, 0x97B and
0x97D are still set, and the cry comes in 73's frame: 614 goes on at once. The explainer named the routine. About
15 s. usage: run.sh script_clear_flag_97c.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FLAG, CLEAR, CRY = 0x97C, 614, 76
FLAGS, FLAG_BYTES = sc.BLOCK + 0x240, 0x200


def set_flag(b: bytearray, n: int) -> None:
    b[n // 8] |= 1 << n % 8


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            b = bytearray(nds.read(FLAGS, FLAG_BYTES))
            for n in (FLAG - 1, FLAG, FLAG + 1):
                set_flag(b, n)
            nds.write(FLAGS, bytes(b))
            got["at"], got["before"] = frame[0], bytes(b)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, struct.pack("<H", CLEAR) + words(CRY, 1, 0, 2))

    def on_cry(addr, size):
        if "cry" not in got:
            got["cry"], got["after"] = frame[0], nds.read(FLAGS, FLAG_BYTES)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: on_cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        if "cry" in got:
            break
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    if "cry" not in got:
        print("FAIL 614: no cry", flush=True)
        return 1
    want = bytearray(got["before"])
    want[FLAG // 8] &= ~(1 << FLAG % 8) & 0xFF
    ok = got["after"] == bytes(want) and got["cry"] == got["at"]
    print(f"{'ok  ' if ok else 'FAIL'} 614: flag {FLAG:#x} clear, its neighbours set, no other flag moved, in 73's"
          " frame" + ("" if ok else f": {got['cry']} {got['at']}"), flush=True)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
