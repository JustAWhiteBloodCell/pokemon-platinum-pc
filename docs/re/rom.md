# The ROM

ROM: game code `CPUE`, maker `01`, version 0, SHA-1 `ce81046eda7d232513069519cb2085349896dec7`, 128 MiB file.

Evidence: `tools/re/check_rom.py ROM.nds` (static) passes every claim marked `confirmed` here on this ROM, the only one
we have; checked 2026-12-06. "Static" means read from the file, not observed in a running game. Little-endian throughout.
The containers inside the file system are in [archives.md](archives.md); what the files hold, in [files.md](files.md).

## Header

0x200 bytes at offset 0. Values are this ROM's.

| Offset | Size | Field | This ROM | Confidence |
|---|---|---|---|---|
| 0x000 | 12 | Title, ASCII, NUL-padded | a 10-character title | confirmed |
| 0x00C | 4 | Game code | `CPUE` | confirmed |
| 0x010 | 2 | Maker code | `01` | confirmed |
| 0x014 | 1 | Capacity: the image is 128 KiB << n | 10 (128 MiB, the file's size) | confirmed |
| 0x01E | 1 | Version | 0 | confirmed |
| 0x020 | 4×4 | ARM9 code: ROM offset, entry, RAM address, size | 0x4000, 0x02000800, 0x02000000, 0x1023F8 | confirmed (offset, size); others unchecked |
| 0x030 | 4×4 | ARM7 code: same | 0x409800, 0x02380000, 0x02380000, 0x277FC | confirmed (offset, size); others unchecked |
| 0x040 | 2×4 | File name table (FNT): offset, size | 0x431000, 0x1BB4 | confirmed |
| 0x048 | 2×4 | File allocation table (FAT): offset, size | 0x432C00, 0xE70 (462 files) | confirmed |
| 0x050 | 2×4 | ARM9 overlay table: offset, size | 0x106600, 0xF40 (122 overlays) | confirmed |
| 0x058 | 2×4 | ARM7 overlay table: offset, size | 0, 0: none | confirmed |
| 0x068 | 4 | Banner (icon and titles) offset | 0x433C00 | confirmed |
| 0x06C | 2 | Secure-area CRC | 0xF8B8 | not checked, see below |
| 0x080 | 4 | Bytes in use: the end of the last region | 0x63C303C | confirmed |
| 0x084 | 4 | Header size | 0x4000 | confirmed |
| 0x0C0 | 0x9C | Boot logo, the same on every cartridge | | |
| 0x15C | 2 | CRC of 0x0C0-0x15B | 0xCF56 | confirmed |
| 0x15E | 2 | CRC of 0x000-0x15D | 0xCE5E | confirmed |
| 0x160-0x1FF | | Zero, but byte 0x1BF | 0x40 at 0x1BF; meaning unknown | confirmed (values) |

Fields not listed (0x060-0x067, 0x070-0x07F, 0x088-0x0BF) hold the cartridge bus settings and ARM9/ARM7 hooks the
console uses while loading; the engine has no use for them and the checker reads none of them.

Both CRCs are CRC-16 with the reflected polynomial 0xA001, initial value 0xFFFF, no final xor (CRC-16/MODBUS).
The secure-area CRC covers 0x4000-0x7FFF as the cartridge sends it, encrypted; this image holds that range decrypted,
so its CRC does not match and cannot be checked without the key. Nothing in the engine needs it.

## Layout of the image

Confidence `confirmed` for each line.

- Regions: the header, the ARM9 code, 12 bytes after the ARM9 code (below), the ARM7 code, the FNT, the FAT, the ARM9
  overlay table, the banner (0x840 bytes: version 1) and the 462 files. Every byte up to the bytes-in-use word belongs to
  exactly one region or is padding; no two regions overlap.
- Every region but the 12 bytes after the ARM9 code starts at a multiple of 0x200. Gaps between regions are 0xFF, each
  shorter than 0x200: padding to the next start.
- 0x200-0x3FFF is zero, except two windows of data, 0x378-0x39F and 0xF80-0xFFF, whose meaning is unknown.
- Past bytes-in-use, the image is 0xFF to its end.
- Files are not stored in id order; read their places from the FAT.

## ARM9 code

The ARM9 code is followed by 12 bytes: the word 0xDEC00621, the offset of the **module parameters** from the start of
the ARM9 code, and zero. The module parameters are eight words inside the ARM9 code; the last is 0xDEC00621 again. Word
5 is the end address of the compressed part of the code, zero when the code is not compressed: here it is zero, so the
ARM9 code is stored as it runs. Words 0 and 1 are addresses inside the ARM9 image (here its last 0x18 bytes, a list
of further blocks to copy at boot); words 2-4 are addresses, word 6 is a version number. All `confirmed` as values;
the meanings of words 0-4 and 6 are `guess` and nothing here depends on them.

## File allocation table

Eight bytes a file: start offset, end offset (exclusive), both from the start of the image. 462 files. No file is
empty; every start is a multiple of 0x200. `confirmed`.

## File name table

Two parts: directory entries, then name lists. `confirmed`.

**Directory entries**, eight bytes each, one per directory; directory *n* has id 0xF000 + *n*, the root is 0xF000.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | Offset of the directory's name list, from the start of the FNT |
| 4 | 2 | Id of the first file in the directory |
| 6 | 2 | For the root, the number of directories; for the others, the parent's id |

**Name lists**: entries one after another, ended by a zero byte. An entry starts with a byte *b*: the name is the
next *b* & 0x7F bytes, printable ASCII; when *b* & 0x80, the entry is a subdirectory and its id follows in two bytes.
Files take ids in the order they are listed, from the directory's first id up.

On this ROM: 89 directories, at most four levels below the root; each directory is reached once from the root and names its true
parent. The lists start right after the directory entries, follow each other in directory order without gaps, and the
last ends at the FNT's size (0xFF pads up to 3 bytes). The 340 named files are ids 122-461. Ids 0-121 have no name:
they are exactly the overlays.

## ARM9 overlays

Code loaded over each other at run time. The table has 32 bytes an overlay. `confirmed` as layout and values; the
meaning of the static-initializer pair and the BSS size are `likely` (standard SDK layout, unobserved).

| Offset | Field | This ROM |
|---|---|---|
| 0x00 | Overlay id | its index, 0-121 |
| 0x04 | RAM address it loads to | 21 different addresses; 36 overlays share the most common |
| 0x08 | Size in RAM | the file's size; multiple of 32 |
| 0x0C | Size of zero-filled memory after it | multiple of 32 |
| 0x10 | Start of its list of static initializers | inside the overlay |
| 0x14 | End of that list | inside the overlay, a whole number of words after the start |
| 0x18 | File id | its index |
| 0x1C | Bits 0-23: compressed size; bit 24: compressed | zero for every overlay: none is compressed |

Sizes run from 32 bytes to 0x49680; in all 3.1 MB. Which overlays run together, and when, is not known yet.

## Banner

Version 1 (first two bytes): 0x840 bytes, CRC (as the header's) of +0x20-+0x83F at +2. `confirmed`. It holds the icon
and the titles a console menu shows; nothing in the engine needs it.

## In the engine

`src/rom` reads all of the above from the image with every read bounds-checked and refuses any game code or version but
this ROM's ([architecture.md](../architecture.md) D4).
