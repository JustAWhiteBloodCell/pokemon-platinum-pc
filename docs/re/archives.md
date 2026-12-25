# Archives and compression

The game's archive container (NARC) and the one compression scheme inside it. ROM as in [rom.md](rom.md). All
evidence is static (the ROM file, no harness run), checked 2026-12-06:

| Checker | Covers | Passes |
|---|---|---|
| `tools/re/check_archives.py ROM.nds` | every archive: 215 files, and 2 archives stored as members of another; 53,586 members | the `confirmed` header, chunk, member-range and padding rules, the nested archives, and each tagged member's size field in the first part |
| `tools/re/check_compression.py ROM.nds` | decodes every compressed member (2,462) | the `confirmed` stream, rule, counts, decoded kinds and the two claims about the rule in the second part |

`tools/re/check_rom.py` ([rom.md](rom.md)) checks the row on ARM9 code. Every other `confirmed` row names its own
run or test, or says no checker tests it.

## The archive (NARC)

215 of the 462 files, and nearly all of the game's data. Little-endian. A 16-byte header, then three chunks.
`confirmed` for every line; `check_archives.py` tests each, the empty members, the file names and the FF FE of the
files inside included.

| Offset | Size | Field |
|---|---|---|
| 0x00 | 4 | `NARC` |
| 0x04 | 2 | Byte order mark, bytes FE FF |
| 0x06 | 2 | Version 0x0100 |
| 0x08 | 4 | File size: exactly the file's size |
| 0x0C | 2 | Header size, 16 |
| 0x0E | 2 | Chunk count, 3 |

Each chunk starts with its four-byte tag and its size in bytes (counting those 8). The chunks come in this order and
end exactly at the end of the file:

| # | Tag | Chunk | After tag and size | Size |
|---|---|---|---|---|
| 1 | `BTAF` | allocation table | a 2-byte member count, 2 zero bytes, then 8 bytes a member | exactly 12 + 8 × count |
| 2 | `BTNF` | names | 8 bytes: one directory entry | always 16 |
| 3 | `GMIF` | image | the members' data | ends at the last member's end rounded up to 4 |

| Chunk | Rule |
|---|---|
| `BTAF` | A member's 8 bytes are the start and end (exclusive) of its data, as offsets into the image chunk's data |
| `BTNF` | The directory entry is laid out as in the FNT ([rom.md](rom.md)) and says: one directory, first id 0, name list at offset 4 |
| `BTNF` | The byte at offset 4 is zero, so the name list is empty. No archive in this ROM names its members; members are known by index only |
| `GMIF` | The first member starts at 0 |
| `GMIF` | Each next member starts at the previous one's end rounded up to a multiple of 4; the gaps are 0xFF |
| `GMIF` | The padding after the last member's end is 0xFF |

| Fact | Detail |
|---|---|
| Empty members | Members may be empty (start = end): 665 are, in five archives |
| Archives in archives | Two members of one archive are archives themselves, with the same layout |
| Byte order mark | Archives store FE FF; the graphics and model files inside them store FF FE ([next section](#what-members-look-like)). Readers should check the bytes, not a value |
| File names | Archive files' names end in `.narc` except one (`.arc`); one file whose name ends in `.narc` is not an archive. Go by the tag, not the name |

## What members look like

Most members are either **tagged files** with a common 16-byte header, or **untagged data**. A tagged file starts
with, in order:

1. a 4-byte tag of capitals and digits;
2. a byte order mark FF FE;
3. a 2-byte version;
4. its size;
5. a 2-byte header size;
6. a chunk count.

Each one's size field is exactly the member's size, so a member holds one file and nothing else (`confirmed`: all
14,706 stored as they are, and the 2,462 compressed ones once decoded).

Those formats are for later work: 2D tiles, palettes, screens, cells and cell animations; 3D models, textures and
their animations; particles; sound. [files.md](files.md) says where each kind is.

## Compression

One scheme is in use: the console BIOS's **LZ type 0x10** ("LZ10"). `confirmed` for each line unless marked.

| Where | Compressed |
|---|---|
| Archive members | some ([below](#which-members-are-compressed)); the only place |
| Files of the file system | none |
| Overlays ([rom.md](rom.md)) | none |
| ARM9 code | none |

### The stream

1. A 4-byte header: byte 0 is 0x10; bytes 1-3 are the decoded size.
2. Then groups: a flag byte, and up to eight items. The first item is for the flag byte's top bit.
3. A clear bit is one literal byte, copied to the output.
4. A set bit is two bytes, *a* then *b*: copy *length* bytes from *distance* bytes back in the output, one byte at a
   time (so a copy may overlap what it writes):

   length = (*a* >> 4) + 3

   distance = ((*a* & 0xF) << 8 | *b*) + 1

5. Decoding stops when the output has the decoded size, even in the middle of a group.

No copy in this ROM reaches before the start of the output or past the decoded size.

### Which members are compressed

Nothing in an archive marks a member as compressed; only the code that reads it knows. The rule used here: a member
is LZ10 when all of these hold:

1. its first byte is 0x10;
2. its declared size is not zero;
3. it decodes to exactly that size;
4. what follows the stream is nothing, or zero bytes up to the next multiple of 4.

| Count | Value |
|---|---|
| Members compressed by this rule | 2,462 |
| Their stream | 2.9 MB |
| Decoded | 11.7 MB |
| Decoded tiles | 1,291 |
| Decoded screens | 466 |
| Decoded cells | 353 |
| Decoded cell animations | 352 |

Decoded members are all 2D graphics, of the kinds above. Palettes are never compressed. Archives mix compressed and
plain members freely, even of one kind (`check_compression.py`: 30 archives mix, 8 of them within one kind).

That the rule picks exactly the compressed ones:

| Claim | Confidence |
|---|---|
| Every member the rule picks decodes to one tagged file ([as above](#what-members-look-like)) whose size field is the decoded size | `confirmed` |
| None of those members reads as a tagged file before decoding | `confirmed` |
| Of the 340 other members whose first byte is 0x10, none decodes cleanly under the rule; they are untagged data that happens to start with 0x10 | `likely` |

### Other BIOS schemes

LZ type 0x11, Huffman 0x24 and 0x28, and run-length 0x30 were looked for in a survey and are not in use: the only
members starting with 0x11 that decode are 8 bytes declaring a size of zero (`likely`; no checker). Whether the
game's code can decode them at all is unknown and does not matter here.

## In the engine

`src/fs` reads archives and decodes LZ10 with every read bounds-checked. `tests/fs_test.cpp`, with `PT_ROM` set to
the player's ROM, reads every archive and member and expects the counts above.

| Case | `src/fs` |
|---|---|
| The header, the chunks or a member's range break the layout above | returns an error |
| Padding bytes | not checked; it never reads them |
| Compressed or plain member | told apart by the same compression rule as above |
