"""When the text printer prints each letter while A is pressed (docs/re/options.md, Text speed in the field), on 763's
first message (bank 234, entry 14) at MID: as the test-bed script's 73 starts, the script after 73 becomes 763 and a
cry; from frame 190 the message window's pixels are read each frame, and a frame they change on is a frame a letter
shows on. The runs differ in the frames A is held. Checked: the rule in `printed` gives every letter's frame of every
run. The message's spaces and line break are read off the run without keys, as gaps of 8 and 7 frames.
About 1 min. usage: run.sh menu_legend_letters.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

LEGEND, CRY, PRINT = 763, 76, 0x021D46C8
PRINTS, WATCHED, END = 193, 190, 430  # the message starts; the pixels are read; the run ends
SCREEN_W, RGB = 256, 3
WINDOW_X, WINDOW_Y = (14, 224), (152, 184)
WAIT, SHORT = 4, 3  # frames a letter at MID; after the first letter and a line break
SPACE_GAP, BREAK_GAP = 2 * WAIT, WAIT + SHORT


def every(step: int, first: int) -> list:
    return [(at, at + 4) for at in range(first, END, step)]


# Frames A is held, from and up to.
RUNS = {
    "no key": [], "every 30": every(30, 100), "every 11": every(11, 101), "every 47": every(47, 113),
    "held before the message": [(180, END)], "held from 220": [(220, END)], "220 to 223": [(220, 224)],
    "220 alone": [(220, 221)], "221 alone": [(221, 222)],
}


def watched(nds: Nds, holds: list) -> list:
    """The frames a letter shows on."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, prints, letters, before = [], [], [], None

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(LEGEND, CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, PRINT: lambda addr, size: prints.append(nds.register("r2"))}
    for address, hook in hooks.items():
        nds.hook("exec", address, hook)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    for f in range(END):
        nds.hold(*(["a"] if any(a <= f < b for a, b in holds) else []))
        nds.run(1, render=1 if f >= WATCHED else 0)
        if len(prints) > 1:
            break
        if f >= WATCHED:
            rgb = nds.screens()
            window = b"".join(rgb[(y * SCREEN_W + WINDOW_X[0]) * RGB:(y * SCREEN_W + WINDOW_X[1]) * RGB]
                              for y in range(*WINDOW_Y))
            if window != before and f > PRINTS + 1:  # the empty window shows at PRINTS + 1
                letters.append(f)
            before = window
    nds.hold()
    for address in hooks:
        nds.hook("exec", address, None)
    return letters


def message_of(letters: list) -> str:
    """The message as x for a letter, space and line break, from its frames without keys."""
    out = "x"
    for a, b in zip(letters, letters[1:]):
        out += {SPACE_GAP: " ", BREAK_GAP: "\n"}.get(b - a, "") + "x"
    return out


def printed(message: str, holds: list) -> list:
    """The rule: the frames the letters show on, each a frame after it prints."""
    def down(f):
        return any(a <= f < b for a, b in holds)
    out, at, wait, fast, held, new = [], 0, 1, False, False, False
    for f in range(PRINTS, END):
        if (f - PRINTS) % 2 == 0:  # the keys are read once a pass of two frames
            held, new = down(f), down(f) and not down(f - 2)
        if f == PRINTS:
            continue
        wait = 0 if fast and held else max(wait - 1, 0)
        if wait:
            if new:
                fast, wait = True, 1  # the next letter prints on the next frame
            continue
        again = True
        while again and at < len(message):
            if message[at] == "x":
                out.append(f + 1)
            short = at == 0 or message[at] == "\n"
            wait = SHORT if short else WAIT
            again = short and fast and held
            at += 1
    return out


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    message, failed = "", 0
    for name, holds in RUNS.items():
        letters = watched(nds, holds)
        message = message or message_of(letters)
        ok = bool(letters) and printed(message, holds)[:len(letters)] == letters
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {len(letters)} letters, {letters[0]} to {letters[-1]}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
