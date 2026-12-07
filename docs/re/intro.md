# The intro

What the game does between NEW GAME and the bedroom: Rowan's talk, the choice of look and the naming screen, which
runs twice (the player, then the rival). The engine's screens are in [design/intro.md](../design/intro.md).

Where the code is came from the explainer session (rule 2), `likely` until a harness run below checks it: the talk is
overlay 73, and the naming screen is an app in the ARM9 code. Each claim says how the harness checked it.

## Flow

Observed in harness runs from a boot with no battery save, pressing A through the talk (`confirmed` for this order;
the talk's own steps are not specified yet, O82):

1. Rowan's talk, then a menu of control info, adventure info or no info.
2. More talk; a Poké Ball on the bottom screen must be touched (A shows a "not that button" line instead).
3. Buneary, then the choice of look (boy or girl), a YES/NO, and the naming screen for the player.
4. "Your name is ...?" with a YES/NO; the rival's menu (a new name or four given names); the naming screen for the
   rival; a YES/NO; Rowan's closing talk; the scene before the bedroom.

## Naming screen

`tools/harness/intro_naming.py` checks each claim below in one run from a new game (`confirmed` for every row).

| What | Where and how |
|---|---|
| Name buffer | 0x022DFA60: seven u16 slots, 0x0001 when empty, then 0xFFFF. A deleted letter's slot becomes 0xFFFF |
| Cursor | x at 0x022DF9A4 (0-12), y at 0x022DF9A8 (0 the button row, 1-5 the keys); starts at (0, 1), hidden |
| Live key grid | 0x022DF9C2: 6 rows of 13 u16; row 0 the buttons, rows 1-5 the page's keys |
| Button row | Three page tabs of two columns each, a gap of two columns, BACK over three, OK over two |
| Prompt | Bank 422: entry 0 for the player, 3 for the rival, in the field's message box on the top screen |

### Keys

Each page is five rows of 13 character codes in the ARM9 code, read where the code is loaded (0x02000000). 0x1DE is a
space key, which types 0x1DE.

| Page | Rows (RAM addresses) | What they hold |
|---|---|---|
| Capitals | 0x020F261C, 0x020F2638, 0x020F2654, 0x020F25C8, 0x020F2600 | A-Z and six signs; a row of spaces; 0-9 |
| Small letters | 0x020F268C, 0x020F26A8, 0x020F27F8, 0x020F26FC, 0x020F27C0 | a-z and the same signs; spaces; 0-9 |
| Others | 0x020F2734, 0x020F276C, 0x020F2788, 0x020F27A4, 0x020F27DC | signs |

### Cursor and keys

- The first press only shows the cursor.
- On key rows Left and Right wrap over 13 columns. Up and Down keep the column and wrap over the six rows; under the
  gap they pass the button row.
- On the button row Right goes to the next item's first column and Left to the previous item's last, passing the gap
  and wrapping.
- A types the key under the cursor into the next slot; the seventh letter puts the cursor on OK, and A on a key then
  types nothing. A on a tab shows its page; on BACK it deletes the last letter; on OK it ends the screen.
- B deletes the last letter. SELECT shows the next page. START puts the cursor on OK.
- OK with no letters ends the screen with a given name: the next line names the player (seen once, the boy's screen).
  The explainer says it is a name from bank 427 picked with one draw of the game's RNG (boy: the draw mod 18; girl:
  18 + the draw mod 18; rival: 88 + the draw mod 2), `likely`; not checked (O82).

The names reach the save at block 0 offset 0x68 (the player) and 0x27E8 (the rival), as [new-game.md](new-game.md)
says: a run that typed C, M and OK saved 0x12D 0x137 0xFFFF there, and the rival's B saved 0x12C 0xFFFF (`confirmed`,
one run each).

The keypad bits differ from `tools/harness/nds.py`'s names for START and SELECT: the library reads bit 2 as SELECT
and bit 3 as START, so the checker presses those by bit.
