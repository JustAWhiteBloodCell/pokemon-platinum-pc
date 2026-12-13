"""Commands 623, 219 and 755 (script-commands/600-699.md, Command 623; 200-299.md, Command 219; 700-799.md, Command
755), from the house state of script_commands.py, as script_party_dex.py runs a case: the script after the test-bed
script's 73 is rewritten to the case, then a cry and 2. As 73 starts, saved variables 0x4000-0x40FF are written
(0x4000 + i gets 0x100 + i, or the case's values). The routine that puts a string in a message buffer (PUT) is
watched and the string compared with the banks of pl_msg.narc. Checked, each from a fresh load:
- `623` sets variable 0x403E to 0 and changes no other of 0x4000-0x40FF;
- `219 1` puts the name of the species in variable 0x4030 in buffer 1, entry 0x4030's value of bank 412: for 304
  (0x130), 387 and 390;
- `755 1 V` puts entry V of bank 618 in buffer 1, for V 0, 1 and 5;
- each in its own frame.
The explainer named the routines. About 1 min. usage: run.sh script_small_a06.py ROM
"""
import pathlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import check_text as ct  # noqa: E402
import script_commands as sc  # noqa: E402
import script_party_dex as pd  # noqa: E402
import script_party_misc as pm  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SPAN = 0x100  # variables 0x4000-0x40FF
STARTER = 0x4030


def ran(nds: Nds, command: int, patch: bytes, values=None) -> dict:
    got = {}
    values = values or {}

    def at73(n: Nds) -> None:
        start = [values.get(0x4000 + i, 0x100 + i) for i in range(SPAN)]
        n.write(sc.BLOCK, struct.pack(f"<{SPAN}H", *start))
        got["before"] = start

    def put(a, n):
        s = nds.register("r2")
        k = nds.u16(s + 2)
        got.setdefault("put", (nds.register("r1"), list(struct.unpack(f"<{k}H", nds.read(s + 8, 2 * k)))))

    nds.hook("exec", pm.PUT, put)
    log = pd.ran(nds, patch + words(76, 25, 0, 2), command, at73=at73, frames=20)
    nds.hook("exec", pm.PUT, None)
    after = struct.unpack(f"<{SPAN}H", nds.read(sc.BLOCK, 2 * SPAN))
    got["changed"] = {0x4000 + i: after[i] for i in range(SPAN) if after[i] != got["before"][i]}
    start = next((e[1] for e in log if e[0] == command), None)
    cry = next((e[1] for e in log if e[0] == "cry"), None)
    got["frames"] = cry - start if None not in (cry, start) else None
    return got


def main() -> int:
    rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    narc = Narc(rom.file(ids["msgdata/pl_msg.narc"]))

    def entry(bank, n):
        e = ct.read_bank(narc.member(bank))[1][n]
        return e[:e.index(0xFFFF)] if 0xFFFF in e else e

    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    g = ran(nds, 623, words(623))
    check("623: the variables changed", (g["changed"], g["frames"]), ({0x403E: 0}, 0))
    for species in (0x130, 387, 390):
        g = ran(nds, 219, words(219) + bytes([1]), {STARTER: species})
        check(f"219 1, 0x4030 {species}", (g.get("put"), g["frames"]), ((1, entry(412, species)), 0))
    for v in (0, 1, 5):
        g = ran(nds, 755, words(755) + bytes([1]) + words(v))
        check(f"755 1 {v}: bank 618 entry {v}", (g.get("put"), g["frames"]), ((1, entry(618, v)), 0))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
