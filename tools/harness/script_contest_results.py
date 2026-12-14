"""The contest's reads after the stage (script-commands/200-299.md, The Contest Hall), from the house state of
script_commands.py: the test-bed script's 73 rewritten to `250 R C 0 0`, `272` (whose helper, 0x02094828, gets the
contest's work, where the places are then written as the stage would: byte 0 of the 12-byte record at +0x130 + 12k,
0 for first), then `263`, `264`, `271`, `269` and `277` into variables, then a cry. Checked:
- 263 gives the player's place (record 0's), 264 the winner's entrant number 3 - k;
- 271 gives 0xFFFF when the player did not win, else a prize by rank and category (the 20 printed);
- 269 gives 0 (the test-bed party holds no contest ribbon); 277's answer for each case is printed.
usage: run.sh script_contest_results.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SETTINGS_HELPER = 0x02094828
PLACES, RECORD = 0x130, 12
OUT = 0x40E0  # 263, 264, 271, 269, 277
NO_PRIZE = 0xFFFF


def ran(nds: Nds, rank: int, category: int, places: list[int]) -> list[int] | None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = words(250, rank, category, 0, 0, 272, OUT + 8, OUT + 9, OUT + 10, OUT + 11)
    patch += words(263, OUT, 264, OUT + 1, 271, OUT + 2, 269, OUT + 3, 277, OUT + 4, 76, 0x8004, 0, 2)
    log = {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def on_settings(addr, size):
        work = nds.register("r0")
        for k, place in enumerate(places):
            nds.write(work + PLACES + RECORD * k, bytes([place]))

    hooks = {sc.handler(nds, 73): on73, SETTINGS_HELPER: on_settings, sc.CRY: lambda a, n: log.setdefault("cry", 1)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(200):
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in log:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return [nds.u16(sc.variable(OUT + i)) for i in range(5)] if "cry" in log else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {what}", flush=True)

    for places in ([0, 1, 2, 3], [1, 0, 2, 3], [3, 2, 1, 0], [2, 3, 0, 1]):
        got = ran(nds, 0, 0, places)
        winner = 3 - places.index(0)
        check(got is not None and got[0] == places[0] and got[1] == winner and got[3] == 0
              and (got[2] == NO_PRIZE) == (places[0] != 0),
              f"places by record {places}: 263 {got and got[0]}, 264 {got and got[1]}, 271 {got and hex(got[2])}, "
              f"269 {got and got[3]}, 277 {got and got[4]}")
    prizes = {}
    for rank in range(4):
        for category in range(5):
            got = ran(nds, rank, category, [0, 1, 2, 3])
            prizes[(rank, category)] = got and got[2]
    print("prizes by (rank, category):", {k: hex(v) if v is not None else None for k, v in prizes.items()}, flush=True)
    check(all(v is not None and v != NO_PRIZE for v in prizes.values()), "a prize for every rank and category")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
