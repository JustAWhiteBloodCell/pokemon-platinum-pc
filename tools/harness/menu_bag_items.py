"""Runs USE on berries, vitamins, herbs, PP items, Rare Candy and Sacred Ash from the field bag (docs/design/field-menus.md,
Medicine) from a save state on Route 201 with one Turtwig. For each case a pocket holds the item alone and the members
are set up, and USE is pressed on the first. Checked for each: the answer's entry of bank 453, the frame of sound 0x5EC,
counted from the A on the member (frame 1), whether the item leaves the bag, and what changed in the members.

usage: run.sh tools/harness/menu_bag_items.py ROM STATE.dst [CASE ...]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from menu_medicine import MID, OPTIONS, PARTY, PLAY, crypt  # noqa: E402
from nds import Nds  # noqa: E402

ENTRY, BLOCKS, BLOCK, VALUES = 236, 8, 32, 0x88
BAG = 0x0227E7E0
MEDICINE, BERRIES = BAG + 0x51C, BAG + 0x5BC
FIRST_BERRY, SACRED_ASH, SOOTHE_BELL = 149, 44, 218
FETCH, FETCH_INTO = 0x0200B1EC, 0x0200B1B8  # a bank's entry read, r1 the entry
HEALED = 0x5EC
STOCK = 5
ANSWERS = (64, 65, 69, 70, 72, 75, 105, 110, 111, 112, 193)
# The order of a Pokémon's four blocks, by its personality.
ORDERS = [a + b + c + d for a in "ABCD" for b in "ABCD" for c in "ABCD" for d in "ABCD" if len({a, b, c, d}) == 4]


class Member:
    """A party member's fields, read from and written to its encrypted record."""

    def __init__(self, nds: Nds, n: int):
        self.nds, self.at = nds, PARTY + ENTRY * n
        self.pid, self.sum = nds.u32(self.at), nds.u16(self.at + 6)
        raw = crypt(list(struct.unpack("<64H", nds.read(self.at + BLOCKS, 128))), self.sum)
        self.data = bytearray(struct.pack("<64H", *raw))
        self.values = crypt(list(struct.unpack("<50H", nds.read(self.at + VALUES, 100))), self.pid)
        order = ORDERS[((self.pid >> 13) & 31) % 24]
        self.a, self.b = order.index("A") * BLOCK, order.index("B") * BLOCK

    def shown(self) -> dict:
        d, a, b = self.data, self.a, self.b
        return {"effort": list(d[a + 0x10:a + 0x16]), "friend": d[a + 0xC], "pp": list(d[b + 8:b + 12]),
                "ups": list(d[b + 12:b + 16]), "hp": self.values[3], "status": self.values[0],
                "level": self.values[2] & 0xFF}

    def write(self, **f) -> None:
        d = self.data
        if "effort" in f:
            d[self.a + 0x10:self.a + 0x16] = bytes(f["effort"])
        if "item" in f:
            struct.pack_into("<H", d, self.a + 2, f["item"])
        if "friend" in f:
            d[self.a + 0xC] = f["friend"]
        if "moves" in f:
            struct.pack_into("<4H", d, self.b, *f["moves"])
        if "pp" in f:
            d[self.b + 8:self.b + 12] = bytes(f["pp"])
        if "ups" in f:
            d[self.b + 12:self.b + 16] = bytes(f["ups"])
        if "hp" in f:
            self.values[3] = f["hp"]
        if "status" in f:
            self.values[0] = f["status"]
        words = struct.unpack("<64H", d)
        self.sum = sum(words) & 0xFFFF
        self.nds.w16(self.at + 6, self.sum)
        self.nds.write(self.at + BLOCKS, struct.pack("<64H", *crypt(list(words), self.sum)))
        self.nds.write(self.at + VALUES, struct.pack("<50H", *crypt(self.values, self.pid)))


def hp_effort(n: int) -> list[int]:
    return [n, 0, 0, 0, 0, 0]


