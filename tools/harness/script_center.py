"""The Pokémon Center's commands, from the state `whiteout-center.dst` (made by the white-out runs: the player has just
woken in a Pokémon Center, zone 420, after a lost battle, one Pokémon at 0 HP, its first move at 33 of 35 PP). A is
pressed for 2 frames every 20, and the nurse's script (common script 2021) runs to its heal. Checked, each from a fresh
load:
- the frames 203, 204, 513, 410, 571, 94, 334 and 347 start at, and the party after 334: HP, PP and status restored;
- 203's mask 0x100, 0 and 1: the player's record +0x10 after the 204;
- 513, 410 and 347 with the script after their operands rewritten to cry the result: the zone (420, and 421 written
  to the live zone word 0x0227F430 first), the party's count (1, and 2 with member 0 copied to slot 1), badge 0 and 1
  with the badge byte (0x0227E232) 0, 1 and 2;
- 334 with member 0 poisoned, and with a second member at 5 HP with status 0x40: all restored;
- 571 with 1, 2 and 6 balls: the frame the 94 after it starts.
`scene` runs only what shows of the heal, each from a fresh load:
- the movement actions the 94s give the player and the nurse, and the frames they start;
- the machine's sounds (0x5FE a ball) and its end, by the frames since 571, with parties of 1, 2 and 6 and of three
  with an egg second (member 0 copied, the egg's bit set): what the script gives 571 leaves the egg out.
Docs: game-scripts.md, "A Pokémon Center's commands". About 2 min. usage: run.sh script_center.py ROM [scene]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

STATE = ROOT / ".harness/states/whiteout-center.dst"
BLOCK0 = 0x0227E1B0
PARTY, COUNT, BADGES, ZONE = BLOCK0 + 0xA0, BLOCK0 + 0x9C, BLOCK0 + 0x82, 0x0227F430
PLAY_SOUND, BALL_SOUND = 0x02005748, 0x5FE
EGG_HALF, EGG_BIT = 9, 1 << 14  # saves.md, Party entry: bit 30 of section B's word at +0x10
ORDERS = ["ABCD", "ABDC", "ACBD", "ACDB", "ADBC", "ADCB", "BACD", "BADC", "BCAD", "BCDA", "BDAC", "BDCA",
          "CABD", "CADB", "CBAD", "CBDA", "CDAB", "CDBA", "DABC", "DACB", "DBAC", "DBCA", "DCAB", "DCBA"]
COMMANDS = (203, 204, 513, 410, 571, 94, 334, 347)


def crypt(halves: list[int], seed: int) -> list[int]:
    """saves.md, Party entry: each u16 XORed with the high half of the LCG's next value."""
    out = []
    for h in halves:
        seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
        out.append(h ^ (seed >> 16))
    return out


def member(nds: Nds, i: int) -> tuple[int, list[int], int, int, int]:
    """Party member i: species, PP of its four moves, status, HP, max HP."""
    e = PARTY + 0xEC * i
    pid, _, check = struct.unpack("<IHH", nds.read(e, 8))
    sections = crypt(list(struct.unpack("<64H", nds.read(e + 8, 128))), check)
    battle = crypt(list(struct.unpack("<50H", nds.read(e + 0x88, 100))), pid)
    order = ORDERS[(pid >> 13 & 31) % 24]
    a, b = (sections[16 * order.index(k):16 * order.index(k) + 16] for k in "AB")
    pp = [b[4] & 0xFF, b[4] >> 8, b[5] & 0xFF, b[5] >> 8]
    return a[0], pp, battle[0] | battle[1] << 16, battle[3], battle[4]


def party(nds: Nds) -> list[tuple]:
    return [member(nds, i) for i in range(nds.u32(COUNT))]


def hurt(nds: Nds, i: int, hp=None, status=None) -> None:
    e = PARTY + 0xEC * i
    pid = nds.u32(e)
    battle = crypt(list(struct.unpack("<50H", nds.read(e + 0x88, 100))), pid)
    if status is not None:
        battle[0], battle[1] = status & 0xFFFF, status >> 16
    if hp is not None:
        battle[3] = hp
    nds.write(e + 0x88, struct.pack("<50H", *crypt(battle, pid)))


def two(nds: Nds) -> None:
    nds.write(PARTY + 0xEC, nds.read(PARTY, 0xEC))
    nds.write(COUNT, struct.pack("<I", 2))


def center(nds: Nds, at: int | None = None, patch: bytes | None = None, before=None, frames=900) -> tuple:
    """From the state: the frames each of COMMANDS starts at, in order, the first cry's argument, and the party at the
    end. At `at`'s start, `before(nds)` runs and `patch` is written over the script from its operands on."""
    nds.load(str(STATE))
    frame, starts, cries = [0], {}, []

    def on(command):
        def hit(addr, size):
            if command == at:
                if before:
                    before(nds)
                if patch is not None:
                    nds.write(nds.u32(nds.register("r0") + 8), patch)
            starts.setdefault(command, []).append(frame[0])
        return hit

    hooks = {sc.handler(nds, c): on(c) for c in COMMANDS}
    hooks[sc.CRY] = lambda a, n: cries.append(nds.register("r0"))
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for f in range(frames):
        frame[0] = f
        nds.hold("a") if f % 20 < 2 else nds.hold()
        nds.run(1)
        if cries or (at is None and 347 in starts):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return starts, cries[0] if cries else None, party(nds)


def after(starts: dict, command: int, other: int) -> int | None:
    """The first frame `command` starts at after `other` first does."""
    return next((f for f in starts.get(command, []) if other in starts and f > starts[other][0]), None)


