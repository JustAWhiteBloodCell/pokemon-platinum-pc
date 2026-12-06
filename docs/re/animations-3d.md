# Joint animation (BCA0)

ROM `CPUE` rev 0. Evidence, static, checked 2026-12-06:

- `tools/re/check_models.py ROM.nds` reads all 183 `BCA0` files of the ROM and passes every claim marked `confirmed`
  here.

The container is the one in [models.md](models.md#the-container): a `BCA0` file has version 1 and one block, `JNT0`,
which holds a dictionary of animations (4-byte entries: the animation's offset from the block's start). Always one
animation. `confirmed`. An animation moves a model's nodes: for each node and each frame, a translation, a rotation and
a scale that replace the node's own. That they replace rather than add to it is a `guess`.

## Animation header

| Offset | Size | Field |
|---|---|---|
| 0x00 | 4 | `J`, 0, `A`, `C`. `confirmed` |
| 0x04 | 2 | Frame count. `confirmed` non-zero |
| 0x06 | 2 | Joint count |
| 0x08 | 4 | 0, or 1 in 11 animations. Not known; `guess`: whether it loops |
| 0x0C | 4 | Offset of the pivot table |
| 0x10 | 4 | Offset of the rotation matrix table |
| 0x14 | 2 x joints | Offset of each joint's data |

Offsets are from the start of the animation. In order, `confirmed`: header, joint data (aligned to 4), the pivot
table, the matrix table, then track data, which ends the block (or 2 bytes before it).

## Joints

A joint starts with a 32-bit tag. Its top byte is the joint's own index, so joint i moves node i of the model
(`confirmed` that it is the index; that it names the node is a `guess`). Bits, `confirmed` that the parts named add
up to exactly the joint's data and that bits 2, 7, 10 and 14-23 are always zero:

| Bit | Meaning |
|---|---|
| 0 | No data: the joint is not animated |
| 1 | No translation |
| 3, 4, 5 | Translation x, y, z is constant: 4 bytes, the value. Else a track: 8 bytes |
| 6 | No rotation |
| 8 | Rotation is constant: 4 bytes, a rotation index (below) and two zero bytes. Else a track: 8 bytes |
| 9 | No scale |
| 11, 12, 13 | Scale x, y, z is constant: 8 bytes, the value and its inverse. Else a track: 8 bytes |

A part that is absent keeps the node's own value (`guess`).

## Tracks

A track is two words: information, and the offset of its values from the start of the animation. Information:
bits 0-15 the first frame, always 0; bits 16-27 the last frame, always the frame count; bit 29 values are 16-bit
instead of 32-bit; the other bits zero. Rotation tracks never set bit 29. `confirmed`. With no bit for a step, every
frame has its value: there is nothing to interpolate.

| Track | A frame's value |
|---|---|
| Translation | 32-bit fixed point, or 16-bit with bit 29 |
| Scale | the value and its inverse, 32-bit each, or 16-bit each with bit 29 |
| Rotation | a 16-bit rotation index |

`confirmed`: the values of different tracks never overlap, unless two tracks share the same values whole (261 do).

## Rotations

A rotation index with bit 15 set names an entry of the pivot table, otherwise of the matrix table; bits 0-14 are
the entry. `confirmed` that every index used is inside its table.

**Pivot table**, 6 bytes an entry: a half-word with the pivot's position in bits 0-3 (0-8), its sign in bit 4 and the
sign flips of C and D in bits 5 and 6, then A and B. The rotation is built as for a model's node
([models.md](models.md#nodes)). `confirmed`: A and B are a unit pair, the other bits are zero, and every one of the
24,538 entries used is a rotation of determinant 1.

**Matrix table**, 10 bytes an entry: five half-words. Each holds a matrix element in its top 13 bits (signed, 12
fraction bits): the first row, then the first two of the second row. The low 3 bits of the five, the first word's
most significant, make a 15-bit number for the second row's last element, in eighths. The third row is the cross
product of the first two. `guess`: read as a signed 15-bit number, it makes the first two rows orthonormal in 5,796
of the 6,876 entries used. In the rest the element is 0.5 or more in size, and the rows are orthonormal only if its
sign is taken from elsewhere: the format cannot hold such a value as described, so either the description or the
game's handling is not yet understood. The engine takes the sign that makes the rows orthogonal, and says so; the
harness should settle it (open-items.md O20).
