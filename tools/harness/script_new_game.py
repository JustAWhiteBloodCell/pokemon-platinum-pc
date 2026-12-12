"""Script 9600, a new game's flags and variables (new-game.md, Script 9600), from make_states' new game from
title-jit.dst without the JIT: the variables (block 0 + 0xDAC, 0x240 bytes) and flags (+ 0xFEC, 0x16C bytes) are read
as 0x020535CC starts (the call that runs 9600 to its end), as the task it then pushes (0x02053570) first runs, and at
first control, with the field generator's state at the first two. Writes .harness/work/newgame9600.{before,after,
control} (the variables then the flags) and newgame9600.seed (the generator before, u32), which tests/play_saves_test.cpp
compares with PT_NEWGAME set. Checked:
- before: flag 0x960 alone, no variable set;
- after, two frames on: 112 more flags (371-716, 1106, 1252), variables 0x4035 0x8200, 0x4040 9, 0x4070 1, 0x4093 1,
  0x403C the second of three field draws and 0x4041 the third % 98 + 2, the generator three draws on;
- at first control: the same flags, and one more variable, 0x40F9 1.
About 1 min. usage: run.sh script_new_game.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_states as ms  # noqa: E402
from nds import DEFAULT_RTC, RNG_LCG, ROOT, Nds  # noqa: E402

BLOCK0 = 0x0227E1B0
VARS, VAR_BYTES = 0xDAC, 0x240
FLAGS, FLAG_BYTES = 0xFEC, 0x16C
RUN_9600, AFTER = 0x020535CC, 0x02053570
FIRST_VAR = 0x4000
NEW_GAME_FLAG = 0x960
SET_VARS = {0x4035: 0x8200, 0x4040: 9, 0x4070: 1, 0x4093: 1}
SPAN, LEAST = 98, 2
LATER_VAR = 0x40F9
WORK = ROOT / ".harness" / "work"


def flags(b: bytes) -> set[int]:
    return {i * 8 + k for i, x in enumerate(b[VAR_BYTES:]) for k in range(8) if x >> k & 1}


def variables(b: bytes) -> dict[int, int]:
    return {FIRST_VAR + i // 2: v for i in range(0, VAR_BYTES, 2) if (v := struct.unpack_from("<H", b, i)[0])}


def main() -> int:
    n = Nds(sys.argv[1], jit=False, rtc=DEFAULT_RTC, battery=str(ROOT / ".harness/battery/newgame9600"))
    n.load(ms.STATES / "title-jit.dst")
    got, seeds = {}, {}

    def snap(name):
        if name not in got:
            got[name] = n.read(BLOCK0 + VARS, VAR_BYTES) + n.read(BLOCK0 + FLAGS, FLAG_BYTES)
            seeds[name] = n.u32(RNG_LCG)

    n.hook("exec", RUN_9600, lambda a, s: snap("before"))
    n.hook("exec", AFTER, lambda a, s: snap("after"))
    ms.newgame(ms.Driver(n))
    snap("control")
    n.close()
    WORK.mkdir(parents=True, exist_ok=True)
    for name, b in got.items():
        (WORK / f"newgame9600.{name}").write_bytes(b)
    (WORK / "newgame9600.seed").write_bytes(struct.pack("<I", seeds.get("before", 0)))
    failed = 0

    def check(name, ok, shown):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {shown}", flush=True)

    if not {"before", "after"} <= got.keys():
        check("the call ran", False, sorted(got))
        return 1
    before, after, control = (got[k] for k in ("before", "after", "control"))
    check("before: flag 0x960 alone", flags(before) == {NEW_GAME_FLAG} and not variables(before),
          (len(flags(before)), variables(before)))
    seed, draws = seeds["before"], []
    for _ in range(3):
        seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
        draws.append(seed >> 16)
    want = {**SET_VARS, 0x403C: draws[1], 0x4041: draws[2] % SPAN + LEAST}
    added = sorted(flags(after) - flags(before))
    check("after: 112 flags and six variables, three draws",
          len(added) == 112 and added[0] == 371 and added[-1] == 1252 and variables(after) == want
          and seeds["after"] == seed, (len(added), added[:3], added[-3:], {hex(k): hex(v) for k, v in variables(after).items()}))
    later = {k: v for k, v in variables(control).items() if variables(after).get(k) != v}
    check("first control: the same flags, and variable 0x40F9 1",
          flags(control) == flags(after) and later == {LATER_VAR: 1}, {hex(k): v for k, v in later.items()})
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
