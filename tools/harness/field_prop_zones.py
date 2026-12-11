#!/usr/bin/env python3
"""Command 572's prop animation in every zone whose scripts use it (script-commands/500-599.md, Command 572), as
script_prop_animation.py runs it in zone 105: from the house state of script_commands.py, the test-bed script after
73 is rewritten to a warp (190) to the zone's first warp tile, then `572 A SET`, a cry and 2 (zone 327, with no warp, at the tile in front of its person). The zones and sets come
from a survey of the script files: 18, 105, 114, 142, 463 and 516 with set 4, and the Battle Tower's 327 with set 3.
Logged, by frame: the 572, sounds 0x612 and 0x5F1 starting, and the cry; printed with the frames from the 572 to the
cry, for A 0 and 1. With --poses, for A 0 only, the top-screen pixels that change each frame from the 572 on (drawn
every frame: slower). About 1 min a zone. usage: run.sh field_prop_zones.py ROM [--poses] [ZONE,SET ...]

Seen (2026-12-11), for A 0 and 1 alike: in zones 18, 105, 114, 142, 463 and 516 (set 4) 0x612 at +4, 0x5F1 at +250 and
the cry at +316; in zone 327 (set 3) 0x612 at +4, 0x5F1 at +188 and the cry at +254. With --poses the prop's last
change is at +253 in zone 105 and +191 in zone 327: from +5, 31 poses of 2 frames, four rounds and three.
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
from script_prop_animation import CLOSING, FRAMES, HEADER, OPENING, PROP_ANIMATION, SOUND, ZONES  # noqa: E402

PERSON_TILE = 24  # a person record's tile x and z (check_events.py)
ZONES_USED = [(18, 4), (105, 4), (114, 4), (142, 4), (463, 4), (516, 4), (327, 3)]


def run(nds: Nds, zone: int, prop_set: int, a: int, x: int, z: int, poses: bool = False) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, done = [0], [], []
    changed, last = [], [None]

    def on73(addr, size):
        if done:
            return
        done.append(1)
        patch = words(190, zone, 0, x, z, 1, PROP_ANIMATION, a, prop_set, 76, 25, 0, 2)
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
        at = next((f0 for what, f0 in log if what == "572"), None)
        shown = poses and at is not None and f >= at - 1
        nds.run(1, render=1 if shown else 0)
        if shown:
            top = bytes(nds.screens()[:256 * 192 * 3])
            if last[0] is not None:
                n = sum(1 for i in range(0, len(top), 3) if top[i:i + 3] != last[0][i:i + 3])
                if n:
                    changed.append((f - at, n))
            last[0] = top
        if any(e[0] == "cry" for e in log):
            break
    for at in hooks:
        nds.hook("exec", at, None)
    first = {}
    for what, f in log:
        first.setdefault(what, f)
    if poses:
        first["changes"] = changed
    return first


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    h = rom.header
    arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
    poses = "--poses" in sys.argv
    cases = [tuple(int(v) for v in c.split(",")) for c in sys.argv[2:] if c != "--poses"] or ZONES_USED
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    for zone, prop_set in cases:
        ev = struct.unpack_from("<H", arm9, ZONES - h.arm9[2] + HEADER * zone + 0x10)[0]
        events = ce.read_events(Narc(rom.file(ids[ce.EVENTS])).member(ev))
        if events["warps"]:
            x, z = struct.unpack_from("<HH", events["warps"][0], 0)
        else:  # the Battle Tower's 327 has no warp: the tile in front of its one person
            x, z = struct.unpack_from("<HH", events["people"][0], PERSON_TILE)
            z += 1
        for a in ((0,) if poses else (0, 1)):
            first = run(nds, zone, prop_set, a, x, z, poses)
            changes = first.pop("changes", [])
            if changes:
                print(f"zone {zone} set {prop_set} top-screen changes (frame:pixels):",
                      " ".join(f"{d}:{n}" for d, n in changes), flush=True)
            ok = all(k in first for k in ("572", OPENING, CLOSING, "cry"))
            rel = {(hex(k) if isinstance(k, int) else k): v - first.get("572", 0) for k, v in first.items()}
            print(f"zone {zone} 572 {a} {prop_set}: {'ok  ' if ok else 'part'} {rel}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
