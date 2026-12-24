"""738's scratch cards (script-commands/700-799.md, Commands 738, 739 and 740): as the test-bed script's 73 starts, the
script after 73 becomes 738, 740 for each card, 739 and a cry. The pen picks a card three times, then on each card
rubs three spots until they count, each card's three chosen by CASES. Checked:
- the rule in `card` gives each card's nine symbols and four prizes from the LCRNG's state, with the game's number of
  draws, all in one frame, and nothing else on the screen draws;
- a spot counts at the pass where 380 of its 500 marks are first set;
- a card wins when its three spots match, a wild for any, and 740 gives the winning symbol's prize and 1 of item 92 or
  3 of another; a card that loses gives 0 and 0.
Prints each state's passes and frames. About 1 min. usage: run.sh menu_scratch_cards.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

CARDS, GET, FREE, CRY, SCRIPT_CRY = 738, 740, 739, 76, 1
KEPT = 0x4000  # variables: each card's item and count
MAIN, STEP, LCRNG, SOUND = 0x021D0E34, 0x0201D2E8, 0x021BFB14, 0x02005748
STATES = {0x021D0F7C: 0, 0x021D0FC8: 1, 0x021D10B8: 2, 0x021D116C: 3, 0x021D1284: 4, 0x021D1508: 5, 0x021D1980: 6,
          0x021D1A88: 7}
SPOTS, PRIZES, SHOWN, MARKS = 0x360, 0x36A, 0x3A9, 0x402  # in the work block
ITEMS, ITEM_COUNT, SPECIAL, SPECIAL_COUNT, COUNT = 0x021D37E4, 23, 92, 1, 3
WILD, EMPTY, SYMBOLS, NINE = 4, 0xFF, 4, 9
AREAS_X, AREAS_Y, AREA, NEEDED, MAP_W = (42, 117, 189), (27, 74, 120), (25, 20), 380, 240
SHOWN_SOUND = 0x5E2
PICKS = [(40, 95), (112, 95), (112, 95)]  # the second and third the same place
FRAMES = 6000


def card(state: int, items: list) -> tuple:
    """The rule: the symbols, the prizes, the draws made and the generator's state after them."""
    draws = 0

    def draw(n):
        nonlocal state, draws
        state = (state * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
        draws += 1
        return (state >> 16) % n
    spots = [EMPTY] * NINE
    while spots.count(WILD) < 2:
        at = draw(NINE)
        if spots[at] == EMPTY:
            spots[at] = WILD
    first = draw(SYMBOLS)
    for symbol in (0, 0, 0, 1, 1, 2, 2, 3, 3):
        for _ in range(30):
            at = draw(NINE)
            if spots[at] == EMPTY:
                break
        else:
            at = spots.index(EMPTY) if EMPTY in spots else None
        if at is not None:
            spots[at] = (first + symbol) % SYMBOLS
    special = draw(SYMBOLS)
    prizes = [SPECIAL if row == special else 0 for row in range(SYMBOLS)]
    for row in range(SYMBOLS):
        while row != special:
            item = items[draw(ITEM_COUNT)]
            if item not in prizes[:row]:
                prizes[row] = item
                break
    return spots, prizes, draws, state


def result(spots: list, prizes: list, order: list) -> tuple:
    three = [spots[s] for s in order]
    plain = [s for s in three if s != WILD]
    if len(set(plain)) != 1:
        return 0, 0
    item = prizes[plain[0]]
    return item, SPECIAL_COUNT if item == SPECIAL else COUNT


def chosen(spots: list, case: str) -> list:
    """Three spots that win with a wild, win without, or lose."""
    plain = [s for s in spots if s != WILD]
    three = next(s for s in range(SYMBOLS) if plain.count(s) == 3)
    same = [i for i, s in enumerate(spots) if s == three]
    if case == "wild":
        return [spots.index(WILD), *same[:2]]
    if case == "three":
        return same
    return [same[0], *[next(i for i, s in enumerate(spots) if s == o) for o in sorted(set(plain) - {three})]]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, passes, done, end = [0], [0], [], []
    log, draws, shown, work = [], [], [], [0]
    failed = 0

    def on73(addr, size):
        if not done:
            done.append(1)
            gets = b"".join(words(GET, k, KEPT + 2 * k, KEPT + 2 * k + 1) for k in range(3))
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(CARDS) + gets + words(FREE, CRY, SCRIPT_CRY, 0, 2))

    def on_main(addr, size):
        passes[0] += 1

    def on_state(addr, size):
        if not log and STATES[addr] != 0:
            return  # other code at these addresses, before the overlay is in
        work[0] = nds.register("r0")
        if not log or log[-1][0] != STATES[addr]:
            log.append((STATES[addr], frame[0], passes[0]))

    def on_draw(addr, size):
        draws.append((frame[0], nds.u32(LCRNG)))

    def on_sound(addr, size):
        if nds.register("r0") == SHOWN_SOUND:
            shown.append(frame[0])

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", MAIN, on_main)
    for address in STATES:
        nds.hook("exec", address, on_state)
    nds.hook("exec", STEP, on_draw)
    nds.hook("exec", SOUND, on_sound)
    nds.hook("exec", sc.CRY, lambda a, s: end.append(frame[0]) if nds.register("r0") == SCRIPT_CRY else None)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    cases, picks, cards, order, before, rub = ["wild", "three", "lose"], 0, [], [], 0, 0
    for f in range(FRAMES):
        frame[0] = f
        nds.touch(None)
        state = log[-1][0] if log else None
        if state == 2 and f - log[-1][1] >= 20 and picks < 3 and f % 4 < 2:
            nds.touch(*PICKS[picks])
        if state == 3 and log[-2][0] == 2 and picks < 3 and len([s for s in log if s[0] == 3]) > picks:
            picks += 1
        if state == 5 and f - log[-1][1] > 80:
            at = work[0]
            n = nds.u8(at + SHOWN)
            if len(cards) < len([s for s in log if s[0] == 5]):
                spots = list(nds.read(at + SPOTS, NINE))
                prizes = list(struct.unpack("<4H", bytes(nds.read(at + PRIZES, 8))))
                items = list(struct.unpack(f"<{ITEM_COUNT}H", bytes(nds.read(ITEMS, 2 * ITEM_COUNT))))
                mine = [d for d in draws if d[0] >= before]
                want = card(mine[0][1], items)
                same = (want[0] == spots and want[1] == prizes and want[2] == len(mine)
                        and len({d[0] for d in mine}) == 1)
                failed += not same
                print(f"{'ok  ' if same else 'FAIL'} card {len(cards)}: symbols {spots}, prizes {prizes}, "
                      f"{len(mine)} draws in frame {mine[0][0]} (rule {want[2]}), "
                      f"LCRNG {mine[0][1]:#010x} to {want[3]:#010x}", flush=True)
                order = chosen(spots, cases[len(cards)])
                cards.append((spots, prizes, order))
                before, rub = f, 0
            if n < 3 and rub is not None:
                spot = order[n]
                left, top = AREAS_X[spot % 3], AREAS_Y[spot // 3]
                nds.touch(left + rub * 3 % (AREA[0] - 1), top + 2 + (rub * 3 // (AREA[0] - 1)) * 5 % AREA[1])
                rub += 1
                marks = sum(sum(nds.read(at + MARKS + (top + y) * MAP_W + left, AREA[0])) for y in range(AREA[1]))
        nds.run(1, render=0)
        if state == 5 and cards and n < 3 and nds.u8(work[0] + SHOWN) > n:
            after = sum(sum(nds.read(work[0] + MARKS + (top + y) * MAP_W + left, AREA[0])) for y in range(AREA[1]))
            good = marks < NEEDED <= after
            failed += not good
            print(f"{'ok  ' if good else 'FAIL'} spot {spot} counts at frame {f}: {marks} marks before, {after} after",
                  flush=True)
            rub = 0
        if end:
            break
    if not end:
        print(f"FAIL the screen did not close in {FRAMES} frames; states {log}")
        return 1
    for k, (spots, prizes, order) in enumerate(cards):
        got = tuple(nds.u16(sc.variable(KEPT + 2 * k + i)) for i in range(2))
        want = result(spots, prizes, order)
        failed += got != want
        print(f"{'ok  ' if got == want else 'FAIL'} card {k}, spots {order}: 740 gives {got}, the rule {want}")
    late = [d for d in draws if d[0] > before]
    failed += bool(late)
    print(f"{'ok  ' if not late else 'FAIL'} no draw after the last card's")
    for (state, f, p), (_, g, q) in zip(log, [*log[1:], (None, end[0], passes[0])]):
        print(f"state {state} from frame {f}: {g - f} frames, {q - p} passes")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
