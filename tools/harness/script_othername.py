"""Command 207, the other character's name (script-commands/200-299.md, Command 207), from the house state of
script_commands.py: as the test-bed script's 73 starts, the profile's gender byte (0x0227E230) is set and the test-bed script after 73
is rewritten to `207 2`, a cry and 2. The routine that puts a string in a message buffer (PUT; the explainer's
pointer) is watched: r1 is the buffer, r2 the string (a u16 length at +2, the codes from +8). The string is compared
with the entries of message bank 553 of pl_msg.narc. Checked, each from a fresh load:
- gender 0 (a boy): buffer 2 gets entry 1, in the script's frame;
- gender 1 (a girl): buffer 2 gets entry 0.
About 30 s. usage: run.sh script_othername.py ROM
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

PUT, GENDER, BANK = 0x0200B448, 0x0227E230, 553


def ran(nds: Nds, gender: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        nds.write(GENDER, bytes([gender]))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(207)[:2] + bytes([2]) + words(76, 25, 0, 2))

    def put(addr, size):
        s = nds.register("r2")
        n = nds.u16(s + 2)
        got["put"] = (frame[0], nds.register("r1"), list(struct.unpack(f"<{n}H", nds.read(s + 8, 2 * n))))

    hooks = {sc.handler(nds, 73): on73, PUT: put, sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(10):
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
    _, bank = ct.read_bank(Narc(rom.file(ids["msgdata/pl_msg.narc"])).member(BANK))
    entries = [m[:m.index(0xFFFF)] for m in bank]
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for gender, entry in ((0, 1), (1, 0)):
        g = ran(nds, gender)
        ok = "put" in g and g["put"][1:] == (2, entries[entry]) and g["put"][0] == g.get("cry")
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} gender {gender}: entry {entry}: {g}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
