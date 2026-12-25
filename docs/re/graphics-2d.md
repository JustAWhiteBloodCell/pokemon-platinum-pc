# 2D graphics

The five 2D formats: tiles, palettes, screens (background tile maps), cells (sprites built from tiles) and cell
animations; and the scrambling on battle and trainer sprites. ROM as in [rom.md](rom.md); the claims come from the
ROM's files and our converter's pictures, with no harness run, so no start state or CPU mode applies.

Where the files are: [files.md](files.md). Compression (LZ10, on many of them): [archives.md](archives.md).

## Evidence

`tools/re/check_g2d.py ROM.nds` (static, 2026-12-06) passes the `confirmed` layouts, value ranges and file counts, and
the unscrambling of the sprites:

| Checker fact | Value |
|---|---|
| Files covered | every 2D file of the ROM, loose or in an archive (nested ones too), compressed or stored: 16,087 |
| Bytes | each file is read to its last byte; every byte belongs to exactly one part named below, or to padding of the stated value |

Every other `confirmed` row names its own run or test, or says no checker tests it.

| Kind of claim | Confidence | Evidence |
|---|---|---|
| Layouts and value ranges | `confirmed` | the checker, as above |
| What a field does on the console, where our converter's output looks right | `likely` | drawn by `pt_g2d` and looked at in `.harness/`: battle sprites, a trainer sprite assembled from its cell (one-dimensional tiles and the VRAM transfer part), and screens |
| What a field does on the console, where nothing shows it | `guess` | none |

