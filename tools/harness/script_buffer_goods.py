"""Command 830, an Underground goods name into a buffer (script-commands/800-899.md, Command 830), as
script_buffer_floor.py runs 839, from the house state of script_commands.py: as the test-bed script's 73 starts, the
script after 73 is rewritten to the command and a cry, and the routine that fills a buffer (0x0200BCB8) is hooked.
Checked, each from a fresh load:
- `830 0 5` and `830 2 0x8004` with 0x8004 at 9 call it with buffer 0 and 2 in r1, goods 5 and 9 in r2 (the slot a
  raw byte, the goods a value), the message loader takes bank 627, and the cry comes in 830's frame.
About 1 min. usage: run.sh script_buffer_goods.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BUFFER_GOODS = 830
GOODS_NAME = 0x0200BCB8
LOADER, GOODS_BANK = 0x0200B144, 627  # the message archive's bank loader (as script_bank_message.py)


def ran(nds: Nds, patch: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"calls": []}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x8004, 9) + patch + words(76, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, BUFFER_GOODS): lambda a, n: got.setdefault("start", frame[0]),
             GOODS_NAME: lambda a, n: got["calls"].append((nds.register("r1"), nds.register("r2"))),
             LOADER: lambda a, n: got.setdefault("banks", []).append(nds.register("r2")),
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(20):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for patch, want in ((words(BUFFER_GOODS) + bytes([0]) + words(5), (0, 5)),
                        (words(BUFFER_GOODS) + bytes([2]) + words(0x8004), (2, 9))):
        g = ran(nds, patch)
        ok = want in g["calls"] and GOODS_BANK in g.get("banks", []) and g.get("cry") == g.get("start")
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 830 {want}: {g}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
