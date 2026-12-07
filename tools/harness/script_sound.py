"""How long a sound plays, against the engine's reading of the sequence (docs/re/sound.md, Length; game-scripts.md,
commands 75, 78 and 79). From the house state of script_commands.py: as the test-bed script's 73 starts, its sound is
set and the test-bed script after it rewritten, then each frame the sound player's count (0x021CB3AC + 0x24 x player), the
active sequence bits in the sound work ([0x021CEB80] + 4) and the frame the script goes on are logged. Checked:
- for a spread of sound effects (73 N, 75 N) and jingles (78 J, 79, then a cry): the frame the sequence's bit clears
  is ceil((U x 174,592 + K) / 560,190) for every sound, U the updates `pt_listen --updates` gives and one K;
- 75 goes on 2 frames after the player's count drops; 79 goes on 32 frames after player 2's count drops;
- a sound that never ends holds 75 for the whole run;
- on a quiet player, 75 goes on 3 frames after it, and so does 79 with no 78 before it (counted from 73's frame);
- for a spread of species, a cry (76 S, 77, then a cry of 25 as the marker): the cry's bit clears within one frame
  of ceil((U x 174,592 + K) / 560,190) for one K, U the updates `pt_listen --sequence 2 --cry S --updates` gives (the
  note holds its track until the species' wave ends); 77 goes on 2 frames after player 0's count drops, and 3 frames
  after itself with no cry playing;
- the field's music (the sequence already playing, its ticks at [0x021CEB80] + 0x40 + 0x24 x slot) counts no tick from
  78 until 79 lets the script go, then counts on from where it stopped.
Needs build/check-sdk/pt_listen (tools/check.py builds it). About 6 min. usage: run.sh script_sound.py ROM
"""
import math
import os
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LISTEN = ROOT / "build/check-sdk/pt_listen"
PLAYERS, WORK = 0x021CB3AC, 0x021CEB80
UPDATE, FRAME = 174592, 560190
# Effects across players 3-6, tempos, tracks and lengths; jingles of command 78; one effect that never ends.
EFFECTS = [1493, 1500, 1501, 1510, 1515, 1520, 1527, 1530, 1539, 1545, 1550, 1557, 1560, 1568, 1575, 1584, 1590,
           1600, 1606, 1615, 1622, 1630, 1634, 1480, 1483, 1528, 1605]
JINGLES = [1155, 1158, 1166, 1167, 1221]
SPECIES = [1, 4, 25, 39, 54, 94, 129, 143, 151, 252, 384, 441, 448, 493]
ENDLESS = 1625


