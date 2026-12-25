# The ROM

The cartridge image: header, layout, ARM9 code, file tables, overlays and banner. Static: read from the file, not
observed in a running game, so there is no start state or CPU mode. Little-endian throughout.

ROM: game code `CPUE`, maker `01`, version 0, SHA-1 `ce81046eda7d232513069519cb2085349896dec7`, 128 MiB file.

Evidence: `tools/re/check_rom.py ROM.nds` (static) passes every claim marked `confirmed` here on this ROM, the only one
we have; checked 2026-12-06. The containers inside the file system are in [archives.md](archives.md); what the files
hold, in [files.md](files.md).

## Header

0x200 bytes at offset 0. Values are this ROM's.

| Offset | Size | Field | This ROM | Confidence |
|---|---|---|---|---|
| 0x000 | 12 | Title, ASCII, NUL-padded | a 10-character title | `confirmed` |
| 0x00C | 4 | Game code | `CPUE` | `confirmed` |
| 0x010 | 2 | Maker code | `01` | `confirmed` |
| 0x014 | 1 | Capacity: the image is 128 KiB << n | 10 (128 MiB, the file's size) | `confirmed` |
| 0x01E | 1 | Version | 0 | `confirmed` |
| 0x020 | 4×4 | ARM9 code: ROM offset, entry, RAM address, size | 0x4000, 0x02000800, 0x02000000, 0x1023F8 | `confirmed` (offset, size); others unchecked |
| 0x030 | 4×4 | ARM7 code: same | 0x409800, 0x02380000, 0x02380000, 0x277FC | `confirmed` (offset, size); others unchecked |
| 0x040 | 2×4 | File name table (FNT): offset, size | 0x431000, 0x1BB4 | `confirmed` |
| 0x048 | 2×4 | File allocation table (FAT): offset, size | 0x432C00, 0xE70 (462 files) | `confirmed` |
| 0x050 | 2×4 | ARM9 overlay table: offset, size | 0x106600, 0xF40 (122 overlays) | `confirmed` |
| 0x058 | 2×4 | ARM7 overlay table: offset, size | 0, 0: none | `confirmed` |
| 0x068 | 4 | Banner (icon and titles) offset | 0x433C00 | `confirmed` |
| 0x06C | 2 | Secure-area CRC | 0xF8B8 | not checked, see below |
| 0x080 | 4 | Bytes in use: the end of the last region | 0x63C303C | `confirmed` |
| 0x084 | 4 | Header size | 0x4000 | `confirmed` |
| 0x0C0 | 0x9C | Boot logo, the same on every cartridge | | |
| 0x15C | 2 | CRC of 0x0C0-0x15B | 0xCF56 | `confirmed` |
| 0x15E | 2 | CRC of 0x000-0x15D | 0xCE5E | `confirmed` |
| 0x160-0x1FF | | Zero, but byte 0x1BF | 0x40 at 0x1BF; meaning unknown | `confirmed` (values) |

Fields not listed (0x060-0x067, 0x070-0x07F, 0x088-0x0BF) hold the cartridge bus settings and ARM9/ARM7 hooks the
console uses while loading. The engine has no use for them and the checker reads none of them.

### CRCs

| Fact | Value |
|---|---|
| Algorithm of both CRCs (0x15C, 0x15E) | CRC-16 (CRC-16/MODBUS): reflected polynomial 0xA001, initial value 0xFFFF, no final xor |
| Range of the secure-area CRC | 0x4000-0x7FFF as the cartridge sends it, encrypted |
| Why it is not checked | this image holds that range decrypted, so the CRC does not match; checking needs the key |
| Engine use of the secure-area CRC | none |

## Layout of the image

Confidence `confirmed` for each row.

| Fact | Rule |
|---|---|
| Regions | the header, the ARM9 code, 12 bytes after the ARM9 code ([ARM9 code](#arm9-code)), the ARM7 code, the FNT, the FAT, the ARM9 overlay table, the banner (0x840 bytes: version 1) and the 462 files |
| Coverage | every byte up to the bytes-in-use word belongs to exactly one region or is padding; no two regions overlap |
| Region starts | a multiple of 0x200, for every region but the 12 bytes after the ARM9 code |
| Gaps between regions | 0xFF, each shorter than 0x200: padding to the next start |
| 0x200-0x3FFF | zero, except two windows of data, 0x378-0x39F and 0xF80-0xFFF, whose meaning is unknown |
| Past bytes-in-use | 0xFF to the end of the image |
| File order | not id order; read each file's place from the FAT |

## ARM9 code

Values in this section: `confirmed`. Meanings of parameter words 0-4 and 6: `guess`; nothing here depends on them.

**The 12 bytes after the ARM9 code:**

| Offset | Size | Value |
|---|---|---|
| 0 | 4 | 0xDEC00621 |
| 4 | 4 | offset of the module parameters, from the start of the ARM9 code |
| 8 | 4 | zero |

**Module parameters:** eight words inside the ARM9 code.

| Word | Meaning | This ROM |
|---|---|---|
| 0, 1 | addresses inside the ARM9 image | its last 0x18 bytes, a list of further blocks to copy at boot |
| 2-4 | addresses | |
| 5 | end address of the compressed part of the code; zero when the code is not compressed | zero: the ARM9 code is stored as it runs |
| 6 | version number | |
| 7 | 0xDEC00621 again | 0xDEC00621 |

## File allocation table

`confirmed`.

| Fact | Value |
|---|---|
| Entry | eight bytes a file: start offset, end offset (exclusive), both from the start of the image |
| Files | 462 |
| Empty files | none |
| File starts | each a multiple of 0x200 |

## File name table

Two parts: directory entries, then name lists. `confirmed`.

**Directory entries**: eight bytes each, one per directory. Directory *n* has id 0xF000 + *n*; the root is 0xF000.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | Offset of the directory's name list, from the start of the FNT |
| 4 | 2 | Id of the first file in the directory |
| 6 | 2 | For the root, the number of directories; for the others, the parent's id |

**Name lists**: entries one after another, ended by a zero byte. Each entry:

1. A byte *b*.
2. The name: the next *b* & 0x7F bytes, printable ASCII.
3. When *b* & 0x80: the entry is a subdirectory, and its id follows in two bytes.

Files take ids in the order they are listed, from the directory's first id up.

**On this ROM:**

| Fact | Value |
|---|---|
| Directories | 89, at most four levels below the root (`check_rom.py`) |
| Tree | each directory is reached once from the root and names its true parent (`check_rom.py`) |
| Name lists | start right after the directory entries and follow each other in directory order without gaps |
| End of the FNT | the last list ends at the FNT's size; 0xFF pads up to 3 bytes |
| Named files | 340: ids 122-461 |
| Unnamed files | ids 0-121: exactly the overlays |

## ARM9 overlays

Code loaded over each other at run time. The table has 32 bytes an overlay. Layout and values: `confirmed`.

| Offset | Field | This ROM | Confidence of the field's meaning |
|---|---|---|---|
| 0x00 | Overlay id | its index, 0-121 | |
| 0x04 | RAM address it loads to | 21 different addresses; 36 overlays share the most common (`check_rom.py`) | |
| 0x08 | Size in RAM | the file's size; multiple of 32 | |
| 0x0C | Size of zero-filled memory after it | multiple of 32 | `likely` (standard SDK layout, unobserved) |
| 0x10 | Start of its list of static initializers | inside the overlay | `likely` (standard SDK layout, unobserved) |
| 0x14 | End of that list | inside the overlay, a whole number of words after the start | `likely` (standard SDK layout, unobserved) |
| 0x18 | File id | its index | |
| 0x1C | Bits 0-23: compressed size; bit 24: compressed | zero for every overlay: none is compressed | |

| Fact | Value |
|---|---|
| Overlay sizes | 32 bytes to 0x49680 |
| All overlays together | 3.1 MB |

## Banner

`confirmed`. It holds the icon and the titles a console menu shows; nothing in the engine needs it.

| Fact | Value |
|---|---|
| Version | 1, in the first two bytes |
| Size | 0x840 bytes |
| CRC | at +2, over +0x20-+0x83F, the same CRC as the header's |

## In the engine

`src/rom` reads all of the above from the image with every read bounds-checked and refuses any game code or version but
this ROM's ([architecture.md](../architecture.md) D4).

## Open

- Which overlays run together, and when.
