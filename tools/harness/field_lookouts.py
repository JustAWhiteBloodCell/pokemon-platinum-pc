"""Trainers who look round as they patrol, and those who follow a partner (field-movement.md, People who move by
themselves), every one of the ROM's event files that is met in play, over 420 frames:
- sight kinds 4 to 6 stop after the event's u16 at 16 steps (after each with 0), for four looks 16 frames apart, and
  walk on 14 frames after the last begins. Kind 4 looks to the sides of its way, and the next stop starts with the other
  side; 5 turns up, left, down, right from its way and 6 the other way round;
- kind 7 turns a quarter, as 5, with each step, and walks on its own way;
- code 0x32 walks to the tile the other person of its trainer leaves, on the frame that one starts.
About 4 min.
usage: run.sh field_lookouts.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
from field_rounds import (ASIDE, CODE, DOWN, EVENTS, FILE, FIRST, GOAL, HOME, LEFT, MOST, RIGHT, SIZE, STEPS,  # noqa: E402
                          UP, ZONE_SIZE, ZONE_TABLE, ZONES, Narc, Nds, ROOT, Rom, read_events, sw)

FACING, SCRIPT = 0x28, 0x20
FOLLOWS, FRAMES = 0x32, 420
STILL = (0, 0xE, 0xF, 0x10, 0x11)       # codes that never finish a step
QUARTERS = (UP, LEFT, DOWN, RIGHT)
SECOND, FIRST_SCRIPT = 5000, 3000       # a pair's scripts: the same trainer in either range
A_STEP, A_LOOK, LAST_LOOK, LOOKS, SLACK = 16, 16, 14, 4, 1


def quarter(way: int, by: int) -> int:
    return QUARTERS[(QUARTERS.index(way) + by) % 4]


def person(nds: Nds, code: int, home: tuple[int, int], script: int) -> int | None:
    return next((FIRST + SIZE * k for k in range(1, MOST) if nds.u32(FIRST + SIZE * k) & 1
                 and nds.u32(FIRST + SIZE * k + CODE) == code and nds.u32(FIRST + SIZE * k + SCRIPT) == script
                 and tuple(nds.u32(FIRST + SIZE * k + h) for h in HOME) == home), None)


def goal(nds: Nds, at: int) -> tuple[int, int]:
    return nds.u32(at + GOAL[0]), nds.u32(at + GOAL[1])


def lookout(nds: Nds, at: int, kind: int, every: int) -> tuple[bool, str]:
    log = [(0, goal(nds, at), nds.u32(at + FACING))]
    for f in range(1, FRAMES + 1):
        nds.run(1)
        now = (goal(nds, at), nds.u32(at + FACING))
        if now != log[-1][1:]:
            log.append((f, *now))
    if len(log) < 6:
        return False, f"{len(log)} changes only"
    if kind == 7:
        good = all(b[2] == quarter(a[2], 1) and a[1] != b[1] and abs(b[0] - a[0] - A_STEP) <= SLACK
                   for a, b in zip(log[1:], log[2:]))
        return good, f"{len(log) - 1} steps, a quarter each" + ("" if good else f" {log}")
    # Stops: the looks between two steps. The first and last may be cut.
    steps, stops, way, looks, last, wrong = 0, [], None, [], None, []
    for a, b in zip(log, log[1:]):
        if a[1] != b[1]:
            if looks:
                stops.append((steps, way, looks))
                if len(looks) != LOOKS or abs(b[0] - looks[-1][0] - LAST_LOOK) > SLACK:
                    wrong.append(f"{b[0]}: left after looks {looks}")
                steps, looks = 0, []
            elif last is not None and abs(b[0] - last - A_STEP) > SLACK:
                wrong.append(f"{b[0]}: a step after {b[0] - last} frames")
            steps, last = steps + 1, b[0]
            way = next(w for w, v in STEPS.items() if (a[1][0] + v[0], a[1][1] + v[1]) == b[1])
        else:
            before = looks[-1][0] if looks else last
            if before is not None and abs(b[0] - before - A_LOOK) > SLACK:
                wrong.append(f"{b[0]}: a look after {b[0] - before} frames")
            looks.append((b[0], b[2]))
    for n, (walked, way, seen) in enumerate(stops):
        if n > 0 and walked != max(every, 1):
            wrong.append(f"a stop after {walked} steps")
        ways = [w for _, w in seen]
        if kind == 4:
            sides = (LEFT, RIGHT) if way in (UP, DOWN) else (UP, DOWN)
            first = sides.index(ways[0]) if ways[0] in sides else None
            if first is None or ways != [sides[(first + i) % 2] for i in range(LOOKS)]:
                wrong.append(f"looks {ways} on the way {way}")
            elif first != n % 2:
                wrong.append(f"stop {n} starts with side {first}")
        elif ways != [quarter(way, (1 if kind == 5 else -1) * (i + 1)) for i in range(LOOKS)]:
            wrong.append(f"looks {ways} on the way {way}")
    return not wrong and len(stops) > 1, f"{len(stops)} stops, after {every} steps" + "".join("\n     " + w for w in wrong[:6])


def follower(nds: Nds, at: int, script: int) -> tuple[bool, str]:
    other = script + SECOND - FIRST_SCRIPT if script < SECOND else script - SECOND + FIRST_SCRIPT
    partner = next((FIRST + SIZE * k for k in range(1, MOST) if nds.u32(FIRST + SIZE * k) & 1
                    and nds.u32(FIRST + SIZE * k + SCRIPT) == other), None)
    if partner is None:
        return False, "no partner"
    was, mine, steps, wrong = goal(nds, partner), goal(nds, at), 0, []
    for f in range(1, FRAMES + 1):
        nds.run(1)
        now, me = goal(nds, partner), goal(nds, at)
        if (now != was) != (me != mine) or (now != was and me != was):
            wrong.append(f"{f}: the partner goes from {was} to {now}, they from {mine} to {me}")
        steps += now != was
        was, mine = now, me
    return not wrong and steps > 10, f"{steps} steps behind the partner" + "".join("\n     " + w for w in wrong[:6])


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    files = Narc(rom.file({path: i for i, path in rom.names.items()}[EVENTS]))
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sw.sc.HOUSE))
    bad, met = 0, set()
    for zone in range(ZONES):
        file = nds.u16(ZONE_TABLE + ZONE_SIZE * zone + FILE)
        if file in met:
            continue
        met.add(file)
        for m in read_events(files.member(file))["people"]:
            words = struct.unpack("<16H", m)
            code, kind, script, every, home = words[2], words[3], words[5], words[8], (words[12], words[13])
            if code != FOLLOWS and (code in STILL or not 4 <= kind <= 8):
                continue
            name = f"zone {zone}, code {code:#x}, sight kind {kind} at {home}"
            for dx, dz in ASIDE:
                sw.warped(nds, zone, home[0] + dx, home[1] + dz, DOWN)
                at = person(nds, code, home, script)
                if at is None:
                    print(f"--   {name}: not there (a flag hides them)", flush=True)
                    break
                good, said = follower(nds, at, script) if code == FOLLOWS else lookout(nds, at, kind, every)
                if good:
                    break
            else:
                bad += 1
            if at is not None:
                print(f"{'ok  ' if good else 'FAIL'} {name}: {said}", flush=True)
    print("ENDED", flush=True)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
