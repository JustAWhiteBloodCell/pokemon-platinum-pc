#!/usr/bin/env python3
"""Runs USE on medicine from the field bag (docs/design/field-menus.md, Medicine) from a save state on Route 201 with
one Turtwig: the Medicine pocket (RAM 0x0227ECFC) holds the case's item alone, the bag opened from the field menu, Right to
the Medicine pocket, A on the item, A on USE, then A on Turtwig. Each case sets Turtwig's HP and status first
(saves.md, Party entry) and prints:
- the frames, from the A on Turtwig, on which the item's count changed, each sound played, and the message box's
  text first and last changed;
- Turtwig's HP and status after it, and the pocket shown after the closing A.

The cases: a Potion at full HP (no effect), a Potion 20 and 5 below full (the message starts 2 frames later for each
more point), a Revive at 0 HP, each status heal on its status, an Antidote on a healthy Turtwig, a Full Heal and a
Full Restore on a poisoned one, and a Full Restore 10 below full. About 2 minutes, without the JIT.
With SHOTS, a folder, the top screen at the last frame as NAME.ppm.
usage: run.sh tools/harness/menu_medicine.py ROM STATE.dst [SHOTS]
"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from nds import Nds  # noqa: E402
from party_give import region, BOX  # noqa: E402

PARTY = 0x0227E250  # party entry 0 in RAM (battle_turns.py)
VALUES = 0x88       # the entry's battle values, encrypted with its personality (saves.md, Party entry)
STATUS, HP, MAX_HP = 0, 3, 4  # u16 indexes into the battle values
POISON = 0x08
MEDICINE = 0x0227E7E0 + 0x51C
POTION, ANTIDOTE, BURN_HEAL, ICE_HEAL, AWAKENING, PARLYZ_HEAL, FULL_RESTORE, FULL_HEAL, REVIVE = (
    17, 18, 19, 20, 21, 22, 23, 27, 28)
ASLEEP, BURNED, FROZEN, PARALYSED = 0x02, 0x10, 0x20, 0x40
STOCK = 5
PLAY = 0x02005748
OPTIONS, MID = 0x0227E214, 1
FRAMES = 160


def crypt(halves: list[int], seed: int) -> list[int]:
    """saves.md, Party entry: each u16 XORed with the high half of the LCG's next value."""
    out = []
    for h in halves:
        seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
        out.append(h ^ (seed >> 16))
    return out


def values(nds: Nds) -> list[int]:
    return crypt(list(struct.unpack("<50H", nds.read(PARTY + VALUES, 100))), nds.u32(PARTY))


def set_values(nds: Nds, hp: int, status: int) -> None:
    v = values(nds)
    v[HP], v[STATUS] = hp, status
    nds.write(PARTY + VALUES, struct.pack("<50H", *crypt(v, nds.u32(PARTY))))


def main() -> int:
    rom_path, state = sys.argv[1], sys.argv[2]
    shots = Path(sys.argv[3]) if len(sys.argv) > 3 else None
    cases = [("potion-full", POTION, 0, 0), ("potion-20", POTION, 20, 0), ("potion-5", POTION, 5, 0),
             ("revive-0", REVIVE, None, 0), ("antidote-poisoned", ANTIDOTE, 0, POISON),
             ("antidote-healthy", ANTIDOTE, 0, 0), ("burn-heal", BURN_HEAL, 0, BURNED),
             ("ice-heal", ICE_HEAL, 0, FROZEN), ("awakening", AWAKENING, 0, ASLEEP),
             ("parlyz-heal", PARLYZ_HEAL, 0, PARALYSED), ("full-heal-poisoned", FULL_HEAL, 0, POISON),
             ("full-restore-poisoned", FULL_RESTORE, 0, POISON), ("full-restore-10", FULL_RESTORE, 10, 0)]
    nds = Nds(rom_path, jit=False)
    played: list[tuple[int, int]] = []
    frame = [0]
    nds.hook("exec", PLAY, lambda a, n: played.append((frame[0], nds.register("r0"))))
    for name, item, below, status in cases:
        nds.load(state)
        nds.write(MEDICINE, struct.pack("<HH", item, STOCK))
        nds.w16(OPTIONS, nds.u16(OPTIONS) & ~0xF | MID)
        top = values(nds)[MAX_HP]
        set_values(nds, 0 if below is None else top - below, status)
        nds.run(10)

        def tap(key: str, wait: int) -> None:
            nds.hold(key)
            nds.run(2)
            nds.hold()
            nds.run(wait)

        tap("x", 30)
        tap("down", 12)
        tap("a", 90)
        tap("right", 30)
        tap("a", 40)
        tap("a", 90)  # USE: the party screen
        played.clear()
        nds.hold("a")
        counts, texts, text = [], [], None
        count = nds.u16(MEDICINE + 2)
        for f in range(1, FRAMES + 1):
            frame[0] = f
            if f == 3:
                nds.hold()
            nds.run(1, render=1)
            shown = region(bytes(nds.screens()[:256 * 192 * 3]), BOX)
            if text is not None and shown != text:
                texts.append(f)
            text = shown
            now = nds.u16(MEDICINE + 2)
            if now != count:
                counts.append((f, now))
                count = now
        if shots:
            (shots / f"{name}.ppm").write_bytes(b"P6\n256 192\n255\n" + bytes(nds.screens()[:256 * 192 * 3]))
        v = values(nds)
        print(f"{name}: max {top}, counts {counts}, sounds {[(f, hex(s)) for f, s in played]}, text from "
              f"{texts[:1]} to {texts[-1:]}, HP {v[HP]} status {v[STATUS]:#x}", flush=True)
        frame[0] = 0
        played.clear()
        tap("a", 60)
        print(f"  closing A: sounds {[hex(s) for _, s in played]}", flush=True)
    nds.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