def looked(nds: Nds, mask: int | None) -> int:
    """203's first mask replaced by `mask` (None: as found): the player's record +0x10 two frames after the 204."""
    nds.load(str(STATE))
    seen = []

    def on203(addr, size):
        if not seen and mask is not None:
            nds.write(nds.u32(nds.register("r0") + 8), words(mask))
        seen.append(1)

    nds.hook("exec", sc.handler(nds, 203), on203)
    for f in range(110):
        nds.hold("a") if f % 20 < 2 else nds.hold()
        nds.run(1)
    nds.hook("exec", sc.handler(nds, 203), None)
    return nds.u32(sc.PLAYER_RECORD + 0x10)


def lay(nds: Nds, eggs: tuple[bool, ...]) -> None:
    """The party becomes copies of member 0, eggs where `eggs` says."""
    whole = nds.read(PARTY, 0xEC)
    for i, egg in enumerate(eggs):
        entry = bytearray(whole)
        if egg:
            pid, _, check = struct.unpack_from("<IHH", entry, 0)
            halves = crypt(list(struct.unpack_from("<64H", entry, 8)), check)
            halves[16 * ORDERS[(pid >> 13 & 31) % 24].index("B") + EGG_HALF] |= EGG_BIT
            check = sum(halves) & 0xFFFF
            struct.pack_into("<H", entry, 6, check)
            struct.pack_into("<64H", entry, 8, *crypt(halves, check))
        nds.write(PARTY + 0xEC * i, bytes(entry))
    nds.w32(COUNT, len(eggs))


def heal(nds: Nds, before) -> dict:
    """The nurse's script to its end, `before(nds)` first: frames of 571 and what is seen (`main`, scene)."""
    nds.load(str(STATE))
    before(nds)
    now, seen = [0], {"moves": [], "sounds": [], 571: None, "end": None}

    def on94(a, n):
        p = nds.u32(nds.register("r0") + 8)
        who, off = struct.unpack("<Hi", nds.read(p, 6))
        seen["moves"].append((now[0], who, struct.unpack("<H", nds.read(p + 6 + off, 2))[0]))
        if seen[571] is not None and seen["end"] is None:
            seen["end"] = now[0] - seen[571]

    def on571(a, n):
        seen[571] = now[0]

    def on_sound(a, n):
        if seen[571] is not None and nds.register("r0") == BALL_SOUND:
            seen["sounds"].append(now[0] - seen[571])

    hooks = {sc.handler(nds, 94): on94, sc.handler(nds, 571): on571, PLAY_SOUND: on_sound}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for now[0] in range(1000):
        nds.hold(*(("a",) if now[0] % 20 < 2 else ()))
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return seen


def scene(nds: Nds, check) -> None:
    one = heal(nds, lambda n: lay(n, (False,)))
    check("the movements", [m[2] for m in one["moves"]] == [102, 2, 1, 104, 100], one["moves"])
    for eggs, balls in (((False,), 1), ((False,) * 2, 2), ((False,) * 6, 6), ((False, True, False), 2)):
        got = heal(nds, lambda n, e=eggs: lay(n, e))
        check(f"{len(eggs)} members, {sum(eggs)} eggs: {balls} balls",
              got["sounds"] == [4 + 34 * k for k in range(balls)] and got["end"] == 180 + 34 * balls, [got["sounds"], got["end"]])


def main() -> int:
    if not STATE.exists():
        print(f"{STATE} is missing: it is made by the white-out runs (battle.md, Losing)")
        return 1
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    if sys.argv[2:] == ["scene"]:
        scene(nds, check)
        return 1 if failed else 0
    starts, _, healed = center(nds)
    order = [starts.get(c, [None])[0] for c in COMMANDS if c != 94] + [after(starts, 94, 571)]
    check("the nurse's script as found", order == [95, 97, 313, 321, 321, 543, 544, 535]
          and healed == [(387, [35, 40, 0, 0], 0, 23, 23)], [order, healed])
    # 203 0x100 then 204: the player's look (+0x10) becomes 200; with 0 or 1 it stays.
    got = [looked(nds, m) for m in (None, 0, 1)]
    check("203 and 204 change the player's look", got == [200, 0, 0], got)
    end = words(76, 0x8004, 0, 2)
    got = [center(nds, 513, words(0x8004) + end)[1],
           center(nds, 513, words(0x8004) + end, lambda n: n.write(ZONE, struct.pack("<I", 421)))[1]]
    check("513 gives the zone", got == [420, 421], got)
    got = [center(nds, 410, words(0x8004) + end)[1], center(nds, 410, words(0x8004) + end, two)[1]]
    check("410 counts the party", got == [1, 2], got)
    got = [center(nds, 347, words(b, 0x8004) + end, lambda n, v=v: n.write(BADGES, bytes([v])))[1]
           for b, v in [(0, 0), (0, 1), (1, 1), (1, 2), (7, 0x80)]]
    check("347 tests a badge", got == [0, 1, 0, 1, 1], got)

    def both(n):
        two(n)
        hurt(n, 0, status=8)
        hurt(n, 1, hp=5, status=0x40)

    got = center(nds, 334, None, both)[2]
    check("334 heals the party", got == [(387, [35, 40, 0, 0], 0, 23, 23)] * 2, got)
    got = [center(nds, 571, words(n))[0] for n in (1, 2, 6)]
    check("571 waits 180 + 34 frames a ball", [after(s, 94, 571) - s[571][0] for s in got] == [214, 248, 384], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
