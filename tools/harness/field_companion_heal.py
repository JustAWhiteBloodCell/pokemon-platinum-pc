"""The party after a battle won with a companion, flag 0x961 (field-movement.md, After a battle beside a companion), from
audio_battle_music.py's bed. The test-bed script gives two Pokémon of level 100 and starts a wild battle (701) with a
Bidoof; as 701 starts, the second gets 5 HP, poison and 1 PP in its first move, and the flag is set or clear. The first
wins. Checked, once the field's music is back:
- flag set: the second has all its HP, no status and more than 1 PP, and the full heal's routine (0x02097284) ran once;
- flag clear: it is as it was set, and the routine did not run.
About 2 min. usage: run.sh tools/harness/field_companion_heal.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import field_poison as fp  # noqa: E402
import script_commands as sc  # noqa: E402
from audio_battle_music import GIFT, Bed  # noqa: E402
from script_commands import words  # noqa: E402

COMPANION, HEAL, BATTLE, END = 0x961, 0x02097284, 701, 2
WILD, LEVEL, HURT, HP, LIMIT = 399, 5, 1, 5, 9000
FIRST_PP, SECTION = 8, 32  # of section B: four moves, then their PP; a section's bytes


def halves(nds, slot: int) -> tuple[bytearray, int, int]:
    """The member's sections decrypted, where section B is, and the entry's address."""
    at = fp.entry_at(slot)
    pid, _, check = struct.unpack("<IHH", nds.read(at, 8))
    raw = bytearray(struct.pack("<64H", *bt.crypt(list(struct.unpack("<64H", nds.read(at + 8, 128))), check)))
    return raw, SECTION * bt.ORDERS[(pid >> 13 & 31) % 24].index("B"), at


def first_pp(nds, slot: int, to: int | None = None) -> int:
    raw, b, at = halves(nds, slot)
    if to is not None:
        raw[b + FIRST_PP] = to
        data = list(struct.unpack("<64H", raw))
        check = sum(data) & 0xFFFF
        nds.write(at + 6, struct.pack("<H", check))
        nds.write(at + 8, struct.pack("<64H", *bt.crypt(data, check)))
    return raw[b + FIRST_PP]


def main() -> int:
    bed, failed = Bed(sys.argv[1]), 0
    nds = bed.nds
    for companion in (True, False):
        healed, before = [], []

        def on_battle(addr, size):
            at, bit = sc.flag(COMPANION)
            nds.write(at, bytes([nds.u8(at) & ~bit | (bit if companion else 0)]))
            fp.set_member(nds, HURT, fp.POISON, HP)
            before.append((fp.member(nds, HURT), first_pp(nds, HURT, 1)))

        nds.hook("exec", sc.handler(nds, BATTLE), on_battle)
        nds.hook("exec", HEAL, lambda a, n: healed.append(nds.frame))
        music = bed.play(GIFT * 2 + words(BATTLE, WILD, LEVEL, END), LIMIT, won=True)
        nds.hook("exec", sc.handler(nds, BATTLE), None)
        nds.hook("exec", HEAL, None)
        values = fp.values(nds, HURT)
        after = (fp.member(nds, HURT), first_pp(nds, HURT))
        full = (0, values[fp.HP + 1])
        ok = (len(music) == 3 and before == [((fp.POISON, HP), 1)]
              and ((after[0] == full and after[1] > 1 and len(healed) == 1) if companion
                   else (after == before[0] and not healed)))
        failed += not ok
        print(f"\n{'ok  ' if ok else 'FAIL'} flag {'set' if companion else 'clear'}: (status, HP), PP before {before}, "
              f"after {after}, full {full}, heals {len(healed)}, music {music}", flush=True)
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
