"""Command 165, an interview in phrases (script-commands/100-199.md, Command 165), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to 165 and a cry, keys are pressed for 2 frames at
set frames, and the cry's frame is logged. A man's lines ask a question, then a phrase screen as 782's opens for the
answer (read off the screen). Checked, each from a fresh load:
- no key, or A every 40 frames from frame 100: no cry in 2,000 frames (A answers on and on);
- B every 40 frames from frame 100 (the man then says the player changed their mind): the cry, and save block 0 the
  same as a run with no 165 but for the play time.
Then the interview's parts, by its task's state word, with keys pressed as each part asks (PLANS):
- "changed": up from the first topic to the fourth, another word, confirmed: the save's phrase of that topic alone
  changes, as the field has faded in; YES, and the first topic left with B changes nothing;
- "kept": the first topic confirmed as it was, then NO; "none": the same with no word in the task's phrase;
- "left": B in the topic menu.
Each part's length is checked, that the four phrases start as a new game's, and that the field's LCRNG is not drawn.
Frames count from the command, which runs at frame 1. The explainer named the routines and the task's words.
About 5 min. usage: run.sh script_phrase_interview.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

INTERVIEW, CRY, FRAMES = 165, 76, 2000
PRESS_FROM, PRESS_EVERY = 100, 40
TASK, LCRNG = 0x0209AE14, 0x0201D2E8
STATE, WORD_1 = 0x54, 0x4C  # in the task's work block
OPENING, MENU, ASKS, PRINTS, FADES, PHRASE, BLACK, SHOWS, THANKS, AGAIN, CHANGED_MIND, LAST, END = (
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13)
PHRASES = 0x68E0 + 0xABC  # of save block 0: four of kind, sentence, word 1, word 2
NEW = ((0, 0, 1113, 0xFFFF), (1, 0, 1139, 0xFFFF), (2, 0, 1403, 0xFFFF), (1, 4, 1107, 0xFFFF))
THIRD_STATUS = 1058
# Each part's keys, a list for each time it comes.
YES_KEYS = ["", "down", "a", "a"]
WORD_KEYS = ["", "a", "down", "right", "a", "down", "a", "down", "a", "a"]
PLANS = {
    "changed": {MENU: [["up", "up", "a"], ["a"]], PHRASE: [WORD_KEYS, ["", "b", "up", "a"]], AGAIN: [["up", "a"]]},
    "kept": {MENU: [["a"]], PHRASE: [YES_KEYS], AGAIN: [["down", "a"]]},
    "none": {MENU: [["a"]], PHRASE: [YES_KEYS], AGAIN: [["b"]]},
    "left": {MENU: [["b"]]},
}
BLOCK0, BLOCK_SIZE, PLAY_TIME = 0x0227E1B0, 0x20000, range(0x8A, 0x8E)


def ran(nds: Nds, command: bytes, key: str | None, frames: int = FRAMES) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, command + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, INTERVIEW): lambda a, s: got.setdefault("at", frame[0]),
             sc.CRY: lambda a, s: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        if key and f >= PRESS_FROM and (f - PRESS_FROM) % PRESS_EVERY == 0:
            nds.hold(key)
        if key and f >= PRESS_FROM + 2 and (f - PRESS_FROM - 2) % PRESS_EVERY == 0:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["save"] = nds.read(BLOCK0, BLOCK_SIZE)
    return got


def parts(nds: Nds, plan: dict, no_word: bool) -> dict:
    """The states and their frames, the frame of each key, the phrases at the start and their changes, the draws."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    left = {state: [list(keys) for keys in lists] for state, lists in plan.items()}
    got = {"states": [], "keys": [], "first": nds.read(BLOCK0 + PHRASES, 32), "saved": [], "draws": 0}
    work, over, done = [0], [False], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(INTERVIEW, CRY, 1, 0, 2))

    def on_task(addr, size):
        work[0] = work[0] or nds.u32(nds.register("r0") + 12)

    def on_draw(addr, size):
        got["draws"] += 1

    def on_cry(addr, size):
        over[0] = True

    hooks = {sc.handler(nds, 73): on73, TASK: on_task, LCRNG: on_draw, sc.CRY: on_cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    state, since, keys, held, phrases = None, 0, [], 4, got["first"]
    for frame in range(4000):
        if frame == held:
            nds.hold()
        now = nds.u32(work[0] + STATE) if work[0] else None
        if now != state:
            state, since = now, frame
            got["states"].append((frame, now))
            keys = left[now].pop(0) if left.get(now) else []
            if no_word and now == THANKS:
                nds.w16(work[0] + WORD_1, 0xFFFF)
        gap = 60 if state == PHRASE else 24
        if frame > held and frame > since and (frame - since) % gap == 0:
            waits = state in (OPENING, PRINTS, THANKS, LAST) and (frame - since) % 48 == 0
            key = keys.pop(0) if keys else "a" if waits else ""
            if key:
                nds.hold(key)
                held = frame + 2
                got["keys"].append((frame, state, key))
        nds.run(1)
        read = nds.read(BLOCK0 + PHRASES, 32)
        if read != phrases:
            phrases = read
            got["saved"].append((frame, read))
        if over[0]:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["ended"] = over[0]
    return got


def order(got: dict) -> list:
    return [s for _, s in got["states"] if s]


def after(got: dict, first: int, second: int) -> list:
    """The frames from each `first` to the state `second` right after it."""
    s = got["states"]
    return [b[0] - a[0] for a, b in zip(s, s[1:]) if (a[1], b[1]) == (first, second)]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    for key in (None, "a"):
        got = ran(nds, words(INTERVIEW), key)
        check(f"{key or 'no key'}: no cry in {FRAMES} frames", got.get("at") == 1 and "cry" not in got,
              {k: v for k, v in got.items() if k != "save"})
    plain = ran(nds, b"", None, 50)
    left = ran(nds, words(INTERVIEW), "b")
    changed = [hex(i) for i in range(BLOCK_SIZE) if left["save"][i] != plain["save"][i] and i not in PLAY_TIME]
    check("B on and on: the cry, block 0 as with no 165", "cry" in plain and left.get("at") == 1 and "cry" in left
          and not changed, (left.get("cry"), changed[:10]))
    new = struct.pack("<16H", *(w for phrase in NEW for w in phrase))
    changed = [list(p) for p in NEW]
    changed[3][2] = THIRD_STATUS
    answered = [OPENING, MENU, ASKS, PRINTS, FADES, PHRASE, BLACK, SHOWS]
    orders = {
        "changed": [*answered, THANKS, AGAIN, *answered[1:], CHANGED_MIND, LAST, END],
        "kept": [*answered, THANKS, AGAIN, LAST, END],
        "none": [*answered, THANKS, AGAIN, LAST, END],
        "left": [OPENING, MENU, CHANGED_MIND, LAST, END],
    }
    for name, plan in PLANS.items():
        got = parts(nds, plan, name == "none")
        check(f"{name}: the parts in order, no draw", got["ended"] and order(got) == orders[name] and got["draws"] == 0,
              (order(got), got["draws"]))
        check(f"{name}: a new game's phrases at first", got["first"] == new, got["first"].hex(" "))
        want = struct.pack("<16H", *(w for phrase in changed for w in phrase))
        saved = [s for _, s in got["saved"]]
        check(f"{name}: the phrases after", saved == ([want] if name == "changed" else []), got["saved"])
        lengths = {"fade": after(got, FADES, PHRASE), "black": after(got, BLACK, SHOWS),
                   "in": after(got, SHOWS, THANKS) + after(got, SHOWS, CHANGED_MIND), "yes": after(got, AGAIN, MENU)}
        print(f"     {name}: {lengths}, keys {got['keys'][-6:]}, states {got['states']}", flush=True)
        check(f"{name}: the lengths", all(v == 14 for v in lengths["fade"]) and all(v == 45 for v in lengths["black"])
              and all(14 <= v <= 15 for v in lengths["in"]), lengths)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
