"""Command 525, overlay 6's effects (script-commands/500-599.md, Command 525), from the house state of script_commands.py: as
the test-bed script's 73 starts, the script after 73 is rewritten to an optional warp (190) into zone 220 or 221 at
tile (31, 50), `525 M V`, then a loop `525 P V`, `17 V 0`, `28 1 back` as file 237 polls, and a cry; 525's handler
and the error routine (0x02022974) are hooked. The ROM uses modes 0 and 1 (file 236, zone 220) and 4 and 6 (file 237,
zone 221). Checked, each from a fresh load:
- effect 4 (`525 4`, polled by `525 6`) ends about 102 frames after it starts, in zones 220 and 221 and in the house:
  the poll that gives 1 comes 102 frames after 525 4 there (to within the 2 frames between polls);
- effect 0 (`525 0`, polled by `525 1`) ends about 423 frames after it starts in zone 220; in zone 221 and in the
  house `525 0` calls the error routine;
- polled with no effect started, 525 1 and 525 6 never give 1 (300 polls);
- each 525 holds the script: the next command runs 1 or 2 frames later, and the poll loop runs 525 every 2 frames;
- 525 10 calls the error routine.
The explainer named the routines. About 2 min. usage: run.sh script_screen_effect.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

EFFECT, CRY, ERROR = 525, 76, 0x02022974
V, JUMP_BACK = 0x4080, -18  # the poll loop's three commands, 5 + 6 + 7 bytes
EFFECT_FOUR_FRAMES, EFFECT_ZERO_FRAMES, POLL_EVERY = 102, 423, 2
SPEAR_PILLAR, BEYOND = 220, 221
TILE = (31, 50)


def effect(mode: int) -> bytes:
    return struct.pack("<HBH", EFFECT, mode, V)


def poll(mode: int) -> bytes:
    return effect(mode) + words(17, V, 0) + struct.pack("<HBi", 28, 1, JUMP_BACK)


def warp(zone: int | None) -> bytes:
    return words(190, zone, 0, *TILE, 0) if zone is not None else b""


def ran(nds: Nds, body: bytes, frames: int = 700) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {"calls": []}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, body + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, EFFECT): lambda a, s: got["calls"].append(frame[0]),
             sc.CRY: lambda a, s: got.setdefault("cry", frame[0]), ERROR: lambda a, s: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got or "error" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    for zone, start, done, frames in ((BEYOND, 4, 6, EFFECT_FOUR_FRAMES), (SPEAR_PILLAR, 4, 6, EFFECT_FOUR_FRAMES),
                                      (None, 4, 6, EFFECT_FOUR_FRAMES), (SPEAR_PILLAR, 0, 1, EFFECT_ZERO_FRAMES)):
        got = ran(nds, warp(zone) + effect(start) + poll(done))
        calls = got["calls"]
        took = calls[-1] - calls[0] if calls else None
        steps = {b - a for a, b in zip(calls[1:], calls[2:])}
        ok = ("error" not in got and took is not None and abs(took - frames) <= POLL_EVERY and steps == {POLL_EVERY}
              and got.get("cry") is not None and got["cry"] - calls[-1] in (1, 2))
        check(f"zone {zone if zone is not None else 'house'}: effect {start} polled by {done} gives 1 {took} frames on,"
              f" polls every {POLL_EVERY}", ok, {k: got.get(k) for k in ("cry", "error")} | {"took": took, "steps": steps})
    for zone in (BEYOND, None):
        got = ran(nds, warp(zone) + effect(0))
        check(f"zone {zone if zone is not None else 'house'}: 525 0 calls the error routine", "error" in got, got)
    for mode in (1, 6):
        got = ran(nds, poll(mode))
        check(f"525 {mode} with no effect never gives 1", "cry" not in got and len(got["calls"]) >= 300, len(got["calls"]))
    got = ran(nds, struct.pack("<HBH", EFFECT, 10, V))
    check("525 10 calls the error routine", "error" in got, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
