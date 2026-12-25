"""A roaming Pokémon's flight in battle (battle.md, A roamer's flight). From a step onto grass that meets a roamer
(encounter_roamer.py's `met`, Turtwig at level 5 leading, a roamer at level 30 with HP 60). At the AI's first draw for
its first choice a case writes speeds (+ 0x06), the lead's ability (+ 0x27) and first move, and the foe's condition
(+ 0x70) and status (+ 0x6C), and pins the battle's generator; then A is tapped for TURNS turns, each from one choice
to the next. Printed for each: the draws' return addresses, a `|` where an HP had changed. Checked: the turn it leaves
in (0x02246034 reached), whether the lead's Tackle hits, and that a choice to stay draws a fifth time, for the tie.
Prints numbers only. usage: run.sh battle_roamer.py ROM [CASE...]
"""
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
import encounter_date as date  # noqa: E402
import encounter_roamer as er  # noqa: E402
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

SPEED, MOVES, PP, ABILITY, HP, MAX_HP, STATUS, CONDITION = 0x06, 0x0C, 0x2C, 0x27, 0x4C, 0x50, 0x6C, 0x70
FOE = BATTLERS + BATTLER_SIZE
LEVEL, START_HP = 30, 60
FAST, SLOW, SEED = 200, 5, 0x5A17C3E9
TACKLE, MEAN_LOOK = 33, 212
SHADOW_TAG, ARENA_TRAP, NO_ABILITY = 23, 71, 0
HELD, BOUND, ASLEEP = 1 << 26, 3 << 13, 3   # Mean Look's bit, three turns bound; three turns of sleep
FETCH = 0x0200B1EC   # a text entry is read from a bank: r1 its number (view_battle_lines.py)
PICK, FLED = 929, 784   # entries of bank 368: read as the moves open, and as a wild Pokémon flees
CHOICE, TIE, CHOICE_DRAWS = 0x0221FC97, 0x0221FE13, 4   # the AI's draws as it chooses, by return address
LEAD_HP, TURNS, LONGEST = 999, 2, 250   # taps of A, 20 frames each
MESPRIT, CRESSELIA, MOLTRES = 0, 1, 3   # records


class Case(NamedTuple):
    record: int
    foe_first: bool
    gone: int                 # the turn it leaves in, 0 if it stays
    lead_moves: bool = False  # whether the lead's Tackle hits before that
    move: int = TACKLE
    ability: int = NO_ABILITY
    condition: int = 0
    status: int = 0
    run: bool = False         # Run is touched in place of A; at these speeds the slow lead's nearly always fails


CASES = {
    "faster": Case(MESPRIT, True, 1),
    "slower": Case(MESPRIT, False, 1, True),
    "mean-look": Case(MOLTRES, False, 0, move=MEAN_LOOK),
    "mean-look-late": Case(MOLTRES, True, 1, move=MEAN_LOOK),
    "held": Case(MOLTRES, True, 0, True, condition=HELD),
    "bound": Case(MOLTRES, True, 0, True, condition=BOUND),
    "shadow-tag": Case(MESPRIT, True, 0, True, ability=SHADOW_TAG),
    "arena-trap-levitate": Case(CRESSELIA, True, 1, ability=ARENA_TRAP),
    "arena-trap-flying": Case(MOLTRES, True, 0, True, ability=ARENA_TRAP),
    "asleep": Case(MOLTRES, True, 1, status=ASLEEP),
    "run-fails": Case(MOLTRES, True, 1, run=True),
}


