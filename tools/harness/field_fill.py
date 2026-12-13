#!/usr/bin/env python3
"""Boulders filling a Distortion World hole and falling through one (boulder-holes.md), in zone 580, from the house
state of script_commands.py. The test-bed script after 73 is rewritten to warp (190) to zone 579, wait, warp to zone
580 at the case's tile, wait, set flag 0x962 (Strength) and end. While zone 580 loads, the progress word (the word at
the ov9 work's +4, + 0xC, which the bit test 0x02249E00 reads) has bits 0-2 set; it is written to bits 3-5 there, as
after all three boulders sank in 579, so 580 lists boulders 0x80-0x82. Boulder 0x82 stands on (86, 56).
- through: from (87, 56) facing left, left is held; 0x82 goes onto (85, 56), a hole of value 0xFFFFFFFF.
- fill: from (86, 55) facing down, the player pushes 0x82 down to (86, 60), walks round to (87, 60) and pushes left,
  onto (85, 60), the hole of value 8.
Checked, with T the frame the boulder's tile x becomes 85:
- game record 0x37 is counted (0x0202CF28) and sound 0x627 asked (0x02005748) on the frame each push starts;
- through: from T + 3 the height (+0x74) drops every 2 frames, 8 times 0x2000, 4 times 0x4000 and 39 times 0x8000;
  at T + 105 the set routine (0x02249DC8) gets bit 2, the clear routine (0x02249DE4) bit 5, and the person is deleted
  (0x02061AF4); no sound 0x623; the player stays;
- fill: from T + 3 the height drops every 2 frames, 8 times 0x2000 (as the world x, +0x70, moves 0x2000 on each) and
  4 times 0x4000; at T + 25 bit 8 is set and bit 5 cleared, the id (+0x8) is 0x92, the tile is (84, 60) and its tile y
  (+0x5C) 4 lower, and sound 0x623 is asked; at T + 89 bit 13 is cleared and script 6 starts (0x0203E8E0).
About 1 min. usage: run.sh tools/harness/field_fill.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WARP, WAIT, SET_FLAG, END, STRENGTH = 190, 3, 30, 2, 0x962
FIRST_ZONE, ZONE, FACING_DOWN, FACING_LEFT, FACING_RIGHT = 579, 580, 1, 2, 3
RECORDS, RECORD_SIZE, MOST, IN_USE = 0x022A1A18, 0x128, 48, 0x1
LOCAL_ID, TILE_X, TILE_Y, TILE_Z, WORLD_X, HEIGHT = 0x8, 0x58, 0x5C, 0x60, 0x70, 0x74
SET_BIT, CLEAR_BIT, TEST_BIT, SOUND = 0x02249DC8, 0x02249DE4, 0x02249E00, 0x02005748
RECORD, SCRIPT, DELETE = 0x0202CF28, 0x0203E8E0, 0x02061AF4
PUSH_RECORD, PUSH_SOUND, FALL_SOUND = 0x37, 0x627, 0x623
FIRST_BITS, SUNK_BITS, PROGRESS_WORD = 0x7, 0x38, 0xC
BOULDER, FILLED, HOLE_X = 0x82, 0x92, 85
READY, FRAMES = 460, 1100
THROUGH = [0x2000] * 8 + [0x4000] * 4 + [0x8000] * 39
FILL = [0x2000] * 8 + [0x4000] * 4


def record(nds: Nds, ids) -> int | None:
    for k in range(MOST):
        r = RECORDS + RECORD_SIZE * k
        if nds.u32(r) & IN_USE and nds.u32(r + LOCAL_ID) in ids:
            return r
    return None


def run(nds: Nds, fill: bool) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, frame, calls = [False], [0], []
    at = (86, 55, FACING_DOWN) if fill else (87, 56, FACING_LEFT)

    def on73(addr, size):
        if not done[0]:
            done[0] = True
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      words(WARP, FIRST_ZONE, 0, 74, 68, FACING_RIGHT) + words(WAIT, 60, 0x8004)
                      + words(WARP, ZONE, 0, *at) + words(WAIT, 60, 0x8004) + words(SET_FLAG, STRENGTH) + words(END))

    def on_test(addr, size):
        word = nds.u32(nds.register("r0") + 4) + PROGRESS_WORD
        if frame[0] > READY // 2 and nds.u32(word) & FIRST_BITS == FIRST_BITS:
            nds.write(word, ((nds.u32(word) & ~FIRST_BITS) | SUNK_BITS).to_bytes(4, "little"))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", TEST_BIT, on_test)
    watched = [("set", SET_BIT), ("clear", CLEAR_BIT), ("sound", SOUND), ("record", RECORD), ("script", SCRIPT),
               ("delete", DELETE)]
    by_r1 = ("set", "clear", "script", "record")  # their argument of interest is r1; the sound's and delete's r0
    for name, addr in watched:
        nds.hook("exec", addr, lambda a, s, name=name: calls.append(
            (frame[0], name, nds.register("r1" if name in by_r1 else "r0"))))
    player = sc.PLAYER_RECORD
    nds.hold("a")
    phase, track, reached = "wait", [], None
    for frame[0] in range(FRAMES):
        if frame[0] == 4:
            nds.hold()
        r = record(nds, (BOULDER, FILLED))
        px, pz = nds.u32(player + TILE_X), nds.u32(player + TILE_Z)
        if frame[0] >= READY and r:
            bz = nds.u32(r + TILE_Z)
            if phase == "wait":
                phase = "down" if fill else "push"
                nds.hold("down" if fill else "left")
            elif phase == "down" and bz == 60 and pz == 59:
                phase = "right"
                nds.hold("right")
            elif phase == "right" and px == 87:
                phase = "down2"
                nds.hold("down")
            elif phase == "down2" and pz == 60:
                phase = "push"
                nds.hold("left")
            elif phase == "push" and nds.u32(r + TILE_X) == HOLE_X:
                phase = "done"
                nds.hold()
        nds.run(1)
        r = record(nds, (BOULDER, FILLED))
        if r and reached is None and nds.u32(r + TILE_X) == HOLE_X:
            reached = frame[0]
        track.append((frame[0], (nds.u32(r + LOCAL_ID), nds.u32(r + TILE_X), nds.u32(r + TILE_Y), nds.u32(r + TILE_Z),
                                 nds.u32(r + WORLD_X), nds.u32(r + HEIGHT)) if r else None))
    out = {"reached": reached, "track": track, "calls": calls,
           "player": (nds.u32(player + TILE_X), nds.u32(player + TILE_Z)), "at": at}
    for addr in [sc.handler(nds, 73), TEST_BIT] + [a for _, a in watched]:
        nds.hook("exec", addr, None)
    return out


def drops(got: dict) -> list:
    """(frames after T, drop, world x move) for each change of the boulder's height after T."""
    out, last = [], None
    for f, rec in got["track"]:
        if got["reached"] is None or f < got["reached"] or rec is None:
            continue
        if last is not None and rec[5] != last[5]:
            out.append((f - got["reached"], last[5] - rec[5], last[4] - rec[4]))
        last = rec
    return out


