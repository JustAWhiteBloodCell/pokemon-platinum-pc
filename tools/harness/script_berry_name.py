"""Command 379, a berry's name into a message buffer (script-commands/300-399.md, Command 379), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `40 0x8001 count`,
`379 slot item 0x8001`, a cry and 2. The routine that puts a string in a message buffer (PUT, as in
script_solaceon_buffers.py) is watched and the string compared with the entries of bank 424 of pl_msg.narc. Checked,
each from a fresh load: entry item - 149 goes into buffer `slot`, the same string for counts 0, 1, 2 and 5, for items
149, 150 and 212; and 379 and the cry run in one frame. The explainer named the routines and the bank.
About 1 min. usage: run.sh script_berry_name.py ROM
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

PUTS = (0x0200B448, 0x0200B48C)
BERRY_NAMES, FIRST_BERRY, BERRY_NAME = 424, 149, 379


def ran(nds: Nds, slot: int, item: int, count: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        patch = words(40, 0x8001, count) + words(BERRY_NAME) + bytes([slot]) + words(item, 0x8001)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def put(addr, size):
        s = nds.register("r2")
        n = nds.u16(s + 2)
        got.setdefault("put", (frame[0], nds.register("r1"), list(struct.unpack(f"<{n}H", nds.read(s + 8, 2 * n)))))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", frame[0]),
             sc.handler(nds, BERRY_NAME): lambda a, n: got.setdefault("cmd", frame[0])}
    for p in PUTS:
        hooks[p] = put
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
    names = ct.read_bank(Narc(rom.file(ids["msgdata/pl_msg.narc"])).member(BERRY_NAMES))[1]

    def entry(n):
        e = names[n]
        return e[:e.index(0xFFFF)] if 0xFFFF in e else e

    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, shown):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {shown}", flush=True)

    for slot, item, count in ((0, 149, 1), (0, 149, 2), (0, 149, 0), (2, 150, 5), (1, 212, 1)):
        g = ran(nds, slot, item, count)
        want = entry(item - FIRST_BERRY)
        ok = "put" in g and g["put"][1:] == (slot, want) and g["put"][0] == g.get("cmd") == g.get("cry")
        check(f"379 {slot} {item} count {count}: bank {BERRY_NAMES} entry {item - FIRST_BERRY}", ok,
              (g.get("cmd"), g.get("cry"), g.get("put") and g["put"][:2], len(want)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
