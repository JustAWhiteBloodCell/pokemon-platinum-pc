# 3D animations (BCA0, BMA0, BTA0, BTP0, BVA0)

The layouts of the five animation kinds that move a model, and what each does to it. ROM `CPUE` rev 0. Evidence,
static, checked 2026-12-06:

- `tools/re/check_models.py ROM.nds` reads all 183 `BCA0`, 24 `BMA0`, 98 `BTA0`, 72 `BTP0` and 3 `BVA0` files of the ROM
  and passes the `confirmed` claims on the containers, the headers, joints, tracks and rotations, and the tracks and
  keys of the other four kinds.

Every other `confirmed` row names its own run or test, or says no checker tests it.

What the kinds do to a model is a `guess` from their layouts and names, except where a section says a harness run
shows it ([field-moves.md](field-moves.md), Break).

## Joint animation (BCA0)

An animation moves a model's nodes: for each node and each frame, a translation, a rotation and a scale that replace
the node's own (`confirmed`, [Joints](#joints)).

The container is the one in [models.md](models.md#the-container). `confirmed`:

| Fact | Value |
|---|---|
| Version | 1 |
| Blocks | one, `JNT0` |
| `JNT0` | a dictionary of animations; 4-byte entries: the animation's offset from the block's start |
| Animations a file | always one |

### Animation header

| Offset | Size | Field |
|---|---|---|
| 0x00 | 4 | `J`, 0, `A`, `C`. `confirmed` |
| 0x04 | 2 | Frame count. `confirmed` non-zero |
| 0x06 | 2 | Joint count |
| 0x08 | 4 | 0, or 1 in 11 animations. Not known; `guess`: whether it loops |
| 0x0C | 4 | Offset of the pivot table |
| 0x10 | 4 | Offset of the rotation matrix table |
| 0x14 | 2 x joints | Offset of each joint's data |

Offsets are from the start of the animation. The parts, in order, `confirmed`:

1. The header.
2. Joint data, aligned to 4.
3. The pivot table.
4. The matrix table.
5. Track data, which ends the block (or 2 bytes before it).

### Joints

A joint starts with a 32-bit tag. Its top byte is the joint's own index: joint i moves node i of the model
(`confirmed`).

The tag's bits: `confirmed` that the parts named add up to exactly the joint's data and that bits 2, 7, 10 and 14-23
are always zero.

| Bit | Meaning |
|---|---|
| 0 | No data: none of the three parts |
| 1 | No translation |
| 3, 4, 5 | Translation x, y, z is constant: 4 bytes, the value. Else a track: 8 bytes |
| 6 | No rotation |
| 8 | Rotation is constant: 4 bytes, a rotation index ([Rotations](#rotations)) and two zero bytes. Else a track: 8 bytes |
| 9 | No scale |
| 11, 12, 13 | Scale x, y, z is constant: 8 bytes, the value and its inverse. Else a track: 8 bytes |
| 2, 7, 10, 14-23 | Always zero |

A part that is absent is none; the node's own value is not taken. `confirmed`:

| Part absent | Value |
|---|---|
| Translation | no translation |
| Rotation | no rotation |
| Scale | 1 |

Evidence: `tools/harness/model_joint_parts.py` takes away one part at a time, in RAM, from a joint of three buildings
whose nodes have their own value for that part. Each picture is the one with the part constant at none, pixel for
pixel, and differs from the one with the node's own value. Bit 0 does the same for all three parts.

| Building | Part its node has its own |
|---|---|
| 424 | translation |
| 540 | rotation |
| 213 | scale |

No model that play draws moves by this rule (a scan of the ROM on 2026-12-23, not a checker):

- In each of the 82 pairs of a building and a joint animation that bm_anime_list.narc names, a part that is absent is
  none in the node too.
- So too in the other archives whose joint animations play draws (hiden_effect, ev_pokeselect, titledemo).

### Tracks

A track is two words: information, then the offset of its values from the start of the animation. `confirmed`:

| Information bits | Meaning |
|---|---|
| 0-15 | The first frame, always 0 |
| 16-27 | The last frame, always the frame count |
| 29 | Values are 16-bit instead of 32-bit. Rotation tracks never set it |
| others | Zero |

With no bit for a step, every frame has its value: there is nothing to interpolate.

| Track | A frame's value |
|---|---|
| Translation | 32-bit fixed point, or 16-bit with bit 29 |
| Scale | the value and its inverse, 32-bit each, or 16-bit each with bit 29 |
| Rotation | a 16-bit rotation index |

`confirmed`: the values of different tracks never overlap, unless two tracks share the same values whole (261 do;
`check_models.py` tests that count).

### Rotations

A rotation index, `confirmed` that every index used is inside its table:

| Bits | Meaning |
|---|---|
| 15 | Set: an entry of the pivot table. Clear: an entry of the matrix table |
| 0-14 | The entry |

**Pivot table**, 6 bytes an entry: a half-word of bits, then A, then B. The rotation is built as for a model's node
([models.md](models.md#nodes)). `confirmed`: A and B are a unit pair, the other bits are zero, and every one of the
24,538 entries used is a rotation of determinant 1.

| Bits of the half-word | Meaning |
|---|---|
| 0-3 | The pivot's position (0-8) |
| 4 | The pivot's sign |
| 5, 6 | The sign flips of C and D |

**Matrix table**, 10 bytes an entry: five half-words. The third row is the cross product of the first two.
`confirmed`: read so, the first two rows are orthonormal within 2/4096 in every one of the 6,876 entries used.

| Half-word | Top 13 bits (signed, 12 fraction bits) |
|---|---|
| 1st | first row, first element |
| 2nd | first row, second element |
| 3rd | first row, third element |
| 4th | second row, first element |
| 5th | second row, second element |

The low 3 bits of the five make the second row's last element: 13 bits, signed, 12 fraction bits. From the highest:

1. Bit 0 of the fifth half-word (the sign).
2. The low 3 bits of the first.
3. The low 3 bits of the second.
4. The low 3 bits of the third.
5. The low 3 bits of the fourth.

Bits 1 and 2 of the fifth half-word are always 0.

## The other three: shared layout

Offsets below are from the animation's start. `confirmed`:

| Fact | Value |
|---|---|
| Version | 1 |
| Blocks | one: `MAT0` (`BMA0`), `SRT0` (`BTA0`) or `PAT0` (`BTP0`) |
| Block's dictionary | holds one animation; 4-byte entries: its offset from the block's start |
| Animation's tag | `M`, 0, then `AM` (`MAT0`), `AT` (`SRT0`) or `PT` (`PAT0`) |
| Half-word 4 | the frame count, non-zero |
| Half-word 6, `BMA0` and `BTA0` | 0 or 1; meaning not known |
| A second dictionary | by material name, says what each material does |
| Every track's frame count | the animation's |
| Track values | no track's values overlap another's unless shared whole |

No track has a bit for a step: every frame has its value.

### Material animation (BMA0, block MAT0)

The material dictionary is at animation + 8, 20-byte entries: five tracks of 4 bytes. The order is a `guess`, except
that alpha is last: its values are 0-31 and it is the track that changes in 50 of 61.

| Track | Assumed meaning |
|---|---|
| 1 | diffuse |
| 2 | ambient |
| 3 | specular |
| 4 | emission |
| 5 | alpha |

A track is a half-word V and a half-word of information. `confirmed`:

| Information bits | Meaning |
|---|---|
| 0-12 | The frame count |
| 13 | V is the value for every frame |
| 14-15 | Zero |

Without bit 13, V is the offset of one value a frame: a byte for alpha (0-31), a half-word for a color (BGR555, bit 15
clear). `confirmed`.

### Texture SRT animation (BTA0, block SRT0)

The material dictionary is at animation + 8, 40-byte entries: five tracks of 8 bytes. The order is a `guess` from the
values: the third is always a rotation (below).

| Track | Assumed meaning |
|---|---|
| 1 | scale S |
| 2 | scale T |
| 3 | rotation |
| 4 | translation S |
| 5 | translation T |

A track is a half-word frame count, a half-word of flags, and a word W. `confirmed`:

| Flag bit | Meaning |
|---|---|
| 13 | W is the value for every frame |
| 12 | For a track that is not constant, its values are 16-bit instead of 32-bit |
| others | Never set |

Values are fixed point with 12 fraction bits. A rotation is two signed half-words, sine then cosine, a unit pair: W
itself when constant, else one pair a frame at offset W. `confirmed`.

**How it moves a coordinate**, in units of the texture: S is taken from s and T added to t, then each is multiplied
by its scale, the shift with it.

s' = (s - S) x scale S

t' = (t + T) x scale T

So where S falls the picture goes left on a texture whose s runs right, and where T falls, down. `confirmed` for model 242 by
`tools/harness/model_texture_srt.py`, which measures the drawn water's shift (the old sign of S would fail it); the
other rows were compared once by eye (2026-12-25), and a run covers only model 242. `check_models.py` tests the track
values below:

| Model, zone | Tracks S, T over a round | In the game | Direction |
|---|---|---|---|
| 242, the Pastoria Gym's water (122) | 0 to -1, 0 to -1, 121 frames | 2 pixels left and 2 down in 16 frames | `confirmed`, `model_texture_srt.py` (direction only) |
| 158, lights on a console (305) | 0 to 2, none, 61 frames | right, 1 pixel in 4 frames | `likely`: seen by eye; the lights face the camera, so a run cannot read their axes from x and z |
| 455, a pool (373) | both 0 to -0.5, both scales 2, 450 frames | left and down, 1 pixel in 32 frames: twice the track | `likely`: seen by eye |

Every scale in the ROM's files is constant.

| Claim | Confidence | Evidence |
|---|---|---|
| The scale is from the texture's corner, not its middle | `likely` | the pool's picture lies so on both axes if its round is about 55 frames in as the film begins, which is not measured |
| A turn is about the middle, and comes before the shift | `guess` | the only turn compared, the Great Marsh's mud by its materials' own matrix (models.md), is a quarter, and its picture is the same turned about the corner or the other way |

### Texture pattern animation (BTP0, block PAT0)

`confirmed`. Offsets from the animation's start (the places are those `tools/re/check_models.py` reads):

| Offset | Size | Field |
|---|---|---|
| 4 | 2 | The frame count |
| 6 | 1 | T, a byte: the number of texture names |
| 7 | 1 | P, a byte: the number of palette names |
| 8 | 2 | Offset of T texture names, 16 bytes each |
| 10 | 2 | Offset of P palette names, 16 bytes each, right after the texture names |
| 12 | | The material dictionary, 8-byte entries |

A material entry, `confirmed`:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | The key count |
| 2 | 2 | Zero |
| 4 | 2 | The key count over the frame count, in 1/4096ths |
| 6 | 2 | The keys' offset |

A key is 4 bytes, `confirmed`:

| Field | Range |
|---|---|
| The frame it starts at (half-word) | the first is 0, then rising, below the frame count |
| A texture index | below T |
| A palette index | below P |

A material wears the texture and palette of the last key at or before the frame (a `guess`).

### Node visibility animation (BVA0, block VIS0)

After the frame count, `confirmed` (three files):

1. A half-word node count.
2. A half-word size of the animation.
3. A zero half-word.
4. At + 12, one bit a node a frame, frame after frame with no padding between, to the next whole word.

The lowest bit of a byte comes first, and 1 draws the node (`likely`: read so, demo_tengan_gra.narc member 81 shows
one more node of its glow after another, as the scene of command 763 does).

The engine drops a triangle whose first corner's node is not drawn.
