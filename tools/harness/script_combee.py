"""Command 612, whether the party holds a male and a female Combee (script-commands/600-699.md, Command 612), from the
house state of script_commands.py: as the test-bed script's 73 starts, the field generator is pinned to s, and the
script after 73 rewritten to gifts (150) of n Combee (415) or a Turtwig, `612 0x8000` and a cry of 0x8000. At the
cry each member's species and gender (section B + 0x18, bits 1-2) are decoded. Checked: 0x8000 is 2 when the party
holds a male and a female Combee, 1 when one of them, 0 with none (Turtwig only), for seeds that give each case.
usage: run.sh script_combee.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

GIVE, COMBEE, TURTWIG = 150, 415, 387
GENDER_HALF = 12  # section B's halfword + 0x18: bit 1 female, bit 2 genderless


def member(nds: Nds, slot: int) -> tuple:
    e = nds.read(bt.PARTY + bt.ENTRY * slot, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    s = bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)
    order = bt.ORDERS[(pid >> 13 & 31) % 24]
    a, b = 16 * order.index("A"), 16 * order.index("B")
    return s[a], s[b + GENDER_HALF] >> 1 & 3


def ran(nds: Nds, seed: int, gifts: list[int]) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        nds.pin_rng(seed)
        patch = b"".join(words(GIVE, s, 5, 0, 0x800C) for s in gifts) + words(612, 0x8000, 76, 0x8000, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"] = nds.register("r0")
            got["party"] = [member(nds, n) for n in range(len(gifts))]

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry}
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
    return got.get("cry"), got.get("party", [])


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    seen, failed = set(), False
    runs = [(0, [TURTWIG])] + [(seed, [COMBEE] * 4) for seed in range(1, 9)]
    for seed, gifts in runs:
        value, party = ran(nds, seed, gifts)
        genders = {g for s, g in party if s == COMBEE}
        want = (0 in genders) + (1 in genders)
        ok = value == want
        failed |= not ok
        seen.add(value)
        print(f"{'ok' if ok else 'FAILED'}: s {seed}, gifts {gifts}: genders {[g for _, g in party]}, 612 gave {value}",
              flush=True)
    if not {0, 1, 2} <= seen:
        print(f"FAILED: the runs gave only {sorted(seen)}")
        failed = True
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
