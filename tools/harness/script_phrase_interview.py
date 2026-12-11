"""Command 165, an interview in phrases (script-commands/100-199.md, Command 165), from the house state of script_commands.py: as
the test-bed script's 73 starts, the script after 73 is rewritten to 165 and a cry, keys are pressed for 2 frames at
set frames, and the cry's frame is logged. A man's lines ask a question, then a phrase screen as 782's opens for the
answer (read off the screen). Checked, each from a fresh load:
- no key, or A every 40 frames from frame 100: no cry in 2,000 frames (A answers on and on);
- B every 40 frames from frame 100 (the man then says the player changed their mind): the cry, and save block 0 the
  same as a run with no 165 but for the play time.
Frames count from the command, which runs at frame 1. The explainer named the routines and the message bank (105).
About 2 min. usage: run.sh script_phrase_interview.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

INTERVIEW, CRY, FRAMES = 165, 76, 2000
PRESS_FROM, PRESS_EVERY = 100, 40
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
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
