"""Field moves used from the party menu (field-movement.md, From the party menu). From `grass-jit.dst` (Route 201,
zone 342, tile (115, 854), plain ground, no badge), party member 0's moves are rewritten to one field move and Tackle,
then X, A (the party), A (the member), down and A (the field move, the menu's second row). The menu's check routine (the
explainer named them, by move) is hooked at its start; its result is r0 at its return address. A frame number counts
from the first frame of the A that picks the move. The location record is the zone word's (0x0227F430: zone, warp,
x, z, facing as u32), the escape location its +0x50, the heal point its +0x68 (u16), the weather word its +0x66.
Checked, each from a fresh load:
- the check's result by move: Fly 2 and Defog 2 (no badge), Flash 1, Teleport 0, Dig 1, Sweet Scent 0; with every
  badge Fly 0 and Defog 1; with every badge and the weather word 14, Defog 0; with the word 16, Flash 0; with flag 0x961
  Teleport 3; with the zone header's +0x16 bit 15 cleared, or its map type (bits 0-6) 1, Teleport 1; with map type 3
  and bit 14, Dig 0, and without bit 14, Dig 1 (the header changed in the RAM copy of the zone table);
- Teleport: the location becomes heal point 1's outside spot (411, 116, 886, facing 1) on frame 405; with +0x68 2, heal
  point 2's (418, 177, 843). The player spins; the facing is down (1) once it stops, and left held from 10 frames after
  the warp first turns the player on frame 703 (the facing changes the frame after the turn is decided: 702);
- Dig, with map type 3 and bit 14: the location becomes the escape location (411, 105, 876, facing 0) on frame 406;
  the spin ends facing down, and left held first turns the player on frame 705;
- Sweet Scent on (116, 854), grass, with the generator pinned after the menu to five values: the encounter slot is drawn
  on frame 320 every time; on (115, 854) none is drawn in 420 frames, and the running script's number (the event's
  environment + 0xA, script-commands/200-299.md, Command 228) is 2028;
- Flash with the word 16 and Defog with every badge and 14, A pressed every 30 frames: scripts 10015 and 10014 start,
  and the word is 0 after 600 frames;
- from the house state of script_commands.py: 190 to Pokémon Center zone 420 makes +0x68 2; walking up from (106, 886)
  and (116, 876) of zone 411 (outdoors) through its doors makes the escape location (411, -1, x, 886 or 876, 0), the tile
  walked from; 190 from the house to zone 411 leaves it as it was.
About 6 min. usage: run.sh field_party_use.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from battle_wild import FIELD as LCG  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LOCATION, PARTY, BADGES = 0x0227F430, 0x0227E250, 0x0227E232
ESCAPE, WEATHER, HEAL = LOCATION + 0x50, LOCATION + 0x66, LOCATION + 0x68
ZONES, ROUTE = 0x020E601C, 342
SLOT_LR = 0x0224190B  # battle_wild.py: the draw that picks the encounter slot
START_SCRIPT = 0x0203E918  # the explainer's: starts a field script, its number in r1
NUMBER = sc.ENVIRONMENT + 0xA  # the running event's script number (script-commands/200-299.md, Command 228)
# Move number and the party menu's check routine.
MOVES = {"fly": (19, 0x02070950), "defog": (432, 0x02070B98), "flash": (148, 0x02070E5C),
         "teleport": (100, 0x02070EEC), "dig": (91, 0x02070FCC), "scent": (230, 0x020710A4)}
MENU = [("x", 40), ("a", 90), ("a", 40), ("down", 10)]


def location(nds: Nds, at: int = LOCATION) -> tuple:
    return struct.unpack("<5i", nds.read(at, 20))


def header(nds: Nds) -> int:
    return nds.u16(ZONES + 24 * ROUTE + 0x16)


def used(nds: Nds, name: str, setup=lambda: None, frames=600, seed=None, walk=False, taps=False, hold_after=None):
    """Uses the field move `name`: the check's results, the frame the location changes and to what, the frames the
    slot is drawn on, the scripts started, the player's facing by frame (with `hold_after` held from 10 frames after
    the location changes), the weather."""
    move, check = MOVES[name]
    nds.load(str(ROOT / ".harness/states/grass-jit.dst"))
    if walk:  # one tile right onto the grass, with a seed whose step meets nothing (battle_wild.py)
        nds.pin_rng(0x12345678)
        nds.hold("right")
        nds.run(17)
        nds.hold()
        nds.run(20)
    entry = nds.read(PARTY, bt.ENTRY)
    pid, _, check_sum = struct.unpack_from("<IHH", entry)
    sections = bt.crypt(list(struct.unpack_from("<64H", entry, 8)), check_sum)
    species = sections[16 * bt.ORDERS[(pid >> 13 & 31) % 24].index("A")]
    nds.write(PARTY, bt.edited(entry, species, (move, 33)))
    setup()
    results, slots, scripts = [], [], []

    def returned(addr, size):
        results.append(nds.register("r0"))

    def entered(addr, size):
        nds.hook("exec", nds.register("r14") & ~1, returned)

    nds.hook("exec", check, entered)
    nds.hook("write", LCG, lambda a, s: slots.append(1) if nds.register("r14") == SLOT_LR else None, size=4)
    nds.hook("exec", START_SCRIPT, lambda a, s: scripts.append(nds.register("r1")))
    for key, wait in MENU:
        nds.press(key)
        nds.run(wait)
    if seed is not None:
        nds.pin_rng(seed)
    before = location(nds)
    moved, drawn, facings = None, [], []
    for f in range(frames):
        if taps and f % 30 < 2:
            nds.hold("a")
        elif f < 4:
            nds.hold("a")
        elif moved is None or not hold_after:
            nds.hold()
        nds.run(1)
        drawn += [f + 1] * len(slots)
        slots.clear()
        if moved is None and location(nds) != before:
            moved = (f + 1, location(nds))
        elif moved and hold_after and f + 1 == moved[0] + 10:
            nds.hold(hold_after)
        facings.append(nds.u32(sc.PLAYER))
    nds.hold()
    for kind, addr in (("exec", check), ("exec", START_SCRIPT)):
        nds.hook(kind, addr, None)
    nds.hook("write", LCG, None, size=4)
    return results, moved, drawn, scripts, facings, nds.u16(WEATHER)


def warped(nds: Nds, zone: int, x: int, z: int, keys: str | None) -> tuple:
    """From the house state, 190 to the tile, then the keys: the escape location and the heal point."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done = []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, zone, 0, x, z, 0) + words(2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(250)
    nds.hook("exec", sc.handler(nds, 73), None)
    if keys:
        sc.keys(nds, keys)
        nds.run(200)
    return location(nds, ESCAPE), nds.u16(HEAL)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    results = []

    def check(name, got, want):
        results.append(got == want)
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)

    def head(value):
        return lambda: nds.w16(ZONES + 24 * ROUTE + 0x16, value(header(nds)))

    def all_badges():
        nds.write(BADGES, b"\xff")

    def flag(n):
        a = sc.BLOCK + 0x240 + n // 8
        nds.write(a, bytes([nds.u8(a) | 1 << n % 8]))

    for name, want in (("fly", 2), ("defog", 2), ("flash", 1), ("teleport", 0), ("dig", 1), ("scent", 0)):
        check(f"{name}'s check", used(nds, name, frames=60)[0], [want])
    check("fly's check, badges", used(nds, "fly", all_badges, frames=60)[0], [0])
    check("defog's check, badges", used(nds, "defog", all_badges, frames=60)[0], [1])
    check("teleport's check, 0x961", used(nds, "teleport", lambda: flag(0x961), frames=60)[0], [3])
    check("teleport's check, no bit 15", used(nds, "teleport", head(lambda h: h & ~0x8000), frames=60)[0], [1])
    check("teleport's check, type 1", used(nds, "teleport", head(lambda h: h & ~0x7F | 1), frames=60)[0], [1])
    check("dig's check, type 3 without bit 14", used(nds, "dig", head(lambda h: (h & ~0x7F | 3) & ~0x4000),
                                                     frames=60)[0], [1])

    def spun(name, setup=lambda: None):
        """The use's check, warp, the facing as the spin ends, and the first frame left held changes the facing."""
        r, moved, _, _, still, _ = used(nds, name, setup, frames=800)
        _, _, _, _, held, _ = used(nds, name, setup, frames=800, hold_after="left")
        first = next(f for f in range(800) if held[f] != still[f])
        return r, moved, still[first - 1], first + 1

    check("teleport", spun("teleport"), ([0], (405, (411, -1, 116, 886, 1)), 1, 703))
    r, moved, *_ = used(nds, "teleport", lambda: nds.w16(HEAL, 2))
    check("teleport, heal point 2", moved, (405, (418, -1, 177, 843, 1)))
    check("dig", spun("dig", head(lambda h: h & ~0x7F | 3 | 0x4000)), ([0], (406, (411, -1, 105, 876, 0)), 1, 705))

    for seed in (0, 0x12345678, 0xFFFFFFFF, 0x9ABCDEF0, 0x00010000):
        check(f"sweet scent on grass, seed {seed:08x}", used(nds, "scent", seed=seed, walk=True)[2], [320])
    _, _, slots, _, _, _ = used(nds, "scent", frames=420)
    check("sweet scent off grass", (slots, nds.u16(NUMBER)), ([], 2028))

    _, _, _, scripts, _, weather = used(nds, "flash", lambda: nds.w16(WEATHER, 16), taps=True)
    check("flash in the dark", (10015 in scripts, weather), (True, 0))
    _, _, _, scripts, _, weather = used(nds, "defog", lambda: (all_badges(), nds.w16(WEATHER, 14)), taps=True)
    check("defog in fog", (10014 in scripts, weather), (True, 0))

    check("190 into a Pokémon Center", warped(nds, 420, 8, 10, None)[1], 2)
    check("a door from (106, 886)", warped(nds, 411, 106, 886, "up:40,none:10")[0], (411, -1, 106, 886, 0))
    check("a door from (116, 876)", warped(nds, 411, 116, 876, "up:40,none:10")[0], (411, -1, 116, 876, 0))
    check("190 from the house to zone 411", warped(nds, 411, 106, 886, None)[0], (411, -1, 105, 876, 0))
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
