"""Command 782's phrase screen (docs/design/field-menus.md, The phrase screen): the game's screens in each case, to
check the engine's drawing against. From the house state of script_commands.py, as the test-bed script's 73 starts,
the script after it is rewritten to `782 V` and a cry. Keys are held 2 frames; a touch is held 2 frames. Each case
takes both screens SHOT frames after its last input, and logs the sounds the game starts (0x02005748) and how many
sprites each screen shows (OAM entries not hidden).

With DIR, the game's screens are written there as CASE.game.top.ppm and CASE.game.bottom.ppm. Where DIR holds the
engine's CASE.top.ppm or CASE.bottom.ppm (magenta where the engine draws nothing yet), every other pixel must equal
the game's at 5 bits a colour; a case without the engine's pictures is reported, not failed. About 2 min.
usage: run.sh menu_phrase.py ROM DIR
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

PHRASE, CRY = 782, 76
V = sc.LEFT_SIGN
PLAY_SOUND = 0x02005748
OAM = {"top": 0, "bottom": 0x400}  # offsets in the emulator's OAM region
OAM_ENTRIES, OAM_HIDDEN, PARKED = 128, 0x0200, 64
OPEN = 60  # frames from 782 to the screen's first input, past its fade in
SHOT = 40
GAP = 30  # frames between inputs: the lists take more than 20 to open
W, H = 256, 192
CLEAR = b"\xff\x00\xff"
GROUP_MODE, ABC_MODE = (68, 53), (68, 141)  # the bottom screen's buttons' centres, read off the game's screen
# Save section N is at SECTIONS + the u32 at SAVE_TABLE + 16 N; section 34's u32s at + 0 and + 4 are the greetings'
# and the trendy words' unlocked bits (field-menus.md, The phrase screen).
SECTIONS, SAVE_TABLE, SECTION_ROW, UNLOCKS = 0x0227E1B0, 0x0227E1B0 - 0x14 + 0x2002C, 16, 34

# name: inputs after the screen opens, each a key name or a touch (x, y) on the bottom screen
CASES = {
    "open": (),
    "confirm": ("down",),
    "cancel": ("down", "right"),
    "confirm-a": ("down", "a"),
    "confirm-no": ("down", "a", "down", "a"),
    "confirm-b": ("down", "b"),
    "cancel-a": ("down", "right", "a"),
    "confirm-b-no": ("down", "b", "a"),
    "groups": ("a",),
    "group-status": ("a", "down", "right"),
    "status-list": ("a", "down", "right", "a"),
    "status-list-down": ("a", "down", "right", "a") + ("down",) * 6,
    # The list drops a press 30 frames after its A (it opens for 36): the first of each pair below is dropped.
    "word-chosen": ("a", "down", "right", "a", "down", "down", "a"),
    "list-back": ("a", "down", "right", "a", "b", "b"),
    "groups-cancel": ("a",) + ("down",) * 4,
    "status-list-end": ("a", "down", "right", "a") + ("down",) * 72,
    "trainer-list": ("a", "down", "right", "right", "a"),
    "people-list": ("a", "down", "down", "a"),
    "greetings-list": ("a", "down", "down", "right", "a"),
    "lifestyle-list": ("a", "down", "down", "right", "right", "a"),
    "feelings-list": ("a", "down", "down", "down", "a"),
    "union-list": ("a", "down", "down", "down", "right", "right", "a"),
    "greetings-all": ("a", "down", "down", "right", "a"),
    "trendy-one": ("a", "down", "down", "down", "right", "a"),
    "quit-question": ("b",),
    "quit-no": ("b", "a"),
    "quit-back": ("b", "b"),
    "abc-mode": (ABC_MODE,),
    "abc-mode-back": (ABC_MODE, GROUP_MODE),
    # Left and Right turn the sentence; Up and Down go through its slots. One Right alone is no case: the picture falls
    # on the frame the blink shows again, which the game's turn moves by one.
    "turn-left": ("left",), "turn-kind": ("left",) * 21, "turn-back": ("right", "left"),
    "turn-bare": ("right",) * 5, "turn-slot": ("left",) * 3 + ("down",),
}
# 579's one word and 580's two (field-menus.md, The phrase screen): a case named k0-... runs `579 0 0x4100 0x4101`, and
# k1-... `580 0 0x4100 0x4101 0x4102`, in place of 782. "l" presses L, which the screen ignores: a wait.
WORD = ("a", "down", "right", "a", "down", "down", "a", "l", "l")
KINDS = {"k0": (579, (0, 0x4100, 0x4101)), "k1": (580, (0, 0x4100, 0x4101, 0x4102))}
CASES.update({
    "k0-open": (), "k0-right": ("right",), "k0-down": ("down",), "k0-groups": ("a",), "k0-empty-a": ("down", "a"),
    "k0-w-confirm": WORD + ("down", "a"),
    "k1-open": (), "k1-right": ("right",), "k1-left": ("right", "left"), "k1-one-confirm": WORD + ("down", "a"),
    "k1-w2-confirm": WORD + ("right",) + WORD + ("down", "a"),
    "k1-one-right": WORD + ("down", "a", "right"), "k1-one-quit-back": WORD + ("down", "a", "b", "b"),
    "k1-one-right2": WORD + ("down", "a", "right", "right"), "k1-one-l": WORD + ("down", "a", "l"),
    "k1-one-right-left": WORD + ("down", "a", "right", "left"),
    "confirm-left": ("down", "left"), "cancel-right": ("down", "right", "right"),
})
# Cases that close 579's or 580's screen, with what R, A and B (0x4100-0x4102) hold after: YES writes the words
# (AIR LOCK, 0x422, STATUS's third) and 1; quitting leaves R 0 and the words as 579 or 580 set them.
AIR_LOCK, NONE = 0x422, 0xFFFF
CLOSED = {
    "k0-yes": (WORD + ("down", "a", "a") + ("l",) * 4, (1, AIR_LOCK)),
    "k0-quit": (("b", "up", "a") + ("l",) * 4, (0, NONE)),
    "k1-yes": (WORD + ("right",) + WORD + ("down", "a", "a") + ("l",) * 4, (1, AIR_LOCK, AIR_LOCK)),
    "k1-quit": (WORD + ("b", "up", "a") + ("l",) * 4, (0, NONE, NONE)),
}
CASES.update({name: keys for name, (keys, _) in CLOSED.items()})
# Section 34's two words where a case sets them before 782 opens: all six greetings, or trendy word 0 with the
# save's greeting (bank 441 entry 1).
CASE_UNLOCKS = {"greetings-all": (0x3F, 0), "trendy-one": (0x2, 1)}


def shown_sprites(nds: Nds, screen: str) -> int:
    """OAM entries neither disabled (attribute 0 bits 8-9 = 2) nor parked below the screen (y 192 to 191 + 64)."""
    at = OAM[screen]
    oam = bytes(nds.region("oam")[at:at + OAM_ENTRIES * 8])
    attrs = [struct.unpack_from("<H", oam, 8 * k)[0] for k in range(OAM_ENTRIES)]
    return sum(1 for a in attrs if a & 0x0300 != OAM_HIDDEN and not H <= a & 0xFF < H + PARKED)


def run_case(nds: Nds, inputs: tuple, unlocks: tuple[int, int] | None = None, kind: str | None = None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patched, frame, sounds, opened = [], [0], [], []

    def on73(addr, size):
        if not patched:
            patched.append(1)
            command = words(KINDS[kind][0], *KINDS[kind][1]) if kind else words(PHRASE, V)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, command + words(CRY, 1, 0, 2))
            if unlocks is not None:
                at = SECTIONS + nds.u32(SAVE_TABLE + SECTION_ROW * UNLOCKS)
                nds.write(at, struct.pack("<II", *unlocks))

    def sound(addr, size):
        if opened:
            sounds.append((frame[0] - opened[0], nds.register("r0")))

    opener = KINDS[kind][0] if kind else PHRASE
    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, opener): lambda a, s: opened.append(frame[0]),
             PLAY_SOUND: sound}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    schedule = {}
    total = None
    for f in range(OPEN + GAP * len(inputs) + SHOT + 400):
        frame[0] = f
        if f == 4:
            nds.hold()
        if opened and total is None:
            start = opened[0] + OPEN
            schedule = {start + GAP * i: x for i, x in enumerate(inputs)}
            total = start + GAP * len(inputs) + SHOT
        if f in schedule:
            x = schedule[f]
            if isinstance(x, tuple):
                nds.touch(*x)
            elif x != "l":
                nds.hold(x)
        if f - 2 in schedule:
            nds.hold()
            nds.touch(None)
        last = total is not None and f + 1 == total
        nds.run(1, render=2 if last else 0)
        if last:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    rgb = nds.screens()
    half = W * H * 3
    held = tuple(nds.u16(sc.variable(0x4100 + i)) for i in range(3))
    return {"top": rgb[:half], "bottom": rgb[half:], "sounds": sounds, "variables": held,
            "sprites": {s: shown_sprites(nds, s) for s in OAM}}


def compare(ours: bytes, game: bytes) -> tuple[int, int]:
    shown = differ = 0
    for i in range(0, len(ours), 3):
        if ours[i:i + 3] == CLEAR:
            continue
        shown += 1
        differ += any(a >> 3 != b >> 3 for a, b in zip(ours[i:i + 3], game[i:i + 3]))
    return shown, differ


def ppm(path: Path) -> bytes | None:
    if not path.exists():
        return None
    body = path.read_bytes()[-W * H * 3:]  # past the header, a 256 x 192 picture's bytes end the file
    return body if len(body) == W * H * 3 else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    folder = Path(sys.argv[2])
    folder.mkdir(parents=True, exist_ok=True)
    failed = False
    for name, inputs in CASES.items():
        kind = name[:2] if name[:2] in KINDS else None
        got = run_case(nds, inputs, CASE_UNLOCKS.get(name), kind)
        line = []
        for screen in ("top", "bottom"):
            (folder / f"{name}.game.{screen}.ppm").write_bytes(b"P6\n256 192\n255\n" + got[screen])
            ours = ppm(folder / f"{name}.{screen}.ppm")
            if ours is None:
                line.append(f"{screen}: no engine picture")
                continue
            shown, differ = compare(ours, got[screen])
            failed |= differ != 0 or shown == 0
            line.append(f"{screen}: {differ} of {shown} pixels differ")
        if name in CLOSED:
            want = CLOSED[name][1]
            held = got["variables"][:len(want)]
            failed |= held != want
            print(f"{name}: R, A, B {', '.join(map(hex, held))}, expected {', '.join(map(hex, want))}", flush=True)
            continue
        sounds = ", ".join(f"{f}:{s:#x}" for f, s in got["sounds"]) or "none"
        print(f"{name}: {'; '.join(line)}; sprites top {got['sprites']['top']} bottom {got['sprites']['bottom']}; "
              f"sounds {sounds}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
