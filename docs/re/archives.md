# Archives and compression

ROM as in [rom.md](rom.md). Evidence, static, checked 2026-12-06:

- `tools/re/check_archives.py ROM.nds`: every archive (215 files, and 2 archives stored as members of another), 53,586
  members, passes every claim marked `confirmed` in the first part.
- `tools/re/check_compression.py ROM.nds`: decodes every compressed member (2,462) and passes every claim marked
  `confirmed` in the second part.

## The archive (NARC)

215 of the 462 files, and nearly all of the game's data. Little-endian. A 16-byte header, then three chunks, each
starting with its four-byte tag and its size in bytes (counting those 8). `confirmed` for every line.

| Offset | Size | Field |
|---|---|---|
| 0x00 | 4 | `NARC` |
| 0x04 | 2 | Byte order mark, bytes FE FF |
| 0x06 | 2 | Version 0x0100 |
| 0x08 | 4 | File size: exactly the file's size |
| 0x0C | 2 | Header size, 16 |
| 0x0E | 2 | Chunk count, 3 |

Chunks, in this order, ending exactly at the end of the file:

1. **`BTAF`**, the allocation table: tag, size, a 2-byte member count, 2 zero bytes, then 8 bytes a member: start and
   end (exclusive) of its data, as offsets into the image chunk's data. Its size is exactly 12 + 8 × count.
2. **`BTNF`**, names: always 16 bytes. Its 8 bytes of data are one directory entry, laid out as in the FNT
   ([rom.md](rom.md)), saying: one directory, first id 0, name list at offset 4. The byte at offset 4 is zero, so the
   list is empty. No archive in this ROM names its members; members are known by index only.
3. **`GMIF`**, the image: tag, size, then the members' data. The first member starts at 0; each next member starts at
   the previous one's end rounded up to a multiple of 4; the gaps are 0xFF. The chunk ends at the last member's end
   rounded up to 4, padded with 0xFF.

Members may be empty (start = end): 665 are, in five archives. Two members of one archive are archives themselves,
with the same layout. Note the byte order mark: archives store FE FF, while the graphics and model files inside them
store FF FE (next section). Readers should check the bytes, not a value.

Archive files' names end in `.narc` except one (`.arc`); one file whose name ends in `.narc` is not an archive.
Don't go by the name: go by the tag.

## What members look like

Most members are either **tagged files** with a common 16-byte header, or **untagged data**. Tagged files start with
a 4-byte tag of capitals and digits, a byte order mark FF FE, a 2-byte version, their size, a 2-byte header size and a
chunk count. Each one's size field is exactly the member's size (`confirmed`: all 14,706 stored as they are, and the
2,462 compressed ones once decoded), so a member holds one
file and nothing else. Those formats are for later work: 2D tiles, palettes,
screens, cells and cell animations; 3D models, textures and their animations; particles; sound. [files.md](files.md)
says where each kind is.

## Compression

One scheme is in use: the console BIOS's **LZ type 0x10** ("LZ10"). It is found only inside archive members: no file
of the file system, no overlay (rom.md) and not the ARM9 code is compressed. `confirmed` for each line unless marked.

Stream:

- A 4-byte header: byte 0 is 0x10; bytes 1-3 are the decoded size.
- Then groups: a flag byte, and up to eight items, the first for the flag byte's top bit. A clear bit is one literal
  byte, copied to the output. A set bit is two bytes, *a* then *b*: copy (*a* >> 4) + 3 bytes from
  ((*a* & 0xF) << 8 | *b*) + 1 bytes back in the output, one byte at a time (so a copy may overlap what it writes).
- Decoding stops when the output has the decoded size, even in the middle of a group. No copy in this ROM reaches
  before the start of the output or past the decoded size.

**Which members are compressed.** Nothing in an archive marks a member as compressed; only the code that reads it
knows. The rule used here: a member is LZ10 when its first byte is 0x10, its declared size is not zero, it decodes to
exactly that size, and what follows the stream is nothing, or zero bytes up to the next multiple of 4. By this rule
2,462 members are compressed: 2.9 MB of stream decoding to 11.7 MB.

Evidence that the rule picks exactly the compressed ones: every member it picks decodes to one tagged file (as above)
whose size field is the decoded size, and none of those members reads as a tagged file before decoding (`confirmed`).
Of the 340 other members whose first byte is 0x10, none decodes cleanly under the rule; they are untagged data that
happens to start with 0x10 (`likely`). Decoded members are all 2D graphics: tiles 1,291, screens 466, cells 353, cell
animations 352. Palettes are never compressed. Archives mix compressed and plain members freely, even of one kind.

Other BIOS schemes (LZ type 0x11, Huffman 0x24 and 0x28, run-length 0x30) were looked for in a survey and are not in
use: the only members starting with 0x11 that decode are 8 bytes declaring a size of zero (`likely`; no checker).
Whether the game's code can decode them at all is unknown and does not matter here.

## In the engine

`src/fs` reads archives and decodes LZ10 with every read bounds-checked. It returns an error when the header, the
chunks or a member's range break the layout above; it does not check padding bytes, which it never reads. It applies
the same compression rule to tell compressed members from plain ones. `tests/fs_test.cpp`, with `PT_ROM` set to the
player's ROM, reads every archive and member and expects the counts above.
