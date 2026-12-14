"""The Dance (design/contest.md, Dance; re/contest.md, C7-C9): a Normal cool contest in mode 1 (dressing, Visual, Dance,
results), Turtwig given to the empty party; A is pressed for 8 frames in every 64. The state is saved as the Dance's
main (0x0223DDD4, r0 the process, the app at +0x1C) first runs. As each round's seeds are drawn (0x0223EBB0) the
app's slot (+0xB04), round length (+0xB08) and lead step count (+0xB1A) are read; the grader (0x0224DD90) is passed
the thresholds (r1, at the dancer's +0x44); each judged step is read as it is queued (0x0224D6B0, r1 its 10-byte record: time,
entrant, direction, grade, value, beat, lead or backup); each round's lead plan is read (EXPECTED_LEADS). Checked
against what tests/contest_dance_test.cpp replays: every step, the four lead plans, the backups' generator words, each turn's field word and the scores.
About 7 min. usage: run.sh contest_dance.py ROM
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
# (time, entrant, direction, grade, value, beat, lead) for every judged step, as tests/contest_dance_seen.h holds them
EXPECTED = [
    (17, 3, 2, 0, 0, 2, True),
    (31, 3, 2, 0, 0, 4, True),
    (63, 3, 3, 1, 2, 8, True),
    (130, 2, 2, 2, 4, 17, False),
    (133, 0, 4, 2, 4, 18, False),
    (138, 1, 2, 1, 2, 18, False),
    (149, 2, 2, 0, 0, 20, False),
    (152, 1, 2, 0, 0, 20, False),
    (165, 0, 4, 2, 4, 22, False),
    (179, 1, 3, 0, 0, 24, False),
    (180, 2, 3, 0, 0, 24, False),
    (197, 0, 4, 2, 4, 26, False),
    (33, 3, 2, 1, 2, 4, True),
    (48, 3, 2, 1, 2, 6, True),
    (91, 3, 1, 0, 0, 12, True),
    (148, 2, 2, 0, 0, 20, False),
    (150, 0, 4, 2, 4, 20, False),
    (151, 1, 2, 0, 0, 20, False),
    (166, 2, 2, 0, 0, 22, False),
    (168, 1, 2, 1, 2, 22, False),
    (182, 0, 4, 2, 4, 24, False),
    (207, 2, 1, 1, 2, 28, False),
    (214, 0, 4, 2, 4, 28, False),
    (214, 1, 1, 2, 4, 28, False),
    (45, 2, 4, 0, 0, 6, True),
    (61, 2, 4, 0, 0, 8, True),
    (93, 2, 2, 1, 2, 12, True),
    (142, 0, 4, 2, 4, 19, False),
    (160, 3, 4, 2, 4, 21, False),
    (167, 1, 4, 0, 0, 22, False),
    (174, 0, 4, 2, 4, 23, False),
    (177, 3, 4, 1, 2, 24, False),
    (182, 1, 4, 0, 0, 24, False),
    (206, 0, 4, 2, 4, 27, False),
    (207, 3, 4, 2, 4, 28, False),
    (214, 1, 4, 2, 4, 28, False),
    (33, 2, 3, 1, 2, 4, True),
    (48, 2, 3, 1, 2, 6, True),
    (63, 2, 1, 1, 2, 8, True),
    (127, 0, 4, 2, 4, 17, False),
    (150, 1, 3, 0, 0, 20, False),
    (152, 3, 3, 0, 0, 20, False),
    (159, 0, 4, 2, 4, 21, False),
    (164, 1, 3, 0, 0, 22, False),
    (167, 3, 3, 0, 0, 22, False),
    (178, 1, 1, 0, 0, 24, False),
    (181, 3, 2, 2, 4, 24, False),
    (191, 0, 4, 2, 4, 25, False),
    (18, 1, 2, 1, 2, 2, True),
    (78, 1, 2, 1, 2, 10, True),
    (108, 1, 4, 1, 2, 14, True),
    (135, 2, 2, 0, 0, 18, False),
    (136, 3, 2, 0, 0, 18, False),
    (152, 0, 4, 2, 4, 20, False),
    (184, 0, 4, 2, 4, 24, False),
    (197, 2, 4, 2, 4, 26, False),
    (197, 3, 2, 0, 0, 26, False),
    (216, 0, 4, 2, 4, 29, False),
    (221, 3, 4, 2, 4, 29, False),
    (228, 2, 4, 1, 2, 30, False),
    (60, 1, 3, 0, 0, 8, True),
    (78, 1, 3, 1, 2, 10, True),
    (92, 1, 1, 0, 0, 12, True),
    (137, 0, 4, 2, 4, 18, False),
    (169, 0, 4, 2, 4, 22, False),
    (175, 3, 3, 2, 4, 23, False),
    (179, 2, 3, 0, 0, 24, False),
    (190, 3, 3, 2, 4, 25, False),
    (196, 2, 2, 2, 4, 26, False),
    (201, 0, 4, 2, 4, 27, False),
    (206, 3, 1, 2, 4, 27, False),
    (212, 2, 1, 0, 0, 28, False),
    (33, 0, 4, 1, 2, 4, True),
    (65, 0, 4, 1, 2, 9, True),
    (97, 0, 4, 0, 0, 13, True),
    (147, 3, 1, 2, 4, 20, False),
    (151, 2, 4, 0, 0, 20, False),
    (154, 1, 4, 2, 4, 20, False),
    (185, 3, 2, 2, 4, 25, False),
    (191, 1, 2, 2, 4, 25, False),
    (192, 2, 4, 2, 4, 26, False),
    (213, 3, 4, 2, 4, 28, False),
    (218, 1, 4, 0, 0, 29, False),
    (222, 2, 4, 2, 4, 30, False),
    (18, 0, 4, 1, 2, 2, True),
    (50, 0, 4, 1, 2, 7, True),
    (82, 0, 4, 0, 0, 11, True),
    (136, 1, 4, 0, 0, 18, False),
    (138, 2, 4, 1, 2, 18, False),
    (138, 3, 4, 1, 2, 18, False),
    (170, 2, 4, 1, 2, 23, False),
    (173, 3, 1, 2, 4, 23, False),
    (177, 1, 4, 2, 4, 24, False),
    (199, 2, 4, 2, 4, 26, False),
    (202, 1, 4, 0, 0, 27, False),
    (206, 3, 4, 1, 2, 27, False),
]
# The field generator's word as each lead's turn starts (the first of the two seed calls), and the Dance scores
# (app +0xAF6 + 2k) as the Dance's main last runs.
TURN_WORDS = [0xFE24AC2A, 0x5D851B12, 0xF2959021, 0xE53E60D0]
FIELD_RNG, SCORES, SEED_CALLS = 0x021BFB14, 0xAF6, 2
EXPECTED_SCORES = [8, 32, 28, 20]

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
FRAMES_RUN = 6200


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
    words, scores = [], [None]

    def app() -> int:
        return nds.u32(process[0] + APP_AT)

    def on_seeds(a, n):
        p = app()
        rounds.append((nds.u32(p + SLOT), nds.u32(p + ROUND_FRAMES), nds.u8(p + LEAD_STEPS)))
        words.append(nds.u32(FIELD_RNG))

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

    def on_main(a, n):
        process[0] = nds.register("r0")
        scores[0] = [nds.u16(app() + SCORES + 2 * k) for k in range(4)]

    hooks = {BACKUP_DRAW: on_draw, DANCE_MAIN: on_main, ROUND_SEEDS: on_seeds,
             GRADER: on_grade, QUEUE: on_queue, LEAD: on_lead}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for f in range(frames):
        nds.hold("a") if f % 64 < 8 else nds.hold()
        nds.run(1)
    for a in list(hooks) + [back[0]]:
        if a is not None:
            nds.hook("exec", a, None)
    return rounds, grader, steps, leads, seeds, words[::SEED_CALLS], scores[0]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print("ok  " if ok else "FAIL", what)

    saved(nds)
    rounds, grader, steps, leads, seeds, words, scores = dance(nds)
    check(words == TURN_WORDS, "turn words " + ", ".join(f"{w:#010x}" for w in words))
    check(scores == EXPECTED_SCORES, f"Dance scores {scores}")
    got = seeds[:len(EXPECTED_BACKUP_SEEDS)]
    check(got == EXPECTED_BACKUP_SEEDS, "backups' first words " + ", ".join(f"{k}: {w:#x}" for k, w in got))
    planned = [x for x in leads if len(x) == 5]
    check(len(planned) == len(EXPECTED_LEADS), f"{len(planned)} lead plans")
    for got, want in zip(planned, EXPECTED_LEADS):
        check(got == want, f"lead from {got[0]:#x}: frames {got[2]}, directions {got[3]}, after {got[4]:#010x}")
    check(len(rounds) >= ROUNDS and all(r == (150000, 240, 3) for r in rounds), f"slot, round, lead steps {rounds}")
    check(bool(grader) and all(g == THRESHOLDS for g in grader), f"thresholds {THRESHOLDS}, the song's bytes +8..+B")
    check(len(steps) == len(EXPECTED), f"{len(steps)} steps")
    for got, want in zip(steps[:len(EXPECTED)], EXPECTED):
        check(got == want, f"step {got}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
