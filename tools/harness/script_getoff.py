"""Command 200 with 0, getting off the bike (script-commands/200-299.md, Command 200), from the test-bed script, on foot. The current
music is the u16 at MUSIC; script_quiet.played gives whether the music's bit plays each frame. Checked, each from a
fresh load:
- 200 (0): the zone's music routine runs for zone 412 and plays its music, 1004, already the current music;
- 80 (1098), then 200 (0): the current music is 1004 again at the end;
- 81, then 200 (0): the music's bit stays clear for the 60 frames after, so music 81 stopped does not start again.
About 1 min. usage: run.sh script_getoff.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_quiet as quiet  # noqa: E402
from nds import Nds  # noqa: E402

MUSIC = 0x021BEB04
ZONE_MUSIC, PLAY = 0x02055428, 0x02055554
OFF = bytes([0xC8, 0x00, 0x00])  # 200, then its byte 0


def main() -> int:
    n = Nds(sys.argv[1], jit=False)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    calls = []
    n.hook("exec", ZONE_MUSIC, lambda a, s: calls.append(("zone", n.register("r1"))))
    n.hook("exec", PLAY, lambda a, s: calls.append(("play", n.register("r1"))))
    sc.patched(n, OFF + sc.words(2))
    check("200 0 plays zone 412's music", calls == [("zone", 412), ("play", 1004)] and n.u16(MUSIC) == 1004,
          (calls, n.u16(MUSIC)))
    sc.patched(n, sc.words(80, 1098) + OFF + sc.words(2))
    check("after 80 1098, 1004 again", n.u16(MUSIC) == 1004, n.u16(MUSIC))
    n.hook("exec", ZONE_MUSIC, None)
    n.hook("exec", PLAY, None)
    start, _, bits, _ = quiet.played(n, sc.words(81, 0) + OFF, after=60)
    check("after 81, still quiet", start is not None and not any(bits[1:60]), "".join("1" if b else "0" for b in bits[:60]))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
