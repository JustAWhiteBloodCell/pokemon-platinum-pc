"""Command 43, a message printed whole at once (script-commands/000-099.md, Command 43), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `43 n` (a byte) or `44 n`
and a cry, the routines are hooked (the entry read, 0x0200AF48; the expansion, 0x0200C388; the printer, 0x0201D738; the
ROM read, 0x02006DC8), and the message box rows of the top screen are kept each frame. Checked, each from a fresh load:
- `43 n` and `44 n` read the same bank and entry n, expand it into the same buffer and print that buffer;
- `43 n` (n 1 and 5): the next command runs 11 or 12 frames after 43, and in each frame between, the print routine is
  still reading the ROM (10 or more reads a frame): the game is held while the glyphs load;
- the box does not change from the frame the next command runs to 30 frames on: the text was drawn whole;
- `43 9`, past the bank's entries: the next command runs in 43's frame.
The explainer named the routines. About 1 min. usage: run.sh script_message_at_once.py ROM
"""
import collections
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

AT_ONCE, SHOW, CRY = 43, 44, 76
ENTRY, EXPAND, PRINTER, READ = 0x0200AF48, 0x0200C388, 0x0201D738, 0x02006DC8
WIDTH, HEIGHT, BOX_TOP, BOX_BOTTOM = 256, 192, 148, 188
HELD, READS, AFTER, PAST_BANK = (11, 12), 10, 30, 9
FRAMES = 70


def ran(nds: Nds, command: int, n: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {"reads": collections.Counter(), "box": {}, "text": []}, [0], []
    r = nds.register

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, struct.pack("<HB", command, n) + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, s: got.setdefault("cmd", frame[0]),
             sc.handler(nds, CRY): lambda a, s: got.setdefault("next", frame[0]),
             READ: lambda a, s: got["reads"].update([frame[0]]),
             ENTRY: lambda a, s: got["text"].append(("entry", r("r1"), r("r2"))),
             EXPAND: lambda a, s: got["text"].append(("into", r("r1"))),
             PRINTER: lambda a, s: got["text"].append(("print", r("r2")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1, render=1)
        top = nds.screens()[:len(nds.screens()) // 2]
        row = len(top) // HEIGHT
        got["box"][f] = top[BOX_TOP * row:BOX_BOTTOM * row]
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def report(ok: bool, what: str, more: str) -> None:
        nonlocal failed
        print(f"{'ok  ' if ok else 'FAIL'} {what}" + ("" if ok else f": {more}"), flush=True)
        failed += not ok

    for n in (1, 5):
        got = ran(nds, AT_ONCE, n)
        at, nxt = got.get("cmd"), got.get("next")
        held = at is not None and nxt is not None and nxt - at in HELD
        report(held and all(got["reads"][f] >= READS for f in range(at + 1, nxt)),
               f"43 {n}: the next command {HELD[0]} or {HELD[1]} frames on, the ROM read all the while",
               f"{at} {nxt} {sorted(got['reads'].items())[:16]}")
        shown = ran(nds, SHOW, n)
        text = got["text"]
        into = [x[1] for x in text if x[0] == "into"]
        report(text == shown["text"] and ("entry", text[0][1], n) in text and into and ("print", into[0]) in text,
               f"43 {n}: 44 {n}'s bank and entry, read into the buffer it prints", f"{text} {shown['text']}")
        if held:
            box = got["box"][nxt]
            report(all(got["box"][f] == box for f in range(nxt, nxt + AFTER)), f"43 {n}: the box drawn whole",
                   "it changed")
    got = ran(nds, AT_ONCE, PAST_BANK)
    report(got.get("cmd") is not None and got.get("next") == got.get("cmd"),
           f"43 {PAST_BANK}, past the bank: the next command in 43's frame", f"{got.get('cmd')} {got.get('next')}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