def length(rom: str, n: int, cry: int | None = None) -> tuple[int, int | None]:
    """The engine's player and updates for sequence n, playing species `cry`'s cry if given (None: it never ends)."""
    extra = ["--cry", str(cry)] if cry is not None else []
    out = subprocess.run([str(LISTEN), "--rom", rom, "--sequence", str(n), "--updates", *extra], capture_output=True,
                         text=True, env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"}, check=True).stdout
    m = re.search(r"player (\d+), (?:(\d+) updates|never ends)", out)
    return int(m.group(1)), int(m.group(2)) if m.group(2) else None


def played(nds: Nds, patch: bytes, player: int, frames: int, sound: int = 0,
           skip: int = 0) -> tuple[int | None, ...]:
    """Talks to her with 73's sound set to `sound` and `patch` after it. Returns the frame the new sequence's bit
    clears, the frame `player`'s count drops to 0 after it rose, the frame of the first cry or flag test after the patch
    (after `skip` of them), and the frame of 73."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, start = [0], [], []

    def on73(addr, size):
        start.append(frame[0])
        at = nds.u32(nds.register("r0") + 8)
        nds.w16(at, sound)
        nds.write(at + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, k: log.append(frame[0]),
             sc.FLAG_TEST: lambda a, k: nds.register("r1") in sc.BACKGROUND_FLAGS or log.append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    before, ours, cleared, rose, dropped = None, 0, None, False, None
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        bits, count = nds.u32(nds.u32(WORK) + 4), nds.u16(PLAYERS + 0x24 * player)
        if before is None:
            before = bits
        if not ours and bits & ~before:
            ours = bits & ~before
        if ours and cleared is None and not bits & ours:
            cleared = f
        rose = rose or count > 0
        if rose and dropped is None and count == 0:
            dropped = f
        if len(log) > skip:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return cleared, dropped, log[skip] if len(log) > skip else None, start[0] if start else None


def music(nds: Nds, jingle: int, frames: int) -> list[int]:
    """78 `jingle`, 79 and a cry after its 73: the field music's tick count on each frame until 4 frames after
    the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, cried, ticks = [0], [], []

    def on73(addr, size):
        at = nds.u32(nds.register("r0") + 8)
        nds.w16(at, 0)
        nds.write(at + 2, words(78, jingle, 79, 76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, k: cried.append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    slot = None
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        work = nds.u32(WORK)
        if slot is None:
            bits = nds.u32(work + 4)
            slot = (bits & -bits).bit_length() - 1
        ticks.append(nds.u32(work + 0x40 + 0x24 * slot))
        if cried and f >= cried[0] + 4:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return ticks, cried[0] if cried else None


def main() -> int:
    if not LISTEN.exists():
        print(f"{LISTEN} is missing: run tools/check.py first")
        return 1
    rom = sys.argv[1]
    nds = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    runs = []
    for n in EFFECTS:
        player, updates = length(rom, n)
        runs.append(("75", n, updates, *played(nds, words(75, n), player, updates // 3 + 40, n)))
    for j in JINGLES:
        player, updates = length(rom, j)
        runs.append(("79", j, updates, *played(nds, words(78, j, 79, 76, 25, 0, 2), 2, updates // 3 + 80)))
    for r in runs:
        print("    ", r, flush=True)
    fits = [k for k in range(0, 2 * FRAME, 1000)
            if all(c is not None and math.ceil((u * UPDATE + k) / FRAME) == c for _, _, u, c, _, _, _ in runs)]
    check("each sequence ends where the engine's updates put it, for one K", bool(fits),
          f"K {fits[0]}-{fits[-1]}" if fits else [r[:4] for r in runs])
    gaps = sorted({(kind, None if d is None or g is None else g - d) for kind, _, _, _, d, g, _ in runs})
    check("75 goes on 2 frames after the count drops, 79 32", gaps == [("75", 2), ("79", 32)], gaps)
    player, updates = length(rom, ENDLESS)
    _, _, went, _ = played(nds, words(75, ENDLESS), player, 600, ENDLESS)
    check("a sound that never ends holds 75", updates is None and went is None, (updates, went))
    _, _, sound_went, sound_start = played(nds, words(75, 1539), 3, 60, 1500)
    _, _, jingle_went, jingle_start = played(nds, words(79, 76, 25, 0, 2), 2, 120)
    got = [None if None in (a, b) else a - b for a, b in ((sound_went, sound_start), (jingle_went, jingle_start))]
    check("on a quiet player 75 and 79 go on 3 frames after them", got == [3, 3], got)
    cries = []
    for s in SPECIES:
        _, updates = length(rom, 2, s)
        cries.append((s, updates, *played(nds, words(76, s, 0, 77, 76, 25, 0, 2), 0, updates // 3 + 40, skip=1)))
    for r in cries:
        print("    ", r, flush=True)
    fits = [k for k in range(0, 2 * FRAME, 1000)
            if all(c is not None and abs(math.ceil((u * UPDATE + k) / FRAME) - c) <= 1 for _, u, c, _, _, _ in cries)]
    check("each cry ends within a frame of where the engine's updates put it, for one K", bool(fits),
          f"K {fits[0]}-{fits[-1]}" if fits else [r[:3] for r in cries])
    gaps = sorted({None if d is None or g is None else g - d for _, _, _, d, g, _ in cries})
    _, _, went, start = played(nds, words(77, 76, 25, 0, 2), 0, 60)
    check("77 goes on 2 frames after player 0's count drops, 3 after itself with no cry",
          gaps == [2] and None not in (went, start) and went - start == 3, (gaps, went, start))
    ticks, cried = music(nds, 1155, 200)
    held = cried is not None and len(set(ticks[2:cried + 1])) == 1
    check("78 pauses the field music until 79 lets go, and it goes on from there",
          held and ticks[0] < ticks[2] and ticks[cried + 1] <= ticks[cried] + 1 < ticks[-1],
          (ticks[:3], cried, ticks[cried - 1:] if cried else None))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