def play(nds: Nds, name: str, case: Case, grass, quiet: bool = False) -> bool:
    easy, yes = (0, 5 * 656), (er.HALF, 0x10000)

    def meet(n: Nds) -> None:
        er.met(n, grass, {case.record: (0, LEVEL)}, 0, er.meet_seed([easy, easy, yes]), START_HP)

    nds.checkpoint(f"roamer-choice-{case.record}", meet, date.STATES / "grass-jit.dst", LEVEL, START_HP)
    turns: list[list[str]] = []
    seen = {"over": False, "hp": (LEAD_HP, START_HP), "hits": 0, "pinning": False, "picked": False}

    def write_case() -> None:
        nds.w16(BATTLERS + SPEED, SLOW if case.foe_first else FAST)
        nds.w16(FOE + SPEED, FAST if case.foe_first else SLOW)
        nds.write(BATTLERS + ABILITY, bytes([case.ability]))
        nds.w16(BATTLERS + MOVES, case.move)
        nds.write(BATTLERS + PP, bytes([40]))
        nds.w16(BATTLERS + HP, LEAD_HP)
        nds.w16(BATTLERS + MAX_HP, LEAD_HP)   # so a hit does not cut the HP to the real one
        nds.w32(FOE + CONDITION, nds.u32(FOE + CONDITION) | case.condition)
        nds.w32(FOE + STATUS, case.status)

    def drew(addr, size):
        if seen["over"] or seen["pinning"]:
            return
        lr = nds.register("r14")
        if lr == CHOICE and (not turns or len(turns[-1]) >= CHOICE_DRAWS):
            if not turns:
                seen["pinning"] = True   # this write runs the hook too
                write_case()
                nds.w32(BATTLE_RNG, SEED)
                seen["pinning"] = False
            turns.append([])
        if not turns:
            return
        now = nds.u16(BATTLERS + HP), nds.u16(FOE + HP)
        if now != seen["hp"]:
            turns[-1].append("|")
            seen["hits"] += now[1] < seen["hp"][1]
            seen["hp"] = now
        turns[-1].append(f"{lr:x}")

    def over(addr, size):
        if not seen["over"]:
            lines.append((nds.frame - lines[0][0] if lines else 0, "over"))
        seen["over"] = True

    lines: list[tuple] = []  # the battle's texts read in the last turn: the frame, then from it, and the entry

    def fetched(addr, size):
        if turns and not seen["over"]:
            lines.append((nds.frame, nds.register("r1")))

    nds.hook("write", BATTLE_RNG, drew, size=4)
    nds.hook("exec", er.AFTER_BATTLE, over)
    nds.hook("exec", FETCH, fetched)
    for _ in range(LONGEST):
        if case.run and turns:
            nds.touch(*er.RUN_BUTTON)
            nds.run(4)
            nds.touch(None)
            nds.run(16)
        elif quiet and any(entry == PICK for _, entry in lines):
            if not seen["picked"]:
                seen["picked"] = True
                nds.press("a", frames=4, release=16)
            nds.run(20)
        else:
            nds.press("a", frames=4, release=16)
        if seen["over"] or len(turns) > TURNS:
            break
    nds.hook("write", BATTLE_RNG, None, size=4)
    nds.hook("exec", er.AFTER_BATTLE, None)
    nds.hook("exec", FETCH, None)
    print(f"  {name} lines{' with no key' if quiet else ''}: {lines}", flush=True)
    played = turns[:TURNS]
    for k, turn in enumerate(played):
        print(f"  {name} turn {k + 1}: draws {len([d for d in turn if d != '|'])}: {' '.join(turn)}", flush=True)
    gone = len(played) if seen["over"] else 0
    full = seen["over"] or len(turns) > TURNS
    # A choice that stays draws once more, for the tie.
    chose = [turn[CHOICE_DRAWS:CHOICE_DRAWS + 1] == [f"{TIE:x}"] for turn in played]
    want = [not case.gone and not (k == 0 and case.move == MEAN_LOOK) for k in range(len(played))]
    ok = full and gone == case.gone and chose == want and (seen["hits"] > 0) == case.lead_moves
    print(f"{'ok' if ok else 'FAILED'}: {name}: wants gone in {case.gone}, lead's hit {case.lead_moves}, stays {want}: "
          f"gone in {gone}, hits {seen['hits']}, stays {chose}, played out {full}", flush=True)
    return ok


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(date.STATES / "grass-jit.dst")
    grass = (nds.u32(date.BLOCK0 + date.ZONE_AT), *date.tile(nds))
    if sys.argv[2:] == ["quiet"]:   # the lines read as it leaves, with no key pressed after the turn's choice
        return sum(not play(nds, name, CASES[name], grass, True) for name in ("faster", "slower"))
    names = sys.argv[2:] or list(CASES)
    failed = sum(not play(nds, name, CASES[name], grass) for name in names)
    print(f"{failed} failed", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
