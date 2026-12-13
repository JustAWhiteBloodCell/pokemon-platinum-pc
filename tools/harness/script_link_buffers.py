"""Commands 212, 218, 309 and 310 (script-commands/200-299.md, Commands 212 and 218; 300-399.md, Commands 309 and
310), from the house state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten
to `40 0x8001 v`, the case's command, a cry and 2. The routine that puts a string in a message buffer (PUT, as in
script_thirdstarter.py) is watched and the string compared with the entries of message banks of pl_msg.narc. Checked,
each from a fresh load:
- `212 1 0x8001` puts entry v of bank 647 in buffer 1, for v 1 and 467;
- `218 1 0x8001 U B` puts entry v of bank 412 in buffer 1, for v 387, with U and B 0 and with 0x1234 and 7, which it
  reads and passes over;
- `309 N` and `310`, with no link, go on: 310 in its own frame, 309 three frames later for N 0, 3 and 200;
- the strings in the command's frame.
The explainer named the routines and the banks. About 1 min. usage: run.sh script_link_buffers.py ROM
"""
import pathlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import check_text as ct  # noqa: E402
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PUT = 0x0200B448


def ran(nds: Nds, command: int, patch: bytes, value: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x8001, value) + patch + words(76, 25, 0, 2))

    def put(addr, size):
        s = nds.register("r2")
        n = nds.u16(s + 2)
        got.setdefault("put", (frame[0], nds.register("r1"), list(struct.unpack(f"<{n}H", nds.read(s + 8, 2 * n)))))

    def cry(addr, size):
        got.setdefault("cry", frame[0])

    hooks = {sc.handler(nds, 73): on73, PUT: put, sc.CRY: cry,
             sc.handler(nds, command): lambda a, n: got.setdefault("cmd", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(12):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    narc = Narc(rom.file(ids["msgdata/pl_msg.narc"]))
    banks = {b: ct.read_bank(narc.member(b))[1] for b in (647, 412)}

    def entry(bank, n):
        e = banks[bank][n]
        return e[:e.index(0xFFFF)] if 0xFFFF in e else e

    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, shown):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {shown}", flush=True)

    cases = [(212, 647, 1, words(212) + bytes([1]) + words(0x8001)),
             (212, 647, 467, words(212) + bytes([1]) + words(0x8001)),
             (218, 412, 387, words(218) + bytes([1]) + words(0x8001, 0) + bytes([0])),
             (218, 412, 387, words(218) + bytes([1]) + words(0x8001, 0x1234) + bytes([7]))]
    for command, bank, v, patch in cases:
        g = ran(nds, command, patch, v)
        want = entry(bank, v)
        ok = "put" in g and g["put"][1:] == (1, want) and g["put"][0] == g.get("cmd") == g.get("cry")
        check(f"{command} 1 {v}: bank {bank} entry {v} ({patch.hex()})", ok,
              (g.get("cmd"), g.get("cry"), g.get("put") and g["put"][:2], len(want)))
    for command, patch, frames in ((309, words(309, 0), 3), (309, words(309, 3), 3), (309, words(309, 200), 3),
                                   (310, words(310), 0)):
        g = ran(nds, command, patch, 0)
        shown = (g.get("cmd"), g.get("cry"))
        check(f"{command} {patch[2:].hex()}: the cry {frames} frame(s) after", None not in shown and shown[1] - shown[0] == frames, shown)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
