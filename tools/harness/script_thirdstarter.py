"""Command 834, the third starter's name (script-commands/800-899.md, Command 834), from the house state of
script_commands.py:
as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `40 0x4030 v`, `834 2`, a cry and 2. The routine that
puts a string in a message buffer (PUT, as in script_othername.py) is watched, and the string compared with the
entries of message bank 413 of pl_msg.narc, the species' names in a colour (entry n is species n). Checked, each from a fresh
load: with 0x4030 at 387, buffer 2 gets entry 393; at 390, entry 387; at 393 and at 5, entry 390; each in the script's
frame.
About 30 s. usage: run.sh script_thirdstarter.py ROM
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

PUT, BANK = 0x0200B448, 413


def ran(nds: Nds, picked: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x4030, picked, 834) + bytes([2]) + words(76, 25, 0, 2))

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
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for picked, rival in ((387, 393), (390, 387), (393, 390), (5, 390)):
        g = ran(nds, picked)
        entry = bank[rival][:bank[rival].index(0xFFFF)]
        ok = "put" in g and g["put"][1:] == (2, entry) and g["put"][0] == g.get("cry")
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 0x4030 {picked}: entry {rival}: {g}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
