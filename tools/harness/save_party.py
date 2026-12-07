"""save_party.py ROM SOURCE K WORK OUT: copy battery folder SOURCE to WORK, give party entry 0 a personality value with order index K, its four
sections laid out in the order the table below says for K (taken from index 20's known layout), boot, Continue,
start a wild battle, and print the player's battler: species, level, moves."""
import shutil, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import save_edit as se
from nds import Nds, lcg_draws
from battle_force import BATTLERS, tile
import save_boot as sb
ORDERS = ["ABCD", "ABDC", "ACBD", "ACDB", "ADBC", "ADCB", "BACD", "BADC", "BCAD", "BCDA", "BDAC", "BDCA",
          "CABD", "CADB", "CBAD", "CBDA", "CDAB", "CDBA", "DABC", "DACB", "DBAC", "DBCA", "DCAB", "DCBA"]
# Docs: saves.md, "Party entry". Run once per K (0-23); every K should print the same species, moves and PP.
rom, source, k, folder, out = sys.argv[1], Path(sys.argv[2]), int(sys.argv[3]), Path(sys.argv[4]), sys.argv[5]
shutil.rmtree(folder, ignore_errors=True)
shutil.copytree(source, folder)
dsv = next((folder / "desmume").glob("*.dsv"))
d = bytearray(dsv.read_bytes())
half = max((h for h in (0, 1) if se.valid(d, h, 0)), key=lambda h: se.footer(d, h, 0)[0])
base = half * se.HALF
e = base + 0xA0
def crypt(words, seed):
	out = []
	for w in words:
		seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
		out.append(w ^ (seed >> 16))
	return out
pid, flags, ck = struct.unpack_from("<IHH", d, e)
secs = crypt(list(struct.unpack_from("<64H", d, e + 8)), ck)
batt = crypt(list(struct.unpack_from("<50H", d, e + 0x88)), pid)
idx = (pid >> 13 & 31) % 24
stored = [secs[16 * i:16 * i + 16] for i in range(4)]
canon = {ch: stored[i] for i, ch in enumerate(ORDERS[idx])}
new_pid = (pid & ~(31 << 13)) | (k << 13)
laid = [w for ch in ORDERS[k] for w in canon[ch]]
struct.pack_into("<I", d, e, new_pid)
struct.pack_into("<64H", d, e + 8, *crypt(laid, ck))
struct.pack_into("<50H", d, e + 0x88, *crypt(batt, new_pid))
start, size = se.BLOCKS[0]
struct.pack_into("<H", d, base + start + size - 2, se.crc16(d[base + start:base + start + size - se.FOOTER]))
dsv.write_bytes(d)
n = Nds(rom, battery=folder)
for keys, frames in sb.STEPS:
	n.hold(*keys); n.run(frames); n.hold()
# A wild battle: counter at 5, the quiet seed for the step's own draws, then a seed that starts one (battle_wild.py).
n.write(0x0229F9F0, bytes([5]))
n.pin_rng(0x12345678)
n.hold("right")
x = tile(n)[0]
for _ in range(30):
	n.run(1)
	if lcg_draws(0x12345678, n.u32(0x021BFB14), 10) == 3:
		break
n.pin_rng(0xD7210DFF)
for _ in range(60):
	n.run(1)
	if tile(n)[0] != x:
		break
n.hold()
n.run(400)
b = n.read(BATTLERS, 0x40)
u16 = lambda o: b[o] | b[o + 1] << 8
Path(out).write_text(f"k {k} order {ORDERS[k]} was {idx} tile {tile(n)} species {u16(0)} level {b[0x34]} moves {[u16(0xC + 2 * i) for i in range(4)]} pp {list(b[0x2C:0x30])}\n")
n.close()
