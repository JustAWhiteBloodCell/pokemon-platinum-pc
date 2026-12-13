"""Commands 380, 691, 837 and 537, Solaceon Town's (script-commands/300-399.md, Command 380; 600-699.md, Command 691;
800-899.md, Command 837; 500-599.md, Command 537), from the house state of script_commands.py: as the test-bed
script's 73 starts, the script after 73 is rewritten to `40 0x8001 v`, the case's command, a cry and 2. The routine
that puts a string in a message buffer (PUT, as in script_thirdstarter.py) is watched and the string compared with the
entries of message banks of pl_msg.narc. Checked, each from a fresh load:
- `380 1 0x8001` puts entry v of bank 202 in buffer 1, for v 0 and 3;
- `691 1 0x8001` puts entry v − 1 of bank 12, and `837 1 0x8001` entry v − 1 of bank 13, for v 1 and 5;
- `537 0x8001` sets variable 0x403B to v (5 and 0x1234), and no other variable of 0x4000-0x40FF;
- each in the command's frame, the cry in the same frame.
The explainer named the routines and the banks. About 1 min. usage: run.sh script_solaceon_buffers.py ROM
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
VARIABLES = 0x0227E1B0 + 0xDAC
SAVED_SPAN = 0x100  # variables 0x4000-0x40FF
TARGET = 0x403B


def ran(nds: Nds, command: int, patch: bytes, value: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        got["before"] = nds.read(VARIABLES, 2 * SAVED_SPAN)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x8001, value) + patch + words(76, 25, 0, 2))

    def put(addr, size):
        s = nds.register("r2")
        n = nds.u16(s + 2)
        got.setdefault("put", (frame[0], nds.register("r1"), list(struct.unpack(f"<{n}H", nds.read(s + 8, 2 * n)))))

    def cry(addr, size):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["after"] = nds.read(VARIABLES, 2 * SAVED_SPAN)

    hooks = {sc.handler(nds, 73): on73, PUT: put, sc.CRY: cry,
             sc.handler(nds, command): lambda a, n: got.setdefault("cmd", frame[0])}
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
    narc = Narc(rom.file(ids["msgdata/pl_msg.narc"]))
    banks = {b: ct.read_bank(narc.member(b))[1] for b in (202, 12, 13)}

    def entry(bank, n):
        e = banks[bank][n]
        return e[:e.index(0xFFFF)] if 0xFFFF in e else e

    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, shown):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {shown}", flush=True)

    for command, bank, values, back in ((380, 202, (0, 3), 0), (691, 12, (1, 5), 1), (837, 13, (1, 5), 1)):
        for v in values:
            g = ran(nds, command, words(command) + bytes([1]) + words(0x8001), v)
            want = entry(bank, v - back)
            ok = "put" in g and g["put"][1:] == (1, want) and g["put"][0] == g.get("cmd") == g.get("cry")
            check(f"{command} 1 {v}: bank {bank} entry {v - back}", ok,
                  (g.get("cmd"), g.get("cry"), g.get("put") and g["put"][:2], len(want)))
    for v in (5, 0x1234):
        g = ran(nds, 537, words(537, 0x8001), v)
        if "cry" not in g:
            check(f"537 {v}", False, "no cry")
            continue
        changed = [0x4000 + i // 2 for i in range(0, 2 * SAVED_SPAN, 2) if g["before"][i:i + 2] != g["after"][i:i + 2]]
        got = struct.unpack_from("<H", g["after"], 2 * (TARGET - 0x4000))[0]
        check(f"537 {v}", got == v and changed == [TARGET] and g["cry"] == g.get("cmd"),
              (hex(got), [hex(c) for c in changed], g.get("cmd"), g["cry"]))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