def main() -> int:
    failed = 0
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    through = run(nds, fill=False)
    t = through["reached"]
    d = drops(through)
    pushes = [f for f, n, v in through["calls"] if n == "record" and v == PUSH_RECORD]
    checks = {
        "through: a push counts record 0x37 and asks sound 0x627": len(pushes) == 1 and (
            pushes[0], "sound", PUSH_SOUND) in through["calls"],
        "through: drops": t is not None and [x[1] for x in d] == THROUGH and [x[0] for x in d] == [
            3 + 2 * k for k in range(len(THROUGH))],
        "through: bits and deleted at T + 105": t is not None and [c for c in through["calls"] if c[0] == t + 105][:2]
        == [(t + 105, "set", 2), (t + 105, "clear", 5)] and through["track"][-1][1] is None,
        "through: no sound 0x623": not [c for c in through["calls"] if c[1] == "sound" and c[2] == FALL_SOUND],
        "through: the player stays": through["player"] == through["at"][:2],
    }
    fill = run(nds, fill=True)
    nds.close()
    t = fill["reached"]
    d = drops(fill)
    settled = next((rec for f, rec in fill["track"] if t is not None and f == t + 25), None)
    checks |= {
        "fill: drops and slide": t is not None and [x[1] for x in d] == FILL and [x[0] for x in d] == [
            3 + 2 * k for k in range(len(FILL))] and [x[2] for x in d] == [0x2000] * 8 + [0] * 4,
        "fill: at T + 25 bits, id 0x92, tile (84, 60) 4 lower, sound 0x623": t is not None and settled is not None
        and settled[:4] == (FILLED, 84, 226, 60) and [c for c in fill["calls"] if c[0] == t + 25] == [
            (t + 25, "set", 8), (t + 25, "clear", 5), (t + 25, "sound", FALL_SOUND)],
        "fill: at T + 89 bit 13 cleared and script 6": t is not None and [
            c for c in fill["calls"] if c[0] == t + 89] == [(t + 89, "clear", 13), (t + 89, "script", 6)],
    }
    for name, ok in checks.items():
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)
    if failed:
        for got in (through, fill):
            print(f"reached {got['reached']}, drops {drops(got)[:3]}..., calls "
                  f"{[c for c in got['calls'] if c[1] != 'sound' or c[2] in (PUSH_SOUND, FALL_SOUND)][-12:]}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
