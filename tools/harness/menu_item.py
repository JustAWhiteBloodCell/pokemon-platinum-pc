#!/usr/bin/env python3
"""What ITEM in a member's menu does in the game (docs/design/field-menus.md, A member's item): GIVE and TAKE.
From grass-jit.dst with a party of three (Turtwig with nothing, Starly with item 76, Bidoof with a letter) and items 79
and 76 in the bag, X and A open the party screen; then CASE's keys. Prints each key's sounds, texts and changes of the
held items and the bag's first three places by frame, and writes pictures to OUT (never in the repository). CASE:
take   TAKE from a member with nothing, B on the window, and TAKE from one that holds an item
full   TAKE with 999 of the item in the bag
give   GIVE to a member with nothing
swap   GIVE to a member that holds an item, answered YES
key    GIVE with a key item picked
mail   a letter: READ, TAKE, and to the PC
lost   a letter: TAKE, not to the PC, and the letter lost

Each case checks what the engine is built on, and exits 1 where the game does otherwise. About 60 s without the JIT.
usage: run.sh tools/harness/menu_item.py ROM OUT CASE
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import battle_turns as bt
import evolution_battle as eb
from nds import Nds
from ndsfs import Rom

PRINT_LINE, PLAY_SOUND = (0x0200B1EC, 0x0200B1B8), 0x02005748  # a bank's entry in r1, a sound in r0
FIRST_ITEMS, KEY_ITEMS = 0x0227E7E0, 0x0227EA74                # the bag's pockets in this state, (item, count) pairs
OPTIONS, TEXT_MID = 0x0227E214, 1                              # the options' word; a text speed that A can end
HELD, OTHER, LETTER, BICYCLE, LAST_ITEM = 76, 79, 138, 450, 467
FULL = 999
# The texts each case must show, in order (bank 453; 46 of the bag's bank 7), and the held items at its end.
EXPECTED = {
    "take": ([38, 81, 38, 38, 82], (0, 0, LETTER)),
    "full": ([38, 83], (0, HELD, LETTER)),
    "give": ([38, 118], (OTHER, HELD, LETTER)),
    "swap": ([38, 78, 84], (0, OTHER, LETTER)),
    "key": ([38, 46], (0, HELD, LETTER)),
    "mail": ([39, 39, 43, 46], (0, HELD, 0)),
    "lost": ([39, 43, 47, 51], (0, HELD, 0)),
}


class Play:
    def __init__(self, rom_path: str, out: Path):
        out.mkdir(parents=True, exist_ok=True)
        rom, self.out = Rom(Path(rom_path).read_bytes()), out
        n = self.n = Nds(rom_path, rtc=(2026, 1, 1, 12, 5, 0), jit=False)
        n.load(bt.STATES / "grass-jit.dst")
        party, entry = eb.PARTY, eb.ENTRY
        for i in (1, 2):
            n.write(party + entry * i, n.read(party, entry))
        n.write(party - 4, bytes([3]))
        eb.member(n, party, eb.Case(387, 13, 387, moves=(33, 15, 148, 45)), rom, 387, (30, 36))
        second = eb.Case(396, 9, 396, personality=0x10055, moves=(33, 45), item=HELD)
        eb.member(n, party + entry, second, rom, 396, (9, 25))
        third = eb.Case(399, 21, 399, personality=0x200AA, item=LETTER)
        eb.member(n, party + 2 * entry, third, rom, 399, (20, 50))
        self.count(5)
        n.w16(OPTIONS, n.u16(OPTIONS) & ~0xF | TEXT_MID)
        n.run(10)
        self.frame, self.log, self.texts, self.seen = 0, [], [], (0, HELD, LETTER)
        for at in PRINT_LINE:
            n.hook("exec", at, lambda a, s: self.text(n.register("r1")))
        n.hook("exec", PLAY_SOUND, lambda a, s: self.log.append((self.frame, "sound", hex(n.register("r0")))))

    def count(self, held: int) -> None:
        self.n.write(FIRST_ITEMS, struct.pack("<HHHHHH", OTHER, 15, HELD, held, 0, 0))

    def text(self, entry: int) -> None:
        self.log.append((self.frame, "text", entry))
        self.texts.append(entry)

    def held(self) -> tuple:
        blocks = [eb.decoded(self.n, eb.PARTY + eb.ENTRY * i)[2]["A"] for i in range(3)]
        now = tuple(struct.unpack_from("<H", block, 2)[0] for block in blocks)
        if max(now) <= LAST_ITEM:  # else the game has the entry decoded in place
            self.seen = now
        return self.seen, struct.unpack("<6H", self.n.read(FIRST_ITEMS, 12))

    def go(self, key: str, wait: int, name: str = "") -> None:
        self.log.append((self.frame, "key", key))
        before = self.held()
        self.n.hold(key)
        for f in range(wait):
            if f == 2:
                self.n.hold()
            self.n.run(1, render=1 if name and f + 1 == wait else 0)
            self.frame += 1
            now = self.held()
            if now != before:
                self.log.append((self.frame, "held", *now))
                before = now
        if name:
            (self.out / f"{name}.ppm").write_bytes(b"P6 256 192 255\n" + bytes(self.n.screens()[:256 * 192 * 3]))
        for line in self.log:
            print(*line)
        self.log.clear()

    def item(self) -> None:  # the cursor's member's menu, then ITEM or MAIL, above CANCEL
        self.go("a", 40)
        self.go("up", 10)
        self.go("up", 10)
        self.go("a", 40, "item")

    def run(self, case: str) -> None:
        go = self.go
        go("x", 30)
        go("a", 90)
        self.texts.clear()
        if case == "take":
            self.item()
            go("down", 10)
            go("a", 200, "take-none")
            go("a", 40)
            go("right", 20)
            self.item()
            go("b", 40, "gave-up")
            self.item()
            go("down", 10)
            go("a", 200, "take")
            go("b", 40, "after-take")
        elif case == "full":
            self.count(FULL)
            go("right", 20)
            self.item()
            go("down", 10)
            go("a", 200, "take-full")
        elif case == "give":
            self.item()
            go("a", 150, "give-bag")
            go("a", 260, "give")
            go("a", 60, "after-give")
        elif case == "swap":
            go("right", 20)
            self.item()
            go("a", 150)
            go("a", 310, "swap-question")
            go("a", 250, "swap-answers")
            go("a", 250, "swapped")
            go("a", 60, "after-swap")
        elif case == "key":
            self.n.write(KEY_ITEMS, struct.pack("<HH", BICYCLE, 1))
            go("right", 20)
            self.item()
            go("a", 150)
            go("left", 40)
            go("a", 150, "key-item")
            go("a", 100, "after-key-item")
        else:
            go("down", 20)
            self.item()
            if case == "mail":
                go("a", 200, "letter")
                go("b", 150, "after-letter")
                self.item()
            go("down", 10)
            go("a", 200, "take-letter")
            if case == "mail":
                go("a", 250, "to-the-pc")
            else:
                go("b", 250)
                go("a", 100, "lose-it")  # its second page, then YES and NO
                go("a", 250, "lost")


def main() -> int:
    if len(sys.argv) != 4 or sys.argv[3] not in EXPECTED:
        print(__doc__)
        return 2
    case = sys.argv[3]
    play = Play(sys.argv[1], Path(sys.argv[2]))
    play.run(case)
    held = play.held()
    play.n.close()
    texts, items = EXPECTED[case]
    # The other lines on the way: the members' prompts, the menus' words and the bag's own.
    rest = iter(play.texts)
    right = all(text in rest for text in texts) and held[0] == items
    verdict = "as built" if right else "OTHERWISE"
    print(f"menu_item {case}: {verdict}: held {held[0]}, bag {held[1]}, texts {play.texts}")
    return 0 if right else 1


if __name__ == "__main__":
    sys.exit(main())
