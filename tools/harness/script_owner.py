"""Command 409, whether a party member's original trainer is the player (script-commands/400-499.md, Command 409),
from the house
state of script_commands.py (no Pokémon in the party): as the test-bed script's 73 starts, her script after 73 is
rewritten to `150 175 5 0 0x800C` (a Pokémon of the player's), 0x8005 set to slot 0, `409 0x8005 0x800C`, a cry of
0x800C and 2. As 409 runs, the player's trainer id (block 0 + 0x78, two u16) may be changed. Checked, each from a fresh
load:
- as found: the cry gives 0;
- with the id's low half changed: 1;
- with the high half changed: 0 (only the low halves are compared);
- the cry comes in 409's frame.
About 30 s. usage: run.sh script_owner.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TRAINER_ID = 0x0227E1B0 + 0x78


def ran(nds: Nds, change: int) -> dict:
    """With `change` XORed into the player's trainer id as 409 runs: the cry's value and the frames from 409."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        script = words(150, 175, 5, 0, 0x800C, 40, 0x8005, 0, 409, 0x8005, 0x800C, 76, 0x800C, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    def on409(addr, size):
        if "409" not in got:
            got["409"] = frame[0]
            nds.w32(TRAINER_ID, nds.u32(TRAINER_ID) ^ change)

    def oncry(addr, size):
        got.setdefault("cry", (frame[0], nds.register("r0")))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 409): on409, sc.CRY: oncry}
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
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for name, change, want in [("the player's", 0, 0), ("low half changed", 0x0001, 1), ("high half changed", 0x10000, 0)]:
        g = ran(nds, change)
        check(name, g.get("cry") == (g.get("409"), want), g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
