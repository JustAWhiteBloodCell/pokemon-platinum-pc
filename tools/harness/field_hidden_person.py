#!/usr/bin/env python3
"""What bit 0x200 of a person's flag word does (script-commands/400-499.md, Commands 433 and 434; O127), from the house state of
script_commands.py: the test-bed script after 73 is rewritten to the case's command and an end, and the player, below
and facing the test-bed person, then waits, presses A again and holds up. Per case it reads:
- her flag word (her record + 0) each frame for 30 frames after the command, and every write to it with its writer;
- her draw calls: the explainer's visibility test 0x021EC6C0 with her record in r0, and the render object it was given
  (r1), whose byte + 0x24 is read the frame after;
- the upper screen 30 frames after the command, the last 3 frames rendered (one alone shows a stale 3D scene);
- whether A starts her script again (73 hit a second time), and whether holding up moves the player onto her tile.
Cases: nothing (the end alone), `434 0` (the bit set), `434 0` then `433 0` (set and cleared). Seen: with the bit set
her visible byte is 0 and the screen differs from the case with nothing, she is not drawn; with it cleared again, byte 1
and the same screen; in every case A starts her script again and holding up leaves the player on (4, 7) below her (4, 6).
The explainer named the routines. About 1 min. usage: run.sh field_hidden_person.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SHOW, HIDE = 433, 434
VISIBLE_TEST = 0x021EC6C0
TILE_X, TILE_Z = 0x58, 0x60
FRAMES = 30


def ran(nds: Nds, commands: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"talks": 0, "writes": [], "draws": [], "frame": 0}

    def on73(addr, size):
        got["talks"] += 1
        if got["talks"] == 1:
            nds.write(nds.u32(nds.register("r0") + 8) + 2, commands + words(2))

    def on_write(addr, size):
        got["writes"].append((got["frame"], hex(nds.register("r14"))))

    def on_draw(addr, size):
        if nds.register("r0") == sc.HER_RECORD:
            got["draws"].append((got["frame"], nds.register("r1")))

    hooks = [("exec", sc.handler(nds, 73), on73), ("write", sc.HER_RECORD, on_write), ("exec", VISIBLE_TEST, on_draw)]
    for kind, a, f in hooks:
        nds.hook(kind, a, f, size=4 if kind == "write" else 1)
    nds.hold("a")
    words_seen = []
    for f in range(FRAMES):
        got["frame"] = f
        if f == 4:
            nds.hold()
        nds.run(1, render=1 if f >= FRAMES - 3 else 0)
        words_seen.append(nds.u32(sc.HER_RECORD))
    got["flags"] = sorted({hex(w) for w in words_seen})
    got["screen"] = bytes(nds.screens()[:256 * 192 * 3])
    objects = sorted({r for _, r in got["draws"]})
    got["visible"] = [(hex(o), nds.read(o + 0x24, 1)[0]) for o in objects if o]
    got["draw_frames"] = len({f for f, _ in got["draws"]})
    talks_before = got["talks"]
    sc.keys(nds, "a:4,none:60")
    got["talked_again"] = got["talks"] > talks_before
    nds.run(120)  # her script, if it ran, ends
    sc.keys(nds, "none:10")
    before = (nds.u32(sc.PLAYER_RECORD + TILE_X), nds.u32(sc.PLAYER_RECORD + TILE_Z))
    sc.keys(nds, "up:40,none:10")
    after = (nds.u32(sc.PLAYER_RECORD + TILE_X), nds.u32(sc.PLAYER_RECORD + TILE_Z))
    got["her_tile"] = (nds.u32(sc.HER_RECORD + TILE_X), nds.u32(sc.HER_RECORD + TILE_Z))
    got["walked"] = (before, after)
    for kind, a, _ in hooks:
        nds.hook(kind, a, None, size=4 if kind == "write" else 1)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    plain = ran(nds, b"")
    for name, commands in (("nothing", b""), ("434 0", words(HIDE, 0)), ("434 0, 433 0", words(HIDE, 0, SHOW, 0))):
        got = plain if not commands else ran(nds, commands)
        print(f"{name}: flags {got['flags']}, writes {got['writes'][:6]}, draw frames {got['draw_frames']}, "
              f"visible {got['visible']}, screen same as nothing {got['screen'] == plain['screen']}, "
              f"talked again {got['talked_again']}, walked {got['walked']} her tile {got['her_tile']}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
