#!/usr/bin/env python3
"""A party Giratina's stats and ability before and after command 808 (script-commands/800-899.md, Command 808; O130), from the
house state of script_commands.py as script_form.py runs it: the script after 73 is rewritten to a gift (150) of a
level-5 Giratina (487), holding item ORB or none, then `808 V` for each V given, a cry and an end. At the cry, and as
the first 808 starts, party entry 0 is decoded: its personality, IVs (section B's word + 0x10), ability (section A's
byte + 0x0D), form (section B's byte + 0x18, bits 3-7), and the battle stats after the encrypted sections (+ 0x88,
encrypted from the personality: HP + 0x8E, maximum HP + 0x90, then attack, defence, speed, special attack and special
defence). Prints each case's before and after. The explainer named the routines; play_test checks the engine's
recalculation against these numbers. About 30 s. usage: run.sh save_form_stats.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GIRATINA, ORB = 487, 112
GIVE, FORM, CRY = 150, 808, 76
BOXED, STATS = 0x88, 0x8E  # the battle part's start, and HP's place in the entry
IVS_WORD, FORM_HALF, ABILITY_HALF = 8, 12, 6  # halfword indices: section B's IV word, its form byte, section A's ability


def member(nds: Nds) -> dict:
    e = nds.read(bt.PARTY, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    s = bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)
    order = bt.ORDERS[(pid >> 13 & 31) % 24]
    a, b = 16 * order.index("A"), 16 * order.index("B")
    battle = bt.crypt(list(struct.unpack_from(f"<{(bt.ENTRY - BOXED) // 2}H", e, BOXED)), pid)
    first = (STATS - BOXED) // 2
    return {"pid": hex(pid), "ivs": hex(s[b + IVS_WORD] | s[b + IVS_WORD + 1] << 16), "ability": s[a + ABILITY_HALF] >> 8,
            "form": (s[b + FORM_HALF] & 0xFF) >> 3, "level": battle[2] & 0xFF, "stats": battle[first:first + 7]}


def ran(nds: Nds, item: int, values: list[int]) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {}

    def on73(addr, size):
        forms = b"".join(words(FORM, v) for v in values)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(GIVE, GIRATINA, 5, item, 0x800C) + forms + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("after", member(nds)),
             sc.handler(nds, FORM): lambda a, n: got.setdefault("before", member(nds))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(20):
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    for item, values in ((0, [1]), (ORB, [0]), (0, [1, 0])):
        got = ran(nds, item, values)
        print(f"item {item}, 808 {values}: before {got.get('before')}; after {got.get('after')}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
