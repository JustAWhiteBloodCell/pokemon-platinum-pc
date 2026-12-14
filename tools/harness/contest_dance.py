"""The Dance (design/contest.md, Dance; re/contest.md, C7-C9): a Normal cool contest in mode 1 (dressing, Visual, Dance,
results), Turtwig given to the empty party; A is pressed for 8 frames in every 64. The state is saved as the Dance's
main (0x0223DDD4, r0 the process, the app at +0x1C) first runs. As each round's seeds are drawn (0x0223EBB0) the
app's slot (+0xB04), round length (+0xB08) and lead step count (+0xB1A) are read; the grader (0x0224DD90) is passed
the thresholds (r1, at the dancer's +0x44); each judged step is read as it is queued (0x0224D6B0, r1 its 10-byte record: time,
entrant, direction, grade, value, beat, lead or backup); each round's lead plan is read (EXPECTED_LEADS). Checked
against what tests/contest_dance_test.cpp replays: the first two passes' 24 steps, the four lead plans and the backups' generator words.
About 5 min. usage: run.sh contest_dance.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import contest_stage as cs  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

DANCE_MAIN, ROUND_SEEDS, GRADER, QUEUE, LEAD = 0x0223DDD4, 0x0223EBB0, 0x0224DD90, 0x0224D6B0, 0x0224E990
GENERATOR, SKILL, FRAMES, DIRECTIONS = 0x30, 0x39, 0x00, 0x20
APP_AT, SLOT, ROUND_FRAMES, LEAD_STEPS = 0x1C, 0xB04, 0xB08, 0xB1A
# song 0's bytes +8..+B (its +4..+7 are 2, 3, 4, 4)
THRESHOLDS = (2, 2, 3, 3)
SAVED = ROOT / ".harness" / "states" / "contest-dance.dst"
MODE_DANCE = 1
ROUNDS = 2
# (time, entrant, direction, grade, value, beat, lead) for the first two rounds' judged steps
EXPECTED = [
    (17, 3, 2, 0, 0, 2, True), (31, 3, 2, 0, 0, 4, True), (63, 3, 3, 1, 2, 8, True),
    (130, 2, 2, 2, 4, 17, False), (133, 0, 4, 2, 4, 18, False), (138, 1, 2, 1, 2, 18, False),
    (149, 2, 2, 0, 0, 20, False), (152, 1, 2, 0, 0, 20, False), (165, 0, 4, 2, 4, 22, False),
    (179, 1, 3, 0, 0, 24, False), (180, 2, 3, 0, 0, 24, False), (197, 0, 4, 2, 4, 26, False),
    (33, 3, 2, 1, 2, 4, True), (48, 3, 2, 1, 2, 6, True), (91, 3, 1, 0, 0, 12, True),
    (148, 2, 2, 0, 0, 20, False), (150, 0, 4, 2, 4, 20, False), (151, 1, 2, 0, 0, 20, False),
    (166, 2, 2, 0, 0, 22, False), (168, 1, 2, 1, 2, 22, False), (182, 0, 4, 2, 4, 24, False),
    (207, 2, 1, 1, 2, 28, False), (214, 0, 4, 2, 4, 28, False), (214, 1, 1, 2, 4, 28, False),
]

# Each round's lead plan (0x0224E990, r1 the dancer: generator +0x30, skill +0x39; read again as the first call
# returns: frames +0, +4, +8, directions +0x20): the generator before, skill, frames, directions, generator after.
# The fourth round's lead is the player, whose record the planner runs on too.
EXPECTED_LEADS = [
    (0x14F, 3, (17, 31, 63), (1, 1, 2), 0x446E79A4),
    (0x1CC3, 3, (45, 61, 93), (3, 3, 1), 0xCC653489),
    (0xB61E, 3, (18, 78, 108), (1, 1, 3), 0x27D387EF),
    (0x0, 0, (33, 78, 105), (1, 1, 1), 0xDDDD8657),
]
# Each pass's computer backups (0x0224EE90, its dancer in r5: +0x36 the lead step it answers next, +0x37 the entrant):
# the generator word (r0 of the draw that returns to 0x0224EF87) before the first answer's plan, in order.
BACKUP_DRAW, NEXT_STEP, ENTRANT = 0x02094EA0, 0x36, 0x37
EXPECTED_BACKUP_SEEDS = [(1, 0x348E), (2, 0xFCAE), (1, 0x6AD8F660), (2, 0x0D11C780)]
FRAMES_RUN = 4400


def saved(nds: Nds) -> None:
    if SAVED.exists():
        return
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = words(150, cs.TURTWIG, cs.LEVEL, 0, 0x800C, 250, 0, 0, MODE_DANCE, 0, 257, 76, 0x8004, 0, 2)
    got = {}
    hooks = {sc.handler(nds, 73): lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, patch),
             DANCE_MAIN: lambda a, n: got.setdefault("app", 1)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for f in range(cs.TOUCH_FROM):
        nds.hold("a") if f % 64 < 8 else nds.hold()
        nds.run(1)
        if "app" in got:
            nds.save(str(SAVED))
            break
    for a in hooks:
        nds.hook("exec", a, None)


def dance(nds: Nds, frames: int = FRAMES_RUN) -> tuple[list, list, list, list]:
    nds.load(str(SAVED))
    process, rounds, grader, steps, leads, back, seeds = [None], [], [], [], [], [None], []

    def app() -> int:
        return nds.u32(process[0] + APP_AT)

    def on_seeds(a, n):
        p = app()
        rounds.append((nds.u32(p + SLOT), nds.u32(p + ROUND_FRAMES), nds.u8(p + LEAD_STEPS)))

    def on_grade(a, n):
        grader.append(tuple(nds.read(nds.register("r1"), 4)))

    def on_queue(a, n):
        r = nds.read(nds.register("r1"), 8)
        steps.append((r[0] | r[1] << 8, r[2], r[3], r[4], r[5], r[6], r[7] == 0))

    def on_lead_done(a, n):
        if leads and len(leads[-1]) == 3:
            r = leads[-1][2]
            leads[-1] = (leads[-1][0], leads[-1][1], tuple(nds.u32(r + FRAMES + 4 * i) for i in range(3)),
                         tuple(nds.read(r + DIRECTIONS, 3)), nds.u32(r + GENERATOR))

    def on_lead(a, n):
        if back[0] is None:
            back[0] = nds.register("r14") & ~1
            nds.hook("exec", back[0], on_lead_done)
        r = nds.register("r1")
        leads.append((nds.u32(r + GENERATOR), nds.u8(r + SKILL), r))

    def on_draw(a, n):
        dancer = nds.register("r5")
        if (nds.register("r14") & ~1) == 0x0224EF86 and nds.u8(dancer + NEXT_STEP) == 0:
            seeds.append((nds.u8(dancer + ENTRANT), nds.register("r0")))

    hooks = {BACKUP_DRAW: on_draw, DANCE_MAIN: lambda a, n: process.__setitem__(0, nds.register("r0")), ROUND_SEEDS: on_seeds,
             GRADER: on_grade, QUEUE: on_queue, LEAD: on_lead}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for f in range(frames):
        nds.hold("a") if f % 64 < 8 else nds.hold()
        nds.run(1)
    for a in list(hooks) + [back[0]]:
        if a is not None:
            nds.hook("exec", a, None)
    return rounds, grader, steps, leads, seeds


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print("ok  " if ok else "FAIL", what)

    saved(nds)
    rounds, grader, steps, leads, seeds = dance(nds)
    got = seeds[:len(EXPECTED_BACKUP_SEEDS)]
    check(got == EXPECTED_BACKUP_SEEDS, "backups' first words " + ", ".join(f"{k}: {w:#x}" for k, w in got))
    planned = [x for x in leads if len(x) == 5]
    check(len(planned) == len(EXPECTED_LEADS), f"{len(planned)} lead plans")
    for got, want in zip(planned, EXPECTED_LEADS):
        check(got == want, f"lead from {got[0]:#x}: frames {got[2]}, directions {got[3]}, after {got[4]:#010x}")
    check(len(rounds) >= ROUNDS and all(r == (150000, 240, 3) for r in rounds), f"slot, round, lead steps {rounds}")
    check(bool(grader) and all(g == THRESHOLDS for g in grader), f"thresholds {THRESHOLDS}, the song's bytes +8..+B")
    check(len(steps) >= len(EXPECTED), f"{len(steps)} steps")
    for got, want in zip(steps[:len(EXPECTED)], EXPECTED):
        check(got == want, f"step {got}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
