"""Command 332, setting the respawn id (script-commands/300-399.md, Command 332), from the house state of
script_commands.py: the
test-bed script after 73 is rewritten to the case's commands and a cry, and the respawn id (RAM 0x0227F498, as in
script_whiteout.py) is read before and as the cry comes. Checked, each from a fresh load:
- `332 9`: the id goes from 1 to 9;
- `40 0x8004 5` then `332 0x8004`: the id becomes 5 (the operand is a value or a variable);
- the cry comes in the frame of the 332.
Then, as script_whiteout.py does, the battle state's lost battle with the id at 9 (what the Cycle Shop's 332 writes):
the player wakes in zone 69 at (8, 6), and the common script is 0x7E5.
About 1 min. usage: run.sh script_respawn.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_whiteout as wo  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SET_RESPAWN = 332
SET_VARIABLE = 40
SCRATCH = 0x8004
ETERNA_CENTRE = 9  # the operand of the Cycle Shop's 332
ETERNA_CENTRE_ZONE, ETERNA_CENTRE_TILE = 69, (8, 6)
CENTRE_SCRIPT = 0x7E5


def respawn(nds: Nds) -> int:
    return struct.unpack("<H", nds.read(wo.RESPAWN, 2))[0]


def ran(nds: Nds, patch: bytes) -> tuple:
    """The id before the patch, at the cry, and the frames of the last 332 and the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, before = [0], {}, []

    def on73(addr, size):
        before.append(respawn(nds))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def cried(addr, size):
        log.setdefault("cry", (frame[0], respawn(nds)))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, SET_RESPAWN): lambda a, n: log.update(set=frame[0]),
             sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(200):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return (before[0] if before else None), log.get("cry"), log.get("set")


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for name, patch, want in (("332 9", words(SET_RESPAWN, ETERNA_CENTRE), ETERNA_CENTRE),
                              ("40 0x8004 5, 332 0x8004",
                               words(SET_VARIABLE, SCRATCH, 5) + words(SET_RESPAWN, SCRATCH), 5)):
        before, cry, at = ran(nds, patch)
        check(f"{name}: the id goes from 1 to {want}, the cry in the 332's frame",
              before == 1 and cry and cry[1] == want and cry[0] == at, (before, cry, at))

    log, zones = wo.ran(nds, ETERNA_CENTRE)
    out, common = wo.at(log, 235), wo.at(log, "common")
    woke = zones[1] if len(zones) > 1 else None
    check(f"respawn {ETERNA_CENTRE}: a loss wakes the player in zone {ETERNA_CENTRE_ZONE} at {ETERNA_CENTRE_TILE}, "
          f"common script {CENTRE_SCRIPT:#x}",
          out and woke and woke[1] == ETERNA_CENTRE_ZONE and woke[3:] == ETERNA_CENTRE_TILE
          and common and common[3] == CENTRE_SCRIPT, (woke, common))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