The [Harness questions](#harness-questions) list what needs the running game.

| Tag | Files | Compressed | Chunks |
|---|---|---|---|
| `RGCN` tiles | 8,220 | 1,291 | `RAHC`, then `SOPC` in 854 |
| `RLCN` palettes | 4,251 | never | `TTLP`, then `PMCP` in 482 |
| `RCSN` screens | 1,001 | 466 | `NRCS` |
| `RECN` cells | 814 | 353 | `KBEC`, `LBAL`, `TXEU` |
| `RNAN` cell animations | 801 | 352 | `KNBA`, `LBAL`, `TXEU` |

## Common layout

All `confirmed`; no checker tests the version of the formats other than tiles (O299). Little-endian.
The file fills exactly with the header and then the chunks.

The header is the common 16-byte header of [archives.md](archives.md), these fields in order:

1. Tag
2. FF FE
3. Version
4. File size
5. 16
6. Chunk count

| Chunk part | Size |
|---|---|
| Tag | 4 bytes |
| Size, counting its own 8 bytes | 4 bytes |
| Data | the rest |

| Versions | Files |
|---|---|
| 1.0 or 1.1 | tiles |
| 1.1 | all tiles with `SOPC` |
| 1.0 | the other formats |

Offsets inside a chunk count from the start of the chunk's data (after its 8-byte head), unless said otherwise.

**One exception**: `data/dp_areawindow.NCGR`.

| Fact | Confidence |
|---|---|
| It stores 00 00 for the byte order mark | `confirmed` |
| Its file size and chunk size are each 8 less than the bytes they span | `confirmed` |
| It is an older version of the format | `guess` |
| The file is unused (the `pl_` naming in [files.md](files.md)) | `guess` |

## Tiles (`RGCN`)

`RAHC` data:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Height in tiles, or 0xFFFF |
| 2 | 2 | Width in tiles, or 0xFFFF |
| 4 | 4 | Depth: 3 is 4 bits a pixel (32 bytes a tile), 4 is 8 bits (64 bytes a tile) |
| 8 | 4 | Mapping: 0 when the sizes are given; else 0x10, 0x100010 or 0x200010 |
| 12 | 4 | Layout: 0 or 1 when the sizes are given, 0 or 0x100 when not |
| 16 | 4 | Data size, whole tiles |
| 20 | 4 | 24: the data's offset |
| 24 | | Pixel data, to the chunk's end |

`confirmed`:

- Both sizes are given or neither.
- When given, height × width tiles fill the data exactly.

**Meanings**:

| Meaning | Confidence | Evidence |
|---|---|---|
| Pixels in a tile are rows of 8, top first | `likely` | the battle sprites come out right only with this reading |
| At 4 bits, the low nibble is the left pixel | `likely` | same |
| Pixel value 0 is transparent | `likely` | same |
| Layout 1 stores the image row by row across the whole width, not tile by tile | `likely` | same |
| Mapping says the tile index step for cells | `guess` | the hardware's sprite modes |
| What layout 0x100 means | `guess` | none |

Sizes not given (0xFFFF) means the tiles are for cells, picked by index.

**`SOPC`** (854 files), 8 bytes, `confirmed`:

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | 0 |
| 4 | 2 | Width in tiles |
| 6 | 2 | Height in tiles |

- The 8 bytes fill the chunk's data (`confirmed`).
- When the tile chunk gives sizes too, the two agree (`confirmed`).
- The sizes are the size the tool saw (`guess`).

## Palettes (`RLCN`)

`TTLP` data, `confirmed`:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Depth, 3 or 4 as in tiles |
| 2 | 2 | 0, or 10 (2,148 battle sprite palettes; no checker tests that count (O299)) |
| 4 | 4 | 0, or 1 (64 files, all of depth 4, which no checker tests (O299); extended palettes is a `guess`) |
| 8 | 4 | A size; **not** the size of the colours: in 382 files it differs |
| 12 | 4 | 16: the colours' offset |
| 16 | | Colours, 2 bytes each, to the chunk's end, whole rows of 16 |

| Colour fact | Confidence | Evidence |
|---|---|---|
| Colour count without `PMCP`: 16, 256 or 4,096 (16 × 256) | `confirmed` | checker |
| 5 bits each of red (low), green and blue | `likely` | sprites look right |
| Bit 15 is ignored | `guess` | none; bit 15 is set in some colours |

**`PMCP`** (482 files), `confirmed`:

| Order | Field |
|---|---|
| 1 | 2-byte count *n* |
| 2 | 0xBEEF |
| 3 | the number 8 |
| 4 | *n* 2-byte slot numbers, ascending, below 16 |

- The colours hold exactly *n* palettes: 16 colours each at depth 3, 256 at depth 4 (`confirmed`).
- Palette *k* of the file goes to slot *k* of the hardware's 16, and the rest are left alone (`guess`).

## Screens (`RCSN`)

`NRCS` data, these fields in order, `confirmed`:

| Order | Size | Field |
|---|---|---|
| 1 | 2 | Width in pixels, a multiple of 8 |
| 2 | 2 | Height in pixels, a multiple of 8 |
| 3 | 4 | Kind |
| 4 | | The entries' size |
| 5 | | One entry per tile, row by row |
| 6 | | Zero padding to 4 bytes |

| Kind | Files | Entry |
|---|---|---|
| 0, 1, 2 | 927 | 2 bytes: tile index (10 bits), flip x, flip y, palette (4 bits) |
| 0x20002 | 57 | 2 bytes, as above (`guess`: 256-colour, rotating background) |
| 0x10001 | 17 | 1 byte: tile index |

Entry fields are `likely`: screens drawn with them in `pt_g2d` look right.

**Order beyond 256 pixels wide**:

| Kinds | Order | Confidence | Evidence |
|---|---|---|---|
| 0-2 | the hardware's 32 × 32-tile blocks one after another | `likely` | of the 54 wide screens where a test of edge continuity decides, 43 prefer it |
| 0x20002 | plain rows | `likely` | same test |

What kinds 0, 1 and 2 change is a `guess`: 1 could be 256 colours.

## Cells (`RECN`)

`KBEC` data, `confirmed`:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Cell count *n* |
| 2 | 2 | 0: 8-byte cell records; 1: 16-byte records with bounds |
| 4 | 4 | 24: the records' offset |
| 8 | 4 | Mapping, 0-2 (`guess`: the tile index step, ×1, ×2, ×4 of 32 bytes) |
| 12 | 4 | Offset of the VRAM transfer part, or 0 |
| 16 | 4 | 0 |
| 20 | 4 | Offset of the cells' `TACU`, or 0 |

**Cell record**:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | OAM count |
| 2 | 2 | Attribute word (`guess`: flags for bounds and rotation) |
| 4 | 4 | Offset into the OAM area, which follows the records |
| 8 | 2 | 16-byte records only: x max, signed |
| 10 | 2 | 16-byte records only: y max, signed |
| 12 | 2 | 16-byte records only: x min, signed |
| 14 | 2 | 16-byte records only: y min, signed |

- min ≤ max for every cell with OAM.
- The OAM entries of the cells follow one another in order, 6 bytes each. Then 0 or 2 zero bytes.

**OAM entries**: the console's three sprite attribute words (`likely`). 13,664 in all.

| Word | Fields |
|---|---|
| First | y (8 bits), rotation, shape |
| Second | x (9 bits, signed), flips, size |
| Third | tile index (10 bits), priority, palette |

Shape is never 3, which the hardware does not allow (`confirmed`).

**VRAM transfer** (145 files), `confirmed`:

| Order | Field |
|---|---|
| 1 | the largest size |
| 2 | 8 |
| 3 | per cell: a 4-byte offset and size |

- Each cell's range follows the one before (`confirmed`).
- The ranges are the tiles each cell needs, copied in when the cell is shown (`guess`).

**`TACU`** (116 files), `confirmed`:

| Order | Field |
|---|---|
| 1 | tag |
| 2 | size |
| 3 | *n* |
| 4 | 1 |
| 5 | 8 |
| 6 | one offset per cell, to a 4-byte value |

All the values are zero (`confirmed`).

## Cell animations (`RNAN`)

`KNBA` data, `confirmed`:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Sequence count *n* |
| 2 | 2 | Frame count, all sequences together |
| 4 | 4 | 24: the sequences' offset |
| 8 | 4 | Frames' offset: after 16 bytes a sequence |
| 12 | 4 | Elements' offset: after 8 bytes a frame |
| 16 | 4 | 0 |
| 20 | 4 | Offset of the `TAAU`, or 0 |

**Sequence**, 16 bytes, these fields in order:

1. Frame count
2. Loop frame (below the count)
3. Element kind (0-2)
4. 1
5. Play mode (1 or 2)
6. The byte offset of its first frame

The sequences' frames lie one after another, in order.

**Frame**, 8 bytes, these fields in order:

1. An element's offset
2. A 2-byte duration
3. 0xBEEF

**Elements** are of the sequence's kind, and frames may share one:

| Kind | Bytes | Layout (`confirmed` where marked) and guess |
|---|---|---|
| 0 | 2 | cell index |
| 1 | 16 | cell index; then guess: 2-byte rotation, 4-byte scale x and y (0x2000 the most common), 2-byte x and y |
| 2 | 8 | cell index, 0xBEEF (`confirmed`), then guess: 2-byte x and y |

| Fact | Confidence |
|---|---|
| Padding between elements and after the last is 0xCC (or 0, two bytes at the very end) | `confirmed` |
| Duration is in frames of the display (60 a second) | `guess` |
| Play mode 1 is once, 2 is loop | `guess` |

**`TAAU`** (116 files), `confirmed`:

| Order | Field |
|---|---|
| 1 | tag |
| 2 | size |
| 3 | *n* |
| 4 | 1 |
| 5 | 8 |
| 6 | per sequence, 12 bytes: its frame count, 0xBEEF, an offset to a value (always zero), and an offset to a list of one offset per frame, each to a 4-byte value |

Ten files have non-zero frame values (`confirmed`; no checker tests it (O299)). Meaning unknown.

## Labels and `TXEU`

Cells and animations end in `LBAL`, then `TXEU`. `confirmed`:

| Chunk | Data |
|---|---|
| `LBAL` | *k* 4-byte offsets, then *k* zero-ended names one after another, then zero padding under 4 bytes; *k* need not be the cell count |
| `TXEU` | 4 zero bytes |

The names are the makers' and are never printed or stored by our tools.

## Scrambled sprites

The battle sprites and trainer sprites store their pixels scrambled. `confirmed` by the checker on all 4,026 such
files: after unscrambling, at least a quarter of the 2-byte words are zero (blank pixels). Under a wrong key, about
one word in 65,536 would be.

**Which files**:

| Files | Scrambled |
|---|---|
| tiles with layout 1 in `pl_pokegra`, `pl_otherpoke`, `trfgra` and `trbgra` | yes |
| tiles with layout 1 in the leftovers `pokegra` and `otherpoke` | yes |
| the 116 other tiles of the trainer archives (layout 0x100) | no, plain |

Nothing in a file says it is scrambled; the reader is told by the archive.

**How**: read the pixel data as 2-byte words.

1. The key starts as the first word. In `pokegra` and `otherpoke` it starts at the last word and runs backward.
2. Each word is XORed with the key.
3. Then the key becomes, kept to 16 bits:

       key = key × 0x4E6D + 0x6073

The first word therefore always reads 0.

**Exception**: the first four members of `pl_pokegra` and of `pokegra`.

| Fact | Confidence |
|---|---|
| They are blank under another constant, 0xEDF9 in place of 0x6073 | `confirmed`; no checker tests it (O299) |
| They read as noise under the rule | `confirmed` |
| They are an unused first creature | `guess` |
| They are never shown | `guess` |

Where the code does this was not looked for. The constants come from the data: blank sprite words are the key
itself.

`pl_pokegra` has six members per creature (`guess`, from what they show):

| Member | Shows |
|---|---|
| 1 | back |
| 2 | back |
| 3 | front |
| 4 | front |
| 5 | normal palette |
| 6 | alternate palette |

Also a `guess`: one of each back or front pair is empty for single-form creatures.

## In the engine

| Part | Does |
|---|---|
| `src/formats/g2d.*` | reads all five formats, refusing what the checker refuses as layout, and unscrambles sprites |
| `src/convert/g2d.*` | turns tiles with a palette into an RGBA image: plain tiles, screens, and cells (one cell, or an animation frame); through the cache (`g2d-rgba`) |
| `tests/g2d_test.cpp` | builds files in the test, truncates and corrupts them; with `PT_ROM` set, it reads every 2D file of the ROM |
| `pt_g2d` | shows any 2D file by archive and index: palette selectable, screens and cells assembled, animations played |

The `likely` claims above were looked at with `pt_g2d`. When not told, it draws a file with the nearest tiles,
palette or cells in the same archive: a guess, since the game picks them from tables not yet found.

## Harness questions

1. Cells: confirm the tile index step per mapping (0-2) by watching the sprite VRAM when a menu shows a cell.
2. Wide screens: confirm the 32 × 32 block order by reading BG VRAM while a battle background shows.
3. Palettes: what `PMCP` slots do, and whether bit 15 of a colour matters.
4. Animations: the duration unit, the play modes, and what the element's rotation and scale words mean.
5. Scrambled sprites: confirm the unscrambled pixels against VRAM in battle, and whether the four blank members are
   ever shown.
6. Tiles: what layout 0x100 changes, and screen kinds 0-2.
