"""Commands 121 and 630 (script-commands/100-199.md, Command 121; script-commands/600-699.md, Command 630), as
script_coins.py runs 680 and 681: from the house state of script_commands.py, as the test-bed script's 73 starts the
coins (block 0 + 0x88, section 1 + 0x24) are written and the script after 73 is rewritten to `40 0x8001 A`, the case's command, a cry of
0x800C and 2; the coins, the cry's species and block 0's first 0x100 bytes are read as the cry comes. Checked, each
from a fresh load:
- `121 0x8001` with 50 from 100 gives 150; from 49990, 50000; from 50000 and 50001 nothing changes; with 500 from 0,
  500;
- `630 0x800C 0x8001` with 50 gives 1 from 49950 and 0 from 49990, with 500 from 0 gives 1, and leaves the coins;
- no other byte of block 0's first 0x100 changes but the play time, and the cry is in the command's frame.
The explainer named the routines. About 1 min. usage: run.sh script_coins_add.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0, HEAD = 0x0227E1B0, 0x100
COINS_AT = 0x88  # save section 1 + 0x24; section 1 starts at block 0 + 0x64 (script_coins.py finds it by the table)
COINS = range(COINS_AT, COINS_AT + 2)
PLAY_TIME = range(0x8A, 0x8E)
ADD, CAN_ADD = 121, 630


def ran(nds: Nds, command: int, coins: int, amount: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}
    patch = words(ADD, 0x8001) if command == ADD else words(CAN_ADD, 0x800C, 0x8001)

    def on73(addr, size):
        nds.w16(BLOCK0 + COINS_AT, coins)
        got["before"] = nds.read(BLOCK0, HEAD)
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(40, 0x8001, amount) + words(40, 0x800C, 7) + patch + words(76, 0x800C, 0, 2))

    def cry(addr, size):
        if "cry" not in got:
            got.update(cry=frame[0], species=nds.register("r0") & 0xFFFF, coins=nds.u16(BLOCK0 + COINS_AT),
                       after=nds.read(BLOCK0, HEAD))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cry, sc.handler(nds, command): lambda a, n: got.setdefault("cmd", frame[0])}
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
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, g, coins, species):
        nonlocal failed
        if "cry" not in g:
            failed += 1
            print(f"FAIL {name}: no cry", flush=True)
            return
        changed = [hex(i) for i in range(HEAD)
                   if g["before"][i] != g["after"][i] and i not in COINS and i not in PLAY_TIME]
        ok = g["coins"] == coins and g["species"] == species and not changed and g["cry"] == g.get("cmd")
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: coins {g['coins']}, 0x800C {g['species']}, "
              f"frames {g.get('cmd')}/{g['cry']}, other bytes {changed}", flush=True)

    for start, amount, want in ((100, 50, 150), (49990, 50, 50000), (50000, 50, 50000), (50001, 50, 50001),
                                (0, 500, 500)):
        check(f"121 {amount} from {start}", ran(nds, ADD, start, amount), want, 7)
    for start, amount, want in ((49950, 50, 1), (49990, 50, 0), (0, 500, 1)):
        check(f"630 {amount} from {start}", ran(nds, CAN_ADD, start, amount), start, want)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
