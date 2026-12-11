"""Commands 346 and 345, the running shoes (script-commands/300-399.md, Commands 345 and 346), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's commands, `345 0x8004`,
`38 0x8004 16`, a cry of 0x8004 and the end; after the script the player holds B and left, and the frame at which
the player is two tiles left is counted (a walk takes 16 frames a tile, a run 8). Save
section 6 lies as in script_slots.py. Checked, each from a fresh load:
- as found the u16 at section 6 + 0x8E is 0, 345 gives 0 (cry 16), and with B held the player is two tiles
  on 37 frames later: a walk;
- `346`: the u16 is 1 by the cry, 345 gives 1 (cry 17), the cry comes in 346's frame, and the player is two tiles on
  21 frames later: a run;
- with the u16 set to 1 first and no 346: 345 gives 1 and the player runs;
- `346` with the u16 at 0x0100 first: it becomes 1 (a u16 write).
About 1 min. usage: run.sh script_shoes.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SHOES = 0x8E
PLAYER = 0x022A1A18


def ran(nds: Nds, patch: bytes, before: int | None = None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"log": []}

    def section(n):
        return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)

    def on73(addr, size):
        if before is not None:
            nds.w16(section(6) + SHOES, before)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(345, 0x8004, 38, 0x8004, 16, 76, 0x8004, 0, 2))

    def oncry(addr, size):
        got["log"].append(("cry", frame[0], nds.register("r0")))
        got["shoes"] = nds.u16(section(6) + SHOES)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry,
             sc.handler(nds, 346): lambda a, n: got["log"].append(("346", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    x = nds.u32(PLAYER + 0x58)
    nds.hold("b", "left")
    trail = []
    for _ in range(64):
        nds.run(1)
        trail.append(x - nds.u32(PLAYER + 0x58))
    nds.hold()
    got["two"] = trail.index(2) if 2 in trail else None
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def cry(g):
        return next((e[2] for e in g["log"] if e[0] == "cry"), None)

    g = ran(nds, b"")
    check("as found: 0, a walk", (g.get("shoes"), cry(g), g["two"]) == (0, 16, 37), g)
    g = ran(nds, words(346))
    same = [e[1] for e in g["log"]]
    check("346: 1, a run, same frame", (g.get("shoes"), cry(g), g["two"]) == (1, 17, 21) and len(set(same)) == 1, g)
    g = ran(nds, b"", before=1)
    check("set by hand: 345 gives 1, a run", (g.get("shoes"), cry(g), g["two"]) == (1, 17, 21), g)
    g = ran(nds, words(346), before=0x0100)
    check("346 writes a u16", g.get("shoes") == 1, g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