PICK = [(120, "a")]  # the first move of the list
# name: item, the members' fields before, the keys after the pick, the answer, 0x5EC's frame or None (not checked: 0),
# whether one is used, and the first member's fields after that differ. HP rises with its maximum where effort does.
CASES = {
    "oran": (155, [dict(hp=5)], [], 64, 5, True, dict(hp=15)),
    "sitrus": (158, [dict(hp=5)], [], 64, 5, True, None),
    "pecha": (151, [dict(status=8)], [], 65, 6, True, dict(status=0)),
    "lum with nothing to cure": (157, [{}], [], 105, None, False, {}),
    "persim": (156, [{}], [], 105, None, False, {}),
    "figy": (159, [dict(hp=5)], [], 105, None, False, {}),
    "HP Up": (45, [dict(effort=hp_effort(0), friend=70)], [], 75, 7, True, dict(effort=hp_effort(10), friend=75)),
    "HP Up at 95": (45, [dict(effort=hp_effort(95), friend=120)], [], 75, 7, True, None),
    "HP Up at 100": (45, [dict(effort=hp_effort(100), friend=120)], [], 105, None, False, {}),
    "HP Up, friendship 255": (45, [dict(effort=hp_effort(0), friend=255)], [], 75, 7, True, dict(effort=hp_effort(10))),
    "HP Up, Soothe Bell": (45, [dict(effort=hp_effort(0), friend=70, item=SOOTHE_BELL)], [], 75, 7, True,
                           dict(effort=hp_effort(10), friend=77)),
    "Protein at 508 in all": (46, [dict(effort=[0, 0, 254, 254, 0, 0], friend=210)], [], 75, 7, True,
                              dict(effort=[0, 2, 254, 254, 0, 0], friend=212)),
    "Iron at 510 in all": (47, [dict(effort=[0, 0, 0, 255, 255, 0], friend=70)], [], 105, None, False, {}),
    "Carbos": (48, [dict(effort=[0] * 6, friend=70)], [], 75, 7, True, dict(effort=[0, 0, 0, 10, 0, 0], friend=75)),
    "Calcium": (49, [dict(effort=[0] * 6, friend=70)], [], 75, 7, True, dict(effort=[0, 0, 0, 0, 10, 0], friend=75)),
    "Zinc": (52, [dict(effort=[0] * 6, friend=70)], [], 75, 7, True, dict(effort=[0, 0, 0, 0, 0, 10], friend=75)),
    "Pomeg at 50": (169, [dict(effort=hp_effort(50), friend=70)], [], 110, None, True,
                    dict(effort=hp_effort(40), friend=80)),
    "Pomeg at 5": (169, [dict(effort=hp_effort(5), friend=70)], [], 110, None, True,
                   dict(effort=hp_effort(0), friend=80)),
    "Pomeg at 150": (169, [dict(effort=hp_effort(150), friend=70)], [], 110, None, True,
                     dict(effort=hp_effort(100), friend=80)),
    "Pomeg at 0": (169, [dict(effort=hp_effort(0), friend=120)], [], 112, None, True, dict(friend=125)),
    "Pomeg at 50, friendship 255": (169, [dict(effort=hp_effort(50), friend=255)], [], 111, None, True,
                                    dict(effort=hp_effort(40))),
    "Pomeg at 0, friendship 255": (169, [dict(effort=hp_effort(0), friend=255)], [], 105, None, False, {}),
    "Energy Powder": (34, [dict(hp=5, friend=70)], [], 64, 5, True, None),
    "Energy Powder, friendship 3": (34, [dict(hp=5, friend=3)], [], 64, 5, True, None),
    "Energy Powder at full HP": (34, [dict(friend=70)], [], 105, None, False, {}),
    "Revival Herb": (37, [dict(hp=0, friend=210)], [], 70, 5, True, None),
    "Ether": (38, [dict(pp=[5, 40, 0, 0])], PICK, 69, 0, True, dict(pp=[15, 40, 0, 0])),
    "Ether at full PP": (38, [{}], PICK, 105, None, False, {}),
    "Max Ether": (39, [dict(pp=[5, 40, 0, 0])], PICK, 69, 0, True, dict(pp=[35, 40, 0, 0])),
    "Leppa": (154, [dict(pp=[0, 40, 0, 0])], PICK, 69, 0, True, dict(pp=[10, 40, 0, 0])),
    "Elixir": (40, [dict(pp=[5, 3, 0, 0])], [], 69, 0, True, dict(pp=[15, 13, 0, 0])),
    "Elixir at full PP": (40, [{}], [], 105, None, False, {}),
    "PP Up": (51, [{}], PICK, 72, 0, True, dict(pp=[42, 40, 0, 0], ups=[1, 0, 0, 0], friend=81)),
    "PP Up at 3 PP": (51, [dict(pp=[3, 40, 0, 0])], PICK, 72, 0, True,
                      dict(pp=[10, 40, 0, 0], ups=[1, 0, 0, 0], friend=81)),
    "PP Up, the third": (51, [dict(pp=[10, 40, 0, 0], ups=[2, 1, 0, 0])], PICK, 72, 0, True,
                         dict(pp=[17, 40, 0, 0], ups=[3, 1, 0, 0], friend=81)),
    "PP Up, a move of 5": (51, [dict(moves=[63, 33, 0, 0], pp=[2, 35, 0, 0])], PICK, 72, 0, True,
                           dict(pp=[3, 35, 0, 0], ups=[1, 0, 0, 0], friend=81)),
    "PP Up, a move of 1": (51, [dict(moves=[166, 33, 0, 0], pp=[1, 35, 0, 0])], PICK, 105, None, False, {}),
    "PP Up at 3": (51, [dict(ups=[3, 0, 0, 0])], PICK, 105, None, False, {}),
    "PP Max": (53, [dict(pp=[3, 40, 0, 0])], PICK, 72, 0, True, dict(pp=[24, 40, 0, 0], ups=[3, 0, 0, 0], friend=81)),
    "PP Max from 2": (53, [dict(moves=[15, 33, 0, 0], pp=[7, 35, 0, 0], ups=[2, 0, 0, 0])], PICK, 72, 0, True,
                      dict(pp=[13, 35, 0, 0], ups=[3, 0, 0, 0], friend=81)),
    "Max Ether with 2 ups": (39, [dict(pp=[3, 40, 0, 0], ups=[2, 0, 0, 0])], PICK, 69, 0, True,
                             dict(pp=[49, 40, 0, 0])),
    "Elixir with ups": (40, [dict(pp=[40, 45, 0, 0], ups=[3, 1, 0, 0])], [], 69, 0, True, dict(pp=[50, 48, 0, 0])),
    "Rare Candy": (50, [{}], [], 193, 0, True, None),
    "Sacred Ash": (44, [dict(hp=0), dict(hp=12), dict(hp=0)], [(200, "a"), (400, "a")], 70, 0, True, None),
    "Sacred Ash, none fainted": (44, [{}, dict(hp=12), {}], [], None, None, False, {}),
}


