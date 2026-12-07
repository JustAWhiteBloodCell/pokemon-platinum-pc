#!/usr/bin/env python3
"""Logs which sequences the game plays (docs/design/play-audio.md). The sound system keeps 16 sequence players of 0x44
bytes from 0x021CAF90: word +0x00 bit 0 set while one plays, +0x0C its sequence number, +0x14 its volume bytes. From a
save state, KEYS are held in turn (KEY:FRAMES, comma-separated; "none" holds nothing); each frame where the set of
playing sequences, the zone (0x0227F430) or a playing sequence's volume word changes is printed. WRITE=ADDR:HEX...
writes bytes first, repeatable.

About 1 s a 100 frames, without the JIT.
usage: run.sh tools/harness/audio_play.py ROM STATE.dst KEYS [ADDR:HEX ...]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402

PLAYERS, PLAYER_SIZE, COUNT = 0x021CAF90, 0x44, 16
ZONE = 0x0227F430


def playing(nds: Nds) -> list[tuple[int, int]]:
    """(sequence, volume word) of each sequence player that plays."""
    blob = nds.read(PLAYERS, PLAYER_SIZE * COUNT)
    out = []
    for k in range(COUNT):
        flags, _, _, seq, _, volume = struct.unpack_from("<6I", blob, k * PLAYER_SIZE)
        if flags & 1:
            out.append((seq, volume & 0xFFFF))
    return sorted(out)


def main() -> int:
    rom, state, keys = sys.argv[1], sys.argv[2], sys.argv[3]
    nds = Nds(rom, jit=False)
    nds.load(state)
    for patch in sys.argv[4:]:
        addr, data = patch.split(":")
        nds.write(int(addr, 16), bytes.fromhex(data))
    frame, last = 0, None
    for step in keys.split(","):
        key, frames = step.split(":")
        nds.hold() if key == "none" else nds.hold(*key.split("+"))
        for _ in range(int(frames)):
            nds.run(1)
            frame += 1
            now = (nds.u16(ZONE), playing(nds))
            if now != last:
                print(f"frame {frame} ({key}): zone {now[0]}, playing " +
                      ", ".join(f"{s} (volume {v:04X})" for s, v in now[1]), flush=True)
                last = now
    nds.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
