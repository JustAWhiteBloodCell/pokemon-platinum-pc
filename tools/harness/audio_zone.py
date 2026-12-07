#!/usr/bin/env python3
"""Which music the game has loaded in a zone (docs/design/play-audio.md, Field music). For each save state: the zone
(the word at 0x0227F430), its zone table record's two music words (+0x0A and +0x0C, from the ARM9 code in RAM at
0x020E601C, 24 bytes a zone), and the sequences of the sound archive numbered 1000 to 1199 whose whole SSEQ file is
in main RAM after 60 frames: the sequence player reads the file it plays from RAM.

About 5 s a state, without the JIT.
usage: run.sh tools/harness/audio_zone.py ROM STATE.dst...
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
from nds import Nds  # noqa: E402
from ndsfs import Rom  # noqa: E402

ZONE, ZONES, ZONE_SIZE = 0x0227F430, 0x020E601C, 24


def sequences(rom: Rom) -> dict[int, bytes]:
    """The SSEQ files of the archive's sequences 1000 to 1199, by number."""
    ids = {p: i for i, p in rom.names.items()}
    b = rom.file(ids["data/sound/pl_sound_data.sdat"])
    info, fat = struct.unpack_from("<I", b, 0x18)[0], struct.unpack_from("<I", b, 0x20)[0]
    seq_list = info + struct.unpack_from("<I", b, info + 8)[0]
    count = struct.unpack_from("<I", b, seq_list)[0]
    out = {}
    for n in range(1000, min(1200, count)):
        r = struct.unpack_from("<I", b, seq_list + 4 + 4 * n)[0]
        if r == 0:
            continue
        file_id = struct.unpack_from("<I", b, info + r)[0]
        off, size = struct.unpack_from("<II", b, fat + 12 + 16 * file_id)
        out[n] = b[off:off + size]
    return out


def main() -> int:
    rom_path, states = sys.argv[1], sys.argv[2:]
    seqs = sequences(Rom(Path(rom_path).read_bytes()))
    for state in states:
        nds = Nds(rom_path, jit=False)
        nds.load(state)
        nds.run(60)
        zone = nds.u16(ZONE)
        day, night = struct.unpack("<HH", nds.read(ZONES + ZONE_SIZE * zone + 0x0A, 4))
        ram = nds.read(0x02000000, 0x400000)
        loaded = [n for n, f in seqs.items() if ram.find(f) >= 0]
        print(f"{Path(state).name}: zone {zone}, music words {day} and {night}, sequences in RAM {loaded}", flush=True)
        nds.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
