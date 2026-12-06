# The ROM

ROM: game code `CPUE`, maker `01`, version 0, SHA-1 `ce81046eda7d232513069519cb2085349896dec7`, 128 MiB file.
Read statically from the header on 2026-12-06 (`confirmed`, static; no checker yet, [O1](../open-items.md)).

The header is the standard DS cartridge header: little-endian, 0x200 bytes at offset 0.

| Offset | Size | Field | This ROM |
|---|---|---|---|
| 0x000 | 12 | Title, ASCII, NUL-padded | a 10-character title |
| 0x00C | 4 | Game code | `CPUE` |
| 0x010 | 2 | Maker code | `01` |
| 0x014 | 1 | Capacity, 128 KiB << n | 10 (128 MiB) |
| 0x01E | 1 | Version | 0 |
| 0x020 | 4×4 | ARM9 code: ROM offset, entry, RAM address, size | 0x4000, 0x02000800, 0x02000000, 0x1023F8 |
| 0x030 | 4×4 | ARM7 code: same | 0x409800, 0x02380000, 0x02380000, 0x277FC |
| 0x040 | 2×4 | File name table: offset, size | 0x431000, 0x1BB4 |
| 0x048 | 2×4 | File allocation table: offset, size (8 bytes a file: start, end) | 0x432C00, 0xE70 (462 files) |
| 0x050 | 2×4 | ARM9 overlay table: offset, size (32 bytes an overlay) | 0x106600, 0xF40 (122 overlays) |
| 0x058 | 2×4 | ARM7 overlay table | none |
| 0x068 | 4 | Icon and title (banner) offset | 0x433C00 |
| 0x080 | 4 | Bytes in use | 0x63C303C |

The engine refuses any other game code or version until it has been checked ([architecture.md](../architecture.md) D4).
