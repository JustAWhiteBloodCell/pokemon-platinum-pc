"""Command 529, a hold on the player's own movement (script-commands/500-599.md, Command 529), from the house state
of script_commands.py: the test-bed script after 73 rewritten to `529 b`, a cry of 25 and the end; when the script
has ended, down is held for 60 frames and the player's tile read. Checked: with b 0, b 1 and no 529 alike the player
walks once the script ends; with 529 the cry comes a frame after 73 (529 waits one frame).
usage: run.sh script_player_hold.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

PLAYER = sc.PLAYER_RECORD


def tile(nds: Nds) -> tuple[int, int]:
    return struct.unpack("<ii", nds.read(PLAYER + 0x64, 4) + nds.read(PLAYER + 0x6C, 4))


def ran(nds: Nds, hold: int | None) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        log.append(("73", frame[0]))
        head = (words(529) + bytes([hold])) if hold is not None else b""
        nds.write(nds.u32(nds.register("r0") + 8) + 2, head + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: log.append(("cry", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(120):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "73"), None)
    cry = next((e[1] for e in log if e[0] == "cry"), None)
    before = tile(nds)
    nds.hold("down")
    nds.run(60)
    nds.hold()
    nds.run(20)
    return (cry - start if cry is not None and start is not None else None), before, tile(nds)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False
    for hold, walks, delay in ((None, True, 0), (0, True, 1), (1, True, 1)):
        frames, before, after = ran(nds, hold)
        ok = (before != after) == walks and frames == delay
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: 529 {hold}: cry {frames} frames after 73, tile {before} -> {after}",
              flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
