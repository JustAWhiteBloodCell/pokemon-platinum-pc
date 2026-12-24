"""The field's weathers drawn (docs/re/field-weather.md): Route 201's header given each weather word before a warp onto
it, the word read back, and the top screen from two frames after the fade, for pt_play's pictures beside it.

A zone's own weather with ZONE:X:Z in place of a kind: a warp there, its header as it is.

usage: weather_kinds.py ROM OUT [KIND|ZONE:X:Z...]"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WARP, END = 190, 2
ZONE = 342
HEADERS, HEADER = 0x020E601C, 24
WEATHER_BYTE, WORD = 0x14, 0x0227F496
KINDS = 31
WAIT = 400


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    kinds = sys.argv[3:] or [str(k) for k in range(KINDS)]
    nds.load(str(ROOT / ".harness/states/grass-jit.dst"))
    nds.run(2)
    at = nds.u32(sc.PLAYER_RECORD + 0x64), nds.u32(sc.PLAYER_RECORD + 0x6C)
    print("stands at", at, flush=True)
    failed = 0
    for kind in kinds:
        zone, *tile = [int(v) for v in kind.split(":")] if ":" in kind else (ZONE, *at)
        nds.load(str(sc.HOUSE))
        header = HEADERS + HEADER * zone + WEATHER_BYTE
        if ":" not in kind:
            nds.write(header, bytes([int(kind)]))
        want = nds.read(header, 1)[0]
        sc.keys(nds, sc.TO_HER)
        done = []

        def on73(addr, n):
            if not done:
                done.append(1)
                nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WARP, zone, 0, *tile, 0) + words(END))

        hook = sc.handler(nds, 73)
        nds.hook("exec", hook, on73)
        nds.hold("a")
        nds.run(4)
        nds.hold()
        nds.run(WAIT)
        nds.hook("exec", hook, None)
        word = nds.u16(WORD)
        nds.run(2, render=2)
        (out / f"{kind.replace(':', '-'):0>2}.ppm").write_bytes(b"P6\n256 192\n255\n" + nds.screens()[:256 * 192 * 3])
        print("ok  " if word == want else "FAIL", f"weather {kind}: word {word}, player",
              nds.u32(sc.PLAYER_RECORD + 0x64), nds.u32(sc.PLAYER_RECORD + 0x6C), flush=True)
        failed += word != want
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
