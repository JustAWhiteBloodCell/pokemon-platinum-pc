"""Command 477 cases 30, 31 and 32, the Battle Tower's team pick (script-commands/400-499.md, Command 477), from the
house state of script_commands.py: the test-bed script gives four Pokémon by 150 (387 holding item 17, 390 holding
17, 387 and 393 holding none), makes the work block in mode 0 (475 0 0: a team of 3), then runs `477 30 0 0x8004`,
`477 31 0 0x4050` and `477 32 0 0x4052`. The party screen 30 opens is left with B (the game's "cancelled"), and in
the picked cases the screen's block is set as 31 starts: + 0x22 = 6 (confirmed) and + 0x2C the picks, 1-based.
Predicted (the explainer's reading, tower-work-cases.txt): 31 gives 0 when cancelled and leaves W + 0x2A; else it
gives 1 and W + 0x2A gets the picks' party slots, + 0x2E their species, + 0x36 their items; 32 gives 1 when two
picks share a species (W's 0s too, after a cancel), else 2 when two hold the same non-zero item,
else 0. The script waits on 30 until the screen closes. About 2 min. usage: run.sh script_tower_team.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_tower_work as tw  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TAKE_TEAM, PICK_TEAM = 0x0204A378, 30
PARTY = ((387, 17), (390, 17), (387, 0), (393, 0))
CONFIRMED, PARTY_MODE = 6, 0x11
TAKE_OUT, CHECK_OUT = 0x4050, 0x4052


def block_of(nds: Nds) -> int | None:
    """The screen's 0x40-byte block, from 31's second argument: the slot holding it, or the block itself."""
    r1 = nds.register("r1")
    for at in (nds.u32(r1), r1):
        if 0x02000000 <= at < 0x02400000 and nds.u8(at + 0x20) == PARTY_MODE:
            return at
    return None


def ran(nds: Nds, picks: list[int] | None) -> dict:
    got = {}
    gifts = b"".join(words(150, s, 5, item, 0x800C) for s, item in PARTY)
    patch = gifts + words(tw.MAKE, 0, 0, tw.TOWER, PICK_TEAM, 0, 0x8004, tw.TOWER, 31, 0, TAKE_OUT,
                          tw.TOWER, 32, 0, CHECK_OUT)

    def on73(addr, size):
        if "fs" in got:
            return
        got["fs"] = nds.u32(nds.register("r0") + tw.FIELD_SYSTEM)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(2))

    def on31(addr, size):
        if "block" in got:
            return
        block = block_of(nds)
        got["block"] = block
        if block is not None:
            got["state"] = nds.u8(block + 0x22)
            if picks is not None:
                nds.write(block + 0x22, bytes([CONFIRMED, 0]))
                nds.write(block + 0x2C, bytes(p + 1 for p in picks) + bytes(6 - len(picks)))

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    at = sc.handler(nds, 73)
    nds.hook("exec", at, on73)
    nds.hook("exec", TAKE_TEAM, on31)
    nds.write(sc.variable(TAKE_OUT), b"\x77\x00")
    nds.hold("a")
    for f in range(900):
        if f == 4:
            nds.hold()
        if 300 <= f < 306:
            nds.hold("b")
        elif f == 306:
            nds.hold()
        nds.run(1)
    nds.hook("exec", at, None)
    nds.hook("exec", TAKE_TEAM, None)
    w = nds.u32(got["fs"] + tw.WORK)
    return {"block": got.get("block"), "state": got.get("state"),
            "take": nds.u16(sc.variable(TAKE_OUT)), "check": nds.u16(sc.variable(CHECK_OUT)),
            "slots": list(nds.read(w + 0x2A, 4)) if w else None,
            "species": list(struct.unpack("<4H", nds.read(w + 0x2E, 8))) if w else None,
            "items": list(struct.unpack("<4H", nds.read(w + 0x36, 8))) if w else None}


def predicted_check(picks: list[int]) -> int:
    species = [PARTY[p][0] for p in picks]
    items = [PARTY[p][1] for p in picks if PARTY[p][1]]
    if len(set(species)) < len(species):
        return 1
    return 2 if len(set(items)) < len(items) else 0


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" (predicted {want})"), flush=True)

    for picks in (None, [1, 0, 3], [0, 2, 3], [3, 1, 2]):
        got = ran(nds, picks)
        name = f"picks {picks}"
        check(f"{name}: 31 ran on the screen's block", got["block"] is not None, True)
        if picks is None:
            check(f"{name}: B leaves the screen cancelled (+ 0x22)", got["state"], 7)
            check(f"{name}: 31's R", got["take"], 0)
            check(f"{name}: W + 0x2A kept", got["slots"], [0xFF] * 4)
            check(f"{name}: 32's R on W's empty species (all 0)", got["check"], 1)
            continue
        check(f"{name}: 31's R", got["take"], 1)
        check(f"{name}: W + 0x2A", got["slots"], picks + [0xFF])
        check(f"{name}: W + 0x2E", got["species"], [PARTY[p][0] for p in picks] + [0])
        check(f"{name}: W + 0x36", got["items"], [PARTY[p][1] for p in picks] + [0])
        check(f"{name}: 32's R", got["check"], predicted_check(picks))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