def tap(nds: Nds, key: str, wait: int) -> None:
    nds.hold(key)
    nds.run(2)
    nds.hold()
    nds.run(wait)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    log, frame = [], [0]
    nds.hook("exec", PLAY, lambda a, n: log.append((frame[0], "sound", nds.register("r0"))))
    for fetch in (FETCH, FETCH_INTO):
        nds.hook("exec", fetch, lambda a, n: log.append((frame[0], "entry", nds.register("r1"))))
    failed = 0
    for name in sys.argv[3:] or CASES:
        item, members, presses, answer, sound, used, changes = CASES[name]
        nds.load(sys.argv[2])
        pocket = MEDICINE if item < FIRST_BERRY else BERRIES
        nds.write(pocket, struct.pack("<HH", item, STOCK))
        nds.w16(OPTIONS, nds.u16(OPTIONS) & ~0xF | MID)
        one = nds.read(PARTY, ENTRY)
        for n in range(1, len(members)):
            nds.write(PARTY + ENTRY * n, one)
        nds.w32(PARTY - 4, len(members))
        for n, fields in enumerate(members):
            Member(nds, n).write(**fields)
        first = Member(nds, 0)
        before, known = first.shown(), struct.unpack_from("<4H", first.data, first.b)
        nds.run(10)
        for key, wait in (("x", 30), ("down", 12), ("a", 90)):
            tap(nds, key, wait)
        for _ in range(1 if pocket == MEDICINE else 4):
            tap(nds, "right", 30)
        tap(nds, "a", 40)
        if pocket == BERRIES:
            tap(nds, "down", 10)  # past CHECK TAG
        tap(nds, "a", 90)
        log.clear()
        keys = dict(presses)
        if item != SACRED_ASH:
            nds.hold("a")
        for f in range(1, max([0, *keys]) + 161):
            frame[0] = f
            if f in keys:
                nds.hold(keys[f])
            elif f == 3 or f - 2 in keys:
                nds.hold()
            nds.run(1)
        nds.hold()
        frame[0] = 0
        after = Member(nds, 0).shown()
        # The list of moves reads their names by the moves' numbers, of which some are answers' too.
        names = known if PICK[0] in presses else ()
        entries = [n for _, kind, n in log if kind == "entry" and n in ANSWERS and n not in names]
        sounds = [f for f, kind, n in log if kind == "sound" and n == HEALED]
        changed = {k: after[k] for k in before if after[k] != before[k]}
        # The answers' frames, and the item's, move by one with the frame the pick is read on.
        ok = (entries[:1] or [None])[0] == answer and (nds.u16(pocket + 2) == STOCK - used)
        ok = ok and (sound == 0 or not sounds if sound is None else sound == 0 or abs(sounds[0] - sound) <= 1)
        if changes is not None:
            ok = ok and {k: v for k, v in changed.items() if k != "hp" or k in changes} == changes
        failed += not ok
        print("\nok  " if ok else "\nFAIL", f"{name}: entry {entries[:1]}, 0x5EC at {sounds}, changed {changed}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
