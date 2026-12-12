"""Command 507, a message from a bank named by its operand (script-commands/500-599.md, Command 507), from the house
state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to set 0x8004 and
0x8005, then `507 0x8004 0x8005` and a cry. The message printer (0x021DD444, as 44's) and the bank loader (0x0200B144)
are hooked. Checked, each from a fresh load:
- with 0x8004 = 621 and 0x8005 = 3, and with the two written as numbers: the loader takes archive 26, bank 621,
  and the printer entry 3; the script goes on 25 frames later, when the text is out, with no key (as 44);
- an entry of 300 (past a byte) reaches the printer as 300.
About 1 min. usage: run.sh script_bank_message.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SHOW = 507
LOADER = 0x0200B144
BANK, ENTRY = 621, 3
ARCHIVE = 26  # the message archive (0x1A)
PRINTED = 25  # frames entry 3 takes to print, with A held from frame 30


def ran(nds: Nds, patch: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"banks": [], "entries": []}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, SHOW): lambda a, n: got.setdefault("start", frame[0]),
             LOADER: lambda a, n: got["banks"].append((nds.register("r1"), nds.register("r2"))),
             sc.TEXT: lambda a, n: got["entries"].append(nds.register("r2")),
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(200):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f == 30:
            nds.hold("a")
        nds.run(1)
        if "cry" in got:
            break
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    by_vars = words(40, 0x8004, BANK, 40, 0x8005, ENTRY, SHOW, 0x8004, 0x8005)
    for name, patch in (("variables", by_vars), ("numbers", words(SHOW, BANK, ENTRY))):
        g = ran(nds, patch)
        check(f"507 by {name}", (ARCHIVE, BANK) in g["banks"] and g["entries"][:1] == [ENTRY] and
              g.get("cry", 0) - g.get("start", 99) == PRINTED, g)
    g = ran(nds, words(SHOW, BANK, 300))
    check("507 entry 300", (ARCHIVE, BANK) in g["banks"] and g["entries"][:1] == [300], g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
