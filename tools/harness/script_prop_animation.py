"""Command 572, a map prop's animation that the script waits for (script-commands/500-599.md, Command 572), from the
house state
of script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to a warp (190) to
zone 105's first warp tile (a Hearthome City zone with a prop of model 0x1F2), then `572 A 4`, a cry and 2. Logged,
by frame: the 572, sounds 0x612 and 0x5F1 starting (the sound routine, r0), and the cry. Checked for A 0 and 1:
- 0x612 starts after the 572, then 0x5F1;
- the cry comes after 0x5F1 starts (the script waits for the animation and the sound);
- the frames from the 572 to the cry, printed for the engine's wait.
The explainer named the routines. About 1 min. usage: run.sh script_prop_animation.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "re"))
import check_events as ce  # noqa: E402
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PROP_ANIMATION = 572
ZONE = 105
PROP_SET = 4  # the second operand in every ROM use but one
SOUND = 0x02005748
OPENING, CLOSING = 0x612, 0x5F1
ZONES, HEADER = 0x020E601C, 24
FRAMES = 600


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    h = rom.header
    arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
    ev = struct.unpack_from("<H", arm9, ZONES - h.arm9[2] + HEADER * ZONE + 0x10)[0]
    x, z = struct.unpack_from("<HH", ce.read_events(Narc(rom.file(ids[ce.EVENTS])).member(ev))["warps"][0], 0)
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for a in (0, 1):
        nds.load(str(sc.HOUSE))
        sc.keys(nds, sc.TO_HER)
        frame, log, done = [0], [], []

        def on73(addr, size):
            if done:
                return
            done.append(1)
            patch = words(190, ZONE, 0, x, z, 1, PROP_ANIMATION, a, PROP_SET, 76, 25, 0, 2)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

        def sound(addr, size):
            if nds.register("r0") in (OPENING, CLOSING):
                log.append((nds.register("r0"), frame[0]))

        hooks = {sc.handler(nds, 73): on73, sc.handler(nds, PROP_ANIMATION): lambda q, n: log.append(("572", frame[0])),
                 SOUND: sound, sc.CRY: lambda q, n: log.append(("cry", frame[0]))}
        for at, f in hooks.items():
            nds.hook("exec", at, f)
        nds.hold("a")
        for f in range(FRAMES):
            frame[0] = f
            if f == 4:
                nds.hold()
            nds.run(1)
            if any(e[0] == "cry" for e in log):
                break
        for at in hooks:
            nds.hook("exec", at, None)
        first = {}
        for what, f in log:
            first.setdefault(what, f)
        ok = all(k in first for k in ("572", OPENING, CLOSING, "cry")) and \
            first["572"] <= first[OPENING] < first[CLOSING] < first["cry"]
        failed += not ok
        wait = first["cry"] - first["572"] if ok else None
        print(f"{'ok  ' if ok else 'FAIL'} 572 {a} {PROP_SET}: {first}, frames from the 572 to the cry {wait}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
