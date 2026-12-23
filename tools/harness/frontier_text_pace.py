"""How fast a Frontier scene's message prints (frontier-scripts.md, Text): in the Battle Factory's scene, started as in
frontier_text_keys.py, the first 103 is overwritten with 103 19 and 16 M (which waits until the message is all out,
not for a key), then 85 and 1. Each case sets the options' text speed (the low 4 bits of 0x0227E214, as in
re/options.md) and logs the frames from 16 to 85; no key is held from 16 on. For the messages of one line it checks
the rule of frontier-scripts.md, Text: n L + 2 frames, n the letters and L the speed's wait, rounded up to an odd
number. About 1 min. usage: run.sh frontier_text_pace.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frontier_factory_cases as fc  # noqa: E402
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

MESSAGE, SOUND = 16, 85
OPTIONS, SPEED_BITS = 0x0227E214, 0xF
BANK_MESSAGES = (1, 2, 3)  # bank 365: 21 letters; 13; 48 over two lines
LETTERS = {1: 21, 2: 13}  # the messages of one line
SPEEDS = (0, 1, 2)
LETTER_FRAMES = {0: 8, 1: 4, 2: 1}
BOX_FRAMES = 2


def ran(nds: Nds, at: dict, message: int, speed: int) -> tuple:
    by_address = {a: k for k, a in at.items()}
    nds.load(str(sc.HOUSE))
    nds.w16(OPTIONS, (nds.u16(OPTIONS) & ~SPEED_BITS) | speed)
    sc.keys(nds, sc.TO_HER)
    got = {"on": False, "done": False, "log": [], "frame": 0}

    def on73(addr, size):
        if got["on"]:
            return
        got["on"] = True
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(504, fc.SCENE) + bytes([fc.FACTORY]) + words(fc.END))

    def on103(addr, size):
        if got["done"]:
            return
        got["done"] = True
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == fc.CASE)
        nds.write(pc - 2, words(fc.CASE) + bytes([19, 0, 0]) + words(0x8007, MESSAGE, message, SOUND, 0x5DC, fc.END))

    def command(addr, size):
        if got["done"]:
            got["log"].append((got["frame"], by_address[addr]))

    for a in at.values():
        nds.hook("exec", a, command)
    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", at[fc.CASE], on103)
    for f in range(1500):
        got["frame"] = f
        printing = any(k == MESSAGE for _, k in got["log"])
        nds.hold(*(["a"] if not got["done"] and (f < 4 or (f > 40 and f % 30 < 2)) else []))
        nds.run(1)
        if printing and any(k == SOUND for _, k in got["log"]):
            break
    nds.hold()
    for a in list(at.values()) + [sc.handler(nds, 73), at[fc.CASE]]:
        nds.hook("exec", a, None)
    shown = [g for g, k in got["log"] if k == MESSAGE]
    sound = [g for g, k in got["log"] if k == SOUND]
    return (shown[0] if shown else None), (sound[0] if sound else None)


def main() -> int:
    at = {k: a for a, k in ff.handlers(Path(sys.argv[1]).read_bytes()).items()}
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for speed in SPEEDS:
        for message in BANK_MESSAGES:
            shown, sound = ran(nds, at, message, speed)
            took = sound - shown if shown is not None and sound is not None else None
            want = None
            if message in LETTERS:
                want = LETTERS[message] * LETTER_FRAMES[speed] + BOX_FRAMES
                want += 1 - want % 2
            ok = want is None or took == want
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} speed {speed} message {message}: 16 at {shown}, 85 at {sound}, "
                  f"{took} frames (rule {want})", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
