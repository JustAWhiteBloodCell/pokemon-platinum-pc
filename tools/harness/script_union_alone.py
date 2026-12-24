#!/usr/bin/env python3
"""Commands 312, 314 and 315 with no link, in the Union Room (script-commands/300-399.md, Commands 312 to 322), from
the house state of script_commands.py: the test-bed script after 73 is rewritten to 190 into zone 466 by its door,
and when the room's entry script reaches its first command, 322, the commands are written after it, then 40 setting
0x40E2 to 1 and 2. Checked, for 312 alone and for 314 312 315 as the desk uses them:
a. 322 runs and the script goes on to its end: none of the four stops it;
b. 312 writes 166 into 0x40E1, the line that nobody is there.
About 1 min. usage: run.sh script_union_alone.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

ALONE_LINE = 166  # what 312 writes with nobody there
UNION_ROOM, BY_THE_DOOR, FACING_UP = 466, (8, 13), 0
OUT, REACHED = 0x40E1, 0x40E2  # saved variables a map load does not clear
SET = 40
AFTER_WARP = 900  # frames for the map load after 190 and the rest of the script
CASES = (("312", (312, OUT)), ("314 312 315", (314, 312, OUT, 315)))
ENTRY_COMMAND = 322  # the first command of the room's entry script (file 1118 entry 0)


def main() -> int:
    n = Nds(sys.argv[1], jit=False)
    failed = 0
    for name, commands in CASES:
        n.load(str(sc.HOUSE))
        seen = []

        def on322(addr, size, commands=commands):
            if not seen:
                seen.append(1)
                n.write(n.u32(n.register("r0") + 8), sc.words(*commands, SET, REACHED, 1, 2))

        n.hook("exec", sc.handler(n, ENTRY_COMMAND), on322)
        patch = sc.words(190, UNION_ROOM, 0, *BY_THE_DOOR, FACING_UP, 2)
        sc.patched(n, patch, before=lambda nds: [nds.write(sc.variable(v), bytes(2)) for v in (OUT, REACHED)])
        n.run(AFTER_WARP)
        n.hook("exec", sc.handler(n, ENTRY_COMMAND), None)
        out, reached = n.u16(sc.variable(OUT)), n.u16(sc.variable(REACHED))
        zone = n.u32(0x0227E1B0 + 0x1280)
        ok = bool(seen) and reached == 1 and out == ALONE_LINE and zone == UNION_ROOM
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: zone {zone}, 322 ran {bool(seen)}, 312 wrote {out}, "
              f"the end reached {reached == 1}", flush=True)
    n.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
